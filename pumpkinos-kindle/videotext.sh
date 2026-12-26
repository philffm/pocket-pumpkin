#!/bin/sh
# videotext.sh: the pages for the Videotext app. Waits for its requests (PALM/Videotext/request: "station page sub n")
# and writes PALM/Videotext/page (videotext.lua) and status ("ok n" or "error n: why"). ORF is read live from
# text.orf.at, one page per request; ARD, HR, NOS (Netherlands) and SVT (Sweden, via texttv.nu) likewise from their
# web teletext. WDR, NDR, SWR and SR come from the community scraper
# github.com/defgsus/teletext-archive-YEAR (a few times a day, no licence stated); a station's file is kept, and fetched
# again when the server has a newer one. BBC has
# no teletext any more: its pages are made from the BBC's news feeds, fetched again after a minute. Without a connection the kept files and pages
# are shown. No account, nothing sent but the page number.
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
  u=$1; o=$2; max=$3; shift 3
  vget "$u" "$o" "$@" -m "${TMO:-60}" --connect-timeout 15 --proto =https --proto-redir =https --max-redirs 2 --max-filesize "$max" \
    -A "$UA" 2>>./videotext.log
}
etag() {  # etag URL: what the server calls this version of the file; nothing without a connection or without the file
  rm -f "$D/.head"
  TMO=10 get "$1" "$D/.head" 1000000000 -I >/dev/null && sed -n 's/^[Ee][Tt]ag: *//p' "$D/.head" | tr -d '\r' | tail -n 1
}
snapshot() {  # snapshot NAME: the station's file in $CACHE. With a connection, asked at most every 5 minutes whether
  # there is a newer one (only the headers), and fetched only then; without one, the kept file is used
  f="$CACHE/$1.ndjson"; now=$(date +%s); then=$(cat "$f.at" 2>/dev/null)
  [ -s "$f" ] && [ $((now - ${then:-0})) -lt 300 ] && return 0
  mkdir -p "$CACHE"
  # a new repository each year; VIDEOTEXT_YEAR is for tests
  y=${VIDEOTEXT_YEAR:-$(date +%Y)}
  for year in "$y" $((y - 1)); do
    url="https://raw.githubusercontent.com/defgsus/teletext-archive-$year/master/docs/snapshots/$1.ndjson"
    tag=$(etag "$url"); [ -n "$tag" ] || continue
    if [ -s "$f" ] && [ "$tag" = "$(cat "$f.tag" 2>/dev/null)" ]; then echo "$now" > "$f.at"; return 0; fi
    if get "$url" "$f.tmp" 8000000 && [ -s "$f.tmp" ]; then
      mv "$f.tmp" "$f"; echo "$tag" > "$f.tag"; echo "$now" > "$f.at"; return 0
    fi
  done
  rm -f "$f.tmp"
  [ -s "$f" ] && echo $((now - 240)) > "$f.at"   # offline: the old one will do, and another try in a minute
}
bbcfeeds() {  # the BBC's four news feeds in $CACHE, fetched again when older than a minute
  mkdir -p "$CACHE"
  for s in top:news/rss.xml world:news/world/rss.xml tech:news/technology/rss.xml sport:sport/rss.xml; do
    f="$CACHE/bbc_${s%%:*}.xml"; now=$(date +%s); then=$(cat "$f.at" 2>/dev/null)
    [ -s "$f" ] && [ $((now - ${then:-0})) -lt 60 ] && continue
    if get "https://feeds.bbci.co.uk/${s#*:}" "$f.tmp" 1000000 && [ -s "$f.tmp" ]; then mv "$f.tmp" "$f"; echo "$now" > "$f.at"
    else rm -f "$f.tmp"; fi
  done
  [ -s "$CACHE/bbc_top.xml" ]   # offline: the old ones will do
}
# ORF and HR are read page by page: every page seen is kept, and shown when there is no connection
live() {  # live STATION PAGE SUB: the converted page to stdout
  case $1 in
    ard) get "https://www.ard-text.de/index.php?page=$2" "$D/.raw" 800000 &&
          lua ./videotext.lua ard "$D/.raw" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
    nos) s=$((${3#0})); if [ $s -gt 1 ]; then q="$2-$s"; else q=$2; fi
        get "https://teletekst-data.nos.nl/json/$q" "$D/.raw" 200000 &&
          lua ./videotext.lua nos "$D/.raw" "$2" "$s" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
    svt) get "https://api.texttv.nu/api/get/$2" "$D/.raw" 500000 &&
          lua ./videotext.lua svt "$D/.raw" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
    hr) get "https://www.hr-text.hr-fernsehen.de/ttxweb/?page=$2&sub=$((${3#0}))" "$D/.raw" 500000 &&
          lua ./videotext.lua hr "$D/.raw" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
    *)  get "https://text.orf.at/channel/$1/page/$2/$3.html" "$D/.raw" 500000 &&
          lua ./videotext.lua orf "$D/.raw" "$1" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
  esac
}
prefetch() {  # one page of the queue, so that a request never waits long
  read -r st p rest < "$D/.queue" || { rm -f "$D/.queue"; return; }
  sed 1d "$D/.queue" > "$D/.queue.t" && mv "$D/.queue.t" "$D/.queue"
  [ -s "$D/.queue" ] || rm -f "$D/.queue"
  if TMO=10 live "$st" "$p" 1 > "$D/.pre" && [ -s "$D/.pre" ]; then mv "$D/.pre" "$CACHE/pages/${st}_${p}_1"
  else rm -f "$D/.pre"; fi
}
queue() {  # queue STATION: the pages its page 100 points to, at most once an hour
  now=$(date +%s); then=$(cat "$CACHE/pages/$1.at" 2>/dev/null)
  [ $((now - ${then:-0})) -lt 3600 ] && return
  echo "$now" > "$CACHE/pages/$1.at"
  lua ./videotext.lua links "$D/page" 2>>./videotext.log | head -n 24 | sed "s/^/$1 /" > "$D/.queue"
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
  kind=$1; [ "$1" = ard ] && [ "$2" != 0 ] && kind=live   # ARD: pages live, contents from the archive
  case $kind in
    me) lua ./videotext.lua own "$CARD" "$2" > "$D/.page" 2>>./videotext.log ;;
    live|orf1|orf2|orfiii|sportplus|hr|nos|svt)
      mkdir -p "$CACHE/pages"
      keep="$CACHE/pages/${1}_${2}_$((${3#0}))"
      if live "$1" "$2" "$3" > "$D/.page" && [ -s "$D/.page" ]; then cp "$D/.page" "$keep"
      elif [ -s "$keep" ]; then sed '1s/$/ offline/' "$keep" > "$D/.page"   # seen before
      else status "error $4: no page $2, or no connection"; return; fi ;;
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
  case $1:$2 in orf*:100|sportplus:100|hr:100|ard:100|nos:100|svt:100) queue "$1" ;; esac
}

PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
mkdir -p "$D"
[ -f ./videotext.log ] && [ "$(wc -c < ./videotext.log)" -gt 100000 ] && rm -f ./videotext.log
rm -f "$D/request" "$D/.queue"
while :; do
  if [ -f "$D/request" ]; then
    read -r st pg sub n < "$D/request"; rm -f "$D/request"
    page "$st" "$pg" "$sub" "$n"
  elif [ -s "$D/.queue" ]; then prefetch
  fi
  [ "${1:-}" = once ] && exit 0
  pause 1
done
