#!/bin/sh
# videotext.sh: the pages for the Videotext app. Waits for its requests (PALM/Videotext/request: "station page sub n")
# and writes PALM/Videotext/page (videotext.lua) and status ("ok n" or "error n: why"). ORF is read live from
# text.orf.at, one page per request. ARD, WDR, NDR, SWR and SR come from the community scraper
# github.com/defgsus/teletext-archive-YEAR (a few times a day, no licence stated); a station's file is fetched when
# the station is opened and kept for 3 hours. HR is read live from its own web teletext, one page per request. BBC has
# no teletext any more: its pages are made from the BBC's news feeds, kept for 15 minutes. No account, nothing sent but the page number.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Videotext
CARD=./vfs/app_card/PALM
# station files are public and large (up to 8 MB each): on the drive, not in memory (with encryption on, the folder
# Palm OS runs in is a RAM disk)
if [ -d /mnt/us/pumpkin ]; then CACHE=/mnt/us/pumpkin/cache/videotext; else CACHE=./cache/videotext; fi
UA="pocket-pumpkin-videotext"
. ./tlsget.sh             # vget: the Kindle's own certificate bundles, always checked

log() { echo "videotext: $*" >> ./videotext.log; }
status() { echo "$1" > "$D/.status" && mv "$D/.status" "$D/status"; }
get() {  # get URL FILE MAXBYTES: https only, certificates checked, no fallback
  vget "$1" "$2" -m 60 --connect-timeout 15 --proto =https --proto-redir =https --max-redirs 2 --max-filesize "$3" \
    -A "$UA" 2>>./videotext.log
}
snapshot() {  # snapshot NAME: the station's file in $CACHE, refreshed when older than 3 hours
  f="$CACHE/$1.ndjson"; now=$(date +%s); then=$(cat "$f.at" 2>/dev/null)
  [ -s "$f" ] && [ $((now - ${then:-0})) -lt 10800 ] && return 0
  mkdir -p "$CACHE"
  # a new repository each year; VIDEOTEXT_YEAR is for tests
  y=${VIDEOTEXT_YEAR:-$(date +%Y)}
  for year in "$y" $((y - 1)); do
    if get "https://raw.githubusercontent.com/defgsus/teletext-archive-$year/master/docs/snapshots/$1.ndjson" "$f.tmp" 8000000 && [ -s "$f.tmp" ]; then
      mv "$f.tmp" "$f"; echo "$now" > "$f.at"; return 0
    fi
  done
  rm -f "$f.tmp"
  [ -s "$f" ]   # offline: the old one will do
}
bbcfeeds() {  # the BBC's four news feeds in $CACHE, refreshed when older than 15 minutes
  mkdir -p "$CACHE"
  for s in top:news/rss.xml world:news/world/rss.xml tech:news/technology/rss.xml sport:sport/rss.xml; do
    f="$CACHE/bbc_${s%%:*}.xml"; now=$(date +%s); then=$(cat "$f.at" 2>/dev/null)
    [ -s "$f" ] && [ $((now - ${then:-0})) -lt 900 ] && continue
    if get "https://feeds.bbci.co.uk/${s#*:}" "$f.tmp" 1000000 && [ -s "$f.tmp" ]; then mv "$f.tmp" "$f"; echo "$now" > "$f.at"
    else rm -f "$f.tmp"; fi
  done
  [ -s "$CACHE/bbc_top.xml" ]   # offline: the old ones will do
}
page() {  # page STATION PAGE SUB N
  case $3 in [0-9]|[0-9][0-9]) ;; *) status "error $4: no such page"; return;; esac
  case $2 in
    0) case $1 in   # contents: made here for a station file, the station's own index elsewhere
         ard|wdr|ndr|swr_bw|sr) ;;
         hr) set -- "$1" 102 1 "$4" ;;
         *) set -- "$1" 100 1 "$4" ;;
       esac ;;
    1) lua ./videotext.lua sources "$1" > "$D/.page" 2>>./videotext.log && mv "$D/.page" "$D/page" && status "ok $4"; return ;;
    [1-8][0-9][0-9]) ;;
    *) status "error $4: no such page"; return ;;
  esac
  case $1 in
    me) lua ./videotext.lua own "$CARD" "$2" > "$D/.page" 2>>./videotext.log ;;
    orf1|orf2|orfiii|sportplus)
      get "https://text.orf.at/channel/$1/page/$2/$3.html" "$D/.orf" 500000 || { status "error $4: ORF has no page $2, or no connection"; return; }
      lua ./videotext.lua orf "$D/.orf" "$1" "$2" "$3" "$(date '+%d.%m %H:%M')" > "$D/.page" 2>>./videotext.log ;;
    hr)
      get "https://www.hr-text.hr-fernsehen.de/ttxweb/?page=$2&sub=$((${3#0}))" "$D/.hr" 500000 || { status "error $4: no connection to hr-text"; return; }
      lua ./videotext.lua hr "$D/.hr" "$2" "$3" "$(date '+%d.%m %H:%M')" > "$D/.page" 2>>./videotext.log ;;
    bbc)
      status "busy $4"
      bbcfeeds || { status "error $4: couldn't load the BBC feeds"; return; }
      lua ./videotext.lua bbc "$CACHE" "$2" "$(date '+%d.%m %H:%M')" > "$D/.page" 2>>./videotext.log ;;
    ard|wdr|ndr|swr_bw|sr)
      status "busy $4"
      snapshot "$1" || { status "error $4: couldn't load the station"; return; }
      if [ "$2" = 0 ]; then lua ./videotext.lua toc "$CACHE/$1.ndjson" "$1" "$3" > "$D/.page" 2>>./videotext.log
      else lua ./videotext.lua snap "$CACHE/$1.ndjson" "$1" "$2" "$3" > "$D/.page" 2>>./videotext.log; fi ;;
    *) status "error $4: no such station"; return;;
  esac
  [ -s "$D/.page" ] || { status "error $4: couldn't read the page"; return; }
  mv "$D/.page" "$D/page"; status "ok $4"
}

PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
mkdir -p "$D"
[ -f ./videotext.log ] && [ "$(wc -c < ./videotext.log)" -gt 100000 ] && rm -f ./videotext.log
rm -f "$D/request"
while :; do
  if [ -f "$D/request" ]; then
    read -r st pg sub n < "$D/request"; rm -f "$D/request"
    page "$st" "$pg" "$sub" "$n"
  fi
  [ "${1:-}" = once ] && exit 0
  pause 1
done
