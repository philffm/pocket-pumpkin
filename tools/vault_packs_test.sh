#!/bin/sh
# vault_packs_test.sh: Dict's dictionaries and Offgrid's maps with encryption (pumpkinos-kindle/vault/vault.sh, docs/ENCRYPTION.md).
# Turned on, whole packs move from pumpkin/vfs to pumpkin/packs on the drive (a rename) before anything is measured or
# sealed; the RAM copy links them; the sealed vault holds the links, never the pack data; links to nothing are dropped.
# Change keeps them. Turned off, they come back into vfs as plain folders (the drive's FAT takes no links). Failures
# (cancelled, a move that fails, a name taken, another drive, a copy that fails) leave every pack whole where it was.
# Stand-ins for the vault and vaultui programs (no real encryption, as vault_services_test.sh); the "RAM disk" is a temp
# folder: no root, no tmpfs. Test data only. Run: sh tools/vault_packs_test.sh  (also dash, busybox sh)
R=$(cd "$(dirname "$0")/.." && pwd)
fail=0 n=0
ok() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2', wanted '$3'"; fail=$((fail + 1)); fi; }
sum() { cksum < "$1" | cut -d' ' -f1; }
kind() { if [ -h "$1" ]; then echo link; elif [ -d "$1" ]; then echo dir; elif [ -e "$1" ]; then echo file; else echo none; fi; }
links() { find "$1" -type l 2>/dev/null | wc -l | tr -d ' '; }
kb() { echo $(( $(wc -c < "$1") / 1024 )); }

# a fresh Kindle: Palm data in pumpkin/vfs (plain), a dictionary (2 MB), a map (1 MB), Dict's history and word list,
# Offgrid's points, a pack folder that is not whole (no info: it stays with the data)
setup() {
  cd /
  [ -n "${T:-}" ] && rm -rf "$T"
  T=$(mktemp -d); P=$T/pumpkin; U=$T/us; V=$P/vfs/app_card/PALM
  mkdir -p "$P/bin" "$P/vfs/app_storage" "$P/vfs/app_install" "$V/Security" "$V/Dict/eng" "$V/Dict/half" "$V/Offgrid/maps/ffm" "$U"
  cp "$R/pumpkinos-kindle/syncconf.sh" "$P/"
  echo db > "$P/vfs/app_storage/x.pdb"
  echo 'eng|shelter' > "$V/Dict/history"; echo 'shelter|Dict|' > "$V/Dict/words"; echo 'PRIVATE-POINT 50.1 8.6' > "$V/Offgrid/points"
  printf 'name English\n' > "$V/Dict/eng/info"; dd if=/dev/urandom of="$V/Dict/eng/entries" bs=1024 count=2048 2>/dev/null
  printf 'name Frankfurt\n' > "$V/Offgrid/maps/ffm/info"; dd if=/dev/urandom of="$V/Offgrid/maps/ffm/l0.dat" bs=1024 count=1024 2>/dev/null
  echo part > "$V/Dict/half/entries"
  ENG=$(sum "$V/Dict/eng/entries") FFM=$(sum "$V/Offgrid/maps/ffm/l0.dat")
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
  . "$R/pumpkinos-kindle/vault/vault.sh"
  VAULT=$P/vault.enc; RAM=$T/ram; KEY=$RAM/key; RUN=$RAM/run; VB=$P/bin/vault; VUI=$P/bin/vaultui
  CONF_PLAIN=$U/nextcloud.conf; CONF_NEW=$U/sync.conf; ACC_PLAIN=$U/accounts; export ACC_LEGACY_DIR=$U
  vault_room() { echo "$1" > "$T/need"; mkdir -p "$RAM"; return 0; }; vault_umount() { true; }
}
sleep() { :; }
on() { echo on > "$V/Security/request"; vault_request "$P/vfs"; }

