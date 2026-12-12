#!/bin/sh
# usbprobe.sh: can the Kindle's USB-C port act as host (for a USB-C headset with a microphone)? Changes nothing.
# Run it once without anything plugged in, then again with the headset (or an OTG adapter plus headset) plugged in.
# The result is also in /mnt/us/usbprobe.txt.
{
  echo "== role switch"; for r in /sys/class/usb_role/*; do [ -e "$r" ] && echo "$r: $(cat "$r/role" 2>&1)"; done
  ls /sys/class/typec 2>&1 | tr '\n' ' '; echo
  for p in /sys/class/typec/*; do [ -e "$p/data_role" ] && echo "$p data_role: $(cat "$p/data_role") power_role: $(cat "$p/power_role" 2>/dev/null)"; done
  echo "== controllers"; ls /sys/bus/platform/drivers 2>/dev/null | grep -i -E "mtu3|xhci|musb|ssusb|usb" | tr '\n' ' '; echo
  for d in /sys/kernel/debug/mtu3* /sys/kernel/debug/ssusb* /sys/kernel/debug/*usb*; do [ -e "$d" ] && { echo "$d:"; ls "$d" | tr '\n' ' '; echo; [ -e "$d/mode" ] && echo "mode: $(cat $d/mode)"; }; done
  ls /sys/devices/platform 2>/dev/null | grep -i usb | tr '\n' ' '; echo
  find /sys/devices/platform -maxdepth 3 -name "mode" -path "*usb*" 2>/dev/null | while read f; do echo "$f: $(cat $f 2>&1)"; done
  echo "== usb devices"; ls /sys/bus/usb/devices 2>&1 | tr '\n' ' '; echo
  for d in /sys/bus/usb/devices/*; do [ -e "$d/product" ] && echo "$d: $(cat $d/idVendor 2>/dev/null):$(cat $d/idProduct 2>/dev/null) $(cat $d/product)"; done
  echo "== sound"; cat /proc/asound/cards 2>&1; ls /dev/snd 2>&1 | tr '\n' ' '; echo
  echo "== kernel messages about usb"; dmesg 2>/dev/null | grep -i -E "usb|xhci|mtu3|ssusb|typec|otg|vbus" | tail -25
} > /mnt/us/usbprobe.txt 2>&1
cat /mnt/us/usbprobe.txt
