# vault.sh: the Palm data encryption, sourced by run.sh (kindle-palmos). See docs/ENCRYPTION.md.
#
# Off: Palm OS runs in pumpkin/ with its data in pumpkin/vfs, as always.
# On:  pumpkin/vault.enc holds vfs/app_storage, vfs/app_card and nextcloud.conf, encrypted. At start the passphrase
#      opens it into RAM ($RAM/run); Palm OS runs from there (programs linked from pumpkin/). The vault is written
#      again every 5 minutes when something changed, when the Kindle goes to sleep and when Palm OS exits.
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
encrypted() { [ -f "$VAULT" ]; }

# the run directory in RAM: programs linked from pumpkin/, data from the vault
vault_rundir() {
  mkdir -p "$RUN/vfs"
  chmod 700 "$RAM"
  mkdir -p "$P/audio" "$P/bluetooth"
  for f in bin script licenses pumpkin VERSION sounds audio bluetooth "$P"/*.sh "$P"/*.awk "$P"/*.lua ride lib; do f=${f##*/}; [ -e "$P/$f" ] && ln -sfn "$P/$f" "$RUN/$f"; done
  ln -sfn "$P/vfs/app_install" "$RUN/vfs/app_install"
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

vault_unlock() {   # 0: data in $RUN, key in $KEY. 1: cancelled
  tries=0; msg=""; wait=0
  size=$(( $(wc -c < "$VAULT") / 1024 ))
  if ! vault_room "$size"; then
    "$VUI" msg "Not enough memory" "$ROOM_MSG Restart the Kindle and try again." -1
    vlog "unlock: not enough room in /tmp for ${size} KB"; sleep 10; return 1
  fi
  vault_rundir
  while :; do
    pass=$("$VUI" unlock -m "$msg" -w "$wait") || { vlog "unlock cancelled"; return 1; }
    "$VUI" msg "Unlocking" "Checking your passphrase. This takes a few seconds." 30
    rm -f "$KEY"
    rm -rf "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$RUN/vfs/nextcloud.conf" "$RUN/vfs/accounts" "$RUN/vfs/sync.conf"
    printf '%s\n' "$pass" | "$VB" open "$VAULT" "$KEY" 2>>"$P/vault.log" | tar xf - -C "$RUN/vfs" 2>>"$P/vault.log"
    if [ -s "$KEY" ]; then
      pass=""
      "$VUI" msg "Unlocking" "Your data is opened in the Kindle's memory only, never written to the drive unencrypted." 90
      touch "$RAM/sealed"
      vlog "unlocked"
      return 0
    fi
    tries=$((tries + 1))
    wait=0; [ $tries -ge 3 ] && wait=$((4 << (tries - 3))); [ $wait -gt 300 ] && wait=300
    msg="Wrong passphrase ($tries tries)."
    vlog "unlock: wrong passphrase ($tries)"
  done
}

vault_seal() {   # write the vault from $RUN (atomic: vault.enc.tmp, then rename)
  [ -s "$KEY" ] && [ -d "$RUN/vfs/app_storage" ] || return 1
  if (cd "$RUN/vfs" && tar cf - app_storage app_card $( [ -f nextcloud.conf ] && echo nextcloud.conf ) $( [ -d accounts ] && echo accounts )) | "$VB" seal "$KEY" "$VAULT" 2>>"$P/vault.log"; then
    touch "$RAM/sealed"; return 0
  fi
  vlog "seal FAILED"; return 1
}

vault_saver() {   # every 5 minutes, when something changed
  while sleep 300; do
    [ -n "$(find "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$RUN/vfs/accounts" -newer "$RAM/sealed" -type f 2>/dev/null | head -1)" ] && vault_seal && vlog "saved"
  done
}

