#!/bin/sh
# Tailscale on the Kindle, steered by the Tailscale app (through shelf.sh). An add-on: nothing of Tailscale is part of
# the package. "install" fetches Tailscale's own ARM build from pkgs.tailscale.com (two files, tailscale and
# tailscaled, in pumpkin/tailscale/ on the drive); a smaller one of your own (tools/tailscale/build.sh) goes there as
# the one file "combined" and is then preferred. State and keys stay off the drive.
#   tailscale.sh state      "none" (not installed), "installing", "error TEXT", "off", "starting", "login URL" or "on ADDRESS"
#   tailscale.sh install    downloads the program, checks it and puts it in place
#   tailscale.sh on|off     off also ends the daemon, which gives its memory back
#   tailscale.sh auto 0|1   start it with Palm OS
#   tailscale.sh boot       run.sh at start: on, when "auto" is chosen
#   tailscale.sh logout     leave the tailnet
H=${PUMPKIN_HOME:-$(cd "$(dirname "$0")" && pwd)}
D=$H/tailscale
AUTO=$H/tailscale/auto
T=${TS_DIR:-/var/local/tailscale}
SOCK=/var/run/tailscale.sock
LOG=/var/tmp/tailscale-up.log
NOTE=/var/tmp/tailscale.install   # "installing" or "error TEXT" while there is no program
VERSION=1.106.6
URL=${TS_URL:-https://pkgs.tailscale.com/stable/tailscale_${VERSION}_arm.tgz}
SUM=${TS_SUM:-ea9d0c86cc5018233ad4a0669e0ddda5de9b38c97d86782ff59cbfee04d620fc}

ts() { "$T/tailscale" --socket=$SOCK "$@"; }
running() { pidof tailscaled >/dev/null 2>&1; }
present() { [ -f "$D/combined" ] || { [ -f "$D/tailscale" ] && [ -f "$D/tailscaled" ]; }; }
installed() { present && [ -c /dev/net/tun ]; }

daemon() {   # a "combined" file picks its role from the name it is called by
  mkdir -p "$T" && chmod 700 "$T"
  for n in tailscale tailscaled; do
    if [ -f "$D/combined" ]; then ln -sf "$D/combined" "$T/$n"; else ln -sf "$D/$n" "$T/$n"; fi
  done
  running && return 0
  nohup "$T/tailscaled" --state="$T/tailscaled.state" --statedir="$T" --socket=$SOCK --tun=tailscale0 \
    > /var/tmp/tailscaled.log 2>&1 </dev/null &
  i=0; while [ ! -S $SOCK ] && [ $i -lt 15 ]; do sleep 1; i=$((i + 1)); done
}

state() {
  if ! installed; then
    [ -c /dev/net/tun ] || { echo "error This Kindle has no tunnel device: Tailscale does not run on it."; return; }
    if [ -s $NOTE ]; then cat $NOTE; else echo none; fi
    return
  fi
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

install() {
  installed && return 0
  echo installing > $NOTE
  mkdir -p "$D"
  tmp=$D/download.tgz
  dir=tailscale_${VERSION}_arm
  if ! curl -fsSL --max-time 1800 -o "$tmp" "$URL"; then echo "error The download did not work. Is Wi-Fi on?" > $NOTE
  elif [ "$(sha256sum "$tmp" | cut -c1-64)" != "$SUM" ]; then echo "error The download was damaged. Try again." > $NOTE
  elif ! { rm -rf "$D/$dir" && tar xzf "$tmp" -C "$D" "$dir/tailscale" "$dir/tailscaled" &&
           mv "$D/$dir/tailscale" "$D/$dir/tailscaled" "$D/"; }; then echo "error Could not unpack it. Is the drive full?" > $NOTE
  else rm -f $NOTE; fi
  rm -rf "$tmp" "$D/$dir"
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
  install) install ;;
  off) off ;;
  auto) mkdir -p "$H/tailscale"; if [ "${2:-0}" = 1 ]; then : > "$AUTO"; else rm -f "$AUTO"; fi ;;
  boot) [ -f "$AUTO" ] && on ;;
  logout) installed && daemon && ts logout ;;
  *) echo "usage: tailscale.sh state|install|on|off|auto 0|1|boot|logout" >&2; exit 2 ;;
esac
