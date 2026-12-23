#!/bin/sh
# dict.sh: dictionaries for the Dict app, from a catalog on the internet (Dict > Dictionaries). Started by run.sh.
# Looking a word up needs no helper: the app reads the packs itself. This one only gets, builds and removes them.
# The catalog (store/dicts.txt of the repo, Windows-1252), # lines are comments:
#   id|Name|bytes|dictd|url|licence|sha512    a FreeDict .dictd.tar.xz that the Kindle downloads and makes into a pack
#                                            itself with bin/dictbuild (tools/dictbuild); bytes: how big the download
#                                            is (0: ask the server), sha512: its sum (empty: not checked)
# The app writes lines to PALM/Dict/req:
#   list          fetch the catalog again (kept in PALM/Dict/dicts.txt) and write dictlist
#   get <id>      check the room on the card and the free memory, then stream the download from the server (Wi-Fi only)
#                 through bin/dictbuild (curl | dictbuild unpack: its own xz and tar, the download is never saved, only
#                 the .index, .dict.dz and COPYING it holds), then build the pack (dictbuild build) in .<id>.new and
#                 move it to PALM/Dict/<id>/ when it is whole; the work files are deleted, also when it fails
#   remove <id>   delete PALM/Dict/<id>/
#   stop          stop a download or a build that runs (all it made is deleted)
# and reads PALM/Dict/status, one line: "idle", "busy list", "busy get <id> <percent, in steps of 5>" (0 to 59 while
# it downloads and unpacks), "busy get <id> <percent> build" (60 to 99), "ok <text>", "error: <text>"; and
# PALM/Dict/dictlist, "id|Name|bytes|state|licence" per dictionary, state: new (not on the Kindle), have (installed;
# bytes: what it takes on the card, licence: from its own info), local (on the Kindle, not in the catalog).
# Network only over Wi-Fi (the catalog too): no download when Wi-Fi is off or not connected.
# The catalog's address: PALM/Dict/dictsurl (one line) if it is there, else the repo's store/dicts.txt on GitHub.
# Only answers the app: holds while the screen is locked (PAUSE_LOCKED).
# Tests: DICT_PALM (the PALM folder), DICT_URL (the catalog), DICT_WIFI (1: there, 0: not, @FILE: as FILE says),
#        DICT_ONCE=1 (one turn), DICT_LOG, DICT_STALL (seconds below 1 KB/s before a download counts as stopped,
#        default 60), DICT_BUILD (the builder, default ./bin/dictbuild), DICT_FREEKB / DICT_MEMKB (room, free memory).
# Encryption on (docs/ENCRYPTION.md): run.sh sets PALM_PACKS, a folder on the drive outside the vault. The packs, and the
# work files while one is made, are then in PALM_PACKS/Dict/<id>, and PALM/Dict/<id> (in RAM) is a link to it; the room
# is measured there. Unset (encryption off, tests): everything in PALM/Dict, as before.
cd "$(dirname "$0")"
export LC_ALL=C
PAUSE_LOCKED=1
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
P=${DICT_PALM:-./vfs/app_card/PALM}
D=$P/Dict
K=$D   # where packs and work files are
if [ -n "${PALM_PACKS:-}" ]; then K=$PALM_PACKS/Dict; case $K in /*) ;; *) K=$(pwd)/$K;; esac; fi
REQ=$D/req ST=$D/status LIST=$D/dictlist CAT=$D/dicts.txt
LOG=${DICT_LOG:-./dict.log}
UA='pocket-pumpkin-Dict/1.0'
STALL=${DICT_STALL:-60}
DB=${DICT_BUILD:-./bin/dictbuild}
log() { echo "$(date '+%F %T') $*" >> "$LOG"; }   # states only: no words looked up (there are none here anyway)
status() { [ "$*" = "$cur" ] && return 0; cur=$*; echo "$*" > "$ST.tmp" && mv "$ST.tmp" "$ST"; }
cur=
num() { case $1 in ''|*[!0-9]*) return 1;; esac; return 0; }
okid() { case $1 in ''|*[!a-z0-9_-]*) return 1;; esac; [ ${#1} -le 31 ]; }
freekb() { if [ -n "${DICT_FREEKB:-}" ]; then echo "$DICT_FREEKB"; else df -Pk "$K" 2>/dev/null | awk 'NR == 2 { print $4 }'; fi; }
memkb() {   # free memory, KB: MemAvailable, or (older kernels) free + buffers + cache; nothing when unknown
  if [ -n "${DICT_MEMKB:-}" ]; then echo "$DICT_MEMKB"; return; fi
  awk '/^MemAvailable:/ { a = $2 } /^(MemFree|Buffers|Cached):/ { f += $2 } END { if (a) print a; else if (f) print f }' /proc/meminfo 2>/dev/null
}
wifi() {
  case ${DICT_WIFI:-} in 1) return 0;; 0) return 1;; @*) [ "$(cat "${DICT_WIFI#@}" 2>/dev/null)" = 1 ]; return;; esac
  s=$(lipc-get-prop com.lab126.wifid cmState 2>/dev/null)
  [ -n "$s" ] && { [ "$s" = CONNECTED ]; return; }
  [ "$(cat /sys/class/net/${DEV_WIFI_IF:-wlan0}/operstate 2>/dev/null)" = up ] && ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | grep -q 'inet addr'
}
caturl() {
  u=${DICT_URL:-}
  [ -z "$u" ] && [ -s "$D/dictsurl" ] && read -r u < "$D/dictsurl"
  case $u in http://*|https://*) echo "$u";; *) echo https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/store/dicts.txt;; esac
}

# one catalog line, checked: sets ID NAME BYTES URL LIC SUM; false for a line that is not one
parse() {
  case $1 in '#'*|'') return 1;; esac
  IFS='|' read -r ID NAME BYTES KIND URL LIC SUM <<EOF
$1
EOF
  okid "$ID" && num "$BYTES" && [ "$KIND" = dictd ] || return 1
  case $URL in http://*.tar.xz|https://*.tar.xz) ;; *) return 1;; esac
  case $URL in *' '*) return 1;; esac
  SUM=$(printf %s "$SUM" | tr -d '\r ')
  if [ -n "$SUM" ]; then [ ${#SUM} = 128 ] || return 1; case $SUM in *[!0-9a-f]*) return 1;; esac; fi
  NAME=$(printf %s "$NAME" | tr -d '\r|'); [ -n "$NAME" ] || NAME=$ID
  LIC=$(printf %s "$LIC" | tr -d '\r|')
  return 0
}
find_id() {   # find_id ID: its catalog line parsed
  [ -f "$CAT" ] || return 1
  while IFS= read -r l; do parse "$l" && [ "$ID" = "$1" ] && return 0; done < "$CAT"
  return 1
}
# linkpack ID: (encryption on) PALM/Dict/<id> made a link to the pack on the drive; a folder of that name in RAM is an older
# copy that was not whole (whole ones are never replaced here) and goes
linkpack() {
  [ "$K" = "$D" ] && return 0
  if [ -h "$D/$1" ]; then rm -f "$D/$1"; elif [ -e "$D/$1" ]; then rm -rf "$D/$1"; fi
  ln -s "$K/$1" "$D/$1"
}
infoval() { sed -n "s/^$2 //p" "$1/info" 2>/dev/null | head -n 1 | tr -d '\r|'; }

# PALM/Dict/dictlist from the catalog kept and the packs on the card
views() {
  : > "$LIST.tmp"
  seen=' '
  if [ -f "$CAT" ]; then
    while IFS= read -r l; do
      parse "$l" || continue
      case $seen in *" $ID "*) continue;; esac
      seen="$seen$ID "
      if [ -f "$D/$ID/info" ]; then
        kb=$(du -sk "$D/$ID/" 2>/dev/null | cut -f1); lic=$(infoval "$D/$ID" licence)
        echo "$ID|$NAME|$(( ${kb:-0} * 1024 ))|have|${lic:-$LIC}" >> "$LIST.tmp"
      else
        echo "$ID|$NAME|$BYTES|new|$LIC" >> "$LIST.tmp"
      fi
    done < "$CAT"
  fi
  for d in "$D"/*; do
    [ -f "$d/info" ] || continue
    id=${d##*/}; okid "$id" || continue
    case $seen in *" $id "*) continue;; esac
    nm=$(infoval "$d" name); kb=$(du -sk "$d/" 2>/dev/null | cut -f1)
    echo "$id|${nm:-$id}|$(( ${kb:-0} * 1024 ))|local|$(infoval "$d" licence)" >> "$LIST.tmp"
  done
  mv "$LIST.tmp" "$LIST"
}

