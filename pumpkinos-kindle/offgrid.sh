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
#  - Track recording: while PALM/Offgrid/record "START MODE STATE" exists (written by the app; MODE normal or light, STATE rec,
#    pause or stop), the node's own position from PALM/Mesh/fix ("WHEN GOT LAT LON ALT", written by meshd) goes into
#    PALM/Offgrid/track.csv: a first line "start,START", then "unix,lat,lon,alt" (alt may be empty) and "seg,unix" where a new
#    piece starts (after a pause or a gap of over 10 min). A point when moved 25 m, or after 60 s when moved 12 m (the node
#    rounds; standing still writes nothing). A fix older than 2 min is never written, nor one seen before, nor a jump faster than
#    70 m/s (three such in a row that agree with each other are taken: the first was wrong). Lines are appended whole, one write
#    each; a line cut off by a power cut is taken away when the helper starts. 20000 points at most: then every second point of
#    the older half goes. MODE normal keeps the node held and the Kindle awake as the timer does; light only holds the node and
#    lets the Kindle sleep as set (nothing is recorded while it sleeps). STATE stop: the track goes to PALM/Offgrid/tracks/START.csv
#    (the last ten kept; none without a point) and the record file is removed. Every 5 min while recording, the battery's
#    capacity and current_now (OGSYS, read only, "-" if missing) go to PALM/Offgrid/recpower: "start START unix cap cur" first,
#    then "unix cap cur", 48 lines at most. A turn every 5 s while recording.
# Nothing happens and nothing is started while none of these files exists: one look every 30 s.
# Runs on while the screen is locked (no PAUSE_LOCKED): that is when it is needed.
# Tests: OGPALM (the PALM folder), OGNOW (a file with the unix time to use), OGWAIT (seconds between turns),
#        OGONCE=1 (one turn, then exit), OGHOLD (the marker that this helper created PALM/Mesh/use), OGSYS (the battery's
#        sysfs folder), OGRECMAX (points at most), OGRECWAIT (seconds between turns while recording), OGTICK (a file: the
#        number of turns done, written after each).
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
sensed=0 bad= sensegap=300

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
  if [ $((now - sensed)) -ge $sensegap ] || [ $sensed -gt $now ]; then echo "sense on" >> "$M/request"; sensed=$now; fi   # MeshCore: report the position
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

