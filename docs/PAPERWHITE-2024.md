# Kindle Paperwhite 2024 (12th generation): what we know, and the first test

Nothing in pocket-pumpkin has ever run on this device. This page keeps what is known (with where it comes from) apart from what is only a guess, and gives a first test that changes nothing on the device until the read-only steps are done. See [DEVICES.md](DEVICES.md) for how devices are described.

## Known (from public pages, December 2026)

| | |
|---|---|
| Name | Kindle Paperwhite, 12th generation, model number SA568B (iFixit) |
| Released | 16 October 2024 |
| Screen | 7 inch, E Ink Carta 1300, 1264 x 1680, 300 ppi, frontlight with colour temperature |
| Storage | 16 GB (32 GB in the Signature Edition, sources differ) |
| Water | IPX8 |

Sources: iFixit (Kindle Paperwhite 12th Gen), the-ebook-reader.com (12th gen specs summary), TechRadar and T3 reviews.

## Not known (do not assume)

- **Processor, RAM, kernel, glibc, codename.** Amazon no longer lists the chip, and the pages found do not name it. The KT5 (Kindle 11th gen basic, codename Cava) has a MediaTek MT8110/8512, kernel 4.9.77, glibc 2.20; the Paperwhite 2024 may differ in all of these. The hardware report below answers this.
- **Whether FBInk (our drawing library) supports the panel and how its framebuffer looks.** Nothing found either way.
- **Whether our 32-bit ARM binaries run** (they should on a 64-bit kernel with 32-bit userland, but a newer firmware could ship 64-bit only).
- **Battery and charger sysfs names, touch chip, frontlight interface, Bluetooth stack.** The names in `devices/kt5.conf` (bd71827_bat and so on) are the KT5's, not this device's.

## Jailbreak: check before anything else

Reports on MobileRead (2025) say firmware 5.18.1 broke WinterBreak on 12th gen devices, a later report says 5.18.5.0.1 can still be jailbroken, and a new device may ship with an early firmware that works. Those reports are from 2025 and single posts: read the current MobileRead jailbreak thread for your firmware version before updating or registering anything, and do not update the firmware to "try". Without a jailbreak nothing here can run.

## First test (read-only until step 4)

1. **Write down** the firmware version (Settings, Device Options, Device Info). Do not update it.
2. **Jailbreak** only by the method the MobileRead thread gives for that exact version. This is outside this project.
3. **Install KUAL and a way to get a shell** (SSH over USB or Wi-Fi, as for the KT5). Check the shell works.
4. **Run the hardware report without installing pocket-pumpkin:** copy only `pumpkinos-kindle/device.sh` and the `devices/` folder to the Kindle, then `sh device.sh report`. It writes `PALM/System/hardware` (model, firmware, kernel, CPU, memory, framebuffer sizes, which sysfs paths exist, input device names, power supply names, glibc, whether lipc answers). It leaves out serial numbers, MAC addresses and Wi-Fi names. Send that file.
5. **Also, read only:** `uname -a`, `cat /proc/cpuinfo`, `cat /proc/meminfo`, `ls /lib/libc*`, `file` of any 32-bit binary from the KT5 package to see whether it can start (`/lib/ld-linux-armhf.so.3` present?), `ls /sys/class/graphics/fb0 /sys/class/power_supply /sys/class/thermal`, `cat /sys/class/graphics/fb0/virtual_size`.
6. **Only after reading that:** decide whether to try the 32-bit FBInk build on the screen. Start with a single FBInk test text, not Palm OS.

## What to expect in the simulator meanwhile

The panel is larger (1264 x 1680 against 1072 x 1448). `DEVICES.md` has a section on other panel sizes, with what scales and what does not, from the simulator run at that size.

## When we have the report

Add `devices/<name>.conf` from it (values found, `# unknown` for the rest), then step by step: screen and touch, light and battery, Wi-Fi, last Bluetooth, wake-up and sound. Each step gets its own test file.