# ---------------------------------------------------------------- turning on
setup
on
ok "on: vault written" "$([ -s "$P/vault.enc" ] && echo yes)" yes
ok "on: the dictionary moved to pumpkin/packs, whole" "$(kind "$P/packs/Dict/eng")$(sum "$P/packs/Dict/eng/entries")" "dir$ENG"
ok "on: the map moved to pumpkin/packs, whole" "$(kind "$P/packs/Offgrid/maps/ffm")$(sum "$P/packs/Offgrid/maps/ffm/l0.dat")" "dir$FFM"
ok "on: a pack folder that is not whole is not moved" "$(kind "$P/packs/Dict/half")" none
ok "on: the room asked for leaves the packs out (KB)" "$([ "$(cat "$T/need")" -lt 200 ] && echo small)" small
ok "on: the plain data wiped from the drive" "$(kind "$P/vfs/app_card")$(kind "$P/vfs/app_storage")" nonenone
L=$(tar tf "$P/vault.enc")
ok "on: the vault holds history, words, points and the pack that is not whole" "$(echo "$L" | grep -cE 'Dict/history$|Dict/words$|Offgrid/points$|Dict/half/entries$')" 4
ok "on: the vault holds no pack data" "$(echo "$L" | grep -cE 'Dict/eng|maps/ffm')" 0
ok "on: the vault stays small" "$([ "$(kb "$P/vault.enc")" -lt 200 ] && echo small)" small
ok "on: no link on the drive (FAT)" "$(links "$P")" 0
# a start: unlock into RAM, then vault_rundir as run.sh does at the top of its loop
vault_unlock >/dev/null; vault_rundir
W=$RUN/vfs/app_card/PALM
ok "start: the dictionary linked into RAM" "$(kind "$W/Dict/eng")|$(readlink "$W/Dict/eng")" "link|$P/packs/Dict/eng"
ok "start: the map linked into RAM" "$(kind "$W/Offgrid/maps/ffm")" link
ok "start: read through the links, as Dict and Offgrid do" "$(sum "$W/Dict/eng/entries")$(sum "$W/Offgrid/maps/ffm/l0.dat")" "$ENG$FFM"
ok "start: history and words are files in RAM" "$(kind "$W/Dict/history")$(kind "$W/Dict/words")" filefile
mkdir -p "$P/packs/Dict/deu"; echo 'name German' > "$P/packs/Dict/deu/info"   # got with encryption on (dict.sh), or copied there by hand
ln -s "$P/packs/Dict/gone" "$W/Dict/gone"                                       # its pack deleted over USB
mkdir -p "$W/Dict/dup" "$P/packs/Dict/dup"; echo ram > "$W/Dict/dup/info"; echo drive > "$P/packs/Dict/dup/info"
vault_rundir
ok "start: a pack on the drive gets its link" "$(kind "$W/Dict/deu")" link
ok "start: a link to nothing is dropped (it would end the app's listing)" "$(kind "$W/Dict/gone")" none
ok "start: a folder of that name in the vault wins" "$(kind "$W/Dict/dup")$(cat "$W/Dict/dup/info")" dirram
ok "start: linking twice changes nothing" "$(vault_rundir; ls "$W/Dict" | tr '\n' ' ')" "deu dup eng half history words "
vault_seal
L=$(tar tvf "$P/vault.enc")
ok "seal: the links are kept as links" "$(echo "$L" | grep 'Dict/eng' | cut -c1)" l
ok "seal: no pack data in the vault" "$(echo "$L" | grep -cE 'Dict/eng/|Dict/deu/|maps/ffm/')" 0
ok "seal: the vault stays small" "$([ "$(kb "$P/vault.enc")" -lt 200 ] && echo small)" small
# a vault with a link to a pack since deleted: opened, the link goes
rm -rf "$P/packs/Dict/deu"; vault_seal; rm -rf "$RUN/vfs/app_card"; rm -f "$KEY"
vault_unlock >/dev/null; vault_rundir
ok "start: a link from the vault to a deleted pack is dropped" "$(kind "$W/Dict/deu")$(kind "$W/Dict/eng")" nonelink

# ---------------------------------------------------------------- change the passphrase
echo change > "$W/Security/request"; vault_request "$RUN/vfs"
ok "change: new key, vault written, still small" "$(cat "$KEY")|$([ "$(kb "$P/vault.enc")" -lt 200 ] && echo small)" "key-secret-pass|small"
ok "change: the packs and links stay" "$(sum "$P/packs/Dict/eng/entries")$(kind "$W/Dict/eng")" "${ENG}link"

# ---------------------------------------------------------------- Palm OS exits: saved, the RAM copy wiped, the packs untouched
vault_close
ok "exit: the RAM copy wiped, links and all" "$(ls -A "$RAM" 2>/dev/null | wc -l | tr -d ' ')" 0
ok "exit: the packs on the drive untouched" "$(sum "$P/packs/Dict/eng/entries")$(sum "$P/packs/Offgrid/maps/ffm/l0.dat")" "$ENG$FFM"
vault_unlock >/dev/null; vault_rundir
ok "next start: linked again" "$(kind "$W/Dict/eng")$(kind "$W/Offgrid/maps/ffm")$(cat "$W/Dict/history")" "linklinkeng|shelter"

