#!/bin/sh
# audio.sh: sound for Palm OS on the Kindle, over Bluetooth. Started by run.sh. The Kindle has no speaker: sound goes
# through the firmware's own audio path (GStreamer's mixersink, as for Audible and VoiceView) to the connected
# Bluetooth headphones or speaker. Files are decoded by a small static ffmpeg, fetched from the store on first use.
#
# The apps write lines to PALM/Audio/request:
#   radio <url> <name>         play an internet radio station (the name may have spaces)
#   find <words>               look for stations on radio-browser.info -> PALM/Audio/found (url|name|info)
#   open nc|local [<i>]        list the Nextcloud music folder, or the offline copies, or entry <i> of the list shown
#   up                         one folder up
#   play <i>                   play entry <i> of the list and the files after it
#   save <i> | unsave <i>      keep entry <i> (a folder or a file) offline in /mnt/us/palm/Music, or remove the copy
#   pause | resume | toggle | next | prev | stop | volume <0-100>
#   sound <name> [<event>]     a system sound (chime, beep, startup, click, pop); <event> is checked against Sounds
#   bt on|off|scan|pair <mac>|confirm|connect <mac>|disconnect <mac>|forget <mac>|refresh
# and read PALM/Audio/now ("key: value": state, title, artist, source, elapsed, duration, index, count, volume),
# list (the list shown: "#src nc|local", "#path ...", then "d|name|saved" or "f|name|saved" lines), found,
# bt ("enabled 0/1", "connected <name>", "p|mac|name" paired, "f|mac|name" found, "pairing <number>"), saving and
# status ("ok", "busy ...", "error ...", "setup"). Texts for Palm OS are in Windows-1252.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Audio
MUSIC=${AUDIO_MUSIC:-/mnt/us/palm/Music}
CACHE=./audio
STORE=${SHELF_URL:-https://raw.githubusercontent.com/philffm/kindle-palmos/main/store}
NCCONF=${NC_CONF:-/mnt/us/nextcloud.conf}
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./audio.log; }
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
mkdir -p "$D" "$CACHE"

latin() {  # UTF-8 -> Windows-1252 for the letters Palm fonts have
  LC_ALL=C awk 'BEGIN { split("8364 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 381 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 382 376", u, " ")
      split("128 130 131 132 133 134 135 136 137 138 139 140 142 145 146 147 148 149 150 151 152 153 154 155 156 158 159", c, " ")
      for (i in u) cp[u[i] + 0] = c[i] + 0
      for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i }
    { o = ""; n = length($0)
      for (i = 1; i <= n; i++) { b = ord[substr($0, i, 1)]
        if (b < 128) { o = o substr($0, i, 1); continue }
        if (b >= 224 && i + 2 <= n) { v = (b - 224) * 4096 + (ord[substr($0, i + 1, 1)] - 128) * 64 + ord[substr($0, i + 2, 1)] - 128; i += 2 }
        else if (b >= 192 && i + 1 <= n) { v = (b - 192) * 64 + ord[substr($0, i + 1, 1)] - 128; i++ }
        else { i += 3; continue }   # 4 bytes (emoji): left out
        if (v >= 160 && v < 256) o = o sprintf("%c", v); else if (v in cp) o = o sprintf("%c", cp[v]); else o = o "?" }
      print o }'
}
urlenc() {  # percent-encode a path (UTF-8), keeping /
  LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i }
    { o = ""; for (i = 1; i <= length($0); i++) { ch = substr($0, i, 1)
        if (ch ~ /[A-Za-z0-9._~\/-]/) o = o ch; else o = o sprintf("%%%02X", ord[ch]) }
      print o }'
}
urldec() { LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) hex[sprintf("%02X", i)] = sprintf("%c", i); for (i = 0; i < 256; i++) hex[sprintf("%02x", i)] = sprintf("%c", i) }
  { o = ""; s = $0; while ((p = index(s, "%")) > 0) { o = o substr(s, 1, p - 1); h = substr(s, p + 1, 2); o = o ((h in hex) ? hex[h] : "%" h); s = substr(s, p + 3) } print o s }'; }
q() { printf "'%s'" "$(printf %s "$1" | sed "s/'/'\\\\''/g")"; }   # quoted for sh

