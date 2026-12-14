#!/bin/sh
# The ride display's logic lives in koreader-nav (github.com/philffm/koreader-nav); Palm OS uses it unchanged.
# Change it there, then run this to bring it over. --check fails if the copy here differs.
#   tools/sync-ride.sh [--check] [path to koreader-nav]
cd "$(dirname "$0")/.." || exit 1
CHECK=; [ "$1" = --check ] && { CHECK=1; shift; }
SRC=${1:-../koreader-nav}
rc=0
for pair in koreader/ridedisplay.koplugin/navstate.lua:pumpkinos-kindle/ride/navstate.lua \
            protocol/state.example.json:pumpkinos-kindle/ride/state.example.json \
            LICENSE:pumpkinos-kindle/ride/LICENSE; do
  from=$SRC/${pair%:*}; to=${pair#*:}
  [ -f "$from" ] || { echo "missing: $from"; exit 1; }
  if [ -n "$CHECK" ]; then cmp -s "$from" "$to" && echo "same: $to" || { echo "DIFFERS: $to"; rc=1; }
  else cp "$from" "$to" && echo "copied: $to"; fi
done
exit $rc
