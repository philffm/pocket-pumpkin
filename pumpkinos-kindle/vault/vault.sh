# vault.sh: the Palm data encryption, sourced by run.sh (kindle-palmos). See docs/ENCRYPTION.md.
#
# Off: Palm OS runs in pumpkin/ with its data in pumpkin/vfs, as always.
# On:  pumpkin/vault.enc holds vfs/app_storage, vfs/app_card and nextcloud.conf, encrypted. At start the passphrase
#      opens it into RAM ($RAM/run); Palm OS runs from there (programs linked from pumpkin/). The vault is written
#      again every 5 minutes when something changed, when the Kindle goes to sleep and when Palm OS exits.
#      Dictionary and map packs stay on the drive, in pumpkin/packs (vault_packs_link below). The texts of the kept Wiki
#      articles are encrypted one by one into pumpkin/private/wiki by wiki.sh, with a key of their own kept in the vault.
# Home (menu > Encryption) asks for changes with PALM/Security/request ("on", "change" or "off") and closes
# Palm OS; run.sh then calls vault_request and starts Palm OS again.

P=$(pwd)                       # pumpkin/ on the Kindle drive
VAULT="$P/vault.enc"
RAM=/tmp/palmvault
KEY="$RAM/key"
RUN="$RAM/run"
VB="$P/bin/vault"
VUI="$P/bin/vaultui"
CONF_PLAIN=/mnt/us/nextcloud.conf   # the name of the account file inside the encrypted archive stays this (older versions can open it)
ACC_PLAIN=/mnt/us/accounts      # the folder of accounts (0.83): inside the vault it is vfs/accounts
CONF_NEW=/mnt/us/sync.conf         # the account file since 0.82.4, on the drive
plain_conf() { if [ -f "$CONF_NEW" ]; then echo "$CONF_NEW"; else echo "$CONF_PLAIN"; fi; }

vlog() { echo "$(date '+%F %T') $*" >> "$P/vault.log"; }
# vault.enc.prev: the vault before the last save (vault_seal). Between the two renames of a save only it is there.
encrypted() { [ -f "$VAULT" ] || [ -f "$VAULT.prev" ]; }
# the error lines of tar or cp (they name databases and folders) never go to the drive: only how many, and why
vault_errs() {   # vault_errs FILE WHAT
  [ -s "$1" ] && vlog "$2: $(wc -l < "$1" | tr -d ' ') error lines (names left out): $(sed -e 's/.*: //' -e "s/'[^']*'/'-'/g" -e 's/"[^"]*"/"-"/g' -e 's#/[^ ]*#/-#g' "$1" | sort | uniq | head -n 3 | tr '\n' ';')"
  rm -f "$1"; return 0
}
vault_kb() { if [ -f "$1" ]; then echo $(( $(wc -c < "$1") / 1024 )); else echo 0; fi; }
vault_count() { ls -lAR "$@" 2>/dev/null | awk '/^-/ { n++; s += $5 } END { print n + 0, s + 0 }'; }   # files and bytes in folders

# the run directory in RAM: programs linked from pumpkin/, data from the vault
vault_rundir() {
  mkdir -p "$RUN/vfs"
  chmod 700 "$RAM"
  mkdir -p "$P/audio" "$P/bluetooth"
  # also the data files the helpers read from where they run: wiki.sh the survival lists, shelf.sh its shelf.conf
  for f in bin script licenses pumpkin VERSION sounds audio bluetooth "$P"/*.sh "$P"/*.awk "$P"/*.lua "$P"/survival-*.txt shelf.conf ride lib; do f=${f##*/}; [ -e "$P/$f" ] && ln -sfn "$P/$f" "$RUN/$f"; done
  ln -sfn "$P/vfs/app_install" "$RUN/vfs/app_install"
  vault_packs_link
}

# Packs: Dict's dictionaries and Offgrid's maps are big, public and can be fetched again, so with encryption on they stay
# out of the vault and out of RAM, in pumpkin/packs/<folder>/<id> on the drive, and the RAM copy links each one
# (PALM/Dict/<id> -> pumpkin/packs/Dict/<id>). The drive's FAT holds no links: with encryption off they are plain folders
# in vfs, as always. What else is in those folders (Dict's history and words) stays in the vault. See docs/ENCRYPTION.md.
PACK_DIRS="Dict Offgrid/maps"   # the PALM folders whose sub-folders are packs
mountof() { df -P "$1" 2>/dev/null | awk 'NR == 2 { print $NF }'; }
samefs() { a=$(mountof "$1"); [ -n "$a" ] && [ "$a" = "$(mountof "$2")" ]; }

vault_packs_link() {   # encryption on, at every start: link the packs on the drive into $RUN; drop links whose pack is gone
  [ -d "$RUN/vfs/app_card/PALM" ] || return 0   # the vault is not open yet: nothing to link into
  for rel in $PACK_DIRS; do
    pal=$RUN/vfs/app_card/PALM/$rel
    # a link to nothing would end PumpkinOS's listing of the whole folder (VFS readdir stops where stat fails)
    for l in "$pal"/*; do [ -h "$l" ] && [ ! -d "$l" ] && rm -f "$l"; done
    for d in "$P/packs/$rel"/*; do
      [ -d "$d" ] && [ ! -h "$d" ] || continue
      id=${d##*/}
      [ -e "$pal/$id" ] || [ -h "$pal/$id" ] || { mkdir -p "$pal" && ln -s "$d" "$pal/$id"; }   # a folder of that name in the vault wins
    done
  done
  return 0
}

vault_packs_unlink() {   # turning off: the links go before the copy back to the drive (FAT takes no links)
  for rel in $PACK_DIRS; do for l in "$1/app_card/PALM/$rel"/*; do [ -h "$l" ] && rm -f "$l"; done; done
  return 0
}

# turning on: whole packs (with their info file) in pumpkin/vfs move to pumpkin/packs, before anything is measured, copied
# into RAM or wiped. Only by a rename on the same drive; anything else (another file system, a name taken) leaves the pack
# where it is, and it is encrypted with the rest as before.
vault_packs_out() {
  for rel in $PACK_DIRS; do
    for d in "$P/vfs/app_card/PALM/$rel"/*; do
      [ -d "$d" ] && [ ! -h "$d" ] && [ -f "$d/info" ] || continue
      st=$P/packs/$rel id=${d##*/}
      mkdir -p "$st" || return 0
      samefs "$d" "$st" || { vlog "packs: pumpkin/packs is on another drive, the packs stay in the vault"; return 0; }
      if [ -e "$st/$id" ] || [ -h "$st/$id" ]; then vlog "packs: a pack of that name is in pumpkin/packs already, this one stays in the vault"; continue; fi
      mv "$d" "$st/$id" 2>>"$P/vault.log" || vlog "packs: a move failed, the pack stays in the vault"
    done
  done
  return 0
}

