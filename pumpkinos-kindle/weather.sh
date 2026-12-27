#!/bin/sh
# weather.sh: today's weather for the lock screen, from Open-Meteo (free, no account, no key).
# Started in the background by run.sh. Every 30 minutes, and soon after the place changes:
#   reads  PALM/Weather/place     the town typed in Home > Menu > Weather... (Windows-1252, as Palm writes it)
#   writes PALM/Weather/location  "<lat> <lon>" found for it (looked up once per place)
#          PALM/Weather/now       "<code> <temp> <max> <min> <rain hour or -1> <HHMM fetched>"
#          PALM/Weather/days      three lines "<code> <max> <min>": today, tomorrow, the day after (Today app)
#                                 code: WMO weather code; temperatures in whole °C; rain hour: the first hour
#                                 from now on with 50 % rain chance or more, today
#          PALM/Weather/full      for Today's weather page, one line each: "c|feels|wind km/h|from degrees|UTC offset s",
#                                 7 x "d|yyyy-mm-dd|code|max|min|rain chance|mm|sunrise|sunset", "a|air index|grass|
#                                 birch|alder|mugwort|ragweed pollen", up to 2 "w|warning|until (UTC)" (German Weather
#                                 Service through brightsky.dev: Germany only), "u|HHMM fetched"
#          PALM/Weather/hours     for the Weather app, the next 48 hours: "HH|temp|rain chance|mm|pressure hPa"
# No place: nothing is fetched and the lock screen shows no weather.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Weather
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./weather.log; }

get() {  # get URL: the Kindle's certificates can be old; the data isn't secret, so retry without checking them
  curl -fsS -m 30 "$1" 2>/dev/null || curl -fsS -k -m 30 "$1" 2>>./weather.log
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

lookup() {  # place -> lat lon ("49.99, 8.27" typed as the place is taken as it is)
  p=$(head -1 "$D/place" | tr -d '\r\n')
  case $p in
    *[0-9].*,*[0-9]*) lat=$(echo "$p" | cut -d, -f1 | tr -d ' '); lon=$(echo "$p" | cut -d, -f2 | tr -d ' ')
                      echo "$lat $lon" > "$D/location"; log "place as coordinates: $lat $lon"; return 0;;
  esac
  q=$(printf '%s\n' "$p" | urlenc)
  [ -n "$q" ] || return 1
  j=$(get "https://geocoding-api.open-meteo.com/v1/search?name=$q&count=1&format=json") || { log "place lookup failed (no connection to Open-Meteo?)"; return 1; }
  lat=$(echo "$j" | num latitude); lon=$(echo "$j" | num longitude)
  if [ -z "$lat" ] || [ -z "$lon" ]; then   # try again later; the answer helps to see why
    log "place not found: name=$q answer: $(echo "$j" | head -c 200)"; rm -f "$D/location"; return 1; fi
  echo "$lat $lon" > "$D/location"
  log "place found: $lat $lon"
}

# the newer services only with a checked certificate
safe() {
  for f in ./etc/cacert.pem /etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt; do
    [ -s "$f" ] && { curl -fsS -m 30 --max-filesize 300000 --cacert "$f" "$1" 2>>./weather.log; return; }
  done
  curl -fsS -m 30 --max-filesize 300000 "$1" 2>>./weather.log
}
# the values of "key":[...] one a line, without quotes
list() { sed -n "s/.*\"$1\":\[\([^]]*\)\].*/\1/p" | tr -d '"' | tr ',' '\n'; }
val() { sed -n "s/.*\"$1\":\(-*[0-9.]*\)[,}].*/\1/p" | head -1; }

full() {  # full LAT LON
  j=$(safe "https://api.open-meteo.com/v1/forecast?latitude=$1&longitude=$2&current=apparent_temperature,wind_speed_10m,wind_direction_10m&daily=weather_code,temperature_2m_max,temperature_2m_min,precipitation_probability_max,precipitation_sum,sunrise,sunset&forecast_days=7&timezone=auto") || return
  cur=$(echo "$j" | sed -n 's/.*"current":{\([^}]*\)}.*/{\1}/p')
  daily=$(echo "$j" | sed -n 's/.*"daily":{\([^}]*\)}.*/\1/p')
  [ -n "$daily" ] || return
  {
    echo "c|$(echo "$cur" | val apparent_temperature)|$(echo "$cur" | val wind_speed_10m)|$(echo "$cur" | val wind_direction_10m)|$(echo "$j" | val utc_offset_seconds)"
    for k in 1 2 3 4 5 6 7; do
      col() { echo "$daily" | list "$1" | sed -n "${k}p"; }
      [ -n "$(col time)" ] || continue
      echo "d|$(col time)|$(col weather_code)|$(col temperature_2m_max)|$(col temperature_2m_min)|$(col precipitation_probability_max)|$(col precipitation_sum)|$(col sunrise | cut -dT -f2)|$(col sunset | cut -dT -f2)"
    done
    a=$(safe "https://air-quality-api.open-meteo.com/v1/air-quality?latitude=$1&longitude=$2&current=european_aqi,grass_pollen,birch_pollen,alder_pollen,mugwort_pollen,ragweed_pollen&timezone=auto" | sed -n 's/.*"current":{\([^}]*\)}.*/{\1}/p')
    [ -n "$a" ] && echo "a|$(echo "$a" | val european_aqi)|$(echo "$a" | val grass_pollen)|$(echo "$a" | val birch_pollen)|$(echo "$a" | val alder_pollen)|$(echo "$a" | val mugwort_pollen)|$(echo "$a" | val ragweed_pollen)"
    # warnings: the place rounded to about a kilometre; outside Germany the service has nothing to say
    la=$(awk -v v="$1" 'BEGIN { printf "%.2f", v }'); lo=$(awk -v v="$2" 'BEGIN { printf "%.2f", v }')
    safe "https://api.brightsky.dev/alerts?lat=$la&lon=$lo" | tr '{' '\n' | sed -n 's/.*"expires":"\([0-9T:-]*\).*"event_en":"\([^"|]*\)".*/w|\2|\1/p' | head -2
    echo "u|$(date +%H%M)"
  } > "$D/full.tmp" && mv "$D/full.tmp" "$D/full"
}

