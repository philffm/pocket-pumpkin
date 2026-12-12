// SPDX-License-Identifier: GPL-2.0
// Capture-only cut of MediaTek's mtk-btcvsd.c (c) 2019 MediaTek Inc., without ALSA: the Bluetooth firmware
// puts a headset's voice (still CVSD encoded) into shared memory and raises an interrupt; /dev/btcvsd gives
// those bytes to userspace. What userspace writes (CVSD too) goes to the headset; idle when there is nothing.
// The interrupt is only on while /dev/btcvsd is open.
#include <linux/fs.h>
#include <linux/interrupt.h>
#include <linux/io.h>
#include <linux/irq.h>
#include <linux/jiffies.h>
#include <linux/kfifo.h>
#include <linux/mfd/syscon.h>
#include <linux/miscdevice.h>
#include <linux/module.h>
#include <linux/of.h>
#include <linux/of_address.h>
#include <linux/platform_device.h>
#include <linux/poll.h>
#include <linux/regmap.h>
#include <linux/sched.h>
#include <linux/uaccess.h>
#include <linux/wait.h>

#define BT_CVSD_CLEAR (BIT(21) | BIT(22) | BIT(23) | BIT(24) | BIT(31))
#define BLOCK 30

/* per packet type: bytes per packet, packets per interrupt, 30-byte blocks per interrupt */
static const unsigned int info[6][3] = {
	{30, 6, 6}, {60, 3, 6}, {90, 2, 6}, {120, 1, 4}, {10, 18, 6}, {20, 9, 6},
};

static struct {
	void __iomem *pkv, *sram;
	struct regmap *infra;
	u32 offset[5];		/* infra reg, irq mask, read ptr, write ptr, control */
	int irq, spurious, users;
	wait_queue_head_t wait;
} bt;
static DECLARE_KFIFO(fifo, u8, 16384);
static DECLARE_KFIFO(out, u8, 4096);	/* to the headset, half a second */
static unsigned int irqs, dropped;
module_param(irqs, uint, 0444);
module_param(dropped, uint, 0444);

/* shared memory wants aligned accesses of the width MediaTek uses */
static void from_sram(u8 *dst, const void __iomem *src, unsigned int len, unsigned int num)
{
	unsigned int i, j;

	if (len == 60 || len == 120 || len == 20) {
		u32 *d = (u32 *)dst;

		for (i = 0; i < len * num / 4; i++, src += 4)
			*d++ = readl(src);
	} else {
		u16 *d = (u16 *)dst;

		for (j = 0; j < num; j++, src += 2)	/* 2 spare bytes per packet */
			for (i = 0; i < len / 2; i++, src += 2)
				*d++ = readw(src);
	}
}

/* fill the outgoing slot: queued audio, else CVSD idle, or the headset plays whatever lies in that memory */
static void send(unsigned int len, unsigned int num)
{
	static u8 buf[180] __aligned(4);
	u32 ptr = readl(bt.pkv + bt.offset[3]);
	unsigned int i, j, bytes = len * num;
	void __iomem *dst;

	if (ptr == 0xdeadfeed || (ptr & 0xffff) + 216 > 0x10000 || bytes > sizeof(buf))
		return;
	dst = bt.sram + (ptr & 0xffff);
	if (kfifo_len(&out) < bytes || kfifo_out(&out, buf, bytes) != bytes)
		memset(buf, 0xaa, bytes);
	if (len == 60 || len == 120 || len == 20) {
		for (i = 0; i < bytes / 4; i++, dst += 4)
			writel(((u32 *)buf)[i], dst);
	} else {
		const u16 *src = (const u16 *)buf;

		for (j = 0; j < num; j++, dst += 2)	/* 2 spare bytes per packet */
			for (i = 0; i < len / 2; i++, dst += 2)
				writew(*src++, dst);
	}
}

static void give_up(int irq, const char *why)
{
	disable_irq_nosync(irq);
	pr_err("btcvsd_raw: %s, interrupt turned off\n", why);
}

static irqreturn_t isr(int irq, void *dev)
{
	static u8 buf[180] __aligned(4);
	u32 control = readl(bt.pkv + bt.offset[4]);
	u32 type = (control >> 18) & 0x7, ptr, bytes;

	static unsigned long window;
	static unsigned int in_window;

	/* level triggered: whatever goes wrong, never loop for ever (a live link: about 44 a second) */
	if (time_after(jiffies, window + HZ)) {
		window = jiffies;
		in_window = 0;
	}
	if (++in_window > 1000) {
		give_up(irq, "interrupt storm");
		return IRQ_HANDLED;
	}
	if (control == 0xdeadfeed) {	/* the BT core is asleep: nothing to clear */
		if (++bt.spurious > 100)
			give_up(irq, "Bluetooth core asleep");
		return IRQ_HANDLED;
	}
	if (!(control & BIT(31))) {
		if (++bt.spurious > 1000)
			give_up(irq, "spurious interrupts");
		goto clear;
	}
	irqs++;
	ptr = readl(bt.pkv + bt.offset[2]);
	if (type < 6 && ptr != 0xdeadfeed) {	/* 0xdeadfeed: the BT core is asleep */
		ptr &= 0xffff;
		bytes = info[type][2] * BLOCK;
		send(info[type][0], info[type][1]);
		if (ptr + 216 <= 0x10000) {
			from_sram(buf, bt.sram + ptr, info[type][0], info[type][1]);
			if (kfifo_avail(&fifo) >= bytes)
				kfifo_in(&fifo, buf, bytes);
			else
				dropped++;
			wake_up_interruptible(&bt.wait);
		}
	}
clear:
	writel(control & ~BT_CVSD_CLEAR, bt.pkv + bt.offset[4]);
	return IRQ_HANDLED;
}

