#!/bin/sh
# maps.sh: map packs for the Offgrid app, from a catalog on the internet (Region > Get maps). Started by run.sh.
# The catalog (store/maps.txt of the repo, Windows-1252), # lines are comments, two kinds of line:
#   id|Name|bytes|sha256|url|files   a ready-made pack: a plain tarball of the files named (tools/osmpack/make_catalog.py)
#   id|Name|bytes|osm|url|bbox       an OpenStreetMap extract (.osm.gz, e.g. from download.bbbike.org) that the Kindle
#                                    downloads and makes into a pack itself with bin/mapbuild (tools/mapbuild); bytes: about
#                                    how big the download is (0: ask the server), bbox: "minlat,minlon,maxlat,maxlon" or empty
#                                    (for the list only; the pack takes the extract's own). Older helpers skip these lines.
# The app writes lines to PALM/Offgrid/mapreq:
#   list          fetch the catalog again (kept in PALM/Offgrid/mapcat.txt) and write maplist
#   get <id>      download that pack, check its size and SHA-256, unpack it to PALM/Offgrid/maps/<id>/, delete the tarball;
#                 for an "osm" line: build it (below), unless it is installed
#   build <id>    for an "osm" line: download the extract (Wi-Fi only), check the room on the card and the free memory,
#                 make the pack from it with bin/mapbuild (gzip -dc | mapbuild, a few minutes, offline) into
#                 maps/.<id>.new, then move it in place; the extract and the work files are deleted, also when it fails
#   remove <id>   delete PALM/Offgrid/maps/<id>/
#   stop          stop a download or a build that runs (all it made is deleted)
# and reads PALM/Offgrid/mapstatus, one line: "idle", "busy list", "busy get <id> <percent, in steps of 5>",
# "busy get <id> <percent> build" (a build: the download is 0 to 50, making the pack 50 to 100),
# "busy check <id>", "ok <text>", "error: <text>"; and PALM/Offgrid/maplist, "id|Name|bytes|state" per pack, state:
# new (not on the Kindle), have (installed, this version or one copied by hand), update (installed, the catalog has
# another), local (on the Kindle, not in the catalog; bytes: what it takes on the card).
# Network only over Wi-Fi (the catalog too): no download when Wi-Fi is off or not connected, nor on a mobile link.
# A download that stops, a wrong size or SHA-256, or a tarball holding anything but the files named: nothing is
# installed and the part fetched is deleted. An installed pack is replaced only once the new one is unpacked and checked.
# The catalog's address: PALM/Offgrid/mapsurl (one line) if it is there, else the repo's store/maps.txt on GitHub.
# Only answers the app: holds while the screen is locked (PAUSE_LOCKED).
# Tests: MAPS_PALM (the PALM folder), MAPS_URL (the catalog), MAPS_WIFI (1: there, 0: not), MAPS_ONCE=1 (one turn),
#        MAPS_LOG, MAPS_STALL (seconds below 1 KB/s before a download counts as stopped, default 60),
#        MAPS_MAPBUILD (the builder, default ./bin/mapbuild), MAPS_FREEKB / MAPS_MEMKB (room on the card, free memory).
cd "$(dirname "$0")"
export LC_ALL=C
PAUSE_LOCKED=1
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
P=${MAPS_PALM:-./vfs/app_card/PALM}
O=$P/Offgrid
MD=$O/maps REQ=$O/mapreq ST=$O/mapstatus LIST=$O/maplist CAT=$O/mapcat.txt
LOG=${MAPS_LOG:-./maps.log}
UA='pocket-pumpkin-Offgrid/1.0'
STALL=${MAPS_STALL:-60}
MB=${MAPS_MAPBUILD:-./bin/mapbuild}
log() { echo "$(date '+%F %T') $*" >> "$LOG"; }   # states only: no addresses
status() { [ "$*" = "$cur" ] && return 0; cur=$*; echo "$*" > "$ST.tmp" && mv "$ST.tmp" "$ST"; }
cur=
num() { case $1 in ''|*[!0-9]*) return 1;; esac; return 0; }
okid() { case $1 in ''|*[!a-z0-9_-]*) return 1;; esac; [ ${#1} -le 31 ]; }
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi; }
size() { ls -ln "$1" 2>/dev/null | awk '{ print $5 + 0 }'; }
freekb() { if [ -n "${MAPS_FREEKB:-}" ]; then echo "$MAPS_FREEKB"; else df -Pk "$MD" 2>/dev/null | awk 'NR == 2 { print $4 }'; fi; }
memkb() {   # free memory, KB: MemAvailable, or (older kernels) free + buffers + cache; nothing when unknown
  if [ -n "${MAPS_MEMKB:-}" ]; then echo "$MAPS_MEMKB"; return; fi
  awk '/^MemAvailable:/ { a = $2 } /^(MemFree|Buffers|Cached):/ { f += $2 } END { if (a) print a; else if (f) print f }' /proc/meminfo 2>/dev/null
}
wifi() {
  case ${MAPS_WIFI:-} in 1) return 0;; 0) return 1;; esac
  s=$(lipc-get-prop com.lab126.wifid cmState 2>/dev/null)
  [ -n "$s" ] && { [ "$s" = CONNECTED ]; return; }
  [ "$(cat /sys/class/net/wlan0/operstate 2>/dev/null)" = up ] && ifconfig wlan0 2>/dev/null | grep -q 'inet addr'
}
caturl() {
  u=${MAPS_URL:-}
  [ -z "$u" ] && [ -s "$O/mapsurl" ] && read -r u < "$O/mapsurl"
  case $u in http://*|https://*) echo "$u";; *) echo https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/store/maps.txt;; esac
}

