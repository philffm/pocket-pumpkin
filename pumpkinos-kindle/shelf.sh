#!/bin/sh
# shelf.sh: network side of Shelf (more apps, from this repository and other sources: docs/SHELF-SOURCES.md).
# Started by run.sh. Waits for the Palm app to drop PALM/Shelf/request:
#   index      fetch every source's index.txt and merge them into PALM/Shelf/index.txt
#   get <id>   fetch that app's files (index columns 5 and 6) into PALM/Shelf/dl/, each checked against its
#              SHA-256; Shelf then installs them. A file that doesn't match is deleted.
#   usb        your own Palm files: the .prc and .pdb in /mnt/us/palm (put there over USB) are copied into
#              PALM/Shelf/dl/usb/ and listed in PALM/Shelf/usb.txt; Shelf installs them. The originals move to
#              /mnt/us/palm/installed/, so the folder shows what is still to come.
#   unstale F..  database folders in vfs/app_storage that Palm OS doesn't know (left over, they block a new
#              install) are moved aside to pumpkin/stale/ (encrypted: PALM/Shelf/stale); see unstale() below.
# Then writes PALM/Shelf/status ("ok ..." or "error ...") and PALM/Shelf/done.
# SHELF_URL (environment or pumpkin/shelf.conf) points the main source elsewhere, e.g. a fork or a test server.
# SHELF_SOURCES in shelf.conf adds sources of your own: name=url, separated by spaces.
#
# Software updates (the System app, and Home's update card) go through PALM/Update:
#   request "check"    read dist/latest.txt (version, size, sha256, what's new) into PALM/Update/latest
#   request "install"  download the package to /mnt/us/pumpkin-update.tgz, check its SHA-256, write
#                      pumpkin-update.ok; run.sh unpacks it once Palm OS has closed (launch "update")
#   request "info"     free storage, Wi-Fi state and the radio (radio 0: flight mode) into PALM/System/info
#   PALM/Update/state  "current 0.28" | "available 0.29" | "downloading 45" | "ready 0.29" | "error ..."
#   PALM/Update/auto   "daily" (default), "weekly" or "off": how often to check on its own
# Nothing is downloaded until "install". UPDATE_URL points at the dist folder (forks, test servers).
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Shelf
SHELF_URL=${SHELF_URL:-https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/store}
VELIN_URL=${VELIN_URL:-https://raw.githubusercontent.com/philffm/velin-nav/main/palmos/store}
[ -f ./shelf.conf ] && . ./shelf.conf
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./shelf.log; }
status() { echo "$*" > "$D/status"; log "$*"; }
# downloads always check the certificate (tlsget.sh; without it, plain curl, which checks too: never -k)
[ -r ./tlsget.sh ] && . ./tlsget.sh || { vget() { vget_u=$1; vget_o=$2; shift 2; curl -fsS "$@" -o "$vget_o" "$vget_u"; }; tls_bad() { case $1 in 35|51|58|59|60|77|83|90|91) return 0;; esac; return 1; }; }
TLSMSG="the server's certificate could not be verified"
get() {  # slow Wi-Fi: up to 10 minutes and two retries for a big app (Puzzles is 700 KB); errors go to the log
  vget "$1" "$2" -m 600 --retry 2 2>>./shelf.log   # curl's code: tls_bad tells a certificate failure
}
U=./vfs/app_card/PALM/Update
UPDATE_URL=${UPDATE_URL:-https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/dist}
HOME_P=${PUMPKIN_HOME:-$(pwd)}   # pumpkin/ on the drive (Palm OS may run from RAM when encrypted)
PKG=$(dirname "$HOME_P")/pumpkin-update.tgz
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi; }

# free space in KB on the drive of a folder
freekb() { df -k "$1" 2>/dev/null | awk 'NR == 2 { print $4 }'; }

# the sources, first wins: name|url|the ids it may provide (empty: any)
sources() {
  echo "velin|$VELIN_URL|ride"
  echo "kindle-palmos|$SHELF_URL|"
  echo "palmdb|$SHELF_URL/classics|"
  for x in $SHELF_SOURCES; do
    n=$(echo "${x%%=*}" | tr -cd 'A-Za-z0-9._-'); case $x in *=*) [ -n "$n" ] && echo "$n|${x#*=}|";; esac
  done
}