# encryption off, at every start: what is in pumpkin/packs goes back into vfs (after turning off, or when turning on
# stopped half way), by a rename, never over a folder that is there; then the empty folders and work files left go
vault_packs_home() {
  [ -d "$P/packs" ] || return 0
  for rel in $PACK_DIRS; do
    st=$P/packs/$rel pal=$P/vfs/app_card/PALM/$rel
    for d in "$st"/*; do
      [ -d "$d" ] && [ ! -h "$d" ] || continue
      id=${d##*/}
      mkdir -p "$pal" || continue
      samefs "$d" "$pal" || continue
      if [ -e "$pal/$id" ] || [ -h "$pal/$id" ]; then vlog "packs: a pack is in vfs and in pumpkin/packs, both kept"; continue; fi
      mv "$d" "$pal/$id" 2>>"$P/vault.log" || vlog "packs: a move back failed, the pack stays in pumpkin/packs"
    done
    rm -rf "$st"/.[!.]* 2>/dev/null   # work files of dict.sh and maps.sh cut short (they are not running now)
    rmdir "$st" 2>/dev/null; case $rel in */*) rmdir "$P/packs/${rel%/*}" 2>/dev/null;; esac
  done
  rmdir "$P/packs" 2>/dev/null
  return 0
}

# Apps on the drive (off unless the file pumpkin/appsout exists; docs/ENCRYPTION.md "Apps on the drive"). With encryption on,
# the database folders of the public apps (the code and pictures of the package's and Shelf's apps, the same bytes for
# everybody) can stay plain on the drive in pumpkin/apps/<folder> and the RAM copy links them, like the packs. A folder
# moves only if its PumpkinOS header (storage.c StoWriteHeader: ftype=3 a resource database, type='appl', attributes with
# dmHdrAttrResDB) says it is an app AND its name is in APPS_PUBLIC; every data database (records, preferences, files)
# stays in the vault. PumpkinOS writes only its header and lock files into an app's folder; through the link they go to
# the drive. It cannot delete a database through a link (rmdir fails on it, then mkdir fails: "File exists"), so before
# Palm OS installs a new version from vfs/app_install the folder comes back into RAM (vault_apps_link), and Shelf's
# "unstale" drops the link of an app it removes or updates (shelf.sh unstale_link).
# APPS_PUBLIC: the folder names (PumpkinOS StoEscapeName) of the .prc files of type 'appl' in the package and store/apps,
# made by tools/apps_public.sh (tools/vault_apps_test.sh fails when it is out of date).
APPS_PUBLIC="2048_32303438 Accounts_4163636F756E7473 Address_Book_4164647265737320426F6F6B AtlasQuiz_41746C61735175697A Bluesky_426C7565736B79 Body_426F6479 Calculator_43616C63756C61746F72 Cards_4361726473 Claude_436C61756465 Clock_436C6F636B Command_436F6D6D616E64 Crates_437261746573 Create_437265617465 Create_YALT_4372656174652059414C54 Date_Book_4461746520426F6F6B Deck_4465636B Departures_44657061727475726573 Dict_44696374 Elements_456C656D656E7473 Emergency_456D657267656E6379 Expense_457870656E7365 Family_46616D696C79 Four_in_a_Row_466F757220696E206120526F77 FreeCell_4672656543656C6C Games_47616D6573 Graffiti_4772616666697469 Highlights_486967686C6967687473 Home_486F6D65 Home_Control_486F6D6520436F6E74726F6C Intro_496E74726F Knowledge_4B6E6F776C65646765 Launcher_4C61756E63686572 Lights_Out_4C6967687473204F7574 Listen_4C697374656E Lock_4C6F636B Mahjong_4D61686A6F6E67 Mail_4D61696C Mainhattan_4D61696E68617474616E Mastodon_4D6173746F646F6E Memo_Pad_4D656D6F20506164 Mental_Math_4D656E74616C204D617468 Mesh_4D657368 MineHunt_4D696E6548756E74 Monitor_4D6F6E69746F72 News_4E657773 Nextcloud_4E657874636C6F7564 Nonogram_4E6F6E6F6772616D Note_Pad_4E6F746520506164 Offgrid_4F666667726964 Phone_50686F6E65 Preferences_507265666572656E636573 Puzzles_50757A7A6C6573 Reader_526561646572 Ride_52696465 Search_536561726368 Shelf_5368656C66 Sudoku_5375646F6B75 Synergy_53796E65726779 System_53797374656D Tailscale_5461696C7363616C65 To_Do_List_546F20446F204C697374 Today_546F646179 Travel_54726176656C Type_54797065 Vexed_5665786564 Wiki_57696B69"
# APPS_KEEP: public, but without them there is no way back (no launcher, no Software update, no Encryption menu, no PIN
# screen, no Shelf) if pumpkin/apps is lost: they stay in the vault (~0.8 MB)
APPS_KEEP="Home_486F6D65 System_53797374656D Shelf_5368656C66 Launcher_4C61756E63686572 Lock_4C6F636B"
APPS_OUT=$P/apps            # on the drive
APPS_GATE=$P/appsout        # the switch: absent = apps stay in the vault (as before)

vault_prc_esc() {   # the folder name PumpkinOS gives the database in a .prc/.pdb (its name: the first 32 bytes)
  od -An -v -tu1 -N32 "$1" 2>/dev/null | awk '{ for (i = 1; i <= NF; i++) b[n++] = $i } END {
    for (i = 0; i < n && i < 31 && b[i] != 0; i++) { c = b[i]
      p = p ((c >= 48 && c <= 57) || (c >= 65 && c <= 90) || (c >= 97 && c <= 122) ? sprintf("%c", c) : "_"); h = h sprintf("%02X", c) }
    if (i > 0) print p "_" h }'
}
vault_app_public() {   # folder: an app of the public list, by its header, with nothing but plain files in it
  case " $APPS_PUBLIC " in *" ${1##*/} "*) ;; *) return 1;; esac
  case " $APPS_KEEP " in *" ${1##*/} "*) return 1;; esac
  [ -f "$1/header" ] && [ ! -h "$1/header" ] || return 1
  awk -F= -v q="'" '$1 == "ftype" { f = $2 } $1 == "type" { t = $2 } $1 == "attributes" { a = $2 }
    END { exit !(f == 3 && t == q "appl" q && a % 2 == 1) }' "$1/header" || return 1
  for _e in "$1"/* "$1"/.[!.]*; do [ -e "$_e" ] || [ -h "$_e" ] || continue; [ -f "$_e" ] && [ ! -h "$_e" ] || return 1; done
  return 0
}
vault_apps_pending() {   # the folder names of what Palm OS installs from vfs/app_install at this start ("?" for a name not read)
  for _f in "$P/vfs/app_install"/*; do [ -f "$_f" ] || continue; _e=$(vault_prc_esc "$_f"); echo "${_e:-?}"; done
}
vault_dirsum() { (cd "$1" && for _f in * .[!.]*; do [ -f "$_f" ] && [ "$_f" != lock ] && echo "$_f $(cksum < "$_f")"; done); }   # (lock: PumpkinOS's open count)

# encryption on, at every start, before Palm OS (run.sh, after vfs/app_install is filled): tidy the links, bring back into
# RAM what is about to be installed again, link the folders on the drive, then (only with pumpkin/appsout) move apps out
vault_apps_link() {
  _A=$RUN/vfs/app_storage
  [ -d "$_A" ] || return 0
  rm -rf "$_A"/.out-* "$_A"/.in-* "$APPS_OUT"/.new-* 2>/dev/null   # left by a start that was cut short
  # a link to nothing would end PumpkinOS's listing of every database (VFS readdir stops where stat fails); a link to a
  # folder without its header is a database deleted through the link: its mkdir would fail
  for _l in "$_A"/*; do
    [ -h "$_l" ] || continue
    [ -d "$_l" ] && [ -f "$_l/header" ] && continue
    _t=$(readlink "$_l"); rm -f "$_l"
    case $_t in "$APPS_OUT"/*) rmdir "$_t" 2>/dev/null;; esac
  done
  _pend=" $(vault_apps_pending | tr '\n' ' ') "
  # a file in app_install whose name could not be read: every linked app counts as about to be installed (safe side)
  case $_pend in *" ? "*) _pend=" $(for _l in "$_A"/*; do [ -h "$_l" ] && echo "${_l##*/}"; done | tr '\n' ' ') ? ";; esac
  # what Palm OS installs again now must be a real folder in RAM (it deletes the old one first)
  for _n in $_pend; do
    [ "$_n" = "?" ] && continue
    if [ -h "$_A/$_n" ]; then
      rm -f "$_A/$_n"
      if cp -R "$APPS_OUT/$_n" "$_A/.in-$_n" 2>>"$P/vault.log" && mv "$_A/.in-$_n" "$_A/$_n"; then rm -rf "$APPS_OUT/$_n"
      else rm -rf "$_A/.in-$_n"; vlog "apps: an app could not be copied back into RAM, it stays on the drive (linked at the next start)"; fi
    elif [ -d "$APPS_OUT/$_n" ]; then
      rm -rf "$APPS_OUT/$_n"   # not linked: the old version's code, it is installed again from the .prc
    fi
  done
  # folders on the drive: linked where the RAM copy has nothing of that name (a folder in the vault wins)
  for _d in "$APPS_OUT"/*; do
    [ -d "$_d" ] && [ ! -h "$_d" ] || continue
    _n=${_d##*/}
    [ -e "$_A/$_n" ] || [ -h "$_A/$_n" ] && continue
    if vault_app_public "$_d"; then ln -s "$_d" "$_A/$_n"; else vlog "apps: a folder in pumpkin/apps is not a public app, not linked"; fi
  done
  [ -f "$APPS_GATE" ] || return 0
  case $_pend in *" ? "*) return 0;; esac   # not now: what Palm OS installs is not known
  mkdir -p "$APPS_OUT" || return 0
  _moved=0 _failed=0
  for _d in "$_A"/*; do
    [ -d "$_d" ] && [ ! -h "$_d" ] || continue
    _n=${_d##*/}
    case $_pend in *" $_n "*) continue;; esac
    vault_app_public "$_d" || continue
    _need=$(( $(du -sk "$_d" | awk '{print $1}') + 1024 ))
    _free=$(df -k "$APPS_OUT" 2>/dev/null | awk 'NR == 2 { print $4 }')
    [ -n "$_free" ] && [ "$_free" -gt "$_need" ] || { vlog "apps: not enough room on the drive, the apps stay in the vault"; break; }
    # the same app on the drive already (a start cut short after the copy): used as it is. Another one of that name (kept
    # when encryption was turned off): moved to pumpkin/stale, never overwritten
    if [ -d "$APPS_OUT/$_n" ] && [ ! -h "$APPS_OUT/$_n" ] && [ "$(vault_dirsum "$_d")" = "$(vault_dirsum "$APPS_OUT/$_n")" ]; then
      _ok=1
    else
      if [ -e "$APPS_OUT/$_n" ] || [ -h "$APPS_OUT/$_n" ]; then
        mkdir -p "$P/stale"; _to=$P/stale/$_n; _k=0
        while [ -e "$_to" ] || [ -h "$_to" ]; do _k=$((_k + 1)); _to=$P/stale/$_n-$_k; done
        mv "$APPS_OUT/$_n" "$_to" 2>>"$P/vault.log" && vlog "apps: an older copy in pumpkin/apps moved to pumpkin/stale" || { _failed=$((_failed + 1)); continue; }
      fi
      # a copy (RAM to the drive), checked file by file, then put in place by a rename; only then the RAM folder goes
      _ok=0
      cp -R "$_d" "$APPS_OUT/.new-$_n" 2>>"$P/vault.log" && [ "$(vault_dirsum "$_d")" = "$(vault_dirsum "$APPS_OUT/.new-$_n")" ] &&
        mv "$APPS_OUT/.new-$_n" "$APPS_OUT/$_n" && _ok=1
    fi
    if [ $_ok = 1 ]; then
      if mv "$_d" "$_A/.out-$_n"; then
        if ln -s "$APPS_OUT/$_n" "$_d"; then rm -rf "$_A/.out-$_n"; _moved=$((_moved + 1)); else mv "$_A/.out-$_n" "$_d"; _failed=$((_failed + 1)); fi
      fi
    else
      rm -rf "$APPS_OUT/.new-$_n"; _failed=$((_failed + 1))
    fi
  done
  [ $_moved = 0 ] || vlog "apps: $_moved moved to pumpkin/apps"
  [ $_failed = 0 ] || vlog "apps: $_failed could not be copied to the drive, they stay in the vault"
  return 0
}

