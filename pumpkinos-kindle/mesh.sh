#!/bin/sh
# mesh.sh: starts bin/meshd (tools/mesh: the link to a Meshtastic or MeshCore node) while the Mesh app is in use.
# meshd ends by itself ten minutes after the app was closed, unless PALM/Mesh/keep is there (the Mesh app's menu, "Stay connected"):
# (PALM/Mesh/use, written by the Offgrid app while it is open, keeps it too, for the position): then it stays and counts new messages in PALM/Mesh/unread (Home shows them); with PALM/Mesh/sound a chime plays for each.
# Its log has states only, never messages.
cd "$(dirname "$0")"
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
D=./vfs/app_card/PALM/Mesh
PID=
rm -f "$D/active" "$D/use" "$D/request"
trap '[ -n "$PID" ] && kill $PID 2>/dev/null; exit 0' TERM INT HUP
while :; do
  if [ -f "$D/ping" ]; then rm -f "$D/ping"; echo "sound chime" >> vfs/app_card/PALM/Audio/request; fi
  if { [ -f "$D/active" ] || [ -f "$D/keep" ] || [ -f "$D/use" ]; } && [ -f "$D/account" ] && [ -x bin/meshd ] && ! { [ -n "$PID" ] && kill -0 $PID 2>/dev/null; }; then
    bin/meshd "$D" >> ./mesh.log 2>&1 & PID=$!
  fi
  pause 2
done
