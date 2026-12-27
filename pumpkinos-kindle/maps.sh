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
#   build <id>    for an "osm" line: check the room on the card and the free memory, then stream the extract from the
#                 server (Wi-Fi only) through gzip into bin/mapbuild (curl | gzip -dc | mapbuild, a few minutes): the
#                 extract is never saved, only mapbuild's work files and the pack, made in maps/.<id>.new and moved in
#                 place when it is whole; a download that breaks off gives no pack and nothing to resume (try again)
#   remove <id>   delete PALM/Offgrid/maps/<id>/
#   stop          stop a download or a build that runs (all it made is deleted)
# and reads PALM/Offgrid/mapstatus, one line: "idle", "busy list", "busy get <id> <percent, in steps of 5>",
# "busy get <id> <percent> build" (a build: 0 to 89 while the extract streams in and is read, then the pack's stages),
# "busy check <id>", "ok <text>", "error: <text>"; and PALM/Offgrid/maplist, "id|Name|bytes|state" per pack, state:
# new (not on the Kindle), have (installed, this version or one copied by hand), update (installed, the catalog has
# another), local (on the Kindle, not in the catalog; bytes: what it takes on the card).
# Network only over Wi-Fi (the catalog too): no download when Wi-Fi is off or not connected, nor on a mobile link.
# A download that stops, a wrong size or SHA-256, or a tarball holding anything but the files named: nothing is
# installed and the part fetched is deleted. An installed pack is replaced only once the new one is unpacked and checked.
# The catalog's address: PALM/Offgrid/mapsurl (one line) if it is there, else the repo's store/maps.txt on GitHub.
# Only answers the app: holds while the screen is locked (PAUSE_LOCKED).
# Tests: MAPS_PALM (the PALM folder), MAPS_URL (the catalog), MAPS_WIFI (1: there, 0: not, @FILE: as FILE says, 1 or 0,
#        read anew each time), MAPS_ONCE=1 (one turn),
#        MAPS_LOG, MAPS_STALL (seconds below 1 KB/s before a download counts as stopped, default 60),
#        MAPS_MAPBUILD (the builder, default ./bin/mapbuild), MAPS_FREEKB / MAPS_MEMKB (room on the card, free memory).
# Encryption on (docs/ENCRYPTION.md): run.sh sets PALM_PACKS, a folder on the drive outside the vault. The packs, and the
# download or work files while one comes, are then in PALM_PACKS/Offgrid/maps/<id>, and PALM/Offgrid/maps/<id> (in RAM)
# is a link to it; the room is measured there. Unset (encryption off, tests): everything in PALM/Offgrid/maps, as before.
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
MK=$MD   # where packs and work files are
if [ -n "${PALM_PACKS:-}" ]; then MK=$PALM_PACKS/Offgrid/maps; case $MK in /*) ;; *) MK=$(pwd)/$MK;; esac; fi
log() { echo "$(date '+%F %T') $*" >> "$LOG"; }   # states only: no addresses
status() { [ "$*" = "$cur" ] && return 0; cur=$*; echo "$*" > "$ST.tmp" && mv "$ST.tmp" "$ST"; }
cur=
num() { case $1 in ''|*[!0-9]*) return 1;; esac; return 0; }
okid() { case $1 in ''|*[!a-z0-9_-]*) return 1;; esac; [ ${#1} -le 31 ]; }
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi; }
size() { ls -ln "$1" 2>/dev/null | awk '{ print $5 + 0 }'; }
freekb() { if [ -n "${MAPS_FREEKB:-}" ]; then echo "$MAPS_FREEKB"; else df -Pk "$MK" 2>/dev/null | awk 'NR == 2 { print $4 }'; fi; }
memkb() {   # free memory, KB: MemAvailable, or (older kernels) free + buffers + cache; nothing when unknown
  if [ -n "${MAPS_MEMKB:-}" ]; then echo "$MAPS_MEMKB"; return; fi
  awk '/^MemAvailable:/ { a = $2 } /^(MemFree|Buffers|Cached):/ { f += $2 } END { if (a) print a; else if (f) print f }' /proc/meminfo 2>/dev/null
}
wifi() {
  case ${MAPS_WIFI:-} in 1) return 0;; 0) return 1;; @*) [ "$(cat "${MAPS_WIFI#@}" 2>/dev/null)" = 1 ]; return;; esac
  ws=$(lipc-get-prop com.lab126.wifid cmState 2>/dev/null)   # not s: that is an area's southern edge (area_get)
  [ -n "$ws" ] && { [ "$ws" = CONNECTED ]; return; }
  [ "$(cat /sys/class/net/${DEV_WIFI_IF:-wlan0}/operstate 2>/dev/null)" = up ] && ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | grep -q 'inet addr'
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
# linkpack ID: (encryption on) PALM/Offgrid/maps/<id> made a link to the pack on the drive; a folder of that name in RAM
# is an older copy (from the vault) that the new one replaces
linkpack() {
  [ "$MK" = "$MD" ] && return 0
  if [ -h "$MD/$1" ]; then rm -f "$MD/$1"; elif [ -e "$MD/$1" ]; then rm -rf "$MD/$1"; fi
  ln -s "$MK/$1" "$MD/$1"
}
# putpack ID: the pack made in .<id>.new put in place (the old one kept until then), linked
putpack() {
  rm -rf "$MK/.$1.old"
  [ -d "$MK/$1" ] && mv "$MK/$1" "$MK/.$1.old"
  mv "$new" "$MK/$1" && rm -rf "$MK/.$1.old"
  linkpack "$1" || { log "$ID: no link"; status "error: $NAME was made but cannot be opened yet. Start Palm OS again."; return 1; }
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
    case $id in *-s) [ -f "$MD/${id%-s}/info" ] && continue;; esac   # replaced, goes at the next start
    n=$(sed -n 's/^name //p' "$d/info" | head -1 | tr -d '\r|'); kb=$(du -sk "$d/" 2>/dev/null | cut -f1)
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
  mkdir -p "$MD" "$MK"
  free=$(freekb)
  if num "$free" && [ "$free" -lt $((BYTES / 512 + 1024)) ]; then status "error: Not enough room on the Kindle for $NAME ($((BYTES / 524288 + 1)) MB needed)."; return; fi
  part=$MK/.$ID.part new=$MK/.$ID.new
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
  putpack "$ID" || return
  log "get $ID: installed"
  status "ok $NAME is installed."
  views   # last: it reads the whole catalog again (ID, NAME ... change)
}

# the size of a download, from the server (Content-Length), for an "osm" line without one
remote_size() {
  curl -fsSIL -m 30 -A "$UA" "$1" 2>>"$LOG" | tr -d '\r' | awk 'tolower($1) == "content-length:" { n = $2 } END { print n + 0 }'
}
# the percent of a build (0 to 99): while the extract streams in, how much of it curl has received (its progress meter,
# against the size; else how much XML mapbuild has read, about 9 times the .osm.gz), 0 to 89; then mapbuild's stages
bpct() {
  s=$(sed -n 1p "$prog" 2>/dev/null)
  case $s in
    tiles*) echo 90;; places*) echo 92;; graph\ *) g=${s#graph }; num "$g" || g=0; echo $((93 + g * 6 / 100));; done*) echo 99;;
    *) p=$(tail -c 400 "$meter" 2>/dev/null | tr '\r' '\n' | awk -v b="$gzb" '
         NF >= 12 && $1 ~ /^[0-9]+$/ { v = $4; m = 1
           if (v ~ /k$/) m = 1024; else if (v ~ /M$/) m = 1048576; else if (v ~ /G$/) m = 1073741824; else if (v ~ /T$/) m = 1099511627776
           sub(/[kMGT]$/, "", v); r = v * m; got = 1 }
         END { if (got) print int(r * 89 / b) }')
       if ! num "$p"; then mb=${s##* }; num "$mb" || mb=0; p=$(( mb * 89 / (gzb / 115000 + 1) )); fi
       [ $p -gt 89 ] && p=89
       echo $p;;
  esac
}
# halt: end a stream that runs: curl (also one still connecting, which would never notice), then mapbuild (it deletes
# its own files); gzip ends with them. Waits until the codes of curl and gzip are written, so nothing comes after clean.
halt() {
  i=0
  while [ $i -lt 20 ]; do
    c=$(cat "$cpid" 2>/dev/null); num "$c" && kill "$c" 2>/dev/null
    [ -n "$bp" ] && kill $bp 2>/dev/null
    [ -s "$cst" ] && [ -s "$gzs" ] && break
    sleep 0.5 2>/dev/null || sleep 1; i=$((i + 1))
  done
  [ -n "$bp" ] && wait $bp 2>/dev/null; bp=
}
# stream [-k]: the extract from the server (curl, Wi-Fi only, stopped below 1 KB/s for STALL seconds) through gzip into
# mapbuild; nothing of the download is kept on the card. The percent in the status, never going back. mapbuild's code
# (curl's in $cst, gzip's in $gzs), or 100: stopped by the app, 101: Wi-Fi gone while downloading.
stream() {
  { curl -fSL $1 -A "$UA" --max-filesize "$((gzb + gzb / 2 + 1048576))" --speed-limit 1024 --speed-time "$STALL" -o - "$URL" 2>"$meter" &
    echo $! > "$cpid"; wait $!; echo $? > "$cst"; } |
    { gzip -dc; echo $? > "$gzs"; } 2>>"$LOG" |
    "$MB" "$new" "$work" --name "$NAME" --date "$(date +%Y-%m-%d)" --source "$src" --progress "$prog" 2>"$err" & bp=$!
  while kill -0 $bp 2>/dev/null; do
    sleep 1
    p=$(bpct); [ "$p" -lt "$pm" ] && p=$pm; pm=$p
    status "busy get $ID $((p / 5 * 5)) build"
    if [ -f "$REQ" ] && grep -q '^stop' "$REQ"; then
      halt
      grep -v '^stop' "$REQ" > "$REQ.tmp"; mv "$REQ.tmp" "$REQ"
      return 100
    fi
    if [ ! -s "$cst" ] && ! wifi; then halt; return 101; fi   # only while it downloads: the build itself is offline
  done
  wait $bp; r=$?; bp=
  if [ $r != 0 ]; then halt; else   # mapbuild gave up: the download need not go on
    i=0; while { [ ! -s "$cst" ] || [ ! -s "$gzs" ]; } && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
  fi
  return $r
}
build() {
  okid "$1" || { status "error: No such map."; return; }
  find_id "$1" || { status "error: $1 is not in the list of maps."; return; }
  [ "$KIND" = osm ] || { status "error: $NAME is a ready-made map: Get it."; return; }
  wifi || { status "error: No Wi-Fi. Maps come only over Wi-Fi."; return; }
  [ -x "$MB" ] || { log "build $ID: no mapbuild"; status "error: The map builder is missing (bin/mapbuild). Install Palm OS again."; return; }
  mkdir -p "$MD" "$MK"
  gzb=$BYTES
  [ "$gzb" -gt 0 ] || gzb=$(remote_size "$URL")
  num "$gzb" && [ "$gzb" -gt 0 ] || { log "build $ID: size unknown"; status "error: Could not find out how big the download for $NAME is."; return; }
  # Room (KB): the extract is not saved, so mapbuild's work files (about a quarter of the .osm.gz: Frankfurt's 169 MB
  # made 34 to 38 MB) and a third more, the pack (about 0.07 of it: 10 MB) and 24 MB: 0.395 x the download + 24 MB
  # (Frankfurt 88 MB, a 231 MB extract such as Hamburg 112 MB).
  # Memory: mapbuild keeps every node (about 10.5 bytes, in arrays that grow by half), so it grows in step with the
  # extract: Frankfurt's 169 MB took at most 90 MB, 0.53 x; curl and gzip run next to it: 0.6 x the download + 20 MB.
  gzk=$((gzb / 1024))
  need=$(( gzk * 395 / 1000 + 24576 )) free=$(freekb)
  if num "$free" && [ "$free" -lt $need ]; then status "error: Not enough room on the Kindle to build $NAME ($((need / 1024 + 1)) MB needed)."; return; fi
  need=$(( gzk * 6 / 10 + 20480 )) free=$(memkb)
  if num "$free" && [ "$free" -lt $need ]; then status "error: Not enough free memory to build $NAME ($((need / 1024 + 1)) MB needed). Close other apps and try again."; return; fi
  new=$MK/.$ID.new work=$MK/.$ID.work prog=$MK/.$ID.prog meter=$MK/.$ID.meter cpid=$MK/.$ID.cpid cst=$MK/.$ID.cst gzs=$MK/.$ID.gzst err=$MK/.$ID.err
  clean() { rm -rf "$MK/.$ID.part" "$new" "$work" "$prog" "$prog.tmp" "$meter" "$cpid" "$cst" "$gzs" "$err"; }
  clean
  log "build $ID"
  status "busy get $ID 0 build"
  src="OpenStreetMap extract"
  case $URL in https://download.bbbike.org/*|http://download.bbbike.org/*) src="BBBike.org extract of OpenStreetMap";; esac
  pm=0 k=
  while :; do
    stream $k; r=$?
    case $r in
      100) clean; log "build $ID: stopped"; status "ok Stopped."; return;;
      101) clean; log "build $ID: Wi-Fi gone"; status "error: Wi-Fi went away while downloading $NAME. Nothing was changed. Try again."; return;;
    esac
    c=$(cat "$cst" 2>/dev/null)
    # as get: the Kindle's certificates are old, so once more without checking them (as before 1.2.1)
    if [ -z "$k" ] && { [ "$c" = 60 ] || [ "$c" = 77 ] || [ "$c" = 35 ]; }; then log "build $ID: curl $c, again with -k"; clean; k=-k; continue; fi
    break
  done
  g=$(cat "$gzs" 2>/dev/null)
  tr '\r' '\n' < "$meter" 2>/dev/null | grep '^curl: ' >> "$LOG"
  cat "$err" >> "$LOG" 2>/dev/null
  why=$(grep '^mapbuild: ' "$err" 2>/dev/null | tail -n 1 | sed 's/^mapbuild: //' | cut -c1-100)
  if [ $r != 0 ] && [ -n "$why" ]; then   # mapbuild's own reason first (full, memory): gzip and curl then only lost their reader
    case $why in *'stopped before </osm>'*) ;; *) clean; log "build $ID: mapbuild $r, gzip ${g:-?}, curl ${c:-?}"; status "error: Could not build $NAME: $why. Nothing was installed."; return;; esac
  fi
  if [ "$c" != 0 ] && [ "$c" != 23 ]; then clean; log "build $ID: curl ${c:-?}, gzip ${g:-?}, mapbuild $r"; status "error: The download for $NAME stopped (curl ${c:-?}); nothing was changed. Try again."; return; fi
  if [ "$g" != 0 ]; then clean; log "build $ID: gzip ${g:-?}, mapbuild $r"; status "error: The download for $NAME is damaged (gzip). Nothing was installed."; return; fi
  if [ $r != 0 ] || [ "$c" != 0 ] || [ ! -f "$new/info" ] || [ ! -f "$new/l0.idx" ]; then clean; log "build $ID: mapbuild $r"; status "error: Could not build $NAME${why:+: $why}. Nothing was installed."; return; fi
  rm -rf "$work" "$prog" "$prog.tmp" "$meter" "$cpid" "$cst" "$gzs" "$err"
  putpack "$ID" || return
  log "build $ID: installed"
  status "ok $NAME is built and installed."
  views
}

# area LAT LON: a map of the place, fetched when it is needed (boxes of 2 and then 4 km from the Overpass API, OpenStreetMap data) and
# made into a pack on the Kindle at once; the pack stays, so the place is offline from then on. The centre is rounded to 0.01 degree
# (about 1 km): the id is a<n|s><lat*100><e|w><lon*100>, so a place near one already got finds its pack and nothing is fetched again.
# The same pack as from an extract (mapbuild), named "Around LAT,LON"; in a city the first step is about 0.3 MB on the wire, the second a few MB.
OVERPASS="${MAPS_OVERPASS:-https://overpass-api.de/api/interpreter https://overpass.kumi.systems/api/interpreter}"
astream() {   # astream SERVER [-k]: the answer of one Overpass server into mapbuild; the percent in the status; like stream
  { curl -fsS $2 --compressed -m 300 -A "$UA" -D "$hdr" --data-urlencode "data@$aq" -o - "$1" 2>"$meter" &
    echo $! > "$cpid"; wait $!; echo $? > "$cst"; } |
    "$MB" "$new" "$work" --name "$NAME" --date "$(date +%Y-%m-%d)" --source "OpenStreetMap data from the Overpass API" --progress "$prog" 2>"$err" & bp=$!
  while kill -0 $bp 2>/dev/null; do
    sleep 1
    s=$(sed -n 1p "$prog" 2>/dev/null)
    case $s in tiles*|places*|graph\ *|done*) p=$(bpct);; *) p=10;; esac
    status "busy get $ID $((p / 5 * 5)) build"
    if [ -f "$REQ" ] && grep -q '^stop' "$REQ"; then
      halt
      grep -v '^stop' "$REQ" > "$REQ.tmp"; mv "$REQ.tmp" "$REQ"
      return 100
    fi
    if [ -n "${MORE:-}" ] && [ -s "$REQ" ]; then halt; return 100; fi   # something new is asked for: that comes first
    if [ ! -s "$cst" ] && ! wifi; then halt; return 101; fi
  done
  wait $bp; r=$?; bp=
  [ $r != 0 ] && halt
  return $r
}
# A place is fetched in two steps, so that the map is there soon and the free servers are not asked for more than
# needed: first only about what is on the screen, 2 km, main and residential streets, rail and rivers (the pack <id>-s,
# a few hundred KB), then, when nothing else waits, everything in a box of about 4 km (<id>).
# The small pack stays where it is until the next start, because a map on the screen may be reading it; the apps take
# <id> as soon as it is there. The second step says nothing when it fails and stops for a new request.
area() {
  if [ -n "${3:-}" ]; then area_get "$1" "$2" "$3" ""; return; fi
  area_get "$1" "$2" 1 -s || return
  [ -f "$MD/${ID%-s}/info" ] && return
  [ -s "$REQ" ] && return
  pause "${MAPS_MORE_WAIT:-8}"
  MORE=1; area_get "$1" "$2" 2 ""; MORE=
}
quiet() { if [ -n "${MORE:-}" ]; then status "ok $NAME is on the Kindle."; else status "$1"; fi; }
area_get() {
  la=$1 lo=$2 km=$3 sfx=$4
  num "$km" && [ "$km" -ge 1 ] && [ "$km" -le 8 ] || km=4
  set -- $(awk -v la="$la" -v lo="$lo" -v km="$km" 'BEGIN {
    if (la !~ /^-?[0-9]+(\.[0-9]+)?$/ || lo !~ /^-?[0-9]+(\.[0-9]+)?$/ || la < -85 || la > 85 || lo < -180 || lo > 180) exit
    a = la < 0 ? -la : la; o = lo < 0 ? -lo : lo
    ca = int(a * 100 + 0.5); co = int(o * 100 + 0.5)
    cla = (la < 0 ? -1 : 1) * ca / 100; clo = (lo < 0 ? -1 : 1) * co / 100
    dl = km / 111; r = cla * 0.0174533; c = 1 - r * r / 2 + r * r * r * r / 24; dn = km / (111 * c)
    printf "a%s%d%s%d %.4f %.4f %.4f %.4f %.2f %.2f\n", (la < 0 ? "s" : "n"), ca, (lo < 0 ? "w" : "e"), co, cla - dl, clo - dn, cla + dl, clo + dn, cla, clo }')
  [ $# = 7 ] || { status "error: That place has no usable position."; return 1; }
  ID=$1 s=$2 w=$3 n=$4 e=$5 NAME="Around $6,$7"
  [ -f "$MD/$ID/info" ] || ID=$ID$sfx   # the large pack, when it is there, serves the small step too
  okid "$ID" || { status "error: That place has no usable position."; return 1; }
  if [ -f "$MD/$ID/info" ]; then status "ok $NAME is on the Kindle already."; views; return 0; fi
  wifi || { quiet "error: No Wi-Fi. Maps come only over Wi-Fi."; return 1; }
  [ -x "$MB" ] || { log "area $ID: no mapbuild"; quiet "error: The map builder is missing (bin/mapbuild). Install Palm OS again."; return 1; }
  mkdir -p "$MD" "$MK"
  need=$(( 60 * 1024 )) free=$(freekb)
  if num "$free" && [ "$free" -lt $need ]; then quiet "error: Not enough room on the Kindle for a map (60 MB needed)."; return 1; fi
  new=$MK/.$ID.new work=$MK/.$ID.work prog=$MK/.$ID.prog meter=$MK/.$ID.meter cpid=$MK/.$ID.cpid cst=$MK/.$ID.cst gzs=$MK/.$ID.gzst err=$MK/.$ID.err aq=$MK/.$ID.q hdr=$MK/.$ID.hdr
  clean() { rm -rf "$MK/.$ID.part" "$new" "$work" "$prog" "$prog.tmp" "$meter" "$cpid" "$cst" "$gzs" "$err" "$aq" "$hdr"; }
  clean
  # what a map draws: roads, rails, water, woods, parks and so on (ways, with the nodes they run along), places and the points
  # of the places list (amenities, shops, tourism, natural points), and the water and land use areas that are relations
  b="($s,$w,$n,$e)"
  if [ "$sfx" = -s ]; then   # the first step: what makes a map readable, about a quarter of the data
    { echo '[out:xml][timeout:60];('
      echo "way[\"highway\"~\"^(motorway|trunk|primary|secondary|tertiary|unclassified|residential|living_street)\$\"]$b;"
      echo "way[\"railway\"~\"^(rail|light_rail|subway|tram)\$\"]$b;"
      echo "way[\"waterway\"=\"river\"]$b;"
      echo "node[\"place\"]$b;"
      echo ');(._;>;);out;'; } > "$aq"
  else
  { echo '[out:xml][timeout:120];('
    for k in highway railway waterway natural landuse leisure; do echo "way[\"$k\"]$b;"; done
    for k in place amenity shop tourism natural; do echo "node[\"$k\"]$b;"; done
    for k in natural landuse leisure; do echo "relation[\"$k\"]$b;"; done
    echo ');(._;>;);out;'; } > "$aq"
  fi
  log "area $ID"
  status "busy get $ID 0 build"
  echo 0 > "$gzs"
  for srv in $OVERPASS; do
    for k in "" -k; do   # the Kindle's certificates are old: once more without checking them, as get and build do
      rm -rf "$new" "$work" "$prog" "$cst"
      astream "$srv" $k; r=$?
      case $r in
        100) clean; log "area $ID: stopped"; quiet "ok Stopped."; return 1;;
        101) clean; log "area $ID: Wi-Fi gone"; quiet "error: Wi-Fi went away while getting the map. Nothing was changed. Try again."; return 1;;
      esac
      c=$(cat "$cst" 2>/dev/null)
      if [ -z "$k" ] && { [ "$c" = 60 ] || [ "$c" = 77 ] || [ "$c" = 35 ]; }; then log "area $ID: curl $c, again with -k"; continue; fi
      break
    done
    [ "$c" = 0 ] && [ $r = 0 ] && [ -f "$new/info" ] && break
    hc=$(awk '/^HTTP/ { h = $2 } END { print h }' "$hdr" 2>/dev/null)
    log "area $ID: server failed (curl ${c:-?}, HTTP $(awk '/^HTTP/ { h = $2 } END { print h ? h : "-" }' "$hdr" 2>/dev/null), mapbuild $r)"
  done
  cat "$err" >> "$LOG" 2>/dev/null
  if [ $r != 0 ] || [ "$c" != 0 ] || [ ! -f "$new/info" ] || [ ! -f "$new/l0.idx" ]; then
    clean
    case $c in 22) case $hc in 429|502|503|504) quiet "error: The map server is busy. Try again in a minute.";; *) quiet "error: The map server refused the request (HTTP ${hc:-?}).";; esac;; 0|'') quiet "error: The map for this place could not be made. Nothing was installed.";; *) quiet "error: Getting the map stopped (curl $c). Nothing was installed.";; esac
    return 1
  fi
  rm -rf "$work" "$prog" "$prog.tmp" "$meter" "$cpid" "$cst" "$gzs" "$err" "$aq" "$hdr"
  putpack "$ID" || return 1
  log "area $ID: installed"
  status "ok $NAME is on the Kindle."
  views
}

remove() {
  okid "$1" && { [ -d "$MD/$1" ] || [ -d "$MK/$1" ]; } || { status "error: No such map on the Kindle."; views; return; }
  # on the drive (encryption on): out of the way at once, then the link, then the files
  if [ "$MK" != "$MD" ] && [ -d "$MK/$1" ]; then rm -rf "$MK/.$1.old"; mv "$MK/$1" "$MK/.$1.old"; fi
  if [ -h "$MD/$1" ]; then rm -f "$MD/$1"; else rm -rf "$MD/$1"; fi
  [ "$MK" != "$MD" ] && rm -rf "$MK/.$1.old"
  log "removed $1"
  views
  status "ok Removed."
}

handle() {   # handle VERB ARG [ARG2 [ARG3]]
  case $1 in
    list) list;;
    get) get "$2";;
    build) build "$2";;
    area) area "$2" "$3" "$4";;
    remove) remove "$2";;
    stop) ;;   # no download runs
  esac
}

mkdir -p "$O"
for w in "$MD" "$MK"; do   # what a download or build cut short left (.part, .gzpid: also from 1.2)
  rm -rf "$w"/.*.part "$w"/.*.new "$w"/.*.work "$w"/.*.prog "$w"/.*.prog.tmp "$w"/.*.meter "$w"/.*.cpid "$w"/.*.cst "$w"/.*.gzpid "$w"/.*.gzst "$w"/.*.err 2>/dev/null
done
rm -f "$O/.mapcat.new"
cp= bp= cpid=
trap '[ -n "$cp" ] && kill $cp 2>/dev/null; [ -n "$cpid" ] && [ -f "$cpid" ] && kill "$(cat "$cpid")" 2>/dev/null; [ -n "$bp" ] && kill $bp 2>/dev/null; rm -f "$REQ.run"; exit 0' INT TERM HUP
if [ -z "${MAPS_ONCE:-}" ]; then rm -f "$REQ"; status idle; fi   # what was asked before a restart is old
views
# at the start no app has a map open: small packs that their large one replaced go now
for d in "$MD"/*-s; do
  b=${d%-s}; id=${d##*/}
  [ -f "$b/info" ] && okid "$id" || continue
  [ "$MK" != "$MD" ] && rm -rf "$MK/$id"
  rm -rf "$d"
done
while :; do
  if [ -s "$REQ" ]; then
    mv "$REQ" "$REQ.run"
    while read -r verb a b2 c2 _ <&3; do handle "$verb" "$a" "$b2" "$c2"; done 3< "$REQ.run"   # on 3: curl does not read it
    rm -f "$REQ.run"
  fi
  [ -n "${MAPS_ONCE:-}" ] && break
  pause 2
done
