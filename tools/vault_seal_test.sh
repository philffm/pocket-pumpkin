#!/bin/sh
# vault_seal_test.sh: saving, opening and changing the encrypted Palm data when things go wrong (pumpkinos-kindle/vault/vault.sh,
# private.sh; docs/ENCRYPTION.md "When something fails"). A tar that dies half way never replaces vault.enc; a save keeps
# the one before as vault.enc.prev and a damaged vault.enc falls back to it, with a message, deleting nothing; two saves at
# once never mix; a failed save is shown (vault.warn, PALM/Security/sealfail); changing the passphrase is undone on any
# failure; turning on stops before wiping when the copy into RAM fails; turning off removes what it copied (and the
# private books it decrypted) when it fails; the survival lists are found from the RAM copy; logs carry no names.
# The REAL vault program (vault.c built with cc), behind a wrapper that can be told to fail; vaultui is a stand-in that
# writes what it shows to a file; the "RAM disk" is a temp folder (no root, no tmpfs). Made-up data only.
# Needs cc. Run: sh tools/vault_seal_test.sh
R=$(cd "$(dirname "$0")/.." && pwd)
H=$R/pumpkinos-kindle
VS=${VAULT_SH:-$H/vault/vault.sh}   # (another vault.sh: mutation checks)
export LC_ALL=C
fail=0 n=0
ok() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fail=$((fail + 1)); fi; }
sum() { cksum < "$1" 2>/dev/null | cut -d' ' -f1; }
has() { if [ -e "$1" ] || [ -h "$1" ]; then echo y; else echo n; fi; }
TOP=$(mktemp -d)
trap 'cd /; rm -rf "$TOP"' EXIT
cc -O2 -o "$TOP/vault.real" "$H/vault/vault.c" 2>/dev/null && "$TOP/vault.real" test >/dev/null || { echo "skip: no cc for the vault program"; exit 0; }
# the vault program, unless $T/fail-<command> exists ("fail-open-after-seal": open fails once a seal has run)
cat > "$TOP/vault" <<X
#!/bin/sh
[ -e "\$VT/fail-\$1" ] && exit 1
[ "\$1" = open ] && [ -e "\$VT/sealed-once" ] && [ -e "\$VT/fail-open-after-seal" ] && exit 1
[ "\$1" = seal ] && touch "\$VT/sealed-once"
exec "$TOP/vault.real" "\$@"
X
chmod +x "$TOP/vault"

PASS1="first secret pass" PASS2="second pass phrase"
setup() {
  cd /
  T=$TOP/t$1; rm -rf "$T"; mkdir -p "$T"; export VT=$T
  P=$T/pumpkin; U=$T/us
  mkdir -p "$P/bin" "$P/vfs/app_storage/Memo_DB" "$P/vfs/app_install" "$P/vfs/app_card/PALM/Security" "$P/vfs/app_card/PALM/Big" "$U"
  cp "$TOP/vault" "$P/bin/vault"; cp "$H/syncconf.sh" "$P/"
  cat > "$P/bin/vaultui" <<'X'
#!/bin/sh
echo "$*" >> "$VT/ui"
case $1 in
  unlock) n=$(cat "$VT/answers" 2>/dev/null || echo 99); [ "$n" -gt 0 ] || exit 1; echo $((n - 1)) > "$VT/answers"
    if [ -s "$VT/curs" ]; then head -n 1 "$VT/curs"; sed 1d "$VT/curs" > "$VT/curs.n"; mv "$VT/curs.n" "$VT/curs"; else cat "$VT/cur"; fi ;;
  new) cat "$VT/new" ;;
