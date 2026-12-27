#!/bin/sh
# listen.sh: the network side of the Listen app (Library, Radio, Podcasts, Speakers). Started by run.sh.
# Sound itself is audio.sh's: this helper only appends lines to PALM/Audio/request ("radio <url> <name>", or
# "episode <seconds> <url> <title>|<podcast>" once audio.sh knows that line, see canresume below) and reads PALM/Audio/now.
# Library and Speakers need nothing here: the app talks to audio.sh and mpd.sh directly.
#
# The app writes lines to PALM/Listen/request:
#   find name|country|language|tag <words>   radio-browser.info -> found ("url|name|info|uuid"), found.q (what was asked)
#   rplay found|fav <i>        play station <i> of found, or of your stations (PALM/Audio/stations);
#                              radio-browser.info counts the click (/json/url/<uuid>), as its rules ask
#   add <feed address>         subscribe to a podcast
#   search <words>             find podcasts (gpodder.net directory; only while PALM/Listen/dirsearch exists) -> podfound
#   books <words>              find audiobooks on LibriVox (public domain; title, else author) -> podfound; a book is a podcast feed whose
#                              chapters are its episodes (it keeps your place like any podcast)
#   sub <i>                    subscribe to podcast <i> of podfound
#   unsub <id> | open <id>     stop a subscription | the episodes of a podcast -> episodes
#   refresh [<id>]             fetch the feeds again
#   play <id> <i>              play episode <i> of a podcast, from where you stopped
#   played|unplayed <id> <i>   mark an episode;   allplayed <id>   every episode of it
#   stop                       stop what plays (the position is kept)
#   skip <+-seconds>           jump in the episode that plays (needs canresume)
#   sleep <minutes>|off        stop playing after a while -> sleep ("<unix end>")
#   sync                       sync with Nextcloud now (GPodderSync), when PALM/Listen/sync says "on"
# and reads: status ("ok ...", "busy ...", "error: ...", "setup ..."), podcasts ("id|new|unplayed|count|newest|fetched|title"),
# episodes ("#pod id", "#title t", then "pub|secs|pos|played|new|title"), podfound ("title|info"), acct ("name|host" of the
# Nextcloud account used for "podcasts"), synced ("<unix>|<what>"), canresume and cansearch (there when possible).
# Times are unix seconds, UTC. Texts for Palm OS are Windows-1252. Everything else (pod/) is UTF-8.
#
# Podcast data in PALM/Listen/pod: subs ("id<TAB>feed<TAB>title<TAB>seen<TAB>fetched"), <id>.eps (listen.lua feed),
# pos ("key<TAB>position<TAB>total<TAB>played<TAB>changed"), subchg ("+feed"/"-feed" not yet synced), acts (episode actions
# not yet synced), since_s and since_a (GPodderSync's timestamps).
# The Nextcloud account is the one of the Accounts app used for "podcasts" (kind nextcloud, an app password). The password
# never goes on a command line or into a log: curl reads it from a file of mode 600 in /tmp that is removed at once.
# Runs on while the screen is locked (no PAUSE_LOCKED): that is when people listen.
# Tests: LISTEN_DIR, LISTEN_AUDIO (the two PALM folders), LISTEN_RB (radio-browser base URL, no server lookup),
#        LISTEN_GPDIR (gpodder.net base URL), LISTEN_CONF (the account file), LISTEN_AUDIOSH, LISTEN_ONCE=1 (one turn),
#        LISTEN_GRACE (seconds before a missing episode counts as stopped).
cd "$(dirname "$0")"
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
. ./syncconf.sh
D=${LISTEN_DIR:-./vfs/app_card/PALM/Listen}
A=${LISTEN_AUDIO:-./vfs/app_card/PALM/Audio}
P=$D/pod
AUDIOSH=${LISTEN_AUDIOSH:-./audio.sh}
UA='pocket-pumpkin-Listen/1.0'
LOG=${LISTEN_LOG:-./listen.log}
GRACE=${LISTEN_GRACE:-120}   # a cold start of the Bluetooth speaker (and the first FFmpeg download) takes a while
T=${TMPDIR:-/tmp}
CC=$T/listen.curl.$$ ANS=$T/listen.ans.$$ BODY=$T/listen.body.$$
TAB=$(printf '\t')
log() { echo "$(date '+%F %T') $*" >> "$LOG"; }   # states and HTTP codes only: no addresses, names or passwords
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
cleanup() { rm -f "$CC" "$ANS" "$BODY" "$ANS.x"; }
trap 'cleanup; exit 0' INT TERM HUP
num() { case $1 in ''|*[!0-9]*) return 1;; esac; return 0; }
L() { lua ./listen.lua "$@"; }
urlenc() { printf %s "$1" | od -An -v -tx1 | tr -d ' \n' | sed 's/../%&/g'; }
utf8() { printf '%s\n' "$1" | L utf8; }
palm() { printf '%s\n' "$1" | L palm; }
mkdir -p "$D" "$P"

# get URL OUT [curl args]: the HTTP code on stdout; a certificate the Kindle can't check is tried again without the check
get() {
  u=$1 o=$2; shift 2
  c=$(curl -sSL --proto =http,https --proto-redir =http,https -m 60 -A "$UA" --max-filesize 30000000 -o "$o" -w '%{http_code}' "$@" --url "$u" 2>>"$LOG"); r=$?
  if [ $r = 60 ] || [ $r = 77 ] || [ $r = 35 ]; then c=$(curl -sSL -k --proto =http,https --proto-redir =http,https -m 60 -A "$UA" --max-filesize 30000000 -o "$o" -w '%{http_code}' "$@" --url "$u" 2>>"$LOG"); fi
  echo "${c:-000}"
}

