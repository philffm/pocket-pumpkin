#!/bin/sh
# mastodon.sh: network side of the Mastodon app. Started by run.sh. The account is an account of the Accounts app
# (accounts/mastodon.conf: MASTO_SERVER, MASTO_CLIENT_ID, MASTO_CLIENT_SECRET, MASTO_TOKEN; mode 600, encrypted with the rest
# when the device is); older versions kept /mnt/us/mastodon.conf, which the first start takes over. Palm OS never sees the token.
# The app writes lines to PALM/Mastodon/request:
#   setup <server>     register the app on the server, write the sign-in address to PALM/Mastodon/auth_url
#   code <code>        trade the code shown after signing in (on a phone, via the QR code) for a token
#   home | mentions    fetch the timeline or the mentions into PALM/Mastodon/home or mentions (mastodon.awk)
#   fav|unfav|boost|unboost <id>
#   post [<id>]        send PALM/Mastodon/post.txt (Windows-1252) as a new post, or as a reply to <id>
#   signout            forget the account
# and reads PALM/Mastodon/status: "ok @user@server", "setup", "auth", "busy ..." or "error ...".
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
. ./syncconf.sh
D=./vfs/app_card/PALM/Mastodon
CONF=
REDIRECT="urn:ietf:wg:oauth:2.0:oob"
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./mastodon.log; }
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
# the account: MASTO_CONF (a test) or accounts/<id>.conf with the use "mastodon"; the first time the old file is taken over
resolve() {
  if [ -n "${MASTO_CONF:-}" ]; then CONF=$MASTO_CONF; return; fi
  acc_migrate; acc_take mastodon /mnt/us/mastodon.conf mastodon Mastodon
  CONF=$(acc_find mastodon) || CONF=
}
load() { MASTO_SERVER=; MASTO_CLIENT_ID=; MASTO_CLIENT_SECRET=; MASTO_TOKEN=; resolve; [ -n "$CONF" ] && [ -f "$CONF" ] && . "$CONF"; }
save() {
  svc_put "${MASTO_CONF:-}" mastodon mastodon Mastodon "MASTO_SERVER=$(acc_q "$MASTO_SERVER")" "MASTO_CLIENT_ID=$(acc_q "$MASTO_CLIENT_ID")" \
    "MASTO_CLIENT_SECRET=$(acc_q "$MASTO_CLIENT_SECRET")" "MASTO_TOKEN=$(acc_q "$MASTO_TOKEN")"
}
jget() { sed -n "s/.*\"$1\" *: *\"\\([^\"]*\\)\".*/\\1/p" | head -1; }   # a string field of a small JSON answer
api() {  # api METHOD /path [curl args]: the answer on stdout, the HTTP code in $D/.code
  m=$1; p=$2; shift 2
  curl -sS -m 60 -X "$m" -H "Authorization: Bearer $MASTO_TOKEN" -w '\n%{http_code}' "https://$MASTO_SERVER$p" "$@" 2>>./mastodon.log > "$D/.ans"
  tail -n 1 "$D/.ans" > "$D/.code"; sed '$d' "$D/.ans"
}
ok() { case $(cat "$D/.code") in 2*) return 0;; esac; return 1; }

setup() {
  MASTO_SERVER=$(echo "$1" | sed 's#^https*://##; s#/.*##' | tr -cd 'A-Za-z0-9.-')
  [ -n "$MASTO_SERVER" ] || { status "error: type the address of your server"; return; }
  status "busy registering with $MASTO_SERVER"
  ans=$(curl -sS -m 60 "https://$MASTO_SERVER/api/v1/apps" --data-urlencode "client_name=Palm OS for Kindle" \
        --data-urlencode "redirect_uris=$REDIRECT" --data-urlencode "scopes=read write" \
        --data-urlencode "website=https://github.com/philffm/kindle-palmos" 2>>./mastodon.log)
  MASTO_CLIENT_ID=$(echo "$ans" | jget client_id); MASTO_CLIENT_SECRET=$(echo "$ans" | jget client_secret); MASTO_TOKEN=
  if [ -z "$MASTO_CLIENT_ID" ]; then log "apps: $ans"; status "error: $MASTO_SERVER didn't answer as a Mastodon server"; return; fi
  save
  echo "https://$MASTO_SERVER/oauth/authorize?client_id=$MASTO_CLIENT_ID&response_type=code&redirect_uri=$REDIRECT&scope=read+write" > "$D/auth_url"
  status "auth"
}

