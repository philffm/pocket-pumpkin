#!/bin/sh
# keep_test.sh: "keep <url> <Folder/Name>" of pumpkinos-kindle/audio.sh: a web address kept offline, so Offline lists and plays it.
#   sh tools/keep_test.sh        (or SH="busybox sh" sh tools/keep_test.sh; SRC=<folder> tests another copy of the scripts)
# The real audio.sh runs in a temp folder with stubs for lipc and a fake ffmpeg; the files come from
# python3 -m http.server on 127.0.0.1. A curl wrapper on the PATH logs every call (no -k, no Nextcloud request).
R=$(cd "$(dirname "$0")/.." && pwd); SH=${SH:-sh}; SRC=${KEEP_TEST_SRC:-$R/pumpkinos-kindle}
T=$(mktemp -d); PORT=${PORT:-$((3917 + $$ % 3000))}
trap 'kill $AP $HP 2>/dev/null; wait 2>/dev/null; rm -rf "$T"' EXIT
fails=0; n=0
ok() { n=$((n+1)); if [ "$2" = "$3" ]; then :; else echo "FAIL $1: got '$2' want '$3'"; fails=$((fails+1)); fi; }
REALCURL=$(command -v curl)
H=$T/h; W=$T/www; M=$T/Music; B=$T/bin; A=$H/vfs/app_card/PALM/Audio
mkdir -p "$H/audio" "$W" "$B" "$T/acc"
cp "$SRC/audio.sh" "$SRC/syncconf.sh" "$SRC/pause.sh" "$SRC/tlsget.sh" "$H/"
for s in lipc-set-prop lipc-get-prop initctl; do printf '#!/bin/sh\nexit 1\n' > "$B/$s"; chmod +x "$B/$s"; done
printf '#!/bin/sh\necho "$*" >> "%s/curl.log"\nexec "%s" "$@"\n' "$T" "$REALCURL" > "$B/curl"; chmod +x "$B/curl"
cat > "$H/audio/ffmpeg" <<'EOF'
#!/bin/sh
echo "Input #0, mp3, from '$*':"; echo "  Metadata:"; echo "    title           : Tag Title"; echo "    artist          : Tag Artist"
echo "  Duration: 00:01:23.45, start: 0.0, bitrate: 128 kb/s"
EOF
chmod +x "$H/audio/ffmpeg"
head -c 100000 /dev/urandom > "$W/clip.mp3"; cp "$W/clip.mp3" "$W/clip.m4a"; head -c 2000000 /dev/urandom > "$W/two.mp3"; head -c 5000 /dev/urandom > "$W/x.bin"
python3 -I -m http.server "$PORT" --bind 127.0.0.1 --directory "$W" > "$T/http.log" 2>&1 & HP=$!
U=http://127.0.0.1:$PORT
i=0; until "$REALCURL" -s -o /dev/null "$U/clip.mp3"; do i=$((i+1)); [ $i -gt 50 ] && { echo "http server did not start"; exit 1; }; sleep 0.2; done
: > "$T/curl.log"

