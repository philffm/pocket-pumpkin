#!/bin/sh
# accounts.sh: the helper of the Accounts app. Started by run.sh. Accounts are files in /mnt/us/accounts (see syncconf.sh).
#   PALM/Accounts/request   one command a line, written by the app:
#       list                 -> list: id|name|kind|uses  (one account a line), status
#       probe                -> reads "new" (KEY=value lines: KIND NAME URL USER PASS BUCKET REGION), asks the server what
#                               it offers -> found: "use|label" lines, offers, status ("ok" or "error: ...")
#       save <id>            -> reads "new" and "uses" (words) and writes the account
#       uses <id>            -> reads "uses": what this account is used for
#       show <id>            -> detail: name|kind|url|user|uses|offers
#       remove <id>
#       code                 -> Kaivou in byPhil Cloud: mails a one-time code to USER (the e-mail address)
#   A Kaivou library lies on WebDAV, S3 or byPhil Cloud (STORE=webdav|s3|cloud). For the cloud, PASS is the code from the
#   mail; what is saved is the session token the server gives for it.
#   PALM/Accounts/status     "ok", "busy", "error: ...", written last; the app waits for it.
#   Passwords never go into a log. Nothing is sent anywhere but to the server the user typed.
PAUSE_LOCKED=1
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
cd "$(dirname "$0")"
. ./syncconf.sh
D=${ACCDIR_APP:-./vfs/app_card/PALM/Accounts}
log() { echo "$(date '+%F %T') $*" >> ./accounts.log; }
status() { echo "$*" > "$D/status"; }
UA='Kindle Palm OS'

# value of KEY in the "new" file (KEY=value, the value to the end of the line)
nv() { sed -n "s/^$1=//p" "$D/new" | head -1; }
# the password: as typed, or, left empty when an account is signed in again (ID=), the one that is saved
nvpass() {
  _p=$(nv PASS)
  if [ -z "$_p" ]; then
    _i=$(acc_id "$(nv ID)")
    [ -n "$_i" ] && [ -f "$ACC_DIR/$_i.conf" ] && _p=$( SYNC_PASS=; . "$ACC_DIR/$_i.conf" 2>/dev/null; printf %s "$SYNC_PASS" )
  fi
  printf %s "$_p"
}

urlenc() { printf %s "$1" | od -An -v -tx1 | tr -d ' \n' | sed 's/../%&/g'; }
# curl without the password on the command line: a config file in /tmp, mode 600, removed after
CC=/tmp/accounts-curl.$$
authfile() { ( umask 077; printf 'user = "%s:%s"\n' "$(printf %s "$1" | sed 's/[\\"]/\\&/g')" "$(printf %s "$2" | sed 's/[\\"]/\\&/g')" > "$CC" ); }
cleanup() { rm -f "$CC" /tmp/accounts-body; }

