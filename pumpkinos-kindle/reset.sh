# reset.sh: "Reset OS" (System > Privacy and security > Reset OS, design boards Reset 1 to 3). Sourced by run.sh
# after Palm OS closed with PALM/Kindle/launch = reset or reset-all. Needs $P, and vault.sh when encryption is on.
#
# do_reset MODE (MODE: reset, or reset-all which also empties /mnt/us/palm, your own apps and offline music)
#   0  done: everything you made is gone, Palm OS starts again like new
#   1  nothing changed (not a pumpkin folder, a refused call)
#   2  the passphrase was cancelled: nothing changed, run.sh leaves Palm OS (the next start asks the passphrase as always)
# Goes: vfs (databases, settings, favorites, history, mail, notes, contacts, calendar), vault.enc (passphrase and vault),
# the account files at the top of the drive (*.conf and accounts/), bundled.done (so the bundled apps and books come
# back), the logs. Comes back: the base apps of the package, from base/. Stays: Palm OS and its apps, books and files outside Palm OS, the Kindle's own Wi-Fi and Amazon
# account, the dictionary and map packs (public data, pumpkin/packs).
RESET_DRY=${RESET_DRY:-}

reset_rm() {   # reset_rm PATH...: overwrite the files, then delete; a dry run only says what it would do
  for t in "$@"; do
    [ -e "$t" ] || continue
    if [ -n "$RESET_DRY" ]; then echo "would remove $t"; continue; fi
    if [ -d "$t" ]; then wipe_dir "$t" 2>/dev/null; rm -rf "$t"
    else s=$(wc -c < "$t" 2>/dev/null); dd if=/dev/zero of="$t" bs=4096 count=$(( (${s:-0} + 4095) / 4096 )) conv=notrunc 2>/dev/null; rm -f "$t"; fi
  done
}

do_reset() {
  mode=$1
  case "$mode" in reset|reset-all) ;; *) return 1 ;; esac
  [ -n "${P:-}" ] && [ -d "$P/vfs" ] && [ -f "$P/run.sh" ] || return 1   # only inside a pumpkin folder
  type wipe_dir >/dev/null 2>&1 || wipe_dir() { find "$1" -type f 2>/dev/null | while read -r f; do s=$(wc -c < "$f"); dd if=/dev/zero of="$f" bs=4096 count=$(( (s + 4095) / 4096 )) conv=notrunc 2>/dev/null; done; }
  echo "$(date '+%F %T') reset: $mode" >> "$P/reset.log"
  if encrypted 2>/dev/null; then
    # with a passphrase: ask for it again, now, before anything goes (a wrong tap in System is not enough)
    vault_close || return 2
    vault_unlock || return 2
    [ -z "$RESET_DRY" ] && { rm -rf "${RAM:?}"/* "${RAM:?}"/.[!.]* 2>/dev/null; vault_umount 2>/dev/null; }
  fi
  cd "$P" || return 1
  # Reset 4: the steps, one screen each (vaultui msg); nine with palm/, eight without
  n=0; total=8; [ "$mode" = reset-all ] && total=9
  reset_step() { n=$((n + 1)); [ -z "$RESET_DRY" ] && [ -x "${VUI:-/nonexistent}" ] && "$VUI" msg "Reset OS" "Clearing $n of $total: $1. Do not turn the Kindle off. This takes about a minute." -1 2>/dev/null; return 0; }
  reset_step "saved data of every app";        reset_rm vfs/app_storage
  reset_step "settings, favorites, history";   reset_rm vfs/app_card
  reset_step "accounts and passwords";         reset_rm vfs/accounts vfs/sync.conf vfs/nextcloud.conf
  reset_step "passphrase and the vault";       reset_rm vault.enc vault.enc.prev vault.warn vault.log
  reset_step "tokens in the drive's top folder"; reset_rm /mnt/us/claude.conf /mnt/us/mastodon.conf /mnt/us/homeassistant.conf /mnt/us/sip.conf /mnt/us/rss.conf /mnt/us/mpd.conf /mnt/us/mail.conf /mnt/us/sync.conf /mnt/us/nextcloud.conf /mnt/us/accounts
  reset_step "the bundled apps list";          reset_rm bundled.done
  reset_step "logs and caches";                reset_rm pumpkin.log kual.log died.log crash.log power.log shelf.log books.log reset.log.old
  if [ "$mode" = reset-all ]; then
    reset_step "your own apps and music (palm/)"
    for t in /mnt/us/palm/*; do [ "$(basename "$t")" = README.txt ] || reset_rm "$t"; done
  fi
  reset_step "setting up the start again"
  if [ -z "$RESET_DRY" ]; then
    mkdir -p vfs/app_storage vfs/app_card/PALM/Reset vfs/app_install
    # Palm OS has used up what the package put in app_install, and its apps lived in vfs/app_storage, which is gone now:
    # base/ (the same apps, shipped with the package, nothing else touches it) brings them back at the next start
    for f in base/*.prc; do [ -f "$f" ] && cp "$f" "vfs/app_install/${f##*/}"; done
    echo "$mode" > vfs/app_card/PALM/Reset/done   # System shows the last page once (Reset 5); no setup_done, so the wizard follows
  fi
  echo "$(date '+%F %T') reset: done" >> "$P/reset.log"
  return 0
}