# ------------------------------------------------------------------ track recording
TRMAX=${OGRECMAX:-20000} TRM=25 TRS=60 TRMOVE=12 TRSTALE=120 TRV=70 TRGAP=600
SYS=${OGSYS:-${DEV_BATTERY_DIR:-/sys/class/power_supply/bd71827_bat}}   # DEV_*: device.sh, through run.sh
T=$O/track.csv
tr_s= tr_n=0 tr_t=0 tr_ft=0 tr_la=- tr_lo=- tr_sl=0 tr_seen= tr_rej=0 c_t=0 c_la=- c_lo=- rbad= pwnext=0
recfile() {   # PALM/Offgrid/record: R_S R_M R_ST; false when there is none or it makes no sense
  R_S= R_M= R_ST=
  [ -f "$O/record" ] || return 1
  read -r R_S R_M R_ST < "$O/record" 2>/dev/null
  case $R_M in normal|light) ;; *) R_M=normal;; esac
  if ! num "$R_S" || [ "$R_S" = 0 ] || ! case $R_ST in rec|pause|stop) true;; *) false;; esac; then
    [ -n "$rbad" ] || { log "record file not readable: left alone"; rbad=1; }
    R_ST=; return 1
  fi
  rbad=
}
trload() {   # what track.csv holds: how many points and the last one. A line cut off by a power cut is taken away first.
  tr_s=$R_S tr_n=0 tr_t=0 tr_ft=0 tr_la=- tr_lo=- tr_sl=0 tr_rej=0 c_t=0
  [ -s "$T" ] || return 0
  if [ "$(tail -c 1 "$T" | od -An -tx1 | tr -d ' \n')" != 0a ]; then
    n=$(wc -l < "$T"); head -n "$n" "$T" > "$T.tmp" && mv "$T.tmp" "$T"; log "track: a cut-off line taken away"
  fi
  set -- $(awk -F, '$1~/^[0-9]+$/ && NF==4 && $2~/^-?[0-9]+[.][0-9]+$/ && $3~/^-?[0-9]+[.][0-9]+$/ { n++; t=$1; a=$2; b=$3; sl=0 }
                    $1=="seg" { sl=1 } END { print n+0, (t ? t : 0), (a != "" ? a : "-"), (b != "" ? b : "-"), sl+0 }' "$T")
  tr_n=$1 tr_t=$2 tr_la=$3 tr_lo=$4 tr_sl=$5
}
trkeep() {   # $1: the recording's start. track.csv to tracks/START.csv; the last ten kept; one without a point is dropped
  [ -f "$T" ] || return 0
  k=$(grep -c '^[0-9]' "$T")
  if [ "${k:-0}" -gt 0 ]; then
    mkdir -p "$O/tracks"
    num "$1" || set -- "$now"
    mv "$T" "$O/tracks/$1.csv"
    for f in $(ls "$O/tracks" | grep -E '^[0-9]+[.]csv$' | sort -rn | tail -n +11); do rm -f "$O/tracks/$f"; done
    log "track kept ($k points)"
  else rm -f "$T"; fi
  tr_s=
}
trnew() {   # the file of this recording, its first line "start,START"; one left from another recording is kept first
  first=
  [ -s "$T" ] && read -r first < "$T"
  if [ -s "$T" ] && [ "$first" != "start,$R_S" ]; then trkeep "${first#start,}"; fi
  [ -s "$T" ] || { printf 'start,%s\n' "$R_S" > "$T.tmp" && mv "$T.tmp" "$T"; }
  trload
}
trfix() {   # PALM/Mesh/fix, when it is new and fresh: F_W F_LA F_LO F_AL
  F_W= F_G= F_LA= F_LO= F_AL=
  [ -f "$M/fix" ] || return 1
  read -r F_W F_G F_LA F_LO F_AL < "$M/fix" 2>/dev/null
  num "$F_W" && num "$F_G" || return 1
  case $F_LA$F_LO in *[!0-9.-]*|'') return 1;; esac
  case $F_AL in ''|-|*[!0-9-]*) F_AL=;; esac
  [ "$F_W $F_G" != "$tr_seen" ] || return 1   # seen already: never twice
  tr_seen="$F_W $F_G"
  [ $((now - F_G)) -le $TRSTALE ] && [ $((F_G - now)) -le $TRSTALE ] && [ $((F_G - F_W)) -le $TRSTALE ] && [ $((F_W - F_G)) -le $TRSTALE ]
}
trput() {   # one point, with "seg" first when $1 is seg (and the last line is not one): one write, a whole line or two
  if [ "$1" = seg ] && [ "$tr_sl" = 0 ] && [ "$tr_n" -gt 0 ]; then printf 'seg,%s\n%s,%s,%s,%s\n' "$F_W" "$F_W" "$F_LA" "$F_LO" "$F_AL" >> "$T"
  else printf '%s,%s,%s,%s\n' "$F_W" "$F_LA" "$F_LO" "$F_AL" >> "$T"; fi
  tr_n=$((tr_n + 1)) tr_t=$F_W tr_la=$F_LA tr_lo=$F_LO tr_sl=0 tr_rej=0 c_t=0
  [ "$tr_n" -ge "$TRMAX" ] || return 0
  awk -F, -v h=$((tr_n / 2)) '$1~/^[0-9]+$/ && NF==4 { k++; if (k <= h && k % 2 == 0) next } { print }' "$T" > "$T.tmp" && mv "$T.tmp" "$T"
  tr_n=$(grep -c '^[0-9]' "$T")
  log "track: full, thinned to $tr_n points"
}
record() {
  [ "$tr_s" = "$R_S" ] || trnew
  trfix || return 0
  # the time to measure gaps and speed from: the last fix seen near the track (standing still writes no point), else the last point
  ft=$tr_ft; [ "$ft" -gt "$tr_t" ] 2>/dev/null || ft=$tr_t
  what=$(awk -v t="$F_W" -v a="$F_LA" -v b="$F_LO" -v lt="$tr_t" -v ft="$ft" -v la="$tr_la" -v lb="$tr_lo" -v ct="$c_t" -v ca="$c_la" -v cb="$c_lo" \
             -v m=$TRM -v s=$TRS -v mv=$TRMOVE -v v=$TRV -v gap=$TRGAP '
    function c(x,   x2) { x = x * 3.14159265 / 180; x2 = x * x; return 1 - x2 / 2 + x2 * x2 / 24 - x2 * x2 * x2 / 720 + x2 * x2 * x2 * x2 / 40320 }
    function d2(a1, o1, a2, o2,   dy, dx) { dy = (a2 - a1) * 111195; dx = (o2 - o1) * 111195 * c((a1 + a2) / 2); return dx * dx + dy * dy }
    BEGIN {   # squares of metres: busybox awk may have no sqrt or cos
      if (la == "-" || lt == 0) { print "first"; exit }
      if (t <= lt) { print "old"; exit }
      dd = d2(la, lb, a, b); dt = t - ft; if (dt < 1) dt = 1
      if (dt > gap) { print "gap"; exit }                 # after a long gap (the Kindle slept): a new piece, from anywhere
      if (dd > 100 * 100 && dd > v * v * dt * dt) {      # a jump: taken only when three in a row agree with each other
        if (ct > 0 && t > ct && d2(ca, cb, a, b) <= v * v * (t - ct) * (t - ct)) print "again"; else print "jump"; exit }
      if (dd >= m * m || (t - lt >= s && dd >= mv * mv)) print "add"; else print "skip"
    }')
  case $what in first|gap|add|skip) tr_ft=$F_W;; esac
  case $what in
    first) trput "";;
    gap) trput seg;;
    add) trput "";;
    jump) tr_rej=1 c_t=$F_W c_la=$F_LA c_lo=$F_LO;;
    again) tr_rej=$((tr_rej + 1)) c_t=$F_W c_la=$F_LA c_lo=$F_LO; [ "$tr_rej" -ge 3 ] && { trput seg; tr_ft=$F_W; };;
  esac
}
trpause() {   # paused: the next point starts a new piece ("seg" written now, once)
  [ "$tr_s" = "$R_S" ] || trnew
  [ "$tr_n" -gt 0 ] && [ "$tr_sl" = 0 ] && { printf 'seg,%s\n' "$now" >> "$T"; tr_sl=1; }
  return 0
}
power() {   # every 5 min while recording: the battery, for what recording costs
  first=; [ -f "$O/recpower" ] && read -r first < "$O/recpower"
  if [ "$pwnext" = 0 ]; then   # after a start of this helper: from the file's last line
    case $first in "start $R_S "*) set -- $(tail -n 1 "$O/recpower"); [ "$1" = start ] && shift 2; num "$1" && pwnext=$(($1 + 300));; esac
  fi
  [ "$now" -ge "$pwnext" ] || [ $((pwnext - now)) -gt 300 ] || return 0
  cap=- cur=-
  [ -r "$SYS/capacity" ] && read -r cap < "$SYS/capacity" 2>/dev/null; num "$cap" || cap=-
  [ -r "$SYS/current_now" ] && read -r cur < "$SYS/current_now" 2>/dev/null
  case $cur in ''|-|*[!0-9-]*) cur=-;; esac
  case $first in
    "start $R_S "*) { head -n 1 "$O/recpower"; tail -n +2 "$O/recpower" | tail -n 46; echo "$now $cap $cur"; } > "$O/recpower.tmp";;
    *) echo "start $R_S $now $cap $cur" > "$O/recpower.tmp";;
  esac
  mv "$O/recpower.tmp" "$O/recpower"
  pwnext=$((now + 300))
}

