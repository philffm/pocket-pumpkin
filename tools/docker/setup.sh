#!/bin/sh
# Inside the build container: fetches PumpkinOS into /work and applies this repository's patches, oldest first.
#   sh tools/docker/run.sh sh /repo/tools/docker/setup.sh      (makes /work/PumpkinOS anew)
set -eu
REV=8e21469
P=/repo/pumpkinos-kindle
rm -rf /work/PumpkinOS; mkdir -p /work/PumpkinOS; cd /work/PumpkinOS
curl -fsSL "https://codeload.github.com/migueletto/PumpkinOS/tar.gz/$REV" | tar xz --strip-components=1
for n in pumpkinos-kindle keyfx kbdhid homekey shortcuts readbar kbdbar keys rotate pixelstyle puzzles crashtrace \
         kbdfit kbdhold kbdholdnear kbdrepeat kbdclosed keyoutline sharpkbd keyfxdefault lefthand sharpalt splitrow \
         pagekeys landdock menutouch onerow dateexcept keepsafe; do
  if out=$(patch -p1 --no-backup-if-mismatch < "$P/$n.patch" 2>&1); then echo "ok   $n$(printf '%s' "$out" | grep -q -E 'fuzz|offset' && echo ' (moved)' || true)"
  else echo "FAIL $n"; printf '%s\n' "$out" | grep -E 'FAILED|malformed|No such' | head -5; exit 1; fi
done
cp -r "$P/libkindle" "$P/libkindlesim" src/
cp "$P/pumpkin_kindle.lua" "$P/pumpkin_sim.lua" script/
