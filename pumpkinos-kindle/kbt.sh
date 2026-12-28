#!/bin/sh
# kbt.sh: the Kindle's Bluetooth in our own program (bluetooth/kbt, from tools/kbt): sound and a keyboard at once.
# keyboard.sh runs this when the program is there; the file bluetooth/kbt.off goes back to Amazon's stack and
# kindle-hid-passthrough. Amazon's Bluetooth is stopped while it runs and started again at the end. It gives the
# radio away to the headset microphone and calls (btvoice.sh, /tmp/kbt.yield) and takes it back afterwards.
# Pairings are kept in /var/local/kbt, not on the USB drive. Same requests and state as keyboard.sh (PALM/Keyboard).
cd "$(dirname "$0")"
# "kbt.sh can": is this the way here? Not without the program or a radio it knows (/dev/stpbt), not when it was
# switched off (bluetooth/kbt.off) or did not start (/tmp/kbt.failed), and not for someone whose keyboards are all
# Low Energy ones, which only kindle-hid-passthrough speaks.
can() {
  [ -x "${KBT_BIN:-./bluetooth/kbt}" ] && [ -c "${KBT_DEV:-/dev/stpbt}" ] && [ ! -e ./bluetooth/kbt.off ] && [ ! -e /tmp/kbt.failed ] || return 1
  c=${KHP_DIR:-/mnt/us/kindle_hid_passthrough}/devices.conf
  ! { grep -qi '[[:space:]]ble[[:space:]]' "$c" 2>/dev/null && ! grep -qi '[[:space:]]classic[[:space:]]' "$c"; }
}
[ "$1" = can ] && { can; exit; }
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
D=${KBD_DIR:-./vfs/app_card/PALM/Keyboard}
K=${KBT_KEYS:-/var/local/kbt}
KHP=${KHP_DIR:-/mnt/us/kindle_hid_passthrough}
CONF=${KBT_BTCONF:-/var/local/zbluetooth/bt_config.conf}
LOCK=/tmp/btvoice.lock      # one user of the radio (audio.sh, btvoice.sh)
FIFO=/tmp/kbt.audio
PIDF=/tmp/kbt.pid
BIN=${KBT_BIN:-./bluetooth/kbt}
PID= HELD=

alive() { [ -n "$PID" ] && kill -0 $PID 2>/dev/null; }
start() {
  alive && return 0
  [ -s $PIDF ] && { kill "$(cat $PIDF)" 2>/dev/null; rm -f $PIDF; }   # one left over from a script that died
  mkdir $LOCK 2>/dev/null || { [ -n "$HELD" ] || return 1; }
  echo $$ > $LOCK/pid; HELD=1
  command stop acsbtfd >/dev/null 2>&1; command stop btmanagerd >/dev/null 2>&1
  pkill btmusic 2>/dev/null; pkill -f kindle-hid-passthrough 2>/dev/null; sleep 2
  mkdir -p "$K"; chmod 700 "$K"; rm -f "$K/ctl" "$K/state"
  BTMUSIC_GAIN=/tmp/audio-gain BTMUSIC_KEYS=$PWD/vfs/app_card/PALM/Audio/request \
    "$BIN" -d "$K" -a $FIFO -b "$CONF" -k "$KHP/cache/pairing_keys.json" -n "$KHP/devices.conf" >> ./bluetooth/kbt.log 2>&1 &
  PID=$!; echo $PID > $PIDF
  i=0; while [ $i -lt 8 ] && alive && [ ! -p "$K/ctl" ]; do sleep 1; i=$((i + 1)); done   # ready for commands
}
stop() {
  if [ -n "$PID" ]; then
    kill $PID 2>/dev/null
    ( sleep 5; kill -9 $PID 2>/dev/null ) >/dev/null 2>&1 & g=$!
    wait $PID 2>/dev/null; kill $g 2>/dev/null; PID=
  fi
  rm -f $PIDF $FIFO
  if [ -n "$HELD" ]; then command start btmanagerd >/dev/null 2>&1; rm -rf $LOCK; HELD=; fi
}
state() {
  if alive && [ -f "$K/state" ]; then cp "$K/state" "$D/state.tmp"; else printf 'tool|1\non|0\nscan|0\npair|0\n' > "$D/state.tmp"; fi
  mv "$D/state.tmp" "$D/state"
}
yielding() { [ -s /tmp/kbt.yield ] && kill -0 "$(cat /tmp/kbt.yield)" 2>/dev/null; }
send() { alive && [ -p "$K/ctl" ] && echo "$*" > "$K/ctl"; }
# Find My: the key file is copied to the drive by its owner; it moves to where kbt keeps its keys, off the drive
SEED=${KBT_SEED_DROP:-/mnt/us/findmy_seed.txt}
findmy_import() {
  rm -f "$D/findmy.msg"
  if [ ! -f "$SEED" ]; then echo "No findmy_seed.txt on the drive." > "$D/findmy.msg"
  elif ! tr -d '\r' < "$SEED" | head -n 1 | grep -Eq '^[0-9]{1,12} [0-9a-fA-F]{56} [0-9a-fA-F]{64}$'; then echo "That file is not a Find My key." > "$D/findmy.msg"
  elif (umask 077; mkdir -p "$K" && tr -d '\r' < "$SEED" | head -n 1 > "$K/findmy.seed.new" && mv "$K/findmy.seed.new" "$K/findmy.seed"); then
    rm -f "$SEED"; send findmy reload
  else echo "The key could not be kept." > "$D/findmy.msg"; fi
}

mkdir -p "$D" ./bluetooth
rm -f "$D/request" "$D/active" "$D/state"
trap 'stop; exit 0' TERM INT HUP
WAIT=
start || WAIT=1   # the voice input has the radio just now: try again
# it did not come up (another chip, another firmware): leave the radio to the old way until the next restart
if [ -z "$WAIT" ]; then
  sleep 3
  if ! alive || [ ! -p "$K/ctl" ]; then
    echo "$(date '+%F %T') kbt does not run here: using the old way" >> ./bluetooth/kbt.log
    touch /tmp/kbt.failed; stop; exec sh ./keyboard.sh
  fi
fi
while :; do
  if yielding; then [ -n "$PID" ] && { stop; WAIT=1; }
  elif [ -n "$WAIT" ]; then start && WAIT=; fi
  if [ -f "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    verb=; addr=; rest=
    read -r verb addr rest < "$D/request.run"
    rm -f "$D/request.run"
    what=$addr   # for "aap <what> <value>"
    case $addr in *[!0-9A-Fa-f:]*) addr=;; esac
    case $verb in
      on) start;;
      off) stop; WAIT=;;
      scan) start; send scan;;
      lescan|lestop) send "$verb";;
      findmy) case $what in
          on|off) start; send "findmy $what";;
          import) start; findmy_import;;
          forget) rm -f "$K/findmy.seed" "$K/findmy.on"; send findmy reload;;
        esac;;
      aap) case "$what $rest" in "anc "[123]|"aware "[01]|"auto "[01]) send "aap $what $rest";; esac;;
      pair|connect|disconnect|remove) [ -n "$addr" ] && { start; send "$verb $addr"; };;
    esac
    state
  elif [ -f "$D/active" ]; then
    state
  fi
  # it ended by itself: give the radio back to the Kindle
  [ -n "$PID" ] && ! alive && { echo "$(date '+%F %T') kbt ended, Bluetooth back to the Kindle" >> ./bluetooth/kbt.log; stop; }
  pause 1
done