# one catalog line, checked: sets ID NAME BYTES SUM URL FILES; false for a line that is not one
parse() {
  case $1 in '#'*|'') return 1;; esac
  IFS='|' read -r ID NAME BYTES SUM URL FILES <<EOF
$1
EOF
  okid "$ID" && num "$BYTES" || return 1
  case $URL in http://*|https://*) ;; *) return 1;; esac
  case $URL in *' '*) return 1;; esac
  if [ "$SUM" = osm ]; then   # an extract, made into a pack here
    KIND=osm
    case $URL in *.osm.gz) ;; *) return 1;; esac
    case $FILES in *[!0-9.,-]*) return 1;; esac
    NAME=$(printf %s "$NAME" | tr -d '\r'); [ -n "$NAME" ] || NAME=$ID
    return 0
  fi
  KIND=tar
  [ "$BYTES" -gt 0 ] && [ ${#SUM} = 64 ] || return 1
  case $SUM in *[!0-9a-f]*) return 1;; esac
  case ,$FILES, in *,info,*) ;; *) return 1;; esac
  for f in $(echo "$FILES" | tr ',' ' '); do case $f in .*|*[!a-z0-9._-]*) return 1;; esac; done
  NAME=$(printf %s "$NAME" | tr -d '\r'); [ -n "$NAME" ] || NAME=$ID
  return 0
}
find_id() {   # find_id ID: its catalog line parsed
  [ -f "$CAT" ] || return 1
  while IFS= read -r l; do parse "$l" && [ "$ID" = "$1" ] && return 0; done < "$CAT"
  return 1
}

# PALM/Offgrid/maplist from the catalog kept and the packs on the card
views() {
  : > "$LIST.tmp"
  seen=' '
  if [ -f "$CAT" ]; then
    while IFS= read -r l; do
      parse "$l" || continue
      case $seen in *" $ID "*) continue;; esac
      seen="$seen$ID "
      st=new
      if [ -f "$MD/$ID/info" ]; then
        st=have; [ "$KIND" = tar ] && [ -s "$MD/$ID/sha256" ] && [ "$(cat "$MD/$ID/sha256")" != "$SUM" ] && st=update
      fi
      echo "$ID|$NAME|$BYTES|$st" >> "$LIST.tmp"
    done < "$CAT"
  fi
  for d in "$MD"/*; do
    [ -f "$d/info" ] || continue
    id=${d##*/}; okid "$id" || continue
    case $seen in *" $id "*) continue;; esac
    n=$(sed -n 's/^name //p' "$d/info" | head -1 | tr -d '\r|'); kb=$(du -sk "$d" 2>/dev/null | cut -f1)
    echo "$id|${n:-$id}|$(( ${kb:-0} * 1024 ))|local" >> "$LIST.tmp"
  done
  mv "$LIST.tmp" "$LIST"
}

list() {
  wifi || { status "error: No Wi-Fi. Maps and their list come only over Wi-Fi."; return; }
  status "busy list"
  t=$O/.mapcat.new
  curl -fsSL -m 60 -A "$UA" --max-filesize 1000000 -o "$t" "$(caturl)" 2>>"$LOG"; r=$?
  if [ $r = 60 ] || [ $r = 77 ] || [ $r = 35 ]; then curl -fsSL -k -m 60 -A "$UA" --max-filesize 1000000 -o "$t" "$(caturl)" 2>>"$LOG"; r=$?; fi
  if [ $r != 0 ] || [ ! -s "$t" ]; then rm -f "$t"; log "list failed ($r)"; status "error: Could not fetch the list of maps (curl $r)."; return; fi
  n=0; while IFS= read -r l; do parse "$l" && n=$((n + 1)); done < "$t"
  [ $n -gt 0 ] || { rm -f "$t"; log "list: no packs"; status "error: The list of maps has no pack in it."; return; }
  mv "$t" "$CAT"; views; log "list: $n"
  status "ok $n map$([ $n = 1 ] || echo s) in the list."
}

