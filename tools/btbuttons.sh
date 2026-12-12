#!/bin/sh
# btbuttons.sh: what does the Kindle report when you press play/pause, next or volume on Bluetooth headphones?
# Connect the headphones, start this, then press each button a few times within 25 seconds.
# The result is also in /mnt/us/btbuttons.txt.
{
  echo "== input devices"; grep -E "^N:|^H:" /proc/bus/input/devices
  echo "== events for 25 s: press play/pause, next, previous, volume now"
  for s in com.lab126.btfd com.lab126.playermgr com.lab126.audiomgrd com.lab126.acsbt com.lab126.btService; do
    ( timeout 25 lipc-wait-event -m "$s" '*' 2>&1 | sed "s/^/$s: /" ) &
  done
  for e in /dev/input/event*; do   # raw key events of a headphone input device, if one shows up
    ( timeout 25 hexdump -v -e '16/1 "%02x " "\n"' "$e" 2>/dev/null | head -20 | sed "s#^#$e: #" ) &
  done
  sleep 26
  echo "== properties"
  for p in BTplaybackData BTmetadata; do echo "$p: $(lipc-hash-prop -n com.lab126.btfd $p < /dev/null 2>&1 | head -5 | tr '\n' ' ')"; done
} > /mnt/us/btbuttons.txt 2>&1
cat /mnt/us/btbuttons.txt