vault_apps_unlink() {   # turning off: the links go before the copy back to the drive (FAT takes no links)
  for _l in "$1/app_storage"/*; do [ -h "$_l" ] && rm -f "$_l"; done
  return 0
}

# turning on (only with pumpkin/appsout): the public apps' folders in pumpkin/vfs move to pumpkin/apps by a rename, before
# anything is measured, copied into RAM or wiped (as the packs); anything else leaves them in vfs, encrypted with the rest
vault_apps_out() {
  [ -f "$APPS_GATE" ] || return 0
  _pend=" $(vault_apps_pending | tr '\n' ' ') "
  case $_pend in *" ? "*) return 0;; esac
  for _d in "$P/vfs/app_storage"/*; do
    [ -d "$_d" ] && [ ! -h "$_d" ] || continue
    _n=${_d##*/}
    case $_pend in *" $_n "*) continue;; esac
    vault_app_public "$_d" || continue
    mkdir -p "$APPS_OUT" || return 0
    samefs "$_d" "$APPS_OUT" || { vlog "apps: pumpkin/apps is on another drive, the apps stay in the vault"; return 0; }
    if [ -e "$APPS_OUT/$_n" ] || [ -h "$APPS_OUT/$_n" ]; then vlog "apps: a folder of that name is in pumpkin/apps already, this app stays in the vault"; continue; fi
    mv "$_d" "$APPS_OUT/$_n" 2>>"$P/vault.log" || vlog "apps: a move failed, the app stays in the vault"
  done
  return 0
}

# encryption off, at every start (and after turning off): what is in pumpkin/apps goes back into vfs/app_storage by a
# rename, never over a folder that is there (both are kept)
vault_apps_home() {
  [ -d "$APPS_OUT" ] || return 0
  rm -rf "$APPS_OUT"/.new-* 2>/dev/null
  for _d in "$APPS_OUT"/*; do
    [ -d "$_d" ] && [ ! -h "$_d" ] || continue
    _n=${_d##*/}
    mkdir -p "$P/vfs/app_storage" || continue
    samefs "$_d" "$P/vfs/app_storage" || continue
    if [ -e "$P/vfs/app_storage/$_n" ] || [ -h "$P/vfs/app_storage/$_n" ]; then vlog "apps: an app is in vfs and in pumpkin/apps, both kept"; continue; fi
    mv "$_d" "$P/vfs/app_storage/$_n" 2>>"$P/vault.log" || vlog "apps: a move back failed, the app stays in pumpkin/apps"
  done
  rmdir "$APPS_OUT" 2>/dev/null
  return 0
}

