#!/bin/sh
# The Mac app's helper: it runs the emulator (bin/pumpkin-mac*, a program of its own) on two pipes, /tmp/mac.out (its
# screen) and /tmp/mac.in (the pointer), and stops it in its tracks while the app is not in front. Requests in
# PALM/Mac/request: start, pause, resume, quit, full. How it is in PALM/Mac/state: running, ended, missing (and full, which the app writes while the viewer has the screen).
# Your own files go in pumpkin/mac/: disk1.dsk (a disk it can start from) and the ROM of your own machine,
# vMac.ROM (128 KB: a Mac Plus) or Mac128K.ROM (64 KB: a Mac 512K).
cd "$(dirname "$0")" || exit 1
D=$PWD/vfs/app_card/PALM/Mac
M=${MAC_FILES:-${PUMPKIN_HOME:-$PWD}/mac}   # on the drive, also when Palm OS runs from RAM (encryption)
BIN=${MAC_BIN:-$PWD/bin}
P=${MAC_PIPES:-/tmp}
PID=
PP=
VP=
LOCKED=
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }

alive() { [ -n "$PID" ] && [ -d /proc/$PID ] && ! grep -q '^State:.*Z' /proc/$PID/status 2>/dev/null; }
say() { echo "$1" > "$D/state.tmp" && mv "$D/state.tmp" "$D/state"; }
start() {
  if alive; then kill -CONT $PID; say running; return; fi
  E=
  if [ -f "$M/vMac.ROM" ]; then E=pumpkin-macplus; elif [ -f "$M/Mac128K.ROM" ]; then E=pumpkin-mac512k; fi
  [ -n "$E" ] && [ -f "$M/disk1.dsk" ] && [ -x "$BIN/$E" ] || { say missing; return; }
  rm -f $P/mac.in $P/mac.out $P/mac.keep
  mkfifo $P/mac.in $P/mac.out || { say ended; return; }
  exec 3<>$P/mac.in 4<>$P/mac.out   # held here: no end of file while the app is away
  ( cd "$M" && exec "$BIN/$E" <&3 >&4 3<&- 4<&- ) 2>>"$D/log" &
  PID=$!
  say running
}
# the disk is closed properly: q, while what it still draws is taken away so that it can hear it
quit() {
  if alive; then
    kill -CONT $PID
    cat <&4 >/dev/null & drain=$!
    echo q >&3
    i=0; while alive && [ $i -lt 8 ]; do sleep 1; i=$((i + 1)); done
    alive && kill -9 $PID
    wait $PID 2>/dev/null
    kill $drain 2>/dev/null
  fi
  PID=
  exec 3>&- 4>&-
  rm -f $P/mac.in $P/mac.out $P/mac.keep
}
# Full screen: Palm OS is frozen where it is (nothing closes; keyboard and mouse stay connected) and the viewer shows
# the running Mac on the whole panel. Back there, Palm OS goes on and draws its screen again.
thaw() { [ -n "$PP" ] && kill -CONT $PP 2>/dev/null; PP=; }
full() {
  alive || { say ended; return; }
  [ -x "$BIN/pumpkin-vmac" ] || { say running; return; }
  kill -CONT $PID
  rm -f "$D/../fast"
  r=$(cat "$D/../rotate" 2>/dev/null)
  PP=$(pidof pumpkin)
  [ -n "$PP" ] && kill -STOP $PP
  l=$(cat "$D/../keyboard" 2>/dev/null); case $l in ''|0*) l=qwertz ;; *) l=us ;; esac   # System's first layout is the German one
  "$BIN/pumpkin-vmac" "$P" "${r:-90}" $PID $l >>"$D/log" 2>&1 &
  VP=$!
  wait $VP
  VP=
  : > "${MAC_REPAINT:-/tmp/pumpkin-repaint}"
  if alive; then say running; else quit; say ended; fi   # said before Palm OS goes on and looks
  thaw
}
# the app turned the screen and did not get to turn it back
unturn() {
  [ -f "$D/rotate.was" ] || return 0
  r=$(cat "$D/rotate.was")
  case $r in 90|180|270) ;; *) r=0 ;; esac
  echo "$r" > "$D/../rotate"
  rm -f "$D/rotate.was"
}

mkdir -p "$D"
rm -f "$D/request" "$D/state" "$D/log" "$D/view"
unturn
trap '[ -n "$VP" ] && { kill $VP 2>/dev/null; wait $VP; }; thaw; quit; say ended; unturn; exit 0' TERM INT HUP
while :; do
  if [ -s "$D/request" ]; then   # not one still being written
    mv "$D/request" "$D/request.run"
    read -r verb rest < "$D/request.run"
    rm -f "$D/request.run"
    case $verb in
      start|resume) start ;;
      pause) alive && kill -STOP $PID ;;
      quit) quit; say ended ;;
      full) full ;;
    esac
  fi
  # the lock screen runs on top of the app, which gets no word of it: PALM/asleep (Lock keeps it) stops the Mac
  if [ -f "$D/../asleep" ]; then
    [ -z "$LOCKED" ] && alive && { kill -STOP $PID; LOCKED=1; rm -f "$D/../fast"; }
  elif [ -n "$LOCKED" ]; then
    LOCKED=
    alive && kill -CONT $PID
  fi
  [ -n "$PID" ] && ! alive && { quit; say ended; }
  pause 1
done
