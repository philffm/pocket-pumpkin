#!/bin/sh
# mesh.sh: starts bin/meshd (tools/mesh: the link to a Meshtastic or MeshCore node) while the Mesh app is in use.
# meshd ends by itself ten minutes after the app was closed. Its log has states only, never messages.
cd "$(dirname "$0")"
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
D=./vfs/app_card/PALM/Mesh
PID=
rm -f "$D/active" "$D/request"
trap '[ -n "$PID" ] && kill $PID 2>/dev/null; exit 0' TERM INT HUP
while :; do
  if [ -f "$D/active" ] && [ -x bin/meshd ] && ! { [ -n "$PID" ] && kill -0 $PID 2>/dev/null; }; then
    bin/meshd "$D" >> ./mesh.log 2>&1 & PID=$!
  fi
  pause 2
done