# ------------------------------------------------------------------ radio-browser.info
# The servers: the names behind all.api.radio-browser.info (DNS, as its docs ask), else its /json/servers list, kept a day.
rb_hosts() {
  if [ -n "${LISTEN_RB:-}" ]; then echo "$LISTEN_RB"; return; fi
  if [ ! -s "$D/.rbhosts" ] || [ -n "$(find "$D/.rbhosts" -mmin +1440 2>/dev/null)" ]; then
    out=$(nslookup all.api.radio-browser.info 2>/dev/null)
    names=$( { printf '%s\n' "$out"
      for ip in $(printf '%s\n' "$out" | sed -n '/^Name:/,$p' | grep -o '[0-9]*\.[0-9]*\.[0-9]*\.[0-9]*' | sort -u); do nslookup "$ip" 2>/dev/null; done; } |
      grep -o '[a-z0-9-]*\.api\.radio-browser\.info' | grep -v '^all\.' | sort -u)
    if [ -z "$names" ]; then
      for h in de1.api.radio-browser.info fi1.api.radio-browser.info; do
        [ "$(get "https://$h/json/servers" "$ANS")" = 200 ] && names=$(L servers "$ANS" 2>>"$LOG") && [ -n "$names" ] && break
      done
    fi
    [ -n "$names" ] || names="de1.api.radio-browser.info
fi1.api.radio-browser.info"
    printf '%s\n' "$names" > "$D/.rbhosts"
  fi
  # a different first server each time, so the load spreads
  awk -v s="$$$(date +%S)" 'BEGIN { srand(s) } NF { print rand() "\t" $0 }' "$D/.rbhosts" | sort | cut -f2 | sed 's#^#https://#'
}
rb_get() {  # rb_get PATH OUT: the first server that answers
  for h in $(rb_hosts); do
    c=$(get "$h$1" "$2")
    [ "$c" = 200 ] && [ -s "$2" ] && return 0
    log "radio-browser: HTTP $c"
  done
  return 1
}
find_radio() {  # find FIELD WORDS
  case $1 in name|country|language|tag) by=$1;; *) by=name;; esac
  w=$(utf8 "$2")
  [ -n "$w" ] || { status "error: type a few letters"; return; }
  status "busy looking"
  if rb_get "/json/stations/search?$by=$(urlenc "$w")&limit=80&hidebroken=true&order=clickcount&reverse=true" "$ANS"; then
    L stations "$ANS" > "$D/found.new" 2>>"$LOG" || { status "error: radio-browser.info answered something unreadable"; cleanup; return; }
    mv "$D/found.new" "$D/found"
    printf '%s|%s\n' "$by" "$(palm "$w")" > "$D/found.q"
    status "ok $(grep -c . "$D/found") found"
  else status "error: radio-browser.info did not answer"; fi
  cleanup
}
rplay() {  # rplay found|fav I
  case $1 in fav) f=$A/stations;; *) f=$D/found;; esac
  num "$2" || return
  line=$(sed -n "$(( $2 + 1 ))p" "$f" 2>/dev/null)
  [ -n "$line" ] || return
  url=${line%%|*}; r=${line#*|}; name=${r%%|*}; r=${r#*|}; r=${r#*|}; uuid=${r%%|*}
  [ "$uuid" = "$line" ] && uuid=
  stoptrack
  if [ -n "$uuid" ] && rb_get "/json/url/$(printf %s "$uuid" | tr -cd 'a-zA-Z0-9-')" "$ANS"; then   # counts the click, gives today's address
    u=$(L clickurl "$ANS" 2>>"$LOG"); [ -n "$u" ] && url=$u
  fi
  cleanup
  case $url in http://*|https://*) ;; *) status "error: this station has no address"; return;; esac
  echo "radio $url $name" >> "$A/request"
  status ok
}

