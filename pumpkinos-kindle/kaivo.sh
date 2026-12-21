#!/bin/sh
# kaivo.sh: brings the unread articles of a Kaivou library to the Kindle as files the Reader app opens (read-only).
# The account is the one of the Accounts app used for "readlater" with SYNC_KIND=kaivou; where the library lies is
# ACC_STORE: cloud (byPhil Cloud, SYNC_PASS is the session token), webdav (SYNC_URL, SYNC_USER, SYNC_PASS) or s3
# (SYNC_URL = endpoint, ACC_BUCKET, ACC_REGION, SYNC_USER = key, SYNC_PASS = secret). The folder is ACC_ROOT when the
# account has one, else kaivo-sync, else aish-sync (libraries made before the rename), else the address itself.
#   kaivo.sh           the loop: answers PALM/ReadLater/request "sync" when the readlater account is a Kaivou one
#   kaivo.sh once      one sync, then exit (readlater.sh calls this for a Kaivou account)
#   PALM/ReadLater/pass     the passphrase, written by the app; read once and deleted at once, whatever happens
#   PALM/ReadLater/status   "ok N new", "setup" (no account), "needpass", "busy ...", "error: ...", written last
# The passphrase becomes two derived keys in $ACC_DIR/kaivo.key (mode 600, beside the accounts, so with encrypted data it
# is encrypted too); the passphrase itself is never kept, never on a command line, never in a log. kaivo.state there
# remembers which record files were read (name, ETag, a few article marks), so a sync downloads only what changed.
# The articles: ROOT/ReadLater/kv-<id>.html (ROOT is /mnt/us/documents), the newest 40 neither read nor archived; a file
# that is there is left alone, so a book you are in the middle of never changes.
PAUSE_LOCKED=1
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
cd "$(dirname "$0")"
. ./syncconf.sh
D=${RLDIR:-./vfs/app_card/PALM/ReadLater}
OUT=${RLROOT:-/mnt/us/documents}/ReadLater
KEY=${KV_KEY:-$ACC_DIR/kaivo.key}
STATE=${KV_STATE:-$ACC_DIR/kaivo.state}
MAX=${KV_MAX:-40}
# the program: in bin/ (which run.sh links into the RAM folder of encrypted data too), or beside this script
DEC=${KV_DEC:-}; [ -n "$DEC" ] || { [ -x ./bin/kaivo-dec ] && DEC=./bin/kaivo-dec || DEC=./kaivo-dec; }; export KV_DEC="$DEC"
UA='Kindle Palm OS'
mkdir -p "$D"
log() { echo "$(date '+%F %T') $*" >> ./kaivo.log; }
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
T=/tmp/kaivo.$$
cleanup() { rm -rf "$T"; }
trap 'cleanup; rm -f "$D/pass"; exit 0' INT TERM HUP

