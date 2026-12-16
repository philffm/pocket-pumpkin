#!/bin/sh
# alarm.sh: the Clock app's alarm. Started by run.sh, so it rings whichever app is open.
# PALM/Alarm/set holds "HH:MM daily|weekdays" while the alarm is on; "test" rings once now, "stop" ends ringing.
# Ringing: the front light blinks and a chime plays on the Bluetooth speaker, both growing, for about three
# minutes, until the power button or "tap to stop" in Clock. Three minutes before, a speaker is connected.
D=vfs/app_card/PALM/Alarm
A=vfs/app_card/PALM/Audio
mkdir -p $D
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
rm -f $D/ringing $D/stop $D/test
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./alarm.log; }
light() { lipc-set-prop com.lab126.powerd flIntensity "$1" >/dev/null 2>&1; }
nap() { usleep 600000 2>/dev/null || sleep 1; }
locked() { if [ -e vfs/app_card/PALM/asleep ]; then echo 1; else echo 0; fi; }
connected() { echo "bt refresh" >> $A/request; sleep 4; sed -n 's/^connected //p' $A/bt 2>/dev/null; }   # its name
connect() {   # your speakers in your order (PALM/Alarm/speakers), else any paired device, until one is there
  list=$(cat $D/speakers 2>/dev/null)
  if [ -z "$list" ]; then
    [ -n "$(connected)" ] && return
    list=$(grep '^p|' $A/bt 2>/dev/null | cut -d'|' -f2)
  fi
  for mac in $list; do
    name=$(grep "^p|$mac|" $A/bt 2>/dev/null | cut -d'|' -f3)
    [ -n "$name" ] || continue                  # no longer paired
    [ "$(connected)" = "$name" ] && return
    echo "bt connect $mac" >> $A/request; sleep 12
    [ "$(connected)" = "$name" ] && { log "speaker connected: $name"; return; }
  done
  log "none of the speakers answered"
}
ring() {   # gently: the sound and the light grow over about two minutes, then stay for one more
  : > $D/ringing
  was=$(locked); level=$(lipc-get-prop com.lab126.powerd flIntensity 2>/dev/null); i=0
  log "ringing"
  while [ $i -lt 150 ]; do
    [ -e $D/stop ] && break
    [ "$(locked)" != "$was" ] && break        # the power button
    loud=$((5 + i)); [ $loud -gt 100 ] && loud=100
    bright=$((2 + i / 4)); [ $bright -gt 24 ] && bright=24
    [ $((i % 4)) = 0 ] && echo "sound chime alarm $loud" >> $A/request
    light $bright; nap; light 0; nap
    i=$((i + 1))
  done
  if [ "$(locked)" = 1 ]; then light 0
  elif [ "$was" = 1 ]; then light "$(cat /tmp/pumpkin_light 2>/dev/null || echo "${level:-0}")"
  else light "${level:-0}"; fi
  rm -f $D/ringing $D/stop
  log "stopped"
}
own() { [ -x ./audio/btmusic ] && [ ! -e $A/amazon ]; }   # audio.sh then connects the speakers itself

fired= ready=
while :; do
  if [ -e $D/test ]; then rm -f $D/test; own || connect & ring; fi
  if [ -s $D/set ]; then
    read -r at days < $D/set
    now=$(date +%H:%M); today=$(date +%F)
    # minutes from now to the alarm (1xx - 100: "08" is not an octal number)
    left=$(( ( (1${at%:*} - 100) * 60 + 1${at#*:} - 100 - (1${now%:*} - 100) * 60 - (1${now#*:} - 100) + 1440 ) % 1440 ))
    if [ "$days" != weekdays ] || [ "$(date +%u)" -le 5 ]; then
      if [ $left -gt 0 ] && [ $left -le 3 ] && [ "$ready" != "$today $at" ]; then ready="$today $at"; own || connect; fi
      if [ $left = 0 ] && [ "$fired" != "$today $at" ]; then fired="$today $at"; ring; fi
    fi
  fi
  pause 5
done
