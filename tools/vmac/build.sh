#!/bin/sh
# Builds the emulator: Mini vMac 36.04 (Mac Plus, 512x342 in black and white, no sound) with OSGLUKND.c.
#   sh build.sh minivmac-36.04.src.tgz OUT "cc -O2 -static"
# The source archive is from https://www.gryphel.com/c/minivmac/ and is not in this repository.
set -e
[ $# = 3 ] || { echo "usage: build.sh SOURCE.tgz OUT CC" >&2; exit 2; }
HERE=$(cd "$(dirname "$0")" && pwd)
SHA=9b7343cec87723177a203e69ad3baf20f49b4e8f03619e366c4bf2705167dfa4
[ "$( (sha256sum "$1" 2>/dev/null || shasum -a 256 "$1") | cut -c1-64)" = "$SHA" ] || { echo "not the expected source archive" >&2; exit 1; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
tar xzf "$1" -C "$T" 2>/dev/null
cd "$T/minivmac"
${HOSTCC:-cc} -w -o setup_t setup/tool.c
# MODEL="-m 128K -mem 512K": a Mac 512K, for the 64 KB ROM; empty: a Mac Plus
# -t lx86 is the plain 32 bit C configuration: the ARM one (larm) is written for GCC and crashes when built with clang
MODEL=${MODEL:--m Plus}
./setup_t -t lx86 $MODEL -depth 0 -sound 0 > setup.sh
bash setup.sh >/dev/null
# no X11, no new-disk or name calls: the platform file has none of them
sed -i.bak '/#include <X11/d' cfg/CNFGRAPI.h
for o in IncludeSonyRawMode IncludeSonyGetName IncludeSonyNew IncludeSonyNameNew EnableDemoMsg; do
  sed -i.bak "s/^#define $o 1\$/#define $o 0/" cfg/CNFGGLOB.h cfg/CNFGRAPI.h
done
cp "$HERE/OSGLUKND.c" src/
SRC=$(grep -o 'bld/[A-Z0-9]*\.o' Makefile | sort -u | sed 's|bld/\(.*\)\.o|src/\1.c|; s|OSGLUXWN|OSGLUKND|')
$3 -w -Icfg -Isrc -include signal.h -o out $SRC
cp out "$2"