kind_of_readlater() {   # prints the kind of the readlater account
  if [ -n "${KV_CONF:-}" ]; then c=$KV_CONF; else c=$(acc_find readlater) || return 1; fi
  ( SYNC_KIND=; . "$c" 2>/dev/null; echo "$SYNC_KIND" )
}
load() {
  SYNC_KIND=; SYNC_URL=; SYNC_USER=; SYNC_PASS=; ACC_BUCKET=; ACC_REGION=; ACC_STORE=; ACC_ROOT=
  if [ -n "${KV_CONF:-}" ]; then CONF=$KV_CONF; else CONF=$(acc_find readlater) || CONF=; fi
  [ -n "$CONF" ] && [ -f "$CONF" ] && . "$CONF"
  [ "${SYNC_KIND:-}" = kaivou ] || return 1
  STORE=${ACC_STORE:-webdav}; URL=${SYNC_URL%/}
  case $URL in http://*|https://*|"") ;; *) URL="https://$URL";; esac   # saved as typed by the Accounts app
  case $STORE in
    cloud) URL=${URL:-${KAIVOU_API:-https://api.byphil.eu}}
           # the session token goes to byPhil's address over https only (plain http: a test server on this machine)
           case $URL in https://*|http://127.0.0.1[:/]*|http://127.0.0.1|http://localhost[:/]*) ;; *) return 2;; esac
           [ -n "$SYNC_PASS" ] || return 1;;
    webdav) [ -n "$URL" ] || return 1;;
    s3) [ -n "$URL" ] && [ -n "$ACC_BUCKET" ] && [ -n "$SYNC_USER" ] && [ -n "$SYNC_PASS" ] || return 1; ACC_REGION=${ACC_REGION:-auto};;
    *) return 1;;
  esac
  return 0
}
# the login for curl, in a file of mode 600 that curl reads (-K), never on a command line
authfile() {
  q() { printf %s "$1" | sed 's/[\\"]/\\&/g'; }
  ( umask 077
    case $STORE in
      cloud) printf 'header = "Authorization: Bearer %s"\n' "$(printf %s "$SYNC_PASS" | tr -d '"\\\r\n')";;
      webdav) [ -z "$SYNC_USER$SYNC_PASS" ] || printf 'user = "%s:%s"\n' "$(q "$SYNC_USER")" "$(q "$SYNC_PASS")";;
      s3) printf 'user = "%s:%s"\naws-sigv4 = "aws:amz:%s:s3"\n' "$(q "$SYNC_USER")" "$(q "$SYNC_PASS")" "$(q "$ACC_REGION")";;
    esac > "$T/cc" )
}
enc() { lua ./kaivo.lua enc "$1"; }
# http CODE of one request; the answer goes to $2. req METHOD OUTFILE URL [curl args]
req() { m=$1; o=$2; u=$3; shift 3; curl -sS -m 90 --max-filesize 25000000 -A "$UA" -K "$T/cc" -X "$m" -o "$o" -w '%{http_code}' "$@" "$u" 2>>./kaivo.log; }
# the address of a file of the place: path relative to the library's folder
url_of() {
  p=$1; [ -n "$ROOT" ] && p="$ROOT/$1"
  case $STORE in
    cloud) echo "$URL/v1/cloud/file?path=$(enc "$p" | sed 's#/#%2F#g')";;
    webdav) echo "$URL/$(enc "$p")";;
    s3) echo "$URL/$(enc "$ACC_BUCKET")/$(enc "$p")";;
  esac
}
get() { req GET "$2" "$(url_of "$1")"; }

# finds the library's folder and reads meta.json into $T/meta.json
find_root() {
  if [ -n "${ACC_ROOT:-}" ]; then roots=$ACC_ROOT; else roots="kaivo-sync aish-sync ."; fi
  for r in $roots; do
    ROOT=$r; [ "$r" = . ] && ROOT=
    c=$(get meta.json "$T/meta.json")
    case $c in
      200) return 0;;
      401|403) MSG="the server did not accept the login (HTTP $c)"; [ "$STORE" = cloud ] && MSG="the byPhil sign-in ran out: sign in again in Accounts"; return 1;;
      402) MSG="byPhil Cloud needs the Support Pass"; return 1;;
      404) ;;
      000) MSG="no answer from the server (is Wi-Fi on?)"; return 1;;
      *) MSG="the server answered HTTP $c"; return 1;;
    esac
  done
  MSG="no Kaivou library found there"; return 1
}

# the record files in r/ -> $T/list ("name etag size")
list_place() {
  : > "$T/list"; dir=r; [ -n "$ROOT" ] && dir="$ROOT/r"
  case $STORE in
    cloud)
      c=$(req GET "$T/ans" "$URL/v1/cloud/list?prefix=$(enc "$dir" | sed 's#/#%2F#g')")
      [ "$c" = 200 ] || { MSG="could not list the library (HTTP $c)"; return 1; }
      lua ./kaivo.lua list cloud "$T/ans" "$dir" > "$T/list" 2>>./kaivo.log || { MSG="the listing was not readable"; return 1; };;
    webdav)
      pf='<?xml version="1.0"?><d:propfind xmlns:d="DAV:"><d:prop><d:getetag/><d:getcontentlength/><d:getlastmodified/><d:resourcetype/></d:prop></d:propfind>'
      c=$(req PROPFIND "$T/ans" "$URL/$(enc "$dir")/" -H 'Depth: 1' -H 'Content-Type: application/xml' --data "$pf")
      case $c in 207|200) ;; 404) return 0;; *) MSG="could not list the library (HTTP $c)"; return 1;; esac
      lua ./kaivo.lua list dav "$T/ans" "$dir" > "$T/list" 2>>./kaivo.log || { MSG="the listing was not readable"; return 1; };;
    s3)
      tok=; pages=0
      while :; do
        # the query already sorted and encoded: older curl signs it as it stands
        q="delimiter=%2F&list-type=2&prefix=$(enc "$dir/" | sed 's#/#%2F#g')"
        [ -n "$tok" ] && q="continuation-token=$(enc "$tok" | sed 's#/#%2F#g')&$q"
        c=$(req GET "$T/ans" "$URL/$(enc "$ACC_BUCKET")?$q")
        [ "$c" = 200 ] || { MSG="could not list the library (HTTP $c)"; [ "$c" = 403 ] && MSG="the storage did not accept the key (or the region is wrong)"; return 1; }
        lua ./kaivo.lua list s3 "$T/ans" "$dir" > "$T/page" 2>>./kaivo.log || { MSG="the listing was not readable"; return 1; }
        grep -v '^#next ' "$T/page" >> "$T/list"
        tok=$(sed -n 's/^#next //p' "$T/page"); pages=$((pages + 1))
        [ -n "$tok" ] && [ $pages -lt 500 ] || break
      done;;
  esac
  return 0
}

