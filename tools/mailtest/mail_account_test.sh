#!/bin/sh
# mail_account_test.sh: mail.sh against the fake IMAP/SMTP server, the way the app uses it since 0.84: the account lands in accounts/
# (not in /mnt/us/mail.conf), the password only in mode-600 files, sign out removes it. Test data only. Needs python3 and curl.
R=$(cd "$(dirname "$0")/../.." && pwd); T=$(mktemp -d); mkdir -p "$T/us" "$T/d"
"${PYTHON:-/usr/bin/python3}" "$R/tools/mailtest/fake_mail_server.py" --imap 21143 --smtp 21025 --dir "$R/tools/mailtest/mails" >"$T/srv.log" 2>&1 & SRV=$!
export MAIL_DIR=$T/d ACC_DIR=$T/us/accounts ACC_LEGACY_DIR=$T/us SYNC_NEW=$T/us/sync.conf SYNC_OLD=$T/us/nextcloud.conf
cd "$R/pumpkinos-kindle" || exit 1
sh ./mail.sh >"$T/mail.out" 2>&1 & HLP=$!
fail=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: got '$2', wanted '$3'"; fail=1; }; }
waitfor() { i=0; while [ $i -lt 40 ]; do case $(cat "$MAIL_DIR/status" 2>/dev/null) in $1) return 0;; esac; sleep 1; i=$((i+1)); done; return 1; }
waitfor "setup*"; ok "starts without an account" "$(cat "$MAIL_DIR/status")" "setup"
printf 'test\nsecret\n127.0.0.1:21143\n127.0.0.1:21025\nnone\n' > "$MAIL_DIR/setup.txt"; echo setup > "$MAIL_DIR/request"
waitfor "ok*"; ok "signed in" "$(cat "$MAIL_DIR/status" | cut -c1-2)" "ok"
ok "account in accounts/" "$(ls "$ACC_DIR" | grep -c '^mail')" "1"
ok "nothing in the drive's top folder" "$(ls "$T/us" | grep -v '^accounts$' | wc -l | tr -d ' ')" "0"
ok "account file mode" "$(ls -l "$ACC_DIR"/mail*.conf | cut -c1-10 | head -1)" "-rw-------"
ok "no password outside accounts/" "$(grep -rl secret "$T" --exclude-dir=us --exclude=srv.log 2>/dev/null | grep -v setup | wc -l | tr -d ' ')" "0"
echo "check INBOX" > "$MAIL_DIR/request"; i=0; while [ $i -lt 30 ] && [ ! -s "$MAIL_DIR/index" ]; do sleep 1; i=$((i+1)); done
[ -s "$MAIL_DIR/index" ] || tail -4 "$R/pumpkinos-kindle/mail.log" 2>/dev/null | cut -c1-160
ok "inbox list loaded" "$([ -s "$MAIL_DIR/index" ] && echo yes)" "yes"
echo signout > "$MAIL_DIR/request"; waitfor "setup*"
ok "sign out removes the account" "$(ls "$ACC_DIR" 2>/dev/null | grep -c '^mail')" "0"
kill $HLP $SRV 2>/dev/null; wait 2>/dev/null; rm -rf "$T"; exit $fail