# dl URL PART [-k]: one download in the background, the percent in the status; 0 when it came whole, else curl's code
# (and 100: stopped by the app, 101: Wi-Fi gone). At most DLMAX bytes (default BYTES); the percent goes to DLSPAN (100).
dl() {
  curl -fsSL $3 -A "$UA" --max-filesize "${DLMAX:-$BYTES}" --speed-limit 1024 --speed-time "$STALL" -o "$2" "$1" 2>>"$LOG" & cp=$!
  while kill -0 $cp 2>/dev/null; do
    sleep 1
    s=$(size "$2"); s=${s:-0}; b=$BYTES; [ "$b" -gt 0 ] || b=1
    if [ "$b" -gt 20000000 ]; then p=$((s / 1024 * 100 / (b / 1024))); else p=$((s * 100 / b)); fi   # no 32-bit overflow
    [ $p -gt 100 ] && p=100
    p=$((p * ${DLSPAN:-100} / 100))
    status "busy get $ID $((p / 5 * 5))"
    if [ -f "$REQ" ] && grep -q '^stop' "$REQ"; then
      kill $cp 2>/dev/null; wait $cp 2>/dev/null
      grep -v '^stop' "$REQ" > "$REQ.tmp"; mv "$REQ.tmp" "$REQ"
      return 100
    fi
    wifi || { kill $cp 2>/dev/null; wait $cp 2>/dev/null; return 101; }
  done
  wait $cp
}

get() {
  okid "$1" || { status "error: No such map."; return; }
  find_id "$1" || { status "error: $1 is not in the list of maps."; return; }
  if [ "$KIND" = osm ]; then
    if [ -f "$MD/$ID/info" ]; then status "ok $NAME is installed."; views; else build "$1"; fi
    return
  fi
  wifi || { status "error: No Wi-Fi. Maps come only over Wi-Fi."; return; }
  if [ -f "$MD/$ID/info" ] && [ "$(cat "$MD/$ID/sha256" 2>/dev/null)" = "$SUM" ]; then status "ok $NAME is installed."; views; return; fi
  mkdir -p "$MD"
  free=$(df -Pk "$MD" 2>/dev/null | awk 'NR == 2 { print $4 }')
  if num "$free" && [ "$free" -lt $((BYTES / 512 + 1024)) ]; then status "error: Not enough room on the Kindle for $NAME ($((BYTES / 524288 + 1)) MB needed)."; return; fi
  part=$MD/.$ID.part new=$MD/.$ID.new
  rm -rf "$part" "$new"
  log "get $ID"
  status "busy get $ID 0"
  dl "$URL" "$part"; r=$?
  if [ $r = 60 ] || [ $r = 77 ] || [ $r = 35 ]; then rm -f "$part"; dl "$URL" "$part" -k; r=$?; fi
  case $r in
    0) ;;
    100) rm -f "$part"; log "get $ID: stopped"; status "ok Stopped."; return;;
    101) rm -f "$part"; log "get $ID: Wi-Fi gone"; status "error: Wi-Fi went away. Nothing was installed."; return;;
    *) rm -f "$part"; log "get $ID: curl $r"; status "error: The download of $NAME stopped (curl $r). Nothing was installed."; return;;
  esac
  status "busy check $ID"
  s=$(size "$part")
  if [ "$s" != "$BYTES" ]; then rm -f "$part"; log "get $ID: size $s"; status "error: $NAME came in a different size than the list says. Deleted."; return; fi
  if [ "$(sha "$part")" != "$SUM" ]; then rm -f "$part"; log "get $ID: sha256 differs"; status "error: $NAME is not what the list says (SHA-256). Deleted."; return; fi
  want=$(echo "$FILES" | tr ',' '\n' | sort | tr '\n' ' ')
  have=$(tar -tf "$part" 2>/dev/null | sort | tr '\n' ' ')
  if [ "$have" != "$want" ]; then rm -f "$part"; log "get $ID: other files"; status "error: $NAME holds other files than the list says. Deleted."; return; fi
  mkdir -p "$new"
  if ! tar -xf "$part" -C "$new" $want 2>>"$LOG"; then rm -rf "$part" "$new"; log "get $ID: tar failed"; status "error: Could not unpack $NAME (is the card full?)."; return; fi
  rm -f "$part"
  for f in $want; do
    if [ ! -f "$new/$f" ] || [ -h "$new/$f" ]; then rm -rf "$new"; log "get $ID: not a file"; status "error: $NAME holds other files than the list says. Deleted."; return; fi
  done
  echo "$SUM" > "$new/sha256"
  rm -rf "$MD/.$ID.old"
  [ -d "$MD/$ID" ] && mv "$MD/$ID" "$MD/.$ID.old"
  mv "$new" "$MD/$ID" && rm -rf "$MD/.$ID.old"
  log "get $ID: installed"
  status "ok $NAME is installed."
  views   # last: it reads the whole catalog again (ID, NAME ... change)
}