# downloads what $T/cur (one piece of the plan) names into $T/f/<name>
BATCH=1
fetch() {
  rm -rf "$T/f"; mkdir -p "$T/f"
  if [ "$STORE" = cloud ] && [ $BATCH = 1 ] && [ "$(wc -l < "$T/cur" | tr -d ' ')" -gt 1 ]; then
    lua ./kaivo.lua body "$T/cur" "$ROOT" > "$T/body" 2>>./kaivo.log
    c=$(req POST "$T/ans" "$URL/v1/cloud/files" -H 'Content-Type: application/json' --data-binary "@$T/body")
    case $c in
      200) lua ./kaivo.lua split "$T/ans" "$ROOT" "$T/f" >/dev/null 2>>./kaivo.log || log "batch answer not readable";;
      404) log "no batch requests here: one by one"; BATCH=0;;
      401|402|429) MSG="byPhil Cloud answered HTTP $c"; [ "$c" = 401 ] && MSG="the byPhil sign-in ran out: sign in again in Accounts"; return 1;;
      *) log "batch: HTTP $c";;
    esac
    rm -f "$T/ans" "$T/body"
  fi
  fails=0
  while read -r name etag size; do
    [ -f "$T/f/$name" ] && continue
    c=$(get "r/$name" "$T/f/$name")
    case $c in
      200) ;;
      401|403) rm -f "$T/f/$name"; MSG="the server did not accept the login (HTTP $c)"; return 1;;
      *) rm -f "$T/f/$name"; fails=$((fails + 1)); log "get $name: HTTP $c"; [ "$c" = 000 ] && [ $fails -ge 3 ] && { MSG="the connection was lost"; return 1; };;
    esac
  done < "$T/cur"
  return 0
}

# the plan in pieces (at most 50 files, 1 MB): download, open, apply, forget; /tmp holds one piece at a time.
# pieces MODE WHAT: MODE learn (only STATE) or write (also the HTML files); WHAT for the status line. WRITTEN adds up.
pieces() {
  rm -f "$T"/chunk.*
  np=$(lua ./kaivo.lua chunks "$T/plan" "$T" 2>>./kaivo.log) || { MSG="could not plan the sync"; return 1; }
  i=1; bad=0
  while [ "$i" -le "$np" ]; do
    mv "$T/chunk.$i" "$T/cur"
    status "busy $2 ($i of $np)"
    fetch || return 1
    rm -rf "$T/j"; mkdir -p "$T/j"
    while read -r name etag size; do
      [ -f "$T/f/$name" ] || continue
      # kaivo-dec writes nothing before the tag checked out; a file it refuses leaves gzip nothing to read (an error)
      if "$DEC" open "$KEY" "$T/f/$name" 2>>./kaivo.log | gzip -dc > "$T/j/$name.json" 2>>./kaivo.log && [ -s "$T/j/$name.json" ]; then :
      else rm -f "$T/j/$name.json"; bad=$((bad + 1)); fi
      rm -f "$T/f/$name"
    done < "$T/cur"
    r=$(lua ./kaivo.lua apply "$STATE" "$T/list" "$T/cur" "$T/j" "$OUT" "$MAX" "$KEY" "$1" 2>>./kaivo.log) || { MSG="the records were not readable"; return 1; }
    WRITTEN=$((WRITTEN + ${r%% *}))
    rm -rf "$T/j" "$T/f"
    i=$((i + 1))
  done
  [ $bad = 0 ] || log "$bad record files could not be opened (skipped, tried again next time)"
  return 0
}

