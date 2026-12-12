#!/bin/sh
# Read-only probe: can the Kindle's Bluetooth stack do the headset profile (HFP/HSP, the mic side)?
# Changes nothing. Full output also goes to /mnt/us/hfpprobe.txt
OUT=/mnt/us/hfpprobe.txt
{
echo "== btfd properties (hfp/sco/mic/profile)"
lipc-probe -v com.lab126.btfd 2>/dev/null | grep -iE "hfp|hsp|sco|mic|profile|headset|a2dp|role" | head -30

echo "== audiomgrd properties (input/mic/bt)"
lipc-probe -v com.lab126.audiomgrd 2>/dev/null | grep -iE "mic|input|record|source|bt|sco|route" | head -30

echo "== ace_bt_cli commands (hfp/sco/profile)"
(echo "help"; sleep 2; echo "classic help"; sleep 2) | timeout 8 ace_bt_cli 2>&1 | grep -iE "hfp|hsp|sco|profile|audio|headset" | sort -u | head -30

echo "== libraries mentioning hfp"
for f in $(ls /usr/lib/libace_bt* /usr/lib/libacehal_bt* /usr/lib/libbluetooth* /usr/lib/libbt-vendor* 2>/dev/null); do
  n=$(strings "$f" 2>/dev/null | grep -ciE "hfp|handsfree")
  echo "$f: $n"
done

echo "== HFP role strings (ag = Kindle as phone, client = Kindle as headset)"
for f in /usr/lib/libace_bt_manager_core* /usr/lib/libacehal_bt*; do
  [ -f "$f" ] && strings "$f" | grep -iE "hfp.?(ag|client)|enable.*hfp|hfp.*enable|sco.*(route|path|pcm|hci)" | sort -u | head -15
done

echo "== stack config files"
for f in $(find /etc /opt/amazon /var/local -xdev \( -iname "*bt*conf*" -o -iname "bt_stack*" -o -iname "*bluetooth*conf*" \) 2>/dev/null | head -10); do
  echo "-- $f"; grep -iE "hfp|sco|profile|pcm" "$f" 2>/dev/null | head -10
done

echo "== kernel SCO"
grep -i sco /proc/net/protocols 2>/dev/null || echo "no SCO in /proc/net/protocols"
ls /proc/net/bluetooth 2>/dev/null
dmesg 2>/dev/null | grep -iE "sco|hfp" | tail -5
} 2>&1 | tee "$OUT"
echo "== saved to $OUT"
