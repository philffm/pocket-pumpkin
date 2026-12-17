#!/bin/sh
# services_test.sh: the old per-service files (mail, sip, mastodon ...) become accounts, and only those are named for wiping. Test data only.
cd "$(dirname "$0")/../pumpkinos-kindle" || exit 1
T=$(mktemp -d); mkdir "$T/us"
export ACC_LEGACY_DIR=$T/us ACC_DIR=$T/us/accounts SYNC_NEW=$T/us/sync.conf SYNC_OLD=$T/us/nextcloud.conf
. ./syncconf.sh
fail=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: got '$2', wanted '$3'"; fail=1; }; }
printf "MAIL_USER='a@b.de'\nMAIL_IMAP='i'\nMAIL_SMTP='s'\n" > "$T/us/mail.conf"; echo "machine i login a@b.de password it's-secret" > "$T/us/mail.netrc"
printf "SIP_USER='u'\nSIP_PASS='p'\n" > "$T/us/sip.conf"; printf "MASTO_TOKEN='t'\n" > "$T/us/mastodon.conf"; printf "RSS_URL='u'\nRSS_PASS='p'\n" > "$T/us/rss.conf"
ok "nothing wiped before" "$(acc_legacy_done)" ""
acc_take_all
ok "mail account" "$(basename "$(acc_find mail)")" "mail.conf"
ok "mail password from netrc" "$( . "$ACC_DIR/mail.conf"; echo "$MAIL_PASS" )" "it's-secret"
ok "kind and use" "$( . "$ACC_DIR/voip.conf"; echo "$SYNC_KIND $SYNC_USES" )" "voip voip"
ok "mode" "$(ls -l "$ACC_DIR/mail.conf" | cut -c1-10)" "-rw-------"
ok "old files named" "$(acc_legacy_done | sed "s#$T/us/##" | sort | tr '\n' ' ')" "mail.conf mail.netrc mastodon.conf rss.conf sip.conf "
ok "news account" "$( . "$ACC_DIR/rss.conf"; echo "$SYNC_KIND $SYNC_USES" )" "rss news"
n=$(ls "$ACC_DIR" | wc -l); acc_take_all; ok "second run changes nothing" "$(ls "$ACC_DIR" | wc -l)" "$n"
svc_put "" mail mail Mail "MAIL_USER='x'" "MAIL_PASS='n'"; ok "svc_put keeps the file" "$(ls "$ACC_DIR" | grep -c mail)" "1"
svc_del "" mail; ok "svc_del" "$(acc_find mail || echo none)" "none"
# a mail.conf without a password file (setup not finished): still taken, without a password
rm -rf "$T/us"; mkdir "$T/us"; printf "MAIL_USER='a@b.de'\n" > "$T/us/mail.conf"; acc_take_all
ok "mail without netrc is taken" "$( . "$ACC_DIR/mail.conf"; echo "$MAIL_USER|$MAIL_PASS|$SYNC_USES" )" "a@b.de||mail"
ok "and its old file is named for wiping" "$(acc_legacy_done | sed "s#$T/us/##")" "mail.conf"
rm -rf "$T"; exit $fail
