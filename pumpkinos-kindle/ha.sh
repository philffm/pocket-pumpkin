#!/bin/sh
# ha.sh: network side of Home Control (Home Assistant on the Kindle). Started by run.sh; does nothing until
# /mnt/us/homeassistant.conf exists (outside the pumpkin folder, so updates keep it; mode 600):
#   HA_URL=http://homeassistant.local:8123
#   HA_TOKEN=<a long-lived access token: Home Assistant > your profile > Security > Long-lived access tokens>
# While the app is open (PALM/HomeAssistant/active exists) it writes PALM/HomeAssistant/states every 30 s:
#   area|entity_id|name|state|unit   (Windows-1252), lights, switches, fans, covers, scripts and the
#   temperature, humidity and power sensors of every area, then the scenes under "Scenes".
# The app's commands arrive as PALM/HomeAssistant/request, one a line: "toggle <entity_id>" or "on <entity_id>".
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
. ./syncconf.sh
D=./vfs/app_card/PALM/HomeAssistant
CONF=
# the account: an account of the Accounts app with the use "homecontrol" (encrypted with the rest when the device is); the first time
# the old /mnt/us/homeassistant.conf is taken over
resolve() {
  acc_migrate; acc_take homecontrol /mnt/us/homeassistant.conf homeassistant "Home Assistant"
  CONF=$(acc_find homecontrol) || CONF=
}
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./ha.log; }

api() {  # api METHOD /path [json]: prints the answer; the token never leaves this script
  if [ -n "$3" ]; then
    curl -fsS -m 20 -k -X "$1" -H "Authorization: Bearer $HA_TOKEN" -H 'Content-Type: application/json' -d "$3" "$HA_URL$2"
  else
    curl -fsS -m 20 -k -X "$1" -H "Authorization: Bearer $HA_TOKEN" "$HA_URL$2"
  fi
}

# UTF-8 -> Windows-1252 for the letters Palm fonts have (busybox has no iconv)
latin() {
  set -- 'ä' "$(printf '\344')" 'ö' "$(printf '\366')" 'ü' "$(printf '\374')" 'Ä' "$(printf '\304')" 'Ö' "$(printf '\326')" \
         'Ü' "$(printf '\334')" 'ß' "$(printf '\337')" 'é' "$(printf '\351')" 'è' "$(printf '\350')" 'à' "$(printf '\340')" \
         '°' "$(printf '\260')" 'ç' "$(printf '\347')" 'ñ' "$(printf '\361')" 'å' "$(printf '\345')" 'ø' "$(printf '\370')"
  e=""
  while [ $# -ge 2 ]; do e="$e;s/$1/$2/g"; shift 2; done
  LC_ALL=C sed "${e#;}"
}

TEMPLATE='{% for a in areas() %}{% for e in area_entities(a) %}{% set d = e.split(".")[0] %}{% set dc = state_attr(e, "device_class") %}{% if (d in ["light","switch","fan","cover","script"] or (d == "sensor" and dc in ["temperature","humidity","power"])) and not is_hidden_entity(e) %}{{ area_name(a) }}|{{ e }}|{{ state_attr(e, "friendly_name") or e }}|{{ states(e) }}|{{ state_attr(e, "unit_of_measurement") or "" }}
{% endif %}{% endfor %}{% endfor %}{% for s in states.scene %}Scenes|{{ s.entity_id }}|{{ s.name }}|scene|
{% endfor %}'

refresh() {
  body=$(printf '%s' "$TEMPLATE" | sed 's/\\/\\\\/g; s/"/\\"/g' | awk 'BEGIN { ORS = "\\n" } { print }')
  if api POST /api/template "{\"template\": \"$body\"}" > "$D/states.tmp" 2>>./ha.log && [ -s "$D/states.tmp" ]; then
    grep '|' "$D/states.tmp" | latin > "$D/states.new" && mv "$D/states.new" "$D/states"
    echo "ok $(date +%H:%M)" > "$D/status"
  else
    echo "error: Home Assistant didn't answer (address, token, Wi-Fi?)" > "$D/status"; log "refresh failed"
  fi
  rm -f "$D/states.tmp"
}

do_cmd() {  # one line of the request file
  verb=${1%% *}; ent=${1#* }
  case $ent in *[!A-Za-z0-9_.]*|'') log "bad entity"; return;; esac
  dom=${ent%%.*}
  case $verb:$dom in
    toggle:light|toggle:switch|toggle:fan|toggle:cover) svc="$dom/toggle";;
    on:scene|on:script) svc="$dom/turn_on";;
    *) log "unsupported: $verb $dom"; return;;
  esac
  api POST "/api/services/$svc" "{\"entity_id\": \"$ent\"}" >/dev/null 2>>./ha.log || log "$svc $ent failed"
}

mkdir -p "$D"
log "ha started"
n=0
while :; do
  [ -f "$D/active" ] && resolve
  if [ -n "$CONF" ] && [ -f "$CONF" ] && [ -f "$D/active" ]; then
    . "$CONF"; HA_URL=${HA_URL%/}
    if [ -s "$D/request" ]; then
      mv "$D/request" "$D/request.run"
      while read -r line; do [ -n "$line" ] && do_cmd "$line"; done < "$D/request.run"
      rm -f "$D/request.run"
      sleep 1; refresh; n=1
    elif [ $((n % 15)) = 0 ]; then refresh; fi
    n=$((n + 1))
  elif [ -f "$D/active" ]; then
    echo "setup" > "$D/status"
  fi
  pause 2
done