# ------------------------------------------------------------------ podcasts
podid() { printf %s "$1" | cksum | cut -d' ' -f1; }
subline() { awk -F'\t' -v i="$1" '$1 == i' "$P/subs" 2>/dev/null; }
synced_on() { _s=; [ -f "$D/sync" ] && read -r _s < "$D/sync"; [ "$_s" = on ]; }   # builtins only: it runs every turn
views() { L views "$D" "$(cat "$D/.open" 2>/dev/null)" 2>>"$LOG"; }
setsub() {  # setsub ID COLUMN VALUE (3 title, 4 seen, 5 fetched)
  awk -F'\t' -v OFS='\t' -v i="$1" -v c="$2" -v v="$3" '$1 == i { $c = v } { print }' "$P/subs" > "$P/subs.new" && mv "$P/subs.new" "$P/subs"
}
fetchfeed() {  # fetchfeed ID FEED: 0 when the feed was read
  c=$(get "$2" "$ANS.x")
  case $c in 2*) ;; *) log "feed: HTTP $c"; rm -f "$ANS.x"; return 1;; esac
  L feed "$ANS.x" > "$P/$1.eps.new" 2>>"$LOG" || { rm -f "$ANS.x" "$P/$1.eps.new"; return 1; }
  rm -f "$ANS.x"
  FEEDTITLE=$(head -n 1 "$P/$1.eps.new" | cut -f2)
  sed '1d' "$P/$1.eps.new" > "$P/$1.eps"; rm -f "$P/$1.eps.new"
  return 0
}
subscribe() {  # subscribe FEED [quiet]: 0 when subscribed (or already)
  u=$1
  case $u in http://*|https://*) ;; *) status "error: that is not a web address (http:// or https://)"; return 1;; esac
  id=$(podid "$u")
  if [ -n "$(subline "$id")" ]; then [ -n "$2" ] || status "ok already subscribed"; return 0; fi
  [ -n "$2" ] || status "busy reading the feed"
  if ! fetchfeed "$id" "$u"; then [ -n "$2" ] || status "error: could not read a podcast feed at that address"; return 1; fi
  seen=$(awk -F'\t' 'NR == 2 { print $3 }' "$P/$id.eps"); seen=${seen:-0}   # the newest episode starts as new
  printf '%s\t%s\t%s\t%s\t%s\n' "$id" "$u" "$(printf %s "$FEEDTITLE" | tr '\t' ' ')" "$seen" "$(date +%s)" >> "$P/subs"
  [ -n "$2" ] || { synced_on && echo "+$u" >> "$P/subchg"; status "ok subscribed"; }
  return 0
}
unsubscribe() {  # unsubscribe ID [quiet]
  l=$(subline "$1"); [ -n "$l" ] || return
  u=$(printf %s "$l" | cut -f2)
  awk -F'\t' -v i="$1" '$1 != i' "$P/subs" > "$P/subs.new"; mv "$P/subs.new" "$P/subs"
  rm -f "$P/$1.eps"
  [ "$(cat "$D/.open" 2>/dev/null)" = "$1" ] && rm -f "$D/.open" "$D/episodes"
  [ -n "$2" ] || { synced_on && echo "-$u" >> "$P/subchg"; status "ok removed"; }
}
refresh() {  # refresh [ID]
  [ -s "$P/subs" ] || { status ok; return; }
  n=$(grep -c . "$P/subs"); k=0; bad=0
  cut -f1,2 "$P/subs" > "$P/.r"
  while IFS="$TAB" read -r id u; do
    [ -n "$1" ] && [ "$1" != "$id" ] && continue
    k=$((k + 1)); status "busy refreshing $k/$n"
    if fetchfeed "$id" "$u"; then setsub "$id" 5 "$(date +%s)"; [ -n "$FEEDTITLE" ] && setsub "$id" 3 "$(printf %s "$FEEDTITLE" | tr '\t' ' ')"; else bad=$((bad + 1)); fi
  done < "$P/.r"
  rm -f "$P/.r"
  views
  if [ $bad -gt 0 ]; then status "error: $bad feed(s) did not answer"; else status ok; fi
}
dirsearch() {
  [ -f "$D/dirsearch" ] || [ -n "${LISTEN_DIRSEARCH:-}" ] || { status "error: search is off; add the feed address instead"; return; }
  w=$(utf8 "$1"); [ -n "$w" ] || return
  status "busy looking"
  c=$(get "${LISTEN_GPDIR:-https://gpodder.net}/search.json?q=$(urlenc "$w")" "$ANS")
  if [ "$c" = 200 ] && n=$(L dirsearch "$ANS" "$D" 2>>"$LOG"); then status "ok $n found"; else log "search: HTTP $c"; status "error: the podcast directory did not answer"; fi
  cleanup
}
books() {   # books WORDS: LibriVox's own API; no account, no key
  w=$(utf8 "$1"); [ -n "$w" ] || return
  status "busy looking"
  n=0
  : > "$D/podfound"; mkdir -p "$P"; : > "$P/found"
  for q in title author; do
    a=$w
    [ $q = author ] && a=${w##* }   # "Jane Austen": LibriVox matches the last name only
    c=$(get "${LISTEN_LVAPI:-https://librivox.org/api/feed/audiobooks}/?format=json&limit=30&$q=%5E$(urlenc "$a")" "$ANS")
    [ "$c" = 404 ] && continue   # its way of saying "no match"
    if [ "$c" = 200 ] && n=$(L librivox "$ANS" "$D" 2>>"$LOG"); then [ "${n:-0}" -gt 0 ] && break; else log "books: HTTP $c"; n=-1; break; fi
  done
  if [ "$n" -ge 0 ]; then status "ok $n found"; else status "error: LibriVox did not answer"; fi
  cleanup
}
eprow() { sed -n "$(( $2 + 1 ))p" "$P/$1.eps" 2>/dev/null; }   # eprow ID I: "guid url pub secs title"
posget() { awk -F'\t' -v k="$1" '$1 == k { print $2, $3, $4; f = 1 } END { if (!f) print "0 0 0" }' "$P/pos" 2>/dev/null || echo "0 0 0"; }
posput() {  # posput KEY POS TOTAL PLAYED
  { awk -F'\t' -v k="$1" '$1 != k' "$P/pos" 2>/dev/null; printf '%s\t%d\t%d\t%d\t%s\n' "$1" "$2" "$3" "$4" "$(date +%s)"; } > "$P/pos.new"
  mv "$P/pos.new" "$P/pos"
}
action() {  # action ID KEY STARTED POS TOTAL: a play action for GPodderSync
  synced_on || return 0
  l=$(subline "$1"); feed=$(printf %s "$l" | cut -f2)
  e=$(awk -F'\t' -v k="$2" '$1 == k { print $2; exit }' "$P/$1.eps" 2>/dev/null)
  [ -n "$feed" ] && [ -n "$e" ] || return 0
  printf '%s\t%s\t%s\tplay\t%s\t%d\t%d\t%d\n' "$feed" "$e" "$2" "$(date +%s)" "$3" "$4" "$5" >> "$P/acts"
}
canresume() { grep -q '^ *episode)' "$AUDIOSH" 2>/dev/null; }
playep() {  # playep ID I [OFFSET]
  num "$2" || return
  row=$(eprow "$1" "$2"); [ -n "$row" ] || return
  key=$(printf %s "$row" | cut -f1); url=$(printf %s "$row" | cut -f2); secs=$(printf %s "$row" | cut -f4); title=$(printf %s "$row" | cut -f5-)
  set -- "$1" "$2" "$3" $(posget "$key")
  ppos=$4 ptot=$5 pplayed=$6
  [ "$pplayed" = 1 ] && ppos=0
  num "$3" && ppos=$3
  [ "${secs:-0}" = 0 ] && secs=$ptot
  stoptrack
  t=$(palm "$title"); pn=$(palm "$(subline "$1" | cut -f3)")
  if canresume; then echo "episode $ppos $url $(printf %s "$t" | tr '|' '/')|$pn" >> "$A/request"
  else ppos=0; echo "radio $url $t" >> "$A/request"; fi
  rm -f "$D/.seen"
  printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$key" "$1" "$secs" "$ppos" "$(date +%s)" "$t" > "$D/playing"
  printf '%s\t%s\n' "$1" "$key" > "$P/last"   # for "again", after the app or the Kindle restarted
  TRK_POS=$ppos TRK_SAVED=$(date +%s)
  [ "$pplayed" = 1 ] && posput "$key" 0 "${secs:-0}" 0
  status ok
}
markep() {  # markep ID I 1|0
  row=$(eprow "$1" "$2"); [ -n "$row" ] || return
  key=$(printf %s "$row" | cut -f1); secs=$(printf %s "$row" | cut -f4)
  set -- "$1" "$2" "$3" $(posget "$key")
  [ "${secs:-0}" = 0 ] && secs=$5
  if [ "$3" = 1 ]; then posput "$key" 0 "$secs" 1; action "$1" "$key" 0 "$secs" "$secs"
  else posput "$key" 0 "$secs" 0; action "$1" "$key" 0 0 "$secs"; fi
}
allplayed() {
  [ -f "$P/$1.eps" ] || return
  n=$(grep -c . "$P/$1.eps"); i=0
  while [ $i -lt "$n" ]; do
    key=$(eprow "$1" $i | cut -f1)
    [ "$(posget "$key" | cut -d' ' -f3)" = 1 ] || markep "$1" $i 1
    i=$((i + 1))
  done
}

# ------------------------------------------------------------------ what plays: the position of the episode
# PALM/Listen/playing: "key<TAB>id<TAB>secs<TAB>start<TAB>since<TAB>title" while an episode we started may be playing.
TRK_POS= TRK_SAVED=0
nowval() { sed -n "s/^$1: //p" "$A/now" 2>/dev/null | head -n 1; }
stoptrack() {  # the episode we followed ended or gave way: keep where it stopped
  [ -f "$D/playing" ] || return 0
  IFS="$TAB" read -r key id secs start since title < "$D/playing"
  rm -f "$D/playing" "$D/.seen"
  p=$TRK_POS; [ -n "$p" ] || p=$(posget "$key" | cut -d' ' -f1)   # this helper started again meanwhile: the last one kept
  { [ -n "$p" ] && [ "$p" != 0 ]; } || p=$start; num "$p" || p=0; num "$secs" || secs=0
  played=0
  if [ "$secs" -gt 0 ] && [ $((p + 60)) -ge "$secs" ]; then played=1
  elif [ "$secs" = 0 ] && grep -q 'stopped sending' "$A/status" 2>/dev/null && [ "$p" -gt 60 ]; then played=1; fi
  tot=$secs; [ "$tot" = 0 ] && tot=$p
  if [ $played = 1 ]; then posput "$key" 0 "$secs" 1; action "$id" "$key" "$start" "$tot" "$tot"
  else posput "$key" "$p" "$secs" 0; [ "$p" != "$start" ] && action "$id" "$key" "$start" "$p" "$secs"; fi
  TRK_POS=
  views
}
track() {
  [ -f "$D/playing" ] || return 0
  IFS="$TAB" read -r key id secs start since title < "$D/playing"
  st=$(nowval state); tt=$(nowval title); el=$(nowval elapsed)
  if [ "$tt" = "$title" ] && { [ "$st" = play ] || [ "$st" = pause ]; }; then
    num "$el" && TRK_POS=$el
    [ -f "$D/.seen" ] || : > "$D/.seen"   # audio.sh has it: a stop from now on is its end
    if [ $(( $(date +%s) - TRK_SAVED )) -ge 15 ]; then   # now and then, for a sudden end (battery, a crash)
      posput "$key" "${TRK_POS:-$start}" "${secs:-0}" 0; TRK_SAVED=$(date +%s)
    fi
  elif [ "$tt" = "$title" ] && [ "$st" = stop ] && [ -f "$D/.seen" ]; then stoptrack   # it ended, or was stopped
  elif grep -q '^busy' "$A/status" 2>/dev/null; then :   # audio.sh is still getting there (the speaker, FFmpeg)
  elif [ $(( $(date +%s) - since )) -ge "$GRACE" ]; then stoptrack   # something else plays, or it never started
  fi
}
sleeptimer() {
  [ -f "$D/sleep" ] || return 0
  read -r end < "$D/sleep"
  num "$end" || { rm -f "$D/sleep"; return 0; }
  [ "$(date +%s)" -ge "$end" ] || return 0
  rm -f "$D/sleep"
  [ "$(nowval state)" = play ] && { echo stop >> "$A/request"; log "sleep timer: stopped"; }
}

# ------------------------------------------------------------------ Nextcloud (GPodderSync: /index.php/apps/gpoddersync)
acct() {  # the account used for "podcasts": SERVER, and the curl file with user and password
  SYNC_URL=; SYNC_USER=; SYNC_PASS=; SYNC_NAME=; SYNC_KIND=
  if [ -n "${LISTEN_CONF:-}" ]; then c=$LISTEN_CONF; else c=$(acc_find podcasts) || c=; fi
  [ -n "$c" ] && [ -f "$c" ] && . "$c"
  if [ -z "$SYNC_URL" ] || [ -z "$SYNC_USER" ] || [ -z "$SYNC_PASS" ]; then rm -f "$D/acct"; return 1; fi
  SERVER=${SYNC_URL%/}
  h=${SERVER#*://}; h=${h%%/*}
  printf '%s|%s\n' "$(palm "${SYNC_NAME:-Nextcloud}")" "$h" > "$D/acct"
  ( umask 077; printf 'user = "%s:%s"\n' "$(printf %s "$SYNC_USER" | sed 's/[\\"]/\\&/g')" "$(printf %s "$SYNC_PASS" | sed 's/[\\"]/\\&/g')" > "$CC" )
  SYNC_PASS=
}
gp() {  # gp GET|POST PATH [BODYFILE]: HTTP code; the answer in $ANS
  if [ "$1" = POST ]; then
    curl -sS -m 60 -A "$UA" -K "$CC" -o "$ANS" -w '%{http_code}' -H 'Content-Type: application/json' --data-binary "@$3" "$SERVER/index.php/apps/gpoddersync/$2" 2>>"$LOG"
  else
    curl -sS -m 60 -A "$UA" -K "$CC" -o "$ANS" -w '%{http_code}' "$SERVER/index.php/apps/gpoddersync/$2" 2>>"$LOG"
  fi
}
gpfail() {
  log "sync: HTTP $1 ($2)"; cleanup
  case $1 in 401|403) status "error: Nextcloud did not accept the user or app password";;
    404) status "error: GPodderSync is not installed on this Nextcloud";;
    000) status "error: Nextcloud did not answer";; *) status "error: Nextcloud answered HTTP $1";; esac
}
LASTSYNC=0 SYNCBAD=
sync() {
  synced_on || { status "ok sync is off"; return; }
  acct || { status "setup: in Accounts, add your Nextcloud and switch on Podcasts"; return; }
  status "busy syncing"
  LASTSYNC=$(date +%s); changes=0; SYNCBAD=1   # cleared at the end: a failed sync waits half an hour
  ss=$(cat "$P/since_s" 2>/dev/null); num "$ss" || ss=0
  sa=$(cat "$P/since_a" 2>/dev/null); num "$sa" || sa=0
  # 1. what other devices subscribed to or left
  c=$(gp GET "subscriptions?since=$ss"); case $c in 2*) ;; *) gpfail "$c" subscriptions; return;; esac
  L subsin "$ANS" > "$P/.in" 2>>"$LOG" || { gpfail 000 subscriptions; return; }
  nts=$(sed -n 's/^ts //p' "$P/.in")
  while IFS= read -r l; do
    u=${l#?}
    case $l in
      +*) grep -qxF -- "-$u" "$P/subchg" 2>/dev/null && continue   # left here since: that wins
          [ -n "$(subline "$(podid "$u")")" ] || { subscribe "$u" quiet && changes=$((changes + 1)); };;
      -*) grep -qxF -- "+$u" "$P/subchg" 2>/dev/null && continue
          [ -n "$(subline "$(podid "$u")")" ] && { unsubscribe "$(podid "$u")" quiet; changes=$((changes + 1)); };;
    esac
  done < "$P/.in"
  rm -f "$P/.in"
  # 2. ours: the first time every subscription, then the changes
  if [ "$ss" = 0 ]; then { cut -f2 "$P/subs" 2>/dev/null | sed 's/^/+/'; grep '^-' "$P/subchg" 2>/dev/null; } > "$P/.out"
  else cp "$P/subchg" "$P/.out" 2>/dev/null || : > "$P/.out"; fi
  if [ -s "$P/.out" ]; then
    L subsout "$P/.out" > "$BODY"
    c=$(gp POST subscription_change/create "$BODY"); case $c in 2*) ;; *) gpfail "$c" subscription_change; return;; esac
    sent=$(grep -c . "$P/.out")
  else sent=0; fi
  rm -f "$P/.out" "$P/subchg"
  [ -n "$nts" ] && echo "$nts" > "$P/since_s"
  # 3. our episode actions, then the others'
  if [ -s "$P/acts" ]; then
    cp "$P/acts" "$P/.acts"
    L actsout "$P/.acts" > "$BODY"
    c=$(gp POST episode_action/create "$BODY"); case $c in 2*) ;; *) rm -f "$P/.acts"; gpfail "$c" episode_action/create; return;; esac
    sent=$((sent + $(grep -c . "$P/.acts")))
    awk 'NR == FNR { s[$0] = 1; next } !($0 in s)' "$P/.acts" "$P/acts" > "$P/acts.new"; mv "$P/acts.new" "$P/acts"; rm -f "$P/.acts"
    [ -s "$P/acts" ] || rm -f "$P/acts"
  fi
  c=$(gp GET "episode_action?since=$sa"); case $c in 2*) ;; *) gpfail "$c" episode_action; return;; esac
  L actsin "$ANS" "$D" > "$P/.in" 2>>"$LOG" || { gpfail 000 episode_action; return; }
  nta=$(sed -n 's/^ts //p' "$P/.in"); got=$(sed -n 's/^changed //p' "$P/.in"); rm -f "$P/.in"
  [ -n "$nta" ] && echo "$nta" > "$P/since_a"
  changes=$((changes + ${got:-0}))
  cleanup
  views
  printf '%s|%s in, %s out\n' "$(date +%s)" "$changes" "$sent" > "$D/synced"
  log "sync: $changes in, $sent out"
  SYNCBAD=
  status "ok synced"
}
TICK=0
autosync() {   # looked at once a minute; not while the Kindle sleeps (PALM/asleep) unless an episode plays
  TICK=$((TICK + 1)); [ $((TICK % 30)) = 1 ] || return 0
  synced_on || return 0
  [ -f "${PAUSE_FLAG:-vfs/app_card/PALM/asleep}" ] && [ ! -f "$D/playing" ] && return 0
  n=$(date +%s)
  if [ -n "$SYNCBAD" ]; then [ $((n - LASTSYNC)) -ge 1800 ] && sync
  elif [ -s "$P/acts" ] || [ -s "$P/subchg" ]; then [ $((n - LASTSYNC)) -ge 120 ] && sync
  elif [ $((n - LASTSYNC)) -ge 1800 ]; then sync; fi
}

