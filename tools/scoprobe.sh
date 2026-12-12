#!/bin/sh
# Read-only probe: where would a Bluetooth headset's voice (SCO) go on this Kindle: to the CPU (HCI)
# or to the chip's PCM pins? Changes nothing. Full output also goes to /mnt/us/scoprobe.txt
OUT=/mnt/us/scoprobe.txt
{
echo "== bluetooth / wmt devices"
ls -l /dev/stpbt* /dev/stpwmt* /dev/wmt* /dev/*bt* 2>&1

echo "== chip"
dmesg 2>/dev/null | grep -iE "wmt|consys|connsys|chip.?id|mt66|mt76|mt8[0-9]{3}" | head -30
ls /lib/modules/$(uname -r)/extra 2>/dev/null

echo "== ace_bt_cli help (unfiltered)"
(echo "help"; sleep 2; echo "classic help"; sleep 2) | timeout 8 ace_bt_cli 2>&1 | grep -v "No Input Parameters" | head -200

echo "== MediaTek's voice path through shared memory (btcvsd)"
ls -d /proc/device-tree/mtk-btcvsd-snd@* 2>&1
echo "driver: $(readlink /sys/bus/platform/devices/18050000.mtk-btcvsd-snd/driver || echo none)"
zcat /proc/config.gz | grep -E "CONFIG_(MODULES|MODVERSIONS|MODULE_SIG|SND_SOC|DEVMEM|STRICT_DEVMEM)[ =]"

echo "== libbt-vendor: how SCO is routed"
strings /usr/lib/libbt-vendor.so 2>/dev/null | grep -iE "pcm|sco|fc72|i2s|mrg|merge" | head -60

echo "== libbluetooth: SCO over HCI"
strings /usr/lib/libbluetooth.so 2>/dev/null | grep -iE "sco_data|BTM_SCO_HCI|btm_route_sco|ConfigScoPath|sco.*(route|path|hci|pcm)" | sort -u | head -60

echo "== bt_stack.conf"
cat /var/local/zbluetooth/bt_stack.conf 2>&1
} 2>&1 | tee "$OUT"
echo "== saved to $OUT"