vault_close() {   # on exit: save, then wipe the RAM copy (kept if saving failed)
  encrypted && [ -d "$RUN" ] || return 0
  if vault_seal || vault_seal; then rm -rf "$RAM"/* "$RAM"/.[!.]* 2>/dev/null; vault_umount; vlog "closed"
  else vlog "closing: could not save; the unlocked copy stays in $RUN until the Kindle restarts"; fi
}

wipe_dir() {   # overwrite the files before deleting them (best effort: flash memory may keep old blocks)
  find "$1" -type f 2>/dev/null | while read -r f; do s=$(wc -c < "$f"); dd if=/dev/zero of="$f" bs=4096 count=$(( (s + 4095) / 4096 )) conv=notrunc 2>/dev/null; done
  rm -rf "$1"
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
      printf '%s\n' "$pass" | "$VB" new "$KEY" || { vlog "on: key failed"; return 0; }
      cp -a "$P/vfs/app_storage" "$P/vfs/app_card" "$RUN/vfs/" && { pc=$(plain_conf); [ ! -f "$pc" ] || cp "$pc" "$RUN/vfs/nextcloud.conf"; [ ! -d "$ACC_PLAIN" ] || cp -a "$ACC_PLAIN" "$RUN/vfs/accounts"; }
      "$VUI" msg "Encrypting" "Writing the encrypted copy." 50
      vault_seal || { "$VUI" msg "Encryption failed" "Nothing was changed. See pumpkin/vault.log." -1; rm -f "$VAULT"; rm -rf "$RAM"/*; vault_umount; sleep 8; return 0; }
      # check that the passphrase opens it, before anything is deleted
      if ! printf '%s\n' "$pass" | "$VB" open "$VAULT" "$RAM/check.key" 2>>"$P/vault.log" | tar tf - >/dev/null 2>&1 || [ ! -s "$RAM/check.key" ]; then
        "$VUI" msg "Encryption failed" "The check of the encrypted copy failed. Nothing was changed." -1
        rm -f "$VAULT"; rm -rf "$RAM"/*; vault_umount; vlog "on: check failed"; sleep 8; return 0
      fi
      rm -f "$RAM/check.key"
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
      vlog "on: encrypted"
      return 0 ;;
    change|off)
      encrypted || return 0
      cur=$("$VUI" unlock -t "Current passphrase" -m "") || return 0
      if ! printf '%s\n' "$cur" | "$VB" open "$VAULT" "$RAM/check.key" 2>>"$P/vault.log" >/dev/null || [ ! -s "$RAM/check.key" ]; then
        "$VUI" msg "Wrong passphrase" "Nothing was changed." -1; rm -f "$RAM/check.key"; sleep 5; return 0
      fi
      rm -f "$RAM/check.key"; cur=""
      if [ "$req" = change ]; then
        pass=$("$VUI" new) || return 0
        printf '%s\n' "$pass" | "$VB" new "$RAM/new.key" && mv "$RAM/new.key" "$KEY" && vault_seal && vlog "change: done"
        pass=""
        "$VUI" msg "Passphrase changed" "Use the new passphrase from the next start of Palm OS." 100; sleep 3
      else
        "$VUI" msg "Turning off encryption" "Your data goes back to the drive, unencrypted." 30
        # the private books first: without the key in the encrypted storage they would have no protection, and
        # with it lost they would be lost. They go back to /mnt/us/private-books.
        if [ -f "$P/private.sh" ] && ! ( cd "$P" && sh ./private.sh restore "$RUN/vfs" ) 2>>"$P/vault.log"; then
          "$VUI" msg "Not turned off" "The private books could not be decrypted. Nothing was changed." -1; sleep 8; return 0
        fi
        rm -rf "$RUN/vfs/app_card/PALM/private"   # the books are back: their key is not to lie on the drive
        mkdir -p "$P/vfs"
        cp -a "$RUN/vfs/app_storage" "$RUN/vfs/app_card" "$P/vfs/" && { [ ! -f "$RUN/vfs/nextcloud.conf" ] || cp "$RUN/vfs/nextcloud.conf" "$CONF_NEW"; } && { [ ! -d "$RUN/vfs/accounts" ] || { rm -rf "$ACC_PLAIN"; cp -a "$RUN/vfs/accounts" "$ACC_PLAIN"; }; } || { vlog "off: copy failed"; return 0; }
        rm -f "$VAULT"; rm -rf "$RAM"/*; vault_umount
        vlog "off: decrypted"
      fi
      return 0 ;;
  esac
  return 1
}
