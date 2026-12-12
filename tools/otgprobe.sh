#!/bin/sh
# Read-only probe: can the Kindle's USB-C port be switched to host mode (for a USB headset)? Changes nothing.
echo "== mtu3 debugfs"
for d in /sys/kernel/debug/11211000.usb /sys/kernel/debug/mtu3* /sys/kernel/debug/usb/11211000.usb; do
  [ -d "$d" ] && { echo "-- $d"; ls "$d"; for f in "$d"/mode "$d"/qmu_mode "$d"/role "$d"/*otg*; do [ -f "$f" ] && echo "$f: $(cat "$f" 2>&1 | head -3)"; done; }
done
echo "== role / otg files in sysfs"
find /sys/devices -maxdepth 6 \( -name "*role*" -o -name "*otg*" -o -name "mode" -o -name "*vbus*" -o -name "*host*" \) 2>/dev/null | grep -iv "power/\|leds\|thermal\|cpu" | head -30
echo "== extcon"
for e in /sys/class/extcon/*; do [ -d "$e" ] && echo "$e: $(cat "$e/name" 2>/dev/null) state=$(cat "$e/state" 2>/dev/null | tr '\n' ' ')"; done
echo "== max20342 (USB-C detector)"
for d in $(find /sys -maxdepth 7 -iname "*max20342*" 2>/dev/null | head -5); do echo "-- $d"; ls "$d" 2>/dev/null | head -30; done
echo "== regulators that could supply VBUS"
for r in /sys/class/regulator/*; do n=$(cat "$r/name" 2>/dev/null); case $n in *[Vv][Bb][Uu][Ss]*|*otg*|*OTG*|*boost*|*usb*) echo "$r: $n state=$(cat "$r/state" 2>/dev/null)";; esac; done
echo "== power supplies"
for p in /sys/class/power_supply/*; do echo "$p: $(cat "$p/type" 2>/dev/null) online=$(cat "$p/online" 2>/dev/null)"; done
echo "== usb gadget / udc"
for u in /sys/class/udc/*; do [ -d "$u" ] && echo "$u state=$(cat "$u/state" 2>/dev/null)"; done
echo "== kernel strings about host / otg mode"
dmesg | grep -iE "otg|host mode|dual.?role|id_pin|iddig|xhci|mtu3|ssusb" | tail -15
