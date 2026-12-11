#!/bin/sh
# Launch PumpkinOS on a Kindle. Pauses the Kindle UI while running and resumes it on exit.
# If it ever hangs: over SSH run  killall pumpkin; killall -CONT cvm awesome
cd "$(dirname "$0")"
export LD_LIBRARY_PATH="$PWD/bin"
lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null
killall -STOP cvm awesome 2>/dev/null
resume() {
  killall -CONT cvm awesome 2>/dev/null
  lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
}
trap resume EXIT INT TERM
./pumpkin -d 1 -f pumpkin.log -s libscriptlua ./script/pumpkin_kindle.lua "$@"
