# rollback.sh: a software update is on trial until Palm OS has run with it. Sourced by run.sh; the folder is pumpkin/.
#   update.trial                 "VERSION TRIES", written by the update (do_update) next to run.sh
#   ../pumpkin-update.old/       the program files the update replaced (never your data under vfs/)
# Confirmed (both removed): Palm OS ran TRIAL_SECS, or ended the normal way. Back to the old version: it died, or two
# starts with the new one never got that far (a hang ended by the power button).
RB=$PWD   # pumpkin/ itself: run.sh may be working in the unlocked copy by the time these are called
TRIAL=$RB/update.trial OLD=${RB%/*}/pumpkin-update.old

trial_log() { echo "$(date '+%F %T') update: $*" >> "$RB/shelf.log"; }

trial_on() { [ -f "$TRIAL" ]; }

trial_confirm() { trial_on || return 0; trial_log "$(cut -d' ' -f1 "$TRIAL") runs"; rm -rf "$TRIAL" "$OLD"; }

# puts the old files back, run.sh and VERSION last; 1 (and the trial ends, so nothing loops) when there is no backup
trial_back() {
  _v=$(cut -d' ' -f1 "$TRIAL" 2>/dev/null)
  if [ ! -s "$OLD/pumpkin/run.sh" ]; then trial_log "$_v: no copy of the old version, kept"; rm -rf "$TRIAL" "$OLD"; return 1; fi
  (cd "$OLD" && find . -type f | grep -vx -e ./pumpkin/run.sh -e ./pumpkin/VERSION; echo ./pumpkin/VERSION; echo ./pumpkin/run.sh) | while IFS= read -r f; do
    [ -f "$OLD/$f" ] || continue
    to=${RB%/*}/${f#./}
    cp "$OLD/$f" "$to.back" && mv -f "$to.back" "$to" || trial_log "could not put $f back"
    # an app of the package: Palm OS installs the old one again from app_install at the next start
    case $f in ./pumpkin/base/*.prc) mkdir -p "$RB/vfs/app_install" && cp "$OLD/$f" "$RB/vfs/app_install/${f##*/}" ;; esac
  done
  trial_log "$_v did not start, back to $(cat "$RB/VERSION" 2>/dev/null)"
  echo "error: $_v did not start, the version before is back" > "${RB%/*}/pumpkin-update.tgz.failed"   # shelf.sh shows it
  rm -rf "$TRIAL" "$OLD"; sync
}

# call before Palm OS is launched: counts the start; true (0) when the old version has to come back first
trial_start() {
  trial_on || return 1
  read -r _v _n < "$TRIAL"
  [ "${_n:-0}" -ge 2 ] && return 0
  echo "$_v $((${_n:-0} + 1))" > "$TRIAL"; sync
  return 1
}

# in the background while Palm OS runs: still there after TRIAL_SECS, so the update is good
trial_watch() {
  trial_on || return 0
  ( sleep "${TRIAL_SECS:-90}"; pgrep -f '^\./pumpkin ' >/dev/null 2>&1 && trial_confirm ) </dev/null >/dev/null 2>&1 &
  TRPID=$!
}

# after Palm OS ended with status $1 and log $2; true (0) when it died and the old version has to come back
trial_end() {
  [ -n "${TRPID:-}" ] && kill "$TRPID" 2>/dev/null
  trial_on || return 1
  if [ "$1" = 0 ] || grep -q 'pit stopping' "$2" 2>/dev/null; then trial_confirm; return 1; fi
  return 0
}
