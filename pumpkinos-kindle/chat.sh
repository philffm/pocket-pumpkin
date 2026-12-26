#!/bin/sh
# chat.sh: the network side of the Chat app (apps/Chat). Started by run.sh. Each service has its own folder under
# PALM/Chat (xmpp, matrix, bitchat) with the same files (docs/CHAT.md): status, convs, roster, chat and request. Both only connect
# while the app is open and the screen is not locked. Accounts come from the Accounts app (uses "xmpp" and "matrix"):
# a password never gets onto a command line or into a log.
#   XMPP    bin/pumpkin-chat (chat/chat.c): a connection of its own, TLS with the certificate checked
#   Matrix  curl over HTTPS, the JSON handled by matrix.lua
cd "$(dirname "$0")" || exit 1
PAUSE_LOCKED=
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
. ./syncconf.sh
APP=${CHAT_DIR:-./vfs/app_card/PALM/Chat}
CACHE=${CHAT_CACHE:-./cache/chat}
ASLEEP=$APP/../asleep
BIN=${CHAT_BIN:-./bin/pumpkin-chat}
CAFILE=${CHAT_CAFILE:-}
if [ -z "$CAFILE" ]; then
  for f in ./etc/cacert.pem /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/cert.pem; do [ -s "$f" ] && { CAFILE=$f; break; }; done
fi
log() { echo "$(date '+%F %T') $*" >> ./chat.log; }   # never a password, never a message
tz() { date +%z | awk '{ s = substr($0, 1, 1) == "-" ? -1 : 1; print s * (substr($0, 2, 2) * 60 + substr($0, 4, 2)) }'; }
wanted() { [ -f "$APP/active" ] && [ ! -f "$ASLEEP" ]; }
enabled() { [ -f "$APP/$1/on" ]; }   # Chat > Services; everything is off until switched on there
status() { echo "$2" > "$APP/$1/status.tmp" && mv "$APP/$1/status.tmp" "$APP/$1/status"; }
# the account of a use into ACC_USER, ACC_PASS, ACC_SERVER; 1: there is none
account() {
  ACC_USER=; ACC_PASS=; ACC_SERVER=
  f=$(acc_find "$1") || return 1
  eval "$( SYNC_URL= SYNC_USER= SYNC_PASS=; . "$f" 2>/dev/null; echo "ACC_SERVER=$(acc_q "$SYNC_URL") ACC_USER=$(acc_q "$SYNC_USER") ACC_PASS=$(acc_q "$SYNC_PASS")" )"
  [ -n "$ACC_USER" ] && [ -n "$ACC_PASS" ]
}
forget() {   # no account any more: what was kept of its chats goes too
  rm -rf "$CACHE/$1"
  rm -f "$APP/$1/convs" "$APP/$1/roster" "$APP/$1/chat" "$APP/$1/request"
}