# the size of a download, from the server (Content-Length), for an "osm" line without one
remote_size() {
  curl -fsSIL -m 30 -A "$UA" "$1" 2>>"$LOG" | tr -d '\r' | awk 'tolower($1) == "content-length:" { n = $2 } END { print n + 0 }'
}
# the percent of a build (50 to 100): reading the extract by how far gzip is in it (or by how much XML mapbuild has
# read, about 9 times the .osm.gz), then mapbuild's own stages
bpct() {
  s=$(sed -n 1p "$prog" 2>/dev/null)
  case $s in
    tiles*) echo 90;; places*) echo 92;; graph\ *) g=${s#graph }; num "$g" || g=0; echo $((93 + g * 6 / 100));; done*) echo 99;;
    *) pos=; gp=$(cat "$gzp" 2>/dev/null)
       num "$gp" && pos=$(sed -n 's/^pos:[[:space:]]*//p' "/proc/$gp/fdinfo/0" 2>/dev/null)
       if num "$pos"; then p=$(( pos / 1024 * 40 / (gzb / 1024 + 1) ))
       else mb=${s##* }; num "$mb" || mb=0; p=$(( mb * 40 / (gzb / 115000 + 1) )); fi
       [ $p -gt 39 ] && p=39
       echo $((50 + p));;
  esac
}
build() {
  okid "$1" || { status "error: No such map."; return; }
  find_id "$1" || { status "error: $1 is not in the list of maps."; return; }
  [ "$KIND" = osm ] || { status "error: $NAME is a ready-made map: Get it."; return; }
  wifi || { status "error: No Wi-Fi. Maps come only over Wi-Fi."; return; }
  [ -x "$MB" ] || { log "build $ID: no mapbuild"; status "error: The map builder is missing (bin/mapbuild). Install Palm OS again."; return; }
  mkdir -p "$MD"
  gzb=$BYTES
  [ "$gzb" -gt 0 ] || gzb=$(remote_size "$URL")
  num "$gzb" && [ "$gzb" -gt 0 ] || { log "build $ID: size unknown"; status "error: Could not find out how big the download for $NAME is."; return; }
  # room: the extract, the work files (about a fifth of it) and the pack; memory: Frankfurt's 169 MB took 90 MB
  need=$(( gzb / 1024 * 13 / 10 + 16384 )) free=$(freekb)
  if num "$free" && [ "$free" -lt $need ]; then status "error: Not enough room on the Kindle to build $NAME ($((need / 1024 + 1)) MB needed)."; return; fi
  need=$(( gzb / 1024 * 6 / 10 + 16384 )) free=$(memkb)
  if num "$free" && [ "$free" -lt $need ]; then status "error: Not enough free memory to build $NAME ($((need / 1024 + 1)) MB needed). Close other apps and try again."; return; fi
  part=$MD/.$ID.part new=$MD/.$ID.new work=$MD/.$ID.work prog=$MD/.$ID.prog gzp=$MD/.$ID.gzpid gzs=$MD/.$ID.gzst err=$MD/.$ID.err
  clean() { rm -rf "$part" "$new" "$work" "$prog" "$prog.tmp" "$gzp" "$gzs" "$err"; }
  clean
  log "build $ID"
  status "busy get $ID 0"
  BYTES=$gzb DLMAX=$((gzb + gzb / 2 + 1048576)) DLSPAN=50
  dl "$URL" "$part"; r=$?
  if [ $r = 60 ] || [ $r = 77 ] || [ $r = 35 ]; then rm -f "$part"; dl "$URL" "$part" -k; r=$?; fi
  DLMAX= DLSPAN=
  case $r in
    0) ;;
    100) clean; log "build $ID: stopped"; status "ok Stopped."; return;;
    101) clean; log "build $ID: Wi-Fi gone"; status "error: Wi-Fi went away. Nothing was installed."; return;;
    *) clean; log "build $ID: curl $r"; status "error: The download for $NAME stopped (curl $r). Nothing was installed."; return;;
  esac
  gzb=$(size "$part")
  status "busy get $ID 50 build"
  src="OpenStreetMap extract"
  case $URL in https://download.bbbike.org/*|http://download.bbbike.org/*) src="BBBike.org extract of OpenStreetMap";; esac
  { gzip -dc < "$part" & echo $! > "$gzp"; wait $!; echo $? > "$gzs"; } 2>>"$LOG" |
    "$MB" "$new" "$work" --name "$NAME" --date "$(date +%Y-%m-%d)" --source "$src" --progress "$prog" 2>"$err" & bp=$!
  while kill -0 $bp 2>/dev/null; do
    sleep 1
    p=$(bpct); status "busy get $ID $((p / 5 * 5)) build"
    if [ -f "$REQ" ] && grep -q '^stop' "$REQ"; then
      kill $bp 2>/dev/null; gp=$(cat "$gzp" 2>/dev/null); num "$gp" && kill "$gp" 2>/dev/null
      wait $bp 2>/dev/null; bp=
      grep -v '^stop' "$REQ" > "$REQ.tmp"; mv "$REQ.tmp" "$REQ"
      sleep 1; clean; rm -f "$part"; log "build $ID: stopped"; status "ok Stopped."; return
    fi
  done
  wait $bp; r=$?; bp=
  i=0; while [ ! -s "$gzs" ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
  g=$(cat "$gzs" 2>/dev/null)
  cat "$err" >> "$LOG" 2>/dev/null
  why=$(grep '^mapbuild: ' "$err" 2>/dev/null | tail -n 1 | sed 's/^mapbuild: //' | cut -c1-100)
  rm -f "$part"
  if [ $r != 0 ] && [ -n "$why" ]; then   # mapbuild's own reason first (full, memory): gzip then only lost its reader
    case $why in *'stopped before </osm>'*) ;; *) clean; log "build $ID: mapbuild $r, gzip ${g:-?}"; status "error: Could not build $NAME: $why. Nothing was installed."; return;; esac
  fi
  if [ "$g" != 0 ]; then clean; log "build $ID: gzip ${g:-?}, mapbuild $r"; status "error: The download for $NAME is damaged (gzip). Nothing was installed."; return; fi
  if [ $r != 0 ] || [ ! -f "$new/info" ] || [ ! -f "$new/l0.idx" ]; then clean; log "build $ID: mapbuild $r"; status "error: Could not build $NAME${why:+: $why}. Nothing was installed."; return; fi
  rm -rf "$work" "$prog" "$prog.tmp" "$gzp" "$gzs" "$err"
  rm -rf "$MD/.$ID.old"
  [ -d "$MD/$ID" ] && mv "$MD/$ID" "$MD/.$ID.old"
  mv "$new" "$MD/$ID" && rm -rf "$MD/.$ID.old"
  log "build $ID: installed"
  status "ok $NAME is built and installed."
  views
}