static void irq_on(bool on)
{
	regmap_update_bits(bt.infra, bt.offset[0], bt.offset[1], on ? bt.offset[1] : 0);
}

static int dev_open(struct inode *inode, struct file *file)
{
	if (bt.users)
		return -EBUSY;
	bt.users = 1;
	bt.spurious = 0;
	kfifo_reset(&fifo);
	kfifo_reset(&out);
	enable_irq(bt.irq);
	irq_on(true);
	return 0;
}

static int dev_release(struct inode *inode, struct file *file)
{
	irq_on(false);
	disable_irq(bt.irq);
	bt.users = 0;
	return 0;
}

static ssize_t dev_read(struct file *file, char __user *ubuf, size_t count, loff_t *pos)
{
	unsigned int copied;
	int ret;

	if (kfifo_is_empty(&fifo)) {
		if (file->f_flags & O_NONBLOCK)
			return -EAGAIN;
		ret = wait_event_interruptible(bt.wait, !kfifo_is_empty(&fifo));
		if (ret)
			return ret;
	}
	ret = kfifo_to_user(&fifo, ubuf, count, &copied);
	return ret ? ret : copied;
}

/* takes what fits and says how much that was */
static ssize_t dev_write(struct file *file, const char __user *ubuf, size_t count, loff_t *pos)
{
	unsigned int copied;
	int ret = kfifo_from_user(&out, ubuf, count, &copied);

	return ret ? ret : copied;
}

static unsigned int dev_poll(struct file *file, poll_table *table)
{
	poll_wait(file, &bt.wait, table);
	return kfifo_is_empty(&fifo) ? 0 : POLLIN | POLLRDNORM;
}

static const struct file_operations fops = {
	.owner = THIS_MODULE,
	.open = dev_open,
	.release = dev_release,
	.read = dev_read,
	.write = dev_write,
	.poll = dev_poll,
};
static struct miscdevice misc = { .minor = MISC_DYNAMIC_MINOR, .name = "btcvsd", .fops = &fops };

static int probe(struct platform_device *pdev)
{
	struct device_node *np = pdev->dev.of_node;
	int ret;

	init_waitqueue_head(&bt.wait);
	INIT_KFIFO(fifo);
	INIT_KFIFO(out);
	ret = of_property_read_u32_array(np, "mediatek,offset", bt.offset, 5);
	if (ret)
		return ret;
	bt.infra = syscon_regmap_lookup_by_phandle(np, "mediatek,infracfg");
	if (IS_ERR(bt.infra))
		return PTR_ERR(bt.infra);
	bt.pkv = of_iomap(np, 0);
	bt.sram = of_iomap(np, 1);
	bt.irq = platform_get_irq(pdev, 0);
	if (!bt.pkv || !bt.sram || bt.irq <= 0) {
		ret = -ENXIO;
		goto unmap;
	}
	irq_on(false);
	irq_set_status_flags(bt.irq, IRQ_NOAUTOEN);
	ret = request_irq(bt.irq, isr, IRQF_TRIGGER_LOW, "btcvsd_raw", &bt);
	if (ret)
		goto unmap;
	ret = misc_register(&misc);
	if (!ret)
		return 0;
	free_irq(bt.irq, &bt);
unmap:
	if (bt.pkv)
		iounmap(bt.pkv);
	if (bt.sram)
		iounmap(bt.sram);
	return ret;
}

static int remove(struct platform_device *pdev)
{
	misc_deregister(&misc);
	free_irq(bt.irq, &bt);
	iounmap(bt.pkv);
	iounmap(bt.sram);
	return 0;
}

static const struct of_device_id match[] = { { .compatible = "mediatek,mtk-btcvsd-snd" }, {} };
static struct platform_driver btcvsd_driver = {
	.driver = { .name = "btcvsd-raw", .of_match_table = match },
	.probe = probe,
	.remove = remove,
};
module_platform_driver(btcvsd_driver);
MODULE_DESCRIPTION("Bluetooth CVSD audio through MediaTek shared memory");
MODULE_LICENSE("GPL v2");