# The unlocked copy lives in a RAM disk of its own (tmpfs at $RAM): /tmp on the Kindle is small and fixed in size.
# Since KPV2 vault seal and open work in 1 MiB chunks, so the data has to fit once (not two or three times). The RAM disk may take
# what is available now, minus a reserve of 40 MB for Palm OS and the Kindle. It only uses what it holds. need: KB of data.
vault_room() {
  need=$1
  avail=$(awk '/^MemAvailable:/ {print $2}' /proc/meminfo)
  [ -n "$avail" ] || avail=$(awk '/^(MemFree|Cached):/ {s += $2} END {print s + 0}' /proc/meminfo)
  cap=$((avail - 40960))
  ROOM_MSG="The data needs $((need / 1024 + 1)) MB in memory and 40 MB must stay free for the system. $((avail / 1024)) MB are free."
  vlog "room: need ${need} KB, available ${avail} KB, RAM disk limit ${cap} KB"
  [ "$cap" -gt $((need + 8192)) ] || return 1
  mkdir -p "$RAM"
  if ! grep -q " $RAM tmpfs " /proc/mounts; then
    mount -t tmpfs -o "size=${cap}k,mode=0700" tmpfs "$RAM" 2>>"$P/vault.log" || {
      # no RAM disk of its own: fall back to /tmp if it is big enough
      free=$(df -k /tmp | awk 'NR==2 {print $4}')
      [ -n "$free" ] && [ "$free" -gt $((need + 4096)) ] || return 1
    }
  fi
  return 0
}

vault_umount() { grep -q " $RAM tmpfs " /proc/mounts && umount "$RAM" 2>/dev/null; rmdir "$RAM" 2>/dev/null; true; }

# ---------------------------------------------------------------- opening
# vault_open_into FILE: unpack FILE with the passphrase in $pass into $RUN/vfs. VRC: vault open's exit code (0 opened,
# 2 wrong passphrase, or the first MiB damaged: the format cannot tell them apart; 3 damaged or cut off after that;
# 1 not a vault, unreadable, ...), TRC: tar's. 0 only when both are 0 and the key was written.
vault_open_into() {
  rm -f "$KEY" "$RAM/open.rc"
  rm -rf "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$RUN/vfs/nextcloud.conf" "$RUN/vfs/accounts" "$RUN/vfs/sync.conf"
  { printf '%s\n' "$pass" | "$VB" open "$1" "$KEY" 2>>"$P/vault.log"; echo $? > "$RAM/open.rc"; } | tar xf - -C "$RUN/vfs" 2>"$RAM/tar.err"
  TRC=$?
  VRC=$(cat "$RAM/open.rc" 2>/dev/null); VRC=${VRC:-1}; rm -f "$RAM/open.rc"
  vault_errs "$RAM/tar.err" "unlock: tar"
  [ "$VRC" = 0 ] && [ "$TRC" = 0 ] && [ -s "$KEY" ]
}
vault_aside() {   # a free name for keeping a damaged vault: vault.enc.damaged, vault.enc.damaged-1, ...
  _d=$VAULT.damaged; _k=0
  while [ -e "$_d" ]; do _k=$((_k + 1)); _d=$VAULT.damaged-$_k; done
  echo "$_d"
}
vault_opened() {   # unlocked: System's note of a failed save, what a run that ended left
  pass=""
  _sec=$RUN/vfs/app_card/PALM/Security
  rm -f "$_sec/sealfail"   # (a copy sealed in by an earlier run)
  [ -f "$P/vault.warn" ] && mkdir -p "$_sec" && cp "$P/vault.warn" "$_sec/sealfail"
  rm -rf "${RAM:?}/seal.lock"; rm -f "$VAULT".new.* "$RAM"/tar.rc.* "$RAM"/sealing.* 2>/dev/null   # nothing saves now
  "$VUI" msg "Unlocking" "Your data is opened in the Kindle's memory only, never written to the drive unencrypted." 90
  touch "$RAM/sealed"
  vlog "unlocked"
}

vault_try_prev() {   # vault.enc did not open: the copy of the save before, with the same passphrase. 0: opened (and in place)
  [ -f "$VAULT.prev" ] || return 1
  "$VUI" msg "Vault file is damaged" "pumpkin/vault.enc cannot be opened: it is damaged or cut off. Trying the copy of the save before (vault.enc.prev). Nothing is deleted." -1
  sleep 6
  vault_open_into "$VAULT.prev" || { vlog "unlock: the previous copy did not open either (vault $VRC, tar $TRC)"; return 1; }
  _d=$(vault_aside)
  if mv "$VAULT" "$_d" && mv "$VAULT.prev" "$VAULT"; then vlog "unlock: opened the previous copy; the damaged file is kept as ${_d##*/}"
  else vlog "unlock: opened the previous copy; renaming the files failed"; fi
  "$VUI" msg "Previous copy opened" "Your data is from the save before the last one: changes of the last minutes may be missing. The damaged file is kept as pumpkin/${_d##*/}: delete it when all is well." -1
  sleep 10
  return 0
}

vault_unlock() {   # 0: data in $RUN, key in $KEY. 1: cancelled
  tries=0; wait=0; _seen=
  msg=""; [ -f "$P/vault.warn" ] && msg="The last save failed ($(cut -c1-16 "$P/vault.warn")): changes after the save before may be missing."
  size=$(vault_kb "$VAULT")
  if ! vault_room "$size"; then
    "$VUI" msg "Not enough memory" "$ROOM_MSG Restart the Kindle and try again." -1
    vlog "unlock: not enough room in /tmp for ${size} KB"; sleep 10; return 1
  fi
  vault_rundir
  while :; do
    pass=$("$VUI" unlock -m "$msg" -w "$wait") || { vlog "unlock cancelled"; return 1; }
    "$VUI" msg "Unlocking" "Checking your passphrase. This takes a few seconds." 30
    if vault_open_into "$VAULT"; then vault_opened; return 0; fi
    # a wrong passphrase for vault.enc; once it was seen damaged, it may be the old passphrase of vault.enc.prev (a change just before)
    if [ "$VRC" = 2 ] && [ -n "$_seen" ] && vault_try_prev; then vault_opened; return 0; fi
    if [ "$VRC" = 2 ]; then
      tries=$((tries + 1))
      wait=0; [ $tries -ge 3 ] && wait=$((4 << (tries - 3))); [ $wait -gt 300 ] && wait=300
      msg="Wrong passphrase ($tries tries)."
      vlog "unlock: wrong passphrase ($tries)"
      continue
    fi
    # not the passphrase: vault.enc is damaged or cut off (VRC 1 or 3), or the archive in it is not whole (TRC)
    vlog "unlock: vault.enc could not be opened (vault $VRC, tar $TRC)"
    _bad=$VRC/$TRC; _seen=1
    if [ -f "$VAULT.prev" ]; then
      if vault_try_prev; then vault_opened; return 0; fi
      msg="vault.enc is damaged, and this passphrase does not open the previous copy either. If you changed the passphrase just now, try the old one. Nothing was deleted."
    else
      msg="The vault file is damaged and there is no previous copy. Nothing was deleted (see pumpkin/vault.log)."
    fi
    # it decrypted (every tag checked out) but the archive in it ends early: what it holds is better than nothing, but
    # only with a copy of the file kept (later saves replace vault.enc)
    case $_bad in
      0/*)
        if vault_open_into "$VAULT" || { [ "$VRC" = 0 ] && [ -s "$KEY" ]; }; then
          _d=$(vault_aside)
          if cp "$VAULT" "$_d"; then
            vlog "unlock: the archive in vault.enc is not whole; opened what it holds, a copy is kept as ${_d##*/}"
            "$VUI" msg "Some data is missing" "The encrypted data opened, but its archive ends early: some of it could not be unpacked. A copy of the file is kept as pumpkin/${_d##*/}." -1
            sleep 10
            vault_opened; return 0
          fi
          rm -f "$_d" "$KEY"; vlog "unlock: no room for a copy of vault.enc, not opened"
          msg="The archive in vault.enc ends early, and there is no room on the drive for a copy of it. Nothing was changed."
        fi ;;
    esac
  done
}