# ------------------------------------------------------------------ Backspin's radio
# "mystery TAG": nobody waits for a new song. The round takes what a random station is playing right now, unless the
# prepared one is ready: for that several stations are watched in the background until one starts a new song (its title
# changes), and its beginning is recorded. The year and length come from Apple's iTunes search, and the station plays
# under a name that gives nothing away. PALM/Backspin/round: "year|artist|title|station|length s|started s ago"
# (the last one empty when the song was already running). PALM/Backspin/played: songs not to bring again.
B=${LISTEN_BACKSPIN:-./vfs/app_card/PALM/Backspin}
ITUNES=${LISTEN_ITUNES:-https://itunes.apple.com}
WATCH=12                             # stations watched at once
EVERY=${LISTEN_MYSTERY_EVERY:-5}     # seconds between two looks
NEXTWAIT=${LISTEN_MYSTERY_WAIT:-90}  # how long the preparation watches for a new song before it takes other stations
CLIPSECS=${LISTEN_MYSTERY_CLIP:-30}  # the next song is recorded this long while the current one is being guessed
OUT=round PREP= PHONE=
PHONESECS=${LISTEN_MYSTERY_PHONE:-20}
FIRSTSECS=${LISTEN_MYSTERY_FIRST:-6}   # the phones start with this much; the rest follows while they play
asay() { [ -n "$PHONE" ] || echo "$*" >> "$A/request"; }   # for players' phones the Kindle stays silent
bstatus() { [ $OUT = round ] || return 0; echo "$*" > "$B/status.tmp"; mv "$B/status.tmp" "$B/status"; }   # preparing is silent
nowplaying() {  # nowplaying URL: "artist<TAB>title"
  curl -sS -i -L --http0.9 -k --proto =http,https --proto-redir =http,https -m 8 -A "$UA" -H 'Icy-MetaData: 1' --url "$1" 2>/dev/null | L icy 2>/dev/null
}
look() {  # look FILE: every line "url|name" of it at the same time -> $W/N.now
  n=0; pids=
  while IFS='|' read -r lurl lrest <&5; do
    n=$((n + 1))
    nowplaying "$lurl" > "$W/$n.now" &
    pids="$pids $!"
  done 5< "$1"
  for pid in $pids; do wait "$pid"; done
}
MB=${LISTEN_MB:-https://musicbrainz.org}
# The year of a song: the Kindle's own list first (PALM/Backspin/years.tsv, which grows with every song found), then
# iTunes (also with title and artist the other way round, and with the first of several artists), then MusicBrainz.
# Stations that name their songs (checked 2026-12-27): kinds|address|name. Asked first. The ones without advertising
# for Any, a genre or a decade are without advertising. Those of German, French and Spanish mostly have it: there are
# hardly any without. A language is what a station mostly sings in.
adfree() {
  cat <<'ADFREE'
pop|https://stream.srg-ssr.ch/m/rsp/mp3_128|Radio Swiss Pop
pop|https://stream.srg-ssr.ch/m/drs3/mp3_128|SRF 3
|https://stream.srg-ssr.ch/m/couleur3/mp3_128|Couleur 3
pop|https://stream.srg-ssr.ch/m/rr/mp3_128|Radio Rumantsch
|https://wdr-cosmo-live.icecastssl.wdr.de/wdr/cosmo/live/mp3/128/stream.mp3|COSMO
en|https://stream.radioparadise.com/mp3-128|Radio Paradise
rock en|https://stream.radioparadise.com/rock-128|Radio Paradise Rock
en|https://stream.radioparadise.com/mellow-128|Radio Paradise Mellow
80s en|https://ice1.somafm.com/u80s-128-mp3|SomaFM Underground 80s
70s en|https://ice1.somafm.com/seventies-128-mp3|SomaFM Left Coast 70s
70s en|https://ice1.somafm.com/7soul-128-mp3|SomaFM Seven Inch Soul
pop en|https://ice1.somafm.com/indiepop-128-mp3|SomaFM Indie Pop Rocks
pop en|https://ice1.somafm.com/poptron-128-mp3|SomaFM PopTron
en|https://ice1.somafm.com/folkfwd-128-mp3|SomaFM Folk Forward
en|https://ice1.somafm.com/digitalis-128-mp3|SomaFM Digitalis
en|https://ice1.somafm.com/thetrip-128-mp3|SomaFM The Trip
fr|https://stream.srg-ssr.ch/srgssr/option-musique/mp3/128|RTS Option Musique
fr|https://chantefrance.ice.infomaniak.ch/chantefrance-128.mp3|Chante France
fr|https://chantefrance70s.ice.infomaniak.ch/chantefrance70s-128.mp3|Chante France 70s
fr|http://radiocaroline.ice.infomaniak.ch/radiocaroline-128.mp3|Radio Caroline
fr|https://live.4uradios.com/4ufrench.mp3|4U French 80s
de schlager|http://icepool.silvacast.com/RADIOPALOMA.mp3|Radio Paloma
de schlager|https://webstream.schlagerparadies.de/schlager30842|Schlagerparadies
de schlager|https://schlager-oldies-high.rautemusik.fm/|Schlager Oldies
de hiphop|http://stream.laut.fm/deutschrap|laut.fm Deutschrap
de hiphop|https://deutschrap-high.rautemusik.fm/|rm.fm Deutschrap
es|http://playerservices.streamtheworld.com/api/livestream-redirect/CADENADIAL.mp3|Cadena Dial
es|https://playerservices.streamtheworld.com/api/livestream-redirect/LOS40_CLASSIC.mp3|LOS40 Classic
es|http://20103.live.streamtheworld.com/LOS40_SC|LOS40
es|http://streaming5.elitecomunicacion.es:8082/live.mp3|Chocolate FM
hiphop|http://stream.laut.fm/1000hiphop|laut.fm 1000 Hip-Hop
hiphop|https://hiphop.stream.laut.fm/hiphop|laut.fm Hip-Hop
hiphop|https://ice1.somafm.com/fluid-128-mp3|SomaFM Fluid
de schlager|https://dispatcher.rndfnk.com/hr/hr4/nordhessen/high|hr4
de schlager|https://liveradio.swr.de/sw890cl/swr4bw/|SWR4 Baden-Württemberg
de schlager|http://liveradio.sr.de/sr/sr3/mp3/128/stream.mp3|SR3 Saarlandwelle
de schlager|https://stream.laut.fm/schlagerpop24|SchlagerPop24
de schlager|https://best-of-schlager-high.rautemusik.fm/|rm.fm Best of Schlager
de schlager|https://radiovm1.fluidstream.eu/radiovm1.mp3|Radio VM1
de schlager|http://play.radio-heimatmelodie.de/;|Radio Heimatmelodie
de schlager|https://stream.laut.fm/alles-volksmusik|laut.fm Alles Volksmusik
de|https://stream.rockantenne.de/deutschrock/stream/mp3|Rock Antenne Deutschrock
de|https://0n-deutschrock.radionetz.de/0n-deutschrock.mp3|0N Deutsch Rock
de|https://stream.laut.fm/krautland|laut.fm Krautland
de hiphop|https://deutschrap-classic-high.rautemusik.fm/|rm.fm Deutschrap Classic
ADFREE
}
itunes_year() {  # itunes_year ARTIST TITLE
  ic=$(get "$ITUNES/search?media=music&entity=song&limit=50&term=$(urlenc "$1 $2")" "$ANS")
  [ "$ic" = 200 ] || { log "mystery $OUT: iTunes HTTP $ic"; return; }
  L itunes "$ANS" "$1" "$2" 2>>"$LOG"
}
year_of() {  # year_of ARTIST TITLE -> "year|artist|title|seconds"
  key=$(printf '%s|%s' "$1" "$2" | tr 'A-Z' 'a-z')
  got_y=$(grep -F "$key$TAB" "$B/years.tsv" 2>/dev/null | head -n 1); got_y=${got_y#*"$TAB"}
  [ -n "$got_y" ] && { echo "$got_y"; return; }
  first=$(printf %s "$1" | sed 's/ *[,&;/].*//; s/ [xX] .*//; s/ [Vv][Ss]\.* .*//; s/ [Ff]eat.*//; s/ [Ff]t\.* .*//')
  got_y=$(itunes_year "$1" "$2")
  [ -n "$got_y" ] || got_y=$(itunes_year "$2" "$1")
  [ -n "$got_y" ] || { [ -n "$first" ] && [ "$first" != "$1" ] && got_y=$(itunes_year "$first" "$2"); }
  if [ -z "$got_y" ]; then
    q=$(printf 'artist:"%s" AND recording:"%s"' "$(printf %s "${first:-$1}" | tr -d '"\\')" "$(printf %s "$2" | tr -d '"\\')")
    [ "$(get "$MB/ws/2/recording?fmt=json&limit=60&query=$(urlenc "$q")" "$ANS")" = 200 ] && got_y=$(L mbrainz "$ANS" "${first:-$1}" "$2" 2>>"$LOG")
  fi
  [ -n "$got_y" ] || got_y=$(deezer_year "${first:-$1}" "$2")
  [ -n "$got_y" ] || return
  { printf '%s\t%s\n' "$key" "$got_y"; head -n 4999 "$B/years.tsv" 2>/dev/null; } > "$B/years.$OUT"; mv "$B/years.$OUT" "$B/years.tsv"
  echo "$got_y"
}
DZ=${LISTEN_DEEZER:-https://api.deezer.com}
deezer_year() {  # deezer_year ARTIST TITLE -> "year|artist|title|seconds": the earliest release date of its first matches
  q=$(printf 'artist:"%s" track:"%s"' "$(printf %s "$1" | tr -d '"\\')" "$(printf %s "$2" | tr -d '"\\')")
  [ "$(get "$DZ/search?limit=15&q=$(urlenc "$q")" "$ANS")" = 200 ] || return
  best=
  for id in $(L deezer "$ANS" "$1" "$2" 2>>"$LOG"); do
    [ "$(get "$DZ/track/$id" "$ANS")" = 200 ] || continue
    one=$(L deezertrack "$ANS" "$1" "$2" 2>>"$LOG")
    [ -n "$one" ] && { [ -z "$best" ] || [ ${one%%|*} -lt ${best%%|*} ]; } && best=$one
  done
  echo "$best"
}
# The same song written two ways is still the same song: only the first artist, no "the", no brackets, no punctuation.
had() {  # had ARTIST TITLE FILE: is it in there?
  [ -s "$3" ] && HAD="$1|$2" awk '
    function key(l,   p, a, t) { split(l, p, "|"); a = tolower(p[1]); t = tolower(p[2])
      sub(/ *(,|&|;|\/| x | vs[.]? | feat[.]? | ft[.]? | and | und ).*/, "", a); sub(/^the /, "", a)
      gsub(/[(][^)]*[)]/, "", t); gsub(/[[:space:][:punct:]]/, "", a); gsub(/[[:space:][:punct:]]/, "", t); return a "|" t }
    BEGIN { want = key(ENVIRON["HAD"]) }
    key($0) == want { found = 1; exit }
    END { exit !found }' "$3"
}
remember() {  # remember ARTIST TITLE DBARTIST DBTITLE STATION: as the station and as the database write it
  { printf '%s|%s\n' "$1" "$2"; [ "$1|$2" = "$3|$4" ] || printf '%s|%s\n' "$3" "$4"; head -n 398 "$B/played" 2>/dev/null; } > "$B/played.$OUT"
  mv "$B/played.$OUT" "$B/played"
  { printf '%s|%s\n' "$(date +%s)" "$5"; head -n 19 "$B/stations" 2>/dev/null; } > "$B/stations.$OUT"; mv "$B/stations.$OUT" "$B/stations"
}
rested() {  # rested FILE: the stations heard in the last two minutes go to the end of the list
  [ -s "$B/stations" ] || return 0
  awk -F'|' -v now="$(date +%s)" 'FILENAME == ARGV[1] { if (now - $1 < 120) used[$2] = 1; next }
    $2 in used { late = late $0 "\n"; next } { print } END { printf "%s", late }' "$B/stations" "$1" > "$1.rested" && mv "$1.rested" "$1"
}
round_from() {  # round_from URL NAME SONG AGE: true when that song has a year and is new to this table
  ar=${3%%"$TAB"*}; ti=${3#*"$TAB"}
  [ "$(printf %s "$ar" | tr 'A-Z' 'a-z')" = "$(printf %s "$2" | tr 'A-Z' 'a-z')" ] && return 1   # the station names itself
  had "$ar" "$ti" "$B/played" && { log "mystery $OUT: had it"; return 1; }
  found=$(year_of "$ar" "$ti")
  [ -n "$found" ] || { log "mystery $OUT: no year"; return 1; }
  case $tag in   # a decade means the song's year
    [0-9]0s) yfrom=${tag%s}; [ $yfrom -lt 30 ] && yfrom=$((2000 + yfrom)) || yfrom=$((1900 + yfrom))   # not "from": the caller's
      yy=${found%%|*}; [ $yy -ge $yfrom ] && [ $yy -lt $((yfrom + 10)) ] || { log "mystery $OUT: another decade"; return 1; } ;;
  esac
  fy=${found%%|*}; rest=${found#*|}; fa=${rest%%|*}; rest=${rest#*|}; ft=${rest%%|*}; fl=${rest#*|}
  had "$fa" "$ft" "$B/played" && { log "mystery $OUT: had it"; return 1; }
  if [ $OUT = next ]; then   # not played yet: the song's start is kept as a clip in memory
    curl -sS -L --http0.9 -k --proto =http,https --proto-redir =http,https -m $CLIPSECS -A "$UA" -o "$T/backspin-next-$tag.mp3" --url "$1" 2>/dev/null
    got=$(wc -c < "$T/backspin-next-$tag.mp3" 2>/dev/null || echo 0); [ $got -gt 100000 ] || { log "mystery next: recording too small ($got)"; return 1; }
    after=$(nowplaying "$1")   # no answer says nothing; another title says two songs are in the clip
    [ -z "$after" ] || [ "$after" = "$3" ] || { log "mystery next: title changed while recording"; rm -f "$T/backspin-next-$tag.mp3"; return 1; }
    had "$fa" "$ft" "$B/played" && { log "mystery next: had it meanwhile"; rm -f "$T/backspin-next-$tag.mp3"; return 1; }
    q=$(date +%s); mv "$T/backspin-next-$tag.mp3" "$T/backspin-q$q.mp3"   # into the queue: the recording first, then its line
    printf '%s|%s|%s|%s|%s|0\n' "$fy" "$fa" "$ft" "$2" "$fl" > "$B/next.tmp"; mv "$B/next.tmp" "$B/q$q"
    remember "$ar" "$ti" "$fa" "$ft" "$2"
  else
    if [ -n "$PHONE" ]; then   # phones always get a recording: browsers refuse some stations, and all hear the same
      bstatus "busy recording it"
      rm -f "$T/backspin-clip.mp3"
      curl -sS -L --http0.9 -k --proto =http,https --proto-redir =http,https -m $PHONESECS -A "$UA" -o "$T/backspin-clip.mp3" --url "$1" 2>/dev/null &
      rec=$!; i=0; while [ $i -lt $FIRSTSECS ] && kill -0 $rec 2>/dev/null; do sleep 1; i=$((i + 1)); done
      if kill -0 $rec 2>/dev/null && [ $(wc -c < "$T/backspin-clip.mp3" 2>/dev/null || echo 0) -gt 20000 ]; then   # start now, record on
        : > "$B/round.more"; echo clip > "$B/round.url"
        printf '%s|%s|%s|%s|%s|%s\n' "$fy" "$fa" "$ft" "$2" "$fl" "$4" > "$B/round.tmp"; mv "$B/round.tmp" "$B/round"
        remember "$ar" "$ti" "$fa" "$ft" "$2"
        bstatus ok
        while kill -0 $rec 2>/dev/null; do
          grep -q -E '^mystery(_end)? ' "$D/request" 2>/dev/null && { kill $rec 2>/dev/null; break; }   # skipped, or the end
          sleep 1
        done
        wait $rec 2>/dev/null; rm -f "$B/round.more"
        return 0
      fi
      wait $rec 2>/dev/null
      [ $(wc -c < "$T/backspin-clip.mp3" 2>/dev/null || echo 0) -gt 100000 ] || return 1
      echo clip > "$B/round.url"
    else echo "$1" > "$B/round.url"; fi
    printf '%s|%s|%s|%s|%s|%s\n' "$fy" "$fa" "$ft" "$2" "$fl" "$4" > "$B/round.tmp"; mv "$B/round.tmp" "$B/round"
    asay "radio $1 Mystery song"
  fi
  [ $OUT = next ] || remember "$ar" "$ti" "$fa" "$ft" "$2"
  return 0
}
find_song() {  # find_song TAG: into $B/$OUT
  tag=$(printf %s "$1" | tr -cd 'a-z0-9'); [ "$tag" = any ] && tag=
  W=$T/listen.mystery.$OUT.$$; rm -rf "$W"; mkdir -p "$W"
  bstatus "busy finding stations"
  # stations without advertising first, in a new order each time; the radio directory only when there are too few
  # a decade goes by the song's year (round_from), so any station without advertising may be asked for it
  case $tag in [0-9]0s) pick= ;; *) pick=$tag ;; esac
  adfree | awk -F'|' -v k="$pick" -v s="$$$(date +%S)" 'BEGIN { srand(s) } t ~ /^[0-9]0s$/ && $1 ~ /[0-9]0s/ && !index(" " $1 " ", " " t " ") { next }  # a station of another decade: its reissues carry wrong years
NF > 2 && (k == "" ? $1 !~ /de|fr|es/ && !($1 == "hiphop" && $2 ~ /laut\.fm/) : index(" " $1 " ", " " k " ")) { print (index(" " $1 " ", " " t " ") ? 0 : 1) rand() "\t" $2 "|" $3 "||" }' t="$tag" | sort | cut -f2 > "$W/all"
  case $tag in   # then the radio directory: the decades always (more songs of the time), a genre only when the list is short
    de|en|fr|es) rbtag= ;;
    [0-9]0s) head -n 8 "$W/all" > "$W/few"; mv "$W/few" "$W/all"; case $tag in 00s|10s) rbtag=20$tag ;; *) rbtag=$tag ;; esac ;;
    schlager) rbtag= ;;   # its own stations
    hiphop) rbtag=hiphop ;;
    *) rbtag=; [ $(grep -c . "$W/all") -lt 8 ] && rbtag=${tag:-pop} ;;
  esac
  if [ -n "$rbtag" ]; then
    rb_get "/json/stations/search?hidebroken=true&codec=MP3&order=random&limit=40&tag=$rbtag" "$ANS" &&
      L stations "$ANS" 2>>"$LOG" | grep '^http' | grep -v -i 'remix\|dj\|party\|mix\|top 100' | head -n 16 >> "$W/all"   # not the mixes: their songs have no year
  fi
  rested "$W/all"
  [ -s "$W/all" ] || { bstatus "error: no answer from the radio directory"; rm -rf "$W"; cleanup; return; }
  : > "$W/watch"; from=1; watched=0
  while [ $watched -lt $WATCH ] && [ $from -le 24 ]; do   # the first look: only stations that name a song are kept
    sed -n "$from,$((from + 7))p" "$W/all" > "$W/batch"; from=$((from + 8))
    [ -s "$W/batch" ] || break
    look "$W/batch"; k=0
    while IFS='|' read -r url name info uuid <&4; do
      k=$((k + 1)); song=$(cat "$W/$k.now")
      [ -n "$song" ] && [ $watched -lt $WATCH ] && { printf '%s|%s|%s\n' "$url" "$name" "$song" >> "$W/watch"; watched=$((watched + 1)); }
    done 4< "$W/batch"
    [ $OUT = round ] && [ $watched -gt 0 ] && break   # somebody is waiting: the first stations will do
  done
  [ $watched -gt 0 ] || { bstatus "error: no song found, try again"; rm -rf "$W"; cleanup; return; }
  began=$(date +%s); last=$began; wait_s=0
  [ $OUT = next ] && wait_s=$NEXTWAIT   # nobody is waiting, and only a song from its start is worth keeping
  while [ $(( $(date +%s) - began )) -lt $wait_s ]; do
    sleep $EVERY
    look "$W/watch"; now=$(date +%s); since=$((now - last)); last=$now; k=0; : > "$W/next"
    while IFS='|' read -r url name song <&4; do
      k=$((k + 1)); new=$(cat "$W/$k.now")
      if [ -n "$new" ] && [ "$new" != "$song" ]; then
        if round_from "$url" "$name" "$new" "$since"; then
          log "mystery: a new song after $((now - began)) s, $watched stations watched"
          bstatus ok; rm -rf "$W"; cleanup; return
        fi
        song=$new
      fi
      printf '%s|%s|%s\n' "$url" "$name" "$song" >> "$W/next"
    done 4< "$W/watch"
    mv "$W/next" "$W/watch"
  done
  [ $OUT = next ] && { log "mystery: no new song to prepare"; rm -rf "$W"; cleanup; return; }
  while IFS='|' read -r url name song <&4; do
    if round_from "$url" "$name" "$song" ""; then
      log "mystery: a running song, $watched stations"
      bstatus ok; rm -rf "$W"; cleanup; return
    fi
  done 4< "$W/watch"
  if [ $from -le 24 ]; then   # none of the first ones had a year: the other stations
    sed -n "$from,24p" "$W/all" > "$W/batch"; look "$W/batch"; k=0
    while IFS='|' read -r url name info uuid <&4; do
      k=$((k + 1)); song=$(cat "$W/$k.now")
      [ -n "$song" ] && round_from "$url" "$name" "$song" "" && { bstatus ok; rm -rf "$W"; cleanup; return; }
    done 4< "$W/batch"
  fi
  log "mystery: nothing with a year on $watched stations"
  bstatus "error: no song found, try again"; rm -rf "$W"; cleanup
}
AHEAD=2   # songs kept ready beside the one that is playing
queued() { ls "$B" 2>/dev/null | grep -c '^q[0-9]*$'; }
head_q() { ls "$B" 2>/dev/null | grep '^q[0-9]*$' | head -n 1; }   # the oldest
drop_next() {
  [ -n "$PREP" ] && kill $PREP 2>/dev/null
  PREP=; rm -rf "$B"/q[0-9]* "$T"/backspin-next*.mp3 "$T"/backspin-q*.mp3 "$T"/listen.mystery.next.*
}
prepare() {  # prepare TAG: fill the queue in the background, one song after the other (never two searches at once)
  preparing && return
  PREPKIND=$1
  ( trap - INT TERM HUP; OUT=next; ANS=$T/listen.next.ans.$$; CC=$T/listen.next.curl.$$; BODY=$T/listen.next.body.$$
    miss=0; while [ $(queued) -lt $AHEAD ] && [ $miss -lt 3 ]; do n=$(queued); find_song "$1"; [ $(queued) -gt $n ] && miss=0 || miss=$((miss + 1)); done ) &
  PREP=$!
}
preparing() { [ -n "$PREP" ] && kill -0 $PREP 2>/dev/null; }
mystery() {  # mystery TAG: a round at once (from the queue when it has one), and the queue is filled again
  mkdir -p "$B" "$A"; rm -f "$B/round" "$B/round.more"
  asay stop
  [ "$1" = "${PREPKIND:-$1}" ] || drop_next   # what was recorded is of another kind
  i=0; while [ -z "$(head_q)" ] && preparing && [ $i -lt 6 ]; do bstatus "busy almost there"; sleep 1; i=$((i + 1)); done
  took=
  while q=$(head_q); [ -n "$q" ]; do
    IFS='|' read -r qy qa qt qrest < "$B/$q"
    if [ -s "$T/backspin-$q.mp3" ] && ! had "$qa" "$qt" "$B/shown"; then
      mv "$T/backspin-$q.mp3" "$T/backspin-clip.mp3"; mv "$B/$q" "$B/round"; echo clip > "$B/round.url"
      asay "clip $T/backspin-clip.mp3 Mystery song"
      log "mystery: a prepared song, $(queued) more"; bstatus ok; took=1; break
    fi
    rm -f "$B/$q" "$T/backspin-$q.mp3"   # its recording is gone, or it was played meanwhile
  done
  if [ -z "$took" ]; then   # a preparation that is still running goes on, for the rounds after this one
    rm -f "$T/backspin-clip.mp3"; find_song "$1"
  fi
  if [ -s "$B/round" ]; then
    { cut -d'|' -f2,3 "$B/round"; head -n 199 "$B/shown" 2>/dev/null; } > "$B/shown.tmp"; mv "$B/shown.tmp" "$B/shown"
    prepare "$1"
  fi
}
mystery_again() {   # the prepared song is a clip and can be heard again; a live one is still running
  [ -s "$T/backspin-clip.mp3" ] && echo "clip $T/backspin-clip.mp3 Mystery song" >> "$A/request"
}
# The recordings are in RAM. The next one goes when the game ends; the last one stays for a while, so phones can still
# save it; and anything older than CLIPKEEP minutes is thrown away even when a game was simply left open.
CLIPKEEP=15
mystery_end() { drop_next; [ "$PHONE" = phone ] || rm -f "$T/backspin-clip.mp3"; asay stop; }
tidy() {
  [ $(( $(date +%s) - ${TIDIED:-0} )) -lt 60 ] && return
  TIDIED=$(date +%s)
  find "$T" -maxdepth 1 -name 'backspin-*.mp3' -mmin +$CLIPKEEP -exec rm -f {} \; 2>/dev/null
}

