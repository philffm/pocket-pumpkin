#!/bin/sh
# route.sh: bike routes for the Offgrid app's map (Map > tap the map > Route here). Started by run.sh.
# The app writes one line to PALM/Offgrid/routereq:
#   route <pack> <lat1> <lon1> <lat2> <lon2>   a route on PALM/Offgrid/maps/<pack>/graph from 1 to 2 (decimal degrees)
#   clear                                     forget the route
# and reads PALM/Offgrid/routestatus, one line: "idle", "busy", "ok", "error: <text>"; and PALM/Offgrid/route, what bin/route
# wrote (tools/route/route.c: "ok METRES MINUTES SNAP1 SNAP2 N", "note <text>" lines, then N lines "lat lon"). The route file
# is there only after an "ok", and it stays (also over a restart) until "clear" or the next request.
# Of several lines only the last counts. bin/route gets at most ROUTE_WAIT seconds (60); it takes about a second.
# The log has states only, never a place. Only answers the app: holds while the screen is locked (PAUSE_LOCKED).
# Tests: ROUTE_PALM (the PALM folder), ROUTE_BIN (the program), ROUTE_ONCE=1 (one turn), ROUTE_LOG, ROUTE_WAIT.
cd "$(dirname "$0")"
export LC_ALL=C
set -f   # no file names from a request
PAUSE_LOCKED=1
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
P=${ROUTE_PALM:-./vfs/app_card/PALM}
O=$P/Offgrid
REQ=$O/routereq ST=$O/routestatus OUT=$O/route
BIN=${ROUTE_BIN:-./bin/route}
WAIT=${ROUTE_WAIT:-60}
LOG=${ROUTE_LOG:-./route.log}
log() { echo "$(date '+%F %T') $*" >> "$LOG"; }
status() { echo "$*" > "$ST.tmp" && mv "$ST.tmp" "$ST"; }
okid() { case $1 in ''|*[!a-z0-9_-]*) return 1;; esac; [ ${#1} -le 31 ]; }
deg() { case $1 in ''|-|.|-.|*[!0-9.-]*|?*-*|*.*.*) return 1;; esac; [ ${#1} -le 12 ]; }   # -12.345678

compute() {   # pack lat1 lon1 lat2 lon2
  okid "$1" || { rm -f "$OUT"; status "error: No such map."; return; }
  for v in "$2" "$3" "$4" "$5"; do deg "$v" || { rm -f "$OUT"; status "error: That is not a place."; return; }; done
  g=$O/maps/$1/graph
  [ -f "$g" ] || { rm -f "$OUT"; log "no graph"; status "error: This map has no route data yet. Get the map again when it has."; return; }
  [ -x "$BIN" ] || { rm -f "$OUT"; log "no program"; status "error: The route program is missing (bin/route). Install Palm OS again."; return; }
  status busy
  rm -f "$OUT.tmp"
  "$BIN" "$g" "$2" "$3" "$4" "$5" > "$OUT.tmp" 2>/dev/null & rp=$!
  ( sleep "$WAIT"; kill $rp 2>/dev/null ) > /dev/null 2>&1 & wd=$!
  wait $rp; r=$?
  kill $wd 2>/dev/null; wait $wd 2>/dev/null
  rp=
  first=$(head -n 1 "$OUT.tmp" 2>/dev/null)
  case $r:$first in
    0:ok\ *) mv "$OUT.tmp" "$OUT"; log "route ok"; status ok;;
    1:error:\ *) rm -f "$OUT.tmp" "$OUT"; log "route: $first"; status "$(printf %s "$first" | cut -c1-150)";;
    *) rm -f "$OUT.tmp" "$OUT"
       if [ $r -gt 128 ]; then log "route stopped ($r)"; status "error: The route took too long."
       else log "route failed ($r)"; status "error: The route could not be made."; fi;;
  esac
}

handle() {   # one request line
  set -- $1
  case $1 in
    route) [ $# = 6 ] || { status "error: That is not a place."; return; }; compute "$2" "$3" "$4" "$5" "$6";;
    clear) rm -f "$OUT"; status idle;;
  esac
}

mkdir -p "$O"
rp=
trap '[ -n "$rp" ] && kill $rp 2>/dev/null; rm -f "$REQ.run" "$OUT.tmp"; exit 0' INT TERM HUP
if [ -z "${ROUTE_ONCE:-}" ]; then rm -f "$REQ" "$OUT.tmp"; status idle; fi   # what was asked before a restart is old
while :; do
  if [ -s "$REQ" ]; then
    mv "$REQ" "$REQ.run"
    line=$(grep -v '^[[:space:]]*$' "$REQ.run" | tail -n 1 | cut -c1-200)
    rm -f "$REQ.run"
    [ -n "$line" ] && handle "$line"
  fi
  [ -n "${ROUTE_ONCE:-}" ] && break
  pause 1
done
