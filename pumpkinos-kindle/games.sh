#!/bin/sh
# The games table: the Kindle hosts multiplayer games, phones on the same Wi-Fi play on a web page (docs/GAMES.md).
# Off unless switched on (the Games app); off again when Palm OS ends, and after 3 hours with nobody at the table.
# Reads PALM/Games/request ("on" / "off" / "game NAME LANG [MODE]": start a game for the table from the Kindle; MODE: Bingo's kind). Writes PALM/Games/state: "off", or "on", the page address, the Wi-Fi name.
# Words for Tilewords: the Dict packs eng-deu / deu-eng if installed, else PALM/Games/words.txt, else every word counts.
cd "$(dirname "$0")" || exit 1
D=vfs/app_card/PALM/Games
PORT=${GAMES_PORT:-8765}
PID=""
STARTED=0
mkdir -p "$D"

myip() { ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p' | head -1; }
door() {  # door open|shut: the firewall drops incoming connections
  command -v iptables > /dev/null || return 0
  while iptables -D INPUT -i "${DEV_WIFI_IF:-wlan0}" -p tcp --dport $PORT -j ACCEPT 2>/dev/null; do :; done
  while iptables -D OUTPUT -o "${DEV_WIFI_IF:-wlan0}" -p tcp --sport $PORT -j ACCEPT 2>/dev/null; do :; done
  [ "$1" = open ] || return 0
  iptables -I INPUT -i "${DEV_WIFI_IF:-wlan0}" -p tcp --dport $PORT -j ACCEPT 2>/dev/null
  iptables -I OUTPUT -o "${DEV_WIFI_IF:-wlan0}" -p tcp --sport $PORT -j ACCEPT 2>/dev/null
}
state() { printf '%s\n' "$@" > "$D/state.new" && mv "$D/state.new" "$D/state"; }
stop() {
  [ -n "$PID" ] && kill "$PID" 2>/dev/null
  PID=""
  rm -f "$D/table"
  door shut
  state off
}
start() {
  [ -n "$PID" ] && return
  IP=$(myip)
  [ -n "$IP" ] || { state "off" "no Wi-Fi"; return; }
  # the word check of Tilewords: the headwords of an installed Dict pack (English: eng-deu, German: deu-eng), else a
  # list in PALM/Games/words.txt (one word per line), else every word counts
  W=""
  [ -s "$D/words.txt" ] && W="$D/words.txt"
  [ -s vfs/app_card/PALM/Dict/eng-deu/info ] && W="$W en=vfs/app_card/PALM/Dict/eng-deu"
  [ -s vfs/app_card/PALM/Dict/deu-eng/info ] && W="$W de=vfs/app_card/PALM/Dict/deu-eng"
  rm -f "$D/table"
  ./bin/pumpkin-games $PORT $W out="$D/table" radio=vfs/app_card/PALM audio=vfs/app_card/PALM/Audio > "$D/log" 2>&1 &
  PID=$!
  STARTED=$(date +%s)
  door open
  state on "http://$IP:$PORT/" "$(iwgetid -r 2>/dev/null)"
}

trap 'stop; exit 0' INT TERM HUP
rm -f "$D/request"
stop
while :; do
  if [ -f "$D/request" ]; then
    R=$(head -1 "$D/request"); rm -f "$D/request"
    case "$R" in
      on) start ;;
      off) stop ;;
      game\ *)   # "game tilewords en" / "game none": the Games app on the Kindle starts (or ends) a game for the table; only 127.0.0.1 may
        set -- $R
        [ -n "$PID" ] && curl -s -m 5 -d "game=$2&lang=${3:-en}&mode=${4:-}&deck=4" "http://127.0.0.1:$PORT/api/kstart" > /dev/null 2>&1 ;;
    esac
  fi
  if [ -n "$PID" ]; then
    if ! kill -0 "$PID" 2>/dev/null; then stop
    elif [ $(( $(date +%s) - STARTED )) -gt 10800 ]; then stop   # three hours: somebody forgot it
    fi
  fi
  usleep 400000 2>/dev/null || sleep 1   # a start asked in the app should show within a moment (busybox on the Kindle has no fractional sleep)
done