# ---------------------------------------------------------------- saving
# A save writes vault.enc.new.<pid> (vault seal: .tmp first, fsync, rename), and only when tar AND vault seal both ended
# well: vault.enc -> vault.enc.prev, vault.enc.new.<pid> -> vault.enc. One save at a time: the saver, the sleep hook (run.sh)
# and exit can meet, so a lock folder in the RAM disk ($RAM/seal.lock/pid). A lock whose owner is gone, with no vault seal
# of ours still running, is taken over. $(exec sh -c 'echo $PPID'): the pid of this (sub)shell ($$ is run.sh's in all of them).
vault_lock() {   # vault_lock SECONDS: 0 when this shell ($_me) holds the lock; 1 when it is still taken after SECONDS
  _lw=0
  while ! mkdir "$RAM/seal.lock" 2>/dev/null; do
    _lo=$(cat "$RAM/seal.lock/pid" 2>/dev/null)
    if { [ -n "$_lo" ] && ! kill -0 "$_lo" 2>/dev/null; } || { [ -z "$_lo" ] && [ "$_lw" -ge 2 ]; }; then
      if ! pgrep -f "seal $KEY $VAULT.new" >/dev/null 2>&1; then vlog "seal: took over a lock left by a save that ended"; rm -rf "${RAM:?}/seal.lock"; continue; fi
    fi
    [ "$_lw" -ge "$1" ] && return 1
    sleep 1; _lw=$((_lw + 1))
  done
  echo "$_me" > "$RAM/seal.lock/pid"
}
vault_unlock_seal() { [ "$(cat "$RAM/seal.lock/pid" 2>/dev/null)" = "$_me" ] && rm -rf "${RAM:?}/seal.lock"; return 0; }

# a failed save is shown: pumpkin/vault.warn on the drive (the next unlock screen says it) and PALM/Security/sealfail in the
# RAM copy (for System). Both: one line "YYYY-MM-DD HH:MM:SS save failed: <reason>", no names. A save that works removes them.
vault_warn() {
  _w="$(date '+%F %T') save failed: $1"
  echo "$_w" > "$P/vault.warn" 2>/dev/null
  [ -d "$RUN/vfs/app_card/PALM" ] && mkdir -p "$RUN/vfs/app_card/PALM/Security" && echo "$_w" > "$RUN/vfs/app_card/PALM/Security/sealfail"
  return 0
}
vault_unwarn() { rm -f "$P/vault.warn" "$RUN/vfs/app_card/PALM/Security/sealfail"; }
vault_drive_free() { df -Pk "$P" 2>/dev/null | awk 'NR == 2 { print $4 }'; }

vault_seal1() {   # one try. SEAL_WHY: why not
  _new=$VAULT.new.$_me
  rm -f "$_new" "$_new.tmp" "$RAM/tar.rc.$_me"
  # room on the drive for one more whole copy (about the size of the last); short of it, the previous copy goes first
  _need=$(( $(vault_kb "$VAULT") + 1024 )); _free=$(vault_drive_free)
  if [ -n "$_free" ] && [ "$_free" -lt "$_need" ] && [ -f "$VAULT.prev" ]; then
    rm -f "$VAULT.prev"; vlog "seal: little room on the drive, the previous copy (vault.enc.prev) was deleted"; _free=$(vault_drive_free)
  fi
  if [ -n "$_free" ] && [ "$_free" -lt "$_need" ]; then SEAL_WHY="the drive is full"; vlog "seal: not enough room on the drive (${_free} KB free)"; return 1; fi
  touch "$RAM/sealing.$_me"   # when the data was read: "sealed" gets this time (wiki.sh and private.sh go by it)
  { (cd "$RUN/vfs" && tar cf - app_storage app_card $( [ -f nextcloud.conf ] && echo nextcloud.conf ) $( [ -d accounts ] && echo accounts )) 2>"$RAM/tar.err.$_me"
    echo $? > "$RAM/tar.rc.$_me"; } | "$VB" seal "$KEY" "$_new" 2>>"$P/vault.log"
  _vrc=$?
  _trc=$(cat "$RAM/tar.rc.$_me" 2>/dev/null); _trc=${_trc:-1}; rm -f "$RAM/tar.rc.$_me"
  vault_errs "$RAM/tar.err.$_me" "seal: tar"
  if [ "$_trc" != 0 ] || [ "$_vrc" != 0 ] || [ ! -s "$_new" ]; then
    rm -f "$_new" "$_new.tmp" "$RAM/sealing.$_me"
    if [ "$_trc" != 0 ]; then SEAL_WHY="the data could not be read"; vlog "seal: tar ended with $_trc, vault.enc not replaced"
    else
      SEAL_WHY="the drive could not be written"; _free=$(vault_drive_free)
      [ -n "$_free" ] && [ "$_free" -lt "$_need" ] && SEAL_WHY="the drive is full"
      vlog "seal: vault seal ended with $_vrc, vault.enc not replaced"
    fi
    return 1
  fi
  sync
  if [ -f "$VAULT" ] && ! mv -f "$VAULT" "$VAULT.prev"; then rm -f "$_new"; SEAL_WHY="the drive could not be written"; return 1; fi
  if ! mv -f "$_new" "$VAULT"; then
    mv -f "$VAULT.prev" "$VAULT"; rm -f "$_new"; SEAL_WHY="the drive could not be written"; vlog "seal: the rename failed"; return 1
  fi
  sync
  mv -f "$RAM/sealing.$_me" "$RAM/sealed" 2>/dev/null || touch "$RAM/sealed"
  return 0
}

vault_seal() {   # vault_seal [SECONDS]: write the vault from $RUN; wait up to SECONDS (default 120) for a save running. 0: saved
  [ -s "$KEY" ] && [ -d "$RUN/vfs/app_storage" ] || return 1
  _me=$(exec sh -c 'echo $PPID')
  if ! vault_lock "${1:-120}"; then
    [ "${1:-120}" = 0 ] && return 1   # the saver: another save is running now, that one will do
    vlog "seal: another save was still running, not saved"; vault_warn "another save did not end"; return 1
  fi
  vault_seal1; _st=$?
  if [ $_st != 0 ] && [ "$SEAL_WHY" = "the data could not be read" ]; then   # a database changed while it was read: once more
    sleep 1; vlog "seal: trying once more"; vault_seal1; _st=$?
  fi
  vault_unlock_seal
  if [ $_st = 0 ]; then vault_unwarn; return 0; fi
  vlog "seal FAILED"; vault_warn "$SEAL_WHY"; return 1
}

vault_saver() {   # every 5 minutes, when something changed. Stopped (kill), it ends a save it is in first
  _sv_stop=
  trap '_sv_stop=1' TERM
  while [ -z "$_sv_stop" ]; do
    sleep "${VAULT_EVERY:-300}" & _sv_sl=$!
    wait $_sv_sl; kill $_sv_sl 2>/dev/null
    [ -n "$_sv_stop" ] && break
    # pumpkin.log lives in the RAM disk and has no end: at about 60 MB an hour it filled the disk (2026-12-25), and Palm OS froze on a full one.
    # Palm OS does not append, so emptying it leaves a hole in front of the new lines: that costs no memory (du counts blocks, not size).
    [ -f "$RAM/pumpkin.log" ] && [ "$(du -k "$RAM/pumpkin.log" 2>/dev/null | cut -f1)" -gt 20000 ] && { : > "$RAM/pumpkin.log"; vlog "pumpkin.log was over 20 MB in the RAM disk: emptied"; }
    [ -n "$(find "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$RUN/vfs/accounts" -newer "$RAM/sealed" -type f 2>/dev/null | head -1)" ] && vault_seal 0 && vlog "saved"
  done
}

