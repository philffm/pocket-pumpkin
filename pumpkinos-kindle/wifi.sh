#!/bin/sh
# System ▸ Wi-Fi: which network the Kindle is on, the ones it has saved, and switching between them. New networks
# are joined on the Kindle's own screen. Passwords are never read.
#   PALM/Wifi/active    exists while the page is open
#   PALM/Wifi/connect   written by the app: the number of a saved network in PALM/Wifi/state
#   PALM/Wifi/forget    the same, to take that network out of the Kindle's list (all its entries, the password with it)
#   PALM/Wifi/state     "now|name|address|signal 0-5" and one "n|<number>|<1 in range>|name" per saved network
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
D=${WIFIDIR:-vfs/app_card/PALM/Wifi}
NAMES=/tmp/wifi.names   # the names as wpa_cli prints them (\xNN for anything not ASCII), one per line

latin() {  # UTF-8 -> Latin-1 for the letters Palm fonts have, anything else "?"
  LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i }
    { o = ""; n = length($0)
      for (i = 1; i <= n; i++) { b = ord[substr($0, i, 1)]
        if (b < 128) { o = o substr($0, i, 1); continue }
        if (b >= 240) { i += 3; v = 63 } else if (b >= 224) { i += 2; v = 63 }
        else if (b >= 192) { v = (b - 192) * 64 + ord[substr($0, i + 1, 1)] - 128; i += 1 } else v = 63
        o = o (v >= 160 && v < 256 ? sprintf("%c", v) : "?") }
      gsub(/\|/, "/", o); print o }'
}
shown() { printf '%b\n' "$1" | latin; }

state() {
  now=$(wpa_cli -i wlan0 status 2>/dev/null | sed -n 's/^ssid=//p')
  ip=$(ifconfig wlan0 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p')
  sig=$(lipc-get-prop com.lab126.wifid signalStrength 2>/dev/null)
  wpa_cli -i wlan0 list_networks 2>/dev/null | awk -F'\t' 'NR > 1 { s = $2; if (s ~ /^\[.*\]$/) s = substr(s, 2, length(s) - 2)   # the Kindle prints [name]
    if (s != "" && !seen[s]++) print s }' > $NAMES
  wpa_cli -i wlan0 scan_results 2>/dev/null | awk -F'\t' 'NR > 1 && $5 != "" { print $5 }' > /tmp/wifi.seen
  {
    echo "now|$([ -n "$now" ] && shown "$now")|$ip|${sig%%/*}"
    i=0
    while IFS= read -r name; do
      i=$((i + 1)); in=0
      grep -qxF -- "$name" /tmp/wifi.seen && in=1
      echo "n|$i|$in|$(shown "$name")"
    done < $NAMES
  } > $D/state.new
  mv $D/state.new $D/state
}

n=0
while :; do
  if [ -f $D/connect ]; then
    i=$(cat $D/connect); rm -f $D/connect
    case $i in *[!0-9]*|'') ;; *)
      name=$(sed -n "${i}p" $NAMES 2>/dev/null)
      [ -n "$name" ] && lipc-set-prop com.lab126.cmd ensureConnection "wifi:$(printf '%b' "$name")" 2>>/tmp/wifi.log ;;
    esac
    n=0
  fi
  if [ -f $D/forget ]; then
    i=$(cat $D/forget); rm -f $D/forget
    case $i in *[!0-9]*|'') ;; *)
      name=$(sed -n "${i}p" $NAMES 2>/dev/null)
      if [ -n "$name" ]; then
        # every entry with this name (the Kindle can hold it more than once); wpa_cli prints the name as the file has it
        wpa_cli -i wlan0 list_networks 2>/dev/null | awk -F'\t' -v n="$name" 'NR > 1 { s = $2; if (s ~ /^\[.*\]$/) s = substr(s, 2, length(s) - 2); if (s == n) print $1 }' |
        while read -r id; do
          lipc-set-prop com.lab126.wifid deleteProfile "$id" 2>>/tmp/wifi.log   # the Kindle's own Wi-Fi service keeps the list
          wpa_cli -i wlan0 remove_network "$id" >/dev/null 2>>/tmp/wifi.log      # and the running supplicant, if it still has it
        done
        wpa_cli -i wlan0 save_config >/dev/null 2>>/tmp/wifi.log
        echo "$(date '+%F %T') forgot network $i" >> /tmp/wifi.log   # the number, never the name
        state
      fi ;;
    esac
  fi
  if [ -f $D/active ]; then
    [ $((n % 10)) = 0 ] && wpa_cli -i wlan0 scan >/dev/null 2>&1   # every 20 s: what is in range
    [ $((n % 2)) = 0 ] && state
    n=$((n + 1))
  else
    n=0
  fi
  pause 2
done