# ------------------------------------------------------------------ byPhil Cloud (Kaivou)
KAIVOU_API=${KAIVOU_API:-https://api.byphil.eu}
# unlike code() below, without -k: the session token goes only to a server whose certificate holds
api() { m=$1; p=$2; shift 2; ( umask 077; curl -sS -m 30 -A "$UA" -X "$m" -o /tmp/accounts-body -w '%{http_code}' "$KAIVOU_API$p" "$@" 2>/dev/null ); }
jv() { grep -o "\"$1\"[[:space:]]*:[[:space:]]*\"[^\"]*\"" /tmp/accounts-body 2>/dev/null | head -1 | sed 's/^[^:]*:[[:space:]]*"//; s/"$//'; }
api_failed() {   # a sentence for a failed call; the server's own words when it sends some
  case $1 in
    000) MSG="no answer from byPhil (is Wi-Fi on, is the clock right?)";;
    429) MSG="too many tries, please wait a bit";;
    *) MSG=$(jv error | cut -c1-70); [ -n "$MSG" ] || MSG="byPhil answered with error $1";;
  esac
  return 1
}
email_ok() { case $1 in *[\"\\\ ]*) return 1;; ?*@?*.?*) return 0;; esac; return 1; }

send_code() {
  USER=$(nv USER)
  email_ok "$USER" || { MSG="type your e-mail address first"; return 1; }
  rm -f "$D/otp" "$D/token"
  c=$(printf '{"email":"%s"}' "$USER" | api POST /v1/auth/request-otp -H 'Content-Type: application/json' --data-binary @-)
  [ "$c" = 200 ] || { api_failed "$c"; return 1; }
  otp=$(jv otpId); [ -n "$otp" ] || { MSG="byPhil sent no code session"; return 1; }
  ( umask 077; printf %s "$otp" > "$D/otp" )
}

probe_cloud() {
  USER=$(nv USER); PASS=$(nv PASS | tr -d ' ')
  : > "$D/found"; OFFERS=""; EXTRA="ACC_STORE=cloud"
  if [ ! -f "$D/token" ]; then
    [ -f "$D/otp" ] || { MSG="press Send code first"; return 1; }
    case $PASS in ""|*[!A-Za-z0-9]*) MSG="type the code from the mail"; return 1;; esac
    c=$(printf '{"otpId":"%s","code":"%s"}' "$(cat "$D/otp")" "$PASS" | api POST /v1/auth/verify-otp -H 'Content-Type: application/json' --data-binary @-)
    [ "$c" = 200 ] || { api_failed "$c"; return 1; }
    tok=$(jv token); case $tok in ""|*[!A-Za-z0-9._-]*) MSG="byPhil sent no sign-in"; return 1;; esac
    ( umask 077; printf %s "$tok" > "$D/token" ); rm -f "$D/otp"
  fi
  ( umask 077; printf 'header = "Authorization: Bearer %s"\n' "$(cat "$D/token")" > "$CC" )
  c=$(api GET /v1/cloud -K "$CC")
  case $c in 200) ;; 401) rm -f "$D/token"; MSG="the sign-in ran out: send a new code"; return 1;; 404|503) MSG="byPhil Cloud is not available yet"; return 1;; *) api_failed "$c"; return 1;; esac
  grep -q '"available"[[:space:]]*:[[:space:]]*true' /tmp/accounts-body || { MSG="byPhil Cloud is not available yet"; return 1; }
  if ! grep -q '"pass"[[:space:]]*:[[:space:]]*true' /tmp/accounts-body; then   # without the pass: only what is there already
    grep -q '"files"[[:space:]]*:[[:space:]]*[1-9]' /tmp/accounts-body || { MSG="byPhil Cloud needs the Support Pass"; return 1; }
  fi
  add readlater "Read later"
}

# http CODE of a request: code METHOD URL [headers/args]; the answer goes to /tmp/accounts-body
code() { m=$1; u=$2; shift 2; curl -sS -m 30 -k -K "$CC" -A "$UA" -X "$m" -o /tmp/accounts-body -w '%{http_code}' "$u" "$@" 2>/dev/null; }   # a failed request prints 000
PF='<?xml version="1.0"?><d:propfind xmlns:d="DAV:"><d:prop><d:resourcetype/><d:current-user-principal/></d:prop></d:propfind>'

check_code() {   # turns a failed code into a sentence; 0 = fine to go on
  case $1 in
    2*|3*) return 0;;
    401|403) MSG="the server did not accept the user or password";;
    000) MSG="no answer from the server (is Wi-Fi on, is the address right?)";;
    404) MSG="the server answered, but not at this address";;
    *) MSG="the server answered with error $1";;
  esac
  return 1
}

