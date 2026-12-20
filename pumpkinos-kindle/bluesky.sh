#!/bin/sh
# bluesky.sh: network side of the Bluesky app. Started by run.sh. The account is the one of the Accounts app that is used
# for "bluesky" (server, handle, app password; mode 600, encrypted with the rest when the device is). Palm OS never sees
# the password or the session: the session stays in /tmp.
# The app writes lines to PALM/Bluesky/request:
#   home | mentions    fetch the timeline or the mentions and replies into PALM/Bluesky/home or mentions (bluesky.awk)
#   fav|unfav|boost|unboost <id>      like, repost and taking them back
#   post [<id>]        send PALM/Bluesky/post.txt (Windows-1252) as a new post, or as a reply to <id>
#   signout            forget the account
# and reads PALM/Bluesky/status: "ok @handle", "setup", "busy ..." or "error ...".
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
. ./syncconf.sh
D=${BSDIR:-./vfs/app_card/PALM/Bluesky}
SESSION=${BSKY_SESSION:-/tmp/bluesky.session} AUTH=/tmp/bluesky.curl.$$ ANS=/tmp/bluesky.ans.$$
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./bluesky.log; }
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
jget() { sed -n "s/.*\"$1\" *: *\"\\([^\"]*\\)\".*/\\1/p" | head -1; }   # a string field of a small JSON answer
jq_() { printf %s "$1" | sed 's/[\\"]/\\&/g' | tr -d '\r\n'; }           # a value inside a JSON string
# the account: BSKY_CONF (a test) or the account used for "bluesky"
load() {
  SYNC_URL=; SYNC_USER=; SYNC_PASS=
  if [ -n "${BSKY_CONF:-}" ]; then CONF=$BSKY_CONF; else CONF=$(acc_find bluesky) || CONF=; fi
  [ -n "$CONF" ] && [ -f "$CONF" ] && . "$CONF"
  SERVER=${SYNC_URL:-https://bsky.social}; SERVER=${SERVER%/}; HANDLE=${SYNC_USER#@}
  [ -n "$HANDLE" ] && [ -n "$SYNC_PASS" ]
}
login() {  # a new session with the app password (sent on stdin, never on a command line)
  rm -f "$SESSION"
  c=$(printf '{"identifier":"%s","password":"%s"}' "$(jq_ "$HANDLE")" "$(jq_ "$SYNC_PASS")" |
      ( umask 077; curl -sS -m 60 -o "$ANS" -w '%{http_code}' -H 'Content-Type: application/json' --data-binary @- "$SERVER/xrpc/com.atproto.server.createSession" 2>>./bluesky.log ))
  jwt=$(jget accessJwt < "$ANS"); did=$(jget did < "$ANS"); rm -f "$ANS"
  if [ -z "$jwt" ] || [ -z "$did" ]; then
    log "sign in: HTTP $c"
    case $c in 401|400) status "error: Bluesky did not accept the handle or app password";; 429) status "error: too many sign-ins, try later";; *) status "error: no answer from Bluesky (HTTP $c)";; esac
    return 1
  fi
  ( umask 077; { echo "BSKY_FOR=$(acc_q "$HANDLE@$SERVER")"; echo "BSKY_JWT=$(acc_q "$jwt")"; echo "BSKY_DID=$(acc_q "$did")"; } > "$SESSION" )
}
session() { BSKY_FOR=; BSKY_JWT=; [ -f "$SESSION" ] && . "$SESSION"; [ "$BSKY_FOR" = "$HANDLE@$SERVER" ] || { BSKY_JWT=; login && . "$SESSION"; }; }
call() {  # call METHOD nsid[?query] [curl args]: the answer in $ANS, the HTTP code in CODE; signs in again when the session ran out
  m=$1; p=$2; shift 2
  for try in 1 2; do
    session || return 1
    ( umask 077; printf 'header = "Authorization: Bearer %s"\n' "$BSKY_JWT" > "$AUTH" )
    CODE=$( umask 077; curl -sS -m 60 -K "$AUTH" -X "$m" -o "$ANS" -w '%{http_code}' "$SERVER/xrpc/$p" "$@" 2>>./bluesky.log )
    rm -f "$AUTH"
    case $CODE in 2*) return 0;; 401) rm -f "$SESSION";; 400) grep -q 'ExpiredToken\|InvalidToken' "$ANS" 2>/dev/null || return 1; rm -f "$SESSION";; *) return 1;; esac
  done
  return 1
}
fetch() {  # fetch home|mentions
  CODE=; BSKY_JWT=
  case $1 in home) p="app.bsky.feed.getTimeline?limit=40";; *) p="app.bsky.notification.listNotifications?limit=50";; esac
  status "busy loading"
  if call GET "$p"; then
    rm -f "$D/ids.$1.tmp"
    LC_ALL=C awk -v mode="$1" -v ids="$D/ids.$1.tmp" -v now="$(date +%s)" -f ./emoji.awk -f ./bluesky.awk "$ANS" > "$D/$1.tmp" && mv "$D/$1.tmp" "$D/$1"
    [ -f "$D/ids.$1.tmp" ] && mv "$D/ids.$1.tmp" "$D/ids.$1"
    status "ok @$HANDLE"
  elif [ -n "$BSKY_JWT" ]; then log "$1: HTTP $CODE"; status "error: no answer from Bluesky (HTTP $CODE)"; fi
  rm -f "$ANS"
}
find_post() {  # find_post <id>: URI CID ROOTURI ROOTCID LIKE REPOST
  line=$(cat "$D/ids.home" "$D/ids.mentions" 2>/dev/null | awk -F '\t' -v id="$1" '$1 == id { print; exit }')
  [ -n "$line" ] || return 1
  f() { printf '%s\n' "$line" | cut -f "$1"; }
  URI=$(f 2); CID=$(f 3); ROOTURI=$(f 4); ROOTCID=$(f 5); LIKE=$(f 6); REPOST=$(f 7)
}
keep() {  # keep <id> <column> <value>: what was liked or reposted just now
  for l in "$D/ids.home" "$D/ids.mentions"; do
    [ -f "$l" ] && awk -F '\t' -v OFS='\t' -v id="$1" -v col="$2" -v v="$3" '$1 == id { $col = v } { print }' "$l" > "$l.tmp" && mv "$l.tmp" "$l"
  done
  return 0
}
now() { date -u '+%Y-%m-%dT%H:%M:%SZ'; }
record() {  # record <collection> <json of the record>: create it; its URI on stdout
  call POST com.atproto.repo.createRecord -H 'Content-Type: application/json' --data-binary "{\"repo\":\"$BSKY_DID\",\"collection\":\"$1\",\"record\":$2}" || return 1
  jget uri < "$ANS"; rm -f "$ANS"
}
act() {  # act fav|unfav|boost|unboost <id>
  id=$(echo "$2" | tr -cd '0-9A-Za-z._~-')
  find_post "$id" || return
  case $1 in fav|unfav) coll=app.bsky.feed.like col=6 mine=$LIKE;; *) coll=app.bsky.feed.repost col=7 mine=$REPOST;; esac
  session || return
  case $1 in
    fav|boost)
      u=$(record "$coll" "{\"\$type\":\"$coll\",\"subject\":{\"uri\":\"$URI\",\"cid\":\"$CID\"},\"createdAt\":\"$(now)\"}") && keep "$id" $col "$u" ||
        { log "$1: HTTP $CODE"; status "error: that didn't go through"; };;
    *)
      [ -n "$mine" ] || return
      call POST com.atproto.repo.deleteRecord -H 'Content-Type: application/json' --data-binary "{\"repo\":\"$BSKY_DID\",\"collection\":\"$coll\",\"rkey\":\"${mine##*/}\"}" && keep "$id" $col "" ||
        { log "$1: HTTP $CODE"; status "error: that didn't go through"; };;
  esac
  rm -f "$ANS"
}
utf8() {  # Windows-1252 -> UTF-8 (the letters Palm fonts type)
  LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i
    split("8364 129 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 141 381 143 144 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 157 382 376", w, " ") }
    function enc(u) { if (u < 128) return sprintf("%c", u); if (u < 2048) return sprintf("%c%c", 192 + int(u / 64), 128 + u % 64)
      return sprintf("%c%c%c", 224 + int(u / 4096), 128 + int(u / 64) % 64, 128 + u % 64) }
    { o = ""; for (i = 1; i <= length($0); i++) { c = ord[substr($0, i, 1)]; o = o enc(c >= 128 && c < 160 ? w[c - 127] + 0 : c) } print o }'
}