AP=
startaudio() {  # startaudio [env]: audio.sh in $H, no Nextcloud account, nothing from the internet
  stopaudio; rm -f "$A/request" "$A/status"
  ( cd "$H" && exec env PATH="$B:$PATH" AUDIO_MUSIC="$M" SHELF_URL=http://127.0.0.1:1/none ACC_DIR="$T/acc" SYNC_NEW="$T/none.conf" SYNC_OLD="$T/none.old" \
      PAUSESLEEP=1 "$@" $SH ./audio.sh >> "$T/audio.out" 2>&1 ) & AP=$!
  i=0; while [ ! -s "$A/status" ] && [ $i -lt 100 ]; do sleep 0.1; i=$((i+1)); done
}
stopaudio() { [ -n "$AP" ] && { kill $AP 2>/dev/null; wait $AP 2>/dev/null; }; AP=; }
idle() {  # wait until the request is taken and the saver is done
  sleep 0.3; i=0
  while { [ -e "$A/request" ] || [ -e "$A/request.run" ] || [ -e "$A/saving" ] || [ -s "$A/.keepqueue" ]; } && [ $i -lt 300 ]; do sleep 0.2; i=$((i+1)); done
  sleep 1.5   # the loop's relist
}
req() { printf '%s\n' "$1" >> "$A/request"; idle; }
reqf() { printf "$@" >> "$A/request"; idle; }   # printf format: bytes of Windows-1252
files() { (cd "$M" 2>/dev/null && find . -type f | sed 's#^\./##' | sort); }
parts() { find "$T" -name '*.part' | wc -l | tr -d ' '; }
calls() { wc -l < "$T/curl.log" | tr -d ' '; }
lg() { cat "$H/audio.log" 2>/dev/null; }

startaudio
# ---- a normal keep: file, tags, list
req "keep $U/clip.mp3?token=SECRET123 News/Quelle A/2026-12-23 08-15 Titel"
f="$M/News/Quelle A/2026-12-23 08-15 Titel.mp3"
ok "keep: the file is there" "$(cmp -s "$f" "$W/clip.mp3" && echo same)" same
ok "keep: no .part" "$(parts)" 0
ok "keep: saving line gone" "$([ -e "$A/saving" ] && echo y || echo n)" n
ok "keep: logged without address" "$(lg | grep -c -e SECRET123 -e 127.0.0.1)" 0
ok "keep: logged by name" "$(lg | grep -c 'kept News/Quelle A/2026-12-23 08-15 Titel.mp3')" 1
ok "keep: the given name is the title" "$(grep -F "$(printf 'News/Quelle A/2026-12-23 08-15 Titel.mp3\t2026-12-23 08-15 Titel\tTag Artist')" "$A/tags" | wc -l | tr -d ' ')" 1
ok "keep: not in kept (Sync has nothing to fetch)" "$([ -e "$A/kept" ] && echo y || echo n)" n
req "open local"
ok "offline: root lists the folder, saved" "$(grep '^d|News' "$A/list")" "d|News|1"
req "open local 0"
req "open local 0"
ok "offline: deep folder path" "$(grep '^#path' "$A/list")" "#path News/Quelle A"
ok "offline: the song, by its name, saved" "$(grep '^f|' "$A/list")" "f|2026-12-23 08-15 Titel|1"
req "play 0"
ok "play: queue entry is a local song" "$(cat "$A/.queue")" "local|News/Quelle A/2026-12-23 08-15 Titel.mp3|2026-12-23 08-15 Titel|Quelle A"
req "stop"

# ---- names that try to leave Music, and odd characters
c0=$(calls)
req "keep $U/clip.mp3 ../../escape/x"
req "keep $U/clip.mp3 /abs/path"
req "keep $U/clip.mp3 a/../../b/./c.mp3"
req "keep $U/clip.mp3 ...//d  "
ok "names: no escape folder beside Music" "$([ -e "$T/escape" ] || [ -e "$T/abs" ] || [ -e "$T/b" ] && echo y || echo n)" n
ok "names: .. and / are dropped" "$(files | grep -v '^News/' | tr '\n' ' ')" "a/b/c.mp3 abs/path.mp3 d.mp3 escape/x.mp3 "
reqf 'keep %s/clip.mp3 N\374sse "x" \\ it'"'"'s*?:|<>\001\t.\n' "$U"
ok "names: quotes, reserved characters, control characters; cp1252 becomes UTF-8" "$(files | grep 'sse')" "$(printf 'N\303\274sse -x- - it'"'"'s------.mp3')"
long=$(awk 'BEGIN { for (i = 0; i < 300; i++) printf "w"; print "" }')
req "keep $U/clip.mp3 L/$long"
ok "names: a part is cut at 80 bytes" "$(files | grep '^L/' | awk -F/ '{ print length($2) }')" 84
req "keep $U/clip.mp3 Same/Name"
req "keep $U/clip.mp3 Same/Name"
req "keep $U/clip.mp3 Same/Name.mp3"
ok "names: the same name again gets a number" "$(files | grep '^Same/' | tr '\n' ' ')" "Same/Name 2.mp3 Same/Name 3.mp3 Same/Name.mp3 "
req "keep $U/clip.mp3 Pod/Folge.M4A"
req "keep $U/clip.m4a?x=1 Pod/Folge 2"
ok "names: an extension is kept, else the address' or .mp3" "$(files | grep '^Pod/' | tr '\n' ' ')" "Pod/Folge 2.m4a Pod/Folge.M4A "