esac
X
  chmod +x "$P/bin/vaultui"
  echo "$PASS1" > "$T/cur"; echo "$PASS1" > "$T/new"
  echo 'SECRETMEMO one' > "$P/vfs/app_storage/Memo_DB/00000001"; echo 'SECRETMEMO two' > "$P/vfs/app_storage/Memo_DB/00000002"
  printf 'ftype=2\n' > "$P/vfs/app_storage/Memo_DB/header"
  dd if=/dev/urandom of="$P/vfs/app_card/PALM/Big/blob" bs=1024 count=2600 2>/dev/null   # more than two chunks of 1 MiB
  ORIG=$(sum "$P/vfs/app_storage/Memo_DB/00000001")$(sum "$P/vfs/app_card/PALM/Big/blob")
  cd "$P" || exit 1
  vsh
}
vsh() {   # vault.sh as run.sh uses it, with the folders of this test
  . "$VS"
  RAM=$T/ram; VAULT=$P/vault.enc; KEY=$RAM/key; RUN=$RAM/run; VB=$P/bin/vault; VUI=$P/bin/vaultui
  CONF_PLAIN=$U/nextcloud.conf; CONF_NEW=$U/sync.conf; ACC_PLAIN=$U/accounts; export ACC_LEGACY_DIR=$U
  vault_room() { mkdir -p "$RAM"; return 0; }; vault_umount() { true; }
}
sleep() { :; }
on() { echo on > "$P/vfs/app_card/PALM/Security/request"; vault_request "$P/vfs"; }
req() { echo "$1" > "$RUN/vfs/app_card/PALM/Security/request"; vault_request "$RUN/vfs"; }
opens() {   # opens FILE PASSPHRASE: y when it opens whole and holds the data
  rm -rf "$T/chk"; mkdir -p "$T/chk"
  printf '%s\n' "$2" | "$TOP/vault.real" open "$1" "$T/chk.key" 2>/dev/null | tar xf - -C "$T/chk" 2>/dev/null
  [ -s "$T/chk.key" ] && [ "$(sum "$T/chk/app_storage/Memo_DB/00000001")$(sum "$T/chk/app_card/PALM/Big/blob")" = "$ORIG" ] && echo y || echo n
  rm -f "$T/chk.key"
}
relock() { rm -f "$KEY"; rm -rf "$RUN/vfs/app_storage" "$RUN/vfs/app_card"; : > "$T/ui"; }   # a new start: nothing open
damage() { printf 'XXXXXXXX' | dd of="$1" bs=1 seek=$2 conv=notrunc 2>/dev/null; }

# ================================================================ turning on, then saves
setup a
on
ok "on: vault.enc written, opens" "$(opens "$VAULT" "$PASS1")" y
ok "on: the plain data wiped, no previous copy yet" "$(has "$P/vfs/app_storage")$(has "$VAULT.prev")" nn
V1=$(sum "$VAULT")
# ---------------------------------------------------------------- a tar that dies half way (a database rewritten while read)
tar() { case $1 in cf) shift 2; echo "tar: app_storage/Memo_DB/SECRETNAME: file changed as we read it" >&2; command tar cf - "$@" | head -c 5000; return 2;; *) command tar "$@";; esac; }
echo 'SECRETMEMO three' > "$RUN/vfs/app_storage/Memo_DB/00000003"
vault_seal; rc=$?
unset -f tar
ok "tar dies: the save fails" "$rc" 1
ok "tar dies: vault.enc not replaced, still whole" "$(sum "$VAULT")$(opens "$VAULT" "$PASS1")" "${V1}y"
ok "tar dies: tried once more" "$(grep -c 'trying once more' "$P/vault.log")" 1
ok "tar dies: nothing half written left" "$(ls "$P" | grep -cE 'vault.enc.new|\.tmp')" 0
ok "tar dies: shown (vault.warn, sealfail)" "$(cut -d' ' -f3- "$P/vault.warn")|$(cut -d' ' -f3- "$RUN/vfs/app_card/PALM/Security/sealfail")" "save failed: the data could not be read|save failed: the data could not be read"
ok "tar dies: the log has why, not the name" "$(grep -c 'file changed as we read it' "$P/vault.log")$(grep -c SECRETNAME "$P/vault.log")" 20
ok "tar dies: the lock is free again" "$(has "$RAM/seal.lock")" n
# the second try works (the file was only changing once)
: > "$T/tarfails"
tar() { case $1 in cf) if [ ! -s "$T/tarfails" ]; then echo x > "$T/tarfails"; shift 2; command tar cf - "$@" | head -c 5000; return 1; fi;; esac; command tar "$@"; }
vault_seal; rc=$?
unset -f tar
ok "tar dies once: saved on the second try" "$rc$(has "$P/vault.warn")$(has "$RUN/vfs/app_card/PALM/Security/sealfail")" 0nn
ok "a save: the vault before is vault.enc.prev" "$(sum "$VAULT.prev")" "$V1"
ok "a save: the new one opens and has the new record" "$(opens "$VAULT" "$PASS1")$(cat "$T/chk/app_storage/Memo_DB/00000003")" "ySECRETMEMO three"
V2=$(sum "$VAULT")
# ---------------------------------------------------------------- vault seal itself fails (the drive full)
touch "$T/fail-seal"; vault_seal; rc=$?; rm -f "$T/fail-seal"
ok "seal fails: vault.enc and .prev as they were, shown" "$rc$(sum "$VAULT")$(sum "$VAULT.prev")$(cut -d' ' -f3-5 "$P/vault.warn")" "1$V2${V1}save failed: the"
mkdir -p "$T/fbin"; printf '#!/bin/sh\necho "Filesystem 1024-blocks Used Available Capacity Mounted on"\necho "/dev/x 100000 99990 10 99%% /mnt/us"\n' > "$T/fbin/df"; chmod +x "$T/fbin/df"
OPATH=$PATH; PATH=$T/fbin:$PATH; vault_seal; rc=$?; PATH=$OPATH
ok "drive full: not saved, said so; to make room the previous copy went first" "$rc$(has "$VAULT.prev")$(cut -d' ' -f3- "$P/vault.warn")$(sum "$VAULT")" "1nsave failed: the drive is full$V2"
vault_seal; ok "room again: saved, the warning gone" "$?$(has "$P/vault.warn")$(sum "$VAULT.prev")" "0n$V2"