# pumpkin.log: with encryption on, Palm OS logs into the RAM disk (it names apps, databases and paths); on exit a copy
# without the storage lines, quoted names and paths goes to the drive (run.sh: PLOG, and MONLOG for monitor.sh)
vault_plog() { if encrypted && [ -s "$KEY" ] && [ -d "$RAM" ]; then echo "$RAM/pumpkin.log"; else echo "$P/pumpkin.log"; fi; }
vault_scrub() { grep -v ' I  *[0-9][0-9]* .* STOR: ' | sed -E -e 's/"[^"]*"/"-"/g' -e "s/'[^']*'/'-'/g" -e 's#(^|[ =(:<])/[^ ]*#\1/-#g'; }
vault_logs_out() {
  for _f in pumpkin.log previous-pumpkin.log died-pumpkin.log died-pumpkin-before.log; do
    [ -f "$RAM/$_f" ] && vault_scrub < "$RAM/$_f" > "$P/$_f" 2>/dev/null
  done
  [ -f "$RAM/died.log" ] && cat "$RAM/died.log" >> "$P/died.log" 2>/dev/null
  # where a crash happened (libkindle writes it in the folder Palm OS runs in): addresses only; the last one is kept
  [ -s "$RUN/crash.log" ] && cp "$RUN/crash.log" "$P/crash.log" 2>/dev/null && : > "$RUN/crash.log"
  rm -f "$RAM/died.log"; return 0
}