# the key: from kaivo.key when it still opens this library, else from the passphrase the app left in PALM/ReadLater/pass
key_ready() {
  salt=$(sed -n 1p "$T/meta"); iter=$(sed -n 2p "$T/meta"); check=$(sed -n 3p "$T/meta")
  if [ -f "$KEY" ]; then
    if [ "$(sed -n 's/^salt //p' "$KEY")" = "$salt" ] && [ "$("$DEC" check "$KEY" "$check" 2>/dev/null | gzip -dc 2>/dev/null)" = '"aish-sync-ok"' ]; then
      rm -f "$D/pass"; return 0
    fi
    log "the kept key does not open this library (a new place?): asking for the passphrase"
    rm -f "$KEY"
  fi
  [ -s "$D/pass" ] || { rm -f "$D/pass"; MSG=needpass; return 1; }
  status "busy opening the library (up to a minute)"
  mkdir -p "$(dirname "$KEY")"
  lua ./kaivo.lua canon "$D/pass" 2>/dev/null | "$DEC" key "$salt" "$iter" "$KEY" "$check" 2>>./kaivo.log; rc=$?
  rm -f "$D/pass"
  case $rc in
    0) ;;
    2) MSG="error: the passphrase does not open the library"; return 1;;
    *) MSG="error: could not keep the key"; return 1;;
  esac
  [ "$("$DEC" check "$KEY" "$check" 2>/dev/null | gzip -dc 2>/dev/null)" = '"aish-sync-ok"' ] || { rm -f "$KEY"; MSG="error: the passphrase does not open the library"; return 1; }
  log "key made"
  return 0
}

sync() {
  load; lr=$?
  if [ $lr != 0 ]; then rm -f "$D/pass"; [ $lr = 2 ] && { status "error: byPhil Cloud needs https"; return; }; status setup; return; fi
  rm -rf "$T"; ( umask 077; mkdir -p "$T" ) || { status "error: no room in /tmp"; return; }
  authfile
  status "busy connecting"
  MSG=
  find_root || { rm -f "$D/pass"; cleanup; status "error: $MSG"; return; }
  lua ./kaivo.lua meta "$T/meta.json" > "$T/meta" 2>>./kaivo.log || { rm -f "$D/pass"; cleanup; status "error: this is not an encrypted Kaivou library"; return; }
  if ! key_ready; then cleanup; case $MSG in needpass|error:*) status "$MSG";; *) status "error: $MSG";; esac; return; fi
  status "busy listing"
  list_place || { cleanup; status "error: $MSG"; return; }
  mkdir -p "$OUT"
  WRITTEN=0
  # first what changed, to learn which articles are new, read or archived (no files yet: the newest MAX are known only
  # once the whole listing is learned), then the articles that should have a file and have none
  lua ./kaivo.lua plan "$T/list" "$STATE" "$OUT" "$MAX" > "$T/plan" 2>>./kaivo.log || { cleanup; status "error: could not plan the sync"; return; }
  pieces learn loading || { cleanup; status "error: $MSG"; return; }
  lua ./kaivo.lua plan "$T/list" "$STATE" "$OUT" "$MAX" want > "$T/plan" 2>>./kaivo.log || { cleanup; status "error: could not plan the sync"; return; }
  pieces write "writing articles" || { cleanup; status "error: $MSG"; return; }
  total=$WRITTEN
  cleanup
  status "ok $total new"
  log "sync: $total new"
}

if [ "${1:-}" = once ]; then sync; rm -f "$D/pass"; exit 0; fi
[ "$(kind_of_readlater)" = kaivou ] && status idle
while :; do
  # the request is shared with readlater.sh (Wallabag): taken only when the readlater account is a Kaivou one
  if [ -f "$D/request" ] && [ "$(kind_of_readlater)" = kaivou ]; then
    R=$(head -1 "$D/request"); rm -f "$D/request"
    case $R in sync) sync;; esac
  fi
  pause 2
done
