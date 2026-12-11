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

do_sync() {
  if [ ! -f "$CONF" ]; then status "error: create /mnt/us/nextcloud.conf"; return; fi
  . "$CONF"
  if ! command -v curl >/dev/null 2>&1; then status "error: curl not found on this Kindle"; return; fi
  NC_URL=${NC_URL%/}
  BASEURL="$NC_URL/remote.php/dav/calendars/$NC_USER"
  echo "${NC_DEFAULT_CAL:-personal}" > "$DIR/defaultcal"

  # 1. push
  up=0; fail=0
  for f in "$DIR"/out/*.ics; do
    [ -e "$f" ] || continue
    n=$(basename "$f" .ics); cal=${n%%__*}; uid=${n#*__}
    code=$(dav PUT "$BASEURL/$cal/$uid.ics" -H 'Content-Type: text/calendar; charset=utf-8' --data-binary "@$f" -o /dev/null -w '%{http_code}')
    case $code in 2*) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "PUT $cal/$uid: HTTP $code";; esac
  done
  for f in "$DIR"/out/*.del; do
    [ -e "$f" ] || continue
    n=$(basename "$f" .del); cal=${n%%__*}; uid=${n#*__}
    code=$(dav DELETE "$BASEURL/$cal/$uid.ics" -o /dev/null -w '%{http_code}')
    case $code in 2*|404) rm -f "$f";; *) fail=$((fail+1)); log "DELETE $cal/$uid: HTTP $code";; esac
  done

  # 2. which calendars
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
    out="$DIR/in/$cal.xml"
    dav REPORT "$BASEURL/$cal/" -H 'Depth: 1' -H 'Content-Type: application/xml; charset=utf-8' --data \
"<c:calendar-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"><d:prop><d:getetag/><c:calendar-data><c:expand start=\"$from\" end=\"$to\"/></c:calendar-data></d:prop><c:filter><c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VEVENT\"><c:time-range start=\"$from\" end=\"$to\"/></c:comp-filter></c:comp-filter></c:filter></c:calendar-query>" \
      -o "$out.tmp" && mv "$out.tmp" "$out" && got=$((got+1))
  done

  t=$(date '+%H:%M')
  if [ "$fail" -gt 0 ]; then status "error at $t: $fail changes not sent (see ncsync.log)"
  else status "ok $t: $got calendars, $up sent"; fi
}

log "ncsync started"
while :; do
  if [ -f "$DIR/request" ]; then
    rm -f "$DIR/request"
    do_sync
    touch "$DIR/done"
  fi
  sleep 2
done