# the chat services: the server may be left empty (it follows from the address)
probe_chat() {
  : > "$D/found"; OFFERS=""; EXTRA=""
  [ -n "$PASS" ] || { MSG="the password is missing"; return 1; }
  if [ "$KIND" = xmpp ]; then
    case $USER in ?*@?*.?*) ;; *) MSG="the address should look like name@server"; return 1;; esac
    [ -x bin/pumpkin-chat ] || { MSG="the XMPP program is not installed on this Kindle"; return 1; }
    ca=; for f in ./etc/cacert.pem /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/cert.pem; do [ -s "$f" ] && { ca=$f; break; }; done
    server=${URL#*://}; server=${server%%/*}
    MSG=$(printf '%s\n%s\n%s\n' "$USER" "$PASS" "$server" | bin/pumpkin-chat check "$ca" 2>&1) || { MSG=$(printf '%s' "$MSG" | tail -n 1); return 1; }
    MSG=""
    add xmpp "XMPP chat"
  else
    case $USER in @?*:?*) ;; *) MSG="the address should look like @name:server"; return 1;; esac
    h=${URL%/}
    if [ -z "$h" ]; then
      d=${USER#*:}
      h=$(curl -sS -m 20 -A "$UA" "https://$d/.well-known/matrix/client" 2>/dev/null | tr -d '\n' | sed -n 's/.*"base_url"[^"]*"\(https:[^"]*\)".*/\1/p')
      h=${h%/}; [ -n "$h" ] || h=https://$d
    fi
    case $h in https://*) ;; http://*) MSG="the password is only sent over https"; return 1;; *) h=https://$h;; esac
    ( umask 077; printf %s "$PASS" > "$CC" )
    body=$(lua ./matrix.lua login "$USER" "$CC"); : > "$CC"
    c=$(printf %s "$body" | ( umask 077; curl -sS -m 30 -A "$UA" -o /tmp/accounts-body -w '%{http_code}' -H 'Content-Type: application/json' --data-binary @- "$h/_matrix/client/v3/login" 2>/dev/null ))
    check_code "$c" || { case $c in 401|403) MSG="the server did not accept the Matrix address or password";; esac; return 1; }
    # this sign-in was only to check: it is ended again
    t=$(jv access_token)
    [ -n "$t" ] && { ( umask 077; printf 'header = "Authorization: Bearer %s"\n' "$t" > "$CC" ); curl -sS -m 20 -K "$CC" -o /dev/null -X POST "$h/_matrix/client/v3/logout" 2>/dev/null; }
    add matrix "Matrix chat"
  fi
  return 0
}

