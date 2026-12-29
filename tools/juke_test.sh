#!/bin/sh
# audio.sh's party jukebox ("party on", "add <id>"), with a fake ffmpeg and gst-launch. Run: sh tools/juke_test.sh
SRC=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd); T=$(mktemp -d); H=$T/h; M=$T/Music; B=$T/bin; A=$H/vfs/app_card/PALM/Audio; G=$H/vfs/app_card/PALM/Games
mkdir -p "$H/audio" "$B" "$T/acc" "$M/Band A" "$M/Band B"
cp "$SRC/audio.sh" "$SRC/syncconf.sh" "$SRC/pause.sh" "$SRC/tlsget.sh" "$H/"
for s in lipc-set-prop lipc-get-prop initctl; do printf '#!/bin/sh\nexit 1\n' > "$B/$s"; done
printf '#!/bin/sh\nexec "$@"\n' > "$B/setsid"
printf '#!/bin/sh\nexec sleep 30\n' > "$B/gst-launch"
printf '#!/bin/sh\necho "  Duration: 00:01:00.00, start: 0.0" >&2\n' > "$H/audio/ffmpeg"
chmod +x "$B"/* "$H/audio/ffmpeg"
echo x > "$M/Band A/First.mp3"; echo x > "$M/Band A/Second.mp3"; echo x > "$M/Band B/Third.mp3"
( cd "$H" && exec env PATH="$B:$PATH" AUDIO_MUSIC="$M" SHELF_URL=http://127.0.0.1:1/none ACC_DIR="$T/acc" SYNC_NEW="$T/no" SYNC_OLD="$T/no2" PAUSESLEEP=1 ${SH:-sh} ./audio.sh >"$T/out" 2>&1 ) & AP=$!
trap 'echo stop >> "$A/request"; sleep 1; kill $AP 2>/dev/null; wait $AP 2>/dev/null; rm -rf "$T"' EXIT
fail=0; chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
i=0; while [ ! -s "$A/status" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i+1)); done
req() { printf '%s\n' "$1" >> "$A/request"; i=0; while { [ -e "$A/request" ] || [ -e "$A/request.run" ]; } && [ $i -lt 100 ]; do sleep 0.1; i=$((i+1)); done; sleep 1; }
f() { sed -n "s/^$1: //p" "$A/now"; }
q() { cut -d'|' -f2 "$A/.queue" | tr '\n' ';'; }

req "add 1"; chk "no party, no adding" "$(cat "$A/.queue" 2>/dev/null)" ""
req "party on"; sleep 1
chk "the list: id, title, folder as artist" "$(tr '\t\n' '|;' < "$A/catalog")" "1|First|Band A;2|Second|Band A;3|Third|Band B;"
chk "the games table is asked for" "$(cat "$G/request" 2>/dev/null)" on
req "add 2"
chk "nothing played: the song starts" "$(f state)|$(f title)|$(f count)" "play|Second|1"
t0=$(cat /tmp/audio-play.pid 2>/dev/null)
req "add 3"
chk "a second one waits" "$(f title)|$(f count)|$(q)" "Second|2|Band A/Second.mp3;Band B/Third.mp3;"
chk "the song in play is not started again" "$(cat /tmp/audio-play.pid 2>/dev/null)" "$t0"
echo on > "$G/state"; req "party on"
chk "opening the page again keeps the guests' songs" "$(q)" "Band A/Second.mp3;Band B/Third.mp3;"
req "add 9"; req "add 1x"; chk "no such song" "$(f count)" 2
req next; req stop; req "add 1"
chk "after stop: the new one starts" "$(f state)|$(f title)" "play|First"
req "party off"
chk "party over: list gone" "$([ -e "$A/catalog" ] || [ -e "$A/party" ] && echo left || echo gone)" gone
chk "the table it opened is closed" "$(cat "$G/request" 2>/dev/null)" off
[ $fail = 0 ] || tail -n 5 "$H/audio.log"
exit $fail
