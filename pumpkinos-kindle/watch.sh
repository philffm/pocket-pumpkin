# watch.sh: run_pumpkin, sourced by run.sh. Starts Palm OS and waits for it. When Palm OS has logged "pit stopping" (it is
# closing) and the process is still there WATCH_SECS later (default 20), it is killed: a hang at the very end used to leave the
# Kindle frozen for good, with the update not installed (0.84.1: the process kept running at 45 % CPU).
#   run_pumpkin <log file> <arguments of ./pumpkin>      returns the exit status of Palm OS
# A log that does not end with "pit stopping" is from a Palm OS that died. The next start would erase it, so it is kept as
# died-pumpkin.log beside it, and died.log gets a line with the time and the exit status (139: segmentation fault).
run_pumpkin() {
  _wlog=$1; shift
  # the last run's log, however it ended (a frozen Kindle restarted by the power button never gets to the lines below)
  [ -s "$_wlog" ] && cp "$_wlog" "${_wlog%/*}/previous-pumpkin.log" 2>/dev/null
  "${PUMPKIN_BIN:-./pumpkin}" "$@" &
  _pp=$!
  (
    _n=0
    while kill -0 "$_pp" 2>/dev/null; do
      sleep "${WATCH_TICK:-2}"
      if tail -n 3 "$_wlog" 2>/dev/null | grep -q 'pit stopping'; then
        _n=$((_n + ${WATCH_TICK:-2}))
        if [ "$_n" -ge "${WATCH_SECS:-20}" ]; then
          echo "$(date '+%F %T') Palm OS did not exit after it stopped; killed" >> "${WATCH_NOTE:-./kual.log}"
          kill -KILL "$_pp" 2>/dev/null; break
        fi
      else _n=0; fi
    done
  ) &
  _wd=$!
  wait "$_pp"; _rc=$?
  kill "$_wd" 2>/dev/null
  if [ -f "$_wlog" ] && ! grep -q 'pit stopping' "$_wlog" 2>/dev/null; then
    [ -f "${_wlog%/*}/died-pumpkin.log" ] && mv "${_wlog%/*}/died-pumpkin.log" "${_wlog%/*}/died-pumpkin-before.log"
    cp "$_wlog" "${_wlog%/*}/died-pumpkin.log" 2>/dev/null
    # why it died (an abort says so on stderr, which is the launcher's log)
    { echo "--- the launcher's log at that moment:"; grep -v FBInk "${WATCH_NOTE:-./kual.log}" | tail -n 30; } >> "${_wlog%/*}/died-pumpkin.log" 2>/dev/null
    echo "$(date '+%F %T') Palm OS died, exit status $_rc" >> "${_wlog%/*}/died.log"
  fi
  return $_rc
}
