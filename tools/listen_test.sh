#!/bin/sh
# listen.sh (pumpkinos-kindle): radio-browser.info search and play, podcasts from feeds, positions, sleep timer and the
# Nextcloud sync (GPodderSync), against tools/listen-mock/mock.py (invented data). One turn per step (LISTEN_ONCE).
# Needs python3, curl and lua (5.1, as on the Kindle). Run: sh tools/listen_test.sh   (SH="busybox sh" to use busybox)
H=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd)
MK=$(cd "$(dirname "$0")/listen-mock" && pwd)
T=$(mktemp -d)
PORT=${PORT:-$((20000 + $$ % 20000))}
B=http://127.0.0.1:$PORT
python3 -I "$MK/mock.py" "$PORT" > "$T/mock.log" 2>&1 & MP=$!
trap 'kill $MP 2>/dev/null; rm -rf "$T"' EXIT
i=0; until curl -s -o /dev/null "$B/mock/state"; do i=$((i + 1)); [ $i -gt 50 ] && { echo "mock did not start"; exit 1; }; sleep 0.2; done
export LISTEN_DIR=$T/L LISTEN_AUDIO=$T/A LISTEN_RB=$B LISTEN_GPDIR=$B LISTEN_ONCE=1 LISTEN_LOG=$T/log TMPDIR=$T/tmp \
       LISTEN_AUDIOSH=$T/audio.sh ACC_DIR=$T/acc PAUSESLEEP=1
mkdir -p "$T/L" "$T/A" "$T/tmp"
SH=${SH:-sh}
fail=0
chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
has() { [ -e "$1" ] && echo y || echo n; }
run() { for r in "$@"; do printf '%s\n' "$r" >> "$T/L/request"; done; $SH "$H/listen.sh"; }
st() { cat "$T/L/status"; }
state() { curl -s "$B/mock/state"; }
py() { python3 -I -c "$1"; }
now() { printf 'state: %s\ntitle: %s\nartist: Radio\nsource: radio\nelapsed: %s\nduration: 0\n' "$1" "$2" "$3" > "$T/A/now"; }
cp1252() { printf '%s' "$1" | python3 -I -c "import sys; sys.stdout.buffer.write(sys.stdin.read().encode('cp1252'))"; }

# ---------------------------------------------------------------- radio
run "find name jazz"
chk "radio: status" "$(st)" "ok 3 found"
chk "radio: only playable streams (no HLS, no broken, no WMA)" "$(cut -d'|' -f4 "$T/L/found" | tr '\n' ' ')" \
  "11111111-aaaa-4bbb-8ccc-000000000001 11111111-aaaa-4bbb-8ccc-000000000002 11111111-aaaa-4bbb-8ccc-000000000003 "
chk "radio: first row" "$(sed -n 1p "$T/L/found")" "$(cp1252 'http://stream.example.org/kiezjazz-128.mp3|Kiez Jazz Radio|Berlin, Germany · MP3 128 k|11111111-aaaa-4bbb-8ccc-000000000001')"
chk "radio: Latin-1 and a dash in Windows-1252" "$(sed -n 2p "$T/L/found" | cut -d'|' -f2,3)" "$(cp1252 'Radio Ñandú Café – Jazz|València, Spain · AAC 64 k')"
chk "radio: emoji out, bar out, no bitrate" "$(sed -n 3p "$T/L/found" | cut -d'|' -f2,3)" "$(cp1252 'Lo-Fi Jazz Beats 24/7|NL · OPUS')"
chk "radio: the question kept" "$(cat "$T/L/found.q")" "name|jazz"
chk "radio: user agent names the app" "$(state | py 'import json,sys; a=json.load(sys.stdin)["agents"]; print(set(a))')" "{'pocket-pumpkin-Listen/1.0'}"
run "find tag pop"
chk "radio: by tag" "$(cut -d'|' -f2 "$T/L/found")" "Nordsee Welle"
run "find name jazz" "rplay found 0"
chk "radio: plays the address of today (click answer)" "$(tail -n 1 "$T/A/request")" "radio http://stream.example.org/kiezjazz-128-today.mp3 Kiez Jazz Radio"
chk "radio: click counted" "$(state | py 'import json,sys; print(json.load(sys.stdin)["clicks"])')" "{'11111111-aaaa-4bbb-8ccc-000000000001': 1}"
printf 'https://stream.example.org/old.mp3|Old Station|Germany\n' > "$T/A/stations"
run "rplay fav 0"
chk "radio: a station of Music's list (no uuid)" "$(tail -n 1 "$T/A/request")" "radio https://stream.example.org/old.mp3 Old Station"
run "rplay fav 7"
chk "radio: a row that is not there" "$(grep -c . "$T/A/request")" 2

