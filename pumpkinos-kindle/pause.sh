# pause.sh: "pause N" waits N whole seconds without starting a program. A "sleep" started every second or two by
# twenty helpers is most of what they cost while nothing happens; a timed read from a pipe nobody writes to costs
# next to nothing. Where the shell has no "read -t" (a test showed it) pause falls back to sleep.
# Use:  . ./pause.sh   once near the top, then  pause 2   in place of  sleep 2   (file descriptor 8 is taken).
PAUSEQ=
PAUSEF=/tmp/pause.$$
if [ -z "$PAUSESLEEP" ] && [ -r /proc/uptime ] && mkfifo "$PAUSEF" 2>/dev/null; then
  if { exec 8<>"$PAUSEF"; } 2>/dev/null; then
    _pa=0 _pb=0
    read -r _pa _ < /proc/uptime; read -t 2 _px <&8 2>/dev/null; read -r _pb _ < /proc/uptime
    [ $(( ${_pb%.*} - ${_pa%.*} )) -ge 2 ] && PAUSEQ=1     # a shell without "read -t" returns at once
  fi
  rm -f "$PAUSEF"
fi
_pw() { if [ -n "$PAUSEQ" ]; then read -t "$1" _px <&8 2>/dev/null; else sleep "$1"; fi; return 0; }
# A helper that only answers the apps (Wiki, Shelf, News ...) sets PAUSE_LOCKED=1: while the screen is locked
# (Lock keeps PALM/asleep there) nobody asks it anything, so after its wait it holds, looking every 3 seconds.
# The helper carries on the moment the Kindle is unlocked.
PAUSE_FLAG=${PAUSE_FLAG:-vfs/app_card/PALM/asleep}
pause() {
  _pw "$1"
  [ -n "$PAUSE_LOCKED" ] && while [ -e "$PAUSE_FLAG" ]; do _pw 3; done
  return 0
}