list() {
  wifi || { status "error: No Wi-Fi. Dictionaries and their list come only over Wi-Fi."; return; }
  status "busy list"
  t=$D/.dicts.new
  curl -fsSL -m 60 -A "$UA" --max-filesize 1000000 -o "$t" "$(caturl)" 2>>"$LOG"; r=$?
  if [ $r = 60 ] || [ $r = 77 ] || [ $r = 35 ]; then curl -fsSL -k -m 60 -A "$UA" --max-filesize 1000000 -o "$t" "$(caturl)" 2>>"$LOG"; r=$?; fi
  if [ $r != 0 ] || [ ! -s "$t" ]; then rm -f "$t"; log "list failed ($r)"; status "error: Could not fetch the list of dictionaries (curl $r)."; return; fi
  n=0; while IFS= read -r l; do parse "$l" && n=$((n + 1)); done < "$t"
  [ $n -gt 0 ] || { rm -f "$t"; log "list: none"; status "error: The list of dictionaries has none in it."; return; }
  mv "$t" "$CAT"; views; log "list: $n"
  status "ok $n dictionar$([ $n = 1 ] && echo y || echo ies) in the list."
}

remote_size() {
  curl -fsSIL -m 30 -A "$UA" "$1" 2>>"$LOG" | tr -d '\r' | awk 'tolower($1) == "content-length:" { n = $2 } END { print n + 0 }'
}
# the percent while it downloads (0 to 59): what curl has received of it, from its progress meter
dlpct() {
  p=$(tail -c 400 "$meter" 2>/dev/null | tr '\r' '\n' | awk -v b="$xzb" '
       NF >= 12 && $1 ~ /^[0-9]+$/ { v = $4; m = 1
         if (v ~ /k$/) m = 1024; else if (v ~ /M$/) m = 1048576; else if (v ~ /G$/) m = 1073741824
         sub(/[kMG]$/, "", v); r = v * m; got = 1 }
       END { if (got) print int(r * 59 / b) }')
  num "$p" || p=0
  [ "$p" -gt 59 ] && p=59
  echo "$p"
}
bdpct() {   # while it builds (60 to 99): dictbuild's stage and percent
  s=$(sed -n 1p "$prog" 2>/dev/null); v=${s##* }; num "$v" || v=0
  echo $((60 + v * 39 / 100))
}
# halt: end what runs: curl (also one still connecting), then dictbuild (it deletes what it wrote of the pack);
# waits until curl's code is written, so nothing comes after clean
halt() {
  i=0
  while [ $i -lt 20 ]; do
    c=$(cat "$cpid" 2>/dev/null); num "$c" && kill "$c" 2>/dev/null
    [ -n "$bp" ] && kill $bp 2>/dev/null
    { [ -s "$cst" ] || [ ! -s "$cpid" ]; } && break
    sleep 0.5 2>/dev/null || sleep 1; i=$((i + 1))
  done
  [ -n "$bp" ] && wait $bp 2>/dev/null; bp=
}
stopped() {   # the app asked to stop: true (and the request taken away)
  [ -f "$REQ" ] && grep -q '^stop' "$REQ" || return 1
  grep -v '^stop' "$REQ" > "$REQ.tmp"; mv "$REQ.tmp" "$REQ"
  return 0
}
# stream [-k]: the download (curl, Wi-Fi only, stopped below 1 KB/s for STALL seconds) into dictbuild unpack; nothing
# of it is kept on the card but the files it holds. dictbuild's code (curl's in $cst), or 100: stopped, 101: Wi-Fi gone.
stream() {
  { curl -fSL $1 -A "$UA" --max-filesize "$((xzb + xzb / 2 + 1048576))" --speed-limit 1024 --speed-time "$STALL" -o - "$URL" 2>"$meter" &
    echo $! > "$cpid"; wait $!; echo $? > "$cst"; } |
    "$DB" unpack "$work" ${SUM:+--sha512 "$SUM"} 2>"$err" & bp=$!
  while kill -0 $bp 2>/dev/null; do
    sleep 1
    p=$(dlpct); [ "$p" -lt "$pm" ] && p=$pm; pm=$p
    status "busy get $ID $((p / 5 * 5))"
    if stopped; then halt; return 100; fi
    if [ ! -s "$cst" ] && ! wifi; then halt; return 101; fi
  done
  wait $bp; r=$?; bp=
  if [ $r != 0 ]; then halt; else
    i=0; while [ ! -s "$cst" ] && [ $i -lt 10 ]; do sleep 1; i=$((i + 1)); done
  fi
  return $r
}
build() {   # dictbuild build in the background: its code, or 100 when stopped
  "$DB" build "$work" "$new" --name "$NAME" --progress "$prog" --drop-input 2>>"$err" & bp=$!
  while kill -0 $bp 2>/dev/null; do
    sleep 1
    p=$(bdpct); [ "$p" -lt "$pm" ] && p=$pm; pm=$p
    status "busy get $ID $((p / 5 * 5)) build"
    if stopped; then kill $bp 2>/dev/null; wait $bp 2>/dev/null; bp=; return 100; fi
  done
  wait $bp; r=$?; bp=
  return $r
}
get() {
  okid "$1" || { status "error: No such dictionary."; return; }
  find_id "$1" || { status "error: $1 is not in the list of dictionaries."; return; }
  if [ -f "$D/$ID/info" ]; then status "ok $NAME is installed."; views; return; fi
  if [ "$K" != "$D" ] && [ -f "$K/$ID/info" ] && linkpack "$ID"; then status "ok $NAME is installed."; views; return; fi   # there, not linked yet
  wifi || { status "error: No Wi-Fi. Dictionaries come only over Wi-Fi."; return; }
  [ -x "$DB" ] || { log "get $ID: no dictbuild"; status "error: The dictionary builder is missing (bin/dictbuild). Install Palm OS again."; return; }
  xzb=$BYTES
  [ "$xzb" -gt 0 ] || xzb=$(remote_size "$URL")
  num "$xzb" && [ "$xzb" -gt 0 ] || { log "get $ID: size unknown"; status "error: Could not find out how big $NAME is."; return; }
  # Room (KB): the download is not saved. English-German (19 MB download): its .dict.dz and .index (1.4 x the download),
  # then dictbuild's work file (2.7 x) and the pack (2.7 x) with the input deleted once read: at most about 5.6 x the
  # download; 6 x and 16 MB to be safe (130 MB for English-German).
  # Memory: dictbuild keeps 25 bytes a headword and the keys (about 1.3 x the download, measured 30 MB for
  # English-German under an ARM emulator); curl next to it: 1.5 x the download + 16 MB.
  xzk=$((xzb / 1024))
  mkdir -p "$K"   # (the room is measured where the pack is made)
  need=$(( xzk * 6 + 16384 )) free=$(freekb)
  if num "$free" && [ "$free" -lt $need ]; then status "error: Not enough room on the Kindle for $NAME ($((need / 1024 + 1)) MB needed)."; return; fi
  need=$(( xzk * 3 / 2 + 16384 )) free=$(memkb)
  if num "$free" && [ "$free" -lt $need ]; then status "error: Not enough free memory for $NAME ($((need / 1024 + 1)) MB needed). Close other apps and try again."; return; fi
  new=$K/.$ID.new work=$K/.$ID.work prog=$K/.$ID.prog meter=$K/.$ID.meter cpid=$K/.$ID.cpid cst=$K/.$ID.cst err=$K/.$ID.err
  clean() { rm -rf "$new" "$work" "$prog" "$prog.tmp" "$meter" "$cpid" "$cst" "$err"; }
  clean
  log "get $ID"
  status "busy get $ID 0"
  pm=0 k=
  while :; do
    stream $k; r=$?
    case $r in
      100) clean; log "get $ID: stopped"; status "ok Stopped. Nothing was installed."; views; return;;
      101) clean; log "get $ID: Wi-Fi gone"; status "error: Wi-Fi went away while downloading $NAME. Nothing was installed."; return;;
    esac
    c=$(cat "$cst" 2>/dev/null)
    # the Kindle's certificates are old: once more without checking them (the SHA-512 still checks the download)
    if [ -z "$k" ] && { [ "$c" = 60 ] || [ "$c" = 77 ] || [ "$c" = 35 ]; }; then log "get $ID: curl $c, again with -k"; clean; k=-k; continue; fi
    break
  done
  tr '\r' '\n' < "$meter" 2>/dev/null | grep '^curl: ' >> "$LOG"
  cat "$err" >> "$LOG" 2>/dev/null
  why=$(grep '^dictbuild: ' "$err" 2>/dev/null | grep -v 'unpacked' | tail -n 1 | sed 's/^dictbuild: //' | cut -c1-100)
  if [ "$c" != 0 ] && [ -n "$c" ] && [ "$c" != 23 ]; then clean; log "get $ID: curl $c, dictbuild $r"; status "error: The download of $NAME stopped (curl $c). Nothing was installed."; return; fi
  if [ $r != 0 ]; then clean; log "get $ID: unpack $r"; status "error: Could not unpack $NAME${why:+: $why}. Nothing was installed."; return; fi
  rm -f "$meter" "$cpid" "$cst"
  r=0; build || r=$?
  if [ $r = 100 ]; then clean; log "get $ID: stopped while building"; status "ok Stopped. Nothing was installed."; views; return; fi
  cat "$err" >> "$LOG" 2>/dev/null
  why=$(grep '^dictbuild: ' "$err" 2>/dev/null | grep -v 'unpacked\|headwords' | tail -n 1 | sed 's/^dictbuild: //' | cut -c1-100)
  if [ $r != 0 ] || [ ! -f "$new/info" ] || [ ! -f "$new/index" ] || [ ! -f "$new/entries" ]; then clean; log "get $ID: build $r"; status "error: Could not build $NAME${why:+: $why}. Nothing was installed."; return; fi
  rm -rf "$work" "$prog" "$prog.tmp" "$err"
  rm -rf "$K/.$ID.old"
  [ -d "$K/$ID" ] && mv "$K/$ID" "$K/.$ID.old"
  mv "$new" "$K/$ID" && rm -rf "$K/.$ID.old"
  if ! linkpack "$ID"; then log "get $ID: no link"; status "error: $NAME was made but cannot be opened yet. Start Palm OS again."; return; fi
  log "get $ID: installed"
  status "ok $NAME is installed."
  views
}

