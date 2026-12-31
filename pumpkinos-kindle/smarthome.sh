#!/bin/sh
# smarthome.sh: the one network side for smart home devices (docs/SMARTHOME.md), for Listen and Home Control. One driver
# per system; the apps only see devices. Works while PALM/SmartHome/active exists (an app that shows devices is open).
#   Home Assistant  the account with the use "homecontrol", or /mnt/us/homeassistant.conf (HA_URL=, HA_TOKEN=)
#   SmartRadio      /mnt/us/smartradio.conf (SR_URL=http://address:8088)
# Files in PALM/SmartHome, Windows-1252, fields with "|":
#   sources   driver|address|name|state          state: ok, no answer, needs sign-in
#   devices   source|id|kind|room|name|state|value|max|can
#             kind light switch cover sensor scene speaker; can: power volume mute mode preset run (commas)
#   detail    source|id|what|key|label|flag      what: now (label: station, flag: text), mode, preset, air (AirPlay)
#   status    "ok HH:MM", "setup" or "error ..."
#   request   "set <source> <id> <what> <value>" (what: one of "can"; power 0|1|toggle; run 1) or "find"
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }
cd "$(dirname "$0")"
[ -r ./syncconf.sh ] && . ./syncconf.sh
D=${SH_DIR:-./vfs/app_card/PALM/SmartHome}
SR_CONF=${SR_CONF:-/mnt/us/smartradio.conf}
HA_CONF=${HA_CONF:-}
FIND=${SH_FIND:-./bin/raopsend}
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> "${SH_LOG:-./smarthome.log}"; }

# UTF-8 -> Windows-1252 for the letters Palm fonts have (busybox has no iconv)
latin() {
  set -- 'ä' "$(printf '\344')" 'ö' "$(printf '\366')" 'ü' "$(printf '\374')" 'Ä' "$(printf '\304')" 'Ö' "$(printf '\326')" \
         'Ü' "$(printf '\334')" 'ß' "$(printf '\337')" 'é' "$(printf '\351')" 'è' "$(printf '\350')" 'à' "$(printf '\340')" \
         '°' "$(printf '\260')" 'ç' "$(printf '\347')" 'ñ' "$(printf '\361')" 'å' "$(printf '\345')" 'ø' "$(printf '\370')"
  e=""
  while [ $# -ge 2 ]; do e="$e;s/$1/$2/g"; shift 2; done
  LC_ALL=C sed "${e#;}"
}
number() { case $1 in ''|*[!0-9]*) return 1;; esac; }

