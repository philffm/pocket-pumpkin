#!/bin/sh
# weather.sh: today's weather for the lock screen, from Open-Meteo (free, no account, no key).
# Started in the background by run.sh. Every 30 minutes, and soon after the place changes:
#   reads  PALM/Weather/place     the town typed in Home > Menu > Weather... (Windows-1252, as Palm writes it)
#   writes PALM/Weather/location  "<lat> <lon>" found for it (looked up once per place)
#          PALM/Weather/now       "<code> <temp> <max> <min> <rain hour or -1> <HHMM fetched>"
#                                 code: WMO weather code; temperatures in whole °C; rain hour: the first hour
#                                 from now on with 50 % rain chance or more, today
# No place: nothing is fetched and the lock screen shows no weather.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Weather
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./weather.log; }

get() {  # get URL: the Kindle's certificates can be old; the data isn't secret, so retry without checking them
  curl -fsS -m 30 "$1" 2>/dev/null || curl -fsS -k -m 30 "$1" 2>/dev/null
}

# Windows-1252 text (Latin-1 range) to a percent-encoded UTF-8 URL parameter
urlenc() {
  LC_ALL=C awk 'BEGIN { for (i = 1; i < 256; i++) ord[sprintf("%c", i)] = i }
  { s = ""; for (i = 1; i <= length($0); i++) { c = substr($0, i, 1); b = ord[c]
      if (c ~ /[A-Za-z0-9.-]/) s = s c
      else if (b < 128) s = s sprintf("%%%02X", b)
      else s = s sprintf("%%%02X%%%02X", 192 + int(b / 64), 128 + b % 64) }
    printf "%s", s }'
}

# first number after "key": in a JSON text (top level enough for these answers)
num() { sed -n "s/.*\"$1\":\[*\(-*[0-9.]*\).*/\1/p" | head -1; }

lookup() {  # place -> lat lon
  q=$(head -1 "$D/place" | tr -d '\r\n' | urlenc)
  [ -n "$q" ] || return 1
  j=$(get "https://geocoding-api.open-meteo.com/v1/search?name=$q&count=1&format=json") || { log "place lookup failed"; return 1; }
  lat=$(echo "$j" | num latitude); lon=$(echo "$j" | num longitude)
  if [ -z "$lat" ] || [ -z "$lon" ]; then log "place not found"; echo "?" > "$D/location"; return 1; fi
  echo "$lat $lon" > "$D/location"
  log "place found: $lat $lon"
}

fetch() {
  touch "$D/tried"
  [ -s "$D/place" ] || { rm -f "$D/now" "$D/location"; return; }
  if [ ! -s "$D/location" ] || [ "$D/place" -nt "$D/location" ]; then lookup || return; fi
  read lat lon < "$D/location"
  [ "$lat" = "?" ] && return
  j=$(get "https://api.open-meteo.com/v1/forecast?latitude=$lat&longitude=$lon&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min&hourly=precipitation_probability&forecast_days=1&timezone=auto") || { log "fetch failed"; return; }
  cur=$(echo "$j" | sed -n 's/.*"current":{\([^}]*\)}.*/\1/p')
  t=$(echo "$cur" | sed -n 's/.*"temperature_2m":\(-*[0-9.]*\).*/\1/p')
  code=$(echo "$cur" | sed -n 's/.*"weather_code":\([0-9]*\).*/\1/p')
  hour=$(echo "$cur" | sed -n 's/.*"time":"[^T]*T\([0-9]*\):.*/\1/p')
  max=$(echo "$j" | num temperature_2m_max); min=$(echo "$j" | num temperature_2m_min)
  probs=$(echo "$j" | sed -n 's/.*"precipitation_probability":\[\([^]]*\)\].*/\1/p')
  [ -n "$t" ] && [ -n "$code" ] || { log "unexpected answer"; return; }
  rain=$(echo "$probs" | awk -F, -v h="${hour:-0}" '{ for (i = h + 1; i <= NF; i++) if ($i + 0 >= 50) { print i - 1; exit } print -1 }')
  r() { awk -v v="$1" 'BEGIN { printf "%d", (v < 0 ? v - 0.5 : v + 0.5) }'; }
  echo "$code $(r "$t") $(r "${max:-$t}") $(r "${min:-$t}") ${rain:--1} $(date +%H%M)" > "$D/now.tmp" && mv "$D/now.tmp" "$D/now"
}

mkdir -p "$D"
log "weather started"
n=0
while :; do
  # every 30 minutes, or within 10 seconds after a new place was typed
  if [ $((n % 180)) = 0 ] || { [ -s "$D/place" ] && [ "$D/place" -nt "$D/tried" ]; }; then fetch; n=0; fi
  n=$((n + 1))
  sleep 10
done
