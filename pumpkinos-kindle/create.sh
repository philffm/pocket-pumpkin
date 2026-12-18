#!/bin/sh
# create.sh: network side of the Create app. Started by run.sh. It asks an AI for an app and nothing else: an account
# of the Accounts app with the use "ai" (OpenRouter or another OpenAI-compatible server) when there is one, else the
# Claude bridge (the account the Claude app uses). Only the description, and the app being changed, are sent.
#   PALM/Create/request   "make" or "change", written by the app, with say.txt (and old.lua) beside it
#   PALM/Create/made.lua  the answer;  PALM/Create/status   busy | ok | error: ...
# The key is never on a command line or in a log.
cd "$(dirname "$0")"
. ./syncconf.sh
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
D=${CREATE_DIR:-./vfs/app_card/PALM/Create}
T=/tmp/create.$$
log() { echo "$(date '+%F %T') $*" >> ./create.log; }
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
fail() { status "error: $*"; log "failed: $*"; }

why() {   # an HTTP code as a sentence
  case $1 in
    401|403) echo "the server refused the key or token";;
    402) echo "the AI account is out of credit";;
    404) echo "not found: check the address and the model name";;
    429) echo "too many requests, try again later";;
    000) echo "no answer (is Wi-Fi on, is the address right?)";;
    *) echo "the server answered with error $1";;
  esac
}

make() {   # make "old.lua or nothing"
  old=$1
  [ -s "$D/say.txt" ] || { fail "nothing to make"; return; }
  status busy
  rm -f "$D/made.lua"
  acc_migrate 2>/dev/null
  f=$(acc_find ai)
  if [ -n "$f" ]; then
    SYNC_URL=; SYNC_USER=; SYNC_PASS=; . "$f" 2>/dev/null
    [ -n "$SYNC_USER" ] || { fail "the AI account has no model name"; return; }
    lua ./create.lua ask "$SYNC_USER" ./lib/create_guide.txt "$D/say.txt" $old > "$T.body" || { fail "could not write the request"; return; }
    ( umask 077; printf 'header = "Authorization: Bearer %s"\n' "$(printf %s "$SYNC_PASS" | tr -d '"\\\r\n')" > "$T.auth" )
    c=$(curl -sS -m 300 -K "$T.auth" -H 'Content-Type: application/json' --data-binary @"$T.body" -o "$T.answer" \
          -w '%{http_code}' "${SYNC_URL%/}/chat/completions" 2>>./create.log)
    mode=openai
  else
    CLAUDE_URL=; CLAUDE_TOKEN=
    f=$(acc_find claude) && . "$f" 2>/dev/null
    [ -z "$CLAUDE_URL" ] && [ -f /mnt/us/claude.conf ] && . /mnt/us/claude.conf 2>/dev/null
    [ -n "$CLAUDE_URL" ] || { fail "no AI yet: add one in Accounts, or connect the Claude app"; return; }
    lua ./create.lua bridge "$D/say.txt" $old > "$T.body" || { fail "could not write the request"; return; }
    ( umask 077; printf 'header = "X-Token: %s"\n' "$(printf %s "$CLAUDE_TOKEN" | tr -d '"\\\r\n')" > "$T.auth" )
    c=$(curl -sS -m 390 -K "$T.auth" -H 'Content-Type: application/json' --data-binary @"$T.body" -o "$T.answer" \
          -w '%{http_code}' "$CLAUDE_URL/create" 2>>./create.log)
    mode=code
  fi
  log "$mode answered $c"
  case $c in
    200) if lua ./create.lua $mode < "$T.answer" > "$T.lua" 2>"$T.err"; then mv "$T.lua" "$D/made.lua"; status ok
         else fail "$(head -1 "$T.err")"; fi;;
    409) fail "the bridge only does this in your own network, one at a time";;
    422) fail "$(head -1 "$T.answer" | cut -c1-90)";;
    404) if [ $mode = code ]; then fail "the bridge is older: restart it on your computer"; else fail "$(why $c)"; fi;;
    *) fail "$(why $c)";;
  esac
}

mkdir -p "$D"
rm -f "$D/request" "$D/request.run"
log "create started"
while :; do
  if [ -f "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    read -r verb < "$D/request.run"
    case $verb in
      make) make "";;
      change) if [ -s "$D/old.lua" ]; then make "$D/old.lua"; else fail "the app to change is missing"; fi;;
    esac
    rm -f "$D/request.run" "$T.body" "$T.auth" "$T.answer" "$T.lua" "$T.err"
  fi
  pause 1
done
