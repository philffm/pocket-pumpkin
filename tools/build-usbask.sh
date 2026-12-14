#!/bin/sh
# usbask (the "mount the drive?" dialog, bootui -m) for the Kindle, in the build VM where libkindle is built:
# compiled with zig, linked with GNU ld against the Kindle's own libc. Needs /tmp/kl/{inc/fbink.h,
# lib/libfbink.so.1,klibc/libc-2.20.so} as buildlibkindle-gnu.sh leaves them.
#   sh tools/build-usbask.sh pumpkinos-kindle/bootui usbask
set -e
T=/usr/arm-linux-gnueabihf/lib
$HOME/zigenv/bin/python -m ziglang cc -target arm-linux-gnueabihf.2.20 -mcpu=cortex_a8 -c -O2 -fno-sanitize=all -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -D_DEFAULT_SOURCE -I/tmp/kl/inc -I"$1" "$1/bootui.c" -o "$2.o"
arm-linux-gnueabihf-gcc-9 -o "$2" "$2.o" /tmp/kl/lib/libfbink.so.1 /tmp/kl/klibc/libc-2.20.so $T/libc_nonshared.a -nodefaultlibs -lgcc -Wl,--hash-style=gnu,--allow-shlib-undefined
arm-linux-gnueabihf-strip "$2"
rm -f "$2.o"
