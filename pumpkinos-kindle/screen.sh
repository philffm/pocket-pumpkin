#!/bin/sh
# System > Connections > Screen in browser: shows the Kindle's screen as a web page on this network; with control
# switched on as well, clicks and typing on the page work on the Kindle.
# Off unless switched on there; off again when Palm OS ends, and after 30 minutes with nobody looking.
# Reads PALM/Screen/request ("on" / "off" / "control on" / "control off" / "cast find" / "cast show ADDRESS"), writes
# PALM/Screen/casts (Chromecasts: "s|looking/ready/sending/sent/failed", "c|address|name") and PALM/Screen/state: "off", or "on",
# the address, the code and "control" or "view".
cd "$(dirname "$0")" || exit 1
D=vfs/app_card/PALM/Screen
PORT=8088
PID=""
CONTROL=""
PIPE=/tmp/pumpkin-remote
mkdir -p "$D"

myip() { ifconfig wlan0 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p' | head -1; }
door() {  # door open|shut: the firewall drops incoming connections
  command -v iptables > /dev/null || return 0
  while iptables -D INPUT -i wlan0 -p tcp --dport $PORT -j ACCEPT 2>/dev/null; do :; done
  while iptables -D OUTPUT -o wlan0 -p tcp --sport $PORT -j ACCEPT 2>/dev/null; do :; done
  [ "$1" = open ] || return 0
  iptables -I INPUT -i wlan0 -p tcp --dport $PORT -j ACCEPT 2>/dev/null
  iptables -I OUTPUT -o wlan0 -p tcp --sport $PORT -j ACCEPT 2>/dev/null
}
# Chromecast (cast.sh), in the background: finding takes a while
CASTTO=""
casts() { { echo "s|$1"; [ -f "$D/found" ] && sed 's/^/c|/' "$D/found"; } > "$D/casts.new" && mv "$D/casts.new" "$D/casts"; }
castfind() { rm -f "$D/found"; casts looking; { ./cast.sh find > "$D/found"; casts ready; } & }
castshow() {
  [ -n "$PID" ] || return
  CASTTO=$1; IP=$(myip)
  [ -n "$IP" ] || { casts failed; return; }
  casts sending
  { if ./cast.sh show "$1" "http://$IP:$PORT/?c=$CODE"; then casts sent; else casts failed; fi; } &
}
state() { printf '%s\n' "$@" > "$D/state.new" && mv "$D/state.new" "$D/state"; }
stop() {
  [ -n "$CASTTO" ] && { ./cast.sh stop "$CASTTO" & CASTTO=""; }
  [ -n "$PID" ] && kill "$PID" 2>/dev/null
  PID=""; CODE=""; SHOWN=""; CONTROL=""
  rm -f "$PIPE"
  door shut
  state off
}
start() {
  [ -n "$PID" ] && return
  CODE=$(tr -dc 0-9 < /dev/urandom | head -c 6)
  serve
  door open
}
serve() {
  if [ -n "$CONTROL" ]; then
    rm -f "$PIPE"; mkfifo -m 600 "$PIPE"
    SCREEN_CODE=$CODE SCREEN_CONTROL=1 ./bin/pumpkin-screen $PORT &
  else
    rm -f "$PIPE"
    SCREEN_CODE=$CODE ./bin/pumpkin-screen $PORT &
  fi
  PID=$!
}
control() {  # control 1|"": the same code, the server again
  [ -n "$PID" ] || return
  CONTROL=$1; SHOWN=""
  kill "$PID" 2>/dev/null; wait "$PID" 2>/dev/null
  serve
}

trap 'stop; exit 0' INT TERM HUP
rm -f "$D/request" "$D/casts" "$D/found"
stop
while :; do
  if [ -f "$D/request" ]; then
    R=$(head -1 "$D/request"); rm -f "$D/request"
    case "$R" in on) start ;; off) stop ;; "control on") control 1 ;; "control off") control "" ;; "cast find") castfind ;; "cast show "*) castshow "${R#cast show }" ;; esac
  fi
  if [ -n "$PID" ]; then
    if ! kill -0 "$PID" 2>/dev/null; then stop
    else   # the address changes with the network
      IP=$(myip)
      NOW="$IP $CODE $CONTROL"
      [ "$NOW" != "$SHOWN" ] && { SHOWN=$NOW; MODE=view; [ -n "$CONTROL" ] && MODE=control; state on "${IP:+$IP:$PORT}" "$CODE" "$MODE"; }
    fi
  fi
  sleep 2
done