probe() {
  KIND=$(nv KIND); URL=$(nv URL); URL=${URL%/}; USER=$(nv USER); PASS=$(nvpass)
  STORE=""
  if [ "$KIND" = kaivou ]; then
    STORE=$(nv STORE); case ${STORE:=webdav} in cloud) probe_cloud; return;; webdav|s3) ;; *) MSG="unknown place for the library"; return 1;; esac
    KIND=$STORE   # the same check as for a plain WebDAV folder or S3 bucket
  fi
  : > "$D/found"; OFFERS=""; EXTRA=""
  if [ "$KIND" = xmpp ] || [ "$KIND" = matrix ]; then probe_chat; return; fi
  case $URL in http://*|https://*) ;; "") MSG="the server address is missing"; return 1;; *) URL="https://$URL";; esac
  [ -n "$USER" ] || [ "$KIND" = webdav ] || { MSG="the user name is missing"; [ "$KIND" = ai ] && MSG="the model name is missing"; return 1; }
  authfile "$USER" "$PASS"
  case $KIND in
    nextcloud)
      c=$(code PROPFIND "$URL/remote.php/dav/files/$USER/" -H 'Depth: 0' -H 'Content-Type: application/xml' --data "$PF"); check_code "$c" || { [ "$c" = 404 ] && MSG="this does not look like a Nextcloud server"; return 1; }
      add files "Files (sketches, expenses)"
      add podcasts "Podcasts"
      c=$(code PROPFIND "$URL/remote.php/dav/calendars/$USER/" -H 'Depth: 0' --data "$PF"); check_code "$c" && add calendar "Calendar"
      c=$(code PROPFIND "$URL/remote.php/dav/addressbooks/users/$USER/" -H 'Depth: 0' --data "$PF"); check_code "$c" && add contacts "Contacts"
      c=$(code GET "$URL/index.php/apps/notes/api/v1/notes?chunkSize=1" -H 'OCS-APIRequest: true'); check_code "$c" && add notes "Notes"
      c=$(code GET "$URL/index.php/apps/deck/api/v1.0/boards" -H 'OCS-APIRequest: true'); check_code "$c" && add deck "Deck";;
    caldav)
      # where the calendars and contacts are: the address as typed, or what /.well-known says
      # (contacts of a server that is not Nextcloud: ncsync reads address books with Nextcloud's "?export" only, so they are
      # not offered yet; add "contacts:carddav" here when ncsync reads them with a CardDAV REPORT)
      for kindpath in "calendar:caldav"; do
        use=${kindpath%%:*}; wk=${kindpath#*:}; home=""
        for start in "$URL" "$URL/.well-known/$wk"; do
          c=$(code PROPFIND "$start" -H 'Depth: 0' -H 'Content-Type: application/xml' --data "$PF")
          case $c in 401|403) MSG="the server did not accept the user or password"; return 1;; 000) MSG="no answer from the server (is Wi-Fi on, is the address right?)"; return 1;; esac
          case $c in 207) ;; *) continue;; esac
          pr=$(sed -n 's#.*<[A-Za-z0-9]*:current-user-principal[^>]*><[A-Za-z0-9]*:href>\([^<]*\)<.*#\1#p' /tmp/accounts-body | head -1)
          [ -n "$pr" ] && home="$(printf %s "$URL" | sed 's#^\(https\{0,1\}://[^/]*\).*#\1#')$pr" || home=$start
          break
        done
        [ -n "$home" ] || continue
        # the calendar or address book home under the principal
        pf2='<?xml version="1.0"?><d:propfind xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav" xmlns:a="urn:ietf:params:xml:ns:carddav"><d:prop><c:calendar-home-set/><a:addressbook-home-set/></d:prop></d:propfind>'
        c=$(code PROPFIND "$home" -H 'Depth: 0' -H 'Content-Type: application/xml' --data "$pf2")
        hs=$(sed -n 's#.*<[A-Za-z0-9]*:'"$([ $use = calendar ] && echo calendar || echo addressbook)"'-home-set[^>]*><[A-Za-z0-9]*:href>\([^<]*\)<.*#\1#p' /tmp/accounts-body | head -1)
        [ -n "$hs" ] || hs=$home
        full="$(printf %s "$URL" | sed 's#^\(https\{0,1\}://[^/]*\).*#\1#')${hs}"; case $hs in http*) full=$hs;; esac
        full=${full%/}
        if [ $use = calendar ]; then add calendar "Calendar"; EXTRA="$EXTRA
ACC_CAL_URL=$(acc_q "$full")"; else add contacts "Contacts"; EXTRA="$EXTRA
ACC_CARD_URL=$(acc_q "$full")"; fi
      done
      [ -n "$OFFERS" ] || { MSG="signed in, but found no calendar or contacts at this address. Ask your provider for the CalDAV address"; return 1; };;
    webdav)
      c=$(code PROPFIND "$URL/" -H 'Depth: 0' --data "$PF"); check_code "$c" || return 1
      add files "Files";;
    s3)
      BUCKET=$(nv BUCKET); REGION=$(nv REGION); [ -n "$REGION" ] || REGION=auto
      [ -n "$BUCKET" ] || { MSG="the bucket name is missing"; return 1; }
      c=$(curl -sS -m 30 -k -K "$CC" -A "$UA" --aws-sigv4 "aws:amz:$REGION:s3" -o /tmp/accounts-body -w '%{http_code}' "$URL/$BUCKET?list-type=2&max-keys=1" 2>/dev/null)
      check_code "$c" || { [ "$c" = 403 ] && MSG="the storage did not accept the key and secret (or the region is wrong)"; return 1; }
      add files "Files in the bucket"
      EXTRA="
