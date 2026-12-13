#!/bin/sh
# alarm.sh: the Clock app's alarm. Started by run.sh, so it rings whichever app is open.
# PALM/Alarm/set holds "HH:MM daily|weekdays" while the alarm is on; "test" rings once now, "stop" ends ringing.
# Ringing: the front light blinks and a chime plays on the Bluetooth speaker, both growing, for about three
# minutes, until the power button or "tap to stop" in Clock. Three minutes before, a speaker is connected.
D=vfs/app_card/PALM/Alarm
A=vfs/app_card/PALM/Audio
mkdir -p $D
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
# Sound on our own Bluetooth stack (./audio/btmusic, from tools/btmic): Amazon's is stopped while it rings and
# started again however it ends. Without btmusic, or when no speaker answers, Amazon's plays the chime.
H=./audio
BTCONF=/var/local/zbluetooth/bt_config.conf
LOCK=/tmp/btvoice.lock                 # shared with btvoice.sh: one user of the Bluetooth chip
TONE=/tmp/alarm.raw
MUSIC= TOOK=
own_can() { [ -x $H/btmusic ] && [ -x $H/ffmpeg ] && [ -f $BTCONF ]; }
own_take() {
  own_can || return 1
  $H/ffmpeg -v error -nostdin -y -i ./sounds/chime.wav -ac 2 -ar 44100 -f s16le $TONE 2>>./alarm.log || return 1
  head -c 264600 /dev/zero >> $TONE     # a pause of 1.5 s between chimes
  mkdir $LOCK 2>/dev/null || return 1
  echo $$ > $LOCK/pid; TOOK=1
  echo stop >> $A/request; sleep 1
  stop acsbtfd >/dev/null 2>&1; stop btmanagerd >/dev/null 2>&1; sleep 2
}
stop_music() {   # ask, and insist after 5 s: Amazon's Bluetooth must get the chip back
  [ -n "$MUSIC" ] || return 0
  kill $MUSIC 2>/dev/null
  ( sleep 5; kill -9 $MUSIC 2>/dev/null ) >/dev/null 2>&1 & guard=$!
  wait $MUSIC 2>/dev/null; kill $guard 2>/dev/null; MUSIC=
}
own_give() {
  stop_music
  if [ -n "$TOOK" ]; then start btmanagerd >/dev/null 2>&1; rm -rf $LOCK; TOOK=; log "Bluetooth back"; fi
}
speakers() {   # addresses in your order; "-": btmusic picks the paired speaker itself
  if [ -s $D/speakers ]; then cat $D/speakers; else echo -; fi
}
ring() {   # gently: the sound and the light grow over about two minutes, then stay for one more
  : > $D/ringing
  was=$(locked); level=$(lipc-get-prop com.lab126.powerd flIntensity 2>/dev/null); i=0
  log "ringing"
  queue=$(speakers) mode=own tries=0 up=
  own_take || mode=amazon
  while [ $i -lt 150 ]; do
    [ -e $D/stop ] && break
    [ "$(locked)" != "$was" ] && break        # the power button
    if [ $mode = own ]; then
      if [ -n "$MUSIC" ] && kill -0 $MUSIC 2>/dev/null; then
        if [ -z "$up" ]; then
          if grep -q "audio up" /tmp/alarm-bt.log 2>/dev/null; then up=1; log "playing on our own Bluetooth"
          else tries=$((tries + 1)); [ $tries -gt 16 ] && stop_music
          fi
        fi
      else   # not started yet, or that speaker did not answer (or left): the next one
        set -- $queue
        if [ $# -gt 0 ]; then
          mac=$1; shift; queue="$*"; [ "$mac" = - ] && mac=
          : > /tmp/alarm-bt.log
          $H/btmusic $BTCONF $TONE "$mac" 100 > /tmp/alarm-bt.log 2>&1 & MUSIC=$!
          tries=0 up=
        else
          log "no speaker answered our stack: trying Amazon's"; own_give; mode=amazon; sleep 4; connect &
        fi
      fi
    else
      loud=$((5 + i)); [ $loud -gt 100 ] && loud=100
      [ $((i % 4)) = 0 ] && echo "sound chime alarm $loud" >> $A/request
    fi
    bright=$((2 + i / 4)); [ $bright -gt 24 ] && bright=24
    light $bright; nap; light 0; nap
    i=$((i + 1))
  done
  own_give
  if [ "$(locked)" = 1 ]; then light 0
  elif [ "$was" = 1 ]; then light "$(cat /tmp/pumpkin_light 2>/dev/null || echo "${level:-0}")"
  else light "${level:-0}"; fi
  rm -f $D/ringing $D/stop
  log "stopped"
}

# left behind by a killed run: give the chip back
if [ -d $LOCK ] && ! kill -0 "$(cat $LOCK/pid 2>/dev/null)" 2>/dev/null; then
  pkill btmusic 2>/dev/null; start btmanagerd >/dev/null 2>&1; rm -rf $LOCK
fi
trap own_give EXIT
trap 'exit 1' INT TERM HUP

fired= ready=
while :; do
  if [ -e $D/test ]; then rm -f $D/test; own_can || connect & ring; fi
  if [ -s $D/set ]; then
    read -r at days < $D/set
    now=$(date +%H:%M); today=$(date +%F)
    # minutes from now to the alarm (1xx - 100: "08" is not an octal number)
    left=$(( ( (1${at%:*} - 100) * 60 + 1${at#*:} - 100 - (1${now%:*} - 100) * 60 - (1${now#*:} - 100) + 1440 ) % 1440 ))
    if [ "$days" != weekdays ] || [ "$(date +%u)" -le 5 ]; then
      if [ $left -gt 0 ] && [ $left -le 3 ] && [ "$ready" != "$today $at" ]; then ready="$today $at"; own_can || connect; fi
      if [ $left = 0 ] && [ "$fired" != "$today $at" ]; then fired="$today $at"; ring; fi
    fi
  fi
  sleep 5
done
