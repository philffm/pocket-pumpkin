#!/bin/sh
# ncsync.sh: network side of the Nextcloud app for PumpkinOS on Kindle.
# Started in the background by run.sh. A "push" file (dropped by the Nextcloud app when Home finds Date Book or
# Address Book changed) only does step 1. Waits for the Palm app to drop a "request" file, then:
#   1. uploads out/*.ics (PUT) and sends out/*.del (DELETE) to Nextcloud CalDAV,
#   2. downloads every calendar's events from 30 days ago to 180 days ahead, repeating events expanded,
#      into in/<calendar>.xml,
#   3. writes "status" and "done".
# Unchanged collections are not downloaded again: calendars and address books by their CTag, Notes and Deck by
# ETag (If-None-Match, HTTP 304). What was last downloaded is kept in state/. The Palm app only imports files
# that are in in/, so an unchanged collection costs one small request and no import. Once a day everything is
# downloaded anyway (the calendar window moves on; a missed change can't stay forever).
# Settings: /mnt/us/sync.conf (shell syntax, outside the pumpkin folder so updates keep it; syncconf.sh says how an older
# nextcloud.conf is taken over):
#   SYNC_KIND=nextcloud
#   SYNC_URL=https://cloud.example.com   SYNC_USER=yourname   SYNC_PASS=app-password-from-nextcloud
#   NC_DEFAULT_CAL=personal              (optional: calendar for events created on the Kindle)
#   NC_CALENDARS="personal work"         (optional: only these calendars; default all)
#   NC_DEFAULT_AB=contacts               (optional: address book for contacts created on the Kindle)
#   NC_ADDRESSBOOKS="contacts"           (optional: only these address books; default all)
#   NC_NOTES=0 / NC_DECK=0                (optional: leave out Nextcloud Notes / Deck)
#   NC_FILES=0                            (optional: don't copy sketches and expenses to Nextcloud Files)
#   The Nextcloud app's "What to sync" (PALM/Nextcloud/settings) can turn off NC_CAL, NC_CONTACTS, NC_NOTES, NC_DECK, NC_FILES.
# Notes and Deck changes made on the Kindle arrive as out/*.api: first line "METHOD /path", then a JSON body.
# They are sent in name order; the answer to a POST is kept as in/r_<name>.json (the new item's id).

cd "$(dirname "$0")"
. ./syncconf.sh
# The account used here: the one that has calendar, else contacts, notes, deck or files (one account for all of them, for now).
pick_conf() { for _u in calendar contacts notes deck files; do _c=$(acc_for $_u) && [ -n "$_c" ] && { echo "$_c"; return; }; done; echo "$ACC_DIR/none.conf"; }
CONF=$(pick_conf)   # looked up again at every sync: accounts come and go
loadconf() { ACC_CAL_URL= ACC_CARD_URL=; . "$CONF"; sync_map; }
DIR=./vfs/app_card/PALM/Nextcloud
mkdir -p "$DIR/in" "$DIR/out"

log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./ncsync.log; }

status() { echo "$*" > "$DIR/status"; log "$*"; }

dav() {  # dav METHOD URL [curl args...]
  m=$1; u=$2; shift 2
  curl -sS -m 60 -k -u "$NC_USER:$NC_PASS" -X "$m" "$u" "$@"
}

progress() { echo "$1" > "$DIR/progress"; }
mostly() { [ $fail -le $1 ]; }   # mostly GOOD: no more steps failed than worked (a server hiccup is no "error")

