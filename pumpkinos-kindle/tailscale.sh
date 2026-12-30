#!/bin/sh
# Tailscale on the Kindle, steered from System (shelf.sh). An add-on: the program is not part of the package, it is
# one file, tailscale/combined (client and daemon), under pumpkin/ on the drive. State and keys stay off the drive.
#   tailscale.sh state      "none" (not installed), "off", "starting", "login URL" or "on ADDRESS"
#   tailscale.sh on|off     off also ends the daemon, which gives its memory back
#   tailscale.sh auto 0|1   start it with Palm OS
#   tailscale.sh boot       run.sh at start: on, when "auto" is chosen
#   tailscale.sh logout     leave the tailnet
H=${PUMPKIN_HOME:-$(cd "$(dirname "$0")" && pwd)}
BIN=$H/tailscale/combined
AUTO=$H/tailscale/auto
T=${TS_DIR:-/var/local/tailscale}
SOCK=/var/run/tailscale.sock
LOG=/var/tmp/tailscale-up.log

ts() { "$T/tailscale" --socket=$SOCK "$@"; }
running() { pidof tailscaled >/dev/null 2>&1; }
installed() { [ -f "$BIN" ] && [ -c /dev/net/tun ]; }

daemon() {   # the one file picks its role from the name it is called by
  mkdir -p "$T" && chmod 700 "$T"
  ln -sf "$BIN" "$T/tailscale"; ln -sf "$BIN" "$T/tailscaled"
  running && return 0
  nohup "$T/tailscaled" --state="$T/tailscaled.state" --statedir="$T" --socket=$SOCK --tun=tailscale0 \
    > /var/tmp/tailscaled.log 2>&1 </dev/null &
  i=0; while [ ! -S $SOCK ] && [ $i -lt 15 ]; do sleep 1; i=$((i + 1)); done
}

state() {
  installed || { echo none; return; }
  running || { echo off; return; }
  j=$(ts status --json --peers=false 2>/dev/null)
  b=$(printf '%s\n' "$j" | sed -n 's/.*"BackendState": *"\([A-Za-z]*\)".*/\1/p' | head -1)
  case $b in
    Running) echo "on $(ts ip -4 2>/dev/null | head -1)" ;;
    NeedsLogin)
      u=$(printf '%s\n' "$j" | sed -n 's/.*"AuthURL": *"\(https:[^"]*\)".*/\1/p' | head -1)
      [ -n "$u" ] || u=$(grep -o 'https://login\.tailscale\.com/[^ ]*' $LOG 2>/dev/null | tail -1)
      if [ -n "$u" ]; then echo "login $u"; else echo starting; fi ;;
    Stopped) echo off ;;
    *) echo starting ;;
  esac
}

on() {
  installed || return 1
  daemon
  # no MagicDNS: the Kindle keeps its own name resolution. "up" waits for the sign-in, so it runs on its own.
  pkill -f 'tailscale --socket=.* up' 2>/dev/null
  nohup "$T/tailscale" --socket=$SOCK up --accept-dns=false --hostname=kindle --timeout=30m > $LOG 2>&1 </dev/null &
  sleep 4
}

off() {
  running || return 0
  pkill -f 'tailscale --socket=.* up' 2>/dev/null
  ts down >/dev/null 2>&1
  kill $(pidof tailscaled) 2>/dev/null
}

case ${1:-state} in
  state) state ;;
  on) on ;;
  off) off ;;
  auto) mkdir -p "$H/tailscale"; if [ "${2:-0}" = 1 ]; then : > "$AUTO"; else rm -f "$AUTO"; fi ;;
  boot) [ -f "$AUTO" ] && on ;;
  logout) installed && daemon && ts logout ;;
  *) echo "usage: tailscale.sh state|on|off|auto 0|1|boot|logout" >&2; exit 2 ;;
esac
