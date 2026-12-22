#!/bin/sh
# quiet.sh: the Quiet hour (Settings > Quiet hour). PALM/quiet holds the end as Unix seconds while it is on:
# Wi-Fi is switched off until then and back on when the time is up, when the file is deleted (Settings: Off),
# or when Palm OS ends (run.sh puts it back). A marker in /tmp remembers that this script switched it off, so a
# Wi-Fi that you turned off yourself is not turned on; PALM/Radio/quiet says the same across a restart (power.sh
# heal). While flight mode is on (PALM/flightmode, power.sh) the radio is flight mode's: nothing is switched here.
# While it is off, SSH and the helpers that need the network (sync, weather, departures, Wiki) wait.
Q=${QUIETFILE:-vfs/app_card/PALM/quiet}
ON=${QUIETMARK:-/tmp/quiet-wifi-off}
R=${Q%/*}/Radio                        # PALM/Radio
flight() { [ -e "${Q%/*}/flightmode" ] || [ -f "$R/flight" ]; }   # chosen, or power.sh still giving it back
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
radio() { lipc-set-prop com.lab126.cmd wirelessEnable "$1" >/dev/null 2>&1; }
back() { flight || radio 1; rm -f "$ON" "$R/quiet"; }
# a quiet hour that was running when Palm OS ended without cleaning up: Wi-Fi is on again, the file is gone
[ -f "$ON" ] && back
while :; do
  now=$(date +%s); end=
  [ -f "$Q" ] && read -r end < "$Q" 2>/dev/null
  case $end in ''|*[!0-9]*) end= ;; esac
  if [ -n "$end" ] && [ "$end" -gt "$now" ]; then
    if flight; then [ -f "$ON" ] && rm -f "$ON" "$R/quiet"   # flight mode has it: not off twice, not on at the end
    elif [ ! -f "$ON" ]; then : > "$ON"; mkdir -p "$R" 2>/dev/null; echo "quiet $now" > "$R/quiet"; radio 0; fi
  else
    [ -f "$ON" ] && back
    [ -f "$Q" ] && rm -f "$Q"          # over, or not a time
  fi
  ${QUIETSLEEP:-pause} 5
done