fetch() { curl -fsS -m 600 --retry 2 -o "$2" "$1" 2>>./audio.log || curl -fsS -k -m 600 --retry 2 -o "$2" "$1" 2>>./audio.log; }
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi; }
tool() {  # tool NAME: a helper from the store (bin/NAME-armhf.gz, checked against bin/SHA256SUMS) into $CACHE
  [ -x "$CACHE/$1" ] && return 0
  status "busy getting $1 (once)"
  fetch "$STORE/bin/SHA256SUMS" "$CACHE/.sums" && fetch "$STORE/bin/$1-armhf.gz" "$CACHE/.$1.gz" || { status "error: couldn't download $1"; return 1; }
  want=$(grep " $1-armhf.gz\$" "$CACHE/.sums" | cut -d' ' -f1)
  if [ -z "$want" ] || [ "$(sha "$CACHE/.$1.gz")" != "$want" ]; then log "$1: checksum differs"; status "error: $1 download was damaged"; rm -f "$CACHE/.$1.gz"; return 1; fi
  gunzip -c "$CACHE/.$1.gz" > "$CACHE/$1.new" && chmod 755 "$CACHE/$1.new" && mv "$CACHE/$1.new" "$CACHE/$1"
  rm -f "$CACHE/.$1.gz"
  status ok
}
GST=$(command -v gst-launch || command -v gst-launch-0.10)
# the firmware's GStreamer has no wavparse or audioconvert: raw 16-bit stereo 44.1 kHz goes straight into mixersink
SINK="fdsrc fd=0 ! audio/x-raw-int,rate=44100,channels=2,width=16,depth=16,signed=true,endianness=1234 ! mixersink"

# ------------------------------------------------------------------ playback
STATE=stop PID= T0=0 PAUSED=0 IDX=0 COUNT=0 TITLE= ARTIST= SRC= DUR=0 VOL=$(cat "$D/volume" 2>/dev/null || echo 60)
now() {
  el=0
  if [ "$STATE" = play ]; then el=$(( $(date +%s) - T0 )); elif [ "$STATE" = pause ]; then el=$(( PAUSED - T0 )); fi
  [ $el -lt 0 ] && el=0
  { echo "state: $STATE"; echo "title: $TITLE"; echo "artist: $ARTIST"; echo "source: $SRC"; echo "elapsed: $el"; echo "duration: $DUR"
    echo "index: $IDX"; echo "count: $COUNT"; echo "volume: $VOL"; } > "$D/now.tmp"
  mv "$D/now.tmp" "$D/now"
}
halt() {  # stop what plays
  [ -n "$PID" ] && { kill -CONT -"$PID" 2>/dev/null; kill -TERM -"$PID" 2>/dev/null; kill -TERM "$PID" 2>/dev/null; }
  PID=
}
ncload() {
  NC_URL= NC_USER= NC_PASS= NC_MUSIC=
  [ -f "$NCCONF" ] && . "$NCCONF"
  NC_URL=${NC_URL%/}; NC_MUSIC=${NC_MUSIC:-Music}
  umask 077; printf 'user = "%s:%s"\n' "$NC_USER" "$NC_PASS" > /tmp/audio-curl.cfg; umask 022
}
start() {  # start <offset seconds>: the queue entry $IDX
  off=${1:-0}
  halt
  line=$(sed -n "$((IDX + 1))p" "$D/.queue")
  [ -n "$line" ] || { STATE=stop; now; return; }
  kind=${line%%|*}; rest=${line#*|}; ref=${rest%%|*}; rest=${rest#*|}; TITLE=${rest%%|*}; ARTIST=${rest#*|}
  [ -x "$CACHE/ffmpeg" ] || tool ffmpeg || { STATE=stop; now; return; }
  [ -n "$GST" ] || { status "error: this Kindle has no gst-launch"; STATE=stop; now; return; }
  vf=$(awk -v v="$VOL" 'BEGIN { printf "%.2f", v / 100 }')
  ff="$CACHE/ffmpeg -v error -nostdin"
  dec="-af volume=$vf -ac 2 -ar 44100 -f s16le pipe:1"
  DUR=0
  case $kind in
    radio) SRC=radio; src="curl -sSL -k --connect-timeout 15 $(q "$ref") | $ff -i pipe:0 $dec";;
    local) SRC=offline; f="$MUSIC/$ref"
           DUR=$($CACHE/ffmpeg -i "$f" 2>&1 | sed -n 's/.*Duration: \([0-9]*\):\([0-9]*\):\([0-9]*\).*/\1 \2 \3/p' | awk '{ print $1 * 3600 + $2 * 60 + $3 }')
           src="$ff -ss $off -i $(q "$f") $dec";;
    nc) SRC=nextcloud; ncload
        if [ -f "$MUSIC/$ref" ]; then src="$ff -ss $off -i $(q "$MUSIC/$ref") $dec"; SRC=offline
        else src="curl -sS -k -K /tmp/audio-curl.cfg $(q "$NC_URL/remote.php/dav/files/$NC_USER/$(printf %s "$NC_MUSIC/$ref" | urlenc)") | $ff -ss $off -i pipe:0 $dec"; fi;;
  esac
  printf '%s | %s %s\n' "$src" "$GST -q" "$(printf %s "$SINK" | sed 's/audio\/x-raw-int[^ ]*/"&"/')" > /tmp/audio-pipe.sh
  setsid sh /tmp/audio-pipe.sh >/dev/null 2>>./audio.log &
  PID=$!
  STATE=play; T0=$(( $(date +%s) - off ))
  log "play $kind $(printf %s "$TITLE" | head -c 60)"
  now
}
volume() { VOL=$1; echo "$VOL" > "$D/volume"
  if [ "$STATE" = play ] && [ "$SRC" != radio ]; then start $(( $(date +%s) - T0 )); elif [ "$STATE" = play ]; then start 0; fi; now; }

