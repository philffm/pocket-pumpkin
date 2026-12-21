#!/bin/sh
# offgrid.sh: the Offgrid app's work while the app is closed or the screen is locked. Started by run.sh.
#  - Safety timer: PALM/Offgrid/timer "END LEN" (unix UTC, seconds; written by the app only). Once END has passed this
#    helper owns the alarm: it builds the text the app would ("Offgrid alarm: no I'm OK since ..."), keeps it in
#    PALM/Offgrid/alarm "END SENT TRIES" + text (SENT: unix of the last send, 0: not yet) and PALM/Offgrid/sos, and appends
#    "send c0 TEXT" to PALM/Mesh/request as soon as PALM/Mesh/status says "state on". Again (up to five sends) when
#    PALM/Mesh/msgs shows it failed (after 60 s), or when meshd never took it (no line after 5 min).
#    While a timer exists: PALM/Mesh/use is kept (meshd stays connected to the node) and PALM/Offgrid/awake is there
#    (run.sh's power loop keeps the Kindle from sleeping, power.sh keeps Wi-Fi); both go when the app ends the timer.
#  - Barometer: while PALM/Offgrid/barolog exists (Weather view), one pressure sample every ten minutes from a fresh
#    PALM/Mesh/sensors into PALM/Offgrid/baro ("unix hPa*10", the last twelve hours, 48 at most); the app does not sample then.
#  - PALM/Offgrid/helper is there while this helper runs (removed when it is stopped) and touched on every turn while there is
#    work: the app sends the alarm itself only when it is older than 90 s. A timer file of the first Offgrid ("END LEN STATE
#    SENT TRIES", END off by the zone) is left alone until the app has written it anew.
# Nothing happens and nothing is started while neither file exists: one look every 30 s.
# Runs on while the screen is locked (no PAUSE_LOCKED): that is when it is needed.
# Tests: OGPALM (the PALM folder), OGNOW (a file with the unix time to use), OGWAIT (seconds between turns),
#        OGONCE=1 (one turn, then exit), OGHOLD (the marker that this helper created PALM/Mesh/use).
cd "$(dirname "$0")"
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
P=${OGPALM:-./vfs/app_card/PALM}
O=$P/Offgrid M=$P/Mesh
HOLD=${OGHOLD:-/tmp/offgrid.hold}
LOG=${OGLOG:-./offgrid.log}
log() { echo "$(date '+%F %T') $*" >> "$LOG"; }   # states only, never a position or a message
clock() { if [ -n "${OGNOW:-}" ]; then read -r now < "$OGNOW"; else now=$(date +%s); fi; }
hm() { date -d "@$1" +%H:%M 2>/dev/null || date -r "$1" +%H:%M 2>/dev/null || echo "--:--"; }   # local hh:mm
num() { case $1 in ''|*[!0-9]*) return 1;; esac; return 0; }
put() { printf '%s\n' "$2" > "$1.tmp" && mv "$1.tmp" "$1"; }   # whole, or not at all
sensed=0 bad=

