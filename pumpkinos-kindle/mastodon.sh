#!/bin/sh
# mastodon.sh: network side of the Mastodon app. Started by run.sh. The account is an account of the Accounts app
# (accounts/mastodon.conf: MASTO_SERVER, MASTO_CLIENT_ID, MASTO_CLIENT_SECRET, MASTO_TOKEN; mode 600, encrypted with the rest
# when the device is); older versions kept /mnt/us/mastodon.conf, which the first start takes over. Palm OS never sees the token.
# The app writes lines to PALM/Mastodon/request:
#   setup <server>     register the app on the server, write the sign-in address to PALM/Mastodon/auth_url. On Wi-Fi that
#                      address sends the phone back to the Kindle with the code (a listener for 10 minutes, one port open
#                      in the firewall meanwhile); auth_url_code is then the address that shows the code to type instead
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
PORT=${MASTO_PORT:-8766}
CODEFILE=/tmp/mastodon.code LISTENER=/tmp/mastodon.listener NCPID=/tmp/mastodon.nc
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
# ------------------------------------------------------------------ the phone brings the code back by itself
myip() { [ -n "${MASTO_IP:-}" ] && { echo "$MASTO_IP"; return; }; ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p' | head -1; }
door() {  # door open|shut: the firewall drops incoming connections
  command -v iptables > /dev/null || return 0
  while iptables -D INPUT -i "${DEV_WIFI_IF:-wlan0}" -p tcp --dport $PORT -j ACCEPT 2>/dev/null; do :; done
  [ "$1" = open ] && iptables -I INPUT -i "${DEV_WIFI_IF:-wlan0}" -p tcp --dport $PORT -j ACCEPT 2>/dev/null
}
deaf() {  # stop listening
  for f in "$LISTENER" "$NCPID"; do [ -f "$f" ] && { kill "$(cat "$f")" 2>/dev/null; rm -f "$f"; }; done
  rm -f "$CODEFILE"; door shut
}
persist() {  # the flag for a listener that takes more than one connection (a phone's browser may open an idle one first)
  case $(nc --help 2>&1) in *-lk*) echo -lk;; *-ll*) echo -ll;; *) echo -l;; esac
}
listen() {  # listen <state>: up to 10 minutes; the code goes into a request of our own
  deaf; door open
  ( export MASTO_STATE="$1" MASTO_CODE="$CODEFILE"
    how=$(persist) end=$(($(date +%s) + 600))
    while [ ! -s "$CODEFILE" ] && [ $(date +%s) -lt $end ]; do
      nc $how -p $PORT -e /bin/sh ./mastodon-cb.sh 2>>./mastodon.log & n=$!   # through sh: /mnt/us does not run programs
      echo $n > "$NCPID"
      while kill -0 $n 2>/dev/null && [ ! -s "$CODEFILE" ] && [ $(date +%s) -lt $end ]; do sleep 1; done
      sleep 1   # the page to the phone goes out first
      kill $n 2>/dev/null; wait $n 2>/dev/null
    done
    [ -s "$CODEFILE" ] && echo "callback $(cat "$CODEFILE")" >> "$D/request"
    rm -f "$CODEFILE" "$NCPID"; door shut ) > /dev/null 2>&1 &
  echo $! > "$LISTENER"
}

api() {  # api METHOD /path [curl args]: the answer on stdout, the HTTP code in $D/.code
  m=$1; p=$2; shift 2
  curl -sS -m 60 -X "$m" -H "Authorization: Bearer $MASTO_TOKEN" -w '\n%{http_code}' "https://$MASTO_SERVER$p" "$@" 2>>./mastodon.log > "$D/.ans"
  tail -n 1 "$D/.ans" > "$D/.code"; sed '$d' "$D/.ans"
}
ok() { case $(cat "$D/.code") in 2*) return 0;; esac; return 1; }