# ---- refused
cnt=$(files | wc -l | tr -d ' '); c1=$(calls)
req "keep $U/clip.mp3"
req "keep $U/clip.mp3 ../.."
req "keep $U/clip.mp3 . . ./.."
req "keep file:///etc/hosts Evil/Hosts"
req "keep ftp://127.0.0.1/x Evil/Ftp"
req "keep -oEvil Evil/Opt"
req "keep not-a-url Evil/No"
ok "refused: no file made" "$(files | wc -l | tr -d ' ')" "$cnt"
ok "refused: curl not even started" "$(calls)" "$c1"
ok "refused: logged" "$(lg | grep -c 'keep refused')" 7
ok "refused: says why (the last one was not a web address)" "$(cat "$A/keepfail")" "not a web address"

# ---- failures: no .part, no address in the log
c1=$(calls); : > "$H/audio.log"
req "keep $U/missing.mp3?tok=ABC999 Fail/NotThere"
ok "404: asked" "$([ "$(calls)" -gt "$c1" ] && echo y || echo n)" y
req "keep http://127.0.0.1:1/x.mp3?tok=ABC999 Fail/Refused"
ok "failed: no file" "$(files | grep -c '^Fail/')" 0
ok "failed: no .part" "$(parts)" 0
ok "failed: no empty folder left? (a folder may stay, no file in it)" "$(find "$M/Fail" -type f 2>/dev/null | wc -l | tr -d ' ')" 0
ok "failed: logged by name" "$(lg | grep -c -e 'keep failed: Fail/NotThere.mp3' -e 'keep failed: Fail/Refused.mp3')" 2
ok "failed: no address or token in the log" "$(lg | grep -c -e ABC999 -e 127.0.0.1 -e missing)" 0
ok "failed: says so, for the app" "$(cat "$A/keepfail")" "download failed"
req "keep $U/clip.mp3 After/Fail"
ok "failed: the next keep works, the message is gone" "$(files | grep -c '^After/')$([ -e "$A/keepfail" ] && echo y || echo n)" 1n

# ---- the certificate check: never -k; nothing asked of Nextcloud
ok "curl was used" "$([ "$(calls)" -gt 5 ] && echo y || echo n)" y
ok "curl: never -k or --insecure" "$(grep -c -e ' -k' -e '--insecure' -e '^-k' "$T/curl.log")" 0
ok "no Nextcloud: no PROPFIND or account file" "$(grep -c -e PROPFIND -e audio-curl.cfg "$T/curl.log")" 0
ok "no Nextcloud: no setup message" "$(grep -c setup "$A/status")" 0
req "sync"
ok "no Nextcloud: sync does nothing" "$(grep -c setup "$A/status")" 0

# ---- two keeps at once: queued, one after the other, the saver runs once
for k in 1 2 3; do printf 'keep %s/clip.mp3 Many/Clip %s\n' "$U" "$k" >> "$A/request"; done; idle
ok "queue: three at once" "$(files | grep -c '^Many/')" 3
ok "queue: nothing left over" "$(ls -a "$A" | grep -c -e keepqueue -e savequeue)" 0
printf 'keep %s/two.mp3 Many/Big\n' "$U" >> "$A/request"; sleep 0.5
printf 'keep %s/clip.mp3 Many/Small\n' "$U" >> "$A/request"; idle
ok "queue: a keep while one runs is queued" "$(files | grep -c -e '^Many/Big' -e '^Many/Small')" 2