hours() {  # hours LAT LON
  j=$(safe "https://api.open-meteo.com/v1/forecast?latitude=$1&longitude=$2&hourly=temperature_2m,precipitation_probability,precipitation,pressure_msl&forecast_hours=48&timezone=auto") || return
  h=$(echo "$j" | sed -n 's/.*"hourly":{\([^}]*\)}.*/\1/p')
  [ -n "$h" ] || return
  t=$D/.col
  for c in time temperature_2m precipitation_probability precipitation pressure_msl; do echo "$h" | list "$c" > "$t.$c"; done
  awk -v p="$t." 'BEGIN { while ((getline h < (p "time")) > 0) {   # no paste(1): the Kindle may not have it
      getline a < (p "temperature_2m"); getline b < (p "precipitation_probability"); getline c < (p "precipitation"); getline d < (p "pressure_msl")
      sub(/^[0-9-]*T/, "", h); print substr(h, 1, 2) "|" a "|" b "|" c "|" d } }' > "$D/hours.tmp" && [ -s "$D/hours.tmp" ] && mv "$D/hours.tmp" "$D/hours"
  rm -f "$t".*
}

fetch() {
  cp "$D/place" "$D/.place_seen" 2>/dev/null
  [ -s "$D/place" ] || { rm -f "$D/now" "$D/days" "$D/full" "$D/hours" "$D/location"; return; }
  if [ ! -s "$D/location" ] || [ "$(cat "$D/place")" != "$(cat "$D/.place_looked_up" 2>/dev/null)" ]; then lookup || return; cp "$D/place" "$D/.place_looked_up"; fi
  read lat lon < "$D/location"
  j=$(get "https://api.open-meteo.com/v1/forecast?latitude=$lat&longitude=$lon&current=temperature_2m,weather_code&daily=weather_code,temperature_2m_max,temperature_2m_min&hourly=precipitation_probability&forecast_days=3&timezone=auto") || { log "fetch failed"; return; }
  cur=$(echo "$j" | sed -n 's/.*"current":{\([^}]*\)}.*/\1/p')
  t=$(echo "$cur" | sed -n 's/.*"temperature_2m":\(-*[0-9.]*\).*/\1/p')
  code=$(echo "$cur" | sed -n 's/.*"weather_code":\([0-9]*\).*/\1/p')
  hour=$(echo "$cur" | sed -n 's/.*"time":"[^T]*T\([0-9]*\):.*/\1/p')
  daily=$(echo "$j" | sed -n 's/.*"daily":{\([^}]*\)}.*/\1/p')
  arr() { echo "$daily" | sed -n "s/.*\"$1\":\[\([^]]*\)\].*/\1/p"; }
  dcode=$(arr weather_code); dmax=$(arr temperature_2m_max); dmin=$(arr temperature_2m_min)
  max=$(echo "$dmax" | cut -d, -f1); min=$(echo "$dmin" | cut -d, -f1)
  probs=$(echo "$j" | sed -n 's/.*"precipitation_probability":\[\([^]]*\)\].*/\1/p')
  [ -n "$t" ] && [ -n "$code" ] || { log "unexpected answer"; return; }
  rain=$(echo "$probs" | awk -F, -v h="${hour:-0}" '{ for (i = h + 1; i <= 24 && i <= NF; i++) if ($i + 0 >= 50) { print i - 1; exit } print -1 }')
  r() { awk -v v="$1" 'BEGIN { printf "%d", (v < 0 ? v - 0.5 : v + 0.5) }'; }
  echo "$code $(r "$t") $(r "${max:-$t}") $(r "${min:-$t}") ${rain:--1} $(date +%H%M)" > "$D/now.tmp" && mv "$D/now.tmp" "$D/now"
  for k in 1 2 3; do
    c=$(echo "$dcode" | cut -d, -f$k); x=$(echo "$dmax" | cut -d, -f$k); m=$(echo "$dmin" | cut -d, -f$k)
    [ -n "$c" ] && echo "$c $(r "$x") $(r "$m")"
  done > "$D/days.tmp" && mv "$D/days.tmp" "$D/days"
  log "fetched: $(cat "$D/now")"
  full "$lat" "$lon"
  hours "$lat" "$lon"
}

mkdir -p "$D"
log "weather started"
n=0
while :; do
  # every 30 minutes (every 2 while there is no weather yet: Wi-Fi may come later), and within 10 seconds
  # after a new place was typed
  every=180; [ -s "$D/place" ] && [ ! -s "$D/now" ] && every=12
  if [ $((n % every)) = 0 ] || { [ -s "$D/place" ] && [ "$(cat "$D/place")" != "$(cat "$D/.place_seen" 2>/dev/null)" ]; }; then fetch; n=0; fi
  n=$((n + 1))
  sleep 10
done
