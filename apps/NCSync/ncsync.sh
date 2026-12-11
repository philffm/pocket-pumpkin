#!/bin/sh
# ncsync.sh: network side of the Nextcloud app for PumpkinOS on Kindle.
# Started in the background by run.sh. Waits for the Palm app to drop a "request" file, then:
#   1. uploads out/*.ics (PUT) and sends out/*.del (DELETE) to Nextcloud CalDAV,
#   2. downloads every calendar's events from 30 days ago to 180 days ahead, repeating events expanded,
#      into in/<calendar>.xml,
#   3. writes "status" and "done".
# Settings: /mnt/us/nextcloud.conf (shell syntax, outside the pumpkin folder so updates keep it):
#   NC_URL=https://cloud.example.com     NC_USER=yourname     NC_PASS=app-password-from-nextcloud
#   NC_DEFAULT_CAL=personal              (optional: calendar for events created on the Kindle)
#   NC_CALENDARS="personal work"         (optional: only these calendars; default all)
#   NC_DEFAULT_AB=contacts               (optional: address book for contacts created on the Kindle)
#   NC_ADDRESSBOOKS="contacts"           (optional: only these address books; default all)

cd "$(dirname "$0")"
CONF=/mnt/us/nextcloud.conf
DIR=./vfs/app_card/PALM/Nextcloud
mkdir -p "$DIR/in" "$DIR/out"

log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./ncsync.log; }

status() { echo "$*" > "$DIR/status"; log "$*"; }

dav() {  # dav METHOD URL [curl args...]
  m=$1; u=$2; shift 2
  curl -sS -m 60 -k -u "$NC_USER:$NC_PASS" -X "$m" "$u" "$@"
}

progress() { echo "$1" > "$DIR/progress"; }

do_sync() {
  if [ ! -f "$CONF" ]; then status "error: create /mnt/us/nextcloud.conf"; return; fi
  . "$CONF"
  if ! command -v curl >/dev/null 2>&1; then status "error: curl not found on this Kindle"; return; fi
  NC_URL=${NC_URL%/}
  BASEURL="$NC_URL/remote.php/dav/calendars/$NC_USER"
  ABURL="$NC_URL/remote.php/dav/addressbooks/users/$NC_USER"
  echo "${NC_DEFAULT_CAL:-personal}" > "$DIR/defaultcal"
  echo "${NC_DEFAULT_AB:-contacts}" > "$DIR/defaultab"

  # 1. push
  total=$(ls "$DIR"/out 2>/dev/null | wc -l); done_n=0
  progress "sending $total changes"
  up=0; fail=0
  for f in "$DIR"/out/*.ics; do
    [ -e "$f" ] || continue
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .ics); cal=${n%%__*}; uid=${n#*__}
    code=$(dav PUT "$BASEURL/$cal/$uid.ics" -H 'Content-Type: text/calendar; charset=utf-8' --data-binary "@$f" -o /dev/null -w '%{http_code}')
    case $code in 2*) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "PUT $cal/$uid: HTTP $code";; esac
  done
  for f in "$DIR"/out/*.del; do
    [ -e "$f" ] || continue
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .del); cal=${n%%__*}; uid=${n#*__}
    code=$(dav DELETE "$BASEURL/$cal/$uid.ics" -o /dev/null -w '%{http_code}')
    case $code in 2*|404) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "DELETE $cal/$uid: HTTP $code";; esac
  done

  for f in "$DIR"/out/*.vcf; do
    [ -e "$f" ] || continue
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .vcf); book=${n%%__*}; uid=${n#*__}
    code=$(dav PUT "$ABURL/$book/$uid.vcf" -H 'Content-Type: text/vcard; charset=utf-8' --data-binary "@$f" -o /dev/null -w '%{http_code}')
    case $code in 2*) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "PUT contact $book/$uid: HTTP $code";; esac
  done
  for f in "$DIR"/out/*.vdel; do
    [ -e "$f" ] || continue
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .vdel); book=${n%%__*}; uid=${n#*__}
    code=$(dav DELETE "$ABURL/$book/$uid.vcf" -o /dev/null -w '%{http_code}')
    case $code in 2*|404) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "DELETE contact $book/$uid: HTTP $code";; esac
  done

  # 2. which calendars
  progress "finding calendars"
  if [ -n "$NC_CALENDARS" ]; then
    cals=$NC_CALENDARS
  else
    list=$(dav PROPFIND "$BASEURL/" -H 'Depth: 1' -H 'Content-Type: application/xml' \
      --data '<d:propfind xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav"><d:prop><d:resourcetype/><c:supported-calendar-component-set/></d:prop></d:propfind>')
    if [ -z "$list" ]; then status "error: no answer from $NC_URL"; return; fi
    case $list in *NotAuthenticated*|*'<s:exception>'*) status "error: Nextcloud refused the user or app password"; return;; esac
    # keep responses that are calendars holding VEVENTs
    cals=$(echo "$list" | tr -d '\r\n' | sed 's#</d:response>#\n#g' | grep 'calendar' | grep 'VEVENT' \
      | sed -n 's#.*<d:href>[^<]*/calendars/[^/]*/\([^/<]*\)/</d:href>.*#\1#p' | grep -v '^inbox$\|^outbox$\|^trashbin$')
  fi

  # 3. pull (times come back in UTC because of <c:expand>)
  now=$(date +%s)
  from=$(date -u -d "@$((now - 30*86400))" +%Y%m%dT000000Z 2>/dev/null)
  to=$(date -u -d "@$((now + 180*86400))" +%Y%m%dT000000Z 2>/dev/null)
  if [ -z "$from" ] || [ -z "$to" ]; then   # date without -d @: use this year and next
    y=$(date -u +%Y); from="${y}0101T000000Z"; to="$((y+1))1231T000000Z"
  fi
  got=0
  for cal in $cals; do
    progress "downloading calendar $cal"
    out="$DIR/in/$cal.xml"
    code=$(dav REPORT "$BASEURL/$cal/" -H 'Depth: 1' -H 'Content-Type: application/xml; charset=utf-8' --data \
"<c:calendar-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"><d:prop><d:getetag/><c:calendar-data><c:expand start=\"$from\" end=\"$to\"/></c:calendar-data></d:prop><c:filter><c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VEVENT\"><c:time-range start=\"$from\" end=\"$to\"/></c:comp-filter></c:comp-filter></c:filter></c:calendar-query>" \
      -o "$out.tmp" -w '%{http_code}')
    case $code in
      207|200) mv "$out.tmp" "$out"; got=$((got+1));;
      *) log "download of calendar $cal failed: HTTP $code"; rm -f "$out.tmp"; fail=$((fail+1));;
    esac
  done

  # 4. contacts: whole address books (Nextcloud's ?export gives one .vcf)
  progress "finding address books"
  if [ -n "$NC_ADDRESSBOOKS" ]; then
    books=$NC_ADDRESSBOOKS
  else
    books=$(dav PROPFIND "$ABURL/" -H 'Depth: 1' -H 'Content-Type: application/xml' \
      --data '<d:propfind xmlns:d="DAV:"><d:prop><d:resourcetype/></d:prop></d:propfind>' \
      | tr -d '\r\n' | sed 's#</d:response>#\n#g' | grep 'addressbook' \
      | sed -n 's#.*<d:href>[^<]*/addressbooks/users/[^/]*/\([^/<]*\)/</d:href>.*#\1#p' | grep -v '^z-')
  fi
  for book in $books; do
    progress "downloading address book $book"
    out="$DIR/in/ab_$book.vcf"
    code=$(dav GET "$ABURL/$book/?export" -o "$out.tmp" -w '%{http_code}')
    case $code in
      2*) mv "$out.tmp" "$out"; got=$((got+1));;
      *) log "export of address book $book failed: HTTP $code"; rm -f "$out.tmp"; fail=$((fail+1));;
    esac
  done

  t=$(date '+%H:%M')
  rm -f "$DIR/progress"
  if [ "$fail" -gt 0 ]; then status "error at $t: $fail steps failed (see ncsync.log)"
  else status "ok $t: $got collections, $up sent"; fi
}

