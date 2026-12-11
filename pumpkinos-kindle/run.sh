#!/bin/sh
# Launch PumpkinOS on a Kindle. Pauses the Kindle UI and KOReader while running, resumes them on exit.
# If it ever hangs, over SSH:  killall pumpkin; killall -CONT cvm awesome; pkill -CONT -f reader.lua
cd "$(dirname "$0")"
export LD_LIBRARY_PATH="$PWD/bin"
# Clock follows the Kindle's time zone. If it is off, put a zone like Europe/Berlin in pumpkin/tz
[ -s ./tz ] && export TZ="$(cat ./tz)"
lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null
KO=$(pgrep -f reader.lua)
killall -STOP cvm awesome 2>/dev/null
[ -n "$KO" ] && kill -STOP $KO
resume() {
  [ -n "$KO" ] && kill -CONT $KO
  killall -CONT cvm awesome 2>/dev/null
  lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
}
trap resume EXIT INT TERM
# Nextcloud sync helper (waits for the Nextcloud app's "Sync now")
./ncsync.sh &
NCPID=$!
trap 'kill $NCPID 2>/dev/null; resume' EXIT INT TERM
./pumpkin -d 1 -f pumpkin.log -s libscriptlua ./script/pumpkin_kindle.lua "$@"
