#!/bin/sh
# Launch PumpkinOS on a Kindle (over SSH, or from KUAL via kual.sh). Pauses the Kindle UI and KOReader while
# running, resumes them on exit (Home menu > Exit to Kindle).
# If it ever hangs, over SSH:  killall pumpkin; killall -CONT cvm awesome; pkill -CONT -f reader.lua
cd "$(dirname "$0")"
export LD_LIBRARY_PATH="$PWD/bin"
# Clock follows the Kindle's time zone. If it is off, put a zone like Europe/Berlin in pumpkin/tz
[ -s ./tz ] && export TZ="$(cat ./tz)"
# Palm OS reads the power button itself (lock screen, apps/Lock) and keeps the Kindle awake, so unlocking is
# instant. With a file pumpkin/deepsleep the Kindle sleeps as usual instead: less battery, but a few seconds
# before it answers again after waking.
if [ -e ./deepsleep ]; then
  lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
else
  lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null
fi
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

# Battery level for Home and the lock screen: /PALM/battery = "<percent> <charging 0|1>", every minute
battery() {
  lvl=$(lipc-get-prop com.lab126.powerd battLevel 2>/dev/null)
  chg=$(lipc-get-prop com.lab126.powerd isCharging 2>/dev/null)
  if [ -z "$lvl" ]; then
    for b in /sys/class/power_supply/*; do
      [ -r "$b/capacity" ] || continue
      lvl=$(cat "$b/capacity"); [ "$(cat "$b/status" 2>/dev/null)" = Charging ] && chg=1; break
    done
  fi
  [ -n "$lvl" ] && echo "$lvl ${chg:-0}" > vfs/app_card/PALM/battery.tmp && mv vfs/app_card/PALM/battery.tmp vfs/app_card/PALM/battery
}
mkdir -p vfs/app_card/PALM
( while :; do battery; sleep 60; done ) &
BTPID=$!

# Nextcloud sync helper (waits for the Nextcloud app's "Sync now")
./ncsync.sh &
NCPID=$!

cleanup() {
  kill $NCPID $PWPID $BTPID 2>/dev/null
  pkill -f "lipc-wait-event -m com.lab126.powerd goingToScreenSaver" 2>/dev/null
  rm -f "$FIFO"
  lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
  [ -n "$KO" ] && kill -CONT $KO
  killall -CONT cvm awesome 2>/dev/null
  # without KOReader underneath, show the Kindle home screen again
  [ -z "$KO" ] && lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null
}
trap cleanup EXIT INT TERM
./pumpkin -d 1 -f pumpkin.log -s libscriptlua ./script/pumpkin_kindle.lua "$@"
