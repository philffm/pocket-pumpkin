#!/bin/sh
# Facts about an e-reader, for a compatibility report (docs/COMPATIBILITY.md). Only reads; writes nothing.
# Run it on the device:  sh device-report.sh
# It prints no serial number and no network names. Input device names can include the name of a paired Bluetooth
# device: look through the output before you post it.
say() { printf '%s: %s\n' "$1" "$2"; }
say "firmware" "$(cat /etc/prettyversion.txt 2>/dev/null || cat /etc/version.txt 2>/dev/null || echo unknown)"
say "cpu" "$(uname -m), $(sed -n 's/^Hardware[^:]*: *//p' /proc/cpuinfo | head -n 1)"
say "kernel" "$(uname -r)"
say "memory" "$(awk '/^MemTotal:/ { printf "%d MB total", $2 / 1024 }' /proc/meminfo 2>/dev/null), $(awk '/^MemAvailable:/ { printf "%d MB free now", $2 / 1024 }' /proc/meminfo 2>/dev/null)"
if [ -e /lib/ld-linux-armhf.so.3 ]; then say "userland" "hard-float (the package here can run)"
elif [ -e /lib/ld-linux.so.3 ]; then say "userland" "soft-float (needs a rebuild)"
else say "userland" "other: $(ls /lib/ld-* /lib64/ld-* 2>/dev/null | tr '\n' ' ')"; fi
say "c library" "$(ls /lib/libc-*.so /lib/*/libc.so.6 2>/dev/null | head -n 1)"
say "framebuffer (virtual)" "$(cat /sys/class/graphics/fb0/virtual_size 2>/dev/null) px, $(cat /sys/class/graphics/fb0/bits_per_pixel 2>/dev/null) bpp"
# Palm OS writes the screen it found into its log, once it has started
log=/mnt/us/pumpkin/pumpkin.log
[ -f "$log" ] && say "screen (from Palm OS)" "$(grep -m 1 'KINDLE.*FBInk: ' "$log" | sed 's/.*FBInk: //')"
[ -f "$log" ] && say "scale (from Palm OS)" "$(grep -m 1 'KINDLE.* screen [0-9]*x' "$log" | sed 's/.* screen /screen /')"
say "palm os" "$(head -n 1 /mnt/us/pumpkin/VERSION 2>/dev/null || echo not installed)"
echo "input devices:"
sed -n 's/^N: Name=/  /p' /proc/bus/input/devices 2>/dev/null