# ---------------------------------------------------------------- turning off, with a copy that fails first
cp() { return 1; }
echo off > "$W/Security/request"; vault_request "$RUN/vfs"
unset -f cp
ok "off, the copy failed: still encrypted, the packs on the drive" "$(kind "$P/vault.enc")$(sum "$P/packs/Dict/eng/entries")" "file$ENG"
vault_rundir
ok "off, the copy failed: the next start links them again" "$(kind "$W/Dict/eng")$(kind "$W/Offgrid/maps/ffm")" linklink
echo off > "$W/Security/request"; vault_request "$RUN/vfs"
ok "off: decrypted" "$(kind "$P/vault.enc")$(cat "$P/vfs/app_card/PALM/Dict/history")" "noneeng|shelter"
ok "off: the dictionary is a plain folder in vfs again, whole" "$(kind "$V/Dict/eng")$(sum "$V/Dict/eng/entries")" "dir$ENG"
ok "off: the map too" "$(kind "$V/Offgrid/maps/ffm")$(sum "$V/Offgrid/maps/ffm/l0.dat")" "dir$FFM"
ok "off: no link on the drive (FAT)" "$(links "$P")" 0
ok "off: a name in both places: both kept" "$(cat "$V/Dict/dup/info")$(cat "$P/packs/Dict/dup/info")" ramdrive
ok "off: only that one left in pumpkin/packs" "$(cd "$P/packs" && find . | sort | tr '\n' ' ')" ". ./Dict ./Dict/dup ./Dict/dup/info "

# ---------------------------------------------------------------- turning on stopped half way: the next plain start takes them back
setup
touch "$T/cancel"; export VUI_CANCEL=$T/cancel
on
unset VUI_CANCEL
ok "on, cancelled: not encrypted, the packs whole on the drive" "$(kind "$P/vault.enc")$(sum "$P/packs/Dict/eng/entries")" "none$ENG"
ok "on, cancelled: the Palm data untouched" "$(cat "$V/Dict/history")$(kind "$V/Offgrid/points")" "eng|shelterfile"
mkdir -p "$P/packs/Dict/.eng.work"   # dict.sh's work files, cut short
vault_packs_home
ok "plain start: the packs back in vfs, whole" "$(kind "$V/Dict/eng")$(sum "$V/Dict/eng/entries")$(sum "$V/Offgrid/maps/ffm/l0.dat")" "dir$ENG$FFM"
ok "plain start: pumpkin/packs gone (work files too)" "$(kind "$P/packs")" none
ok "plain start: nothing to do the next time" "$(vault_packs_home; kind "$P/packs")$(kind "$V/Dict/eng")" nonedir

# ---------------------------------------------------------------- a move that fails: the pack stays, and is encrypted with the rest
setup
mv() { case $1 in */vfs/app_card/PALM/*) return 1;; esac; command mv "$@"; }   # only the moves of the packs fail
on
unset -f mv
ok "move fails: the packs still in place until encrypted" "$(kind "$P/packs/Dict/eng")" none
ok "move fails: the dictionary is in the vault instead (nothing lost)" "$(tar tf "$P/vault.enc" | grep -cE 'Dict/eng/entries$|maps/ffm/l0.dat$')" 2
mkdir -p "$T/chk"; tar xf "$P/vault.enc" -C "$T/chk"
ok "move fails: whole in the vault" "$(sum "$T/chk/app_card/PALM/Dict/eng/entries")" "$ENG"
ok "move fails: logged without names" "$(grep -c 'a move failed' "$P/vault.log")|$(grep -cE 'eng|ffm' "$P/vault.log")" "2|0"

# ---------------------------------------------------------------- a name taken in pumpkin/packs
setup
mkdir -p "$P/packs/Dict/eng"; echo other > "$P/packs/Dict/eng/info"
vault_packs_out
ok "name taken: the pack stays in vfs, whole" "$(sum "$V/Dict/eng/entries")" "$ENG"
ok "name taken: the other one untouched" "$(cat "$P/packs/Dict/eng/info")$(kind "$P/packs/Dict/eng/entries")" othernone
ok "name taken: the map still moves" "$(kind "$V/Offgrid/maps/ffm")$(kind "$P/packs/Offgrid/maps/ffm")" nonedir

# ---------------------------------------------------------------- pumpkin/packs on another file system: no copying, nothing moves
setup
mkdir -p "$T/fbin"; printf '#!/bin/sh\nfor a; do p=$a; done\ncase $p in */packs*) m=/other;; *) m=/mnt/us;; esac\necho "Filesystem 1024-blocks Used Available Capacity Mounted on"\necho "/dev/x 100 1 99 1%% $m"\n' > "$T/fbin/df"; chmod +x "$T/fbin/df"
OPATH=$PATH; PATH=$T/fbin:$PATH
vault_packs_out
PATH=$OPATH
ok "another drive: nothing moved" "$(kind "$V/Dict/eng")$(kind "$V/Offgrid/maps/ffm")$(ls "$P/packs/Dict" 2>/dev/null | wc -l | tr -d ' ')" dirdir0

cd /; rm -rf "$T"
echo "$((n - fail)) of $n ok"
[ $fail = 0 ]