remove() {
  okid "$1" && { [ -d "$D/$1" ] || [ -d "$K/$1" ]; } || { status "error: No such dictionary on the Kindle."; views; return; }
  # on the drive (encryption on): out of the way at once, then the link, then the files
  if [ "$K" != "$D" ] && [ -d "$K/$1" ]; then rm -rf "$K/.$1.old"; mv "$K/$1" "$K/.$1.old"; fi
  if [ -h "$D/$1" ]; then rm -f "$D/$1"; else rm -rf "$D/$1"; fi
  [ "$K" != "$D" ] && rm -rf "$K/.$1.old"
  log "removed $1"
  views
  status "ok Removed."
}

handle() {
  case $1 in
    list) list;;
    get) get "$2";;
    remove) remove "$2";;
    stop) ;;   # nothing runs
  esac
}

mkdir -p "$D"
for w in "$D" "$K"; do   # what a download or build cut short left
  rm -rf "$w"/.*.new "$w"/.*.work "$w"/.*.prog "$w"/.*.prog.tmp "$w"/.*.meter "$w"/.*.cpid "$w"/.*.cst "$w"/.*.err "$w"/.*.old 2>/dev/null
done
rm -f "$D/.dicts.new"
bp= cpid=
trap '[ -n "$cpid" ] && [ -f "$cpid" ] && kill "$(cat "$cpid")" 2>/dev/null; [ -n "$bp" ] && kill $bp 2>/dev/null; rm -f "$REQ.run"; exit 0' INT TERM HUP
if [ -z "${DICT_ONCE:-}" ]; then rm -f "$REQ"; status idle; fi   # what was asked before a restart is old
views
while :; do
  if [ -s "$REQ" ]; then
    mv "$REQ" "$REQ.run"
    while read -r verb a _ <&3; do handle "$verb" "$a"; done 3< "$REQ.run"   # on 3: curl does not read it
    rm -f "$REQ.run"
  fi
  [ -n "${DICT_ONCE:-}" ] && break
  pause 2
done
