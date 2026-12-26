#!/bin/sh
# videotext.sh: the pages for the Videotext app. Waits for its requests (PALM/Videotext/request: "station page sub n")
# and writes PALM/Videotext/page (videotext.lua) and status ("ok n" or "error n: why"). ORF is read live from
# text.orf.at, one page per request; ARD, HR, NOS (Netherlands) and SVT (Sweden, via texttv.nu) likewise from their
# web teletext; also SRF (Switzerland, raw teletext), CT (Czechia, one file) and RTVE (Spain). WDR, NDR, SWR and SR come from the community scraper
# github.com/defgsus/teletext-archive-YEAR (a few times a day, no licence stated); a station's file is kept, and fetched
# again when the server has a newer one. BBC has
# no teletext any more: its pages are made from the BBC's news feeds, fetched again after a minute. Without a connection the kept files and pages
# are shown. ABC (Australia), RNZ (New Zealand) and the Japan Times are made from news feeds like the BBC's. No account,
# nothing sent but the page number.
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
feeds() {  # feeds STATION: its news feeds in $CACHE, fetched again when older than a minute (BBC, ABC, RNZ, Japan Times)
  mkdir -p "$CACHE"
  case $1 in
    bbc) list="top=https://feeds.bbci.co.uk/news/rss.xml world=https://feeds.bbci.co.uk/news/world/rss.xml
               tech=https://feeds.bbci.co.uk/news/technology/rss.xml sport=https://feeds.bbci.co.uk/sport/rss.xml" ;;
    abc) list="top=https://www.abc.net.au/news/feed/51120/rss.xml" ;;
    rnz) list="top=https://www.rnz.co.nz/rss/national.xml business=https://www.rnz.co.nz/rss/business.xml
               sport=https://www.rnz.co.nz/rss/sport.xml" ;;
    jt)  list="top=https://www.japantimes.co.jp/feed/" ;;
  esac
  for e in $list; do
    f="$CACHE/$1_${e%%=*}.xml"; now=$(date +%s); then=$(cat "$f.at" 2>/dev/null)
    [ -s "$f" ] && [ $((now - ${then:-0})) -lt 60 ] && continue
    if get "${e#*=}" "$f.tmp" 1000000 && [ -s "$f.tmp" ]; then mv "$f.tmp" "$f"; echo "$now" > "$f.at"
    else rm -f "$f.tmp"; fi
  done
  [ -s "$CACHE/$1_top.xml" ]   # offline: the old ones will do
}
ctfile() {  # CT's one file with every page (about 0.8 MB), fetched again when older than ten minutes
  mkdir -p "$CACHE"; f="$CACHE/ct.json"; now=$(date +%s); then=$(cat "$f.at" 2>/dev/null)
  [ -s "$f" ] && [ $((now - ${then:-0})) -lt 600 ] && return 0
  if get "https://api-teletext.ceskatelevize.cz/pages/text" "$f.tmp" 4000000 --compressed && [ -s "$f.tmp" ]; then
    mv "$f.tmp" "$f"; echo "$now" > "$f.at"
  else rm -f "$f.tmp"; fi
  [ -s "$f" ]   # offline: the old one will do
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
    srf) get "https://api.teletext.ch/channels/SRF1/pages/$2" "$D/.raw" 200000 &&
          lua ./videotext.lua srf "$D/.raw" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
    rtve) get "https://www.rtve.es/teletexto/$2/" "$D/.raw" 500000 --compressed &&
          lua ./videotext.lua rtve "$D/.raw" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
    hr) get "https://www.hr-text.hr-fernsehen.de/ttxweb/?page=$2&sub=$((${3#0}))" "$D/.raw" 500000 &&
          lua ./videotext.lua hr "$D/.raw" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
    *)  get "https://text.orf.at/channel/$1/page/$2/$3.html" "$D/.raw" 500000 &&
          lua ./videotext.lua orf "$D/.raw" "$1" "$2" "$3" "$(date '+%d.%m %H:%M')" 2>>./videotext.log ;;
  esac
}
# Loading ahead: every page read live is kept, and what it leads to is queued, until the station is there offline too.
# One page per turn, so that a request never waits long; at most $AHEAD pages after the last request (the app is in use),
# and each page once in a round of 3 hours.
AHEAD=${VIDEOTEXT_AHEAD:-600}
left=0 fails=0
fresh() {  # fresh STATION FILE: the "page sub" lines FILE leads to that this round has not had yet, into $D/.new
  lua ./videotext.lua links "$2" 2>>./videotext.log | grep -vxF -f "$CACHE/pages/$1.done" > "$D/.new"
  cat "$D/.new" >> "$CACHE/pages/$1.done"
  sed "s/^/$1 /" "$D/.new" > "$D/.add"
}
queue() {  # queue STATION: after a page was asked for; what it leads to goes first
  now=$(date +%s); then=$(cat "$CACHE/pages/$1.at" 2>/dev/null)
  if [ $((now - ${then:-0})) -ge 10800 ] || [ ! -f "$CACHE/pages/$1.done" ]; then echo "$now" > "$CACHE/pages/$1.at"; : > "$CACHE/pages/$1.done"; fi
  read -r a p s rest < "$D/page"; echo "$p $s" >> "$CACHE/pages/$1.done"
  fresh "$1" "$D/page"
  cat "$D/.add" "$D/.queue" > "$D/.queue.t" 2>/dev/null; mv "$D/.queue.t" "$D/.queue"
  [ -s "$D/.queue" ] || rm -f "$D/.queue"
  left=$AHEAD fails=0
}
prefetch() {  # one page of the queue
  read -r st p s rest < "$D/.queue" || { rm -f "$D/.queue"; return; }
  sed 1d "$D/.queue" > "$D/.queue.t" && mv "$D/.queue.t" "$D/.queue"
  left=$((left - 1))
  if TMO=10 live "$st" "$p" "$s" > "$D/.pre" && [ -s "$D/.pre" ]; then
    fails=0
    fresh "$st" "$D/.pre"; cat "$D/.add" >> "$D/.queue"
    mv "$D/.pre" "$CACHE/pages/${st}_${p}_$s"
  else   # a number that is no page; five in a row: no connection, stop until the next request
    rm -f "$D/.pre"; fails=$((fails + 1)); [ $fails -ge 5 ] && left=0
  fi
  [ -s "$D/.queue" ] || rm -f "$D/.queue"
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
  ahead=''
  kind=$1; [ "$1" = ard ] && [ "$2" != 0 ] && kind=live   # ARD: pages live, contents from the archive
  case $kind in
    me) lua ./videotext.lua own "$CARD" "$2" > "$D/.page" 2>>./videotext.log ;;
    live|orf1|orf2|orfiii|sportplus|hr|nos|svt|srf|rtve)
      mkdir -p "$CACHE/pages"
      keep="$CACHE/pages/${1}_${2}_$((${3#0}))"
      if live "$1" "$2" "$3" > "$D/.page" && [ -s "$D/.page" ]; then cp "$D/.page" "$keep"; ahead=$1
      elif [ -s "$keep" ]; then sed '1s/$/ offline/' "$keep" > "$D/.page"   # seen before
      else status "error $4: no page $2, or no connection"; return; fi ;;
    bbc|abc|rnz|jt)
      status "busy $4"
      feeds "$1" || { status "error $4: couldn't load the news feed"; return; }
      lua ./videotext.lua feed "$CACHE" "$1" "$2" "$(date '+%d.%m %H:%M')" > "$D/.page" 2>>./videotext.log ;;
    ct)
      status "busy $4"
      ctfile || { status "error $4: couldn't load the pages"; return; }
      lua ./videotext.lua ct "$CACHE/ct.json" "$2" "$3" "$(date '+%d.%m %H:%M')" > "$D/.page" 2>>./videotext.log ;;
    ard|wdr|ndr|swr_bw|sr)
      status "busy $4"
      snapshot "$1" || { status "error $4: couldn't load the station"; return; }
      if [ "$2" = 0 ]; then lua ./videotext.lua toc "$CACHE/$1.ndjson" "$1" "$3" > "$D/.page" 2>>./videotext.log
      else lua ./videotext.lua snap "$CACHE/$1.ndjson" "$1" "$2" "$3" > "$D/.page" 2>>./videotext.log; fi ;;
    *) status "error $4: no such station"; return;;
  esac
  [ -s "$D/.page" ] || { status "error $4: couldn't read the page"; return; }
  mv "$D/.page" "$D/page"; status "ok $4"
  [ -z "$ahead" ] || queue "$ahead"
}

PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
mkdir -p "$D"
[ -f ./videotext.log ] && [ "$(wc -c < ./videotext.log)" -gt 100000 ] && rm -f ./videotext.log
rm -f "$D/request" "$D/.queue" "$CACHE"/pages/*.at   # a queue is gone with the restart: a new round
while :; do
  if [ -f "$D/request" ]; then
    read -r st pg sub n < "$D/request"; rm -f "$D/request"
    page "$st" "$pg" "$sub" "$n"
  elif [ -s "$D/.queue" ] && [ $left -gt 0 ]; then prefetch
  fi
  [ "${1:-}" = once ] && exit 0
  pause 1
done