# merge one source into index.new and urls.new. An id, or a Palm app (creator), taken by an earlier source is
# skipped. File names stay plain in the index; where each comes from goes to urls.txt.
merge() {  # merge INDEX NAME URL IDS
  awk -F'|' -v src="$2" -v base="$3" -v only="$4" -v idx="$D/index.new" -v urls="$D/urls.new" '
    BEGIN { while ((getline l < idx) > 0) { split(l, f, "|"); id[f[1]] = 1; if (f[7] != "") cr[f[7]] = 1 } close(idx) }
    { sub(/\r$/, "") }
    /^#/ || NF < 8 { next }
    $1 !~ /^[a-z0-9._-]+$/ || id[$1] || ($7 != "" && cr[$7]) { next }
    only != "" && index(" " only " ", " " $1 " ") == 0 { next }
    { n = split($5, file, ","); names = ""; list = ""; ok = n > 0
      for (i = 1; i <= n; i++) {
        url = file[i]; name = url; sub(/.*\//, "", name); gsub(/%20/, " ", name)
        if (url !~ /\//) url = base "/apps/" url
        else if (url !~ /^https:\/\// && !(url ~ /^file:\/\// && base ~ /^file:\/\//)) ok = 0
        if (name !~ /^[A-Za-z0-9_][A-Za-z0-9 ._+()-]*$/) ok = 0
        gsub(/ /, "%20", url)
        sep = i > 1 ? "," : ""; names = names sep name; list = list "" $1 "|" name "|" url "\n"
      }
      if (!ok) next
      id[$1] = 1; if ($7 != "") cr[$7] = 1
      printf "%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s|%s\n", $1, $2, $3, $4, names, $6, $7, $8, $9, $10, $11, src >> idx
      printf "%s", list >> urls
    }' "$1"
}

getlist() {  # a list is small: a source that stalls must not hold up everything else. It holds the apps' SHA-256s: checked too
  vget "$1" "$2" -m 30 --retry 1 2>>./shelf.log
}

fetch_index() {
  mkdir -p "$D/src"
  : > "$D/index.new"; : > "$D/urls.new"
  missing=; main=; badcert=
  sources > "$D/sources.tmp"
  while IFS='|' read -r name url only; do
    getlist "$url/index.txt" "$D/src/$name.tmp" < /dev/null; r=$?
    tls_bad $r && { badcert=1; log "$name: $TLSMSG (curl $r), its list is not read"; }
    if [ $r = 0 ] && grep -q '|' "$D/src/$name.tmp"; then
      mv "$D/src/$name.tmp" "$D/src/$name.txt"
      [ "$name" = kindle-palmos ] && main=1
    else   # not reachable: the list it gave last time, so that nothing looks like it has gone or changed back
      rm -f "$D/src/$name.tmp"; missing="$missing $name"
    fi
    [ -f "$D/src/$name.txt" ] && merge "$D/src/$name.txt" "$name" "$url" "$only"
  done < "$D/sources.tmp"
  rm -f "$D/sources.tmp"
  if [ -s "$D/index.new" ]; then
    mv "$D/index.new" "$D/index.txt"; mv "$D/urls.new" "$D/urls.txt"
  else
    rm -f "$D/index.new" "$D/urls.new"
  fi
  if [ -z "$main" ] && [ -n "$badcert" ]; then status "error: $TLSMSG"
  elif [ -z "$main" ] || [ ! -s "$D/index.txt" ]; then status "error: no answer from GitHub (Wi-Fi on?)"
  else
    [ -n "$missing" ] && log "sources not reachable:$missing"
    status "ok $(grep -c '|' "$D/index.txt") apps on the shelf"
  fi
}

fetch_app() {
  line=$(grep "^$1|" "$D/index.txt" | head -1)
  [ -n "$line" ] || { status "error: $1 is not on the shelf"; return; }
  files=$(echo "$line" | cut -d'|' -f5); sums=$(echo "$line" | cut -d'|' -f6)
  mkdir -p "$D/dl"
  kb=$(echo "$line" | cut -d'|' -f4); need=$(( ${kb:-0} * 2 + 512 )); free=$(freekb "$D")
  if [ -n "$free" ] && [ "$free" -lt "$need" ]; then status "error: not enough space ($((need / 1024 + 1)) MB needed, $((free / 1024)) MB free)"; return; fi
  i=1
  oldifs=$IFS; IFS=,
  for f in $files; do
    IFS=$oldifs
    want=$(echo "$sums" | cut -d',' -f$i); i=$((i + 1))
    case $f in */*|..*) status "error: bad file name $f"; return;; esac
    url=$(awk -F'|' -v id="$1" -v f="$f" '$1 == id && $2 == f { print $3; exit }' "$D/urls.txt" 2>/dev/null)
    [ -n "$url" ] || url="$SHELF_URL/apps/$(echo "$f" | sed 's/ /%20/g')"   # a list from before this version
    get "$url" "$D/dl/$f.part"; r=$?
    if [ $r != 0 ]; then rm -f "$D/dl/$f.part"
      if tls_bad $r; then status "error: certificate not verified, $f not installed"; else status "error: download of $f failed"; fi; return
    fi
    if [ "$(sha "$D/dl/$f.part")" != "$want" ]; then rm -f "$D/dl/$f.part"; status "error: $f didn't match its checksum"; return; fi
    mv "$D/dl/$f.part" "$D/dl/$f"
  done
  IFS=$oldifs
  status "ok $1"
}

# ---- your own files
fetch_usb() {
  src=$(dirname "$HOME_P")/palm
  mkdir -p "$src" "$D/dl/usb"
  rm -f "$D/usb.txt" "$D/dl/usb/"*
  n=0
  for f in "$src"/*; do
    [ -f "$f" ] || continue
    case $f in *.prc|*.PRC|*.pdb|*.PDB|*.pqa|*.PQA) ;; *) continue;; esac
    b=$(basename "$f")
    if cp "$f" "$D/dl/usb/$b"; then
      echo "$b" >> "$D/usb.txt"; n=$((n + 1))
      mkdir -p "$src/installed"; mv "$f" "$src/installed/$b"
    fi
  done
  if [ $n = 0 ]; then status "error: no .prc or .pdb files in $src"; else status "ok usb $n"; fi
}

# ---- folders of databases that Palm OS no longer knows
# A database is the folder vfs/app_storage/<Name>_<hex of the name's bytes> (PumpkinOS storage.c, StoEscapeName).
# When such a folder is left behind (a remove whose rmdir failed, a header that doesn't load, a torn vault copy),
# PumpkinOS can't create the database again: mkdir fails with "File exists" and the install fails.
# "unstale F..." (from Shelf, only for names DmFindDatabase doesn't find) moves those folders aside, never deletes:
# plain: pumpkin/stale/; encrypted (Palm OS runs from RAM): PALM/Shelf/stale in the card, which is sealed with the
# vault, so nothing that was encrypted lands on the drive in the clear. A second one gets -1, -2... at the end.
STO=${SHELF_STORAGE:-./vfs/app_storage}
stale_dir() {
  [ -n "$SHELF_STALE" ] && { echo "$SHELF_STALE"; return; }
  if [ "$(cd "$HOME_P" 2>/dev/null && pwd -P)" = "$(pwd -P)" ]; then echo "$HOME_P/stale"; else echo "$D/stale"; fi
}
stale_ok() {  # a name StoEscapeName can make: [A-Za-z0-9_] for each byte, "_", then two hex digits for each byte
  case $1 in ''|*[!A-Za-z0-9_]*) return 1;; esac
  hex=${1##*_}; pre=${1%_*}
  case $hex in ''|*[!0-9A-F]*) return 1;; esac
  [ -n "$pre" ] && [ $((${#pre} * 2)) = ${#hex} ]
}
# Apps on the drive (encrypted, vault.sh vault_apps_link): the RAM copy links an app's folder to pumpkin/apps/<F>. PumpkinOS
# empties it through the link when Shelf removes or updates the app, but the link stays (rmdir fails on a link) and
# the new install fails (mkdir: File exists). Only such a link of our own goes: the link, then the folder on the drive
# if it is empty, else it is moved to pumpkin/stale (it holds an app's public code). 0: dropped, so Shelf tries again.
unstale_link() {
  [ -L "$STO/$1" ] && [ "$(readlink "$STO/$1")" = "$HOME_P/apps/$1" ] || return 1
  rm -f "$STO/$1" || return 1
  t=$HOME_P/apps/$1
  if [ -d "$t" ] && ! rmdir "$t" 2>/dev/null; then
    mkdir -p "$HOME_P/stale"; to=$HOME_P/stale/$1; k=0
    while [ -e "$to" ]; do k=$((k + 1)); to=$HOME_P/stale/$1-$k; done
    mv "$t" "$to" 2>>./shelf.log
  fi
  log "unstale: $1 was a link to pumpkin/apps, dropped"
  return 0
}
unstale() {
  moved=0; bad=0; dir=$(stale_dir)
  for f in "$@"; do
    if ! stale_ok "$f"; then log "unstale: refused '$f'"; bad=$((bad + 1)); continue; fi
    if unstale_link "$f"; then moved=$((moved + 1)); continue; fi
    [ -d "$STO/$f" ] && [ ! -L "$STO/$f" ] || continue   # nothing left behind: the usual case
    mkdir -p "$dir" || { bad=$((bad + 1)); continue; }
    to=$dir/$f; k=0
    while [ -e "$to" ]; do k=$((k + 1)); to=$dir/$f-$k; done
    if mv "$STO/$f" "$to" 2>>./shelf.log && [ ! -e "$STO/$f" ] && [ -d "$to" ]; then
      moved=$((moved + 1)); log "unstale: $f moved to $to"
    else bad=$((bad + 1)); log "unstale: could not move $f"; fi
  done
  if [ $bad -gt 0 ]; then status "error: $bad old folders could not be moved aside"; else status "ok unstale $moved"; fi
}

# ---- software update
current() { cat "$HOME_P/VERSION" 2>/dev/null || echo 0; }
newer() {  # newer A B: A is a higher version than B (0.28 > 0.27.2)
  awk -v a="$1" -v b="$2" 'BEGIN { n = split(a, x, "."); m = split(b, y, "."); k = n > m ? n : m
    for (i = 1; i <= k; i++) { if (x[i] + 0 > y[i] + 0) exit 0; if (x[i] + 0 < y[i] + 0) exit 1 } exit 1 }'
}
ustate() { echo "$*" > "$U/state.tmp"; mv "$U/state.tmp" "$U/state"; log "update: $*"; }
check_update() {
  mkdir -p "$U"
  date +%s > "$U/checked"
  get "$UPDATE_URL/latest.txt" "$U/latest.tmp"; r=$?
  if [ $r != 0 ] || ! grep -q '^version ' "$U/latest.tmp" 2>/dev/null; then
    rm -f "$U/latest.tmp"
    if tls_bad $r; then log "Update server certificate could not be verified; not updating (curl $r)"; ustate "error: certificate not verified, no update"
    else ustate "error: no answer from GitHub (Wi-Fi on?)"; fi
    return 1
  fi
  mv "$U/latest.tmp" "$U/latest"
  settle
}
settle() {  # state from what is known, without the network
  # run.sh could not unpack the last package (nothing was changed): say so once
  [ -s "$PKG.failed" ] && { ustate "$(head -1 "$PKG.failed")"; rm -f "$PKG.failed"; return; }
  v=$(sed -n 's/^version //p' "$U/latest" 2>/dev/null | head -1)
  [ -n "$v" ] || { ustate "current $(current)"; return; }
  if [ -f "$PKG.ok" ] && [ "$(cat "$PKG.ok")" = "$(sed -n 's/^sha256 //p' "$U/latest")" ]; then ustate "ready $v"
  elif newer "$v" "$(current)"; then ustate "available $v"
  else ustate "current $(current)"; fi
}
install_update() {
  check_update || return
  case $(cat "$U/state") in available*) ;; *) return;; esac
  v=$(sed -n 's/^version //p' "$U/latest"); want=$(sed -n 's/^sha256 //p' "$U/latest"); size=$(sed -n 's/^size //p' "$U/latest")
  file=$(sed -n 's/^file //p' "$U/latest"); file=${file:-pumpkin-kindle-armhf.tar.gz}
  case $file in */*|..*) ustate "error: bad file name"; return;; esac
  need=$(( ${size:-0} * 4 / 1024 + 1024 )); free=$(freekb "$(dirname "$PKG")")   # the package, and room to unpack it
  if [ -n "$free" ] && [ "$free" -lt "$need" ]; then ustate "error: not enough space ($((need / 1024 + 1)) MB needed, $((free / 1024)) MB free)"; return; fi
  rm -f "$PKG" "$PKG.ok"
  ustate "downloading 0"
  get "$UPDATE_URL/$file" "$PKG.part" &
  dl=$!
  while kill -0 $dl 2>/dev/null; do   # progress for the System app, every 2 seconds
    sleep 2
    have=$(wc -c < "$PKG.part" 2>/dev/null || echo 0)
    [ "${size:-0}" -gt 0 ] && ustate "downloading $((have * 100 / size))"
  done
  wait $dl; r=$?   # curl's code (get is that one curl)
  if [ $r != 0 ]; then rm -f "$PKG.part"
    if tls_bad $r; then log "Update server certificate could not be verified; not updating (curl $r)"; ustate "error: certificate not verified, no update"
    else ustate "error: download failed (see shelf.log)"; fi
    return
  fi
  if [ "$(sha "$PKG.part")" != "$want" ]; then rm -f "$PKG.part"; ustate "error: the download didn't match its checksum, try again"; return; fi
  mv "$PKG.part" "$PKG"; echo "$want" > "$PKG.ok"
  ustate "ready $v"
}
auto_check() {  # on its own: daily or weekly, as PALM/Update/auto says
  every=86400
  case $(cat "$U/auto" 2>/dev/null) in off) return;; weekly) every=604800;; esac
  last=$(cat "$U/checked" 2>/dev/null || echo 0)
  [ $(( $(date +%s) - last )) -ge $every ] && check_update
}
system_info() {
  mkdir -p ./vfs/app_card/PALM/System
  free=$(df -k "$HOME_P" 2>/dev/null | awk 'NR == 2 { printf "%.1f", $4 / 1048576 }')
  wifi=$(lipc-get-prop com.lab126.wifid cmState 2>/dev/null)
  radio=$(echo $(lipc-get-prop com.lab126.cmd wirelessEnable 2>/dev/null)); case $radio in 0|1) ;; *) radio='?';; esac   # 0: flight mode
  { echo "version $(current)"; echo "storage ${free:-?}"; echo "wifi ${wifi:-unknown}"; echo "radio $radio"; echo "ssh $(ssh_state)"; [ -n "$(ko_dir)" ] && echo "sshauth $(ssh_auth)"
    # the device (device.sh, through run.sh) and what it has (PALM/System/caps, "name 0|1" lines), when known
    # Tailscale (tailscale.sh), steered by its app
    [ -f ./tailscale.sh ] && { echo "ts $(sh ./tailscale.sh state)"; echo "tsauto $([ -f "$HOME_P/tailscale/auto" ] && echo 1 || echo 0)"; }
    [ -n "$DEV_NAME" ] && echo "model $DEV_NAME"
    [ -s ./vfs/app_card/PALM/System/caps ] && echo "caps $(awk '{ printf "%s%s=%s", (NR > 1 ? " " : ""), $1, $2 }' ./vfs/app_card/PALM/System/caps)"
  } > ./vfs/app_card/PALM/System/info
}