# ---------------------------------------------------------------- podcasts
run "add $B/feeds/slow.xml"
chk "pod: subscribed" "$(st)" "ok subscribed"
SID=$(cut -d'|' -f1 "$T/L/podcasts")
chk "pod: list row (1 new, 3 episodes)" "$(cut -d'|' -f2,3,4,7 "$T/L/podcasts")" "1|3|3|Slow Radio Testkiez"
run "open $SID"
chk "pod: episodes header" "$(sed -n 1,2p "$T/L/episodes" | tr '\n' ' ')" "#pod $SID #title Slow Radio Testkiez "
chk "pod: CDATA kept, middle dot" "$(sed -n 3p "$T/L/episodes" | cut -d'|' -f6)" "$(cp1252 '212 · Night trams & <quiet> streets')"
chk "pod: entities" "$(sed -n 4p "$T/L/episodes" | cut -d'|' -f6)" "$(cp1252 '211 · The last kiosk & café')"
chk "pod: emoji left out" "$(sed -n 5p "$T/L/episodes" | cut -d'|' -f6)" "$(cp1252 '210 · Canal sounds')"
chk "pod: dates in UTC (+0100, GMT, EST)" "$(sed -n '3,5p' "$T/L/episodes" | cut -d'|' -f1 | tr '\n' ' ')" "1797058800 1796457600 1795870800 "
chk "pod: lengths (41:05, 2280, 0:52:00)" "$(sed -n '3,5p' "$T/L/episodes" | cut -d'|' -f2 | tr '\n' ' ')" "2465 2280 3120 "
chk "pod: only the newest is new" "$(sed -n '3,5p' "$T/L/episodes" | cut -d'|' -f5 | tr '\n' ' ')" "1 0 0 "
chk "pod: no guid -> the address, a space encoded" "$(sed -n 3p "$T/L/pod/$SID.eps" | cut -f1,2)" "$B/media/slow%20210.mp3	$B/media/slow%20210.mp3"
chk "pod: opening it clears new" "$(cut -d'|' -f2 "$T/L/podcasts")" "0"
run "add $B/feeds/latin1.xml"
LID=$(sed -n 2p "$T/L/podcasts" | cut -d'|' -f1)
chk "pod: ISO-8859-1 feed title" "$(sed -n 2p "$T/L/podcasts" | cut -d'|' -f7)" "$(cp1252 'Kleine Wissenschaft für Überall')"
run "open $LID"
chk "pod: ISO-8859-1 episode" "$(sed -n 3p "$T/L/episodes" | cut -d'|' -f6)" "$(cp1252 'Möwen und Grüße')"
run "add $B/feeds/atom.xml"
AID=$(sed -n 3p "$T/L/podcasts" | cut -d'|' -f1)
chk "pod: Atom feed" "$(sed -n 3p "$T/L/podcasts" | cut -d'|' -f4,7)" "2|Deep Time Atom"
chk "pod: Atom dates" "$(cut -f3 "$T/L/pod/$AID.eps" | tr '\n' ' ')" "1796896800 1795683600 "
run "add $B/feeds/notafeed.xml"
chk "pod: not a feed" "$(st)" "error: could not read a podcast feed at that address"
run "add ftp://example.org/x"
chk "pod: not http" "$(st)" "error: that is not a web address (http:// or https://)"
run "add $B/feeds/slow.xml"
chk "pod: twice" "$(st)" "ok already subscribed"
run "add $B/feeds/big.xml"
BID=$(sed -n 4p "$T/L/podcasts" | cut -d'|' -f1)
chk "pod: big feed cut to 150" "$(grep -c . "$T/L/pod/$BID.eps")" 150
run "refresh"
chk "pod: refresh all" "$(st)" "ok"