# ================================================================ opening a damaged vault
V3=$(sum "$VAULT")
cp "$VAULT" "$T/good.enc"
damage "$VAULT" 2000000   # in the second chunk: vault open says "damaged" (3)
relock; echo 1 > "$T/answers"
vault_unlock; rc=$?
ok "damaged: opened from vault.enc.prev" "$rc$(has "$KEY")" 0y
ok "damaged: the message first, then which copy" "$(grep -c '^msg Vault file is damaged' "$T/ui")$(grep -c '^msg Previous copy opened' "$T/ui")$(grep -c 'Wrong passphrase' "$T/ui")" 110
ok "damaged: the data is the one of vault.enc.prev, whole" "$(sum "$RUN/vfs/app_storage/Memo_DB/00000001")$(sum "$RUN/vfs/app_card/PALM/Big/blob")$(cat "$RUN/vfs/app_storage/Memo_DB/00000003")" "${ORIG}SECRETMEMO three"
ok "damaged: nothing deleted: the damaged file kept aside, the previous copy is vault.enc" "$(has "$VAULT.damaged")$(sum "$VAULT")$(has "$VAULT.prev")" "y${V2}n"
ok "damaged: logged" "$(grep -c 'opened the previous copy' "$P/vault.log")" 1
# damaged and no previous copy: says so, no waiting, nothing deleted
D=$(sum "$VAULT.damaged"); cp "$VAULT.damaged" "$VAULT"; rm -f "$VAULT.prev"
relock; echo 2 > "$T/answers"
vault_unlock; rc=$?
ok "damaged, no copy: not opened (cancelled after two tries)" "$rc$(has "$KEY")" 1n
ok "damaged, no copy: 'damaged', never 'Wrong passphrase', no growing wait" "$(grep -c 'damaged and there is no previous copy' "$T/ui")$(grep -c 'Wrong passphrase' "$T/ui")$(grep -c -- '-w [1-9]' "$T/ui")" 200
ok "damaged, no copy: nothing deleted" "$(sum "$VAULT")$(has "$VAULT.damaged")" "${D}y"
# cut off (the end missing), with a previous copy
cp "$T/good.enc" "$VAULT.prev"; head -c 1500000 "$T/good.enc" > "$VAULT"
relock; echo 1 > "$T/answers"; vault_unlock
ok "cut off: opened from the previous copy, kept aside as .damaged-1" "$(has "$KEY")$(sum "$VAULT")$(has "$VAULT.damaged-1")" "y${V3}y"
# a wrong passphrase is still that
relock; echo 1 > "$T/answers"; echo "not it at all" > "$T/cur"; vault_unlock
ok "wrong passphrase: said so, the vault untouched" "$(grep -c 'Wrong passphrase (1 tries)' "$T/ui")$(sum "$VAULT")$(has "$VAULT.prev")" "1${V3}n"
echo "$PASS1" > "$T/cur"; relock; echo 1 > "$T/answers"; vault_unlock
# a save cut off between its two renames: only vault.enc.prev is there at the next start
vault_seal; mv "$VAULT" "$VAULT.prev"; rm -f "$KEY"
vsh; vault_recover   # (as at the top of run.sh: no key in RAM yet)
ok "cut between the renames: still encrypted; vault.enc again at the start, said" "$(has "$VAULT")$(has "$VAULT.prev")$(cut -d' ' -f3- "$P/vault.warn")" "ynsave failed: the last save was cut off"
relock; echo 1 > "$T/answers"; vault_unlock
ok "the unlock screen tells of the failed save" "$(grep -c 'The last save failed' "$T/ui")$(cut -d' ' -f3- "$RUN/vfs/app_card/PALM/Security/sealfail")" "1save failed: the last save was cut off"