# ------------------------------------------------------------------ driver: Home Assistant
HA_URL= HA_TOKEN=
ha_setup() {
  HA_URL= HA_TOKEN=
  c=$HA_CONF
  if [ -z "$c" ] && command -v acc_find >/dev/null 2>&1; then
    acc_migrate; acc_take homecontrol /mnt/us/homeassistant.conf homeassistant "Home Assistant"
    c=$(acc_find homecontrol) || c=
  fi
  [ -n "$c" ] || c=/mnt/us/homeassistant.conf
  [ -f "$c" ] && . "$c"
  HA_URL=${HA_URL%/}
  [ -n "$HA_URL" ] && [ -n "$HA_TOKEN" ]
}
ha_api() {   # METHOD /path [json]; the token never leaves this script
  curl -fsS -m 20 -k -X "$1" -H "Authorization: Bearer $HA_TOKEN" -H 'Content-Type: application/json' ${3:+-d "$3"} "$HA_URL$2"
}
# one line a device, already in our shape; "|" in a name would shift the fields
HA_TEMPLATE='{% macro c(x) %}{{ x|string|replace("|","/")|replace("\n"," ") }}{% endmacro %}{% for a in areas() %}{% for e in area_entities(a) %}{% set d = e.split(".")[0] %}{% set dc = state_attr(e, "device_class") %}{% if (d in ["light","switch","fan","cover","script","media_player"] or (d == "sensor" and dc in ["temperature","humidity","power"])) and not is_hidden_entity(e) %}ha|{{ e }}|{{ {"light":"light","switch":"switch","fan":"switch","cover":"cover","script":"scene","sensor":"sensor","media_player":"speaker"}[d] }}|{{ c(area_name(a)) }}|{{ c(state_attr(e, "friendly_name") or e) }}|{% if d == "sensor" %}|{{ c(states(e)) }}|{{ c(state_attr(e, "unit_of_measurement") or "") }}|{% elif d == "script" %}|||run{% elif d == "media_player" %}{% set s = states(e) %}{{ "offline" if s in ["unavailable","unknown"] else "off" if s in ["off","standby"] else "on" }}|{% if state_attr(e, "volume_level") is not none %}{{ (state_attr(e, "volume_level") * 100)|round|int }}{% endif %}|100|power,volume,mute{% else %}{{ "on" if states(e) in ["on","open"] else "off" }}|||power{% endif %}
{% endif %}{% endfor %}{% endfor %}{% for s in states.scene %}ha|{{ s.entity_id }}|scene||{{ c(s.name) }}||||run
{% endfor %}'
ha_read() {   # -> $D/ha.devices
  body=$(printf '%s' "$HA_TEMPLATE" | sed 's/\\/\\\\/g; s/"/\\"/g' | awk 'BEGIN { ORS = "\\n" } { print }')
  ha_api POST /api/template "{\"template\": \"$body\"}" > "$D/ha.tmp" 2>>"${SH_LOG:-./smarthome.log}" || return 1
  grep '^ha|' "$D/ha.tmp" | latin > "$D/ha.devices"
}
ha_set() {   # id what value
  case $1 in *[!A-Za-z0-9_.]*|'') return 1;; esac
  dom=${1%%.*}
  case $2:$3:$dom in
    power:toggle:light|power:toggle:switch|power:toggle:fan|power:toggle:cover) svc=$dom/toggle;;
    power:1:light|power:1:switch|power:1:fan) svc=$dom/turn_on;;
    power:0:light|power:0:switch|power:0:fan) svc=$dom/turn_off;;
    power:1:cover) svc=cover/open_cover;;
    power:0:cover) svc=cover/close_cover;;
    run:1:scene|run:1:script) svc=$dom/turn_on;;
    power:1:media_player) svc=$dom/turn_on;;
    power:0:media_player) svc=$dom/turn_off;;
    volume:*:media_player) number "$3" && [ "$3" -le 100 ] || return 1
      ha_api POST /api/services/media_player/volume_set "{\"entity_id\": \"$1\", \"volume_level\": $(($3 / 100)).$(($3 % 100 / 10))$(($3 % 10))}" >/dev/null 2>>"${SH_LOG:-./smarthome.log}"; return;;
    mute:[01]:media_player) [ "$3" = 1 ] && m=true || m=false
      ha_api POST /api/services/media_player/volume_mute "{\"entity_id\": \"$1\", \"is_volume_muted\": $m}" >/dev/null 2>>"${SH_LOG:-./smarthome.log}"; return;;
    *) return 1;;
  esac
  ha_api POST "/api/services/$svc" "{\"entity_id\": \"$1\"}" >/dev/null 2>>"${SH_LOG:-./smarthome.log}"
}

# ------------------------------------------------------------------ driver: SmartRadio server (Frontier Silicon radios)
SR_URL=
sr_setup() {   # the address only: the file is not run
  SR_URL=
  [ -f "$SR_CONF" ] && SR_URL=$(sed -n 's/^SR_URL=//p' "$SR_CONF" | head -n 1 | tr -d '\r"'"'")
  SR_URL=${SR_URL%/}
  [ -n "$SR_URL" ]
}
sr_read() {   # -> $D/smartradio.devices, $D/smartradio.detail
  curl -fsS -m 10 "$SR_URL/api/kindle" > "$D/sr.tmp" 2>>"${SH_LOG:-./smarthome.log}" && grep -q '^R|' "$D/sr.tmp" || return 1
  # R|id|name|online|power|mode|modeLabel|station|text|volume|steps|mute|status
  LC_ALL=C awk -F'|' '$1 == "R" { s = $4 != 1 ? "offline" : $5 == 1 ? "on" : "off"
      print "smartradio|" $2 "|speaker||" $3 "|" s "|" $10 "|" $11 "|" ($4 == 1 ? "power,volume,mute,mode,preset" : "") }' "$D/sr.tmp" | latin > "$D/smartradio.devices"
  LC_ALL=C awk -F'|' 'BEGIN { p = "smartradio|" }
    $1 == "R" { cur[$2] = $6 }
    $1 == "R" { if ($8 != "" || $9 != "") print p $2 "|now||" $8 "|" $9; if ($12 == 1) print p $2 "|mute||Muted|1" }
    $1 == "M" { print p $2 "|mode|" $3 "|" $4 "|" ($3 == cur[$2] ? 1 : "") }
    $1 == "P" { print p $2 "|preset|" $3 "|" $4 "|" $5 }
    $1 == "A" { print p $2 "|air||" $3 "|" $4 }' "$D/sr.tmp" | latin > "$D/smartradio.detail"
}
sr_set() {   # id what value
  case $1 in *[!A-Za-z0-9_-]*|'') return 1;; esac
  number "$3" || return 1
  case $2 in
    power|mute) [ "$3" = 1 ] && b='{"on": true}' || b='{"on": false}';;
    volume) b="{\"value\": $3}";;
    mode|preset) b="{\"key\": $3}";;
    *) return 1;;
  esac
  curl -fsS -m 20 -X POST -H 'Content-Type: application/json' -d "$b" "$SR_URL/api/radios/$1/$2" >/dev/null 2>>"${SH_LOG:-./smarthome.log}"
}

