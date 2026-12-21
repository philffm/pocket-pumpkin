#!/bin/sh
# readlater.sh: brings the articles saved in Wallabag to the Kindle as files the Reader app opens. Started by run.sh.
# The account is the one of the Accounts app that is used for "readlater" (kind wallabag: server, user, password, and the
# API client's id and secret from Wallabag > API clients management, kept as ACC_BUCKET and ACC_REGION). Nothing but the
# server the user typed is asked. The password and the token never go on a command line or into a log.
#   PALM/ReadLater/request   "sync", written by the Reader app (or anything else)
#   PALM/ReadLater/status    "ok N new", "setup" (no account), "busy ...", "error: ...", written last
# The articles: ROOT/ReadLater/wb-<id>.html (ROOT is /mnt/us/documents). Unread ones only, newest 40; one that is already a
# file is left alone, so a book you are in the middle of never changes.
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
cd "$(dirname "$0")"
. ./syncconf.sh
D=${RLDIR:-./vfs/app_card/PALM/ReadLater}
OUT=${RLROOT:-/mnt/us/documents}/ReadLater
UA='Kindle Palm OS'
mkdir -p "$D"
log() { echo "$(date '+%F %T') $*" >> ./readlater.log; }
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
CC=/tmp/readlater.curl.$$ ANS=/tmp/readlater.ans.$$ FORM=/tmp/readlater.form.$$
cleanup() { rm -f "$CC" "$ANS" "$FORM"; }
trap 'cleanup; exit 0' INT TERM HUP
urlenc() { printf %s "$1" | od -An -v -tx1 | tr -d ' \n' | sed 's/../%&/g'; }

load() {
  SYNC_URL=; SYNC_USER=; SYNC_PASS=; ACC_BUCKET=; ACC_REGION=
  if [ -n "${RL_CONF:-}" ]; then CONF=$RL_CONF; else CONF=$(acc_find readlater) || CONF=; fi
  [ -n "$CONF" ] && [ -f "$CONF" ] && . "$CONF"
  [ "${SYNC_KIND:-}" = wallabag ] || return 1
  SERVER=${SYNC_URL%/}
  [ -n "$SERVER" ] && [ -n "$SYNC_USER" ] && [ -n "$SYNC_PASS" ] && [ -n "$ACC_BUCKET" ] && [ -n "$ACC_REGION" ]
}
sync() {
  # a Kaivou library (Accounts: kind kaivou) is read by kaivo.sh; the passphrase file is for it only
  c=${RL_CONF:-$(acc_find readlater)}; k=$( SYNC_KIND=; [ -f "$c" ] && . "$c" 2>/dev/null; echo "$SYNC_KIND" )
  if [ "$k" = kaivou ]; then KV_CONF=$c sh ./kaivo.sh once; return; fi
  rm -f "$D/pass"
  load || { status setup; return; }
  status "busy signing in"
  # the sign-in form goes in a file of mode 600, read by curl from there
  ( umask 077; printf 'grant_type=password&client_id=%s&client_secret=%s&username=%s&password=%s' \
      "$(urlenc "$ACC_BUCKET")" "$(urlenc "$ACC_REGION")" "$(urlenc "$SYNC_USER")" "$(urlenc "$SYNC_PASS")" > "$FORM" )
  c=$(curl -sS -m 60 -A "$UA" -o "$ANS" -w '%{http_code}' --data-binary "@$FORM" "$SERVER/oauth/v2/token" 2>>./readlater.log)
  rm -f "$FORM"
  case $c in 2*) ;; 400|401) cleanup; status "error: Wallabag did not accept the client or the user and password"; return;;
    *) log "token: HTTP $c"; cleanup; status "error: no answer from Wallabag"; return;; esac
  tok=$(lua ./readlater.lua token "$ANS" 2>>./readlater.log) || { cleanup; status "error: Wallabag gave no token"; return; }
  rm -f "$ANS"
  ( umask 077; printf 'header = "Authorization: Bearer %s"\n' "$tok" > "$CC" )
  status "busy loading"
  c=$(curl -sS -m 90 -A "$UA" -K "$CC" -o "$ANS" -w '%{http_code}' "$SERVER/api/entries.json?archive=0&perPage=40&sort=created&order=desc&detail=full" 2>>./readlater.log)
  rm -f "$CC"
  case $c in 2*) ;; *) log "entries: HTTP $c"; cleanup; status "error: could not read the list (HTTP $c)"; return;; esac
  mkdir -p "$OUT"
  n=$(lua ./readlater.lua entries "$ANS" "$OUT" 40 2>>./readlater.log) || { cleanup; status "error: the answer was not readable"; return; }
  cleanup
  status "ok $n new"
}

rm -f "$D/request"; status "idle"
while :; do
  if [ -f "$D/request" ]; then
    R=$(head -1 "$D/request"); rm -f "$D/request"
    case $R in sync) sync;; esac
  fi
  pause 2
done