ACC_BUCKET=$(acc_q "$BUCKET")
ACC_REGION=$(acc_q "$REGION")";;
    ai)   # OpenRouter or another OpenAI-compatible server: USER is the model, PASS the key (empty for a server without one)
      ( umask 077; : > "$CC"; [ -z "$PASS" ] || printf 'header = "Authorization: Bearer %s"\n' "$(printf %s "$PASS" | tr -d '"\\\r\n')" > "$CC" )
      case $URL in *openrouter.ai/*) p=key;; *) p=models;; esac   # OpenRouter lists its models to anyone
      c=$(code GET "$URL/$p"); check_code "$c" || { case $c in 401|403) MSG="the server did not accept the key";; esac; return 1; }
      add ai "Create apps";;
    bluesky)   # an app password (bsky.app > Settings > App passwords), checked by signing in once
      body=$(printf '{"identifier":"%s","password":"%s"}' "$(printf %s "${USER#@}" | sed 's/[\\"]/\\&/g')" "$(printf %s "$PASS" | sed 's/[\\"]/\\&/g')")
      c=$(printf %s "$body" | ( umask 077; curl -sS -m 30 -A "$UA" -o /tmp/accounts-body -w '%{http_code}' -H 'Content-Type: application/json' --data-binary @- "$URL/xrpc/com.atproto.server.createSession" 2>/dev/null ))
      case $c in 400) c=401;; 429) MSG="too many sign-ins, please try later"; return 1;; esac
      check_code "$c" || { [ "$c" = 401 ] && MSG="Bluesky did not accept the handle or app password"; return 1; }
      add bluesky "Bluesky";;
    wallabag)   # the API client (Wallabag > API clients management): its id is BUCKET, its secret REGION; then the user and password
      BUCKET=$(nv BUCKET); REGION=$(nv REGION)
      [ -n "$BUCKET" ] && [ -n "$REGION" ] || { MSG="the client id and client secret are missing (Wallabag > API clients management)"; return 1; }
      [ -n "$PASS" ] || { MSG="the password is missing"; return 1; }
      FORM=/tmp/accounts-form.$$
      ( umask 077; printf 'grant_type=password&client_id=%s&client_secret=%s&username=%s&password=%s' "$(urlenc "$BUCKET")" "$(urlenc "$REGION")" "$(urlenc "$USER")" "$(urlenc "$PASS")" > "$FORM" )
      c=$(curl -sS -m 30 -A "$UA" -o /tmp/accounts-body -w '%{http_code}' --data-binary "@$FORM" "$URL/oauth/v2/token" 2>/dev/null); rm -f "$FORM"
      case $c in 000) MSG="no answer from the server (is Wi-Fi on, is the address right?)"; return 1;; 400|401) MSG="Wallabag did not accept the client or the user and password"; return 1;; 2*) ;; *) MSG="the server answered HTTP $c: is this a Wallabag address?"; return 1;; esac
      grep -q access_token /tmp/accounts-body || { MSG="this does not look like a Wallabag address"; return 1; }
      add readlater "Read later"
      EXTRA="
ACC_BUCKET=$(acc_q "$BUCKET")
ACC_REGION=$(acc_q "$REGION")";;
    *) MSG="unknown service"; return 1;;
  esac
  if [ -n "$STORE" ]; then   # a Kaivou library: it is for reading later, wherever it lies
    KIND=kaivou; : > "$D/found"; OFFERS=""; add readlater "Read later"
    EXTRA="$EXTRA
ACC_STORE=$STORE"
  fi
  [ -n "$OFFERS" ] || { MSG="signed in, but nothing found that this app can use"; return 1; }
  return 0
}
add() { OFFERS="$OFFERS $1"; printf '%s|%s\n' "$1" "$2" >> "$D/found"; }

save_new() {   # save <id>: "new" + "uses"
  id=$(acc_id "$1"); [ -n "$id" ] || id=$(acc_id "$(nv NAME)")
  [ -n "$id" ] || { MSG="the account needs a name"; return 1; }
  uses=$(tr '\n' ' ' < "$D/uses" 2>/dev/null | sed 's/  */ /g; s/^ //; s/ $//')
  # the extra lines of a probe (ACC_*) are kept in "extra"
  set -- ; while IFS= read -r l; do [ -n "$l" ] && set -- "$@" "$l"; done < "$D/extra" 2>/dev/null
  KIND=$(nv KIND); case $KIND in nextcloud|caldav|webdav|s3|wallabag|kaivou|ai|bluesky|xmpp|matrix) ;; *) MSG="unknown service"; return 1;; esac
  url=$(nv URL); secret=$(nvpass)
  if [ "$KIND" = kaivou ] && [ "$(nv STORE)" = cloud ]; then
    url=$KAIVOU_API; secret=$(cat "$D/token" 2>/dev/null)
    [ -n "$secret" ] || { MSG="not signed in: press Check again"; return 1; }
  fi
  acc_save "$id" "$(nv NAME)" "$KIND" "$url" "$(nv USER)" "$secret" "$uses" "$@" || { MSG="could not write the account"; return 1; }
  # what this account offers is kept, for the detail screen
  printf 'ACC_OFFERS=%s\n' "$(acc_q "$(cat "$D/offers" 2>/dev/null)")" >> "$ACC_DIR/$id.conf"
  return 0
}