remove() {
  okid "$1" && [ -d "$MD/$1" ] || { status "error: No such map on the Kindle."; views; return; }
  rm -rf "$MD/$1"
  log "removed $1"
  views
  status "ok Removed."
}

handle() {
  case $1 in
    list) list;;
    get) get "$2";;
    build) build "$2";;
    remove) remove "$2";;
    stop) ;;   # no download runs
  esac
}

mkdir -p "$O"
rm -rf "$MD"/.*.part "$MD"/.*.new "$MD"/.*.work "$MD"/.*.prog "$MD"/.*.prog.tmp "$MD"/.*.gzpid "$MD"/.*.gzst "$MD"/.*.err "$O/.mapcat.new" 2>/dev/null   # what a download or build cut short left
cp= bp= gzp=
trap '[ -n "$cp" ] && kill $cp 2>/dev/null; [ -n "$bp" ] && kill $bp 2>/dev/null; [ -n "$gzp" ] && [ -f "$gzp" ] && kill "$(cat "$gzp")" 2>/dev/null; rm -f "$REQ.run"; exit 0' INT TERM HUP
if [ -z "${MAPS_ONCE:-}" ]; then rm -f "$REQ"; status idle; fi   # what was asked before a restart is old
views
while :; do
  if [ -s "$REQ" ]; then
    mv "$REQ" "$REQ.run"
    while read -r verb a _ <&3; do handle "$verb" "$a"; done 3< "$REQ.run"   # on 3: curl does not read it
    rm -f "$REQ.run"
  fi
  [ -n "${MAPS_ONCE:-}" ] && break
  pause 2
done
