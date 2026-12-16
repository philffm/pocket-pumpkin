# test of syncconf.sh with made-up accounts in a temp folder
set -u
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fails=0; ok() { if [ "$2" = "$3" ]; then :; else echo "FAIL $1: '$2' != '$3'"; fails=$((fails+1)); fi; }
S=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
run() { ( SYNC_NEW=$T/sync.conf SYNC_OLD=$T/nextcloud.conf; unset SYNC_CONF NC_CONF; . "$S"; p=$(sync_conf); NC_URL= NC_USER= NC_PASS= SYNC_URL= SYNC_USER= SYNC_PASS=; [ -f "$p" ] && . "$p"; sync_map; echo "$(basename "$p")|$NC_URL|$NC_USER|$NC_PASS" ) }
# 1 nothing at all
ok "none" "$(run)" "sync.conf|||"
# 2 old file only -> migrated, old untouched
cat > $T/nextcloud.conf <<'EOT'
NC_URL=https://c.example
NC_USER=anna
NC_PASS='p w$x'
NC_DEFAULT_CAL=work
EOT
cp $T/nextcloud.conf $T/old.copy
ok "migrate" "$(run)" 'sync.conf|https://c.example|anna|p w$x'
cmp -s $T/nextcloud.conf $T/old.copy; ok "old kept" "$?" "0"
ok "mode" "$(ls -l $T/sync.conf | cut -c1-10)" "-rw-------"
grep -q '^SYNC_KIND=nextcloud' $T/sync.conf; ok "kind" "$?" "0"
grep -q '^NC_DEFAULT_CAL=work' $T/sync.conf; ok "other keys" "$?" "0"
cp $T/nextcloud.conf $T/old.copy
# 3 second run: no change
cp $T/sync.conf $T/new.copy; run >/dev/null; cmp -s $T/sync.conf $T/new.copy; ok "idempotent" "$?" "0"
# 4 sync.conf wins over the old file
rm $T/sync.conf; printf 'SYNC_URL=https://n.example\nSYNC_USER=bob\nSYNC_PASS=zz\n' > $T/sync.conf
ok "new wins" "$(run)" "sync.conf|https://n.example|bob|zz"
# 5 explicit NC_CONF (encrypted copy) is used as is, in either format
printf 'SYNC_URL=https://e.example\nSYNC_USER=eve\nSYNC_PASS=q\n' > $T/ram.conf
ok "ram" "$( SYNC_NEW=$T/sync.conf SYNC_OLD=$T/nextcloud.conf NC_CONF=$T/ram.conf; . "$S"; p=$(sync_conf); . "$p"; sync_map; echo "$NC_URL|$NC_USER" )" "https://e.example|eve"
# 6 old file in new format (brought back by the vault) -> copied as is
rm $T/sync.conf; printf 'SYNC_URL=https://v.example\nSYNC_USER=vic\nSYNC_PASS=k\n' > $T/nextcloud.conf
ok "vault back" "$(run)" "sync.conf|https://v.example|vic|k"
# 7 a bad old file (no account) -> not migrated, no leftovers, still read
rm $T/sync.conf; printf 'garbage\n' > $T/nextcloud.conf
ok "bad" "$(run)" "nextcloud.conf|||"
ok "no leftovers" "$(ls $T | grep -c '\.new\.')" "0"
echo "$([ $fails = 0 ] && echo 'syncconf: all tests pass' || echo "syncconf: $fails failed")"; exit $fails