# The SSH server, from System. The program and the keys are KOReader's (dropbear, koreader/settings/SSH). Once you
# choose a sign-in or a port in System, ssh.conf on the drive says how it runs and KOReader's own settings no longer
# matter; until then it runs the way it last ran, or the way KOReader starts it. KOReader sees it through the pid file.
ko_dir() { for d in "$PUMPKIN_KODIR" /mnt/us/koreader; do [ -n "$d" ] && [ -x "$d/dropbear" ] && { echo "$d"; return; }; done; }
SSHCONF=${PUMPKIN_HOME:-.}/ssh.conf
conf() { sed -n "s/^$1=//p" "$SSHCONF" 2>/dev/null | head -1; }
ssh_cmd() {  # the directory and the command line, two lines
  if [ -s "$SSHCONF" ] && k=$(ko_dir) && [ -n "$k" ]; then
    port=$(conf port); case $port in 22|2222) ;; *) port=2222 ;; esac
    # -s: keys only; -n (KOReader's addition): no sign-in at all; neither: a password works too
    case $(conf auth) in open) f=-n ;; password) f= ;; *) f=-s ;; esac
    printf '%s\n./dropbear -E -R -p %s -P /tmp/dropbear_koreader.pid%s\n' "$k" "$port" "${f:+ $f}"; return
  fi
  if [ -s /tmp/pumpkin-ssh ]; then cat /tmp/pumpkin-ssh; return; fi
  # no KOReader (Kindles with Jobman: its dropbear): the one that runs now, started the same way again later
  d=$(pgrep dropbear | head -1)
  if [ -n "$d" ] && [ -r /proc/$d/cmdline ]; then
    printf '%s\n%s\n' "$(readlink /proc/$d/cwd)" "$(tr '\0' ' ' < /proc/$d/cmdline | sed 's/ *$//')"; return
  fi
  k=$(ko_dir); [ -n "$k" ] || return 1
  port=$(sed -n 's/.*\["SSH_port"\] *= *\([0-9]*\).*/\1/p' "$k/settings.reader.lua" 2>/dev/null | head -1)
  nopw=$(grep -q '\["SSH_allow_no_password"\] *= *true' "$k/settings.reader.lua" 2>/dev/null && echo " -n")
  printf '%s\n./dropbear -E -R -p %s -P /tmp/dropbear_koreader.pid%s\n' "$k" "${port:-2222}" "$nopw"
}
ssh_state() {  # "on PORT ADDRESS", "off PORT" or "none"
  c=$(ssh_cmd) || { echo none; return; }
  port=$(printf %s "$c" | sed -n 's/.* -p \([0-9]*\).*/\1/p'); port=${port:-22}   # dropbear's own default; KOReader's line always has -p
  if pgrep dropbear >/dev/null 2>&1; then
    ip=$(ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p')
    echo "on $port ${ip:-?}"
  else echo "off $port"; fi
}
ssh_running() { p=$(cat /tmp/dropbear_koreader.pid 2>/dev/null); [ -n "$p" ] && [ -r /proc/$p/cmdline ] || p=$(pgrep dropbear | head -1); [ -n "$p" ] && tr '\0' ' ' < /proc/$p/cmdline 2>/dev/null | sed 's/ *$//'; }
ssh_auth() {  # "key", "password" or "open": of the server that runs, else of the one that would start
  c=$(ssh_running); [ -n "$c" ] || c=$(ssh_cmd 2>/dev/null | sed -n 2p)
  case " $c " in *" -n "*) echo open ;; *" -s "*) echo key ;; *) echo password ;; esac
}
ssh_set() {  # ssh_set auth|port value: kept, and the server starts again with it if it runs
  [ -n "$(ko_dir)" ] || return
  a=$(conf auth); [ -n "$a" ] || a=$(ssh_auth)
  q=$(conf port); [ -n "$q" ] || q=$(ssh_running | sed -n 's/.* -p \([0-9]*\).*/\1/p'); q=${q:-2222}
  case $1 in auth) a=$2 ;; port) q=$2 ;; esac
  on=; pgrep dropbear >/dev/null 2>&1 && on=1
  [ -n "$on" ] && ssh_off
  printf 'auth=%s\nport=%s\n' "$a" "$q" > "$SSHCONF"
  [ -n "$on" ] && { ssh_gone; ssh_on; }
}
ssh_gone() { i=0; while pgrep dropbear >/dev/null 2>&1 && [ $i -lt 5 ]; do sleep 1; i=$((i + 1)); done; pkill -9 dropbear 2>/dev/null; sleep 1; }   # ssh_on starts none while one is still ending
ssh_apply() {  # at start: a server that runs another way than chosen (KOReader's) starts again the chosen way
  [ -s "$SSHCONF" ] && pgrep dropbear >/dev/null 2>&1 || return 0
  [ "$(ssh_running)" = "$(ssh_cmd | sed -n 2p)" ] && return 0
  ssh_off; ssh_gone; ssh_on
}
ssh_on() {
  pgrep dropbear >/dev/null 2>&1 && return
  c=$(ssh_cmd) || return
  dir=$(printf '%s\n' "$c" | sed -n 1p); cmd=$(printf '%s\n' "$c" | sed -n 2p)
  port=$(printf %s "$cmd" | sed -n 's/.* -p \([0-9]*\).*/\1/p')
  iptables -C INPUT -p tcp --dport "${port:-22}" -j ACCEPT 2>/dev/null || iptables -A INPUT -p tcp --dport "${port:-22}" -m conntrack --ctstate NEW,ESTABLISHED -j ACCEPT 2>/dev/null
  iptables -C OUTPUT -p tcp --sport "${port:-22}" -j ACCEPT 2>/dev/null || iptables -A OUTPUT -p tcp --sport "${port:-22}" -m conntrack --ctstate ESTABLISHED -j ACCEPT 2>/dev/null
  (cd "$dir" && $cmd) >> ./shelf.log 2>&1
  log "ssh on: $cmd"
}
ssh_off() {
  _p=$(ssh_cmd 2>/dev/null | sed -n 's/.* -p \([0-9]*\).*/\1/p')
  [ -s /tmp/dropbear_koreader.pid ] && kill "$(cat /tmp/dropbear_koreader.pid)" 2>/dev/null; pkill dropbear 2>/dev/null
  # the port is closed again (every copy of the two rules that ssh_on adds)
  if [ -n "$_p" ]; then
    while iptables -D INPUT -p tcp --dport "$_p" -m conntrack --ctstate NEW,ESTABLISHED -j ACCEPT 2>/dev/null; do :; done
    while iptables -D OUTPUT -p tcp --sport "$_p" -m conntrack --ctstate ESTABLISHED -j ACCEPT 2>/dev/null; do :; done
  fi
  log "ssh off"; }

