#!/bin/sh
# share.sh: Wi-Fi sharing for System > Wi-Fi > Share. It drives the "Wi-Fi repeater" KUAL extension (the kindle-repeater
# project: the Kindle joins your router and shares it as a hotspot on the other band) if that is installed in
# /mnt/us/extensions/repeater; nothing of it ships here. Started by run.sh.
#   PALM/Share/active    exists while the page is open
#   PALM/Share/request   written by the app: "start auto|2437|5180", "stop" or "band auto|2437|5180"
#   PALM/Share/status    "key value" lines from the extension's "status", and "ext present|absent"
PAUSE_LOCKED=1   # nobody looks at the page while the screen is locked (the repeater itself keeps running)
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
D=${SHAREDIR:-vfs/app_card/PALM/Share}
EXT=${REPEATER_EXT:-/mnt/us/extensions/repeater}
RP=$EXT/bin/repeater.sh
mkdir -p "$D"

while :; do
  if [ -f "$D/request" ]; then
    read -r cmd arg < "$D/request"; rm -f "$D/request"
    case "$cmd:$arg" in
      start:auto|start:2437|start:5180|band:auto|band:2437|band:5180) [ -f "$RP" ] && REPEATER_QUIET=1 sh "$RP" "$cmd" "$arg" >/dev/null 2>&1 & ;;
      stop:*) [ -f "$RP" ] && REPEATER_QUIET=1 sh "$RP" stop >/dev/null 2>&1 & ;;
    esac
  fi
  if [ -f "$D/active" ]; then
    if [ -f "$RP" ]; then
      { echo "ext present"; REPEATER_QUIET=1 sh "$RP" status 2>/dev/null | sed 's/=/ /'; } > "$D/status.new"
    else
      echo "ext absent" > "$D/status.new"
    fi
    mv "$D/status.new" "$D/status"
    pause 3
  else
    pause 2
  fi
done
