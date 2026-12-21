#!/bin/sh
# Builds mapbuild (static armv7) with the zig compiler from ../../setup.sh. No libraries besides libc and libm.
# -ffp-contract=off: no fused multiply-add, so every rounding is the one Python makes (the pack's bytes depend on it).
cd "$(dirname "$0")"
"${ZIGENV:-$HOME/zigenv}/bin/python" -m ziglang cc -target arm-linux-musleabihf -mcpu=cortex_a9 -O2 -Wall -ffp-contract=off -static -s -o mapbuild mapbuild.c -lm