# the node's report: "T LAT LON ALT PRESS" (- where it has none); fresh: written in the last two minutes
sensors() {
  S_T=0 S_LAT=- S_LON=- S_ALT=0 S_P=-
  [ -f "$M/sensors" ] || return 1
  set -- $(awk -F'|' '$1=="t"{t=$2} $1=="g"&&($2+0!=0||$3+0!=0){la=$2;lo=$3;al=$4}
      $1=="m"&&$3=="pressure"{p=$4} END{print (t?t:0), (la!=""?la:"-"), (lo!=""?lo:"-"), int(al+0), (p!=""?p:"-")}' "$M/sensors")
  S_T=$1 S_LAT=$2 S_LON=$3 S_ALT=$4 S_P=$5
  num "$S_T" && [ "$S_T" -gt 0 ] && [ $((now - S_T)) -le 120 ] && [ $((S_T - now)) -le 120 ]
}
# the state meshd gives our message in PALM/Mesh/msgs ("id|chat|from|state|time|text"), the last one; empty: none
msgstate() {
  [ -f "$M/msgs" ] || return 0
  awk -F'|' -v t="$1" '$2=="c0" && $3=="" { s=$0; for (i = 0; i < 5; i++) s = substr(s, index(s, "|") + 1); if (s == t) st = $4 } END { print st }' "$M/msgs"
}
meshon() { grep -qx 'state on' "$M/status" 2>/dev/null; }

hold() {   # meshd connected while there is work for it
  [ -e "$M/use" ] || { mkdir -p "$M"; : > "$M/use"; }
  [ -e "$HOLD" ] || { : > "$HOLD"; log "holding the node"; }
  if [ $((now - sensed)) -ge 300 ] || [ $sensed -gt $now ]; then echo "sense on" >> "$M/request"; sensed=$now; fi   # MeshCore: report the position
}
release() {
  [ -e "$HOLD" ] || return 0
  rm -f "$HOLD" "$M/use"   # the app, if open, writes use again within 30 s
  sensed=0
  log "node let go"
}

alarmtext() {   # exactly the app's text
  since=$(hm $((END - LEN))) h=$((LEN / 3600))
  if [ "$S_LAT" != - ]; then   # as the app: the node's last report, else PALM/Offgrid/last
    la=$(awk -v v="$S_LAT" 'BEGIN{printf "%.5f", v}') lo=$(awk -v v="$S_LON" 'BEGIN{printf "%.5f", v}') al=$S_ALT at=$S_T
  elif [ -f "$O/last" ] && read -r la lo al at < "$O/last" && num "${at:-x}" && [ "$at" -gt 0 ]; then al=${al%%.*}
  else la=
  fi
  if [ -n "$la" ]; then TEXT="Offgrid alarm: no I'm OK since $since ($h h timer). Last position geo:$la,$lo $al m at $(hm "$at")."
  else TEXT="Offgrid alarm: no I'm OK since $since ($h h timer). Position unknown."; fi
}

timer() {
  END= LEN= ST= SN= TR=
  read -r END LEN ST SN TR < "$O/timer" 2>/dev/null
  if ! num "$END" || ! num "$LEN" || [ "$END" = 0 ] || [ "$LEN" = 0 ]; then
    [ -n "$bad" ] || { log "timer file not readable: left alone"; bad=1; }
    rm -f "$O/awake"; return 1
  fi
  if [ -n "$ST" ]; then   # the first Offgrid's file: its END is off by the zone; the app makes it right when it opens
    [ -n "$bad" ] || { log "timer file of the first Offgrid: left for the app"; bad=1; }
    rm -f "$O/awake"; return 1
  fi
  bad=
  [ -e "$O/awake" ] || : > "$O/awake"
  hold
  # the last good position, for an alarm while the app is closed
  if sensors && [ "$S_LAT" != - ]; then
    lt=0; [ -f "$O/last" ] && read -r _ _ _ lt < "$O/last"
    num "${lt:-x}" || lt=0
    [ $((now - lt)) -ge 600 ] && put "$O/last" "$(awk -v a="$S_LAT" -v b="$S_LON" 'BEGIN{printf "%.5f %.5f", a, b}') $S_ALT $S_T"
  fi
  [ "$now" -ge "$END" ] || return 0
  A_END= SENT=0 TRIES=0 TEXT=
  if [ -f "$O/alarm" ]; then { read -r A_END SENT TRIES; IFS= read -r TEXT; } < "$O/alarm"; fi
  if [ "$A_END" != "$END" ] || [ -z "$TEXT" ] || ! num "$SENT" || ! num "$TRIES"; then
    alarmtext; SENT=0 TRIES=0
    printf 'at %s\nto c0\n%s\n' "$END" "$TEXT" > "$O/sos.tmp" && mv "$O/sos.tmp" "$O/sos"
    log "timer ran out"
    put "$O/alarm" "$END $SENT $TRIES
$TEXT"
  fi
  again=
  if [ "$SENT" != 0 ] && [ "$TRIES" -lt 5 ]; then
    st=$(msgstate "$TEXT")
    { [ "$st" = failed ] && [ $((now - SENT)) -ge 60 ]; } && again=1
    { [ -z "$st" ] && [ $((now - SENT)) -ge 300 ]; } && again=1
  fi
  if { [ "$SENT" = 0 ] || [ -n "$again" ]; } && meshon && [ -f "$O/timer" ]; then   # still there: I'm OK may just have come
    echo "send c0 $TEXT" >> "$M/request"
    TRIES=$((TRIES + 1)) SENT=$now
    put "$O/alarm" "$END $SENT $TRIES
$TEXT"
    log "alarm sent ($TRIES)"
  fi
}

baro() {
  num "${baronext:-x}" || baronext=0
  [ "$now" -ge "$baronext" ] || [ $((baronext - now)) -gt 600 ] || return 0
  sensors || return 0                                # nothing fresh: look again next turn
  case $S_P in -|'') return 0;; esac
  p=$(awk -v v="$S_P" 'BEGIN{x=int(v*10+0.5); if (x>3000 && x<12000) print x}')
  [ -n "$p" ] || return 0
  lastt=0; [ -f "$O/baro" ] && lastt=$(awk 'END{print $1+0}' "$O/baro")
  if [ "$lastt" -gt 0 ] && [ $((now - lastt)) -lt 600 ] && [ "$lastt" -le "$now" ]; then baronext=$((lastt + 600)); return 0; fi
  { [ -f "$O/baro" ] && awk -v n="$now" '$1+43200>n && $1<=n' "$O/baro"; echo "$now $p"; } | tail -n 48 > "$O/baro.tmp" && mv "$O/baro.tmp" "$O/baro"
  baronext=$((now + 600))
}

mkdir -p "$O"; : > "$O/helper"   # there while this helper runs: the app shows that the node is kept, and leaves it to us
trap 'rm -f "$O/helper" "$O/awake"; release; exit 0' TERM INT HUP
[ -n "${OGONCE:-}" ] || pause 5   # mesh.sh empties PALM/Mesh/request when it starts
while :; do
  if [ -f "$O/timer" ] || [ -f "$O/barolog" ]; then
    : > "$O/helper"   # the app sees this helper is here
    clock
    [ -f "$O/timer" ] && timer
    [ -f "$O/timer" ] || rm -f "$O/awake"
    if [ -f "$O/barolog" ]; then hold; baro; elif [ ! -f "$O/timer" ] || [ -n "$bad" ]; then release; fi
  else
    [ -e "$O/awake" ] && rm -f "$O/awake"
    release
  fi
  [ -n "${OGONCE:-}" ] && exit 0
  pause "${OGWAIT:-30}"
done