# ---- setup: Nextcloud Login Flow v2. The Palm app shows the login link as a QR code; the phone approves;
# Nextcloud returns an app password, which is written to $CONF.
json() {  # json KEY < text : first string value of KEY, with \/ unescaped
  sed -n "s/.*\"$1\" *: *\"\([^\"]*\)\".*/\1/p" | head -1 | sed 's#\\/#/#g'
}

do_login() {
  url=$1
  case $url in http://*|https://*) ;; *) url="https://$url";; esac
  url=${url%/}
  rm -f "$DIR/loginurl" "$DIR/login_result" "$DIR/cancel"
  if ! command -v curl >/dev/null 2>&1; then status "error: curl not found on this Kindle"; touch "$DIR/done"; return; fi
  resp=$(curl -sS -m 30 -k -X POST -A "Kindle Palm OS" "$url/index.php/login/v2")
  token=$(echo "$resp" | json token)
  endpoint=$(echo "$resp" | json endpoint)
  login=$(echo "$resp" | json login)
  if [ -z "$token" ] || [ -z "$login" ]; then
    status "error: $url did not answer as a Nextcloud server"
    touch "$DIR/done"; return
  fi
  echo "$login" > "$DIR/loginurl"
  touch "$DIR/done"
  log "login flow started for $url"
  i=0
  while [ $i -lt 400 ]; do   # about 20 minutes
    [ -f "$DIR/cancel" ] && { rm -f "$DIR/cancel" "$DIR/loginurl"; log "login cancelled"; return; }
    sleep 3; i=$((i+1))
    r=$(curl -sS -m 20 -k -X POST "$endpoint" --data-urlencode "token=$token")
    pass=$(echo "$r" | json appPassword)
    if [ -n "$pass" ]; then
      server=$(echo "$r" | json server); user=$(echo "$r" | json loginName)
      old_cal=personal; old_list=
      if [ -f "$CONF" ]; then . "$CONF"; old_cal=${NC_DEFAULT_CAL:-personal}; old_list=$NC_CALENDARS; fi
      umask 077
      printf 'NC_URL=%s\nNC_USER=%s\nNC_PASS=%s\nNC_DEFAULT_CAL=%s\nNC_CALENDARS="%s"\n' "$server" "$user" "$pass" "$old_cal" "$old_list" > "$CONF"
      echo "$user @ ${server#*://}" > "$DIR/account"; echo "$server" > "$DIR/server"
      echo "Connected as $user." > "$DIR/login_result"
      status "ok setup: connected as $user"
      rm -f "$DIR/loginurl"
      return
    fi
  done
  status "error: sign-in not approved within 20 minutes"
  rm -f "$DIR/loginurl"
}

[ -f "$CONF" ] && { . "$CONF"; [ -n "$NC_USER" ] && echo "$NC_USER @ ${NC_URL#*://}" > "$DIR/account"; }
log "ncsync started"
while :; do
  if [ -f "$DIR/request" ]; then
    req=$(cat "$DIR/request"); rm -f "$DIR/request"
    case $req in
      login\ *) do_login "${req#login }";;   # do_login signals "done" itself, before waiting for approval
      *) do_sync; touch "$DIR/done";;
    esac
  fi
  sleep 2
done