# play: audio.sh without the "episode" line -> from the start, as a stream
run "open $SID" "play $SID 0"
chk "play: no resume yet -> radio line" "$(tail -n 1 "$T/A/request")" "$(cp1252 "radio $B/media/slow-212.mp3 212 · Night trams & <quiet> streets")"
chk "play: followed" "$(has "$T/L/playing")" y
T212=$(cp1252 '212 · Night trams & <quiet> streets')
now play "$T212" 300; run
chk "play: position kept while playing" "$(cut -f1,2,4 "$T/L/pod/pos")" "slow-212	300	0"
now play "$T212" 330; run
now stop "$T212" 0; run
chk "play: stopped -> last position" "$(cut -f1,2,4 "$T/L/pod/pos")" "slow-212	330	0"
chk "play: no longer followed" "$(has "$T/L/playing")" n
chk "play: episode row shows it" "$(sed -n 3p "$T/L/episodes" | cut -d'|' -f3,4)" "330|0"
# audio.sh with the "episode" line: resume where it stopped
printf '        episode) case $a in *) ;; esac;;\n' > "$T/audio.sh"
run "play $SID 0"
chk "resume: from 330 s, with the podcast's name" "$(tail -n 1 "$T/A/request")" "$(cp1252 "episode 330 $B/media/slow-212.mp3 212 · Night trams & <quiet> streets|Slow Radio Testkiez")"
now play "$T212" 1000; run "skip +30"
chk "skip: +30 s" "$(tail -n 1 "$T/A/request" | cut -d' ' -f1,2)" "episode 1030"
now play "$T212" 2440; run
now stop "$T212" 0; run
chk "end: played" "$(grep '^slow-212' "$T/L/pod/pos" | cut -f2,3,4)" "0	2465	1"
chk "end: row" "$(sed -n 3p "$T/L/episodes" | cut -d'|' -f3,4)" "0|1"
run "unplayed $SID 0"
chk "unplayed" "$(grep '^slow-212' "$T/L/pod/pos" | cut -f4)" 0
run "played $SID 1"
chk "played by hand" "$(grep '^slow-211' "$T/L/pod/pos" | cut -f2,3,4)" "0	2280	1"
run "allplayed $LID"
chk "all played" "$(sed -n 2p "$T/L/podcasts" | cut -d'|' -f3)" 0
run "play $SID 2" "stop"
chk "stop: asks audio.sh" "$(tail -n 1 "$T/A/request")" "stop"
# again: the last episode, found by its key (after a restart of the app)
run "again"
chk "again: the last episode" "$(tail -n 1 "$T/A/request" | cut -d' ' -f1,3)" "episode $B/media/slow%20210.mp3"
# a slow start (Bluetooth speaker, first FFmpeg): audio.sh says busy, the old title is still in now
run "stop"; now play "Old Station" 50; echo "busy connecting" > "$T/A/status"
run "play $SID 1"
awk -F'\t' -v OFS='\t' '{ $5 = $5 - 600; print }' "$T/L/playing" > "$T/p" && mv "$T/p" "$T/L/playing"
run
chk "slow start: still followed while audio.sh is busy" "$(has "$T/L/playing")" y
echo ok > "$T/A/status"; run
chk "slow start: given up once audio.sh is done and plays something else" "$(has "$T/L/playing")" n
# sleep timer
run "sleep 1"
chk "sleep: set" "$(( $(cat "$T/L/sleep") - $(date +%s) > 50 ))" 1
echo $(( $(date +%s) - 1 )) > "$T/L/sleep"; now play x 5; run
chk "sleep: stops what plays" "$(tail -n 1 "$T/A/request")" "stop"
chk "sleep: gone" "$(has "$T/L/sleep")" n
run "sleep 5" "sleep off"
chk "sleep: off" "$(has "$T/L/sleep")" n

# ---------------------------------------------------------------- podcast directory (off unless asked for)
run "search slow"
chk "search: off by default" "$(st)" "error: search is off; add the feed address instead"
LISTEN_DIRSEARCH=1 run "search slow radio"
chk "search: found" "$(st)" "ok 1 found"
chk "search: row" "$(cat "$T/L/podfound")" "$(cp1252 'Slow Radio Testkiez|Invented People · 212 listeners')"
chk "search: helper says it can" "$(has "$T/L/cansearch")" y
LISTEN_DIRSEARCH=1 run "sub 0"
chk "search: sub to one we have" "$(st)" "ok already subscribed"