# ------------------------------------------------------------------ all of them
refresh() {
  : > "$D/sources.new"; any= bad=
  for drv in ha smartradio; do
    case $drv in ha) ha_setup; up=$?; url=$HA_URL name="Home Assistant"; rd=ha_read;;
                 smartradio) sr_setup; up=$?; url=$SR_URL name="SmartRadio"; rd=sr_read;; esac
    if [ $up != 0 ]; then rm -f "$D/$drv.devices" "$D/$drv.detail"; continue; fi
    any=1
    if $rd; then echo "$drv|$url|$name|ok" >> "$D/sources.new"
    else echo "$drv|$url|$name|no answer" >> "$D/sources.new"; bad=$name; log "$drv: no answer"; fi   # what was read last stays
  done
  [ -f "$D/found" ] && cat "$D/found" >> "$D/sources.new"
  cat "$D"/ha.devices "$D"/smartradio.devices 2>/dev/null > "$D/devices.new"
  cat "$D"/smartradio.detail 2>/dev/null > "$D/detail.new"
  for f in sources devices detail; do cmp -s "$D/$f.new" "$D/$f" && rm -f "$D/$f.new" || mv "$D/$f.new" "$D/$f"; done
  rm -f "$D/ha.tmp" "$D/sr.tmp"
  if [ -n "$any" ]; then : > "$D/available"; else rm -f "$D/available"; fi
  if [ -z "$any" ]; then echo "setup" > "$D/status"
  elif [ -n "$bad" ]; then echo "error: $bad didn't answer (address, token, Wi-Fi?)" > "$D/status"
  else echo "ok $(date +%H:%M)" > "$D/status"; fi
}
find_systems() {   # what announces itself and is not set up yet: listed, the token or address is still typed by you
  : > "$D/found"
  [ -x "$FIND" ] || return 0
  command -v iptables >/dev/null && iptables -I INPUT -i "${DEV_WIFI_IF:-wlan0}" -p udp --sport 5353 -j ACCEPT 2>/dev/null
  ha_setup || "$FIND" -b _home-assistant._tcp 2>/dev/null | latin | while IFS='|' read -r ip port name; do
    echo "ha|http://$ip:$port|$name|needs sign-in" >> "$D/found"
  done
  command -v iptables >/dev/null && iptables -D INPUT -i "${DEV_WIFI_IF:-wlan0}" -p udp --sport 5353 -j ACCEPT 2>/dev/null
}
do_cmd() {   # one line of the request file
  set -f; set -- $1; set +f
  [ "$1" = find ] && { find_systems; return; }
  [ "$1" = set ] && [ $# = 5 ] || { [ -n "$1" ] && log "unsupported request"; return; }
  case $2 in
    ha) ha_setup && ha_set "$3" "$4" "$5" || log "ha $3 $4 failed";;
    smartradio) sr_setup && sr_set "$3" "$4" "$5" || log "smartradio $3 $4 failed";;
    *) log "unknown source";;
  esac
}
step() {   # requests first; else a look every ~30 s ($1 counts the 2 s rounds)
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r line; do [ -n "$line" ] && do_cmd "$line"; done < "$D/request.run"
    rm -f "$D/request.run"
    [ -n "$SH_ONCE" ] || pause 1
    refresh; return 1
  fi
  [ $(($1 % 15)) = 0 ] && refresh
  return 0
}

mkdir -p "$D"
# the apps show their page for it only where a system is set up (the address files; accounts are taken over when read)
if [ -f "$SR_CONF" ] || [ -f "${HA_CONF:-/mnt/us/homeassistant.conf}" ]; then : > "$D/available"; fi
[ -n "$SH_ONCE" ] && { step 0; exit 0; }   # for tests: one round
log "smarthome started"
n=0
while :; do
  if [ -f "$D/active" ]; then
    if step $n; then n=$((n + 1)); else n=1; fi
  else n=0; fi
  pause 2
done
