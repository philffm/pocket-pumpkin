#!/bin/sh
# Velin (the bike display) lives in github.com/philffm/velin-nav; Palm OS takes its app and helper from there.
# Change them there and commit, then run this to bring the committed files over. --check only compares.
# The app is then built here (Ride.prc); the helper ships with the system package.
#   tools/sync-velin.sh [--check] [path to a velin-nav checkout]
cd "$(dirname "$0")/.." || exit 1
CHECK=; [ "$1" = --check ] && { CHECK=1; shift; }
SRC=${1:-../koreader-nav}
[ -d "$SRC/.git" ] || { echo "no velin-nav checkout: $SRC"; exit 1; }
echo "velin-nav $(git -C "$SRC" log -1 --format='%h %s')"
tmp=$(mktemp) || exit 1; trap 'rm -f "$tmp"' EXIT
rc=0
for pair in palmos/ride/ride.c:apps/Ride/ride.c palmos/ride/Makefile:apps/Ride/Makefile \
            palmos/ride/resource.h:apps/Ride/resource.h palmos/ride/resource.rcp:apps/Ride/resource.rcp \
            palmos/ride/icon_large.bmp:apps/Ride/icon_large.bmp palmos/ride/icon_large_x2.bmp:apps/Ride/icon_large_x2.bmp \
            palmos/helper/ride.sh:pumpkinos-kindle/ride.sh palmos/helper/ride.lua:pumpkinos-kindle/ride.lua \
            koreader/ridedisplay.koplugin/navstate.lua:pumpkinos-kindle/ride/navstate.lua \
            protocol/state.example.json:pumpkinos-kindle/ride/state.example.json \
            LICENSE:pumpkinos-kindle/ride/LICENSE; do
  from=${pair%:*}; to=${pair#*:}
  git -C "$SRC" show "HEAD:$from" > "$tmp" 2>/dev/null || { echo "not committed there: $from"; exit 1; }
  if cmp -s "$tmp" "$to"; then echo "same: $to"
  elif [ -n "$CHECK" ]; then echo "DIFFERS: $to"; rc=1
  else cat "$tmp" > "$to"; echo "copied: $to"; fi
done
exit $rc
