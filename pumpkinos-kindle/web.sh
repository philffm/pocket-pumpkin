#!/bin/sh
# web.sh: the pages for the Web app, a small reading browser. Waits for its request (PALM/Web/request: a number, a tab,
# then an address or search words), fetches the page over http or https and writes it cut down to the article
# (web.lua) to PALM/Web/page, with status "ok n" or "error n: why". No cookies, no scripts, nothing kept but that page.
# Words that are not an address are searched at lite.duckduckgo.com.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Web
CACHE=./cache/web         # the fetched page, outside the card: the card is in memory on the device
UA="Mozilla/5.0 (X11; Linux armv7l) pocket-pumpkin reader"
. ./tlsget.sh             # vget: certificates always checked

status() { echo "$1" > "$D/.status" && mv "$D/.status" "$D/status"; }
page() {  # page N INPUT
  url=$(lua ./web.lua address "$2" 2>>./web.log)
  case $url in http://*|https://*|[Hh][Tt][Tt][Pp]://*|[Hh][Tt][Tt][Pp][Ss]://*) ;; *) status "error $1: not an address"; return;; esac
  status "busy $1"
  # ulimit: a server that names no length must not fill the memory either (8 MB of 512-byte blocks at most)
  info=$(ulimit -f 8192 2>/dev/null; vget "$url" "$CACHE/raw" -L -m 45 --connect-timeout 15 --proto =http,https --proto-redir =http,https \
    --max-redirs 6 --max-filesize 3000000 --compressed -A "$UA" -w '%{url_effective}\n%{content_type}' 2>>./web.log)
  r=$?
  if [ $r != 0 ]; then
    case $r in
      6|7) status "error $1: can't reach that server";;
      22) status "error $1: the server has no such page";;
      28) status "error $1: it took too long";;
      63) status "error $1: the page is too large";;
      *) if tls_bad $r; then status "error $1: the certificate is not valid"; else status "error $1: couldn't load it"; fi;;
    esac
    rm -f "$CACHE/raw"; return
  fi
  final=$(echo "$info" | sed -n 1p); type=$(echo "$info" | sed -n 2p)
  case $type in
    ""|text/html*|application/xhtml*|text/plain*) ;;
    *) rm -f "$CACHE/raw"; status "error $1: that is not a page (${type%%;*})"; return;;
  esac
  lua ./web.lua page "$CACHE/raw" "$final" "$type" > "$D/.page" 2>>./web.log && [ -s "$D/.page" ]; r=$?
  rm -f "$CACHE/raw"
  [ $r = 0 ] || { status "error $1: couldn't read the page"; return; }
  mv "$D/.page" "$D/page"; status "ok $1"
}

PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
mkdir -p "$D" "$CACHE"
[ -f ./web.log ] && [ "$(wc -c < ./web.log)" -gt 100000 ] && rm -f ./web.log
rm -f "$D/request"
TAB=$(printf '\t')
while :; do
  if [ -f "$D/request" ]; then
    IFS="$TAB" read -r n input < "$D/request"; rm -f "$D/request"
    page "$n" "$input"
  fi
  pause 1
done