# ---------------------------------------------------------------- Nextcloud sync (GPodderSync)
run "unsub $BID"
chk "unsub" "$(grep -c . "$T/L/podcasts")" 3
run "sync"
chk "sync: off" "$(st)" "ok sync is off"
echo on > "$T/L/sync"
run "sync"
chk "sync: no account" "$(st)" "setup: in Accounts, add your Nextcloud and switch on Podcasts"
mkdir -p "$T/acc"; ( umask 077; printf "SYNC_NAME='Test Cloud'\nSYNC_KIND='nextcloud'\nSYNC_URL='%s/'\nSYNC_USER='tester'\nSYNC_PASS='wrong\"pass'\nSYNC_USES='files podcasts'\n" "$B" > "$T/acc/nc.conf" )
run "sync"
chk "sync: wrong password" "$(st)" "error: Nextcloud did not accept the user or app password"
chk "sync: account shown" "$(cat "$T/L/acct")" "Test Cloud|127.0.0.1:$PORT"
sed -i.bak "s/^SYNC_PASS=.*/SYNC_PASS='app-pass-123'/" "$T/acc/nc.conf"; rm -f "$T/acc/nc.conf.bak"
run "sync"
chk "sync: first" "$(st)" "ok synced"
chk "sync: all our subscriptions went up" "$(state | py 'import json,sys; s=json.load(sys.stdin)["subs"]; print(sorted(k.rsplit("/",1)[1] for k,v in s.items() if v[0]))')" "['atom.xml', 'latin1.xml', 'slow.xml']"
chk "sync: since kept" "$(has "$T/L/pod/since_s")$(has "$T/L/pod/since_a")" yy
# another device: leaves latin1, subscribes big, listened to 211 halfway; we mark 212 played meanwhile
curl -s -o /dev/null -H 'Content-Type: application/json' --data "{\"remove\":[\"$B/feeds/latin1.xml\"],\"add\":[\"$B/feeds/big.xml\"],\"actions\":[{\"podcast\":\"$B/feeds/slow.xml\",\"episode\":\"$B/media/slow-211.mp3\",\"guid\":\"slow-211\",\"action\":\"PLAY\",\"timestamp\":\"2030-01-01T10:00:00\",\"started\":0,\"position\":600,\"total\":2280},{\"podcast\":\"$B/feeds/atom.xml\",\"episode\":\"$B/media/deep-2.mp3\",\"action\":\"play\",\"timestamp\":\"2030-01-01T10:00:00\",\"started\":0,\"position\":100,\"total\":0},{\"podcast\":\"$B/feeds/atom.xml\",\"episode\":\"$B/media/deep-1.mp3\",\"action\":\"download\",\"timestamp\":\"2030-01-01T10:00:00\"}]}" "$B/mock/device"
run "played $SID 0"
chk "sync: a change is synced on its own (autosync)" "$(st)" "ok synced"
chk "sync: their unsubscribe" "$(cut -d'|' -f7 "$T/L/podcasts" | grep -c Wissenschaft)" 0
chk "sync: their subscribe" "$(cut -d'|' -f7 "$T/L/podcasts" | grep -c 'Kiez Hour')" 1
chk "sync: their position (by guid)" "$(grep '^slow-211' "$T/L/pod/pos" | cut -f2,3,4)" "600	2280	0"
chk "sync: their position (by address)" "$(grep '^urn:deep:2' "$T/L/pod/pos" | cut -f2)" "100"
chk "sync: our action went up" "$(state | py 'import json,sys; a=[x for t,x in json.load(sys.stdin)["actions"] if x.get("guid")=="slow-212"][-1]; print(a["action"], a["position"], a["total"], a["episode"].rsplit("/",1)[1], len(a["timestamp"]), a["timestamp"][10])')" "play 2465 2465 slow-212.mp3 19 T"
chk "sync: pending emptied" "$(has "$T/L/pod/acts")" n
chk "sync: summary" "$(cut -d'|' -f2 "$T/L/synced")" "4 in, 1 out"
# an older action from elsewhere does not win over ours
curl -s -o /dev/null -H 'Content-Type: application/json' --data "{\"actions\":[{\"podcast\":\"$B/feeds/slow.xml\",\"episode\":\"$B/media/slow-212.mp3\",\"guid\":\"slow-212\",\"action\":\"play\",\"timestamp\":\"2001-01-01T00:00:00\",\"started\":0,\"position\":5,\"total\":2465}]}" "$B/mock/device"
run "sync"
chk "sync: older action ignored" "$(grep '^slow-212' "$T/L/pod/pos" | cut -f2,4)" "0	1"
run "unsub $AID"; run sync
chk "sync: unsubscribe goes up" "$(state | py 'import json,sys; s=json.load(sys.stdin)["subs"]; print([v[0] for k,v in s.items() if k.endswith("atom.xml")])')" "[False]"
chk "secret: never in the log" "$(grep -c 'app-pass-123\|wrong"pass' "$T/log")" 0
chk "secret: nothing left in tmp" "$(ls "$T/tmp" | wc -l | tr -d ' ')" 0
chk "secret: not in the app's files" "$(grep -rl 'app-pass-123' "$T/L" | wc -l | tr -d ' ')" 0
chk "sync: the mock saw no bad auth after the fix" "$(state | py 'import json,sys; print(json.load(sys.stdin)["auth_fail"])')" 1

[ $fail = 0 ] && echo "all passed" || echo "SOME FAILED"
exit $fail
