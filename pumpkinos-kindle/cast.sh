#!/bin/sh
# cast.sh find                prints "address|name" of the Chromecasts on this network (asks every address of it)
# cast.sh show ADDRESS URL    the page on that Chromecast, through the DashCast receiver
# cast.sh stop ADDRESS
cd "$(dirname "$0")" || exit 1

ask() {   # ask ADDRESS: a Chromecast says its name on port 8008
  n=$(curl -s -m 2 "http://$1:${CAST_INFO_PORT:-8008}/setup/eureka_info?params=name" | sed -n 's/.*"name" *: *"\([^"|]*\)".*/\1/p' | head -1)
  [ -n "$n" ] && echo "$1|$n"
}

talk() {   # talk ADDRESS what [url]: openssl carries the bytes, cast.lua speaks
  F=/tmp/cast.$$
  rm -f "$F" "$F.r"; mkfifo -m 600 "$F" || return 1
  A=$1; shift
  openssl s_client -connect "$A:${CAST_PORT:-8009}" -quiet < "$F" 2>/dev/null |
    { lua ./cast.lua "$@"; echo $? > "$F.r"; } > "$F" &
  # openssl would sit on the open connection for good: end it once cast.lua is done, or after 20 s
  i=0; while [ $i -lt 20 ] && [ ! -s "$F.r" ]; do sleep 1; i=$((i + 1)); done
  R=$(cat "$F.r" 2>/dev/null)
  pkill -f "s_client -connect $A:" 2>/dev/null
  rm -f "$F" "$F.r"
  return ${R:-1}
}

case $1 in
  find)
    ip=${CAST_NET:-$(ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | sed -n 's/.*inet addr:\([0-9]*\.[0-9]*\.[0-9]*\)\..*/\1/p' | head -1)}
    [ -n "$ip" ] || exit 1
    i=1
    while [ $i -le 254 ]; do
      ask "$ip.$i" &
      [ $((i % 32)) -eq 0 ] && wait
      i=$((i + 1))
    done
    wait ;;
  show) case $2 in ''|*[!0-9.]*) exit 1 ;; esac; talk "$2" show "$3" ;;
  stop) case $2 in ''|*[!0-9.]*) exit 1 ;; esac; talk "$2" stop ;;
  *) exit 1 ;;
esac
