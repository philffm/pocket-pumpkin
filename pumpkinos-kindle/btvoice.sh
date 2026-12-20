#!/bin/sh
# btvoice.sh: the Bluetooth headset's microphone (experimental; kernel modules and btphone from tools/btmic,
# in ./audio). Amazon's Bluetooth is stopped while the headset is in use, so there is no music then; it is
# started again however this ends.
#   load                            load the kernel modules (once after a reboot; fails quietly elsewhere)
#   can                             is it possible here?
#   record MIC.raw SPK.raw SECONDS  play SPK into the headset and record it, both 8 kHz 16-bit mono
#   talk SPK.fifo HEARD.raw         until killed: play what is written to SPK; each thing said appears as HEARD
#   call                            until killed: for any app, record plughw:Loopback,1,0 and play plughw:Loopback,0,1
cd "$(dirname "$0")"
H=./audio
BTCONF=/var/local/zbluetooth/bt_config.conf
LOCK=/tmp/btvoice.lock
OUT=/tmp/btvoice.log
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./btvoice.log; }

load() {
  [ -f $H/btcvsd_raw.ko ] || return 1
  [ -c /dev/btcvsd ] || insmod $H/btcvsd_raw.ko 2>>./btvoice.log
  grep -q Loopback /proc/asound/cards 2>/dev/null || insmod $H/snd-aloop.ko 2>>./btvoice.log
}
can() { [ -c /dev/btcvsd ] && { kbt_has || { [ -x $H/btphone ] && [ -f $BTCONF ]; }; }; }

# kbt (our own Bluetooth program) does all of this itself, over the link the music already uses: nothing is disconnected,
# the keyboard stays. It is told the pipes or files; its answer is in DIR/call. btphone is only the older way.
KBT=${KBT_KEYS:-/var/local/kbt}
kbt_has() { [ -s /tmp/kbt.pid ] && kill -0 "$(cat /tmp/kbt.pid)" 2>/dev/null && [ -p "$KBT/ctl" ]; }
kbt_call() {  # kbt_call SECONDS MIC SPK [HEARD]: until the call ends, or SECONDS after it is up (0: no limit)
  own=1; rm -f "$KBT/call"; : > $OUT
  trap finish EXIT; trap 'exit 1' INT TERM HUP
  secs=$1; shift
  echo "call $*" > "$KBT/ctl"
  said= t=0
  while kbt_has; do
    st=$(cat "$KBT/call" 2>/dev/null)
    case $st in
      up) [ -n "$said" ] || { said=1; echo "audio up" >> $OUT; }
          [ "$secs" -gt 0 ] && [ $t -ge "$secs" ] && { echo "time is up" >> $OUT; return 0; }
          t=$((t + 1));;
      failed*|off) echo "$st" >> $OUT; [ -n "$said" ]; return;;
    esac
    sleep 1
  done
  echo "failed: kbt stopped" >> $OUT
  return 1
}

PIDS= MAIN= own=
finish() {
  trap - EXIT
  [ -n "$own" ] && kbt_has && echo hangup > "$KBT/ctl"
  [ -n "$PIDS" ] && kill $PIDS 2>/dev/null
  if [ -n "$MAIN" ]; then kill $MAIN 2>/dev/null; wait $MAIN 2>/dev/null; fi
  if [ -z "$own" ]; then start btmanagerd >/dev/null 2>&1; rm -rf $LOCK /tmp/kbt.yield; fi
  rm -f /tmp/btvoice.mic /tmp/btvoice.spk /tmp/btvoice.level
  log "$([ -n "$own" ] && echo "call over" || echo "Bluetooth back")"
}
take() {  # one user at a time
  # the headset for a call is the one that is connected now (kbt knows it), not the first paired one
  if [ -s /tmp/kbt.pid ]; then
    BTPHONE_ADDR=$(awk -F'|' '$1 == "a" && $5 == 1 { print $2; exit }' "${KBT_KEYS:-/var/local/kbt}/state" 2>/dev/null)
    [ -n "$BTPHONE_ADDR" ] || { echo "no speaker or headset is connected" > $OUT; log "nothing connected: no other one is called"; exit 3; }
    export BTPHONE_ADDR
  fi
  if [ -d $LOCK ] && grep -q audio.sh /proc/$(cat $LOCK/pid 2>/dev/null)/cmdline 2>/dev/null; then   # music has the chip: ask for it
    echo release >> vfs/app_card/PALM/Audio/request
    n=0; while [ -d $LOCK ] && [ $n -lt 15 ]; do sleep 1; n=$((n + 1)); done
  fi
  if [ -d $LOCK ] && grep -q kbt.sh /proc/$(cat $LOCK/pid 2>/dev/null)/cmdline 2>/dev/null; then   # kbt has it
    echo $$ > /tmp/kbt.yield
    n=0; while [ -d $LOCK ] && [ $n -lt 15 ]; do sleep 1; n=$((n + 1)); done
  fi
  if ! mkdir $LOCK 2>/dev/null; then kill -0 "$(cat $LOCK/pid 2>/dev/null)" 2>/dev/null && { echo "busy" > $OUT; exit 3; }; fi
  echo $$ > $LOCK/pid
  : > $OUT
  trap finish EXIT; trap 'exit 1' INT TERM HUP
  stop acsbtfd >/dev/null 2>&1; stop btmanagerd >/dev/null 2>&1
  sleep 2
}

case $1 in
  load) load;;
  can) can;;
  record) can || exit 2
    if kbt_has; then kbt_call "${4:-9}" "$2" "$3"; rc=$?
    else take; $H/btphone $BTCONF "$2" "$3" "$4" > $OUT 2>&1 & MAIN=$!; wait $MAIN; rc=$?; MAIN=; fi
    log "record: $(tail -n 1 $OUT)"
    exit $rc;;
  talk) can || exit 2
    rm -f "$3"
    if kbt_has; then kbt_call 0 /dev/null "$2" "$3"
    else take; $H/btphone $BTCONF /dev/null "$2" 0 "$3" > $OUT 2>&1 & MAIN=$!; wait $MAIN; MAIN=; fi
    log "talk: $(tail -n 1 $OUT)";;
  call) can && grep -q Loopback /proc/asound/cards || exit 2
    kbt_has || take
    rm -f /tmp/btvoice.mic /tmp/btvoice.spk; mkfifo /tmp/btvoice.mic /tmp/btvoice.spk
    A="-t raw -f S16_LE -r 8000 -c 1 --period-time=20000 --buffer-time=120000"
    sh -c "exec aplay -q -D plughw:Loopback,0,0 $A < /tmp/btvoice.mic" 2>>./btvoice.log & PIDS=$!
    sh -c "exec arecord -q -D plughw:Loopback,1,1 $A > /tmp/btvoice.spk" 2>>./btvoice.log & PIDS="$PIDS $!"
    if kbt_has; then kbt_call 0 /tmp/btvoice.mic /tmp/btvoice.spk
    else
      $H/btphone $BTCONF /tmp/btvoice.mic /tmp/btvoice.spk > $OUT 2>&1 & MAIN=$!
      wait $MAIN; MAIN=
    fi
    log "call: $(tail -n 1 $OUT)";;
  *) echo "usage: btvoice.sh load|can|record|talk|call"; exit 2;;
esac