vault_close() {   # on exit: save, then wipe the RAM copy (kept if saving failed)
  encrypted && [ -d "$RUN" ] || return 0
  vault_logs_out
  if vault_seal || vault_seal; then rm -rf "${RAM:?}"/* "${RAM:?}"/.[!.]* 2>/dev/null; vault_umount; vlog "closed"
  else vlog "closing: could not save; the unlocked copy stays in $RUN until the Kindle restarts"; fi
}

# at a start, before the passphrase (no key in RAM, so nothing saves): a save cut off between its two renames leaves
# only vault.enc.prev: it becomes vault.enc again. What a cut-off save left goes.
vault_recover() {
  if [ ! -f "$VAULT" ] && [ -f "$VAULT.prev" ]; then
    mv "$VAULT.prev" "$VAULT" && vlog "start: vault.enc was missing (a save cut off): the previous copy is vault.enc again"
    echo "$(date '+%F %T') save failed: the last save was cut off" > "$P/vault.warn"
  fi
  rm -f "$VAULT".new.* "$VAULT.tmp" 2>/dev/null
  return 0
}

wipe_dir() {   # overwrite the files before deleting them (best effort: flash memory may keep old blocks)
  find "$1" -type f 2>/dev/null | while read -r f; do s=$(wc -c < "$f"); dd if=/dev/zero of="$f" bs=4096 count=$(( (s + 4095) / 4096 )) conv=notrunc 2>/dev/null; done
  rm -rf "$1"
}

# vault_check FILE: the passphrase in $pass opens FILE (every tag checked) and the archive in it lists to its end.
# CHECK_N: how many files (not folders) under app_storage/ and app_card/ it holds
vault_check() {
  rm -f "$RAM/check.key" "$RAM/check.rc" "$RAM/check.trc"
  CHECK_N=$( { printf '%s\n' "$pass" | "$VB" open "$1" "$RAM/check.key" 2>>"$P/vault.log"; echo $? > "$RAM/check.rc"; } |
    { tar tf - 2>/dev/null; echo $? > "$RAM/check.trc"; } | grep -v '/$' | grep -cE '^(\./)?app_(storage|card)/')
  _ck=1
  [ "$(cat "$RAM/check.rc" 2>/dev/null)" = 0 ] && [ "$(cat "$RAM/check.trc" 2>/dev/null)" = 0 ] && [ -s "$RAM/check.key" ] && _ck=0
  rm -f "$RAM/check.key" "$RAM/check.rc" "$RAM/check.trc"
  return $_ck
}

vault_on_fail() {   # vault_on_fail TEXT LOG: turning on stopped before anything on the drive was touched
  "$VUI" msg "Encryption failed" "$1 Nothing was changed." -1
  rm -f "$VAULT" "$VAULT.prev"; rm -rf "${RAM:?}"/*; vault_umount; vlog "on: $2, nothing changed"; sleep 8; return 0
}

vault_request() {   # handle a request from Home. 0: start Palm OS again, 1: leave
  dir=$1          # the vfs that ran: $P/vfs or $RUN/vfs
  req=$(cat "$dir/app_card/PALM/Security/request" 2>/dev/null)
  rm -f "$dir/app_card/PALM/Security/request"
  [ -n "$req" ] || return 1
  vlog "request: $req"
  case "$req" in
    on)
      encrypted && return 0
      vault_packs_out   # the dictionaries and maps stay on the drive (if this stops, vault_packs_home takes them back)
      vault_apps_out    # with pumpkin/appsout: the public apps too (vault_apps_home takes them back the same way)
      size=$(du -sk "$P/vfs/app_storage" "$P/vfs/app_card" 2>/dev/null | awk '{s += $1} END {print s + 0}')
      if ! vault_room "$size"; then
        "$VUI" msg "Not enough memory" "$ROOM_MSG Nothing was changed. Restarting the Kindle frees memory." -1
        sleep 10; return 0
      fi
      pass=$("$VUI" new) || return 0
      "$VUI" msg "Encrypting" "Palm OS closes, encrypts and starts again. Don't switch off the Kindle." 10
      vault_rundir
      # the older settings files of Mail, Phone, Mastodon ... become accounts first, so that they are encrypted with the rest
      ( ACC_DIR=$ACC_PLAIN; . "$P/syncconf.sh"; acc_take_all ) 2>>"$P/vault.log"
      printf '%s\n' "$pass" | "$VB" new "$KEY" 2>>"$P/vault.log" || { vault_on_fail "The key could not be made." "key failed"; return 0; }
      # the copy into RAM: every step checked, then the same files and bytes as on the drive
      pc=$(plain_conf)
      if ! cp -a "$P/vfs/app_storage" "$P/vfs/app_card" "$RUN/vfs/" 2>"$RAM/cp.err" || { [ -f "$pc" ] && ! cp "$pc" "$RUN/vfs/nextcloud.conf" 2>>"$RAM/cp.err"; } ||
         { [ -d "$ACC_PLAIN" ] && ! cp -a "$ACC_PLAIN" "$RUN/vfs/accounts" 2>>"$RAM/cp.err"; }; then
        vault_errs "$RAM/cp.err" "on: cp"; vault_on_fail "Copying the data into memory failed." "the copy into RAM failed"; return 0
      fi
      vault_errs "$RAM/cp.err" "on: cp"
      _a=$(vault_count "$P/vfs/app_storage" "$P/vfs/app_card"); _b=$(vault_count "$RUN/vfs/app_storage" "$RUN/vfs/app_card")
      _c=$( [ -d "$ACC_PLAIN" ] && vault_count "$ACC_PLAIN"); _d=$( [ -d "$ACC_PLAIN" ] && vault_count "$RUN/vfs/accounts")
      if [ "$_a" != "$_b" ] || [ "$_c" != "$_d" ]; then
        vlog "on: the copy in RAM differs (files and bytes: drive $_a, RAM $_b)"; vault_on_fail "The copy in memory is not the same as the data on the drive." "the copy differs"; return 0
      fi
      "$VUI" msg "Encrypting" "Writing the encrypted copy." 50
      vault_seal || { vault_on_fail "Writing the encrypted copy failed ($SEAL_WHY)." "seal failed"; return 0; }
      # check that the passphrase opens it and that it holds every file, before anything is deleted
      _n=$(find "$RUN/vfs/app_storage" "$RUN/vfs/app_card" ! -type d 2>/dev/null | wc -l | tr -d ' ')
      if ! vault_check "$VAULT" || [ "$CHECK_N" != "$_n" ]; then
        vlog "on: check failed (files: $_n in RAM, ${CHECK_N:-?} in the vault)"
        vault_on_fail "The check of the encrypted copy failed." "check failed"; return 0
      fi
      # a second encrypted copy of the old settings files (same passphrase), before they are overwritten: pumpkin/before-encryption.enc.
      # Open it with:  printf '%s\n' "$passphrase" | pumpkin/bin/vault open pumpkin/before-encryption.enc /tmp/k | tar xf - -C <folder>
      pre="$RAM/pre"; rm -rf "$pre"; mkdir -p "$pre/us" && chmod 700 "$pre"
      for f in $( ACC_DIR="$RUN/vfs/accounts"; . "$P/syncconf.sh"; acc_legacy_done ) "$CONF_PLAIN" "$CONF_NEW"; do [ -f "$f" ] && cp -p "$f" "$pre/us/"; done
      [ -d "$ACC_PLAIN" ] && cp -a "$ACC_PLAIN" "$pre/us/"
      if ( cd "$pre" && tar cf - us ) | "$VB" seal "$KEY" "$P/before-encryption.enc" 2>>"$P/vault.log"; then vlog "on: backup of the old settings files written"; else vlog "on: backup FAILED"; fi
      rm -rf "$pre"; pass=""
      "$VUI" msg "Encrypting" "Removing the unencrypted data from the drive." 80
      wipe_dir "$P/vfs/app_storage"; wipe_dir "$P/vfs/app_card"
      [ -f "$CONF_PLAIN" ] && wipe_dir "$CONF_PLAIN"
      [ -f "$CONF_NEW" ] && wipe_dir "$CONF_NEW"
      [ -d "$ACC_PLAIN" ] && wipe_dir "$ACC_PLAIN"
      # the old files of those services: only where the encrypted accounts hold the service now
      for f in $( ACC_DIR="$RUN/vfs/accounts"; . "$P/syncconf.sh"; acc_legacy_done ); do wipe_dir "$f"; done
      # the logs of the plain time name apps and databases: from now on only copies without names (vault_logs_out)
      for f in pumpkin.log previous-pumpkin.log died-pumpkin.log died-pumpkin-before.log; do
        [ -f "$P/$f" ] && vault_scrub < "$P/$f" > "$RAM/scrub" && cp "$RAM/scrub" "$P/$f"
      done; rm -f "$RAM/scrub"
      vlog "on: encrypted"
      return 0 ;;
    change|off)
      encrypted || return 0
      cur=$("$VUI" unlock -t "Current passphrase" -m "") || return 0
      printf '%s\n' "$cur" | "$VB" open "$VAULT" "$RAM/check.key" 2>>"$P/vault.log" >/dev/null; _rc=$?
      if [ $_rc != 0 ] || [ ! -s "$RAM/check.key" ]; then
        rm -f "$RAM/check.key"; cur=""
        if [ $_rc = 2 ]; then "$VUI" msg "Wrong passphrase" "Nothing was changed." -1
        else "$VUI" msg "Vault file is damaged" "pumpkin/vault.enc cannot be opened (see pumpkin/vault.log). Nothing was changed." -1; vlog "$req: vault.enc could not be opened ($_rc)"; fi
        sleep 5; return 0
      fi
      rm -f "$RAM/check.key"; cur=""
      if [ "$req" = change ]; then
        pass=$("$VUI" new) || return 0
        # the old key is kept until the new vault.enc opens with the new passphrase; any failure puts it back. The save moves
        # the old vault.enc (old passphrase) to vault.enc.prev, where it stays until the next save
        _why=
        rm -f "$RAM/new.key"
        if ! cp -p "$KEY" "$RAM/old.key"; then _why="the key could not be copied"
        elif ! printf '%s\n' "$pass" | "$VB" new "$RAM/new.key" 2>>"$P/vault.log" || ! mv -f "$RAM/new.key" "$KEY"; then _why="the new key could not be made"; cp -p "$RAM/old.key" "$KEY"
        elif ! vault_seal; then _why="saving failed: $SEAL_WHY"; cp -p "$RAM/old.key" "$KEY"
        elif ! vault_check "$VAULT"; then
          _why="the check of the new vault failed"; cp -p "$RAM/old.key" "$KEY"
          # vault.enc.prev is the same data with the old passphrase (saved just before): it becomes vault.enc again
          mv -f "$VAULT.prev" "$VAULT" 2>>"$P/vault.log" || vault_seal || _why="$_why, and the old one could not be put back: try the new passphrase if the old one fails"
        fi
        pass=""; rm -f "$RAM/old.key" "$RAM/new.key"
        if [ -n "$_why" ]; then
          vlog "change: not changed ($_why)"
          "$VUI" msg "Passphrase not changed" "The old passphrase stays: $_why (see pumpkin/vault.log)." -1; sleep 8
        else
          vlog "change: done"
          "$VUI" msg "Passphrase changed" "Use the new passphrase from the next start of Palm OS." 100; sleep 3
        fi
      else
        vault_off
      fi
      return 0 ;;
  esac
  return 1
}

# turning encryption off. Everything goes to new names on the drive first (pumpkin/vfs/.off-new, sync.conf and accounts
# beside it), is checked, and is renamed into place only when all of it is there; any failure wipes what this run wrote
# (and the private books it decrypted), keeps the vault and says so
# The drive's FAT takes no two names that differ only in case (PALM/keyboard, a setting, and PALM/Keyboard, a folder older
# versions made): an empty folder in the way of a file goes; anything else stops "off" before the copy starts.
vault_case_clash() {   # vault_case_clash VFS: 0 when two names are left that the drive cannot hold both
  for _c in state request active findmy.msg; do rm -f "$1/app_card/PALM/Keyboard/$_c"; done   # the old Bluetooth folder: only passing state
  (cd "$1" && find app_storage app_card | awk '{ k = tolower($0); if (k in s) { print s[k]; print } else s[k] = $0 }') > "$RAM/clash"
  while read -r _c; do [ -d "$1/$_c" ] && [ ! -h "$1/$_c" ] && rmdir "$1/$_c" 2>/dev/null; done < "$RAM/clash"
  rm -f "$RAM/clash"
  [ -n "$(cd "$1" && find app_storage app_card | tr A-Z a-z | sort | uniq -d)" ]
}
vault_off() {
  "$VUI" msg "Turning off encryption" "Your data goes back to the drive, unencrypted." 30
  # room on the drive for all of it (the data, the Wiki texts and the private books come back unencrypted)
  _need=$(du -sk "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$RUN/vfs/accounts" "$P/private" 2>/dev/null | awk '{s += $1} END {print s + 2048}')
  _free=$(vault_drive_free)
  if [ -n "$_free" ] && [ "$_free" -lt "$_need" ]; then
    vlog "off: not enough room on the drive (${_need} KB needed, ${_free} KB free)"
    "$VUI" msg "Not turned off" "Not enough room on the drive: about $((_need / 1024 + 1)) MB are needed, $((_free / 1024)) MB are free. Nothing was changed." -1; sleep 8; return 0
  fi
  # first the kept Wiki texts on the drive (pumpkin/private/wiki), decrypted back into the RAM copy; their encrypted copies
  # stay until the copy to the drive below has worked (wiki.sh takes them back at a start without
  # encryption). Before the books: a text that fails leaves everything as it was, the books included
  if [ -f "$P/wiki.sh" ] && ! ( cd "$P" && sh ./wiki.sh restore "$RUN/vfs" ) 2>"$RAM/restore.err"; then
    vault_errs "$RAM/restore.err" "off: wiki.sh restore"
    "$VUI" msg "Not turned off" "The kept Wiki articles could not be decrypted. Nothing was changed." -1; sleep 8; return 0
  fi
  # then the private books into /mnt/us/private-books; their encrypted copies and their key stay until the end
  _made=$RAM/private.made; : > "$_made"
  vault_errs "$RAM/restore.err" "off: wiki.sh restore"
  if [ -f "$P/private.sh" ] && ! ( cd "$P" && sh ./private.sh restore "$RUN/vfs" "$_made" ) 2>"$RAM/restore.err"; then
    vault_errs "$RAM/restore.err" "off: private.sh restore"
    "$VUI" msg "Not turned off" "The private books could not be decrypted. Nothing was changed." -1; sleep 8; return 0
  fi
  if vault_case_clash "$RUN/vfs"; then
    vlog "off: two names differ only in upper and lower case; nothing was changed"
    "$VUI" msg "Not turned off" "Two names in your data differ only in capital letters. The drive cannot hold both. Nothing was changed." -1; sleep 8; return 0
  fi
  # their key is not to lie on the drive: aside in RAM while the data is copied
  _pk=$RUN/vfs/app_card/PALM/private; _pkh=$RAM/private.key-aside
  rm -rf "$_pkh"; [ -d "$_pk" ] && mv "$_pk" "$_pkh"
  mkdir -p "$P/vfs"
  vault_packs_unlink "$RUN/vfs"   # (if the copy fails, vault_rundir links them again)
  vault_apps_unlink "$RUN/vfs"    # (if the copy fails, vault_apps_link links them again at the start)
  _st=$P/vfs/.off-new _cn=$CONF_NEW.off-new _an=$ACC_PLAIN.off-new _placed= _ok=1
  wipe_dir "$_st"; wipe_dir "$_cn"; wipe_dir "$_an"   # (left by an off that was cut short)
  mkdir -p "$_st" || _ok=0
  [ $_ok = 1 ] && { cp -a "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$_st/" 2>"$RAM/cp.err" || _ok=0; }
  [ $_ok = 1 ] && [ "$(vault_count "$RUN/vfs/app_storage" "$RUN/vfs/app_card")" != "$(vault_count "$_st/app_storage" "$_st/app_card")" ] && { _ok=0; vlog "off: the copy on the drive differs"; }
  [ $_ok = 1 ] && [ -f "$RUN/vfs/nextcloud.conf" ] && { cp "$RUN/vfs/nextcloud.conf" "$_cn" 2>>"$RAM/cp.err" || _ok=0; }
  [ $_ok = 1 ] && [ -d "$RUN/vfs/accounts" ] && { cp -a "$RUN/vfs/accounts" "$_an" 2>>"$RAM/cp.err" && [ "$(vault_count "$RUN/vfs/accounts")" = "$(vault_count "$_an")" ] || _ok=0; }
  vault_errs "$RAM/cp.err" "off: cp"
  # into place: what is in the way is moved to pumpkin/stale (app data), or replaced (sync.conf and accounts, as before)
  if [ $_ok = 1 ]; then
    for _x in app_storage app_card; do
      if [ ! -e "$P/vfs/$_x" ]; then mv "$_st/$_x" "$P/vfs/$_x" && _placed="$_placed $P/vfs/$_x" || { _ok=0; break; }; continue; fi
      # there already (left from before): what comes back goes in beside it, folder by folder; a name in both places:
      # the one that was there moves to pumpkin/stale (never mixed, never overwritten)
      for _e in "$_st/$_x"/* "$_st/$_x"/.[!.]*; do
        [ -e "$_e" ] || [ -h "$_e" ] || continue
        _t=$P/vfs/$_x/${_e##*/}
        if [ -e "$_t" ] || [ -h "$_t" ]; then
          mkdir -p "$P/stale"; _to=$P/stale/${_e##*/}; _k=0
          while [ -e "$_to" ]; do _k=$((_k + 1)); _to=$P/stale/${_e##*/}-$_k; done
          mv "$_t" "$_to" && vlog "off: a folder that was in pumpkin/vfs/$_x moved to pumpkin/stale" || { _ok=0; break 2; }
        fi
        mv "$_e" "$_t" && _placed="$_placed $_t" || { _ok=0; break 2; }
      done
    done
  fi
  [ $_ok = 1 ] && [ -f "$_cn" ] && { mv -f "$_cn" "$CONF_NEW" && _placed="$_placed $CONF_NEW" || _ok=0; }
  [ $_ok = 1 ] && [ -d "$_an" ] && { wipe_dir "$ACC_PLAIN"; mv "$_an" "$ACC_PLAIN" && _placed="$_placed $ACC_PLAIN" || _ok=0; }
  if [ $_ok = 0 ]; then
    for _x in $_placed; do wipe_dir "$_x"; done
    wipe_dir "$_st"; wipe_dir "$_cn"; wipe_dir "$_an"
    [ -d "$_pkh" ] && mv "$_pkh" "$_pk"
    [ -f "$P/private.sh" ] && ( cd "$P" && sh ./private.sh unrestore "$_made" ) 2>"$RAM/restore.err"; vault_errs "$RAM/restore.err" "off: private.sh unrestore"
    vault_packs_link
    vlog "off: copy failed; encryption stays on, what was copied to the drive was removed"
    "$VUI" msg "Not turned off" "Copying your data back to the drive failed (see pumpkin/vault.log). Encryption stays on; the part already copied was removed." -1; sleep 8
    return 0
  fi
  rmdir "$_st" 2>/dev/null || wipe_dir "$_st"
  rm -f "$KEY"   # first: no save may write a vault again now (the sleep hook checks the key)
  rm -f "$VAULT" "$VAULT.prev" "$P/vault.warn"
  [ -f "$P/private.sh" ] && ( cd "$P" && sh ./private.sh restored "$_made" ) 2>/dev/null   # the books' encrypted copies go
  vault_logs_out
  rm -rf "${RAM:?}"/*; vault_umount
  vault_packs_home   # the dictionaries and maps back into vfs
  vault_apps_home    # and the apps
  rm -rf "$P/private/wiki"; rm -f "$P/vfs/app_card/PALM/Wiki/.key" "$P/vfs/app_card/PALM/Wiki/.cache"   # the texts are plain in vfs now
  vlog "off: decrypted"
}

[ -s "$KEY" ] || vault_recover   # sourced at a start (run.sh) or by a test; not while a run saves (the key is in RAM then)
