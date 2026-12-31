#!/bin/sh
# Tests smarthome.sh against stand-ins for Home Assistant and the SmartRadio server: sh tools/smarthome_test.sh
R=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d); fails=0
export no_proxy=127.0.0.1
trap 'kill $SRV 2>/dev/null; rm -rf "$T"' EXIT
cat > "$T/server.py" <<'P'
import http.server, socketserver, sys
log = open(sys.argv[1] + '/posts', 'a')
class H(http.server.BaseHTTPRequestHandler):
    def log_message(self, *a): pass
    def send(self, body):
        self.send_response(200); self.end_headers(); self.wfile.write(body.encode('utf-8'))
    def do_GET(self):
        self.send("R|d1|Küche|1|1|2|Radio|Some FM|A song|7|32|0|\nR|d2|Bath|0|0|0||||0|32|0|\n"
                  "M|d1|2|Internet\nP|d1|0|Some FM|1\nA|d1||Track|Phone\n")
    def do_POST(self):
        body = self.rfile.read(int(self.headers.get('Content-Length', 0))).decode()
        if self.path == '/api/template':
            self.send("ha|light.desk|light|Büro|Desk|on|||power\nha|sensor.t|sensor|Büro|Temperature||21.5|°C|\n"
                      "ha|scene.night|scene||Night||||run\n\n")
        else:
            log.write('%s %s %s\n' % (self.path, self.headers.get('Authorization', '-'), body)); log.flush(); self.send('{}')
socketserver.ThreadingTCPServer.daemon_threads = True
s = socketserver.ThreadingTCPServer(('127.0.0.1', 0), H)   # not HTTPServer: it looks up the machine's name first
print(s.server_address[1], flush=True)
s.serve_forever()
P
python3 "$T/server.py" "$T" > "$T/port" & SRV=$!
for i in 1 2 3 4 5 6 7 8 9 10; do [ -s "$T/port" ] && break; sleep 0.3; done
[ -s "$T/port" ] || { echo "the stand-in server did not start" >&2; exit 1; }
U=http://127.0.0.1:$(cat "$T/port")
printf 'SR_URL="%s/"\n' "$U" > "$T/sr.conf"
printf 'HA_URL=%s\nHA_TOKEN=secret-token\n' "$U" > "$T/ha.conf"
run() { SH_DIR="$T/d" SH_LOG="$T/log" SH_ONCE=1 SR_CONF="$T/sr.conf" HA_CONF="$T/ha.conf" SH_FIND=/nonexistent sh "$R/pumpkinos-kindle/smarthome.sh"; }
has() { if LC_ALL=C grep -q -- "$2" "$T/$1"; then echo "ok   $3"; else echo "FAIL $3"; fails=1; fi; }
u() { printf '%s' "$1" | iconv -f utf-8 -t cp1252; }

run
has d/status '^ok ' "status ok"
has d/devices "^smartradio|d1|speaker||$(u Küche)|on|7|32|power,volume,mute,mode,preset$" "a radio that is on, with umlauts"
has d/devices '^smartradio|d2|speaker||Bath|offline|0|32|$' "a radio that is gone can do nothing"
has d/devices "^ha|light.desk|light|$(u Büro)|Desk|on|||power$" "a light"
has d/devices "^ha|sensor.t|sensor|$(u Büro)|Temperature||21.5|$(u °C)|$" "a sensor"
has d/detail '^smartradio|d1|now||Some FM|A song$' "what plays"
has d/detail '^smartradio|d1|preset|0|Some FM|1$' "a station key"
has d/sources '^ha|.*|Home Assistant|ok$' "Home Assistant listed"

printf 'set smartradio d1 volume 9\nset smartradio d1 power 0\nset smartradio d1 preset 2\nset ha light.desk power toggle\nset ha scene.night run 1\nset ha media_player.tv volume 5\n' > "$T/d/request"
run
has posts '^/api/radios/d1/volume - {"value": 9}$' "volume, without the token"
has posts '^/api/radios/d1/power - {"on": false}$' "power off"
has posts '^/api/radios/d1/preset - {"key": 2}$' "station key"
has posts '^/api/services/light/toggle Bearer secret-token {"entity_id": "light.desk"}$' "toggle a light"
has posts '^/api/services/scene/turn_on Bearer secret-token ' "run a scene"
has posts '"volume_level": 0.05}$' "a media player's volume"
has d/detail '^smartradio|d1|mode|2|Internet|1$' "the mode in use"
[ -f "$T/d/available" ] && echo "ok   says a system is set up" || { echo "FAIL available"; fails=1; }

: > "$T/posts"
printf 'set smartradio ../x volume 9\nset smartradio d1 volume 9;id\nset ha light.desk;id power 1\nset ha lock.door power 0\nrm -rf /\n' > "$T/d/request"
run
[ -s "$T/posts" ] && { echo "FAIL bad requests were sent"; cat "$T/posts"; fails=1; } || echo "ok   bad requests are not sent"
LC_ALL=C grep -r -q secret-token "$T/d" "$T/log" && { echo "FAIL the token got out"; fails=1; } || echo "ok   the token stays in the helper"

kill $SRV; wait $SRV 2>/dev/null
run
has d/status '^error: ' "a server that is gone is said"
has d/devices '^smartradio|d1|' "and what was read last stays"
rm "$T/sr.conf" "$T/ha.conf"; : > "$T/ha.conf"
run
has d/status '^setup$' "nothing set up"
[ -s "$T/d/devices" ] && { echo "FAIL devices left over"; fails=1; } || echo "ok   no devices then"
[ $fails = 0 ] && echo "ALL RIGHT" || { echo FAILED; exit 1; }