# ------------------------------------------------------------------ XMPP
xmpp_loop() {
  wait=3
  while :; do
    if ! wanted || ! enabled xmpp; then wait=3; pause 2; continue; fi
    if [ ! -x "$BIN" ]; then status xmpp "error: the XMPP program is not installed on this Kindle"; pause 10; continue; fi
    if ! account xmpp; then forget xmpp; status xmpp setup; pause 3; continue; fi
    mkdir -p "$CACHE/xmpp"
    server=${ACC_SERVER#*://}; server=${server%%/*}
    start=$(date +%s)
    if why=$(printf '%s\n%s\n%s\n' "$ACC_USER" "$ACC_PASS" "$server" | "$BIN" run "$APP/xmpp" "$CACHE/xmpp" "$CAFILE" "$(tz)" 2>&1); then wait=3; continue; fi
    why=$(printf '%s' "$why" | tail -n 1 | tr -d '|' | cut -c1-160)
    log "xmpp: $why"
    status xmpp "error: $why"
    [ $(($(date +%s) - start)) -gt 60 ] && wait=3   # it worked for a while: try again soon
    n=0; while [ $n -lt $wait ] && wanted; do pause 1; n=$((n + 1)); done
    [ $wait -lt 120 ] && wait=$((wait * 2))
  done
}

# ------------------------------------------------------------------ Matrix
M=$APP/matrix; MC=$CACHE/matrix
MHOST=; MME=
mx() { lua ./matrix.lua "$@" 2>>./chat.log; }
# mcurl METHOD PATH OUT [curl args]: the HTTP code; the token is read from a file, not given on the command line
mcurl() {
  m=$1; p=$2; o=$3; shift 3
  curl -sS -m 40 --cacert "$CAFILE" -K "$MC/auth" -X "$m" -o "$o" -w '%{http_code}' "$MHOST$p" "$@" 2>>./chat.log
}
enc() { printf %s "$1" | od -An -v -tx1 | tr -d ' \n' | sed 's/../%&/g'; }
mxid_ok() { case $1 in *[!A-Za-z0-9._=:!#@/+%\-]*|"") return 1;; *:*) return 0;; esac; return 1; }
# the server: the account's own setting, else what the domain's .well-known says, else the domain
mhost() {
  h=${ACC_SERVER%/}
  if [ -z "$h" ]; then
    d=${ACC_USER#*:}
    case $d in *[!A-Za-z0-9.:-]*|""|"$ACC_USER") return 1;; esac
    h=$(curl -sS -m 20 --cacert "$CAFILE" "https://$d/.well-known/matrix/client" 2>/dev/null | tr -d '\n' | sed -n 's/.*"base_url"[^"]*"\(https:[^"]*\)".*/\1/p')
    h=${h%/}; [ -n "$h" ] || h=https://$d
  fi
  case $h in https://*) ;; http://*) return 1;; *) h=https://$h;; esac   # the password only goes over TLS
  echo "$h"
}
mlogin() {
  mkdir -p "$MC"; chmod 700 "$MC"
  MHOST=$(mhost) || { status matrix "error: the Matrix address should look like @name:server"; return 1; }
  [ -s "$MC/auth" ] && [ -s "$MC/me" ] && [ "$(cat "$MC/host" 2>/dev/null)" = "$MHOST $ACC_USER" ] && { MME=$(cat "$MC/me"); return 0; }
  status matrix "busy connecting"
  rm -f "$MC/auth" "$MC/state.json"
  ( umask 077; : > "$MC/auth"; printf %s "$ACC_PASS" > "$MC/pw" )
  c=$(mx login "$ACC_USER" "$MC/pw" | mcurl POST /_matrix/client/v3/login "$MC/answer" -H 'Content-Type: application/json' --data-binary @-)
  rm -f "$MC/pw"
  case $c in
    200) ;;
    401|403) status matrix "error: the server did not accept the Matrix address or password"; rm -f "$MC/answer"; return 1;;
    000) status matrix "error: no answer from $MHOST (is Wi-Fi on?)"; return 1;;
    *) status matrix "error: the Matrix server answered $c (does it allow signing in with a password?)"; rm -f "$MC/answer"; return 1;;
  esac
  t=$(mx token "$MC/answer"); rm -f "$MC/answer"
  [ -n "$t" ] || { status matrix "error: the server gave no sign-in token"; return 1; }
  ( umask 077
    printf 'header = "Authorization: Bearer %s"\n' "$(echo "$t" | sed -n 1p)" > "$MC/auth"
    echo "$t" | sed -n 2p > "$MC/me"; echo "$MHOST $ACC_USER" > "$MC/host" )
  MME=$(cat "$MC/me"); log "matrix: signed in"
}
msync() {
  since=$(mx get "$MC/state.json" since)
  q='filter=%7B%22room%22%3A%7B%22timeline%22%3A%7B%22limit%22%3A30%7D%2C%22state%22%3A%7B%22lazy_load_members%22%3Atrue%7D%2C%22ephemeral%22%3A%7B%22types%22%3A%5B%5D%7D%7D%2C%22presence%22%3A%7B%22types%22%3A%5B%5D%7D%7D'
  if [ -n "$since" ]; then q="$q&since=$(enc "$since")&timeout=3000"; else q="$q&timeout=0"; status matrix "busy loading your rooms"; fi
  c=$(mcurl GET "/_matrix/client/v3/sync?$q" "$MC/answer")
  case $c in
    200) MATRIX_ME=$MME mx sync "$MC/state.json" "$MC/answer" "$M" "$(tz)" && status matrix "ok $MME|o|"; rm -f "$MC/answer"; return 0;;
    401) rm -f "$MC/auth" "$MC/answer"; status matrix "error: signed out by the server, signing in again"; return 1;;
    000) status matrix "error: no answer from the Matrix server (is Wi-Fi on?)"; return 1;;
    *) status matrix "error: the Matrix server answered $c"; rm -f "$MC/answer"; return 1;;
  esac
}
mpost() {  # mpost METHOD PATH BODY: a request whose failure is told
  c=$(printf %s "$3" | mcurl "$1" "$2" "$MC/post" -H 'Content-Type: application/json' --data-binary @-)
  rm -f "$MC/post"
  [ "$c" = 200 ] || { log "matrix: $1 failed with $c"; status matrix "error: that did not go through ($c)"; return 1; }
}
mrequest() {
  cmd=${1%% *}; rest=${1#* }; [ "$rest" = "$1" ] && rest=
  id=${rest%% *}; text=${rest#* }; [ "$text" = "$rest" ] && text=
  if [ "$cmd" = close ]; then mx close "$MC/state.json"; return; fi
  mxid_ok "$id" || { status matrix "error: that is not a Matrix address (@name:server or #room:server)"; return; }
  case $cmd in
    open)
      ev=$(mx open "$MC/state.json" "$M" "$id" "$(tz)") || return
      if [ "$ev" = invite ]; then mpost POST "/_matrix/client/v3/join/$(enc "$id")" '{}'
      elif [ -n "$ev" ]; then mpost POST "/_matrix/client/v3/rooms/$(enc "$id")/receipt/m.read/$(enc "$ev")" '{}'; fi;;
    send)
      [ -n "$text" ] || return
      # without encryption nothing is put into an encrypted room: the others would see it unprotected
      [ "$(mx get "$MC/state.json" encrypted "$id")" = no ] || { status matrix "error: this room is encrypted: not sent"; return; }
      TXN=$((TXN + 1))
      mpost PUT "/_matrix/client/v3/rooms/$(enc "$id")/send/m.room.message/k$(date +%s)$TXN" "$(mx text "$M" "$text")";;
    join) mpost POST "/_matrix/client/v3/join/$(enc "$id")" '{}';;
    leave) mpost POST "/_matrix/client/v3/rooms/$(enc "$id")/leave" '{}';;
    add) case $id in @*:*) mpost POST /_matrix/client/v3/createRoom "{\"invite\":[\"$id\"],\"is_direct\":true,\"preset\":\"trusted_private_chat\"}";; *) status matrix "error: a person is @name:server";; esac;;
  esac
}
matrix_loop() {
  TXN=0
  while :; do
    if ! wanted || ! enabled matrix; then pause 2; continue; fi
    if ! account matrix; then forget matrix; status matrix setup; pause 3; continue; fi
    mlogin || { pause 15; continue; }
    if [ -f "$M/request" ] && mv "$M/request" "$M/request.run"; then
      # read on file descriptor 3: the commands inside must not eat the lines
      while IFS= read -r l <&3; do [ -n "$l" ] && mrequest "$l"; done 3< "$M/request.run"
      rm -f "$M/request.run"
    fi
    msync || { pause 10; continue; }
    pause 1
  done
}