mkdir -p "$D" "$U"
# after a start: an installed package, or a download that was cut off, shows as it is now
settle
ssh_apply
system_info
log "shelf started"
n=0
while :; do
  if [ -f "$D/request" ]; then
    req=$(head -1 "$D/request"); rm -f "$D/request"
    case $req in
      index) fetch_index;;
      get\ *) fetch_app "$(echo "${req#get }" | tr -cd 'A-Za-z0-9._-')";;
      usb) fetch_usb;;
      unstale\ *) set -f; unstale ${req#unstale }; set +f;;   # names without spaces, no globbing (checked again in unstale)
      *) status "error: unknown request";;
    esac
    touch "$D/done"
  fi
  if [ -f "$U/request" ]; then   # Home and System may both have added a line
    reqs=$(cat "$U/request"); rm -f "$U/request"
    for req in $reqs; do
      case $req in
        check) check_update;;
        install) install_update;;
        info) system_info;;
        sshon) ssh_on; sleep 1; system_info;;
        sshoff) ssh_off; sleep 1; system_info;;
        tsinstall) echo installing > /var/tmp/tailscale.install; sh ./tailscale.sh install & system_info;;
        tslogout) sh ./tailscale.sh logout; system_info;;
        tson) sh ./tailscale.sh on; system_info;;
        tsoff) sh ./tailscale.sh off; system_info;;
        tsauto) sh ./tailscale.sh auto 1; system_info;;
        tsnoauto) sh ./tailscale.sh auto 0; system_info;;
        sshkey) ssh_set auth key; sleep 1; system_info;;
        sshopen) ssh_set auth open; sleep 1; system_info;;
        sshpass) ssh_set auth password; sleep 1; system_info;;
        sshport22) ssh_set port 22; sleep 1; system_info;;
        sshport2222) ssh_set port 2222; sleep 1; system_info;;
      esac
    done
  fi
  n=$((n + 1))
  [ $((n % 300)) = 30 ] && auto_check   # a minute after start, then every 10 minutes it looks whether a check is due
  pause 2
done