mkdir -p "$O"; : > "$O/helper"   # there while this helper runs: the app shows that the node is kept, and leaves it to us
trap 'rm -f "$O/helper" "$O/awake"; release; exit 0' TERM INT HUP
turns=0
[ -n "${OGONCE:-}${OGTICK:-}" ] || pause 5   # mesh.sh empties PALM/Mesh/request when it starts
while :; do
  R_ST=
  [ -f "$O/record" ] && recfile
  if [ -f "$O/timer" ] || [ -f "$O/barolog" ] || [ -n "$R_ST" ]; then
    : > "$O/helper"   # the app sees this helper is here
    clock
    tmok=
    if [ -f "$O/timer" ] && timer; then tmok=1; fi
    if [ "$R_ST" = stop ]; then trkeep "$R_S"; rm -f "$O/record"; R_ST=; log "recording stopped"; fi
    [ "$R_ST" = pause ] && trpause
    if [ "$R_ST" = rec ]; then
      sensegap=60   # MeshCore: its report every 5 s, asked for again in case the Mesh app said "sense off"
      hold; record; power
      [ "$R_M" = normal ] && { [ -e "$O/awake" ] || : > "$O/awake"; }
    else sensegap=300; fi
    { [ -n "$tmok" ] || { [ "$R_ST" = rec ] && [ "$R_M" = normal ]; }; } || rm -f "$O/awake"
    if [ -f "$O/barolog" ]; then hold; baro; elif [ -z "$tmok" ] && [ "$R_ST" != rec ]; then release; fi
  else
    [ -e "$O/awake" ] && rm -f "$O/awake"
    release
  fi
  [ -n "${OGONCE:-}" ] && exit 0
  [ -n "${OGTICK:-}" ] && { turns=$((turns + 1)); echo "$turns" > "$OGTICK"; }   # tests: a turn is done
  if [ "$R_ST" = rec ]; then pause "${OGRECWAIT:-5}"; else pause "${OGWAIT:-30}"; fi
done