# ------------------------------------------------------------------ lists: Nextcloud music and the offline copies
# $D/list is what the app shows; $D/.names holds the same entries in UTF-8, $D/.where the folder: "nc|path"
isaudio() { case $(printf %s "$1" | tr 'A-Z' 'a-z') in *.mp3|*.m4a|*.m4b|*.aac|*.ogg|*.oga|*.opus|*.flac|*.wav) return 0;; esac; return 1; }
show() {  # show SRC PATH: write list/.names from "d|name" / "f|name" lines on stdin
  src=$1; path=$2
  sort -t'|' -k1,1 -k2,2 > "$D/.names.new"
  { echo "#src $src"; printf '#path %s\n' "$path" | latin
    while IFS='|' read -r t n; do
      p=${path:+$path/}$n; s=0
      if [ -e "$MUSIC/$p" ]; then s=1; fi
      printf '%s|%s|%s\n' "$t" "$n" "$s"
    done < "$D/.names.new" | latin; } > "$D/list.new"
  mv "$D/.names.new" "$D/.names"; mv "$D/list.new" "$D/list"
  printf '%s|%s\n' "$src" "$path" > "$D/.where"
  free=$(df -k /mnt/us 2>/dev/null | awk 'NR == 2 { printf "%d", $4 / 1024 }'); used=$(du -sk "$MUSIC" 2>/dev/null | awk '{ printf "%d", $1 / 1024 }')
  echo "${used:-0} ${free:-0}" > "$D/space"
}
ncls() {  # ncls PATH: "d|name" and "f|name" lines of a Nextcloud music folder (1 when it isn't there)
  base="/remote.php/dav/files/$NC_USER/$NC_MUSIC"
  u="$NC_URL$base/$(printf %s "$1" | urlenc)"
  curl -sS -k -m 60 -K /tmp/audio-curl.cfg -X PROPFIND -H 'Depth: 1' -H 'Content-Type: text/xml' \
    --data '<?xml version="1.0"?><d:propfind xmlns:d="DAV:"><d:prop><d:resourcetype/></d:prop></d:propfind>' "${u%/}/" > /tmp/audio-dav.$$ 2>>./audio.log
  grep -q 'multistatus' /tmp/audio-dav.$$ || { rm -f /tmp/audio-dav.$$; return 1; }
  self=$(printf %s "$base/$1" | sed 's#/*$##')
  tr -d '\n' < /tmp/audio-dav.$$ | sed 's/<[a-zA-Z]*:response>/\n/g' | sed -n '2,$p' | while read -r r; do
    h=$(printf %s "$r" | sed -n 's/.*<[a-zA-Z]*:href>\([^<]*\)<\/[a-zA-Z]*:href>.*/\1/p' | urldec | sed 's#/*$##')
    case $h in *"$self") continue;; esac   # the folder itself
    t=f; case $r in *collection*) t=d;; esac
    n=${h##*/}
    if [ $t = d ] || isaudio "$n"; then printf '%s|%s\n' "$t" "$n"; fi
  done
  rm -f /tmp/audio-dav.$$
}
nclist() {  # nclist PATH: show a Nextcloud music folder
  ncload
  [ -n "$NC_URL" ] || { status "setup: Nextcloud isn't set up (the Nextcloud app does it)"; return 1; }
  status "busy loading"
  ncls "$1" > /tmp/audio-ls || { status "error: no music folder \"$NC_MUSIC\" in Nextcloud"; return 1; }
  show nc "$1" < /tmp/audio-ls
  status ok
}
loclist() {  # loclist PATH
  mkdir -p "$MUSIC"
  ( cd "$MUSIC/$1" 2>/dev/null && for n in *; do [ -e "$n" ] || continue
      if [ -d "$n" ]; then printf 'd|%s\n' "$n"; elif isaudio "$n"; then printf 'f|%s\n' "$n"; fi; done ) | show local "$1"
  status ok
}
entry() { sed -n "$(( $1 + 1 ))p" "$D/.names"; }   # entry I: "t|name" in UTF-8
where() { W=$(cat "$D/.where" 2>/dev/null); WSRC=${W%%|*}; WPATH=${W#*|}; }
openlist() {  # openlist SRC [I]
  where
  if [ -z "$2" ]; then p=; else e=$(entry "$2"); [ "${e%%|*}" = d ] || return; p=${WPATH:+$WPATH/}${e#*|}; fi
  if [ "$1" = nc ]; then nclist "$p"; else loclist "$p"; fi
}
up() { where; p=$(dirname "/$WPATH" | sed 's#^/##; s#^\.$##'); [ "$WPATH" = "" ] && return; if [ "$WSRC" = nc ]; then nclist "$p"; else loclist "$p"; fi; }
playat() {  # play I: entry I and the files after it, in this folder
  where; i=0; k=0; IDX=0
  : > "$D/.queue"
  while IFS='|' read -r t n; do
    if [ "$t" = f ]; then
      [ $i -ge "$1" ] || { i=$((i + 1)); continue; }
      tt=$(printf %s "$n" | sed 's/\.[^.]*$//' | latin); al=$(printf %s "${WPATH##*/}" | latin)
      printf '%s|%s|%s|%s\n' "$WSRC" "${WPATH:+$WPATH/}$n" "$tt" "$al" >> "$D/.queue"; k=$((k + 1))
    fi
    i=$((i + 1))
  done < "$D/.names"
  COUNT=$k; [ $k -gt 0 ] && start 0
}
saver() {  # in the background: download what $D/.savequeue lists ("path" lines, files or folders), one at a time
  ncload
  while [ -s "$D/.savequeue" ]; do
    p=$(head -n 1 "$D/.savequeue"); sed -i '1d' "$D/.savequeue"
    : > /tmp/audio-files
    if printf %s "$p" | grep -q '/$'; then   # a folder: its audio files
      p=${p%/}
      ncls "$p" | while IFS='|' read -r t n; do [ "$t" = f ] && printf '%s\n' "$p/$n"; done >> /tmp/audio-files
    else printf '%s\n' "$p" >> /tmp/audio-files; fi
    tot=$(wc -l < /tmp/audio-files); k=0
    while read -r f; do
      k=$((k + 1)); printf '%s %d/%d\n' "$(printf %s "${p##*/}" | latin)" $k "$tot" > "$D/saving"
      [ -f "$MUSIC/$f" ] && continue
      mkdir -p "$(dirname "$MUSIC/$f")"
      curl -sS -k -f -m 1800 -K /tmp/audio-curl.cfg -o "$MUSIC/$f.part" "$NC_URL/remote.php/dav/files/$NC_USER/$(printf %s "$NC_MUSIC/$f" | urlenc)" 2>>./audio.log \
        && mv "$MUSIC/$f.part" "$MUSIC/$f" || { rm -f "$MUSIC/$f.part"; log "save failed: $f"; }
    done < /tmp/audio-files
  done
  rm -f "$D/saving"
  touch "$D/.relist"   # the loop shows the saved marks
}
save() {
  where; e=$(entry "$1"); [ -n "$e" ] && [ "$WSRC" = nc ] || return
  p=${WPATH:+$WPATH/}${e#*|}; [ "${e%%|*}" = d ] && p="$p/"
  printf '%s\n' "$p" >> "$D/.savequeue"
  if [ ! -f "$D/saving" ]; then echo "starting" > "$D/saving"; saver & fi
}
unsave() { where; e=$(entry "$1"); [ -n "$e" ] || return; rm -rf "$MUSIC/${WPATH:+$WPATH/}${e#*|}"
  if [ "$WSRC" = nc ]; then nclist "$WPATH"; else loclist "$WPATH"; fi; }

# ------------------------------------------------------------------ radio-browser.info
findradio() {
  status "busy looking"
  w=$(printf %s "$*" | utf8 | urlenc | sed 's/%20/+/g')
  for host in de1 at1 nl1; do
    curl -sS -m 20 "https://$host.api.radio-browser.info/json/stations/search?name=$w&limit=40&hidebroken=true&order=clickcount&reverse=true" > /tmp/audio-found.json 2>>./audio.log && [ -s /tmp/audio-found.json ] && break
  done
  sed 's/},{/}\n{/g' /tmp/audio-found.json | awk '
    function v(k,   s) { if (match($0, "\"" k "\":\"[^\"]*\"")) { s = substr($0, RSTART + length(k) + 4, RLENGTH - length(k) - 5); return s } return "" }
    function n(k) { if (match($0, "\"" k "\":[0-9]+")) return substr($0, RSTART + length(k) + 3, RLENGTH - length(k) - 3); return "" }
    { u = v("url_resolved"); if (u == "" || u ~ /\.m3u8/) next; c = v("codec"); if (c != "" && c !~ /^(MP3|AAC|AAC\+|OGG|OPUS|FLAC)$/) next
      gsub(/\|/, "/", u); nm = v("name"); gsub(/\|/, "/", nm); t = v("tags"); gsub(/,/, ", ", t); if (length(t) > 40) t = substr(t, 1, 40)
      info = v("country"); if (t != "") info = info (info != "" ? " \xc2\xb7 " : "") t; if (n("bitrate") > 0) info = info " \xc2\xb7 " n("bitrate") " kbit/s"
      print u "|" nm "|" info }' | head -30 | latin > "$D/found.new"
  mv "$D/found.new" "$D/found"
  status ok
}
utf8() {  # Windows-1252 (as Palm OS writes it) -> UTF-8
  LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i
    split("8364 129 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 141 381 143 144 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 157 382 376", w, " ") }
    function enc(u) { if (u < 128) return sprintf("%c", u); if (u < 2048) return sprintf("%c%c", 192 + int(u / 64), 128 + u % 64)
      return sprintf("%c%c%c", 224 + int(u / 4096), 128 + int(u / 64) % 64, 128 + u % 64) }
    { o = ""; for (i = 1; i <= length($0); i++) { c = ord[substr($0, i, 1)]; o = o enc(c >= 128 && c < 160 ? w[c - 127] + 0 : c) } print o }'
}

# ------------------------------------------------------------------ system sounds
sound() {  # sound NAME [EVENT]
  f=./sounds/$1.wav
  [ -f "$f" ] && [ -n "$GST" ] || return
  if [ -n "$2" ]; then
    grep -q "^$2 0" "$D/sounds" 2>/dev/null && return                        # turned off in System > Sounds
    if [ "$2" != alarm ] && [ -f "$D/quiet" ]; then                           # quiet hours: "on 22:00 07:00"
      read -r on a b < "$D/quiet"; h=$(date +%H%M); a=$(echo "$a" | tr -d :); b=$(echo "$b" | tr -d :)
      if [ "$on" = on ]; then if [ "$a" -gt "$b" ]; then [ "$h" -ge "$a" ] || [ "$h" -lt "$b" ] && return; else [ "$h" -ge "$a" ] && [ "$h" -lt "$b" ] && return; fi; fi
    fi
  fi
  [ -x "$CACHE/ffmpeg" ] || return   # fetched with the first song or station
  vf=$(awk -v v="$VOL" 'BEGIN { printf "%.2f", v / 100 }')
  ( "$CACHE/ffmpeg" -v error -nostdin -i "$f" -af "volume=$vf" -ac 2 -ar 44100 -f s16le pipe:1 | $GST -q $SINK ) >/dev/null 2>>./audio.log &
}

# ------------------------------------------------------------------ Bluetooth, through the Kindle's own stack (lipc com.lab126.btfd)
BTS=com.lab126.btfd
macs() { grep -o '[0-9A-Fa-f][0-9A-Fa-f]\(:[0-9A-Fa-f][0-9A-Fa-f]\)\{5\}'; }
btlist() {  # btlist PROP KIND: devices of a hash property as "KIND|mac|name"; the raw answer goes to the log once
  out=$(echo '{}' | lipc-hash-prop -n $BTS "$1" 2>&1 || lipc-hash-prop $BTS "$1" 2>&1)
  [ -f /tmp/audio-bt-$1.logged ] || { log "bt $1: $(printf %s "$out" | tr '\n' ' ' | head -c 600)"; touch /tmp/audio-bt-$1.logged; }
  printf '%s\n' "$out" | tr '{},' '\n\n\n' | awk -v k="$2" '
    /[0-9A-Fa-f][0-9A-Fa-f](:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])/ {
      match($0, /[0-9A-Fa-f][0-9A-Fa-f](:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])/); m = substr($0, RSTART, RLENGTH); if (!(m in seen)) { seen[m] = 1; order[++n] = m } }
    /[Nn]ame/ { s = $0; sub(/.*[Nn]ame[^=:]*[=:] *"?/, "", s); sub(/".*/, "", s); if (n) nm[order[n]] = s }
    END { for (i = 1; i <= n; i++) print k "|" order[i] "|" (nm[order[i]] != "" ? nm[order[i]] : order[i]) }'
}
btstate() {
  st=$(lipc-get-prop $BTS BTstate 2>/dev/null); dev=$(lipc-get-prop $BTS BTconnectedDevName 2>/dev/null)
  { echo "enabled $( [ "${st:-0}" != 0 ] && echo 1 || echo 0)"; echo "connected $dev"
    btlist ListPaired p; [ -f /tmp/audio-bt-scan ] && btlist ListDiscovered f
    [ -s /tmp/audio-bt-pin ] && echo "pairing $(cat /tmp/audio-bt-pin)"; } | latin > "$D/bt.new"
  mv "$D/bt.new" "$D/bt"
}
bt() {
  case $1 in
    on) lipc-set-prop $BTS BTflightMode 0 2>/dev/null; lipc-set-prop $BTS BTenable "1:1" 2>/dev/null || lipc-set-prop $BTS BTenable 1 2>/dev/null
        [ -x /usr/bin/ace_bt_cli ] && /usr/bin/ace_bt_cli enable >/dev/null 2>&1;;
    off) lipc-set-prop $BTS BTenable "0:1" 2>/dev/null || lipc-set-prop $BTS BTenable 0 2>/dev/null;;
    scan) touch /tmp/audio-bt-scan; lipc-set-prop -i $BTS triggerBTscan 1 2>>./audio.log; lipc-set-prop -i $BTS DiscoverA2DP 1 2>/dev/null;;
    pair) case $2 in *[!0-9A-Fa-f:]*|'') return;; esac
          # the number to compare comes as a btfd event: listen for a minute and keep the first 6 digits seen
          ( timeout 60 lipc-wait-event -m $BTS '*' 2>/dev/null | while read -r ev; do log "bt event: $ev"
              p=$(printf %s "$ev" | grep -o '[0-9]\{6\}' | head -n 1); [ -n "$p" ] && echo "$p" > /tmp/audio-bt-pin; done ) &
          lipc-set-prop $BTS Bond "$2" 2>>./audio.log;;
    confirm) lipc-set-prop -i $BTS PairUserConfirmation 1 2>>./audio.log; rm -f /tmp/audio-bt-pin;;
    cancel) lipc-set-prop -i $BTS PairUserConfirmation 0 2>/dev/null; rm -f /tmp/audio-bt-pin /tmp/audio-bt-scan;;
    connect) case $2 in *[!0-9A-Fa-f:]*|'') return;; esac; lipc-set-prop $BTS Connect "$2" 2>>./audio.log; rm -f /tmp/audio-bt-scan;;
    disconnect) case $2 in *[!0-9A-Fa-f:]*|'') return;; esac; lipc-set-prop $BTS Disconnect "$2" 2>>./audio.log;;
    forget) case $2 in *[!0-9A-Fa-f:]*|'') return;; esac; lipc-set-prop $BTS Unbond "$2" 2>>./audio.log;;
    done) rm -f /tmp/audio-bt-scan /tmp/audio-bt-pin;;
  esac
  btstate
}