handle() {
  line=$1; cmd=${line%% *}; arg=${line#* }; [ "$arg" = "$line" ] && arg=""
  MSG=""; NOTE=""
  status busy
  acc_migrate 2>/dev/null
  case $cmd in
    list) ;;
    code)
      if send_code; then echo ok > "$D/status"; log "code sent"; else echo "error: $MSG" > "$D/status"; log "no code: $MSG"; fi
      cleanup; return;;
    probe)
      if probe; then
        echo "$OFFERS" | sed 's/^ //' > "$D/offers"; printf '%s\n' "$EXTRA" | sed '/^$/d' > "$D/extra"
        { echo ok; [ -n "$NOTE" ] && echo "$NOTE"; } > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; log "probe ok ($KIND)"; cleanup; return
      else echo "error: $MSG" > "$D/status"; log "probe failed ($KIND): $MSG"; cleanup; return; fi;;
    save) if save_new "$arg"; then log "saved $arg"; else echo "error: $MSG" > "$D/status"; fi;;
    uses) acc_set_uses "$arg" "$(tr '\n' ' ' < "$D/uses" | sed 's/  */ /g; s/^ //; s/ $//')" || MSG="no such account";;
    show)
      f="$ACC_DIR/$(acc_id "$arg").conf"
      if [ -f "$f" ]; then ( SYNC_NAME= SYNC_KIND= SYNC_URL= SYNC_USER= SYNC_USES= ACC_OFFERS= ACC_STORE=; . "$f" 2>/dev/null; echo "$SYNC_NAME|$SYNC_KIND|$SYNC_URL|$SYNC_USER|$SYNC_USES|$ACC_OFFERS|$ACC_STORE" ) > "$D/detail"; else : > "$D/detail"; fi;;
    remove) acc_remove "$arg" && { log "removed $arg"; rm -f "$ACC_DIR/kaivo.key" "$ACC_DIR/kaivo.state"; };;   # the Kaivou key is as strong as the passphrase: it goes with the account
  esac
  acc_list > "$D/list.tmp" && mv "$D/list.tmp" "$D/list"
  if [ -n "$MSG" ]; then echo "error: $MSG" > "$D/status"; else status ok; fi
  cleanup
}

mkdir -p "$D"
acc_migrate 2>/dev/null
acc_list > "$D/list" 2>/dev/null
log "accounts started"
while :; do
  if [ -f "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while IFS= read -r l; do [ -n "$l" ] && handle "$l"; done < "$D/request.run"
    rm -f "$D/request.run"
  fi
  # the app was closed: the typed password must not stay in a file
  [ -f "$D/active" ] || rm -f "$D/new" "$D/uses" "$D/extra" "$D/found" "$D/offers" "$D/detail" "$D/otp" "$D/token"
  pause 1
done
