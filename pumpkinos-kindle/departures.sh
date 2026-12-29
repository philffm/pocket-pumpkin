#!/bin/sh
# departures.sh: the Departures app's helper. Started by run.sh. Live data and timetables come from
# Transitous (api.transitous.org: free, no account, no key; public timetable and real-time feeds).
# Your places are in PALM/Departures/favs, one a line:
#   "labels<TAB>stop id<TAB>stop name<TAB>nickname<TAB>key<TAB>lat,lon"
# (labels: any, comma separated; the first place labelled Home and the first labelled Work are the main ones; key
# names the place's files). PALM/Departures/here: the key of the place you are at (none: the main Home).
# PALM/Departures/next: "key<TAB>until", where your calendar sends you next (the app writes it).
# Only what is asked for is fetched. The app appends lines to PALM/Departures/request (Windows-1252), <n> from 1:
#   find <name or address>  search                      -> found ("id<TAB>name<TAB>lat,lon"; an address: "@lat,lon")
#   near <n>                the stops near address n    -> found
#   add <n> [labels]        keep the n-th stop found
#   labels <n> [labels]     the labels of your n-th place
#   nick <n> <name> | top <n> | remove <n>    your n-th place
#   here <n>                you are at your n-th place (0: automatic)
#   route <n> <leaves> <line>   the stops of the service on row <leaves> <line> of the board of place n -> route
#   live <n>                    the vehicles moving around place n now (a box of about 4.5 km), placed on their way by the time -> live
#   net <n>                     the suburban, underground and tram network around place n -> net_<key>
#   netlive <n>                 where its trains and trams are now, placed on that network -> net_live
#   netdest <n> <x> <y> <line>  where the one at x y on that plan is going -> net_dest
#   trip <n> [epoch]        from here to your n-th place, or arriving there by then -> trip_<key>
#   go <n> [epoch]          from here to the n-th thing found, without keeping it -> go, trip_go
#   again                   the same once more ("keep": add it to your places, under Other)
#   board <n>               departures at your n-th place -> board_<key>
#   refresh                 the line for Home and the lock screen -> trip_next
#   offline                 the next two days from here -> the same names with .off
# A trip file starts "#fetched<TAB>label<TAB>from<TAB>to"; status: "ok HH:MM", "busy ...", "offline" or "error: ...".
# The line goes from here to the calendar's next place, else to Work, else (you are there) to Home; it is
# fetched again only when its first departure has left or it is half an hour old (never more than every
# 5 minutes; not at all while PALM/Departures/quiet exists).
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Departures
API=https://api.transitous.org/api
T=/tmp/departures
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./departures.log; }
status() { echo "$*" > "$D/status"; }
get() {  # get OUTFILE PATH [name=value ...]: the values are URL-encoded
  o=$1; u=$API$2; shift 2
  gn=$#; while [ $gn -gt 0 ]; do set -- "$@" --data-urlencode "$1"; shift; gn=$((gn - 1)); done   # not n: callers count with it
  curl -fsS -G -m 60 --compressed -A "palmos-departures/0.1 (+https://github.com/philffm/pocket-pumpkin)" "$@" -o "$o" "$u" 2>>./departures.log
}
# the app writes PALM/Departures/utf8 when it shows UTF-8 (Unicode plug-in)
parse() { m=$1; shift; u=0; [ -f "$D/utf8" ] && u=1; DEP_UTF8=$u lua ./departures.lua $m 0 "$@" 2>>./departures.log; }   # JSON on stdin
latin() { if [ -f "$D/utf8" ]; then parse latin; else cat; fi; }   # for Home and the lock screen: no plug-in there
latinfile() { [ -f "$D/utf8" ] || return 0; latin < "$1" > "$D/.latin" && mv "$D/.latin" "$1"; }
TAB=$(printf '\t')
fav() { sed -n "${1}p" "$D/favs" 2>/dev/null; }                                  # the n-th place
col() { printf '%s\n' "$1" | cut -f"$2"; }
first() { L_="$1" awk -F'\t' 'index("," $1 ",", "," ENVIRON["L_"] ",")' "$D/favs" 2>/dev/null | head -n 1; }   # the main place with a label
byKey() { awk -F'\t' -v k="$1" '$5 == k' "$D/favs" 2>/dev/null | head -n 1; }
now() { date +%s; }   # times in the files are UTC, as TimGetSeconds is: the app shows them in local time
hereplace() {  # where you are: the chosen place, else the main Home
  if [ -s "$D/here" ]; then l=$(byKey "$(head -n 1 "$D/here")"); [ -n "$l" ] && { echo "$l"; return; }; rm -f "$D/here"; fi
  first Home
}
# travelling: you are at a place labelled Travel, or more than about 150 km from Work: no way to work or home is
# suggested then (only where the calendar sends you)
away() {  # away HERE-LINE WORK-LINE
  case ",$(col "$1" 1)," in *,Travel,*) return 0;; esac
  awk -v a="$(col "$1" 6)" -v b="$(col "$2" 6)" 'BEGIN { if (split(a, p, ",") < 2 || split(b, q, ",") < 2) exit 1
    r = (p[1] + q[1]) / 2 * 0.0174533; c = 1 - r * r / 2 + r * r * r * r / 24 - r * r * r * r * r * r / 720   # cos: not every awk has it
    y = (p[1] - q[1]) * 111; x = (p[2] - q[2]) * 111 * c; exit !(x * x + y * y > 22500) }'
}
dest() {  # dest HERE-LINE: where the line on Home leads from there
  if [ -s "$D/next" ]; then
    IFS="$TAB" read -r k until < "$D/next"
    if [ "$(now)" -lt "$until" ] 2>/dev/null; then l=$(byKey "$k"); [ -n "$l" ] && [ "$(col "$l" 2)" != "$(col "$1" 2)" ] && { echo "$l"; return; }; fi
  fi
  w=$(first Work); away "$1" "$w" && return
  [ -n "$w" ] && [ "$(col "$w" 2)" != "$(col "$1" 2)" ] && { echo "$w"; return; }
  h=$(first Home); [ -n "$h" ] && [ "$(col "$h" 2)" != "$(col "$1" 2)" ] && echo "$h"
}
short() { nick "$1" | sed 's/ *[,(].*//' | latin | cut -c1-12; }
nick() { n=$(col "$1" 4); [ -n "$n" ] && echo "$n" || col "$1" 3; }