# ---- what was downloaded last time (state/<key> = "<ctag or etag>")
ST="$DIR/state"
state_init() {   # a new day, or another account: forget everything, so this sync downloads all
  mkdir -p "$ST"
  id="$(date +%Y%m%d) $NC_URL $NC_USER"
  [ "$(cat "$ST/.id" 2>/dev/null)" = "$id" ] || { rm -f "$ST"/*; echo "$id" > "$ST/.id"; }
}
unchanged() {   # unchanged KEY TAG FILE: same tag as last download, and the file is (or was) imported
  [ -n "$2" ] && [ "$(cat "$ST/$1" 2>/dev/null)" = "$2" ] && { [ -f "$DIR/in/o_$3" ] || [ -f "$DIR/in/$3" ]; }
}
remember() { [ -n "$2" ] && echo "$2" > "$ST/$1" || rm -f "$ST/$1"; }
tags() {   # one <d:response> per line on stdin -> "name ctag" per collection (ctag may be empty)
  while read -r r || [ -n "$r" ]; do
    name=$(echo "$r" | sed -n 's#.*<d:href>[^<]*/\([^/<]*\)/</d:href>.*#\1#p')
    tag=$(echo "$r" | sed -n 's#.*<[A-Za-z0-9]*:getctag>\([^<]*\)</.*#\1#p')
    [ -n "$name" ] && echo "$name $tag"
  done
}
etag() { grep -i '^etag:' "$1" 2>/dev/null | head -1 | sed 's/^[^:]*: *//' | tr -d '\r'; }

# gzip when this curl can unpack it: a notes or Deck answer shrinks to a fraction on the Kindle's slow Wi-Fi
ZIP=""; curl -V 2>/dev/null | grep -qi 'libz' && ZIP=--compressed

api() {  # api METHOD /path [curl args...]: Nextcloud app APIs (Notes, Deck), JSON; prints the HTTP code
  # API_TIMEOUT: seconds for the whole answer (default 60). curl's own error goes to the log (HTTP 000 = no answer).
  m=$1; u=$2; shift 2
  curl -sS -m "${API_TIMEOUT:-60}" -k $ZIP -u "$NC_USER:$NC_PASS" -X "$m" "$NC_URL$u" -H 'OCS-APIRequest: true' \
    -H 'Accept: application/json' -H 'Content-Type: application/json' -w '%{http_code}' "$@" 2>"$DIR/curl.err"
  [ -s "$DIR/curl.err" ] && log "$m $u: $(head -c 200 "$DIR/curl.err" | tr '\n' ' ')"
  rm -f "$DIR/curl.err"
}

board_ids() {  # ids of the boards in GET /boards that are neither archived nor deleted (top-level keys only)
  tr -d '\n\r' | awk '{
    s = $0; n = length(s); d = 0; q = 0; key = ""; want = 0; id = ""; arch = 0; del = 0
    for (i = 1; i <= n; i++) {
      c = substr(s, i, 1)
      if (q) { if (c == "\\") { i++; continue } if (c == "\"") { q = 0; if (d == 2 && !want) key = tok; tok = "" } else tok = tok c; continue }
      if (c == "\"") { q = 1; tok = ""; continue }
      if (c == "{" || c == "[") { d++; if (d == 2) { id = ""; arch = 0; del = 0 } key = ""; continue }
      if (c == "}" || c == "]") {
        if (d == 2 && want) { want = 0; if (key == "id") id = v; if (key == "archived" && v == "true") arch = 1; if (key == "deletedAt" && v != "0" && v != "") del = 1 }
        if (d == 2 && id != "" && !arch && !del) print id; d--; continue }
      if (d == 2 && c == ":") { want = 1; v = ""; continue }
      if (d == 2 && want && (c == "," )) { want = 0; if (key == "id") id = v; if (key == "archived" && v == "true") arch = 1; if (key == "deletedAt" && v != "0" && v != "") del = 1; key = ""; continue }
      if (d == 2 && want && c != " ") v = v c
    }
  }'
}

# What to sync (the Nextcloud app writes $DIR/settings: NC_CAL=1, NC_CONTACTS=1, NC_NOTES=1, NC_DECK=1,
# NC_FILES=1, each 0 or 1). Read after nextcloud.conf, so the app's choice wins. Only 0/1 values are taken.
read_settings() {
  [ -f "$DIR/settings" ] || return 0
  for k in NC_CAL NC_CONTACTS NC_NOTES NC_DECK NC_FILES; do
    v=$(sed -n "s/^$k=\([01]\)\$/\1/p" "$DIR/settings" | tail -1)
    [ -n "$v" ] && eval "$k=$v"
  done
  return 0
}

