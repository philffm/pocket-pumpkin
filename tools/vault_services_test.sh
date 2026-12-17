#!/bin/sh
# vault_services_test.sh: turn encryption on with the real vault.sh (request "on") in a temp folder, with a stand-in for the
# vault and vaultui programs (no real encryption: this tests the steps and what is wiped). Test data only. Needs no root.
R=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); P=$T/pumpkin; U=$T/us; mkdir -p "$P/bin" "$P/vfs/app_storage" "$P/vfs/app_card/PALM/Security" "$U"
cp "$R/pumpkinos-kindle/syncconf.sh" "$P/"
echo db > "$P/vfs/app_storage/x.pdb"
printf "MAIL_USER='a@b.de'\nMAIL_IMAP='i'\nMAIL_SMTP='s'\n" > "$U/mail.conf"; echo "machine i login a@b.de password PW-MAIL-1" > "$U/mail.netrc"
printf "SIP_USER='u'\nSIP_PASS='PW-SIP-2'\n" > "$U/sip.conf"; printf "MASTO_TOKEN='TOK-3'\n" > "$U/mastodon.conf"; printf "RSS_URL='u'\nRSS_PASS='PW-RSS-5'\n" > "$U/rss.conf"
printf "SYNC_URL='u'\nSYNC_USER='n'\nSYNC_PASS='PW-NC-4'\n" > "$U/sync.conf"
# stand-ins: new KEY / seal KEY OUT / open IN KEY ("encrypted" = a tar with a marker)
cat > "$P/bin/vault" <<'X'
#!/bin/sh
case $1 in
  new) read p; echo "key-$p" > "$2" ;;
  seal) cat > "$3.tmp" && mv "$3.tmp" "$3" ;;
  open) read p; [ "$p" = "secret-pass" ] || exit 1; echo "key-$p" > "$3"; cat "$2" ;;
esac
X
cat > "$P/bin/vaultui" <<'X'
#!/bin/sh
case $1 in new) echo "secret-pass" ;; esac
X
chmod +x "$P/bin/vault" "$P/bin/vaultui"
echo on > "$P/vfs/app_card/PALM/Security/request"
cd "$P" || exit 1
. "$R/pumpkinos-kindle/vault/vault.sh"
P=$P; VAULT=$P/vault.enc; RAM=$T/ram; KEY=$RAM/key; RUN=$RAM/run; VB=$P/bin/vault; VUI=$P/bin/vaultui
CONF_PLAIN=$U/nextcloud.conf; CONF_NEW=$U/sync.conf; ACC_PLAIN=$U/accounts; export ACC_LEGACY_DIR=$U
vault_room() { mkdir -p "$RAM"; return 0; }; vault_umount() { true; }
sleep() { :; }
fail=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: got '$2', wanted '$3'"; fail=1; }; }
vault_request "$P/vfs"
ok "vault written" "$([ -s "$VAULT" ] && echo yes)" "yes"
left=$(ls "$U" | tr '\n' ' ')
ok "no plain file or folder of the services is left" "$left" ""
ok "app data wiped from the drive" "$([ -e "$P/vfs/app_storage" ] && echo there || echo gone)" "gone"
ok "no password in plain text in the folder" "$(grep -rl 'PW-\|TOK-' "$T" --exclude=vault.enc --exclude=before-encryption.enc --exclude-dir=ram 2>/dev/null | wc -l | tr -d ' ')" "0"
L=$(tar tf "$VAULT" | tr '\n' ' ')
ok "vault holds the accounts folder" "$(echo "$L" | grep -c 'accounts/')" "1"
mkdir "$T/chk"; tar xf "$VAULT" -C "$T/chk"
ok "mail password is in the vault" "$(grep -rl PW-MAIL-1 "$T/chk" | wc -l | tr -d ' ')" "1"
ok "sip password is in the vault" "$(grep -rl PW-SIP-2 "$T/chk" | wc -l | tr -d ' ')" "1"
ok "mastodon token is in the vault" "$(grep -rl TOK-3 "$T/chk" | wc -l | tr -d ' ')" "1"
ok "nextcloud password is in the vault" "$(grep -rl PW-NC-4 "$T/chk" | wc -l | tr -d ' ')" "1"
ok "news password is in the vault" "$(grep -rl PW-RSS-5 "$T/chk" | wc -l | tr -d ' ')" "1"
ok "backup file written" "$([ -s "$P/before-encryption.enc" ] && echo yes)" "yes"
mkdir "$T/bk"; tar xf "$P/before-encryption.enc" -C "$T/bk"
ok "backup holds the old mail and sip files" "$(ls "$T/bk/us" | grep -c 'mail.conf\|sip.conf')" "2"
ok "backup holds the passwords" "$(grep -rl 'PW-MAIL-1' "$T/bk" | wc -l | tr -d ' ')" "2"
rm -rf "$T"; exit $fail
