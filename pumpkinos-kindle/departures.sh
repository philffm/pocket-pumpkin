#!/bin/sh
# departures.sh: the Departures app's helper. Started by run.sh. Live data and timetables come from
# Transitous (api.transitous.org: free, no account, no key; public timetable and real-time feeds).
# Your places are in PALM/Departures/favs, one a line: "category<TAB>stop id<TAB>stop name<TAB>nickname<TAB>key"
# (categories Home, Work, Friend, Travel, Other; the first Home and the first Work are the main ones;
# key names the place's board files). PALM/Departures/tonight: where you sleep, "key<TAB>until (noon tomorrow)".
# The app appends lines to PALM/Departures/request (Windows-1252), <n> counting from 1:
#   find <name or address>  search                      -> found ("id<TAB>name"; an address is "@lat,lon")
#   near <n>                the stops near address n    -> found
#   add <category> <n>      keep the n-th stop found
#   nick <n> <name> | top <n> | remove <n>    your n-th place
#   tonight <n>             sleep at your n-th place (0: at home)
#   board <n>               departures at your n-th place -> board_<key>
#   refresh                 connections to work and to bed -> trip_work, trip_home
#   offline                 the next two days             -> the same names with .off
# A trip file starts "#fetched<TAB>label<TAB>from<TAB>to"; status: "ok HH:MM", "busy ...", "offline" or "error: ...".
# With Home and Work set (and no PALM/Departures/quiet) the connections are refreshed every 5 minutes, for the
# line on Home and on the lock screen.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Departures
API=https://api.transitous.org/api
T=/tmp/departures
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./departures.log; }
status() { echo "$*" > "$D/status"; }
off() { z=$(date +%z); s=${z%????}; h=${z#?}; m=${h#??}; h=${h%??}; echo $(( ${s}1 * (${h#0} * 3600 + ${m#0} * 60) )); }

get() {  # get OUTFILE PATH [name=value ...]: the values are URL-encoded
  o=$1; u=$API$2; shift 2
  n=$#; while [ $n -gt 0 ]; do set -- "$@" --data-urlencode "$1"; shift; n=$((n - 1)); done
  curl -fsS -G -m 60 --compressed -A "palmos-departures/0.1" "$@" -o "$o" "$u" 2>>./departures.log
}
parse() { m=$1; shift; lua ./departures.lua $m 0 "$@" 2>>./departures.log; }   # JSON on stdin
TAB=$(printf '\t')
fav() { sed -n "${1}p" "$D/favs" 2>/dev/null; }                                  # the n-th place
col() { printf '%s\n' "$1" | cut -f"$2"; }
first() { grep "^$1$TAB" "$D/favs" 2>/dev/null | head -n 1; }                    # the main place of a category
byKey() { awk -F'\t' -v k="$1" '$5 == k' "$D/favs" 2>/dev/null | head -n 1; }
now() { date +%s; }   # times in the files are UTC, as TimGetSeconds is: the app shows them in local time
bed() {  # the place you sleep tonight: the chosen one until noon tomorrow, else the main Home
  if [ -s "$D/tonight" ]; then
    IFS="$TAB" read -r k until < "$D/tonight"
    if [ "$(now)" -lt "$until" ] 2>/dev/null; then l=$(byKey "$k"); [ -n "$l" ] && { echo "$l"; return; }; fi
    rm -f "$D/tonight"
  fi
  first Home
}
nick() { n=$(col "$1" 4); [ -n "$n" ] && echo "$n" || col "$1" 3; }

put() {  # put FILE [header fields]: what is in $T.new, headed by the time it was fetched
  f=$1; shift
  { printf '#%s' "$(now)"; for h; do printf '\t%s' "$h"; done; echo; cat $T.new; } > "$D/.new" && mv "$D/.new" "$D/$f"
}
board() {  # board PLACE SUFFIX COUNT
  id=$(col "$1" 2); [ -n "$id" ] || return 0
  get $T.json /v5/stoptimes "stopId=$id" "n=$3" || return 1
  parse board < $T.json > $T.new && put "board_$(col "$1" 5)$2"
}
plan() {  # plan FROM TO [name=value ...]: connections from one place to another, into stdout
  a=$(col "$1" 2); b=$(col "$2" 2); shift 2
  get $T.json /v5/plan "fromPlace=$a" "toPlace=$b" "$@" || return 1
  parse plan < $T.json
}
ends() {  # ends work|home: sets A (from), B (to), L (label); false if there is no such trip
  W=$(first Work); S=$(bed); H=$(first Home)
  [ -n "$W" ] && [ -n "$S" ] || return 1
  if [ $1 = work ]; then A=$S; B=$W; L="To work"
  else A=$W; B=$S; if [ "$S" = "$H" ]; then L="Home"; else L="Tonight"; fi; fi
  [ "$(col "$A" 2)" != "$(col "$B" 2)" ]
}

refresh() {  # the connections of the two trips
  for d in work home; do
    if ! ends $d; then rm -f "$D/trip_$d" "$D/trip_$d.off"; continue; fi
    plan "$A" "$B" numItineraries=5 > $T.new || { status offline; return 1; }
    put trip_$d "$L" "$(nick "$A")" "$(nick "$B")"
  done
  status "ok $(date +%H:%M)"
}

offline() {
  [ -s "$D/favs" ] || { status "error: add a place first"; return; }
  status "busy saving timetables"
  tomorrow=$(date -u -d "@$(( $(date +%s) + 86400 ))" +%Y-%m-%dT%H:%M:00Z)
  for d in work home; do
    ends $d || continue
    { plan "$A" "$B" searchWindow=86400 numItineraries=60 && plan "$A" "$B" searchWindow=86400 numItineraries=60 "time=$tomorrow"; } > $T.new || { status offline; return; }
    put trip_$d.off "$L" "$(nick "$A")" "$(nick "$B")"
  done
  n=$(grep -c . "$D/favs"); i=1
  while [ $i -le "$n" ]; do
    status "busy saving timetables $i of $n"
    board "$(fav $i)" .off 1000 || { status offline; return; }
    i=$((i + 1))
  done
  status "ok $(date +%H:%M) saved (connections 2 days, busy stops less)"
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
add() {  # add CATEGORY N
  line=$(sed -n "${2}p" "$D/found" 2>/dev/null); id=$(col "$line" 1)
  case $id in ''|@*) return;; esac
  name=$(col "$line" 2); name=${name% (* m)}
  key=$(printf %s "$id" | cksum | cut -d' ' -f1)
  { grep -v "$TAB$key\$" "$D/favs" 2>/dev/null; printf '%s\t%s\t%s\t\t%s\n' "$1" "$id" "$name" "$key"; } > "$D/.new" && mv "$D/.new" "$D/favs"
  rm -f "$D/found"
  refresh
}
change() {  # change nick|top|remove N [text]
  l=$(fav $2); [ -n "$l" ] || return
  case $1 in
    nick) t=$(printf %s "$3" | tr -d '\t' | cut -c1-24)
          N=$2 T_="$t" awk -F'\t' 'BEGIN { OFS = "\t" } NR == ENVIRON["N"] { $4 = ENVIRON["T_"] } { print }' "$D/favs" > "$D/.new";;
    top) { echo "$l"; sed "${2}d" "$D/favs"; } > "$D/.new";;
    remove) sed "${2}d" "$D/favs" > "$D/.new"; rm -f "$D/board_$(col "$l" 5)" "$D/board_$(col "$l" 5).off";;
  esac
  mv "$D/.new" "$D/favs"
  rm -f "$D"/trip_*
  refresh
}
tonight() {  # tonight N (0: home again)
  if [ "$1" = 0 ]; then rm -f "$D/tonight"
  else l=$(fav $1); [ -n "$l" ] || return
    t=$(( $(now) + $(off) )); printf '%s\t%s\n' "$(col "$l" 5)" $(( (t / 86400 + 1) * 86400 + 43200 - $(off) )) > "$D/tonight"; fi
  rm -f "$D"/trip_*
  refresh
}

