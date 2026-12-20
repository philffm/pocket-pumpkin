#!/bin/sh
# keyboard.sh: pairing a Bluetooth keyboard from System > Bluetooth > Keyboard. Started by run.sh.
# The Bluetooth work is done by kindle-hid-passthrough (a separate program the owner installs, not part of this
# package); this only talks to its web interface on the Kindle itself. Characters then arrive through libkindle.
#   PALM/Keyboard/request   "on", "off", "scan", "pair ADDRESS ble|classic NAME", "connect ADDRESS" or "remove ADDRESS"
#   PALM/Keyboard/active    exists while the page is open
#   PALM/Keyboard/state     what the page shows (keyboard.lua writes the lines)
#   keyboard.on             next to this script: it was left on, so it comes on again with Palm OS
cd "$(dirname "$0")"
# our own program for keyboard and sound at once, where it can run (see "can" in kbt.sh)
sh ./kbt.sh can 2>/dev/null && exec sh ./kbt.sh
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
D=${KBD_DIR:-./vfs/app_card/PALM/Keyboard}
KHP=${KHP_DIR:-/mnt/us/kindle_hid_passthrough}
API=${KHP_API:-http://127.0.0.1:8321}
T=/tmp/keyboard.$$
STARTED=   # the program's process id, when this script started it
TURNED=    # 1 when Bluetooth was turned on from here
MSG=
ON=${KBD_ON:-./keyboard.on}

api() { curl -s -m 8 "$API$1"; }
up() { api /health | grep -q '"ok"'; }

start() {   # the program, when it is not running yet, and Bluetooth on
  if ! up; then
    [ -x "$KHP/kindle-hid-passthrough" ] || { MSG="kindle-hid-passthrough is not installed"; return 1; }
    MSG="starting..."; state
    pkill btmusic 2>/dev/null   # our own sound program uses the same radio
    KINDLE_HID_BASE="$KHP" "$KHP/kindle-hid-passthrough" --daemon >> /var/log/hid_passthrough.log 2>&1 &
    STARTED=$!
    i=0; while [ $i -lt 20 ] && ! up; do sleep 1; i=$((i + 1)); done
    up || { MSG="it did not start (see /var/log/hid_passthrough.log)"; return 1; }
  fi
  api /start > /dev/null
  TURNED=1
  : > "$ON"
  MSG=
}

stop() {
  up && api /stop > /dev/null
  [ -n "$STARTED" ] && kill "$STARTED" 2>/dev/null
  STARTED=
  TURNED=
  MSG=
}

state() {
  tool=0; [ -x "$KHP/kindle-hid-passthrough" ] && tool=1
  : > "$T.status"; : > "$T.scan"; : > "$T.pair"
  if up; then
    tool=1
    api /status > "$T.status"
    api /scan-status > "$T.scan"
    api /pair-status > "$T.pair"
  fi
  lua ./keyboard.lua state $tool "$MSG" "$T.status" "$T.scan" "$T.pair" "$KHP/devices.conf" > "$D/state.tmp" && mv "$D/state.tmp" "$D/state"
}

mkdir -p "$D"
rm -f "$D/request" "$D/active" "$D/state"
# what was turned on from here ends with Palm OS; a program that runs for something else (KOReader) is left alone.
# The program stops some of the Kindle's Bluetooth services and does not start them again: a restart does.
trap '[ -n "$TURNED" ] && stop; rm -f "$T".*; exit 0' TERM INT HUP
# left on last time: on again, so the paired keyboard connects by itself
[ -f "$ON" ] && { start; [ -f "$D/active" ] && state; }
while :; do
  if [ -f "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    verb=; addr=; proto=; name=
    read -r verb addr proto name < "$D/request.run"
    rm -f "$D/request.run"
    case $addr in *[!0-9A-Fa-f:]*) addr=;; esac
    case $proto in ble) ;; *) proto=classic;; esac
    case $verb in
      on) start;;
      off) stop; rm -f "$ON";;
      scan) if start; then api /scan > /dev/null; fi;;
      pair) if [ -n "$addr" ] && start; then
              api "/pair?addr=$addr&protocol=$proto&name=$(printf %s "$name" | lua ./keyboard.lua encode)" > /dev/null
            fi;;
      connect) if [ -n "$addr" ] && start; then api "/connect?addr=$addr" > /dev/null; fi;;
      remove) if [ -n "$addr" ] && up; then api "/remove?addr=$addr" > /dev/null; fi;;
    esac
    [ -f "$D/active" ] && state
  elif [ -f "$D/active" ]; then
    state
  fi
  pause 1
done
