#!/bin/sh
# Builds meshd (static armv7) with the zig compiler from ../../setup.sh. No libraries besides libc and libm.
cd "$(dirname "$0")"
"${ZIGENV:-$HOME/zigenv}/bin/python" -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a9 -O2 -Wall -static -s -o meshd meshd.c -lm