code() {
  load
  status "busy signing in"
  ans=$(curl -sS -m 60 "https://$MASTO_SERVER/oauth/token" --data-urlencode "grant_type=authorization_code" \
        --data-urlencode "code=$1" --data-urlencode "client_id=$MASTO_CLIENT_ID" --data-urlencode "client_secret=$MASTO_CLIENT_SECRET" \
        --data-urlencode "redirect_uri=$REDIRECT" --data-urlencode "scope=read write" 2>>./mastodon.log)
  MASTO_TOKEN=$(echo "$ans" | jget access_token)
  if [ -z "$MASTO_TOKEN" ]; then log "token: $ans"; status "error: the code didn't work, sign in again"; return; fi
  save
  rm -f "$D/auth_url"
  whoami
}

whoami() {
  me=$(api GET /api/v1/accounts/verify_credentials | jget acct)
  if ok && [ -n "$me" ]; then echo "@$me@$MASTO_SERVER" > "$D/me"; status "ok @$me@$MASTO_SERVER"
  else status "error: $MASTO_SERVER refused the sign-in (HTTP $(cat "$D/.code"))"; fi
}

fetch() {  # fetch home|mentions
  case $1 in home) p="/api/v1/timelines/home?limit=40";; *) p="/api/v1/notifications?limit=40";; esac
  status "busy loading"
  api GET "$p" > "$D/.json"
  if ok; then
    LC_ALL=C awk -v mode="$1" -v now="$(date +%s)" -f ./emoji.awk -f ./mastodon.awk "$D/.json" > "$D/$1.tmp" && mv "$D/$1.tmp" "$D/$1"
    status "ok $(cat "$D/me" 2>/dev/null)"
  else
    log "$p: HTTP $(cat "$D/.code")"; status "error: no answer from $MASTO_SERVER (HTTP $(cat "$D/.code"))"
  fi
  rm -f "$D/.json"
}

act() {  # act fav|unfav|boost|unboost <id>
  id=$(echo "$2" | tr -cd '0-9A-Za-z')
  case $1 in fav) a=favourite;; unfav) a=unfavourite;; boost) a=reblog;; unboost) a=unreblog;; *) return;; esac
  api POST "/api/v1/statuses/$id/$a" > /dev/null
  ok || { log "$a $id: HTTP $(cat "$D/.code")"; status "error: that didn't go through"; }
}

utf8() {  # Windows-1252 -> UTF-8 (the letters Palm fonts type)
  LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i
    split("8364 129 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 141 381 143 144 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 157 382 376", w, " ") }
    function enc(u) { if (u < 128) return sprintf("%c", u); if (u < 2048) return sprintf("%c%c", 192 + int(u / 64), 128 + u % 64)
      return sprintf("%c%c%c", 224 + int(u / 4096), 128 + int(u / 64) % 64, 128 + u % 64) }
    { o = ""; for (i = 1; i <= length($0); i++) { c = ord[substr($0, i, 1)]; o = o enc(c >= 128 && c < 160 ? w[c - 127] + 0 : c) } print o }'
}

post() {  # post [<reply-to id>]
  [ -s "$D/post.txt" ] || return
  utf8 < "$D/post.txt" > "$D/.post"
  set -- $(echo "${1:-}" | tr -cd '0-9A-Za-z')
  status "busy posting"
  api POST /api/v1/statuses --data-urlencode "status@$D/.post" ${1:+--data-urlencode "in_reply_to_id=$1"} > /dev/null
  if ok; then rm -f "$D/post.txt"; status "ok $(cat "$D/me" 2>/dev/null)"; else log "post: HTTP $(cat "$D/.code")"; status "error: the post didn't go out (it's kept)"; fi
  rm -f "$D/.post"
}

mkdir -p "$D"
load
if [ -n "$MASTO_TOKEN" ]; then [ -s "$D/me" ] && status "ok $(cat "$D/me")" || status "ok"; elif [ -n "$MASTO_CLIENT_ID" ] && [ -f "$D/auth_url" ]; then status "auth"; else status "setup"; fi
log "mastodon started"
while :; do
  if [ -f "$D/request" ]; then
    reqs=$(cat "$D/request"); rm -f "$D/request"
    echo "$reqs" | while read -r cmd arg; do
      load
      case $cmd in
        setup) setup "$arg";;
        code) code "$arg";;
        signout) svc_del "${MASTO_CONF:-}" mastodon; rm -f "$D/home" "$D/mentions" "$D/me" "$D/auth_url"; status "setup";;
        home|mentions) [ -n "$MASTO_TOKEN" ] && { [ -s "$D/me" ] || whoami; fetch "$cmd"; };;
        fav|unfav|boost|unboost) [ -n "$MASTO_TOKEN" ] && act "$cmd" "$arg";;
        post) [ -n "$MASTO_TOKEN" ] && post "$arg";;
      esac
    done
  fi
  pause 2
done
