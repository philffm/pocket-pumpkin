#!/bin/sh
# The only command the Mac's Desk key may run (authorized_keys, command=): takes the status on stdin for the Desk
# app, gives back what the app was tapped to answer. Nothing else is read, written or run.
P=${DESK_ROOT:-/mnt/us/pumpkin}
RUN=${DESK_RUN:-/var/tmp/palmvault/run}
[ -d "$RUN/vfs/app_card/PALM" ] && P=$RUN   # with encryption the card is in memory
[ -d "$P/vfs/app_card/PALM" ] || exit 0
[ -n "${DESK_TEST:-}" ] || pidof pumpkin >/dev/null || exit 3   # Palm OS is closed: write nothing
# Which device this is comes from its key's line (command="sh .../desk.sh mini"), never from what it sends
ID=$(printf %s "${1:-mac}" | tr -cd 'a-z0-9-' | cut -c1-20)
B=$P/vfs/app_card/PALM/Desk
D=$B/devices/${ID:-mac}
mkdir -p "$D"
rm -f "$B/status" "$B/reply"   # where the one Mac's files were before
head -c 2800 > "$D/status.part" && [ -s "$D/status.part" ] && mv "$D/status.part" "$D/status"
rm -f "$D/status.part"
[ -f "$B/open" ] || echo idle   # the app is not open: the Mac may send less often
if [ -f "$D/reply" ]; then
  mv "$D/reply" "$D/reply.sent" && head -c 600 "$D/reply.sent"
  rm -f "$D/reply.sent"
fi
