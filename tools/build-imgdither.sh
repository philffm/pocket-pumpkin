#!/bin/sh
# imgdither (the Reader's picture maker) for the Kindle, in the build VM where libkindle is built: compiled with zig,
# linked with GNU ld against the Kindle's own libc, like usbask (tools/build-usbask.sh). Needs /tmp/kl/klibc/libc-2.20.so.
#   sh tools/build-imgdither.sh tools/imgdither imgdither
set -e
T=/usr/arm-linux-gnueabihf/lib
$HOME/zigenv/bin/python -m ziglang cc -target arm-linux-gnueabihf.2.20 -mcpu=cortex_a8 -c -O2 -fno-sanitize=all -fno-stack-protector -fno-unwind-tables -fno-asynchronous-unwind-tables -D_DEFAULT_SOURCE -I"$1" "$1/imgdither.c" -o "$2.o"
arm-linux-gnueabihf-gcc-9 -o "$2" "$2.o" /tmp/kl/klibc/libc-2.20.so $T/libc_nonshared.a -nodefaultlibs -lgcc -Wl,--hash-style=gnu,--allow-shlib-undefined
arm-linux-gnueabihf-strip "$2"
rm -f "$2.o"
