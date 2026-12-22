#!/bin/sh
# power.sh: the radio's owner. On the Kindle "lipc-set-prop com.lab126.cmd wirelessEnable 0" is flight mode (the Kindle
# shows its plane icon), so whatever switches Wi-Fi off must also switch it on again.
# - Power mode (Settings > Power mode): PALM/powermode holds normal, balanced, saver or max. While the Kindle is locked
#   (Lock writes PALM/asleep) Wi-Fi goes off: Balanced after 2 minutes, Saver and Maximum at once; it comes back at the
#   unlock. Not while music plays, not in a quiet hour (quiet.sh has Wi-Fi then). Normal, or no file: nothing is switched.
# - Flight mode (Quick settings): PALM/flightmode is there while you want it. Wi-Fi goes off and Bluetooth too (through
#   audio.sh, as System's Bluetooth tile does); when the file goes, Wi-Fi comes back, and Bluetooth if it was on before.
#   Flight mode wins over the power mode and the quiet hour: they switch nothing while it is on.
# - "power.sh heal" (run.sh, when Palm OS starts and ends): the radio is off but you did not choose flight mode, for
#   instance because Palm OS crashed or the Kindle restarted while the power mode or a quiet hour had it off. Then it is
#   switched on, with one line in radio.log. With flight mode chosen nothing is touched.
# Markers say who switched it off: /tmp/power-wifi-off as before, and PALM/Radio/power, quiet, flight ("who unix-time",
# flight also "bt 0|1"), which survive a restart. A Wi-Fi that you turned off yourself is not turned on by the loop.
# (Dimming the light and locking after a pause are libkindle's and the "Lock after" setting's.)
PALM=${POWERPALM:-vfs/app_card/PALM}
ON=${POWERMARK:-/tmp/power-wifi-off}
QON=${QUIETMARK:-/tmp/quiet-wifi-off}
R=$PALM/Radio                 # the markers that survive a restart
FLIGHT=$PALM/flightmode       # you want flight mode (the app makes and removes it)
LOG=${RADIOLOG:-${PUMPKIN_HOME:-.}/radio.log}   # pumpkin/radio.log, also when Palm OS runs from RAM (encrypted)
radio() { lipc-set-prop com.lab126.cmd wirelessEnable "$1" >/dev/null 2>&1; }
# 1 radio on, 0 off (flight mode), ? when the Kindle gives no clear answer: then nothing is switched off on that basis
wireless() {
  v=$(lipc-get-prop com.lab126.cmd wirelessEnable 2>/dev/null) || v=
  case $(echo $v) in 0) echo 0;; 1) echo 1;; *) echo '?';; esac
}
mark() { mkdir -p "$R" 2>/dev/null; echo "$1 $(date +%s)${2:+ $2}" > "$R/$1"; }
say() { echo "$(date '+%F %T') $*" >> "$LOG" 2>/dev/null; }

heal() {
  if [ -e "$FLIGHT" ]; then   # chosen: the loop applies it; what power and quiet held is theirs no more
    rm -f "$ON" "$QON" "$R/power" "$R/quiet"; return 0
  fi
  w='?' n=0
  while [ $n -lt "${POWERHEALTRIES:-3}" ]; do   # the Kindle's radio service may still be starting
    w=$(wireless); [ "$w" != '?' ] && break
    n=$((n + 1)); [ $n -lt "${POWERHEALTRIES:-3}" ] && sleep "${POWERHEALWAIT:-1}"
  done
  who=; for f in "$ON:power" "$QON:quiet" "$R/power:power" "$R/quiet:quiet" "$R/flight:flight"; do
    [ -f "${f%:*}" ] && case " $who " in *" ${f##*:} "*) ;; *) who="${who:+$who }${f##*:}";; esac
  done
  # off, or unknown but one of ours had it off: on again (switching on is always safe)
  if [ "$w" = 0 ] || { [ "$w" = '?' ] && [ -n "$who" ]; }; then
    radio 1; say "radio was off ($w) without flight mode chosen, switched on (${1:-start}; off by: ${who:-not Palm OS or unknown})"
  fi
  rm -f "$ON" "$QON" "$R/power" "$R/quiet"   # (R/flight stays: the loop gives Bluetooth back)
}
if [ "$1" = heal ]; then heal "$2"; exit 0; fi

[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
# Palm OS ended without cleaning up while it was off (run.sh's heal usually came first)
if [ -f "$ON" ] || [ -f "$R/power" ]; then [ -e "$FLIGHT" ] || radio 1; rm -f "$ON" "$R/power"; fi
while :; do
  if [ -e "$FLIGHT" ]; then
    if [ ! -f "$R/flight" ]; then   # just chosen (or chosen before a restart and the marker lost): apply it once
      bt=0; grep -q '^enabled 1' "$PALM/Audio/bt" 2>/dev/null && bt=1
      mark flight "bt $bt"
      radio 0
      if ! grep -q '^enabled 0' "$PALM/Audio/bt" 2>/dev/null; then mkdir -p "$PALM/Audio"; echo "bt off" >> "$PALM/Audio/request"; fi
      say "flight mode on (Bluetooth was ${bt})"
    fi
    [ -f "$ON" ] && rm -f "$ON" "$R/power"   # the power mode lets go of it
  else
    if [ -f "$R/flight" ]; then     # flight mode left: Wi-Fi on, Bluetooth only if it was on before
      bt=; read -r _ _ _ bt < "$R/flight" 2>/dev/null
      radio 1
      [ "$bt" = 1 ] && { mkdir -p "$PALM/Audio"; echo "bt on" >> "$PALM/Audio/request"; }
      rm -f "$R/flight"
      say "flight mode off"
    fi
    mode=; [ -f "$PALM/powermode" ] && read -r mode < "$PALM/powermode" 2>/dev/null
    case $mode in saver|max) wait_s=0;; balanced) wait_s=120;; *) wait_s=;; esac
    want=0
    if [ -n "$wait_s" ] && [ -e "$PALM/asleep" ] && [ ! -f "$QON" ] && [ ! -e "$PALM/Offgrid/awake" ]; then
      since=$(( $(date +%s) - $(${POWERMTIME:-stat -c %Y} "$PALM/asleep" 2>/dev/null || date +%s) ))
      playing=; [ -r "$PALM/Audio/now" ] && grep -q '^state: *play' "$PALM/Audio/now" 2>/dev/null && playing=1
      [ "$since" -ge "$wait_s" ] && [ -z "$playing" ] && want=1
    fi
    if [ "$want" = 1 ]; then [ -f "$ON" ] || { : > "$ON"; mark power; radio 0; }   # the marker first: a crash between leaves it on record
    elif [ -f "$ON" ]; then radio 1; rm -f "$ON" "$R/power"; fi
  fi
  ${POWERSLEEP:-pause} 3
done