# Note Pad sketches (SVG), the Expense list (CSV) and the Family calendars (one .ics per person) to Nextcloud Files: the new or changed ones.
# Called by every sync, and on its own every 30 seconds when there is something new (see the loop below).
push_files() {
  [ "${NC_FILES:-1}" != 0 ] || return 0
  for spec in "Sketches:Palm Sketches:svg" "Expense:Palm Expense:csv" "Family:Palm Family:ics log"; do
    src=./vfs/app_card/PALM/${spec%%:*}; rest=${spec#*:}; folder=${rest%:*}; ext=${rest#*:}
    [ -d "$src" ] || continue
    mark="$src/.uploaded"; made=0; bad=0
    for f in $(for e in $ext; do ls "$src"/*.$e 2>/dev/null; done); do
      [ -e "$f" ] || continue
      [ -e "$mark" ] && [ ! "$f" -nt "$mark" ] && continue
      enc=$(echo "$folder" | sed 's/ /%20/g')
      if [ $made = 0 ]; then dav MKCOL "$NC_URL/remote.php/dav/files/$NC_USER/$enc" -o /dev/null; made=1; fi
      code=$(dav PUT "$NC_URL/remote.php/dav/files/$NC_USER/$enc/$(basename "$f")" --data-binary "@$f" -o /dev/null -w '%{http_code}')
      case $code in 2*) up=$((up+1)); log "uploaded $(basename "$f")";; *) bad=1; fail=$((fail+1)); log "upload of $f failed: HTTP $code";; esac
    done
    [ $made = 1 ] && [ $bad = 0 ] && touch "$mark"
  done
  return 0
}

# Family on several Kindles: the other Kindles' op logs (Palm Family/ops-<id>.log) put together as PALM/Family/remote.txt, which the
# Family app merges (see apps/Family/famsync.h). Our own log (named in PALM/Family/dev) is not fetched. remote.txt is only replaced when it changed.
pull_family() {
  [ "${NC_FILES:-1}" != 0 ] || return 0
  d=./vfs/app_card/PALM/Family
  me=$(cat "$d/dev" 2>/dev/null); [ -n "$me" ] || return 0
  base="$NC_URL/remote.php/dav/files/$NC_USER/Palm%20Family"
  names=$(dav PROPFIND "$base/" -H "Depth: 1" 2>/dev/null | grep -o 'ops-[0-9a-f]*\.log' | sort -u)
  [ -n "$names" ] || return 0
  : > "$d/remote.new"
  for n in $names; do
    [ "$n" = "ops-$me.log" ] && continue
    dav GET "$base/$n" -f -o "$d/.got" 2>/dev/null || { log "download of $n failed"; fail=$((fail+1)); rm -f "$d/remote.new" "$d/.got"; return 0; }
    cat "$d/.got" >> "$d/remote.new"; rm -f "$d/.got"
  done
  cmp -s "$d/remote.new" "$d/remote.txt" 2>/dev/null && rm -f "$d/remote.new" || { mv "$d/remote.new" "$d/remote.txt"; log "Family: other Kindles' changes received"; }
  return 0
}

# files changed since the last upload? (cheap: no network)
files_pending() {
  for d in ./vfs/app_card/PALM/Sketches ./vfs/app_card/PALM/Expense ./vfs/app_card/PALM/Family; do
    [ -d "$d" ] || continue
    if [ ! -e "$d/.uploaded" ]; then [ -n "$(ls "$d" 2>/dev/null | grep -E '\.(svg|csv|ics|log)$' | head -1)" ] && return 0
    elif [ -n "$(find "$d" -newer "$d/.uploaded" -type f \( -name '*.svg' -o -name '*.csv' -o -name '*.ics' -o -name '*.log' \) 2>/dev/null | head -1)" ]; then return 0; fi
  done
  return 1
}

failures() {   # what didn't work in this sync, in plain words, for the Nextcloud app (PALM/Nextcloud/failed)
  rm -f "$DIR/failed"   # only a full sync replaces the list, like the status
  [ "$fail" -gt 0 ] || return 0
  tail -n +$((logged + 1)) ./ncsync.log | cut -c21- | sed -n \
    -e 's/^export of address book \(.*\) failed: HTTP \([0-9]*\).*/Address book \1: error \2/p' \
    -e 's/^download of calendar \(.*\) failed: HTTP \([0-9]*\).*/Calendar \1: error \2/p' \
    -e 's/^download of notes failed: HTTP 504.*/Notes: too many for one download/p' \
    -e 's/^download of notes failed: HTTP \([0-9]*\).*/Notes: error \1/p' \
    -e 's/^download of Deck.*failed: HTTP \([0-9]*\).*/Deck: error \1/p' \
    -e 's/^upload of .* failed: HTTP \([0-9]*\).*/A file upload: error \1/p' \
    -e 's/^\(PUT\|DELETE\|POST\) .*: HTTP \([0-9]*\).*/A change made here: error \2/p' | head -n 3 > "$DIR/failed"
}

do_sync() {
  CONF=$(pick_conf)
  if [ ! -f "$CONF" ]; then status "error: no account for the calendar, contacts or files yet"; return; fi
  logged=$(wc -l < ./ncsync.log 2>/dev/null || echo 0)
  loadconf
  read_settings
  if ! command -v curl >/dev/null 2>&1; then status "error: curl not found on this Kindle"; return; fi
  NC_URL=${NC_URL%/}
  # Nextcloud has its fixed paths; another CalDAV/CardDAV server's were found when the account was added (ACC_CAL_URL, ACC_CARD_URL)
  BASEURL=${ACC_CAL_URL:-$NC_URL/remote.php/dav/calendars/$NC_USER}; BASEURL=${BASEURL%/}
  ABURL=${ACC_CARD_URL:-$NC_URL/remote.php/dav/addressbooks/users/$NC_USER}; ABURL=${ABURL%/}
  echo "${NC_DEFAULT_CAL:-personal}" > "$DIR/defaultcal"
  echo "${NC_DEFAULT_AB:-contacts}" > "$DIR/defaultab"

  # 1. push
  total=$(ls "$DIR"/out 2>/dev/null | wc -l); done_n=0
  progress "sending $total changes"
  up=0; fail=0
  for f in "$DIR"/out/*.ics; do
    [ -e "$f" ] || continue
    [ "${NC_CAL:-1}" = 0 ] && continue   # calendar sync off: changes wait
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .ics); cal=${n%%__*}; uid=${n#*__}
    code=$(dav PUT "$BASEURL/$cal/$uid.ics" -H 'Content-Type: text/calendar; charset=utf-8' --data-binary "@$f" -o /dev/null -w '%{http_code}')
    case $code in 2*) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "PUT $cal/$uid: HTTP $code";; esac
  done
  for f in "$DIR"/out/*.del; do
    [ -e "$f" ] || continue
    [ "${NC_CAL:-1}" = 0 ] && continue
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .del); cal=${n%%__*}; uid=${n#*__}
    code=$(dav DELETE "$BASEURL/$cal/$uid.ics" -o /dev/null -w '%{http_code}')
    case $code in 2*|404) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "DELETE $cal/$uid: HTTP $code";; esac
  done

  for f in "$DIR"/out/*.vcf; do
    [ -e "$f" ] || continue
    [ "${NC_CONTACTS:-1}" = 0 ] && continue
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .vcf); book=${n%%__*}; uid=${n#*__}
    code=$(dav PUT "$ABURL/$book/$uid.vcf" -H 'Content-Type: text/vcard; charset=utf-8' --data-binary "@$f" -o /dev/null -w '%{http_code}')
    case $code in 2*) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "PUT contact $book/$uid: HTTP $code";; esac
  done
  for f in "$DIR"/out/*.vdel; do
    [ -e "$f" ] || continue
    [ "${NC_CONTACTS:-1}" = 0 ] && continue
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .vdel); book=${n%%__*}; uid=${n#*__}
    code=$(dav DELETE "$ABURL/$book/$uid.vcf" -o /dev/null -w '%{http_code}')
    case $code in 2*|404) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "DELETE contact $book/$uid: HTTP $code";; esac
  done

  for f in "$DIR"/out/*.api; do
    [ -e "$f" ] || continue
    [ "$1" = push ] && continue   # notes and Deck go with the full sync
    case $(basename "$f") in note_*) [ "${NC_NOTES:-1}" = 0 ] && continue;; deck_*) [ "${NC_DECK:-1}" = 0 ] && continue;; esac
    done_n=$((done_n+1)); progress "sending $done_n of $total"
    n=$(basename "$f" .api)
    read -r method path < "$f"
    tail -n +2 "$f" > "$DIR/body.tmp"
    if [ -s "$DIR/body.tmp" ]; then
      code=$(api "$method" "$path" --data-binary "@$DIR/body.tmp" -o "$DIR/resp.tmp")
    else
      code=$(api "$method" "$path" -o "$DIR/resp.tmp")
    fi
    case $code in
      2*) rm -f "$f"; up=$((up+1))
          case $method in POST) mv "$DIR/resp.tmp" "$DIR/in/r_$n.json";; esac;;
      404) case $method in DELETE) rm -f "$f"; up=$((up+1));; *) fail=$((fail+1)); log "$method $path: HTTP 404";; esac;;
      *) fail=$((fail+1)); log "$method $path: HTTP $code";;
    esac
    rm -f "$DIR/body.tmp" "$DIR/resp.tmp"
  done

  if [ "$1" = push ]; then   # Home's background push: send only, keep the last full sync's status
    rm -f "$DIR/progress"
    t=$(date '+%H:%M')
    # a few that failed stay queued in out/ and go with the next sync: an error only when most didn't go
    if [ "$fail" -gt 0 ] && ! mostly "$up"; then status "error at $t: $fail changes not sent (see ncsync.log)"
    else log "push: $up sent${fail:+, $fail kept for the next sync}"; fi
    return
  fi

  # 2. which calendars, and their CTags (one request)
  state_init
  same=0
  progress "finding calendars"
  ctags=""
  if [ "${NC_CAL:-1}" = 0 ]; then
    cals=""
  else
    list=$(dav PROPFIND "$BASEURL/" -H 'Depth: 1' -H 'Content-Type: application/xml' \
      --data '<d:propfind xmlns:d="DAV:" xmlns:c="urn:ietf:params:xml:ns:caldav" xmlns:cs="http://calendarserver.org/ns/"><d:prop><d:resourcetype/><c:supported-calendar-component-set/><cs:getctag/></d:prop></d:propfind>')
    if [ -z "$list" ]; then status "error: no answer from $NC_URL"; return; fi
    case $list in *NotAuthenticated*|*'<s:exception>'*) status "error: Nextcloud refused the user or app password"; return;; esac
    # keep responses that are calendars holding VEVENTs
    ctags=$(echo "$list" | tr -d '\r\n' | sed 's#</d:response>#\n#g' | grep 'calendar' | grep 'VEVENT' | tags \
      | grep -v '^inbox \|^outbox \|^trashbin ')
    if [ -n "$NC_CALENDARS" ]; then cals=$NC_CALENDARS; else cals=$(echo "$ctags" | cut -d' ' -f1); fi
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
    tag=$(echo "$ctags" | sed -n "s#^$cal ##p" | head -1)
    if unchanged "cal_$cal" "$tag" "$cal.xml"; then same=$((same+1)); continue; fi
    progress "downloading calendar $cal"
    out="$DIR/in/$cal.xml"
    code=$(dav REPORT "$BASEURL/$cal/" -H 'Depth: 1' -H 'Content-Type: application/xml; charset=utf-8' --data \
"<c:calendar-query xmlns:d=\"DAV:\" xmlns:c=\"urn:ietf:params:xml:ns:caldav\"><d:prop><d:getetag/><c:calendar-data><c:expand start=\"$from\" end=\"$to\"/></c:calendar-data></d:prop><c:filter><c:comp-filter name=\"VCALENDAR\"><c:comp-filter name=\"VEVENT\"><c:time-range start=\"$from\" end=\"$to\"/></c:comp-filter></c:comp-filter></c:filter></c:calendar-query>" \
      -o "$out.tmp" -w '%{http_code}')
    case $code in
      207|200) mv "$out.tmp" "$out"; got=$((got+1)); remember "cal_$cal" "$tag";;
      *) log "download of calendar $cal failed: HTTP $code"; rm -f "$out.tmp"; fail=$((fail+1));;
    esac
  done

  # 4. contacts: whole address books (Nextcloud's ?export gives one .vcf)
  progress "finding address books"
  abtags=""
  if [ "${NC_CONTACTS:-1}" = 0 ]; then
    books=""
  else
    abtags=$(dav PROPFIND "$ABURL/" -H 'Depth: 1' -H 'Content-Type: application/xml' \
      --data '<d:propfind xmlns:d="DAV:" xmlns:cs="http://calendarserver.org/ns/"><d:prop><d:resourcetype/><cs:getctag/></d:prop></d:propfind>' \
      | tr -d '\r\n' | sed 's#</d:response>#\n#g' | grep -E '<([a-zA-Z0-9-]+:)?addressbook[ />]' | tags | grep -v '^z-')
    if [ -n "$NC_ADDRESSBOOKS" ]; then books=$NC_ADDRESSBOOKS; else books=$(echo "$abtags" | cut -d' ' -f1); fi
  fi
  for book in $books; do
    tag=$(echo "$abtags" | sed -n "s#^$book ##p" | head -1)
    if unchanged "ab_$book" "$tag" "ab_$book.vcf"; then same=$((same+1)); continue; fi
    progress "downloading address book $book"
    out="$DIR/in/ab_$book.vcf"
    code=$(dav GET "$ABURL/$book/?export" -o "$out.tmp" -w '%{http_code}')
    case $code in
      2*) mv "$out.tmp" "$out"; got=$((got+1)); remember "ab_$book" "$tag";;
      *) log "export of address book $book failed: HTTP $code"; rm -f "$out.tmp"; fail=$((fail+1));;
    esac
  done

  # 5. Nextcloud Notes (all notes, one JSON array). Not installed: 404, left out quietly.
  if [ "${NC_NOTES:-1}" != 0 ]; then
    progress "downloading notes"
    old=""; { [ -f "$DIR/in/o_notes.json" ] || [ -f "$DIR/in/notes.json" ]; } && old=$(cat "$ST/notes" 2>/dev/null)
    # all notes with their text in one answer: give it time (many or long notes take minutes on the Kindle)
    API_TIMEOUT=300
    code=$(api GET "/index.php/apps/notes/api/v1/notes" -o "$DIR/in/notes.json.tmp" -D "$DIR/hdr.tmp" ${old:+-H "If-None-Match: $old"})
    API_TIMEOUT=60
    case $code in
      200) mv "$DIR/in/notes.json.tmp" "$DIR/in/notes.json"; got=$((got+1)); remember notes "$(etag "$DIR/hdr.tmp")";;
      304) rm -f "$DIR/in/notes.json.tmp"; same=$((same+1));;
      404|405) rm -f "$DIR/in/notes.json.tmp";;
      *) log "download of notes failed: HTTP $code ($(wc -c < "$DIR/in/notes.json.tmp" 2>/dev/null || echo 0) bytes arrived)"; rm -f "$DIR/in/notes.json.tmp"; fail=$((fail+1));;
    esac
  fi

  # 6. Nextcloud Deck: the boards, then each board's stacks with their cards
  if [ "${NC_DECK:-1}" != 0 ]; then
    progress "downloading Deck boards"
    code=$(api GET "/index.php/apps/deck/api/v1.0/boards" -o "$DIR/in/deck_boards.tmp")
    if [ "$code" = 200 ]; then
      ok=1; dchg=0
      # the app deletes the Deck files once imported, so the last answers are kept in state/ for a 304
      for b in $(board_ids < "$DIR/in/deck_boards.tmp"); do
        progress "downloading Deck board $b"
        old=""; [ -f "$ST/deck_$b.json" ] && old=$(cat "$ST/deck_$b" 2>/dev/null)
        code=$(api GET "/index.php/apps/deck/api/v1.0/boards/$b/stacks" -o "$DIR/in/deck_$b.tmp" -D "$DIR/hdr.tmp" ${old:+-H "If-None-Match: $old"})
        case $code in
          200) mv "$DIR/in/deck_$b.tmp" "$DIR/in/deck_$b.json"; cp "$DIR/in/deck_$b.json" "$ST/deck_$b.json"
               remember "deck_$b" "$(etag "$DIR/hdr.tmp")"; dchg=1;;
          304) rm -f "$DIR/in/deck_$b.tmp"; cp "$ST/deck_$b.json" "$DIR/in/deck_$b.json";;
          *) ok=0; log "download of Deck board $b failed: HTTP $code"; rm -f "$DIR/in/deck_$b.tmp" "$DIR/in/deck_$b.json" "$ST/deck_$b"*;;
        esac
      done
      if [ $ok = 1 ] && [ $dchg = 0 ] && cmp -s "$DIR/in/deck_boards.tmp" "$ST/deck_boards.json"; then
        rm -f "$DIR/in/deck_boards.tmp" "$DIR"/in/deck_*.json; same=$((same+1))   # nothing new: Deck stays as it is
      elif [ $ok = 1 ]; then
        mv "$DIR/in/deck_boards.tmp" "$DIR/in/deck_boards.json"; cp "$DIR/in/deck_boards.json" "$ST/deck_boards.json"; got=$((got+1))
      else rm -f "$DIR/in/deck_boards.tmp" "$DIR"/in/deck_*.json "$ST/deck_boards.json"; fail=$((fail+1)); fi
    else
      rm -f "$DIR/in/deck_boards.tmp"
      case $code in 404|405) ;; *) log "download of Deck boards failed: HTTP $code"; fail=$((fail+1));; esac
    fi
  fi

  push_files
  pull_family
  rm -f "$DIR/hdr.tmp"

  t=$(date '+%H:%M')
  rm -f "$DIR/progress"
  # Home and the lock screen say "synced" as long as at least half of the steps worked; the rest is retried next time
  # and listed in the status and in ncsync.log
  if [ "$fail" -gt 0 ] && ! mostly $((got + same + up)); then status "error at $t: $fail steps failed (see ncsync.log)"
  elif [ "$fail" -gt 0 ]; then status "ok $t: $got changed, $same unchanged, $up sent, $fail failed (see ncsync.log)"
  else status "ok $t: $got changed, $same unchanged, $up sent"; fi
  failures
  [ "$got" -gt 0 ] 2>/dev/null && mkdir -p "$DIR/../Audio" && echo "sound pop notify" >> "$DIR/../Audio/request"   # System > Sounds decides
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
      if [ -f "$CONF" ]; then loadconf; old_cal=${NC_DEFAULT_CAL:-personal}; old_list=$NC_CALENDARS; fi
      uses=$ACC_FIRST_USES; [ -f "$ACC_DIR/nextcloud.conf" ] && uses=$( SYNC_USES=; . "$ACC_DIR/nextcloud.conf" 2>/dev/null; echo "${SYNC_USES:-$ACC_FIRST_USES}" )
      acc_save nextcloud Nextcloud nextcloud "$server" "$user" "$pass" "$uses" "NC_DEFAULT_CAL=$(acc_q "$old_cal")" "NC_CALENDARS=$(acc_q "$old_list")"
      CONF="$ACC_DIR/nextcloud.conf"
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

CONF=$(pick_conf)
[ -f "$CONF" ] && { loadconf; [ -n "$NC_USER" ] && echo "$NC_USER @ ${NC_URL#*://}" > "$DIR/account"; }
log "ncsync started"
n=0
while :; do
  n=$((n+1))
  CONF=$(pick_conf)
  # every 30 seconds: new sketches or expenses go up on their own, when Nextcloud is set up
  if [ $((n % 15)) = 0 ] && [ -f "$CONF" ] && files_pending; then
    ( loadconf; read_settings; NC_URL=${NC_URL%/}; up=0; fail=0; push_files )
  fi
  # Home pushed changed events or contacts: send them, nothing else
  if [ -f "$DIR/push" ] && [ ! -f "$DIR/request" ]; then
    rm -f "$DIR/push"
    [ -f "$CONF" ] && do_sync push
  fi
  if [ -f "$DIR/request" ]; then
    req=$(cat "$DIR/request"); rm -f "$DIR/request"
    case $req in
      login\ *) do_login "${req#login }";;   # do_login signals "done" itself, before waiting for approval
      *) do_sync; touch "$DIR/done";;
    esac
  fi
  sleep 2
done
