#!/bin/sh
# shelf.sh: network side of Shelf (more apps from the kindle-palmos repository). Started by run.sh.
# Waits for the Palm app to drop PALM/Shelf/request:
#   index      fetch store/index.txt into PALM/Shelf/index.txt
#   get <id>   fetch that app's files (index columns 5 and 6) into PALM/Shelf/dl/, each checked against its
#              SHA-256; Shelf then installs them. A file that doesn't match is deleted.
# Then writes PALM/Shelf/status ("ok ..." or "error ...") and PALM/Shelf/done.
# SHELF_URL (environment or pumpkin/shelf.conf) points elsewhere, e.g. a fork or a local test server.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Shelf
SHELF_URL=${SHELF_URL:-https://raw.githubusercontent.com/philffm/kindle-palmos/main/store}
[ -f ./shelf.conf ] && . ./shelf.conf
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./shelf.log; }
status() { echo "$*" > "$D/status"; log "$*"; }
get() {  # slow Wi-Fi: up to 10 minutes and two retries for a big app (Puzzles is 700 KB); errors go to the log
  curl -fsS -m 600 --retry 2 -o "$2" "$1" 2>>./shelf.log || curl -fsS -k -m 600 --retry 2 -o "$2" "$1" 2>>./shelf.log
}
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi; }

fetch_index() {
  if get "$SHELF_URL/index.txt" "$D/index.tmp" && grep -q '|' "$D/index.tmp"; then
    mv "$D/index.tmp" "$D/index.txt"
    status "ok $(grep -vc '^#' "$D/index.txt") apps on the shelf"
  else
    rm -f "$D/index.tmp"; status "error: no answer from GitHub (Wi-Fi on?)"
  fi
}

fetch_app() {
  line=$(grep "^$1|" "$D/index.txt" | head -1)
  [ -n "$line" ] || { status "error: $1 is not on the shelf"; return; }
  files=$(echo "$line" | cut -d'|' -f5); sums=$(echo "$line" | cut -d'|' -f6)
  mkdir -p "$D/dl"
  i=1
  for f in $(echo "$files" | tr ',' ' '); do
    want=$(echo "$sums" | cut -d',' -f$i); i=$((i + 1))
    case $f in */*|..*) status "error: bad file name $f"; return;; esac
    url=$(echo "$f" | sed 's/ /%20/g')
    if ! get "$SHELF_URL/apps/$url" "$D/dl/$f.part"; then rm -f "$D/dl/$f.part"; status "error: download of $f failed"; return; fi
    if [ "$(sha "$D/dl/$f.part")" != "$want" ]; then rm -f "$D/dl/$f.part"; status "error: $f didn't match its checksum"; return; fi
    mv "$D/dl/$f.part" "$D/dl/$f"
  done
  status "ok $1"
}

mkdir -p "$D"
log "shelf started"
while :; do
  if [ -f "$D/request" ]; then
    req=$(head -1 "$D/request"); rm -f "$D/request"
    case $req in
      index) fetch_index;;
      get\ *) fetch_app "$(echo "${req#get }" | tr -cd 'A-Za-z0-9_-')";;
      *) status "error: unknown request";;
    esac
    touch "$D/done"
  fi
  sleep 2
done