json_text() {  # UTF-8 text on stdin -> the inside of a JSON string
  LC_ALL=C awk '{ gsub(/\\/, "\\\\"); gsub(/"/, "\\\""); gsub(/\t/, " "); gsub(/[\001-\037]/, ""); printf "%s%s", (NR > 1 ? "\\n" : ""), $0 }'
}
post() {  # post [<reply-to id>]
  [ -s "$D/post.txt" ] || return
  id=$(echo "${1:-}" | tr -cd '0-9A-Za-z._~-')
  reply=
  if [ -n "$id" ]; then
    find_post "$id" || { status "error: that post is gone, the text is kept"; return; }
    reply=",\"reply\":{\"root\":{\"uri\":\"$ROOTURI\",\"cid\":\"$ROOTCID\"},\"parent\":{\"uri\":\"$URI\",\"cid\":\"$CID\"}}"
  fi
  status "busy posting"
  session || return
  body=$(utf8 < "$D/post.txt" | json_text)
  if record app.bsky.feed.post "{\"\$type\":\"app.bsky.feed.post\",\"text\":\"$body\",\"createdAt\":\"$(now)\"$reply}" > /dev/null; then rm -f "$D/post.txt"; status "ok @$HANDLE"
  else log "post: HTTP $CODE"; status "error: the post didn't go out (it's kept)"; fi
  rm -f "$ANS"
}
forget() { rm -f "$SESSION" "$D/home" "$D/mentions" "$D/ids.home" "$D/ids.mentions"; }

mkdir -p "$D"
if load; then status "ok @$HANDLE"; else status "setup"; fi
log "bluesky started"
trap 'rm -f "$AUTH" "$ANS"; exit 0' TERM INT HUP
while :; do
  if [ -f "$D/request" ]; then
    reqs=$(cat "$D/request"); rm -f "$D/request"
    echo "$reqs" | while read -r cmd arg; do
      if ! load; then forget; status "setup"; continue; fi
      case $cmd in
        home|mentions) fetch "$cmd";;
        fav|unfav|boost|unboost) act "$cmd" "$arg";;
        post) post "$arg";;
        signout) [ -n "${BSKY_CONF:-}" ] || svc_del "" bluesky; forget; status "setup";;
      esac
    done
  fi
  [ -n "${BSKY_ONCE:-}" ] && break
  pause 2
done
