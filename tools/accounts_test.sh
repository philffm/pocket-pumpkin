# test of the accounts part of pumpkinos-kindle/syncconf.sh, with made-up accounts in a temp folder
#   sh tools/accounts_test.sh pumpkinos-kindle/syncconf.sh
S=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
fails=0; ok() { if [ "$2" = "$3" ]; then :; else echo "FAIL $1: '$2' != '$3'"; fails=$((fails+1)); fi; }
env_() { SYNC_NEW=$T/sync.conf SYNC_OLD=$T/nextcloud.conf ACC_DIR=$T/accounts; export SYNC_NEW SYNC_OLD ACC_DIR; unset SYNC_CONF NC_CONF; }
r() { ( env_; . "$S"; "$@" ); }
val() { ( . "$1"; eval "echo \$$2" ); }

# 1 nothing at all: no folder is made, no account
ok "none" "$( ( env_; . "$S"; acc_for calendar; echo "rc$?" ) )" "rc1"
ok "no folder" "$([ -d $T/accounts ] && echo yes || echo no)" "no"
# 2 only the old file -> accounts/nextcloud.conf with the uses, old kept
cat > $T/nextcloud.conf <<'EOT'
NC_URL=https://c.example
NC_USER=anna
NC_PASS='p w$x'
NC_DEFAULT_CAL=work
EOT
cp $T/nextcloud.conf $T/old.copy
ok "calendar account" "$( ( env_; . "$S"; basename "$(acc_for calendar)" ) )" "nextcloud.conf"
ok "url" "$(val $T/accounts/nextcloud.conf SYNC_URL)" "https://c.example"
ok "pass" "$(val $T/accounts/nextcloud.conf SYNC_PASS)" 'p w$x'
ok "uses" "$(val $T/accounts/nextcloud.conf SYNC_USES)" "calendar contacts notes deck files"
ok "name" "$(val $T/accounts/nextcloud.conf SYNC_NAME)" "Nextcloud"
ok "file mode" "$(ls -l $T/accounts/nextcloud.conf | cut -c1-10)" "-rw-------"
ok "dir mode" "$(ls -ld $T/accounts | cut -c1-10)" "drwx------"
cmp -s $T/nextcloud.conf $T/old.copy; ok "old kept" "$?" "0"
ok "other use" "$( ( env_; . "$S"; acc_for readlater; echo "rc$?" ) )" "rc1"
# 3 a second account takes uses from the first
( env_; . "$S"; acc_save "Fast Mail" "Fastmail" caldav "https://dav.fm" "bob@fm" "it's \"a\" \$pass" "calendar contacts" "ACC_X='1'" )
ok "list" "$( ( env_; . "$S"; acc_list | sort ) | tr '\n' ' ')" "fast-mail|Fastmail|caldav|calendar contacts nextcloud|Nextcloud|nextcloud|notes deck files "
ok "calendar moved" "$( ( env_; . "$S"; basename "$(acc_for calendar)" ) )" "fast-mail.conf"
ok "files stay" "$( ( env_; . "$S"; basename "$(acc_for files)" ) )" "nextcloud.conf"
ok "tricky password" "$(val $T/accounts/fast-mail.conf SYNC_PASS)" "it's \"a\" \$pass"
ok "extra line" "$(val $T/accounts/fast-mail.conf ACC_X)" "1"
ok "second mode" "$(ls -l $T/accounts/fast-mail.conf | cut -c1-10)" "-rw-------"
# 4 saving again the same id replaces it, no leftovers
( env_; . "$S"; acc_save "fast-mail" "Fastmail" caldav "https://dav.fm" "bob@fm" "pw2" "contacts" )
ok "replaced" "$(val $T/accounts/fast-mail.conf SYNC_PASS)" "pw2"
ok "calendar free again" "$( ( env_; . "$S"; acc_for calendar; echo rc$? ) )" "rc1"   # it does not go back by itself: the app asks
ok "no temp files" "$(ls -A $T/accounts | grep -c 'new')" "0"
# 5 remove
( env_; . "$S"; acc_remove fast-mail )
ok "removed" "$(ls $T/accounts | tr '\n' ' ')" "nextcloud.conf "
ok "remove bad id" "$( ( env_; . "$S"; acc_remove '../x'; echo rc$? ) )" "rc1"
# 6 an id that tries to leave the folder
( env_; . "$S"; acc_save "../../evil" "E" webdav "u" "x" "y" "files" )
ok "id sanitised" "$(ls -A $T/accounts | tr '\n' ' ')" "evil.conf nextcloud.conf "
ok "nothing outside" "$(ls $T | grep -c evil)" "0"
# 7 the encrypted run: the folder and the old file are elsewhere (memory), the plain ones are not looked at
E=$(mktemp -d); mkdir -p $E/vfs; printf 'NC_URL=https://r.example\nNC_USER=ram\nNC_PASS=q\n' > $E/vfs/nextcloud.conf
ok "ram migrate" "$( ( unset SYNC_CONF NC_CONF; ACC_DIR=$E/vfs/accounts SYNC_OLD=$E/vfs/nextcloud.conf SYNC_NEW=$E/vfs/sync.conf; export ACC_DIR SYNC_OLD SYNC_NEW; . "$S"; val "$(acc_for files)" SYNC_USER ) )" "ram"
ok "plain untouched" "$(ls -A $T | grep -c 'accounts')" "1"
rm -rf "$E"
# 8 the single file of before (NC_CONF set): it answers for every use
printf 'SYNC_URL=https://s.example\nSYNC_USER=solo\nSYNC_PASS=z\n' > $T/ram.conf
ok "single" "$( ( unset ACC_DIR; SYNC_NEW=$T/none.conf SYNC_OLD=$T/none2.conf NC_CONF=$T/ram.conf; export SYNC_NEW SYNC_OLD NC_CONF; . "$S"; basename "$(acc_for anything)" ) )" "ram.conf"
# 9 a broken old file makes no account
T2=$(mktemp -d); printf 'garbage\n' > $T2/nextcloud.conf
# (the old file is still the single account, as in 0.82.4: it was never changed)
ok "broken" "$( ( unset SYNC_CONF NC_CONF; ACC_DIR=$T2/accounts SYNC_OLD=$T2/nextcloud.conf SYNC_NEW=$T2/sync.conf; export ACC_DIR SYNC_OLD SYNC_NEW; . "$S" 2>/dev/null; basename "$(acc_for calendar 2>/dev/null)" ) )" "nextcloud.conf"
ok "broken no folder" "$([ -d $T2/accounts ] && echo yes || echo no)" "no"
rm -rf "$T2"
echo "$([ $fails = 0 ] && echo 'accounts: all tests pass' || echo "accounts: $fails failed")"; exit $fails
