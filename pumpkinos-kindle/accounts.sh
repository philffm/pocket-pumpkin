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

# curl without the password on the command line: a config file in /tmp, mode 600, removed after
CC=/tmp/accounts-curl.$$
authfile() { ( umask 077; printf 'user = "%s:%s"\n' "$(printf %s "$1" | sed 's/[\\"]/\\&/g')" "$(printf %s "$2" | sed 's/[\\"]/\\&/g')" > "$CC" ); }
cleanup() { rm -f "$CC"; }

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

probe() {
  KIND=$(nv KIND); URL=$(nv URL); URL=${URL%/}; USER=$(nv USER); PASS=$(nv PASS)
  : > "$D/found"; OFFERS=""; EXTRA=""
  case $URL in http://*|https://*) ;; "") MSG="the server address is missing"; return 1;; *) URL="https://$URL";; esac
  [ -n "$USER" ] || [ "$KIND" = webdav ] || { MSG="the user name is missing"; [ "$KIND" = ai ] && MSG="the model name is missing"; return 1; }
  authfile "$USER" "$PASS"
  case $KIND in
    nextcloud)
      c=$(code PROPFIND "$URL/remote.php/dav/files/$USER/" -H 'Depth: 0' -H 'Content-Type: application/xml' --data "$PF"); check_code "$c" || { [ "$c" = 404 ] && MSG="this does not look like a Nextcloud server"; return 1; }
      add files "Files (sketches, expenses)"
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
    wallabag|kaivou)
      add readlater "Read later"; NOTE="not checked yet: this service is saved, and used when its part is ready";;
    *) MSG="unknown service"; return 1;;
  esac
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
  KIND=$(nv KIND); case $KIND in nextcloud|caldav|webdav|s3|wallabag|kaivou|ai) ;; *) MSG="unknown service"; return 1;; esac
  acc_save "$id" "$(nv NAME)" "$KIND" "$(nv URL)" "$(nv USER)" "$(nv PASS)" "$uses" "$@" || { MSG="could not write the account"; return 1; }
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
    probe)
      if probe; then
        echo "$OFFERS" | sed 's/^ //' > "$D/offers"; printf '%s\n' "$EXTRA" | sed '/^$/d' > "$D/extra"
        { echo ok; [ -n "$NOTE" ] && echo "$NOTE"; } > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; log "probe ok ($KIND)"; cleanup; return
      else echo "error: $MSG" > "$D/status"; log "probe failed ($KIND): $MSG"; cleanup; return; fi;;
    save) if save_new "$arg"; then log "saved $arg"; else echo "error: $MSG" > "$D/status"; fi;;
    uses) acc_set_uses "$arg" "$(tr '\n' ' ' < "$D/uses" | sed 's/  */ /g; s/^ //; s/ $//')" || MSG="no such account";;
    show)
      f="$ACC_DIR/$(acc_id "$arg").conf"
      if [ -f "$f" ]; then ( SYNC_NAME= SYNC_KIND= SYNC_URL= SYNC_USER= SYNC_USES= ACC_OFFERS=; . "$f" 2>/dev/null; echo "$SYNC_NAME|$SYNC_KIND|$SYNC_URL|$SYNC_USER|$SYNC_USES|$ACC_OFFERS" ) > "$D/detail"; else : > "$D/detail"; fi;;
    remove) acc_remove "$arg" && log "removed $arg";;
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
  [ -f "$D/active" ] || rm -f "$D/new" "$D/uses" "$D/extra" "$D/found" "$D/offers" "$D/detail"
  pause 1
done