# ------------------------------------------------------------------ bitchat's location channels
# bin/pumpkin-bitchat (chat/bitchat.c). No account. The list of relays is bitchat's own, fetched again after a week, and
# only while the service is switched on: nothing is contacted for someone who never does.
BBIN=${CHAT_BITCHAT:-./bin/pumpkin-bitchat}
RELAYS=https://raw.githubusercontent.com/permissionlesstech/bitchat/main/relays/online_relays_gps.csv
relays() {
  f=$CACHE/bitchat/relays.csv
  [ -s "$f" ] && [ -z "$(find "$f" -mtime +7 2>/dev/null)" ] && return 0
  if curl -sS -f -m 30 --max-filesize 200000 --cacert "$CAFILE" -o "$f.new" "$RELAYS" 2>>./chat.log && [ -s "$f.new" ]; then mv "$f.new" "$f"; else rm -f "$f.new"; fi
  [ -s "$f" ]   # an old list is better than none
}
bitchat_loop() {
  D=$APP/bitchat
  while :; do
    if ! wanted || ! enabled bitchat; then pause 2; continue; fi
    if [ ! -x "$BBIN" ]; then status bitchat "setup"; pause 10; continue; fi
    mkdir -p "$CACHE/bitchat"; chmod 700 "$CACHE/bitchat"
    relays || { status bitchat "error: could not get the list of relays (is Wi-Fi on?)"; pause 15; continue; }
    # it ends by itself when the app closes, or when a place was joined and the list is not there yet
    "$BBIN" run "$D" "$CACHE/bitchat" "$CAFILE" "$(tz)" 2>>./chat.log || { status bitchat "error: the channel program stopped"; pause 10; }
    pause 1
  done
}

mkdir -p "$APP/xmpp" "$APP/matrix" "$APP/bitchat"
log "chat started"
xmpp_loop & X=$!
matrix_loop & Y=$!
bitchat_loop & Z=$!
trap 'kill $X $Y $Z 2>/dev/null; pkill -x pumpkin-chat 2>/dev/null; pkill -x pumpkin-bitchat 2>/dev/null; exit 0' TERM INT
wait
