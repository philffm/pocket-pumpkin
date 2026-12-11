#!/bin/sh
# Launch PumpkinOS on a Kindle (over SSH, or from KUAL via kual.sh). Pauses the Kindle UI and KOReader while
# running, resumes them on exit (Home menu > Exit to Kindle).
# If it ever hangs, over SSH:  killall pumpkin; killall -CONT cvm awesome; pkill -CONT -f reader.lua
cd "$(dirname "$0")"
export LD_LIBRARY_PATH="$PWD/bin"
# Clock follows the Kindle's time zone. If it is off, put a zone like Europe/Berlin in pumpkin/tz
[ -s ./tz ] && export TZ="$(cat ./tz)"
# The Kindle may sleep as usual (power button or timeout): Palm OS shows its lock screen then (apps/Lock).
# Its own screensaver doesn't draw, because the Kindle UI is paused.
lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
KO=$(pgrep -f reader.lua)
killall -STOP cvm awesome 2>/dev/null
[ -n "$KO" ] && kill -STOP $KO

# Power button -> lock screen: powerd's sleep/wake events go to PumpkinOS through a FIFO (libkindle reads it)
FIFO=/tmp/pumpkin_power
rm -f "$FIFO"; mkfifo "$FIFO" && export KINDLE_POWER_FIFO="$FIFO"
# Every event is logged to power.log, to see what powerd sends on this Kindle.
command -v lipc-wait-event >/dev/null || echo "$(date '+%F %T') lipc-wait-event not found: no lock screen" >> power.log
( lipc-wait-event -m com.lab126.powerd goingToScreenSaver,outOfScreenSaver 2>>power.log | while read ev rest; do
    echo "$(date '+%F %T') $ev $rest" >> power.log
    case "$ev" in
      goingToScreenSaver) echo L > "$FIFO" ;;
      outOfScreenSaver)   echo U > "$FIFO" ;;
    esac
  done ) &
PWPID=$!

# Nextcloud sync helper (waits for the Nextcloud app's "Sync now")
./ncsync.sh &
NCPID=$!

cleanup() {
  kill $NCPID $PWPID 2>/dev/null
  pkill -f "lipc-wait-event -m com.lab126.powerd goingToScreenSaver" 2>/dev/null
  rm -f "$FIFO"
  [ -n "$KO" ] && kill -CONT $KO
  killall -CONT cvm awesome 2>/dev/null
  # without KOReader underneath, show the Kindle home screen again
  [ -z "$KO" ] && lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null
}
trap cleanup EXIT INT TERM
./pumpkin -d 1 -f pumpkin.log -s libscriptlua ./script/pumpkin_kindle.lua "$@"
