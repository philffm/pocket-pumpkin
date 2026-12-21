#!/bin/sh
# power.sh: the Wi-Fi part of Settings > Power mode. PALM/powermode holds normal, balanced, saver or max. While the Kindle is
# locked (Lock writes PALM/asleep) Wi-Fi goes off: Balanced after 2 minutes, Saver and Maximum at once; it comes back at the
# unlock. Not while music plays, and not in a quiet hour (quiet.sh has Wi-Fi then). Normal, or no file: nothing is switched.
# A marker in /tmp remembers that this script switched it off, so a Wi-Fi that you turned off yourself is not turned on.
# (Dimming the light and locking after a pause are libkindle's and the "Lock after" setting's.)
PALM=${POWERPALM:-vfs/app_card/PALM}
ON=${POWERMARK:-/tmp/power-wifi-off}
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
radio() { lipc-set-prop com.lab126.cmd wirelessEnable "$1" >/dev/null 2>&1; }
[ -f "$ON" ] && { radio 1; rm -f "$ON"; }   # Palm OS ended without cleaning up while it was off
while :; do
  mode=; [ -f "$PALM/powermode" ] && read -r mode < "$PALM/powermode" 2>/dev/null
  case $mode in saver|max) wait_s=0;; balanced) wait_s=120;; *) wait_s=;; esac
  want=0
  if [ -n "$wait_s" ] && [ -e "$PALM/asleep" ] && [ ! -f "${QUIETMARK:-/tmp/quiet-wifi-off}" ] && [ ! -e "$PALM/Offgrid/awake" ]; then
    since=$(( $(date +%s) - $(${POWERMTIME:-stat -c %Y} "$PALM/asleep" 2>/dev/null || date +%s) ))
    playing=; [ -r "$PALM/Audio/now" ] && grep -q '^state: *play' "$PALM/Audio/now" 2>/dev/null && playing=1
    [ "$since" -ge "$wait_s" ] && [ -z "$playing" ] && want=1
  fi
  if [ "$want" = 1 ]; then [ -f "$ON" ] || { radio 0; : > "$ON"; }
  elif [ -f "$ON" ]; then radio 1; rm -f "$ON"; fi
  ${POWERSLEEP:-pause} 3
done