# ------------------------------------------------------------------ the loop
[ -s "$D/stations" ] || printf 'https://st01.sslstream.dlf.de/dlf/01/128/mp3/stream.mp3|Deutschlandfunk|Germany \267 news, talk\nhttps://ice1.somafm.com/groovesalad-128-mp3|SomaFM Groove Salad|USA \267 ambient, downtempo\n' > "$D/stations"
rm -f "$D/saving" /tmp/audio-bt-scan /tmp/audio-bt-pin
status ok; now
sound startup startup
log "audio started (gst: ${GST:-none})"
tick=0
while :; do
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r verb a b; do
      case $verb in
        radio) printf 'radio|%s|%s|%s\n' "$a" "$b" "Radio" > "$D/.queue"; IDX=0; COUNT=1; start 0;;
        find) findradio "$a" "$b";;
        open) openlist "$a" "$b";;
        up) up;;
        play) case $a in *[!0-9]*|'') ;; *) playat "$a";; esac;;
        save) case $a in *[!0-9]*|'') ;; *) save "$a";; esac;;
        unsave) case $a in *[!0-9]*|'') ;; *) unsave "$a";; esac;;
        pause) [ "$STATE" = play ] && { kill -STOP -"$PID" 2>/dev/null; STATE=pause; PAUSED=$(date +%s); now; };;
        resume) if [ "$STATE" = pause ]; then
                  if [ "$SRC" = radio ]; then start 0; else kill -CONT -"$PID" 2>/dev/null; T0=$(( T0 + $(date +%s) - PAUSED )); STATE=play; now; fi
                elif [ "$STATE" = stop ] && [ -s "$D/.queue" ]; then start 0; fi;;
        toggle) if [ "$STATE" = play ]; then echo pause; else echo resume; fi >> "$D/request";;
        next) [ $((IDX + 1)) -lt "$COUNT" ] && { IDX=$((IDX + 1)); start 0; };;
        prev) if [ "$STATE" = play ] && [ $(( $(date +%s) - T0 )) -gt 5 ]; then start 0; elif [ "$IDX" -gt 0 ]; then IDX=$((IDX - 1)); start 0; fi;;
        stop) halt; STATE=stop; now;;
        volume) case $a in *[!0-9]*|'') ;; *) [ "$a" -le 100 ] && volume "$a";; esac;;
        sound) sound "$a" "$b";;
        bt) set -- $a $b; bt "$@";;
      esac
    done < "$D/request.run"
    rm -f "$D/request.run"
  fi
  if [ -f "$D/.relist" ]; then rm -f "$D/.relist"; where; if [ "$WSRC" = nc ]; then nclist "$WPATH"; elif [ "$WSRC" = local ]; then loclist "$WPATH"; fi; fi
  if [ "$STATE" = play ] && [ -n "$PID" ] && ! kill -0 "$PID" 2>/dev/null; then   # it ended
    PID=
    if [ "$SRC" = radio ]; then STATE=stop; status "error: the station stopped sending"; now
    elif [ $((IDX + 1)) -lt "$COUNT" ]; then IDX=$((IDX + 1)); start 0
    else STATE=stop; now; fi
  fi
  tick=$((tick + 1))
  if [ $((tick % 5)) = 0 ]; then
    [ "$STATE" = play ] && now
    [ -f "$D/active" ] && [ $((tick % 10)) = 0 ] && btstate
  fi
  sleep 1
done