# ================================================================ two saves at once
sleep() { /bin/sleep "$@"; }
tar() { case $1 in cf) echo "start $(exec sh -c 'echo $PPID')" >> "$T/tarlog"; command tar "$@"; r=$?; /bin/sleep 1; echo end >> "$T/tarlog"; return $r;; esac; command tar "$@"; }
: > "$T/tarlog"
( vault_seal ) & A=$!
( vault_seal ) & B=$!
vault_seal; c=$?
wait $A; a=$?; wait $B; b=$?
unset -f tar
ok "three saves at once: all saved" "$a$b$c" 000
ok "three saves at once: one after the other (never two tars at once)" "$(awk '{ print $1 }' "$T/tarlog" | tr '\n' ' ')" "start end start end start end "
ok "three saves at once: the vault opens whole, nothing left over" "$(opens "$VAULT" "$PASS1")$(ls "$P" | grep -cE 'vault.enc.new|\.tmp')$(has "$RAM/seal.lock")" y0n
# a lock left by a save that was killed: taken over; a lock held by a live save: the saver does not wait
sh -c 'exit 0' & dead=$!; wait $dead
mkdir "$RAM/seal.lock"; echo $dead > "$RAM/seal.lock/pid"
vault_seal; ok "a lock whose owner is gone: taken over" "$?$(grep -c 'took over a lock' "$P/vault.log")" 01
mkdir "$RAM/seal.lock"; echo $$ > "$RAM/seal.lock/pid"
vault_seal 0; ok "the saver, another save running: no save, no warning" "$?$(has "$P/vault.warn")" 1n
vault_seal 2; ok "exit, another save that does not end: gives up after the wait, shown" "$?$(cut -d' ' -f3- "$P/vault.warn")" "1save failed: another save did not end"
rm -rf "$RAM/seal.lock"; vault_seal
# the saver stopped (kill, as run.sh does) in the middle of a save: it ends that save first
tar() { case $1 in cf) echo start >> "$T/tarlog"; command tar "$@"; r=$?; /bin/sleep 2; echo end >> "$T/tarlog"; return $r;; esac; command tar "$@"; }
: > "$T/tarlog"; touch "$RUN/vfs/app_storage/Memo_DB/00000001"; /bin/sleep 1; touch "$RUN/vfs/app_storage/Memo_DB/00000001"
VAULT_EVERY=1 vault_saver & SV=$!
i=0; while [ ! -s "$T/tarlog" ] && [ $i -lt 50 ]; do /bin/sleep 0.2; i=$((i + 1)); done
kill $SV; wait $SV
unset -f tar
ok "the saver killed during a save: the save ended, then the saver" "$(tr '\n' ' ' < "$T/tarlog")$(kill -0 $SV 2>/dev/null && echo running)" "start end "
ok "the saver killed during a save: saved whole, nothing left over" "$(opens "$VAULT" "$PASS1")$(ls "$P" | grep -c 'vault.enc.new')$(has "$RAM/seal.lock")" y0n
sleep() { :; }

# ================================================================ changing the passphrase
OLDKEY=$(sum "$KEY"); echo 99 > "$T/answers"
for f in new seal open-after-seal; do
  touch "$T/fail-$f"; rm -f "$T/sealed-once"; echo "$PASS2" > "$T/new"; : > "$T/ui"
  req change
  rm -f "$T/fail-$f"
  ok "change, $f fails: the old key in RAM, said so" "$(sum "$KEY")$(grep -c '^msg Passphrase not changed' "$T/ui")$(grep -c '^msg Passphrase changed' "$T/ui")" "${OLDKEY}10"
  ok "change, $f fails: vault.enc opens with the old passphrase" "$(opens "$VAULT" "$PASS1")" y