mkdir -p "$D"; rm -f "$D/request"
last=0 pruned=0
while :; do
  [ $(( $(date +%s) - pruned )) -ge 300 ] && { prune; pruned=$(date +%s); }
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r verb a rest; do
      case $verb in nick) ;; find) ;; *) case $a in *[!0-9]*) case $verb in add) ;; *) continue;; esac;; esac;; esac
      case $verb in
        find) find_places "$a${rest:+ $rest}";;
        near) near "$a";;
        add) case "$a $rest" in "Home "[1-9]|"Work "[1-9]|"Friend "[1-9]|"Travel "[1-9]|"Other "[1-9]) add "$a" "$rest";; esac;;
        nick) case $a in *[!0-9]*|'') ;; *) change nick "$a" "$rest";; esac;;
        top|remove) change $verb "$a";;
        tonight) tonight "$a";;
        board) [ -n "$a" ] && { board "$(fav $a)" "" 14 && status "ok $(date +%H:%M)" || status offline; };;
        refresh) refresh; last=$(date +%s);;
        offline) offline;;
      esac
    done < "$D/request.run"
    rm -f "$D/request.run"
  elif [ -s "$D/favs" ] && [ ! -e "$D/quiet" ] && [ $(( $(date +%s) - last )) -ge 300 ] && ! { [ -e ./vfs/app_card/PALM/asleep ] && [ -e ./vfs/app_card/PALM/powersave ]; }; then
    [ -n "$(first Work)" ] && refresh; last=$(date +%s)
  fi
  sleep 2
done