register() {  # register <redirect uris>
  ans=$(curl -sS -m 60 "https://$MASTO_SERVER/api/v1/apps" --data-urlencode "client_name=pocket-pumpkin" \
        --data-urlencode "redirect_uris=$1" --data-urlencode "scopes=read write" \
        --data-urlencode "website=https://github.com/philffm/pocket-pumpkin" 2>>./mastodon.log)
  MASTO_CLIENT_ID=$(echo "$ans" | jget client_id); MASTO_CLIENT_SECRET=$(echo "$ans" | jget client_secret)
}

setup() {
  MASTO_SERVER=$(echo "$1" | sed 's#^https*://##; s#/.*##' | tr -cd 'A-Za-z0-9.-')
  [ -n "$MASTO_SERVER" ] || { status "error: type the address of your server"; return; }
  status "busy registering with $MASTO_SERVER"
  deaf; rm -f "$D/auth_url_code"
  ip=$(myip); back=
  [ -n "$ip" ] && command -v nc > /dev/null && back="http://$ip:$PORT/mastodon"
  uris=$REDIRECT
  [ -n "$back" ] && uris="$back
$REDIRECT"
  register "$uris"
  if [ -z "$MASTO_CLIENT_ID" ] && [ -n "$back" ]; then log "apps with $back: $ans"; back=; register "$REDIRECT"; fi
  MASTO_TOKEN=
  if [ -z "$MASTO_CLIENT_ID" ]; then log "apps: $ans"; status "error: $MASTO_SERVER didn't answer as a Mastodon server"; return; fi
  save
  base="https://$MASTO_SERVER/oauth/authorize?client_id=$MASTO_CLIENT_ID&response_type=code&scope=read+write"
  if [ -n "$back" ]; then
    state=$(head -c 16 /dev/urandom | od -An -tx1 | tr -d ' \n')
    echo "$base&redirect_uri=$REDIRECT" > "$D/auth_url_code"
    echo "$base&redirect_uri=http%3A%2F%2F$ip%3A$PORT%2Fmastodon&state=$state" > "$D/auth_url"
    echo "$back" > "$D/back"
    listen "$state"
  else
    echo "$base&redirect_uri=$REDIRECT" > "$D/auth_url"
  fi
  status "auth"
}

code() {  # code <code> [redirect]: the redirect is the one the code was made for
  load
  uri=${2:-$REDIRECT}
  status "busy signing in"
  ans=$(curl -sS -m 60 "https://$MASTO_SERVER/oauth/token" --data-urlencode "grant_type=authorization_code" \
        --data-urlencode "code=$1" --data-urlencode "client_id=$MASTO_CLIENT_ID" --data-urlencode "client_secret=$MASTO_CLIENT_SECRET" \
        --data-urlencode "redirect_uri=$uri" --data-urlencode "scope=read write" 2>>./mastodon.log)
  MASTO_TOKEN=$(echo "$ans" | jget access_token)
  if [ -z "$MASTO_TOKEN" ]; then log "token: $ans"; status "error: the code didn't work, sign in again"; return; fi
  save
  deaf; rm -f "$D/auth_url" "$D/auth_url_code" "$D/back"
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
door shut   # left open if Palm OS was ended during a sign-in
[ -f "$NCPID" ] && deaf
trap 'deaf; exit 0' TERM INT HUP
while :; do
  if [ -f "$D/request" ]; then
    reqs=$(cat "$D/request"); rm -f "$D/request"
    echo "$reqs" | while read -r cmd arg; do
      load
      case $cmd in
        setup) setup "$arg";;
        code) code "$arg";;
        callback) code "$arg" "$(cat "$D/back" 2>/dev/null)";;
        signout) deaf; svc_del "${MASTO_CONF:-}" mastodon; rm -f "$D/home" "$D/mentions" "$D/me" "$D/auth_url" "$D/auth_url_code" "$D/back"; status "setup";;
        home|mentions) [ -n "$MASTO_TOKEN" ] && { [ -s "$D/me" ] || whoami; fetch "$cmd"; };;
        fav|unfav|boost|unboost) [ -n "$MASTO_TOKEN" ] && act "$cmd" "$arg";;
        post) [ -n "$MASTO_TOKEN" ] && post "$arg";;
      esac
    done
  fi
  pause 2
done