done
rm -f "$T/sealed-once"; : > "$T/ui"; req change
ok "change: done, only after vault.enc opened with the new one" "$(grep -c '^msg Passphrase changed' "$T/ui")$(opens "$VAULT" "$PASS2")" 1y
ok "change: vault.enc.prev keeps the old passphrase until the next save" "$(opens "$VAULT.prev" "$PASS1")" y
# vault.enc damaged right after the change: the new passphrase opens neither; the old one then opens vault.enc.prev
cp "$VAULT" "$T/c.enc"; cp "$VAULT.prev" "$T/c.prev"; cp "$KEY" "$T/c.key"
damage "$VAULT" 2000000; relock; echo 2 > "$T/answers"; printf '%s\n%s\n' "$PASS2" "$PASS1" > "$T/curs"
vault_unlock
ok "damaged after a change: the new passphrase says try the old one; the old one opens vault.enc.prev" "$(grep -c 'try the old one' "$T/ui")$(grep -c '^msg Previous copy opened' "$T/ui")$(has "$KEY")$(grep -c 'Wrong passphrase' "$T/ui")" 11y0
cp "$T/c.enc" "$VAULT"; cp "$T/c.prev" "$VAULT.prev"; cp "$T/c.key" "$KEY"; rm -f "$VAULT".damaged*; echo 99 > "$T/answers"
vault_seal
ok "change: after the next save vault.enc.prev has the new one" "$(opens "$VAULT.prev" "$PASS2")$(opens "$VAULT.prev" "$PASS1")" yn
echo "$PASS2" > "$T/cur"

# ================================================================ turning off, with a copy that fails (and private books)
cp "$H/private.sh" "$P/"; : > "$P/books.sh"
PK=$RUN/vfs/app_card/PALM/private/key; mkdir -p "${PK%/*}" "$P/private"
head -c 48 /dev/urandom | od -An -tx1 | tr -d ' \n' | "$TOP/vault.real" new "$PK"
printf 'SECRETBOOK text\n' > "$T/book.txt"
"$TOP/vault.real" seal "$PK" "$P/private/71234567890.book" < "$T/book.txt"
printf 'A title|An author|My Private Book.txt' | "$TOP/vault.real" seal "$PK" "$P/private/71234567890.meta"
mkdir -p "$RUN/vfs/accounts"; echo "SYNC_PASS='SECRETPW'" > "$RUN/vfs/accounts/nc.conf"
export PVIN=$U/private-books
cp() { case "$*" in *.off-new*) command cp "$@"; return 1;; esac; command cp "$@"; }   # copies some, then fails
: > "$T/ui"; req off
unset -f cp
ok "off, copy fails: still encrypted, said so" "$(has "$VAULT")$(grep -c '^msg Not turned off' "$T/ui")" y1
ok "off, copy fails: nothing of it left on the drive" "$(has "$P/vfs/app_storage")$(has "$P/vfs/.off-new")$(has "$ACC_PLAIN")$(grep -rlE 'SECRETMEMO|SECRETPW' "$P" "$U" 2>/dev/null | grep -v 'vault.enc' | wc -l | tr -d ' ')" nnn0
ok "off, copy fails: the book decrypted for it wiped again, its encrypted copy and key kept" "$(ls "$PVIN" 2>/dev/null | wc -l | tr -d ' ')$(has "$P/private/71234567890.book")$(has "$PK")" 0yy
: > "$T/ui"; req off
ok "off: done" "$(has "$VAULT")$(has "$VAULT.prev")$(cat "$P/vfs/app_storage/Memo_DB/00000001")" "nnSECRETMEMO one"
ok "off: the book back, the same bytes; its encrypted copies gone" "$(cmp -s "$PVIN/My Private Book.txt" "$T/book.txt" && echo y)$(ls "$P/private" | wc -l | tr -d ' ')" y0
ok "off: accounts back" "$(cat "$ACC_PLAIN/nc.conf")" "SYNC_PASS='SECRETPW'"