# ------------------------------------------------------------------ the loop
handle() {
  case $1 in
    find) set -- "$2" "$3"; find_radio "$1" "$2";;
    mystery) PHONE=$3; mystery "$2";;
    mystery_again) mystery_again;;
    mystery_kind) PHONE=$3; [ "$2" = "${PREPKIND:-$2}" ] || { drop_next; prepare "$2"; };;   # another genre during a game
    mystery_end) PHONE=$2; mystery_end;;
    rplay) rplay "$2" "$3";;
    add) u=$(utf8 "$2"); subscribe "$u" && views;;
    search) dirsearch "$2 $3";;
    books) books "$2 $3";;
    sub) num "$2" && { u=$(sed -n "$(( $2 + 1 ))p" "$P/found" 2>/dev/null); [ -n "$u" ] && subscribe "$u" && views; };;
    unsub) num "$2" && { unsubscribe "$2"; views; };;
    open) num "$2" && [ -n "$(subline "$2")" ] && { echo "$2" > "$D/.open"; views; setsub "$2" 4 "$(date +%s)"; L views "$D" "" 2>>"$LOG"; };;   # the new ones marked once
    refresh) refresh "$(printf %s "$2" | tr -cd 0-9)";;
    play) num "$2" && playep "$2" $3;;
    again) if [ -s "$P/last" ]; then   # the last episode again, from where it stopped (found by its key: the list may have changed)
             IFS="$TAB" read -r lid lkey < "$P/last"; li=$(awk -F'\t' -v k="$lkey" '$1 == k { print NR - 1; exit }' "$P/$lid.eps" 2>/dev/null)
             [ -n "$li" ] && playep "$lid" "$li"; fi;;
    played|unplayed) num "$2" && num "$3" && { [ "$1" = played ] && v=1 || v=0; markep "$2" "$3" $v; views; };;
    allplayed) num "$2" && { allplayed "$2"; views; };;
    stop) track; echo stop >> "$A/request"; stoptrack;;
    skip) case $2 in -*[!0-9]*|+*[!0-9]*) return;; -[0-9]*|+[0-9]*) ;; *) return;; esac
          track
          if [ -f "$D/playing" ] && canresume; then
            IFS="$TAB" read -r key id secs start since title < "$D/playing"
            p=$(( ${TRK_POS:-$start} $2 )); [ $p -lt 0 ] && p=0
            i=$(awk -F'\t' -v k="$key" '$1 == k { print NR - 1; exit }' "$P/$id.eps"); [ -n "$i" ] && playep "$id" "$i" "$p"
          fi;;
    sleep) case $2 in off) rm -f "$D/sleep";; *[!0-9]*|'') ;; *) echo $(( $(date +%s) + $2 * 60 )) > "$D/sleep";; esac;;
    sync) sync;;
  esac
}
[ -n "${LISTEN_ONCE:-}" ] || rm -f "$D/request"   # what was asked before a restart is old
if canresume; then : > "$D/canresume"; else rm -f "$D/canresume"; fi
if [ -f "$D/dirsearch" ] || [ -n "${LISTEN_DIRSEARCH:-}" ]; then : > "$D/cansearch"; else rm -f "$D/cansearch"; fi
views; status ok
log "listen started"
while :; do
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r verb a b <&3; do handle "$verb" "$a" "$b"; done 3< "$D/request.run"   # on 3: nothing started reads it
    rm -f "$D/request.run"
  fi
  track
  sleeptimer
  autosync
  tidy
  [ -n "${LISTEN_ONCE:-}" ] && break
  pause 2
done
cleanup