put() {  # put FILE [header fields]: what is in $T.new, headed by the time it was fetched
  f=$1; shift
  { printf '#%s' "${AT:-$(now)}"; for h; do printf '\t%s' "$h"; done; echo; cat $T.new; } > "$D/.new" && mv "$D/.new" "$D/$f"
  case $f in trip_next*) latinfile "$D/$f";; esac
  case $f in trip_*.off) ;; trip_*) cp $T.legs "$D/$f.legs" 2>/dev/null;; esac   # the connections' legs
  case $f in board_*.off) ;; board_*) cp $T.ids "$D/$f.ids" 2>/dev/null;; esac    # the trip ids of the rows (the route view)
}
board() {  # board PLACE SUFFIX COUNT
  id=$(col "$1" 2); [ -n "$id" ] || return 0
  # from ten minutes ago: what has just left is on the board too (in gray)
  get $T.json /v5/stoptimes "stopId=$id" "n=$3" "time=$(date -u -d "@$(( $(now) - 600 ))" +%Y-%m-%dT%H:%M:%SZ)" || return 1
  rm -f $T.ids; parse board $T.ids < $T.json > $T.new && put "board_$(col "$1" 5)$2"
}
route() {  # route N LEAVES LINE: the stops of one service of the board of place N (live boards only: they know the trip)
  b=$(fav "$1"); [ -n "$b" ] || return 1
  id=$(awk -F'\t' -v t="$2" -v l="$3" '$1 == t && $2 == l { print $3; exit }' "$D/board_$(col "$b" 5).ids" 2>/dev/null)
  rm -f "$D/route"
  [ -n "$id" ] || { status "error: no route known for this one"; return 1; }
  get $T.json /v5/trip "tripId=$id" || { status offline; return 1; }
  parse route < $T.json > $T.new
  [ -s $T.new ] || { status "error: no route known for this one"; return 1; }
  put route "$2" "$3" && status "ok $(date +%H:%M)"
}
follow() {  # follow N LEAVES LINE: the vehicles around one departure of the board of place N, where that one is now
  b=$(fav "$1"); [ -n "$b" ] || return 1
  id=$(awk -F'\t' -v t="$2" -v l="$3" '$1 == t && $2 == l { print $3; exit }' "$D/board_$(col "$b" 5).ids" 2>/dev/null)
  [ -n "$id" ] || { status "error: its way is not known"; return 1; }
  get $T.json /v5/trip "tripId=$id" || { status offline; return 1; }
  n=$(now)
  leaves=$2 line=$3
  parse route < $T.json > $T.new && [ -s $T.new ] && put route "$leaves" "$line"   # the stops are on the screen first
  set -- $(parse where "$n" < $T.json)
  [ $# = 3 ] || { status "error: its position is not known"; return 1; }
  lat=$1 lon=$2 state=$3
  # the first time, the position alone (its state in lower case): the vehicles follow
  [ -f "$D/live" ] || { : > $T.new; put live "$lat" "$lon" "$(echo "$state" | tr RWE rwe)"; status "busy the map"; }
  set -- $(awk -v a="$lat" -v o="$lon" 'BEGIN { printf "%.4f %.4f %.4f %.4f", a - 0.02, o - 0.032, a + 0.02, o + 0.032 }')
  get $T.json /v1/map/trips "min=$1,$2" "max=$3,$4" "startTime=$(date -u -d "@$n" +%Y-%m-%dT%H:%M:%SZ)" "endTime=$(date -u -d "@$(( n + 120 ))" +%Y-%m-%dT%H:%M:%SZ)" zoom=14 || { status offline; return 1; }
  parse live "$n" "$1" "$2" "$3" "$4" "$id" < $T.json > $T.new && AT=$n && put live "$lat" "$lon" "$state" && status "ok $(date +%H:%M)"
  AT=
}
network() {  # network N: the rail network around place N, into the file "net_<its key>" (kept for offline use)
  b=$(fav "$1"); [ -n "$b" ] || return 1
  ll=$(col "$b" 6); lat=${ll%%,*}; lon=${ll#*,}
  [ -n "$lat" ] && [ "$lat" != "$ll" ] || { status "error: this place has no position"; return 1; }
  status "busy the network"
  set -- $(awk -v a="$lat" -v o="$lon" 'BEGIN { printf "%.3f %.3f %.3f %.3f", a - 0.065, o - 0.13, a + 0.065, o + 0.13 }')
  # ten minutes of the next working day at about nine in the morning there (15 degrees east is an hour earlier):
  # every line runs then, and ten minutes hold nearly every stretch
  d=$(( $(now) + 86400 ))
  while [ "$(date -u -d "@$d" +%u)" -ge 6 ]; do d=$(( d + 86400 )); done
  s=$(awk -v d="$d" -v o="$lon" 'BEGIN { printf "%d", d - d % 86400 + 9 * 3600 - o * 240 }')
  get $T.json /v1/map/trips "min=$1,$2" "max=$3,$4" "startTime=$(date -u -d "@$s" +%Y-%m-%dT%H:%M:%SZ)" "endTime=$(date -u -d "@$(( s + 600 ))" +%Y-%m-%dT%H:%M:%SZ)" zoom=14 || { status offline; return 1; }
  status "busy drawing the network"
  parse net "$lat" "$lon" < $T.json > $T.new; ok=$?
  rm -f $T.json
  [ $ok = 0 ] && [ -s $T.new ] || { status "error: no rail lines found here"; return 1; }
  put "net_$(col "$b" 5)" && status "ok $(date +%H:%M)"
}
netlive() {  # netlive N: where the trains and trams of place N's network are now, in the network's own coordinates
  b=$(fav "$1"); [ -n "$b" ] || return 1
  ll=$(col "$b" 6); lat=${ll%%,*}; lon=${ll#*,}; key=$(col "$b" 5)
  c=$(awk -F'\t' '$1 == "C" { print $2, $3 }' "$D/net_$key" 2>/dev/null)
  [ -n "$c" ] || { network "$1" || return 1; c=$(awk -F'\t' '$1 == "C" { print $2, $3 }' "$D/net_$key"); }
  set -- $(awk -v a="$lat" -v o="$lon" 'BEGIN { printf "%.3f %.3f %.3f %.3f", a - 0.065, o - 0.13, a + 0.065, o + 0.13 }') $c
  n=$(now)
  get $T.json /v1/map/trips "min=$1,$2" "max=$3,$4" "startTime=$(date -u -d "@$n" +%Y-%m-%dT%H:%M:%SZ)" "endTime=$(date -u -d "@$(( n + 120 ))" +%Y-%m-%dT%H:%M:%SZ)" zoom=14 || { status offline; return 1; }
  parse live "$n" "$1" "$2" "$3" "$4" "" rail "$5" "$6" "$D/net_ids" < $T.json > $T.new
  rm -f $T.json
  AT=$n; put net_live "$key" && status "ok $(date +%H:%M)"; AT=
}
netdest() {  # netdest X Y LINE: where the vehicle of the plan at X Y ends, into "net_dest" (headed by X, Y and LINE)
  rm -f "$D/net_dest"
  id=$(awk -F'\t' -v x="$1" -v y="$2" -v l="$3" '$1 == x && $2 == y && $3 == l { print $4; exit }' "$D/net_ids" 2>/dev/null)
  [ -n "$id" ] || return 1
  get $T.json /v1/trip "tripId=$id" || { status offline; return 1; }
  parse dest < $T.json > $T.new
  rm -f $T.json
  [ -s $T.new ] || { status "error: its destination is not known"; return 1; }
  put net_dest "$1" "$2" "$3" && status "ok $(date +%H:%M)"
}
live() {  # live N: the vehicles moving around place N right now, into the file "live" (headed by the time, the place's lat and lon)
  b=$(fav "$1"); [ -n "$b" ] || return 1
  ll=$(col "$b" 6); lat=${ll%%,*}; lon=${ll#*,}
  [ -n "$lat" ] && [ "$lat" != "$ll" ] || { status "error: this place has no position"; return 1; }
  set -- $(awk -v a="$lat" -v o="$lon" 'BEGIN { printf "%.4f %.4f %.4f %.4f", a - 0.02, o - 0.032, a + 0.02, o + 0.032 }')   # south west north east, about 4.5 x 4.5 km
  n=$(now)
  get $T.json /v1/map/trips "min=$1,$2" "max=$3,$4" "startTime=$(date -u -d "@$n" +%Y-%m-%dT%H:%M:%SZ)" "endTime=$(date -u -d "@$(( n + 120 ))" +%Y-%m-%dT%H:%M:%SZ)" zoom=14 || { status offline; return 1; }
  parse live "$n" "$1" "$2" "$3" "$4" < $T.json > $T.new && AT=$n && put live "$lat" "$lon" && status "ok $(date +%H:%M)"
  AT=
}
plan() {  # plan FROM TO [name=value ...]: connections from one place to another, into stdout
  a=$(col "$1" 2); b=$(col "$2" 2); shift 2
  get $T.json /v5/plan "fromPlace=$a" "toPlace=$b" "$@" || return 1
  parse plan "$T.legs" < $T.json
}
refresh() {  # the one trip the line on Home shows
  A=$(hereplace); B=$(dest "$A")
  if [ -z "$A" ] || [ -z "$B" ]; then rm -f "$D/trip_next" "$D/trip_next.off"; return; fi
  plan "$A" "$B" numItineraries=4 > $T.new || { status offline; return 1; }
  L="To $(short "$B")"; [ "$(col "$A" 2)" = "$(col "$(first Home)" 2)" ] || L="$(short "$A") > $(short "$B")"
  put trip_next "$L" "$(nick "$A")" "$(nick "$B")"
  status "ok $(date +%H:%M)"
}
trip() {  # trip N [epoch]: from here to your n-th place
  A=$(hereplace); B=$(fav $1); [ -n "$A" ] && [ -n "$B" ] || return
  k=$(col "$B" 5)
  if [ -n "$2" ]; then plan "$A" "$B" numItineraries=4 arriveBy=true "time=$(date -u -d "@$2" +%Y-%m-%dT%H:%M:00Z)" > $T.new || { status offline; return 1; }; k=${k}_by
  else plan "$A" "$B" numItineraries=5 > $T.new || { status offline; return 1; }; fi
  put "trip_$k" "To $(short "$B")" "$(nick "$A")" "$(nick "$B")"
  status "ok $(date +%H:%M)"
}
go() {  # go N [epoch]: the n-th thing found becomes $D/go, then the way there
  line=$(sed -n "${1}p" "$D/found" 2>/dev/null); [ -n "$line" ] || return
  printf '%s\n%s\n' "$line" "$2" > "$D/go"
  again
}
again() {
  line=$(sed -n 1p "$D/go" 2>/dev/null); by=$(sed -n 2p "$D/go" 2>/dev/null); A=$(hereplace)
  [ -n "$line" ] && [ -n "$A" ] || return
  to=$(col "$line" 1); to=${to#@}
  B=$(printf 'Other\t%s\t%s\t' "$to" "$(col "$line" 2)")
  if [ -n "$by" ] && [ "$by" != 0 ]; then plan "$A" "$B" numItineraries=5 arriveBy=true "time=$(date -u -d "@$by" +%Y-%m-%dT%H:%M:00Z)" > $T.new || { status offline; return 1; }
  else plan "$A" "$B" numItineraries=5 > $T.new || { status offline; return 1; }; fi
  put trip_go "To $(short "$B")" "$(nick "$A")" "$(col "$line" 2)"
  status "ok $(date +%H:%M)"
}
keep() {  # the stop in $D/go into your places
  line=$(sed -n 1p "$D/go" 2>/dev/null); id=$(col "$line" 1)
  case $id in ''|@*) return;; esac
  key=$(printf %s "$id" | cksum | cut -d' ' -f1)
  { awk -F'\t' -v k="$key" '$5 != k' "$D/favs" 2>/dev/null; printf '\t%s\t%s\t\t%s\t%s\n' "$id" "$(col "$line" 2)" "$key" "$(col "$line" 3)"; } > "$D/.new" && mv "$D/.new" "$D/favs"
  status "ok $(date +%H:%M) kept"
}
due() {  # does the line on Home need fetching again?
  [ -s "$D/trip_next" ] || return 0
  at=$(sed -n '1s/^#\([0-9]*\).*/\1/p' "$D/trip_next"); leaves=$(sed -n 2p "$D/trip_next" | cut -f1)
  [ $(( $(now) - ${at:-0} )) -ge 1800 ] || [ "${leaves:-0}" -lt "$(now)" ]
}

locate() {  # places kept without coordinates (from before the map): ask once
  n=$(grep -c . "$D/favs" 2>/dev/null); i=1
  while [ $i -le "${n:-0}" ]; do
    l=$(fav $i)
    if [ -z "$(col "$l" 6)" ] && get $T.json /v5/stoptimes "stopId=$(col "$l" 2)" n=1; then
      c=$(parse pos < $T.json)
      [ -n "$c" ] && N=$i C_="$c" awk -F'\t' 'BEGIN { OFS = "\t" } NR == ENVIRON["N"] { $6 = ENVIRON["C_"] } { print }' "$D/favs" > "$D/.new" && mv "$D/.new" "$D/favs"
    fi
    i=$((i + 1))
  done
}

offline() {
  [ -s "$D/favs" ] || { status "error: add a place first"; return; }
  status "busy saving timetables"
  tomorrow=$(date -u -d "@$(( $(date +%s) + 86400 ))" +%Y-%m-%dT%H:%M:00Z)
  A=$(hereplace); n=$(grep -c . "$D/favs"); i=1
  while [ $i -le "$n" ]; do
    status "busy saving timetables $i of $n"
    B=$(fav $i)
    if [ "$(col "$A" 2)" != "$(col "$B" 2)" ]; then
      { plan "$A" "$B" searchWindow=86400 numItineraries=60 && plan "$A" "$B" searchWindow=86400 numItineraries=60 "time=$tomorrow"; } > $T.new || { status offline; return; }
      put "trip_$(col "$B" 5).off" "To $(short "$B")" "$(nick "$A")" "$(nick "$B")"
      [ "$(col "$B" 2)" = "$(col "$(dest "$A")" 2)" ] && { cp "$D/trip_$(col "$B" 5).off" "$D/trip_next.off"; latinfile "$D/trip_next.off"; }
    fi
    board "$B" .off 1000 || { status offline; return; }
    i=$((i + 1))
  done
  status "ok $(date +%H:%M) saved (2 days, busy stops less)"
  log "timetables saved"
}

prune() {  # drop the saved departures that have left, so that the readers start at now
  t=$(date +%s)
  for f in "$D"/*.off; do
    [ -f "$f" ] || continue
    awk -F'\t' -v t="$t" '/^#/ || $1 + 30 >= t' "$f" > "$D/.new" && mv "$D/.new" "$f"
  done
}

find_places() {  # find_places NAME-OR-ADDRESS
  status "busy searching"
  q=$(printf %s "$1" | parse utf8)   # the Kindle's iconv has no Windows-1252
  get $T.json /v1/geocode "text=$q" language=de || { status offline; return; }
  parse find < $T.json > "$D/found"
  status "ok $(date +%H:%M)"
}
near() {  # near N: the stops around the n-th found address
  id=$(sed -n "${1}p" "$D/found" 2>/dev/null | cut -f1); case $id in @*) ;; *) return;; esac
  status "busy looking for stops"
  c=${id#@}
  get $T.json /v1/reverse-geocode "place=$c" type=STOP || { status offline; return; }
  parse near "${c%,*}" "${c#*,}" < $T.json > "$D/found"
  status "ok $(date +%H:%M)"
}
add() {  # add N LABELS
  line=$(sed -n "${1}p" "$D/found" 2>/dev/null); id=$(col "$line" 1); tags=$(printf %s "$2" | tr -d '\t' | cut -c1-60)
  case $id in ''|@*) return;; esac
  name=$(col "$line" 2); name=${name% (* m)}
  key=$(printf %s "$id" | cksum | cut -d' ' -f1)
  { awk -F'\t' -v k="$key" '$5 != k' "$D/favs" 2>/dev/null; printf '%s\t%s\t%s\t\t%s\t%s\n' "$tags" "$id" "$name" "$key" "$(col "$line" 3)"; } > "$D/.new" && mv "$D/.new" "$D/favs"
  rm -f "$D/found"
  locate
  refresh
}
change() {  # change nick|labels|top|remove N [text]
  l=$(fav $2); [ -n "$l" ] || return
  case $1 in
    nick) t=$(printf %s "$3" | tr -d '\t' | cut -c1-24)
          N=$2 T_="$t" awk -F'\t' 'BEGIN { OFS = "\t" } NR == ENVIRON["N"] { $4 = ENVIRON["T_"] } { print }' "$D/favs" > "$D/.new";;
    labels) t=$(printf %s "$3" | tr -d '\t' | cut -c1-60)
          N=$2 T_="$t" awk -F'\t' 'BEGIN { OFS = "\t" } NR == ENVIRON["N"] { $1 = ENVIRON["T_"] } { print }' "$D/favs" > "$D/.new";;
    top) { echo "$l"; sed "${2}d" "$D/favs"; } > "$D/.new";;
    remove) sed "${2}d" "$D/favs" > "$D/.new"; rm -f "$D/board_$(col "$l" 5)" "$D/board_$(col "$l" 5).off";;
  esac
  mv "$D/.new" "$D/favs"
  rm -f "$D"/trip_*
  refresh
}
here() {  # here N (0: automatic)
  if [ "$1" = 0 ]; then rm -f "$D/here"
  else l=$(fav $1); [ -n "$l" ] || return; col "$l" 5 > "$D/here"; fi
  rm -f "$D"/trip_*
  refresh
}

mkdir -p "$D"; rm -f "$D/request" "$D/tonight" "$D"/trip_work* "$D"/trip_home*   # the last two: the first version's
locate
last=0 pruned=0
while :; do
  [ $(( $(date +%s) - pruned )) -ge 300 ] && { prune; pruned=$(date +%s); }
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r verb a rest; do
      case $verb in find) ;; *) case $a in *[!0-9]*) continue;; esac;; esac
      case $verb in
        find) find_places "$a${rest:+ $rest}";;
        near) near "$a";;
        add) [ -n "$a" ] && add "$a" "$rest";;
        nick|labels) [ -n "$a" ] && change $verb "$a" "$rest";;
        top|remove) change $verb "$a";;
        here) here "$a";;
        trip) trip "$a" "$(printf %s "$rest" | tr -cd 0-9)";;
        go) go "$a" "$(printf %s "$rest" | tr -cd 0-9)";;
        again) again;;
        keep) keep;;
        live) [ -n "$a" ] && live "$a";;
        net) [ -n "$a" ] && network "$a";;
        netlive) [ -n "$a" ] && netlive "$a";;
        netdest) [ -n "$a" ] && { r=${rest#* }; netdest "${rest%% *}" "${r%% *}" "${r#* }"; };;   # <n> <x> <y> <line>
        route) [ -n "$a" ] && route "$a" "${rest%% *}" "${rest#* }";;
        follow) [ -n "$a" ] && follow "$a" "${rest%% *}" "${rest#* }";;
        board) [ -n "$a" ] && { board "$(fav $a)" "" 100 && status "ok $(date +%H:%M)" || status offline; };;
        refresh) refresh; last=$(date +%s);;
        offline) offline;;
      esac
    done < "$D/request.run"
    rm -f "$D/request.run"
  elif [ -s "$D/favs" ] && [ ! -e "$D/quiet" ] && [ $(( $(date +%s) - last )) -ge 300 ] && due && ! { [ -e ./vfs/app_card/PALM/asleep ] && [ -e ./vfs/app_card/PALM/powersave ]; }; then
    refresh; last=$(date +%s)
  fi
  pause 2
done