# ================================================================ turning on, with a copy into RAM that fails
setup b
cp() { case $1 in -a) command cp "$@"; return 1;; esac; command cp "$@"; }   # copies, then says it failed
: > "$T/ui"; on
unset -f cp
ok "on, copy fails: not encrypted, said so" "$(has "$VAULT")$(grep -c 'Copying the data into memory failed' "$T/ui")" n1
ok "on, copy fails: the data on the drive untouched" "$(sum "$P/vfs/app_storage/Memo_DB/00000001")$(sum "$P/vfs/app_card/PALM/Big/blob")" "$ORIG"
ok "on, copy fails: RAM emptied" "$(ls -A "$RAM" 2>/dev/null | wc -l | tr -d ' ')" 0
cp() { command cp "$@"; r=$?; [ "$1" = -a ] && rm -f "$RUN/vfs/app_storage/Memo_DB/00000002"; return $r; }   # "works", but a file is missing
: > "$T/ui"; on
unset -f cp
ok "on, a file missing in RAM: stops before wiping" "$(has "$VAULT")$(grep -c 'not the same as the data on the drive' "$T/ui")$(cat "$P/vfs/app_storage/Memo_DB/00000002")" "n1SECRETMEMO two"
tar() { case $1 in tf) command tar "$@" | grep -v 00000002;; *) command tar "$@";; esac; }   # the vault lists one file less
: > "$T/ui"; on
unset -f tar
ok "on, the vault holds a file less: stops before wiping" "$(has "$VAULT")$(grep -c 'The check of the encrypted copy failed' "$T/ui")$(cat "$P/vfs/app_storage/Memo_DB/00000002")" "n1SECRETMEMO two"

# ================================================================ the RAM copy finds the survival lists (Wiki, Offgrid's Library)
setup c
cp "$H/wiki.sh" "$H/wiki.lua" "$H/pause.sh" "$P/"; printf 'First aid\nBowline\n' > "$P/survival-en.txt"; echo 'SHELF_URL=x' > "$P/shelf.conf"
on
vault_rundir
ok "rundir: the lists and shelf.conf linked" "$(readlink "$RUN/survival-en.txt")|$(readlink "$RUN/shelf.conf")" "$P/survival-en.txt|$P/shelf.conf"
mkdir -p "$RUN/vfs/app_card/PALM/Wiki"
(cd "$RUN" && unset WIKI_PACKS && WIKI_ONCE=1 WIKI_WIFI=0 WIKI_LOG=$T/wiki.log PAUSESLEEP=1 WIKI_PALM=$RUN/vfs/app_card/PALM sh ./wiki.sh) </dev/null >/dev/null 2>&1
ok "wiki.sh from the RAM copy: the survival list is there" "$(cat "$RUN/vfs/app_card/PALM/Wiki/packinfo" 2>/dev/null)" "survival en 2"

# ================================================================ pumpkin.log with encryption: in RAM, a copy without names
ok "pumpkin.log goes to the RAM disk when encrypted" "$(vault_plog)" "$RAM/pumpkin.log"
{ echo '2026-12-23 10:00:00.000001 I 01234 main     MAIN: pit stopping'
  echo '2026-12-23 10:00:00.000002 I 01234 main     PUMPKINOS: calling pilot_main for "SecretApp" with code 0 as subroutine'
  echo '2026-12-23 10:00:00.000003 I 01234 main     STOR: removing deleted record SecretDB_1234'
  echo '2026-12-23 10:00:00.000004 E 01234 main     VFS: cannot open /tmp/palmvault/run/vfs/app_card/PALM/SecretFolder/x'
  echo '2026-12-23 10:00:00.000005 I 01234 main     KINDLE: scale 2725/1024'; } > "$RAM/pumpkin.log"
echo "2026-12-23 10:00:01 Palm OS died, exit status 139" > "$RAM/died.log"
vault_logs_out
ok "the copy on the drive: no names, no paths, no storage lines" "$(grep -c 'Secret' "$P/pumpkin.log")" 0
ok "the copy on the drive: the rest kept" "$(grep -cE 'pit stopping|calling pilot_main for "-"|cannot open /-|scale 2725/1024' "$P/pumpkin.log")$(grep -c 'exit status 139' "$P/died.log")" 41
vault_close
ok "exit: saved, RAM wiped" "$(ls -A "$RAM" 2>/dev/null | wc -l | tr -d ' ')$(opens "$VAULT" "$PASS1")" 0y
ok "no plain data or names in vault.log" "$(grep -cE 'SECRET|Memo_DB' "$P/vault.log")" 0

echo "$((n - fail)) of $n passed"
[ $fail = 0 ]
