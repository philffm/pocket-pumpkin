# test of pumpkinos-kindle/accounts.sh against the fake server (made-up account anna/secret), in a temp folder
#   sh tools/accounts_helper_test.sh
R=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d); PORT=8935
python3 "$R/tools/accounts_fake_server.py" $PORT & SP=$!
trap 'kill $SP 2>/dev/null; kill $HP 2>/dev/null; rm -rf "$T"' EXIT
sleep 1
mkdir -p "$T/h" "$T/app"; cp "$R/pumpkinos-kindle/accounts.sh" "$R/pumpkinos-kindle/syncconf.sh" "$T/h/"
cd "$T/h"; ACCDIR_APP=$T/app ACC_DIR=$T/accounts SYNC_NEW=$T/sync.conf SYNC_OLD=$T/nextcloud.conf sh ./accounts.sh >/dev/null 2>&1 & HP=$!
fails=0; ok() { if [ "$2" = "$3" ]; then :; else echo "FAIL $1: '$2' != '$3'"; fails=$((fails+1)); fi; }
ask() { rm -f "$T/app/status"; printf '%s\n' "$1" > "$T/app/request"; i=0; while [ $i -lt 40 ]; do [ -f "$T/app/status" ] && [ "$(cat $T/app/status)" != busy ] && break; sleep 0.25; i=$((i+1)); done; head -1 "$T/app/status"; }
new() { printf 'KIND=%s\nNAME=%s\nURL=%s\nUSER=%s\nPASS=%s\nBUCKET=%s\nREGION=%s\n' "$@" > "$T/app/new"; }
B=http://127.0.0.1:$PORT
# nextcloud-like
new nextcloud Home $B anna secret "" ""; ok "nc probe" "$(ask probe)" "ok"
ok "nc offers" "$(cat $T/app/offers)" "files calendar contacts notes"
# wrong password
new nextcloud Home $B anna wrong "" ""; ok "bad password" "$(ask probe)" "error: the server did not accept the user or password"
# no answer
new nextcloud Home http://127.0.0.1:9 anna secret "" ""; ok "no answer" "$(ask probe | cut -c1-24)" "error: no answer from th"
# plain caldav server, discovery
new caldav Radicale $B anna secret "" ""; ok "caldav probe" "$(ask probe)" "ok"
ok "caldav offers" "$(cat $T/app/offers)" "calendar"
ok "cal url" "$(grep CAL_URL $T/app/extra | head -1)" "ACC_CAL_URL='$B/dav/calendars/anna'"
printf 'calendar\n' > $T/app/uses; ok "caldav save" "$(ask 'save radicale')" "ok"
ok "saved list" "$(grep '^radicale' $T/app/list)" "radicale|Radicale|caldav|calendar"
ok "saved cal url" "$(. $T/accounts/radicale.conf; echo $ACC_CAL_URL)" "$B/dav/calendars/anna"
ok "mode" "$(ls -l $T/accounts/radicale.conf | cut -c1-10)" "-rw-------"
# webdav and s3
new webdav Folder $B/dav anna secret "" ""; ok "webdav" "$(ask probe)" "ok"
new s3 Bucket $B anna secret bucket auto; ok "s3 probe" "$(ask probe)" "ok"
new s3 Bucket $B anna secret nobucket auto; ok "s3 wrong bucket" "$(ask probe | cut -c1-12)" "error: the s"
# a service that is only stored
new wallabag Wallabag $B anna secret "" ""; ok "wallabag" "$(ask probe)" "ok"
# uses move, show, remove
new nextcloud Home $B anna secret "" ""; ask probe >/dev/null; printf 'files notes\n' > $T/app/uses; ask 'save home' >/dev/null
printf 'calendar\n' > $T/app/uses; ask 'uses home' >/dev/null
ok "uses moved" "$(grep '^radicale' $T/app/list)" "radicale|Radicale|caldav|"
ok "show" "$(ask 'show home'; cut -d'|' -f1,2,5 $T/app/detail)" "ok
Home|nextcloud|calendar"
ok "remove" "$(ask 'remove radicale'; grep -c radicale $T/app/list)" "ok
0"
# no password in the log
ok "log clean" "$(grep -c secret $T/h/accounts.log 2>/dev/null)" "0"
echo "$([ $fails = 0 ] && echo 'accounts helper: all tests pass' || echo "accounts helper: $fails failed")"; exit $fails