# ---- Remove: the file, the folders it leaves empty, the place shown
req "keep $U/clip.mp3 Solo/Quelle/Eins"
req "keep $U/clip.mp3 Solo/Quelle/Zwei"
idx() { grep -n "^$2|$3\$" "$A/.names" | cut -d: -f1 | head -n 1 | awk '{ print $1 - 1 }'; }
req "open local"; req "open local $(idx x d Solo)"; req "open local $(idx x d Quelle)"
ok "remove: in the folder" "$(grep '^#path' "$A/list")" "#path Solo/Quelle"
req "unsave $(idx x f Eins.mp3)"
ok "remove: that file is gone" "$(files | grep '^Solo/' | tr '\n' ' ')" "Solo/Quelle/Zwei.mp3 "
ok "remove: the folder stays while it has songs" "$(grep '^f|' "$A/list")" "f|Zwei|1"
req "unsave $(idx x f Zwei.mp3)"
ok "remove: the last song and the empty folders are gone" "$([ -e "$M/Solo" ] && echo y || echo n)" n
ok "remove: Music itself stays" "$([ -d "$M" ] && echo y || echo n)" y
ok "remove: the list steps up to a folder that exists" "$(cat "$A/.where")" "local|"
ok "remove: nothing was written to kept" "$([ -e "$A/kept" ] && echo y || echo n)" n
req "open local"; req "open local $(idx x d Many)"
req "unsave $(idx x f 'Big.mp3')"
ok "remove: a big one" "$(files | grep -c '^Many/Big')" 0

# ---- too little room (AUDIO_FREE_KB: what df would say); an address that is too big for the room left
c1=$(calls)
startaudio AUDIO_FREE_KB=1000
req "keep $U/clip.mp3 Room/None"
ok "no room: nothing downloaded" "$(calls)" "$c1"
ok "no room: no file" "$(files | grep -c '^Room/')" 0
ok "no room: logged and said" "$(lg | grep -c 'keep failed: Room/None.mp3 (not enough room)')$(cat "$A/keepfail")" "1not enough room"
startaudio AUDIO_FREE_KB=52500
req "keep $U/two.mp3 Room/TooBig"
ok "room for 1.3 MB, file 2 MB: stopped, no .part, no file" "$(files | grep -c '^Room/')$(parts)" 00
ok "room: the asked-for size was passed" "$(grep -c -e '--max-filesize 1331200' "$T/curl.log")" 1
req "keep $U/clip.mp3 Room/Fits"
ok "room for 1.3 MB, file 0.1 MB: kept" "$(files | grep -c '^Room/Fits')" 1

# ---- start: half downloads of a stop are removed; no ffmpeg yet: the name is still the title
stopaudio; mkdir -p "$M/Old"; : > "$M/Old/half.mp3.part"; printf 'Old/x.mp3\t%s/clip.mp3\n' "$U" > "$A/.keepqueue"
mv "$H/audio/ffmpeg" "$T/ffmpeg.off"
startaudio
ok "start: .part and old queue removed" "$(parts)$([ -e "$A/.keepqueue" ] && echo y || echo n)" 0n
req "keep $U/clip.mp3 NoFF/Clip"
ok "no ffmpeg: kept" "$(files | grep -c '^NoFF/')" 1
ok "no ffmpeg: the title is the name" "$(awk -F'\t' '$1 == "NoFF/Clip.mp3" { print $2 "|" $3 }' "$A/tags")" "Clip|"
mv "$T/ffmpeg.off" "$H/audio/ffmpeg"
stopaudio

echo "keep_test: $n checks, $fails failed"
[ $fails = 0 ]
