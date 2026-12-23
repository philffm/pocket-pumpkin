#!/bin/sh
# vault_apps_test.sh: "Apps on the drive" with encryption (pumpkinos-kindle/vault/vault.sh vault_apps_*, shelf.sh unstale_link,
# docs/ENCRYPTION.md). Only with the switch pumpkin/appsout: turned on, the folders of public apps (header: a resource
# database of type 'appl'; name in APPS_PUBLIC) move from pumpkin/vfs/app_storage to pumpkin/apps (a rename); every data
# database stays in the vault. At every start the RAM copy links them, drops links to nothing or to an emptied folder,
# brings back into RAM what Palm OS installs again from vfs/app_install, and moves out public apps installed since (a
# copy, checked). The sealed vault holds the links, never the code. Turned off, they come back into vfs as folders.
# Shelf's "unstale" drops a link of ours (the remove/update case). Stand-ins for vault and vaultui (no real encryption);
# the "RAM disk" is a temp folder. Test data only. Run: sh tools/vault_apps_test.sh  (VAULT_SH=... or SHELF_SH=... to test another copy)
R=$(cd "$(dirname "$0")/.." && pwd)
VS=${VAULT_SH:-$R/pumpkinos-kindle/vault/vault.sh}
fail=0 n=0
ok() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fail=$((fail + 1)); fi; }
sum() { cksum < "$1" | cut -d' ' -f1; }
kind() { if [ -h "$1" ]; then echo link; elif [ -d "$1" ]; then echo dir; elif [ -e "$1" ]; then echo file; else echo none; fi; }
links() { find "$1" -type l 2>/dev/null | wc -l | tr -d ' '; }
kb() { echo $(( $(wc -c < "$1") / 1024 )); }
q="'"
# a database folder as PumpkinOS writes it (storage.c StoWriteHeader): db DIR FTYPE TYPE ATTR, then element files
db() { mkdir -p "$1"; printf 'ftype=%s\ntype=%s%s%s\ncreator=%sxxxx%s\ndbID=0x00010001\nattributes=%s\nuniqueIDSeed=1\nversion=1\ncrDate=1\nmodDate=1\nbckDate=1\nmodNum=0\n' "$2" "$q" "$3" "$q" "$q" "$q" "$4" > "$1/header"; }
code() { dd if=/dev/urandom of="$1/code.636F6465.1" bs=1024 count=${2:-64} 2>/dev/null; echo tAIN > "$1/tAIN.7441494E.1000"; }
prc() { printf '%s' "$2" > "$1"; dd if=/dev/zero bs=1 count=$((32 - ${#2})) 2>/dev/null >> "$1"; printf '\0\1........................applKhom' >> "$1"; }

# the owner's kind of layout: base and store apps (public code), data databases (private), others that are not public
HOME_=Date_Book_4461746520426F6F6B KEEP=Home_486F6D65 PUZ=Puzzles_50757A7A6C6573 CLK=Clock_436C6F636B MEMO=MemoDB_4D656D6F4442 PREFS=Saved_Preferences_5361766564205072656665726656E636573
LIB=Sudoku_5375646F6B75 EVEN=FreeCell_4672656543656C6C BOOT=BOOT_424F4F54 MINE=Create_Zcoffee_4372656174652A636F66666565 ODD=Calculator_43616C63756C61746F72 SUB=Mail_4D61696C
setup() {
  cd /
  [ -n "${T:-}" ] && rm -rf "$T"
  T=$(mktemp -d); P=$T/pumpkin; U=$T/us; S=$P/vfs/app_storage; V=$P/vfs/app_card/PALM
  mkdir -p "$P/bin" "$S" "$P/vfs/app_install" "$V/Security" "$U"
  cp "$R/pumpkinos-kindle/syncconf.sh" "$P/"
  db "$S/$HOME_" 3 appl 1; code "$S/$HOME_" 256                     # a base app
  db "$S/$KEEP" 3 appl 1; code "$S/$KEEP" 8                         # Home: public, but kept in the vault (APPS_KEEP)
  db "$S/$PUZ" 3 appl 9; code "$S/$PUZ" 128                          # a store app (attributes: resource db + backup)
  db "$S/$MEMO" 2 DATA 8; echo 'PRIVATE MEMO' > "$S/$MEMO/00000001.40"   # Memo Pad's records
  db "$S/$PREFS" 3 sprf 1; echo 'PRIVATE PREF' > "$S/$PREFS/psys.70737973.1"   # a resource db, but not an app
  db "$S/$BOOT" 3 boot 1; code "$S/$BOOT" 8                         # public, but not an app
  db "$S/$MINE" 3 appl 1; code "$S/$MINE" 8                         # made in Create: an app, not public
  db "$S/$ODD" 2 appl 1; echo x > "$S/$ODD/00000001.40"             # a public name, but not a resource database
  db "$S/$SUB" 3 appl 1; code "$S/$SUB" 8; mkdir "$S/$SUB/extra"     # a public app with a sub-folder: not touched
  db "$S/$LIB" 3 libr 1; code "$S/$LIB" 8                           # a public name, a resource database, but not an app
  db "$S/$EVEN" 3 appl 8; code "$S/$EVEN" 8                         # a public name, type appl, but not a resource database
  HOMESUM=$(sum "$S/$HOME_/code.636F6465.1") PUZSUM=$(sum "$S/$PUZ/code.636F6465.1")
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
case $1 in new|unlock) [ -e "${VUI_CANCEL:-/nonexistent}" ] && exit 1; echo "secret-pass" ;; esac
X
  chmod +x "$P/bin/vault" "$P/bin/vaultui"
  cd "$P" || exit 1
  . "$VS"
  VAULT=$P/vault.enc; RAM=$T/ram; KEY=$RAM/key; RUN=$RAM/run; VB=$P/bin/vault; VUI=$P/bin/vaultui
  CONF_PLAIN=$U/nextcloud.conf; CONF_NEW=$U/sync.conf; ACC_PLAIN=$U/accounts; export ACC_LEGACY_DIR=$U
  vault_room() { echo "$1" > "$T/need"; mkdir -p "$RAM"; return 0; }; vault_umount() { true; }
  W=$RUN/vfs/app_storage
}
sleep() { :; }
on() { echo on > "$V/Security/request"; vault_request "$P/vfs"; }
start() { vault_unlock >/dev/null; vault_rundir; vault_apps_link; }   # as run.sh: unlock, rundir, then (after app_install) the apps

# ---------------------------------------------------------------- the list of public apps is up to date
ok "APPS_PUBLIC is what tools/apps_public.sh makes from the package and store/apps" "$(. "$VS" 2>/dev/null; echo "$APPS_PUBLIC")" "$(sh "$R/tools/apps_public.sh")"

# ---------------------------------------------------------------- without the switch: as before
setup
on
ok "no switch: nothing moved, no pumpkin/apps" "$(kind "$P/apps")" none
ok "no switch: the app's code is in the vault" "$(tar tf "$P/vault.enc" | grep -c "$HOME_/code")" 1
start
ok "no switch: a real folder in RAM, no link" "$(kind "$W/$HOME_")$(links "$RUN/vfs/app_storage")" dir0

# ---------------------------------------------------------------- with the switch: turning on
setup
touch "$P/appsout"
on
ok "on: vault written" "$([ -s "$P/vault.enc" ] && echo yes)" yes
ok "on: the base app moved to pumpkin/apps, whole" "$(kind "$P/apps/$HOME_")$(sum "$P/apps/$HOME_/code.636F6465.1")" "dir$HOMESUM"
ok "on: the store app moved too" "$(kind "$P/apps/$PUZ")$(sum "$P/apps/$PUZ/code.636F6465.1")" "dir$PUZSUM"
ok "on: only those two moved" "$(ls "$P/apps" | tr '\n' ' ')" "$HOME_ $PUZ "
ok "on: the room asked for leaves the apps out (KB)" "$([ "$(cat "$T/need")" -lt 200 ] && echo small)" small
L=$(tar tf "$P/vault.enc")
ok "on: data, preferences, BOOT, a Create app, Home, odd ones stay in the vault" "$(for d in $MEMO $PREFS $BOOT $MINE $ODD $SUB $LIB $EVEN $KEEP; do echo "$L" | grep -q "app_storage/$d/header" && printf y; done)" yyyyyyyyy
ok "on: no app code in the vault" "$(echo "$L" | grep -cE "$HOME_|$PUZ")" 0
ok "on: the plain data wiped from the drive" "$(kind "$P/vfs/app_storage")" none
ok "on: no link on the drive (FAT)" "$(links "$P")" 0
ok "on: no private data in pumpkin/apps" "$(grep -rl PRIVATE "$P/apps" | wc -l | tr -d ' ')" 0
start
ok "start: the apps linked into RAM" "$(kind "$W/$HOME_")$(kind "$W/$PUZ")|$(readlink "$W/$HOME_")" "linklink|$P/apps/$HOME_"
ok "start: read through the link, as PumpkinOS does" "$(sum "$W/$HOME_/code.636F6465.1")$(awk -F= '$1=="type"' "$W/$HOME_/header")" "${HOMESUM}type='appl'"
ok "start: the data databases are folders in RAM" "$(kind "$W/$MEMO")$(cat "$W/$MEMO/00000001.40")" "dirPRIVATE MEMO"
# PumpkinOS writes its lock file (and a header) into an app's folder: through the link, onto the drive
printf 'read=1\nwrite=0\n' > "$W/$HOME_/lock"
ok "run: a lock file written through the link lands on the drive" "$(kind "$P/apps/$HOME_/lock")" file
ok "run: the saver does not see it as a change of the vault" "$(find "$RUN/vfs/app_storage" "$RUN/vfs/app_card" -newer "$RAM/sealed" -type f | grep -c lock)" 0
vault_seal
L=$(tar tvf "$P/vault.enc")
ok "seal: the links are kept as links" "$(echo "$L" | grep "$HOME_" | cut -c1)" l
ok "seal: no app code or lock in the vault" "$(echo "$L" | grep -cE "$HOME_/|$PUZ/")" 0
ok "seal: the vault stays small (the 384 KB of app code are not in it)" "$([ "$(kb "$P/vault.enc")" -lt 250 ] && echo small || kb "$P/vault.enc")" small
ok "start: linking twice changes nothing" "$(vault_apps_link; ls "$W" | tr '\n' ' ')" "$(ls "$W" | tr '\n' ' ')"

# ---------------------------------------------------------------- at a start: links to nothing, emptied folders
rm -rf "$P/apps/$PUZ"                                   # deleted over USB
vault_apps_link
ok "start: a link to nothing is dropped (it would end PumpkinOS's listing)" "$(kind "$W/$PUZ")" none
for f in "$W/$HOME_"/*; do rm -f "$f"; done             # DmDeleteDatabase through the link: the files go, rmdir fails
ok "delete through the link: the link stays, the drive folder is empty" "$(kind "$W/$HOME_")$(ls -A "$P/apps/$HOME_" | wc -l | tr -d ' ')" link0
vault_apps_link
ok "start: a link to an emptied folder is dropped, the folder too" "$(kind "$W/$HOME_")$(kind "$P/apps/$HOME_")" nonenone

# ---------------------------------------------------------------- Palm OS installs from vfs/app_install (a package update)
setup; touch "$P/appsout"; on; start
ok "update: linked before" "$(kind "$W/$HOME_")" link
prc "$P/vfs/app_install/DateBook.prc" "Date Book"
vault_apps_link
ok "update: the app is a real folder in RAM again, whole, before Palm OS deletes and installs it" "$(kind "$W/$HOME_")$(sum "$W/$HOME_/code.636F6465.1")" "dir$HOMESUM"
ok "update: its old copy on the drive is gone" "$(kind "$P/apps/$HOME_")" none
ok "update: the other app stays linked" "$(kind "$W/$PUZ")" link
rm -f "$P/vfs/app_install/DateBook.prc"                     # installed (PumpkinOS deletes the .prc)
vault_apps_link
ok "next start: the new version moves out (copy, checked)" "$(kind "$W/$HOME_")$(sum "$P/apps/$HOME_/code.636F6465.1")" "link$HOMESUM"
ok "next start: no work folders left" "$(ls -A "$P/apps" "$W" | grep -c '^\.')" 0

# a .prc whose name cannot be read (an od without -N, a broken file): every linked app comes back into RAM, nothing moves out
setup; touch "$P/appsout"; on; start
echo short > "$P/vfs/app_install/odd.prc"; od() { return 1; }
vault_apps_link
unset -f od
ok "name not read: every linked app is a real folder in RAM again, whole" "$(kind "$W/$HOME_")$(kind "$W/$PUZ")$(sum "$W/$PUZ/code.636F6465.1")" "dirdir$PUZSUM"
rm -f "$P/vfs/app_install/odd.prc"; vault_apps_link
ok "name not read: the next start moves them out again" "$(kind "$W/$HOME_")$(kind "$W/$PUZ")" linklink
# the same with a RAM disk too full to take them back: they stay on the drive, whole, and are linked again next start
echo short > "$P/vfs/app_install/odd.prc"; od() { return 1; }; cp() { return 1; }
vault_apps_link
unset -f od cp
ok "name not read, no room in RAM: the drive copies stay whole" "$(sum "$P/apps/$HOME_/code.636F6465.1")$(sum "$P/apps/$PUZ/code.636F6465.1")" "$HOMESUM$PUZSUM"
rm -f "$P/vfs/app_install/odd.prc"; vault_apps_link
ok "name not read, no room in RAM: linked again at the next start" "$(kind "$W/$HOME_")$(kind "$W/$PUZ")" linklink
# a start cut short after the copy to the drive: the same app in RAM and on the drive. Used as it is
db "$W/$CLK" 3 appl 1; code "$W/$CLK" 32; command cp -R "$W/$CLK" "$P/apps/$CLK"; echo 'read=0' > "$P/apps/$CLK/lock"
vault_apps_link
ok "resume: the copy on the drive is used, the RAM folder goes" "$(kind "$W/$CLK")$(ls "$P/stale" 2>/dev/null | wc -l | tr -d ' ')" link0
# another app of that name on the drive (kept when encryption was turned off): moved to pumpkin/stale, never overwritten
rm -f "$W/$CLK"; db "$W/$CLK" 3 appl 1; code "$W/$CLK" 32; CLKNEW=$(sum "$W/$CLK/code.636F6465.1"); CLKOLD=$(sum "$P/apps/$CLK/code.636F6465.1")
vault_apps_link
ok "differs: the old one kept in pumpkin/stale, the new one out and linked" "$(sum "$P/stale/$CLK/code.636F6465.1")|$(sum "$P/apps/$CLK/code.636F6465.1")|$(kind "$W/$CLK")" "$CLKOLD|$CLKNEW|link"
rm -rf "$W/$CLK" "$P/apps/$CLK" "$P/stale"

# ---------------------------------------------------------------- an app installed by Shelf while encrypted: moved out at the next start
db "$W/$CLK" 3 appl 1; code "$W/$CLK" 32; CLKSUM=$(sum "$W/$CLK/code.636F6465.1")
mkdir -p "$P/apps/.new-$CLK"; echo half > "$P/apps/.new-$CLK/x"   # a copy cut short before
vault_apps_link
ok "start: a public app installed since moves out, whole" "$(kind "$W/$CLK")$(sum "$P/apps/$CLK/code.636F6465.1")" "link$CLKSUM"
ok "start: the half copy of before is gone" "$(kind "$P/apps/.new-$CLK")" none
# the copy fails: the app stays in RAM, nothing half on the drive
db "$W/Note_Pad_4E6F746520506164" 3 appl 1; code "$W/Note_Pad_4E6F746520506164" 8
cp() { return 1; }
vault_apps_link
unset -f cp
ok "copy fails: the app stays a folder in RAM" "$(kind "$W/Note_Pad_4E6F746520506164")$(ls -A "$P/apps" | grep -c '^\.')" dir0
ok "copy fails: logged without names" "$(grep -c 'could not be copied to the drive' "$P/vault.log")|$(grep -c Note "$P/vault.log")" "1|0"
# a copy that differs (a bad write on the drive): not used
vault_dirsum() { echo different-$RANDOM$1; }
db "$W/Today_546F646179" 3 appl 1; code "$W/Today_546F646179" 8
vault_apps_link
unset -f vault_dirsum; eval "$(sed -n '/^vault_dirsum() {/p' "$VS")"   # the real one again
ok "check fails: the app stays a folder in RAM" "$(kind "$W/Today_546F646179")$(kind "$P/apps/Today_546F646179")$(ls -A "$P/apps" | grep -c '^\.')" dirnone0
# switch off again: what is out stays linked, nothing new moves
rm -f "$P/appsout"
vault_apps_link
ok "switch removed: the apps out stay linked, the others stay in RAM" "$(kind "$W/$CLK")$(kind "$W/Note_Pad_4E6F746520506164")" linkdir

# ---------------------------------------------------------------- a folder of that name in the vault wins; foreign folders are not linked
mkdir -p "$P/apps/$MEMO"; db "$P/apps/$MEMO" 3 appl 1                     # someone put a folder there
db "$P/apps/Synergy_53796E65726779" 2 DATA 0                              # public name, not an app
vault_apps_link
ok "a folder in RAM wins over the drive" "$(kind "$W/$MEMO")$(cat "$W/$MEMO/00000001.40")" "dirPRIVATE MEMO"
ok "a folder in pumpkin/apps that is not a public app is not linked" "$(kind "$W/Synergy_53796E65726779")" none
rm -rf "$P/apps/$MEMO" "$P/apps/Synergy_53796E65726779"

# ---------------------------------------------------------------- change the passphrase, exit
echo change > "$RUN/vfs/app_card/PALM/Security/request"; vault_request "$RUN/vfs"
ok "change: still linked, vault small" "$(kind "$W/$PUZ")|$([ "$(kb "$P/vault.enc")" -lt 250 ] && echo small || kb "$P/vault.enc")" "link|small"
vault_close
ok "exit: the RAM copy wiped, the apps on the drive untouched" "$(ls -A "$RAM" 2>/dev/null | wc -l | tr -d ' ')$(sum "$P/apps/$PUZ/code.636F6465.1")" "0$PUZSUM"
start
ok "next start: linked again from the vault" "$(kind "$W/$PUZ")$(kind "$W/$CLK")" linklink

# ---------------------------------------------------------------- turning off, with a copy that fails first
cp() { case $1 in -a) return 1;; esac; command cp "$@"; }
echo off > "$RUN/vfs/app_card/PALM/Security/request"; vault_request "$RUN/vfs"
unset -f cp
ok "off, the copy failed: still encrypted, the apps on the drive" "$(kind "$P/vault.enc")$(kind "$P/apps/$PUZ")" filedir
vault_apps_link
ok "off, the copy failed: the next start links them again" "$(kind "$W/$PUZ")$(kind "$W/$CLK")" linklink
mkdir -p "$P/vfs/app_storage/$CLK"; echo plain > "$P/vfs/app_storage/$CLK/header"   # a name taken in vfs
echo off > "$RUN/vfs/app_card/PALM/Security/request"; vault_request "$RUN/vfs"
ok "off: decrypted" "$(kind "$P/vault.enc")$(cat "$P/vfs/app_storage/$MEMO/00000001.40")" "nonePRIVATE MEMO"
ok "off: the apps are plain folders in vfs again, whole" "$(kind "$S/$PUZ")$(sum "$S/$PUZ/code.636F6465.1")$(kind "$S/$HOME_")" "dir${PUZSUM}dir"
ok "off: no link on the drive (FAT)" "$(links "$P")" 0
ok "off: a name in both places: both kept" "$(cat "$S/$CLK/header")$(kind "$P/apps/$CLK")" plaindir
ok "off: only that one left in pumpkin/apps" "$(ls "$P/apps" | tr '\n' ' ')" "$CLK "

# ---------------------------------------------------------------- turning on stopped half way: the next plain start takes them back
setup; touch "$P/appsout"
touch "$T/cancel"; export VUI_CANCEL=$T/cancel
on
unset VUI_CANCEL
ok "on, cancelled: not encrypted, the apps whole on the drive" "$(kind "$P/vault.enc")$(sum "$P/apps/$HOME_/code.636F6465.1")" "none$HOMESUM"
mkdir -p "$P/apps/.new-x"
vault_apps_home
ok "plain start: the apps back in vfs, whole" "$(kind "$S/$HOME_")$(sum "$S/$HOME_/code.636F6465.1")$(kind "$S/$PUZ")" "dir${HOMESUM}dir"
ok "plain start: pumpkin/apps gone (work folders too)" "$(kind "$P/apps")" none
ok "plain start: nothing to do the next time" "$(vault_apps_home; kind "$P/apps")$(kind "$S/$HOME_")" nonedir

# ---------------------------------------------------------------- turning on: a move that fails, a name taken, another drive
setup; touch "$P/appsout"
mv() { case $1 in "$S"/*) return 1;; esac; command mv "$@"; }
on
unset -f mv
ok "move fails: the apps are in the vault instead (nothing lost)" "$(tar tf "$P/vault.enc" | grep -c "$HOME_/code")$(kind "$P/apps/$HOME_")" 1none
setup; touch "$P/appsout"
mkdir -p "$P/apps/$HOME_"; echo other > "$P/apps/$HOME_/x"
vault_apps_out
ok "name taken: the app stays in vfs, the other one untouched" "$(sum "$S/$HOME_/code.636F6465.1")$(cat "$P/apps/$HOME_/x")" "${HOMESUM}other"
setup; touch "$P/appsout"
mkdir -p "$T/fbin"; printf '#!/bin/sh\nfor a; do p=$a; done\ncase $p in */apps*) m=/other;; *) m=/mnt/us;; esac\necho "Filesystem 1024-blocks Used Available Capacity Mounted on"\necho "/dev/x 100 1 99 1%% $m"\n' > "$T/fbin/df"; chmod +x "$T/fbin/df"
OPATH=$PATH; PATH=$T/fbin:$PATH
vault_apps_out
PATH=$OPATH
ok "another drive: nothing moved" "$(kind "$S/$HOME_")$(ls "$P/apps" 2>/dev/null | wc -l | tr -d ' ')" dir0
setup; touch "$P/appsout"; prc "$P/vfs/app_install/DateBook.prc" "Date Book"
vault_apps_out
ok "on: an app about to be installed again is not moved" "$(kind "$S/$HOME_")$(kind "$P/apps/$PUZ")" dirdir

# ---------------------------------------------------------------- Shelf removes or updates a linked app (shelf.sh unstale)
setup; touch "$P/appsout"; on; start
mkdir -p "$W/../app_card/PALM/Shelf" "$W/../app_card/PALM/Update"; echo off > "$W/../app_card/PALM/Update/auto"
command cp "${SHELF_SH:-$R/pumpkinos-kindle/shelf.sh}" "$RUN/shelf.sh"; command cp "$R/pumpkinos-kindle/pause.sh" "$RUN/"
(cd "$RUN" && PUMPKIN_HOME=$P SHELF_URL=file:///nonexistent exec sh ./shelf.sh >/dev/null 2>&1) & HP=$!
SH=$RUN/vfs/app_card/PALM/Shelf
ask() { rm -f "$SH/done" "$SH/status"; printf '%s\n' "$1" > "$SH/request"; i=0
  while [ $i -lt 40 ] && [ ! -f "$SH/done" ]; do command sleep 0.25; i=$((i+1)); done; head -1 "$SH/status" 2>/dev/null; }
for f in "$W/$PUZ"/*; do rm -f "$f"; done   # Shelf ▸ Remove: DmDeleteDatabase empties the folder through the link
ok "shelf remove: unstale drops the link (so it counts)" "$(ask "unstale $PUZ")" "ok unstale 1"
ok "shelf remove: link and empty folder gone" "$(kind "$W/$PUZ")$(kind "$P/apps/$PUZ")" nonenone
echo leftover > "$P/apps/$HOME_/x.left"; for f in "$W/$HOME_"/*; do case $f in *.left) ;; *) rm -f "$f";; esac; done
ok "shelf update: a link to a folder with files left: dropped, the files to pumpkin/stale" "$(ask "unstale $HOME_")|$(kind "$W/$HOME_")|$(cat "$P/stale/$HOME_/x.left")" "ok unstale 1|none|leftover"
ok "shelf update: now the install can make the folder in RAM" "$(mkdir "$W/$HOME_" && echo made)" made
ln -s "$T" "$W/Other_4F74686572"
ok "shelf: a link that is not ours is left" "$(ask 'unstale Other_4F74686572'; kind "$W/Other_4F74686572")" "ok unstale 0
link"
kill $HP 2>/dev/null; wait $HP 2>/dev/null

cd /; rm -rf "$T"
echo "$((n - fail)) of $n ok"
[ $fail = 0 ]
