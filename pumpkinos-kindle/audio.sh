#!/bin/sh
# audio.sh: sound for Palm OS on the Kindle, over Bluetooth. Started by run.sh. The Kindle has no speaker: sound goes
# through the firmware's own audio path (GStreamer's mixersink, as for Audible and VoiceView) to the connected
# Bluetooth headphones or speaker. Files are decoded by a small static ffmpeg, fetched from the store on first use.
#
# The apps write lines to PALM/Audio/request:
#   radio <url> <name>         play an internet radio station (the name may have spaces)
#   clip <file> <name>         play Backspin's recorded song from /tmp (listen.sh)
#   episode <seconds> <url> <title>|<podcast>   play a podcast episode from <seconds> on (Listen); it pauses and
#                              resumes like a song, and ends without an error
#   find <words>               look for stations on radio-browser.info -> PALM/Audio/found (url|name|info)
#   open nc|local [<i>]        (songs are named by their tags: see "tags" below) list your Nextcloud music folders, or the offline copies, or open entry <i> of the list
#   up                         one folder up
#   play <i>                   play entry <i> of the list and the songs after it, or a playlist (.m3u)
#   playdir nc|local <i>        open folder <i> and play everything in it (the play button of a folder row)
#   playall                    play every song in this folder and the folders inside it
#   save <i> | unsave <i>      keep entry <i> (folder, song, playlist) offline in /mnt/us/palm/Music, or remove it
#   keep <url> <Folder/Name>   download a web address (http or https, certificate checked) into /mnt/us/palm/Music/Folder/Name.mp3, so
#                              it is in Offline like any song (the name: Windows-1252, folders with "/", may have spaces)
#   sync                       fetch what is new in what you keep offline (also done after each start)
#   pick [<i>] | use           choose a music folder: browse your Nextcloud Files, then use the folder shown
#   folders | rmfolder <i>     list your music folders, or stop using one
#   pause | resume | toggle | next | prev | stop | volume <0-100>
#   sound <name> [<event> [<percent>]]  a system sound (chime, beep, startup, click, pop); <event> is checked
#                              against Sounds, <percent> makes it quieter than the set volume (the alarm)
#   airplay scan | use <address> <port> <name> | off   send the sound to an AirPlay speaker without password and
#                              encryption (bin/raopsend; PALM/Audio/speakers: "address|port|name", airplay: the chosen)
#   bt on|off|scan|pair <mac>|confirm|connect <mac>|disconnect <mac>|forget <mac>|refresh
#   wifi on|off              the Wi-Fi radio (Home: tap the signal in the title bar)
# and read PALM/Audio/now ("key: value": state, title, artist, source, elapsed, duration, index, count, volume),
# list (the list shown: "#src nc|local", "#path ...", then "d|name|saved" or "f|name|saved" lines), found,
# bt ("enabled 0/1", "connected <name>", "p|mac|name" paired, "f|mac|name" found, "pairing <number>"), saving and
# status ("ok", "busy ...", "error ...", "setup"). Texts for Palm OS are in Windows-1252.
cd "$(dirname "$0")"
D=./vfs/app_card/PALM/Audio
MUSIC=${AUDIO_MUSIC:-/mnt/us/palm/Music}
CACHE=./audio
STORE=${SHELF_URL:-https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/store}
. ./syncconf.sh
NCCONF=$(acc_for files)   # the account used for files (Nextcloud or WebDAV); looked up again in ncload
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./audio.log; }
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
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

# programs from the store: always with the certificate check (tlsget.sh; without it plain curl, which checks too)
[ -r ./tlsget.sh ] && . ./tlsget.sh || { vget() { vget_u=$1; vget_o=$2; shift 2; curl -fsS "$@" -o "$vget_o" "$vget_u"; }; tls_bad() { case $1 in 35|51|58|59|60|77|83|90|91) return 0;; esac; return 1; }; }
fetch() { vget "$1" "$2" -m 600 --retry 2 2>>./audio.log; }
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi; }
tool() {  # tool NAME: a helper from the store (bin/NAME-armhf.gz, checked against bin/SHA256SUMS) into $CACHE
  [ -x "$CACHE/$1" ] && return 0
  status "busy getting $1 (once)"
  fetch "$STORE/bin/SHA256SUMS" "$CACHE/.sums" && fetch "$STORE/bin/$1-armhf.gz" "$CACHE/.$1.gz"; tool_r=$?
  if [ $tool_r != 0 ]; then rm -f "$CACHE/.sums" "$CACHE/.$1.gz"
    if tls_bad $tool_r; then status "error: certificate not verified, $1 not installed"; else status "error: couldn't download $1"; fi; return 1
  fi
  want=$(grep " $1-armhf.gz\$" "$CACHE/.sums" | cut -d' ' -f1)
  if [ -z "$want" ] || [ "$(sha "$CACHE/.$1.gz")" != "$want" ]; then log "$1: checksum differs"; status "error: $1 download was damaged"; rm -f "$CACHE/.$1.gz"; return 1; fi
  gunzip -c "$CACHE/.$1.gz" > "$CACHE/$1.new" && chmod 755 "$CACHE/$1.new" && mv "$CACHE/$1.new" "$CACHE/$1"
  rm -f "$CACHE/.$1.gz"
  status ok
}
GST=$(command -v gst-launch || command -v gst-launch-0.10)

# ------------------------------------------------------------------ where the sound goes
# All sound goes through here: over our own Bluetooth stack (./audio/btmusic, from tools/btmic) when it can,
# else over the Kindle's own. Ours takes the chip (Amazon's Bluetooth is stopped), plays what is written into a
# FIFO and stays for 30 minutes after the last sound (paused while silent), so nothing has to reconnect. It gives the chip back for
# pairing, for the headset microphone, when the speaker leaves and when Palm OS closes. The alarm's speakers
# (PALM/Alarm/speakers) are tried in order. A file PALM/Audio/amazon turns our stack off.
OWNFIFO=/tmp/audio-own.fifo
OWNGAIN=/tmp/audio-gain   # the volume, for btmusic
OWNLOG=/tmp/audio-own.log
BTCONF=/var/local/zbluetooth/bt_config.conf
LOCK=/tmp/btvoice.lock                 # one user of the chip: this, or btvoice.sh
OWNPID= OWNHELD= OWNFAIL=0 IDLE=0 SPID=
# kbt.sh's program (keyboard and sound at once) has the radio: sound goes into its pipe, and nothing is started
kbt_mode() { sh ./kbt.sh can 2>/dev/null; }
kbt_up() { [ -s /tmp/kbt.pid ] && kill -0 "$(cat /tmp/kbt.pid)" 2>/dev/null; }
own_up() { kbt_up || { [ -n "$OWNPID" ] && kill -0 $OWNPID 2>/dev/null; }; }
own_can() { ! kbt_mode && [ -x $CACHE/btmusic ] && [ -f $BTCONF ] && [ ! -e $D/amazon ] && [ $(( $(date +%s) - OWNFAIL )) -ge 120 ]; }
own_stop() {   # ask, and insist after 5 s: the chip has to go back
  [ -n "$OWNPID" ] || return 0
  kill $OWNPID 2>/dev/null
  ( sleep 5; kill -9 $OWNPID 2>/dev/null ) >/dev/null 2>&1 & og=$!
  wait $OWNPID 2>/dev/null; kill $og 2>/dev/null; OWNPID=
}
own_close() {
  if [ -n "$OWNHELD" ] && [ "$STATE" = pause ]; then halt; STATE=stop; now; fi   # a paused song can't outlive its pipe
  own_stop
  if [ -n "$OWNHELD" ]; then start_amazon; rm -rf $LOCK $OWNFIFO; OWNHELD=; log "Bluetooth back to the Kindle"; fi
}
start_amazon() { command start btmanagerd >/dev/null 2>&1; }
own_open() {
  own_up && return 0
  own_close
  own_can || return 1
  mkdir $LOCK 2>/dev/null || return 1
  echo $$ > $LOCK/pid; OWNHELD=1
  command stop acsbtfd >/dev/null 2>&1; command stop btmanagerd >/dev/null 2>&1; sleep 2
  rm -f $OWNFIFO; mkfifo $OWNFIFO
  for omac in $(cat vfs/app_card/PALM/Alarm/speakers 2>/dev/null || echo -); do
    [ "$omac" = - ] && omac=
    : > $OWNLOG
    BTMUSIC_KEYS=$D/request BTMUSIC_GAIN=$OWNGAIN $CACHE/btmusic $BTCONF $OWNFIFO "$omac" > $OWNLOG 2>&1 & OWNPID=$!   # its buttons come in as requests
    oi=0
    while [ $oi -lt 20 ] && own_up; do
      grep -q "audio up" $OWNLOG && { log "sound over our own Bluetooth"; return 0; }
      sleep 1; oi=$((oi + 1))
    done
    own_stop
  done
  log "no speaker answered our stack: using the Kindle's"
  OWNFAIL=$(date +%s); own_close
  return 1
}
# somebody listens on the screen page (System > Screen in browser, "Sound"): the sound goes there, at 44.1 kHz.
# Not the alarm: that one rings on the Kindle.
NOWEB= WEB=
web_up() { [ -z "$NOWEB" ] && [ -s /tmp/pumpkin-screen.listen ] && kill -0 "$(cat /tmp/pumpkin-screen.listen)" 2>/dev/null; }
# ------------------------------------------------------------------ AirPlay
# One sender stays for as long as a speaker is chosen and there is sound: it plays silence between songs, so the
# speaker is not switched back and forth. It asks the speaker's address to send packets back, so the firewall
# lets that one address in while it runs. Sounds of the system and the alarm stay on the Kindle.
AIRFIFO=/tmp/audio-air.fifo AIRPID= AIRIP= AIRIDLE=0
RAOP=./bin/raopsend
air_up() { [ -n "$AIRPID" ] && kill -0 $AIRPID 2>/dev/null; }
air_rule() {   # -I|-D address
  command -v iptables >/dev/null || return 0
  iptables $1 INPUT -i "${DEV_WIFI_IF:-wlan0}" -p udp -s "$2" -j ACCEPT 2>/dev/null
}
air_close() {
  [ -n "$AIRPID" ] && { kill $AIRPID 2>/dev/null; wait $AIRPID 2>/dev/null; exec 9>&-; }
  [ -n "$AIRIP" ] && air_rule -D "$AIRIP"
  AIRPID= AIRIP=; rm -f $AIRFIFO
}
air_want() { [ -z "$NOWEB" ] && [ -s "$D/airplay" ] && [ -x $RAOP ] && ! web_up; }
air_open() {
  air_want || return 1
  air_up && return 0
  air_close
  IFS='|' read -r aip aport aname < "$D/airplay"
  case $aip in ''|*[!0-9.]*) return 1;; esac
  case $aport in ''|*[!0-9]*) return 1;; esac
  AIRIP=$aip; air_rule -I "$aip"
  echo "$VOL" > $OWNGAIN
  mkfifo $AIRFIFO && exec 9<>$AIRFIFO || { air_close; return 1; }
  $RAOP -f $OWNGAIN "$aip" "$aport" <&9 2>>./audio.log 9>&- & AIRPID=$!
  sleep 1
  air_up || { status "error: the AirPlay speaker did not take the sound"; air_close; return 1; }
  log "sound over AirPlay"
}
airplay() {   # scan | use "<address> <port> <name>" | off
  case $1 in
    scan) [ -x $RAOP ] || { status "error: AirPlay is not installed"; return; }
          status "busy looking for speakers"
          air_look; status ok;;
    use)  aip=${2%% *}; arest=${2#* }; aport=${arest%% *}; aname=${arest#* }
          case $aip in ''|*[!0-9.]*) return;; esac
          case $aport in ''|*[!0-9]*) return;; esac
          air_close; printf '%s|%s|%s\n' "$aip" "$aport" "$aname" > "$D/airplay";;
    off)  air_close; rm -f "$D/airplay";;
  esac
  if [ "$STATE" = play ]; then if [ "$SRC" = radio ]; then start 0; else start $(( $(date +%s) - T0 )); fi; fi   # moves over
  now
}
air_look() {   # answers come from port 5353 to the port asked from
  command -v iptables >/dev/null && iptables -I INPUT -i "${DEV_WIFI_IF:-wlan0}" -p udp --sport 5353 -j ACCEPT 2>/dev/null
  $RAOP -l 2>>./audio.log | latin > "$D/speakers.tmp"; mv "$D/speakers.tmp" "$D/speakers"
  command -v iptables >/dev/null && iptables -D INPUT -i "${DEV_WIFI_IF:-wlan0}" -p udp --sport 5353 -j ACCEPT 2>/dev/null
}
sinkcmd() {   # the end of a pipe: 16-bit stereo at $AR
  if [ -n "$TOAIR" ] && air_up; then echo "cat > $AIRFIFO"; elif web_up; then echo "cat > /tmp/pumpkin-screen.audio"; elif kbt_up; then echo "cat > /tmp/kbt.audio"; elif own_up; then echo "cat > $OWNFIFO"; else printf '%s -q %s' "$GST" "$(printf %s "$SINK" | sed 's/audio\/x-raw-int[^ ]*/"&"/')"; fi
}
if [ -d $LOCK ] && ! kill -0 "$(cat $LOCK/pid 2>/dev/null)" 2>/dev/null; then pkill btmusic 2>/dev/null; [ -s /tmp/kbt.pid ] && kill "$(cat /tmp/kbt.pid)" 2>/dev/null; rm -f /tmp/kbt.pid; start_amazon; rm -rf $LOCK; fi
pkill raopsend 2>/dev/null
trap 'halt; own_close; air_close' EXIT   # the player runs on its own: without halt it outlives Palm OS
trap 'exit 1' INT TERM HUP
# the firmware's GStreamer has no wavparse or audioconvert: raw 16-bit stereo goes straight into mixersink, at 48 kHz (what it plays; 44.1 kHz came out too fast and high)
SINK="fdsrc fd=0 ! audio/x-raw-int,rate=48000,channels=2,width=16,depth=16,signed=true,endianness=1234 ! mixersink"

# ------------------------------------------------------------------ tags (ID3, Vorbis comments, MP4)
# $D/tags caches "path<TAB>title<TAB>artist<TAB>album<TAB>track" (UTF-8, path from the Files root); a line with
# empty tags means "looked, found none". Songs not kept offline are read from their first 256 KB on Nextcloud.
TAB=$(printf '\t')
probe() { "$CACHE/ffmpeg" -nostdin -hide_banner -i "$1" > "$2" 2>&1; }   # probe FILE OUT
probedur() { sed -n 's/.*Duration: \([0-9]*\):\([0-9]*\):\([0-9]*\).*/\1 \2 \3/p' "$1" | awk 'NR == 1 { print $1 * 3600 + $2 * 60 + $3 }'; }
probetags() {  # probetags OUT: "title<TAB>artist<TAB>album<TAB>track", the file's own tags first, then the stream's
  awk 'BEGIN { OFS = "\t" }
    /^ +[A-Za-z_]+ *: / { k = tolower($1); v = $0; sub(/^ *[^:]*: /, "", v); gsub(/\t/, " ", v); sub(/ +$/, "", v); if (!(k in m)) m[k] = v }
    END { a = m["artist"]; if (a == "") a = m["album_artist"]; t = m["track"]; sub(/\/.*/, "", t); print m["title"], a, m["album"], t }' "$1"
}
tagget() { awk -F'\t' -v p="$1" '$1 == p { print; exit }' "$D/tags" 2>/dev/null; }
tagput() {  # tagput PATH OUT [TITLE]: TITLE (UTF-8) replaces the title the file has
  tg=$(probetags "$2")
  [ -n "$3" ] && tg=$(printf '%s\n' "$tg" | awk -F'\t' -v OFS='\t' -v t="$3" '{ $1 = t; print }')
  n=0; while ! mkdir "$D/.taglock" 2>/dev/null; do n=$((n + 1)); [ $n -gt 20 ] && rmdir "$D/.taglock" 2>/dev/null; sleep 1; done
  { awk -F'\t' -v p="$1" '$1 != p' "$D/tags" 2>/dev/null; printf '%s\t%s\n' "$1" "$tg"; } > "$D/tags.new"; mv "$D/tags.new" "$D/tags"
  rmdir "$D/.taglock" 2>/dev/null
}
headprobe() {  # headprobe PATH OUT: the start of a Nextcloud song, probed (enough for ID3v2, Vorbis, most MP4)
  curl -sS -k -f -m 30 -r 0-262143 -K /tmp/audio-curl.cfg -o "$2.head" "$(davurl "$1")" 2>>./audio.log || { rm -f "$2.head"; return 1; }
  probe "$2.head" "$2"; rm -f "$2.head"
}
tagscan() {  # in the background: tags for the songs of the list you look at that aren't cached yet
  mkdir "$D/.scanning" 2>/dev/null || return
  where; here="$WSRC|$WPATH"; found=0
  [ -x "$CACHE/ffmpeg" ] && { [ "$WSRC" = nc ] || [ "$WSRC" = local ]; } && {
    [ "$WSRC" = nc ] && ncload
    grep '^f|' "$D/.names" | while IFS='|' read -r t nm; do
      [ "$(cat "$D/.where" 2>/dev/null)" = "$here" ] || break   # you moved on
      ref=${WPATH:+$WPATH/}$nm
      [ -n "$(tagget "$ref")" ] && continue
      if [ -f "$MUSIC/$ref" ]; then probe "$MUSIC/$ref" /tmp/audio-probe.t; elif [ "$WSRC" = nc ]; then headprobe "$ref" /tmp/audio-probe.t || continue; else continue; fi
      tagput "$ref" /tmp/audio-probe.t
      found=$((found + 1)); [ $((found % 8)) = 0 ] && touch "$D/.retag"
    done
  }
  rm -f /tmp/audio-probe.t; touch "$D/.retag"; rmdir "$D/.scanning"
}

# ------------------------------------------------------------------ playback
STATE=stop PID= T0=0 PAUSED=0 IDX=0 COUNT=0 TITLE= ARTIST= SRC= DUR=0 VOL=$(cat "$D/volume" 2>/dev/null || echo 60)
now() {
  el=0
  if [ "$STATE" = play ]; then el=$(( $(date +%s) - T0 )); elif [ "$STATE" = pause ]; then el=$(( PAUSED - T0 )); fi
  [ $el -lt 0 ] && el=0
  { echo "state: $STATE"; echo "title: $TITLE"; echo "artist: $ARTIST"; echo "source: $SRC"; echo "elapsed: $el"; echo "duration: $DUR"
    echo "index: $IDX"; echo "count: $COUNT"; echo "volume: $VOL"; isfav && echo "fav: 1"; if air_up; then echo "via: airplay"; elif own_up; then echo "via: own"; fi; } > "$D/now.tmp"
  mv "$D/now.tmp" "$D/now"
}
# favourites: $D/favorites holds queue lines (kind|ref|title|artist): songs and radio stations alike
favkey() { sed -n "$((IDX + 1))p" "$D/.queue" 2>/dev/null | awk -F'|' 'NF > 1 { print $1 "|" $2 "|" }'; }
isfav() { [ -s "$D/favorites" ] && K=$(favkey) && [ -n "$K" ] && K="$K" awk 'index($0, ENVIRON["K"]) == 1 { f = 1 } END { exit !f }' "$D/favorites"; }
fav() {  # the heart: the current song or station in or out
  K=$(favkey); [ -n "$K" ] || return
  if isfav; then K="$K" awk 'index($0, ENVIRON["K"]) != 1' "$D/favorites" > "$D/favorites.new"
  else { cat "$D/favorites" 2>/dev/null; sed -n "$((IDX + 1))p" "$D/.queue"; } > "$D/favorites.new"; fi
  mv "$D/favorites.new" "$D/favorites"; now
  where; [ "$WSRC" = fav ] && favlist
}
favlist() {
  { echo "#src fav"; echo "#path "
    awk -F'|' '{ a = $4; printf "f|%s%s|0\n", $3, (a == "" || a == "Radio" ? "" : " - " a) }' "$D/favorites" 2>/dev/null; } > "$D/list.new"
  mv "$D/list.new" "$D/list"; printf 'fav|\n' > "$D/.where"; status ok
}
unfav() { [ -s "$D/favorites" ] || return; sed "$(( $1 + 1 ))d" "$D/favorites" > "$D/favorites.new"; mv "$D/favorites.new" "$D/favorites"; favlist; now; }
queuelist() {  # "Up next": what plays and what follows it
  { echo "#src queue"; echo "#path "
    awk -F'|' -v from="$IDX" 'NR > from && NR <= from + 60 { a = $4; printf "f|%s%s|0\n", $3, (a == "" || a == "Radio" ? "" : " - " a) }' "$D/.queue" 2>/dev/null; } > "$D/list.new"
  mv "$D/list.new" "$D/list"; printf 'queue|\n' > "$D/.where"; status ok
}
halt() {  # stop what plays
  [ -n "$PID" ] && { kill -CONT -"$PID" 2>/dev/null; kill -TERM -"$PID" 2>/dev/null; kill -TERM "$PID" 2>/dev/null; }
  PID=; rm -f /tmp/audio-play.pid
}
ncload() {
  NC_URL= NC_USER= NC_PASS=
  NCCONF=$(acc_for files)
  [ -f "$NCCONF" ] && { . "$NCCONF"; sync_map; }
  NC_URL=${NC_URL%/}
  # a " or \ in the name or password is escaped for curl's config, as accounts.sh authfile does
  umask 077; printf 'user = "%s:%s"\n' "$(printf %s "$NC_USER" | sed 's/[\\"]/\\&/g')" "$(printf %s "$NC_PASS" | sed 's/[\\"]/\\&/g')" > /tmp/audio-curl.cfg; umask 022
}
start() {  # start <offset seconds>: the queue entry $IDX
  off=${1:-0}
  halt
  line=$(sed -n "$((IDX + 1))p" "$D/.queue")
  [ -n "$line" ] || { STATE=stop; now; return; }
  kind=${line%%|*}; rest=${line#*|}; ref=${rest%%|*}; rest=${rest#*|}; TITLE=${rest%%|*}; ARTIST=${rest#*|}
  [ -x "$CACHE/ffmpeg" ] || tool ffmpeg || { STATE=stop; now; return; }
  [ -n "$GST" ] || { status "error: this Kindle has no gst-launch"; STATE=stop; now; return; }
  ff="$CACHE/ffmpeg -v error -nostdin"; tone=
  # tone presets need the newer ffmpeg: fetched once one is chosen; without it the sound stays flat
  case $(cat "$D/eq" 2>/dev/null) in
    bass) tone="bass=g=7:f=110,volume=0.65";;
    treble) tone="treble=g=6:f=3500,volume=0.7";;
    voice) tone="highpass=f=150,equalizer=f=2500:t=q:w=1:g=5,volume=0.75";;
    custom\ *) tone=$(awk '{ b = $2 + 0; m = $3 + 0; t = $4 + 0; if (b < -6 || b > 6) b = 0; if (m < -6 || m > 6) m = 0; if (t < -6 || t > 6) t = 0
        f = ""; top = 0
        if (b) f = f sprintf(",bass=g=%d:f=110", b)
        if (m) f = f sprintf(",equalizer=f=1000:t=q:w=1:g=%d", m)
        if (t) f = f sprintf(",treble=g=%d:f=6000", t)
        if (b > top) top = b; if (m > top) top = m; if (t > top) top = t
        if (top) f = f sprintf(",volume=%.2f", 10 ^ (-top / 20))   # room for what was raised: no clipping
        print substr(f, 2) }' "$D/eq");;
  esac
  if [ -n "$tone" ]; then
    if [ -x "$CACHE/ffmpeg2" ] || tool ffmpeg2; then ff="$CACHE/ffmpeg2 -v error -nostdin"; tone=,$tone; else tone=; fi
  fi
  web_up || air_open || own_open
  if web_up; then AR=44100; vf=$(gain); elif air_up; then AR=44100; vf=1.00; echo "$VOL" > $OWNGAIN; elif own_up; then AR=44100; vf=1.00; echo "$VOL" > $OWNGAIN; else AR=48000; vf=$(gain); fi   # ours sets the volume itself
  dec="-af volume=$vf$tone -ac 2 -ar $AR -f s16le pipe:1"
  DUR=0 later=
  case $kind in
    radio|pod)   # the address comes from a feed or a directory: a web address only
      case $ref in http://?*|https://?*) ;; *) log "play refused: not a web address"; status "error: not a web address"; STATE=stop; now; return;; esac
      web="curl -sSL -k --proto =http,https --proto-redir =http,https --connect-timeout 15 --url $(q "$ref")"
      if [ $kind = radio ]; then SRC=radio; src="$web | $ff -i pipe:0 $dec"; else SRC=podcast; src="$web | $ff -ss $off -i pipe:0 $dec"; fi;;
    clip)   # only the file listen.sh records for Backspin
      case $ref in */backspin-clip.mp3) ;; *) STATE=stop; now; return;; esac
      [ "$ref" = "${TMPDIR:-/tmp}/backspin-clip.mp3" ] && [ -s "$ref" ] || { STATE=stop; now; return; }
      SRC=clip; src="$ff -ss $off -i $(q "$ref") $dec";;
    local) SRC=offline; f="$MUSIC/$ref"
           probe "$f" /tmp/audio-probe; DUR=$(probedur /tmp/audio-probe); [ -n "$(tagget "$ref")" ] || tagput "$ref" /tmp/audio-probe
           src="$ff -ss $off -i $(q "$f") $dec";;
    nc) SRC=nextcloud; ncload
        if [ -f "$MUSIC/$ref" ]; then src="$ff -ss $off -i $(q "$MUSIC/$ref") $dec"; SRC=offline
             probe "$MUSIC/$ref" /tmp/audio-probe; DUR=$(probedur /tmp/audio-probe); [ -n "$(tagget "$ref")" ] || tagput "$ref" /tmp/audio-probe
        else src="curl -sS -k -K /tmp/audio-curl.cfg $(q "$(davurl "$ref")") | $ff -ss $off -i pipe:0 $dec"
             [ -n "$(tagget "$ref")" ] || later=$ref; fi;;   # its tags are read once it plays
  esac
  DUR=${DUR:-0}
  [ "$kind" = radio ] || [ "$kind" = pod ] || [ "$kind" = clip ] || songtags "$ref"
  printf '%s | %s\n' "$src" "$(TOAIR=1; sinkcmd)" > /tmp/audio-pipe.sh
  setsid sh /tmp/audio-pipe.sh >/dev/null 2>>/tmp/audio-gst.log &
  PID=$!; echo "$PID" > /tmp/audio-play.pid   # it has its own process group: run.sh stops it if this script can't
  STATE=play; T0=$(( $(date +%s) - off ))
  log "play $kind $(printf %s "$TITLE" | head -c 60)"
  now
  case $(cat "$D/.where" 2>/dev/null) in queue*) queuelist;; esac   # it is on the screen: move it on
  if [ -n "$later" ]; then   # the sound is on its way: now the start of the file, for its title and artist
    ( headprobe "$later" /tmp/audio-probe.n && { tagput "$later" /tmp/audio-probe.n; printf '%s\n' "$later" > "$D/.tagged"; }; rm -f /tmp/audio-probe.n ) &
  fi
}
songtags() {  # songtags PATH: the song's own title and artist, when it has them
  tg=$(tagget "$1")
  tt=$(printf %s "$tg" | cut -f2); ta=$(printf %s "$tg" | cut -f3); tal=$(printf %s "$tg" | cut -f4)   # (read would merge empty fields)
  [ -n "$tt" ] && TITLE=$(printf %s "$tt" | latin)
  if [ -n "$ta" ]; then ARTIST=$(printf %s "$ta" | latin); elif [ -n "$tal" ]; then ARTIST=$(printf %s "$tal" | latin); fi
}
# the volume is scaled in the decoder: the Kindle's own (audiomgrd speakerVolume) doesn't change what some Bluetooth
# headphones play, so it stays at full. A change restarts the song where it was (radio: rejoins the stream).
HWVOL=0; lipc-set-prop com.lab126.audiomgrd speakerVolume 100 2>/dev/null
gain() { if [ $HWVOL = 1 ]; then echo 1.00; else awk -v v="$VOL" 'BEGIN { printf "%.2f", v / 100 }'; fi; }
volume() { VOL=$1; echo "$VOL" > "$D/volume"
  if { air_up || own_up; } && ! web_up; then echo "$VOL" > $OWNGAIN   # the sender reads it: no gap
  elif [ $HWVOL = 1 ]; then lipc-set-prop com.lab126.audiomgrd speakerVolume "$VOL" 2>>./audio.log
  elif [ "$STATE" = play ] && [ "$SRC" != radio ]; then start $(( $(date +%s) - T0 )); elif [ "$STATE" = play ]; then start 0; fi; now; }

# ------------------------------------------------------------------ lists: Nextcloud music and the offline copies
# Paths are relative to your Nextcloud Files (and to $MUSIC for the copies): "Music/Bon Iver/01 Perth.mp3".
# $D/folders lists the music folders you chose (default: Music). $D/list is what the app shows; $D/.names holds
# the same entries in UTF-8 ("d|name" folder, "f|name" song, "p|name" playlist .m3u), $D/.where the place:
# "nc|path", "local|path", "pick|path" (choosing a folder) or "folders|".
isaudio() { case $(printf %s "$1" | tr 'A-Z' 'a-z') in *.mp3|*.m4a|*.m4b|*.aac|*.ogg|*.oga|*.opus|*.flac|*.wav) return 0;; esac; return 1; }
isplaylist() { case $(printf %s "$1" | tr 'A-Z' 'a-z') in *.m3u|*.m3u8) return 0;; esac; return 1; }
folders() { if [ -s "$D/folders" ]; then grep -v '^$' "$D/folders"; else echo Music; fi; }
tagnames() {  # "t|name|saved|path" -> "t|name|saved", a song named by its tags; the artist only when the list mixes artists
  awk -v tf="$D/tags" 'BEGIN { while ((getline l < tf) > 0) { split(l, a, "\t"); if (a[2] != "") { ti[a[1]] = a[2]; ar[a[1]] = a[3] } }; FS = "|"; OFS = "|" }
    { t[NR] = $1; n[NR] = $2; s[NR] = $3; p[NR] = $4; if ($1 == "f" && ($4 in ti) && ar[$4] != "" && !(ar[$4] in seen)) { seen[ar[$4]] = 1; arts++ } }
    END { for (i = 1; i <= NR; i++) { m = n[i]
            if (t[i] == "f" && (p[i] in ti)) { m = ti[p[i]]; if (arts > 1 && ar[p[i]] != "") m = m " - " ar[p[i]] }
            print t[i], m, s[i] } }'
}
show() {  # show SRC PATH: write list/.names from "t|name" lines on stdin
  src=$1; path=$2
  if [ "$src" = folders ] || { [ "$src" = nc ] && [ -z "$path" ]; }; then cat > "$D/.names.new"; else sort -t'|' -k1,1 -k2,2 > "$D/.names.new"; fi
  { echo "#src $src"; printf '#path %s\n' "$path" | latin
    while IFS='|' read -r t n; do
      p=${path:+$path/}$n; s=0
      if [ "$src" != pick ] && [ "$src" != folders ] && [ -e "$MUSIC/$p" ]; then s=1; fi
      printf '%s|%s|%s|%s\n' "$t" "$n" "$s" "$p"
    done < "$D/.names.new" | tagnames | latin; } > "$D/list.new"
  mv "$D/.names.new" "$D/.names"; mv "$D/list.new" "$D/list"
  printf '%s|%s\n' "$src" "$path" > "$D/.where"
  free=$(df -k /mnt/us 2>/dev/null | awk 'NR == 2 { printf "%d", $4 / 1024 }'); used=$(du -sk "$MUSIC" 2>/dev/null | awk '{ printf "%d", $1 / 1024 }')
  kept=$(grep -c . "$D/kept" 2>/dev/null)
  echo "${used:-0} ${free:-0} ${kept:-0}" > "$D/space"
}
davurl() { printf '%s/remote.php/dav/files/%s/%s' "$NC_URL" "$NC_USER" "$(printf %s "$1" | urlenc)"; }
ncls() {  # ncls PATH [dirs]: the entries of a Nextcloud folder (1 when it isn't there)
  dav=/tmp/audio-dav.$(printf %s "$1|$2" | cksum | tr ' ' -)   # its own file: a folder may be refreshed behind another
  curl -sS -k -m 60 -K /tmp/audio-curl.cfg -X PROPFIND -H 'Depth: 1' -H 'Content-Type: text/xml' \
    --data '<?xml version="1.0"?><d:propfind xmlns:d="DAV:"><d:prop><d:resourcetype/></d:prop></d:propfind>' "$(davurl "$1" | sed 's#/*$##')/" > $dav 2>>./audio.log
  grep -q 'multistatus' $dav || { rm -f $dav; return 1; }
  # one pass of awk over the whole answer: a program started per entry made a large folder take many seconds
  tr -d '\r\n' < $dav | sed 's/<[a-zA-Z]*:response>/\n/g' | SELF="/remote.php/dav/files/$NC_USER/$1" DIRS="$2" LC_ALL=C awk '
    BEGIN { for (i = 0; i < 256; i++) { c = sprintf("%c", i); hex[sprintf("%02X", i)] = c; hex[sprintf("%02x", i)] = c }
            self = ENVIRON["SELF"]; sub(/\/*$/, "", self) }
    NR == 1 { next }
    { if (!match($0, /<[a-zA-Z]*:href>[^<]*/)) next
      s = substr($0, RSTART, RLENGTH); sub(/^<[a-zA-Z]*:href>/, "", s)
      h = ""; while ((p = index(s, "%")) > 0) { x = substr(s, p + 1, 2); h = h substr(s, 1, p - 1) ((x in hex) ? hex[x] : "%" x); s = substr(s, p + 3) }
      h = h s; sub(/\/*$/, "", h)
      if (length(h) >= length(self) && substr(h, length(h) - length(self) + 1) == self) next   # the folder itself
      n = h; sub(/.*\//, "", n); if (n == "" || substr(n, 1, 1) == ".") next
      l = tolower(n)
      if (index($0, "collection")) print "d|" n
      else if (ENVIRON["DIRS"] == "dirs") next
      else if (l ~ /\.(mp3|m4a|m4b|aac|ogg|oga|opus|flac|wav)$/) print "f|" n
      else if (l ~ /\.(m3u|m3u8)$/) print "p|" n }'
  rm -f $dav
}
# The index: what a folder held when it was last looked at, in $D/index. It is shown at once; Nextcloud is asked
# again behind it, and the list on the screen is redone only when something changed.
idxfile() { echo "$D/index/$(printf %s "$NC_URL|$NC_USER|$1" | cksum | tr ' ' -)"; }
ncindex() {  # ncindex PATH: ask Nextcloud and keep the answer; 0: kept and changed, 1: no such folder, 2: as before
  f=$(idxfile "$1"); mkdir -p "$D/index"
  ncls "$1" > "$f.new" || { rm -f "$f.new"; return 1; }
  cmp -s "$f.new" "$f" && { rm -f "$f.new"; return 2; }
  mv "$f.new" "$f"
}
ncfolder() {  # ncfolder PATH: its entries, from the index when it has them
  f=$(idxfile "$1"); [ -f "$f" ] || ncindex "$1"
  [ -f "$f" ] && cat "$f"
}
ncready() { ncload; [ -n "$NC_URL" ] || { status "setup: Nextcloud isn't set up (get the Nextcloud app in App Shelf)"; return 1; }; }
nclist() {  # nclist PATH: a Nextcloud folder; "" = your music folders
  ncready || return 1
  if [ -z "$1" ]; then
    if [ "$(folders | wc -l)" = 1 ]; then nclist "$(folders)"; return; fi
    folders | sed 's/^/d|/' | show nc ""; status ok; return
  fi
  f=$(idxfile "$1")
  if [ -f "$f" ]; then
    show nc "$1" < "$f"; status ok
    ( ncindex "$1" && [ "$(cat "$D/.where" 2>/dev/null)" = "nc|$1" ] && touch "$D/.relist" ) &   # changed: redo the list
    return 0
  fi
  status "busy loading"
  ncindex "$1"; [ -f "$f" ] || { status "error: no folder \"$1\" in Nextcloud"; return 1; }
  show nc "$1" < "$f"
  status ok
}
picklist() {  # picklist PATH: folders only, to choose a music folder
  ncready || return 1
  status "busy loading"
  ncls "$1" dirs > /tmp/audio-ls || { status "error: couldn't read \"$1\""; return 1; }
  show pick "$1" < /tmp/audio-ls
  status ok
}
loclist() {  # loclist PATH
  mkdir -p "$MUSIC"
  ( cd "$MUSIC/$1" 2>/dev/null && for n in *; do [ -e "$n" ] || continue
      if [ -d "$n" ]; then printf 'd|%s\n' "$n"; elif isaudio "$n"; then printf 'f|%s\n' "$n"; elif isplaylist "$n"; then printf 'p|%s\n' "$n"; fi; done ) | show local "$1"
  status ok
}
showfolders() { folders | sed 's/^/d|/' | show folders ""; status ok; }
entry() { sed -n "$(( $1 + 1 ))p" "$D/.names"; }   # entry I: "t|name" in UTF-8
where() { W=$(cat "$D/.where" 2>/dev/null); WSRC=${W%%|*}; WPATH=${W#*|}; }
relist() { case $WSRC in nc) nclist "$1" && { tagscan & } ;; local) loclist "$1"; tagscan & ;; pick) picklist "$1";; folders) showfolders;; esac; }
openlist() {  # openlist SRC [I]
  where
  if [ -z "$2" ]; then WSRC=$1; relist ""; return; fi
  e=$(entry "$2"); [ "${e%%|*}" = d ] || return
  WSRC=$1; relist "${WPATH:+$WPATH/}${e#*|}"
}
up() {
  where; [ -z "$WPATH" ] && return
  if [ "$WSRC" = nc ] && folders | grep -qxF "$WPATH"; then p=; else p=$(dirname "/$WPATH" | sed 's#^/##; s#^\.$##'); fi
  relist "$p"
}
addfolder() { where; [ "$WSRC" = pick ] && [ -n "$WPATH" ] || return
  { folders; printf '%s\n' "$WPATH"; } | grep -v '^$' | awk '!seen[$0]++' > "$D/folders.new"; mv "$D/folders.new" "$D/folders"; showfolders; }
rmfolder() { e=$(entry "$1"); [ -n "$e" ] || return; folders | grep -vxF "${e#*|}" > "$D/folders.new"; mv "$D/folders.new" "$D/folders"; showfolders; }

# playlists (.m3u, .m3u8): one path a line, relative to the playlist's folder; "#" lines and web addresses are skipped
plpaths() {  # plpaths PLAYLIST-PATH M3U-FILE: the songs as paths from the Files root
  dir=$(dirname "/$1" | sed 's#^/##; s#^\.$##')
  tr -d '\r' < "$2" | grep -v '^#' | grep -v '^$' | grep -v '^[a-z]*://' | while read -r l; do
    case $l in /*) printf '%s\n' "${l#/}";; *) printf '%s\n' "${dir:+$dir/}$l";; esac
  done | awk -F/ '{ n = 0; for (i = 1; i <= NF; i++) { if ($i == "..") { if (n) n--; } else if ($i != "." && $i != "") p[++n] = $i }
    o = ""; for (i = 1; i <= n; i++) o = o (i > 1 ? "/" : "") p[i]; if (o != "") print o }'
}
getm3u() {  # getm3u SRC PATH: the playlist into /tmp/audio-pl.m3u
  if [ -f "$MUSIC/$2" ]; then cp "$MUSIC/$2" /tmp/audio-pl.m3u
  elif [ "$1" = nc ]; then ncload; curl -sS -k -f -m 60 -K /tmp/audio-curl.cfg -o /tmp/audio-pl.m3u "$(davurl "$2")" 2>>./audio.log || return 1
  else return 1; fi
}
playat() {  # play I: entry I and the songs after it in this folder; a playlist: its songs
  where
  if [ "$WSRC" = queue ]; then   # jump ahead in it
    [ $((IDX + $1)) -lt "$COUNT" ] && { IDX=$((IDX + $1)); start 0; }; return
  fi
  IDX=0
  if [ "$WSRC" = fav ]; then   # all favourites, from this one on
    cp "$D/favorites" "$D/.queue"; IDX=$1; COUNT=$(grep -c . "$D/.queue"); [ "$IDX" -lt "$COUNT" ] && start 0; return
  fi
  : > "$D/.queue"
  e=$(entry "$1")
  if [ "${e%%|*}" = p ]; then
    pl=${WPATH:+$WPATH/}${e#*|}
    getm3u "$WSRC" "$pl" || { status "error: couldn't read the playlist"; return; }
    plname=$(printf %s "${e#*|}" | sed 's/\.[^.]*$//' | latin)
    plpaths "$pl" /tmp/audio-pl.m3u | while read -r f; do
      tt=$(printf %s "${f##*/}" | sed 's/\.[^.]*$//' | latin)
      printf '%s|%s|%s|%s\n' "$WSRC" "$f" "$tt" "$plname"
    done > "$D/.queue"
  else
    i=0
    while IFS='|' read -r t n; do
      if [ "$t" = f ] && [ $i -ge "$1" ]; then
        tt=$(printf %s "$n" | sed 's/\.[^.]*$//' | latin); al=$(printf %s "${WPATH##*/}" | latin)
        printf '%s|%s|%s|%s\n' "$WSRC" "${WPATH:+$WPATH/}$n" "$tt" "$al" >> "$D/.queue"
      fi
      i=$((i + 1))
    done < "$D/.names"
  fi
  COUNT=$(grep -c . "$D/.queue"); [ "$COUNT" -gt 0 ] && start 0
}

allqueue() {  # the queue from /tmp/audio-all (the songs found so far, at most 1000)
  head -n 1000 /tmp/audio-all | while read -r f; do
    tt=$(printf %s "${f##*/}" | sed 's/\.[^.]*$//' | latin); al=$(dirname "/$f" | sed 's#.*/##' | latin)
    printf '%s|%s|%s|%s\n' "$WSRC" "$f" "$tt" "$al"
  done > "$D/.queue.new" && mv "$D/.queue.new" "$D/.queue"
}
playall() {  # Play all: every song in this folder and the folders inside it, folder by folder (at most 1000)
  where
  [ "$WSRC" = nc ] || [ "$WSRC" = local ] || return
  : > "$D/.queue"; started=
  if [ "$WSRC" = local ]; then
    ( cd "$MUSIC" 2>/dev/null && find "./${WPATH:-.}" -type f 2>/dev/null ) | sed 's#^\./##; s#^\./##' | sort | while read -r f; do
      isaudio "$f" && printf '%s\n' "$f"; done | head -n 1000 > /tmp/audio-all
  else
    ncready || return
    if [ -n "$WPATH" ]; then printf '%s\n' "$WPATH" > /tmp/audio-dirs; else folders > /tmp/audio-dirs; fi
    : > /tmp/audio-all; n=0
    while [ -s /tmp/audio-dirs ] && [ $n -lt 200 ]; do   # breadth first, each folder's songs in name order
      dir=$(head -n 1 /tmp/audio-dirs); sed -i '1d' /tmp/audio-dirs; n=$((n + 1))
      status "busy collecting songs: $(grep -c . /tmp/audio-all) ($(printf %s "${dir##*/}" | latin))"
      ncfolder "$dir" > /tmp/audio-ls2 || continue
      sort -t'|' -k2 /tmp/audio-ls2 | while IFS='|' read -r t nm; do
        case $t in f) printf '%s\n' "$dir/$nm" >> /tmp/audio-all;; d) printf '%s\n' "$dir/$nm" >> /tmp/audio-dirs;; esac
      done
      if [ -z "$started" ] && [ -s /tmp/audio-all ]; then   # the first folder with songs: play now, go on looking while it plays
        started=1; allqueue; IDX=0; COUNT=$(grep -c . "$D/.queue"); start 0
      fi
      [ "$(grep -c . /tmp/audio-all)" -ge 1000 ] && break
    done
    rm -f /tmp/audio-dirs /tmp/audio-ls2
  fi
  allqueue
  rm -f /tmp/audio-all
  COUNT=$(grep -c . "$D/.queue")
  if [ -n "$started" ]; then status ok   # it has been playing since the first folder with songs
  elif [ "$COUNT" -gt 0 ]; then IDX=0; status ok; start 0; else status "error: no songs in here"; fi
}

# ------------------------------------------------------------------ the party jukebox
# Guests queue songs from their phones (games/juke.h). While $D/party exists: $D/.catalog has "src|path" per song
# (the line number is its id), $D/catalog "id<TAB>title<TAB>artist" for the guests, who send back only the id.
catalog() {  # every song kept on the Kindle and in the music folders (at most 1500, 200 folders)
  ncload
  : > /tmp/audio-cat
  ( cd "$MUSIC" 2>/dev/null && find . -type f 2>/dev/null ) | sed 's#^\./##' | grep -iE '\.(mp3|m4a|m4b|aac|ogg|oga|opus|flac|wav)$' | grep -v '|' | sort | sed 's#^#local|#' >> /tmp/audio-cat
  if [ -n "$NC_URL" ]; then
    folders > /tmp/audio-cdirs; n=0
    while [ -s /tmp/audio-cdirs ] && [ $n -lt 200 ] && [ -f "$D/party" ]; do
      dir=$(head -n 1 /tmp/audio-cdirs); sed -i '1d' /tmp/audio-cdirs; n=$((n + 1))
      ncfolder "$dir" > /tmp/audio-cls || continue
      while IFS='|' read -r t nm; do
        case $t$nm in *'|'*) ;; f*) printf 'nc|%s\n' "$dir/$nm" >> /tmp/audio-cat;; d*) printf '%s\n' "$dir/$nm" >> /tmp/audio-cdirs;; esac
      done < /tmp/audio-cls
      case $n in 1|*0) catwrite;; esac   # guests need not wait for the last folder
    done
    rm -f /tmp/audio-cdirs /tmp/audio-cls
  fi
  catwrite
  rm -f /tmp/audio-cat
}
catwrite() {  # ids only ever grow while the list is collected: new songs go to the end
  awk -F'|' '!seen[$2]++' /tmp/audio-cat | head -n 1500 > "$D/.catalog.new"
  awk -v tf="$D/tags" 'BEGIN { while ((getline l < tf) > 0) { split(l, a, "\t"); ti[a[1]] = a[2]; ar[a[1]] = a[3] } }
    { p = substr($0, index($0, "|") + 1); t = ti[p]; by = ar[p]
      if (t == "") { t = p; sub(/.*\//, "", t); sub(/\.[^.]*$/, "", t) }
      if (by == "") { by = p; if (sub(/\/[^\/]*$/, "", by)) sub(/.*\//, "", by); else by = "" }
      gsub(/[|\t\r]/, " ", t); gsub(/[|\t\r]/, " ", by); printf "%d\t%s\t%s\n", NR, t, by }' "$D/.catalog.new" > "$D/catalog.new"
  mv "$D/.catalog.new" "$D/.catalog"; mv "$D/catalog.new" "$D/catalog"
}
party() {  # party on|off
  G=./vfs/app_card/PALM/Games
  case $1 in
    on) [ "$(head -n 1 "$G/state" 2>/dev/null)" = on ] || { mkdir -p "$G"; echo on > "$G/request"; touch "$D/.partytable"; }
        [ -f "$D/party" ] && return   # the page was opened again: the guests' songs stay
        touch "$D/party"
        # what was still to come makes way for the guests; the song in play goes on
        if [ "$STATE" = stop ]; then : > "$D/.queue"; IDX=0; else head -n $((IDX + 1)) "$D/.queue" > "$D/.queue.new"; mv "$D/.queue.new" "$D/.queue"; fi
        COUNT=$(grep -c . "$D/.queue"); now
        ( catalog ) & ;;
    off) rm -f "$D/party" "$D/catalog" "$D/.catalog"
         [ -f "$D/.partytable" ] && { rm -f "$D/.partytable"; echo off > "$G/request"; } ;;
  esac
}
enqueue() {  # enqueue ID: a guest's song, after what is waiting; it starts at once when nothing (or a stream) plays
  [ -f "$D/party" ] || return
  l=$(sed -n "${1}p" "$D/.catalog" 2>/dev/null); [ -n "$l" ] || return
  meta=$(awk -F'\t' -v i="$1" '$1 == i { print $2 "|" $3; exit }' "$D/catalog" | latin)
  printf '%s|%s\n' "$l" "$meta" >> "$D/.queue"; COUNT=$(grep -c . "$D/.queue")
  case $STATE:$SRC in
    stop:*|*:radio|*:podcast|*:clip) IDX=$((COUNT - 1)); start 0;;
    *) now; case $(cat "$D/.where" 2>/dev/null) in queue*) queuelist;; esac;;
  esac
}

# keeping music offline: $D/kept lists what you kept ("path/" a folder, "path" a song or a playlist); Sync
# fetches what is new in them (a song added to a kept playlist or folder) and runs after each start too
saver() {  # in the background: download what $D/.keepqueue and $D/.savequeue list, one at a time
  while [ -s "$D/.keepqueue" ] || [ -s "$D/.savequeue" ]; do
    if [ -s "$D/.keepqueue" ]; then keepnext; continue; fi
    ncload
    p=$(head -n 1 "$D/.savequeue"); sed -i '1d' "$D/.savequeue"
    : > /tmp/audio-files
    if printf %s "$p" | grep -q '/$'; then   # a folder: its songs and playlists
      p=${p%/}
      ncls "$p" | while IFS='|' read -r t n; do [ "$t" != d ] && printf '%s\n' "$p/$n"; done >> /tmp/audio-files
    else printf '%s\n' "$p" >> /tmp/audio-files; fi
    grep -i '\.m3u8*$' /tmp/audio-files > /tmp/audio-pls
    while read -r pl; do   # a playlist: fetched again each time, then its songs
      mkdir -p "$(dirname "$MUSIC/$pl")"
      curl -sS -k -f -m 120 -K /tmp/audio-curl.cfg -o "$MUSIC/$pl" "$(davurl "$pl")" 2>>./audio.log && plpaths "$pl" "$MUSIC/$pl" >> /tmp/audio-files
    done < /tmp/audio-pls
    grep -v -i '\.m3u8*$' /tmp/audio-files | awk '!seen[$0]++' > /tmp/audio-files.u
    tot=$(grep -c . /tmp/audio-files.u); k=0
    while read -r f; do
      [ -n "$f" ] || continue
      k=$((k + 1)); printf '%s %d/%d\n' "$(printf %s "${p##*/}" | sed 's/\.[^.]*$//' | latin)" $k "$tot" > "$D/saving"
      [ -f "$MUSIC/$f" ] && continue
      mkdir -p "$(dirname "$MUSIC/$f")"
      curl -sS -k -f -m 1800 -K /tmp/audio-curl.cfg -o "$MUSIC/$f.part" "$(davurl "$f")" 2>>./audio.log \
        && mv "$MUSIC/$f.part" "$MUSIC/$f" && { probe "$MUSIC/$f" /tmp/audio-probe.s; tagput "$f" /tmp/audio-probe.s; } \
        || { rm -f "${MUSIC:?}/${f:?}.part"; log "save failed: $f"; }
    done < /tmp/audio-files.u
  done
  rm -f "$D/saving"
  touch "$D/.relist"   # the loop shows the saved marks
}
savekick() { if [ ! -f "$D/saving" ]; then echo "starting" > "$D/saving"; saver & fi; }
savequeue() { printf '%s\n' "$1" >> "$D/.savequeue"; savekick; }
save() {
  where; e=$(entry "$1"); [ -n "$e" ] && [ "$WSRC" = nc ] || return
  p=${WPATH:+$WPATH/}${e#*|}; [ "${e%%|*}" = d ] && p="$p/"
  grep -qxF "$p" "$D/kept" 2>/dev/null || printf '%s\n' "$p" >> "$D/kept"
  savequeue "$p"
}
sync() { [ -s "$D/kept" ] || return; ncready || return; while read -r p; do savequeue "$p"; done < "$D/kept"; }
unsave() {
  where; e=$(entry "$1"); [ -n "$e" ] || return
  p=${WPATH:+$WPATH/}${e#*|}
  [ -n "${e#*|}" ] || return
  if [ "${e%%|*}" = p ] && [ -f "$MUSIC/$p" ]; then   # its songs, unless something else you keep has them too
    : > /tmp/audio-keep
    grep -vxF "$p" "$D/kept" 2>/dev/null | grep -i '\.m3u8*$' | while read -r o; do [ -f "$MUSIC/$o" ] && plpaths "$o" "$MUSIC/$o"; done >> /tmp/audio-keep
    plpaths "$p" "$MUSIC/$p" | while read -r f; do
      [ -n "$f" ] || continue
      grep -qxF "$f" /tmp/audio-keep && continue
      grep '/$' "$D/kept" 2>/dev/null | while read -r k; do case $f in "$k"*) echo kept;; esac; done | grep -q kept && continue
      rm -f "${MUSIC:?}/${f:?}"
    done
  fi
  rm -rf "${MUSIC:?}/${p:?}"
  d=$p; while :; do case $d in */*) d=${d%/*};; *) break;; esac; rmdir "$MUSIC/$d" 2>/dev/null || break; done   # folders it leaves empty
  if [ -f "$D/kept" ]; then grep -vxF "$p" "$D/kept" | grep -vxF "$p/" > "$D/kept.new"; mv "$D/kept.new" "$D/kept"; fi
  while [ -n "$WPATH" ] && [ ! -d "$MUSIC/$WPATH" ] && [ "$WSRC" = local ]; do WPATH=$(dirname "/$WPATH" | sed 's#^/##; s#^\.$##'); done   # the folder went with it
  relist "$WPATH"
}

# keeping a web address offline ("keep <url> <Folder/Name>"): the file goes to $MUSIC/Folder/Name.mp3, so Offline lists and plays it
# like any song, and Remove there deletes it. It is not in $D/kept: Sync has nothing to fetch for it.
# A refused or failed keep leaves a line in $D/keepfail ("download failed", "not enough room", "no name" ...) until the next one starts.
# Always the certificate check (vget). The address may carry a token: it is not logged and curl's messages are dropped.
KEEPRESERVE=51200   # KB that stay free: a keep stops before the Kindle is full
keepfree() { if [ -n "$AUDIO_FREE_KB" ]; then echo "$AUDIO_FREE_KB"; else df -k "$MUSIC" 2>/dev/null | awk 'NR == 2 { print $4 }'; fi; }
keepname() {  # keepname NAME URL: the path under $MUSIC (UTF-8), empty when nothing is left of the name
  n=$(printf '%s\n' "$1" | LC_ALL=C tr -d '\000-\037\177\201\215\217\220\235' | LC_ALL=C sed 's/[\\|"*:<>?]/-/g' | LC_ALL=C awk -F/ '{
      o = ""; k = 0   # each part: no dots or spaces at its ends (a leading dot hides it, a trailing one fails on FAT), at most 80 bytes, 5 parts
      for (i = 1; i <= NF; i++) { c = $i; sub(/^[ .]+/, "", c); if (length(c) > 80) c = substr(c, 1, 80); sub(/[ .]+$/, "", c)
        if (c == "") continue
        if (++k > 5) break
        if (k > 1) o = o "/"
        o = o c }
      print o }' | utf8)
  [ -n "$n" ] || return 0
  if ! isaudio "$n"; then
    u=${2%%[?#]*}
    if isaudio "${u##*/}"; then n=$n.${u##*.}; else n=$n.mp3; fi
  fi
  printf '%s\n' "$n"
}
keepreq() {  # keepreq URL NAME: queue it (done by saver)
  case $1 in http://?*|https://?*) ;; *) log "keep refused: not a web address"; echo "not a web address" > "$D/keepfail"; return;; esac
  kp=$(keepname "$2" "$1")
  [ -n "$kp" ] || { log "keep refused: no name"; echo "no name" > "$D/keepfail"; return; }
  [ "$(grep -c . "$D/.keepqueue" 2>/dev/null)" -ge 50 ] && { log "keep refused: queue full"; echo "too many" > "$D/keepfail"; return; }
  printf '%s\t%s\n' "$kp" "$1" >> "$D/.keepqueue"
  savekick
}
keepone() {  # keepone PATH URL
  kp=$1; ku=$2; rm -f "$D/keepfail"
  printf '%s 1/1\n' "$(printf %s "${kp##*/}" | sed 's/\.[^.]*$//' | latin | cut -b 1-30)" > "$D/saving"
  mkdir -p "$MUSIC"; kfree=$(keepfree)
  case $kfree in ''|*[!0-9]*) kfree=0;; esac
  kmax=$(( (kfree - KEEPRESERVE) * 1024 ))
  if [ "$kmax" -lt 1048576 ]; then log "keep failed: $kp (not enough room)"; echo "not enough room" > "$D/keepfail"; return; fi
  kb=$MUSIC/${kp%.*}; kx=${kp##*.}; kf=$kb.$kx; kn=1
  while [ -e "$kf" ]; do kn=$((kn + 1)); kf="$kb $kn.$kx"; done   # another one of that name: " 2", " 3"
  mkdir -p "$(dirname "$kf")" && vget "$ku" "$kf.part" -L --max-redirs 5 --max-filesize "$kmax" -m 1800 2>/dev/null; kr=$?
  if [ $kr = 0 ] && [ -s "$kf.part" ] && mv "$kf.part" "$kf"; then
    kt=${kf#"$MUSIC"/}; : > /tmp/audio-probe.k
    [ -x "$CACHE/ffmpeg" ] && probe "$kf" /tmp/audio-probe.k
    tagput "$kt" /tmp/audio-probe.k "$(printf %s "${kt##*/}" | sed 's/\.[^.]*$//')"   # the name you gave is the title: clips of one station often share a tag title
    rm -f /tmp/audio-probe.k
    log "kept $kt"
  else
    rm -f "$kf.part"; log "keep failed: $kp (${kr#0})"; echo "download failed" > "$D/keepfail"
  fi
}
keepnext() {  # one go through the queue: take it whole, so a keep that comes meanwhile starts a new file
  mv "$D/.keepqueue" "$D/.keepqueue.run" 2>/dev/null || return
  while IFS="$TAB" read -r kp ku <&4; do [ -n "$kp" ] && [ -n "$ku" ] && keepone "$kp" "$ku"; done 4< "$D/.keepqueue.run"
  rm -f "$D/.keepqueue.run"
}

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
sound() {  # sound NAME [EVENT [PERCENT]]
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
  vf=$(gain)
  case $3 in *[!0-9]*|'') ;; *) vf=$(awk -v v="$vf" -v p="$3" 'BEGIN { printf "%.3f", v * p / 100 }');; esac
  NOWEB=; [ "$2" = alarm ] && NOWEB=1
  if [ "$2" = alarm ]; then   # the alarm takes over: stop the music, use our stack
    [ "$STATE" = play ] && { halt; STATE=stop; now; }
    if ! own_open && [ $(( $(date +%s) - OWNFAIL )) -lt 5 ]; then   # just failed: have the Kindle's connect your speaker
      sleep 4; bt connect "$(head -n 1 vfs/app_card/PALM/Alarm/speakers 2>/dev/null)"
    fi
    IDLE=0
  fi
  if web_up || own_up; then
    # one writer at a time: a sound can't be mixed into the music here
    [ "$STATE" = play ] && { NOWEB=; return; }
    [ -n "$SPID" ] && kill -0 $SPID 2>/dev/null && { NOWEB=; return; }
    AR=44100
    if ! web_up; then echo "$VOL" > $OWNGAIN
      vf=$(awk -v p="${3:-100}" 'BEGIN { printf "%.3f", (p ~ /^[0-9]+$/ ? p : 100) / 100 }'); fi
  else AR=48000; fi
  printf '"%s" -v error -nostdin -i "%s" -af "volume=%s" -ac 2 -ar %s -f s16le pipe:1 | %s\n' "$CACHE/ffmpeg" "$f" "$vf" $AR "$(sinkcmd)" > /tmp/audio-sound.sh
  sh /tmp/audio-sound.sh >/dev/null 2>>/tmp/audio-gst.log & SPID=$!
  NOWEB=
}

# which Bluetooth the sound goes over (System > Settings); what plays carries on over the other one
stack() {
  case $1 in
    kindle) touch "$D/amazon";;
    own) rm -f "$D/amazon"; OWNFAIL=0;;     # try at once, also right after a speaker did not answer
    *) return;;
  esac
  was=$STATE; el=0; [ "$STATE" = play ] && el=$(( $(date +%s) - T0 ))
  [ "$STATE" != stop ] && { halt; STATE=stop; now; }
  own_close
  if [ "$was" = play ]; then sleep 4; if [ "$SRC" = radio ]; then start 0; else start $el; fi; fi
}

# ------------------------------------------------------------------ Bluetooth, through the Kindle's own stack (lipc com.lab126.btfd)
BTS=com.lab126.btfd
macs() { grep -o '[0-9A-Fa-f][0-9A-Fa-f]\(:[0-9A-Fa-f][0-9A-Fa-f]\)\{5\}'; }
btlist() {  # btlist PROP KIND: devices of a hash property as "KIND|mac|name"; the raw answer goes to the log once
  out=$(echo '{}' | lipc-hash-prop -n $BTS "$1" 2>&1 || lipc-hash-prop $BTS "$1" 2>&1)
  [ -f /tmp/audio-bt-$1.logged ] || { log "bt $1: $(printf %s "$out" | tr '\n' ' ' | head -c 600)"; touch /tmp/audio-bt-$1.logged; }
  printf '%s\n' "$out" | tr '{},' '\n\n\n' | awk -v k="$2" '
    # one device is a name and an address, in either order; "Hash Index", or a second name or address, ends it
    function flush() { if (m != "" && !(m in seen)) { seen[m] = 1; print k "|" m "|" (nm != "" ? nm : m) } m = ""; nm = "" }
    /Hash Index/ { flush() }
    /[Nn]ame/ { s = $0; sub(/.*[Nn]ame[^=:]*[=:] *"?/, "", s); sub(/".*/, "", s); if (nm != "") flush(); nm = s }
    match($0, /[0-9A-Fa-f][0-9A-Fa-f](:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])(:[0-9A-Fa-f][0-9A-Fa-f])/) {
      a = substr($0, RSTART, RLENGTH); if (m != "") flush(); m = a }
    END { flush() }'
}
btstate() {
  if kbt_mode; then   # the same list, from what kbt knows
    ks=/var/local/kbt/state; up=0; kbt_up && up=1
    { echo "enabled $up"
      [ $up = 1 ] && awk -F'|' '$1 == "a" { if ($5 == 1 && !c) c = $4; l = l "p|" $2 "|" $4 "\n" } $1 == "p" { l = l "p|" $2 "|" $4 " (keyboard)\n" } $1 == "f" { l = l "f|" $2 "|" $4 "\n" }
        $1 == "pin" { pin = $2 } END { print "connected " c; printf "%s", l; if (pin != "") print "pairing " pin }' $ks 2>/dev/null
    } > "$D/bt.new"
    mv "$D/bt.new" "$D/bt"; return
  fi
  [ -n "$OWNHELD" ] && return   # the Kindle's stack is stopped: keep what was last seen
  st=$(lipc-get-prop $BTS BTstate 2>/dev/null); dev=$(lipc-get-prop $BTS BTconnectedDevName 2>/dev/null)
  { echo "enabled $( [ "${st:-0}" != 0 ] && echo 1 || echo 0)"; echo "connected $dev"
    btlist ListPaired p; [ -f /tmp/audio-bt-scan ] && btlist ListDiscovered f
    [ -s /tmp/audio-bt-pin ] && echo "pairing $(cat /tmp/audio-bt-pin)"; } | latin > "$D/bt.new"
  mv "$D/bt.new" "$D/bt"
}
# the keyboard program (keyboard.sh) stops Amazon's Bluetooth manager and leaves it stopped: a search then never ends and
# paired headphones don't connect. Looked at with each start, every half minute and before a search. ("command": start is
# our own function here.)
btmanager() {
  kbt_mode && return 0   # Amazon's stack stays off
  [ -z "$OWNHELD" ] && [ ! -d $LOCK ] || return 0   # our own sound or the voice input has the chip: stopped on purpose
  pgrep -f kindle-hid-passthrough >/dev/null 2>&1 && return 0   # the keyboard program has it
  initctl status btmanagerd 2>/dev/null | grep -q stop/ || return 0
  log "starting btmanagerd"; start_amazon; sleep 4
}
bt() {
  if kbt_mode; then   # System > Bluetooth: pass it to kbt.sh
    case $2 in *[!0-9A-Fa-f:]*) return;; esac
    case $1 in
      on|off|scan) echo "$1" > vfs/app_card/PALM/BtState/request;;
      pair|connect|disconnect) echo "$1 $2" > vfs/app_card/PALM/BtState/request;;
      forget) echo "remove $2" > vfs/app_card/PALM/BtState/request;;
      *) return;;
    esac
    pause 2; btstate; return
  fi
  case $1 in on|scan|pair|connect) btmanager;; esac
  case $1 in   # these are the Kindle's: give it the chip first
    on|off|scan|pair|connect|disconnect|forget) if [ -n "$OWNHELD" ]; then [ "$STATE" = play ] && { halt; STATE=stop; now; }; own_close; sleep 4; fi;;
  esac
  case $1 in
    on) lipc-set-prop $BTS BTflightMode 0 2>/dev/null; lipc-set-prop $BTS BTenable "1:1" 2>/dev/null || lipc-set-prop $BTS BTenable 1 2>/dev/null
        # it reads its input and never ends on its own: it got the request file and spun on it for hours
        [ -x /usr/bin/ace_bt_cli ] && timeout 8 /usr/bin/ace_bt_cli enable </dev/null >/dev/null 2>&1 & ;;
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
rm -f "$D/saving" /tmp/audio-bt-scan /tmp/audio-bt-pin "$D/.keepqueue" "$D/.keepqueue.run" "$D/party" "$D/.partytable"
[ -d "$MUSIC" ] && find "$MUSIC" -type f -name '*.part' -exec rm -f {} \; 2>/dev/null   # half downloads of a stop
if [ -x $CACHE/btmusic ]; then touch "$D/ownstack"; else rm -f "$D/ownstack"; fi   # System offers the choice
if [ -x $RAOP ]; then touch "$D/raop"; else rm -f "$D/raop"; fi                     # Listen offers "Play on"
status ok; now
sound startup startup
log "audio started (gst: ${GST:-none})"
btmanager
rmdir "$D/.taglock" "$D/.scanning" 2>/dev/null   # left over from a stop mid-scan
tick=0
while :; do
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r verb a b <&3; do   # on 3: nothing started here may read the request file
      case $verb in
        radio) printf 'radio|%s|%s|%s\n' "$a" "$b" "Radio" > "$D/.queue"; IDX=0; COUNT=1; start 0;;
        clip) printf 'clip|%s|%s|%s\n' "$a" "$b" "Radio" > "$D/.queue"; IDX=0; COUNT=1; start 0;;
        episode) case $a in *[!0-9]*|'') ;; *) u=${b%% *}; n=${b#* }; [ "$n" = "$b" ] && n="Episode|Podcast"
                   case $n in *'|'*) ;; *) n="$n|Podcast";; esac
                   printf 'pod|%s|%s\n' "$u" "$n" > "$D/.queue"; IDX=0; COUNT=1; start "$a";; esac;;
        find) findradio "$a" "$b";;
        open) case $a in nc|local) openlist "$a" "$b";; fav) favlist;; queue) queuelist;; esac;;
        fav) fav;;
        unfav) case $a in *[!0-9]*|'') ;; *) unfav "$a";; esac;;
        up) up;;
        pick) openlist pick "$a";;
        use) addfolder;;
        folders) showfolders;;
        rmfolder) case $a in *[!0-9]*|'') ;; *) rmfolder "$a";; esac;;
        keep) keepreq "$a" "$b";;
        sync) sync;;
        play) case $a in *[!0-9]*|'') ;; *) playat "$a";; esac;;
        playall) playall;;
        party) case $a in on|off) party "$a";; esac;;
        add) case $a in *[!0-9]*|'') ;; *) enqueue "$a";; esac;;
        playdir) case $a in nc|local) openlist "$a" "$b"; playall;; esac;;   # the play button of a folder row: open it, then play all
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
        eq) if [ "$STATE" = play ]; then if [ "$SRC" = radio ]; then start 0; else start $(( $(date +%s) - T0 )); fi; fi;;   # applies at once
        release) [ "$STATE" = play ] && { halt; STATE=stop; now; }; own_close;;     # btvoice.sh wants the chip
        sound) sound "$a" $b;;          # b: event and percent
        bt) set -- $a $b; bt "$@";;
        wifi) case $a in on) lipc-set-prop com.lab126.cmd wirelessEnable 1 >/dev/null 2>&1; rm -f /tmp/quiet-wifi-off;; off) lipc-set-prop com.lab126.cmd wirelessEnable 0 >/dev/null 2>&1;; esac;;
        stack) stack "$a";;
        airplay) airplay "$a" "$b";;
      esac
    done 3< "$D/request.run"
    rm -f "$D/request.run"
  fi
  # the dock's panel asks for a volume or an output here: only the latest one counts, however often it was tapped
  if [ -f "$D/volume.want" ]; then
    mv "$D/volume.want" "$D/volume.run"; v=$(cat "$D/volume.run" 2>/dev/null); rm -f "$D/volume.run"
    case $v in *[!0-9]*|'') ;; *) if [ "$v" -le 100 ] && [ "$v" != "$VOL" ]; then volume "$v"; [ "$STATE" = play ] || sound pop; fi;; esac
  fi
  if [ -f "$D/stack.want" ]; then
    mv "$D/stack.want" "$D/stack.run"; v=$(cat "$D/stack.run" 2>/dev/null); rm -f "$D/stack.run"
    case $v in   # the choice that already plays: don't restart the song
      kindle) [ -e "$D/amazon" ] || stack kindle;;
      own) { [ ! -e "$D/amazon" ] && own_up; } || stack own;;
    esac
  fi
  if [ -n "$OWNHELD" ] && ! own_up; then   # the speaker left
    OWNPID=; OWNFAIL=$(date +%s); own_close
    [ "$STATE" = play ] && { sleep 4; if [ "$SRC" = radio ]; then start 0; else start $(( $(date +%s) - T0 )); fi; }
  fi
  if [ -n "$AIRPID" ] && ! air_up; then   # the AirPlay speaker left: don't come out somewhere else by surprise
    [ "$STATE" = play ] && { halt; STATE=stop; now; }; air_close; status "error: the AirPlay speaker stopped"
  fi
  if air_up && [ "$STATE" != play ]; then AIRIDLE=$((AIRIDLE + 1)); [ $AIRIDLE -gt 90 ] && air_close; else AIRIDLE=0; fi
  if [ -n "$OWNHELD" ] && [ "$STATE" != play ]; then IDLE=$((IDLE + 1)); [ $IDLE -gt 1800 ] && own_close; else IDLE=0; fi
  if [ -f "$D/.tagged" ]; then   # the tags of a song that already plays
    t=$(cat "$D/.tagged"); rm -f "$D/.tagged"
    line=$(sed -n "$((IDX + 1))p" "$D/.queue"); rest=${line#*|}
    if [ "${rest%%|*}" = "$t" ]; then songtags "$t"; now; case $(cat "$D/.where" 2>/dev/null) in queue*) queuelist;; esac; fi
  fi
  if [ -f "$D/.retag" ]; then rm -f "$D/.retag"; where; { [ "$WSRC" = nc ] || [ "$WSRC" = local ]; } && show "$WSRC" "$WPATH" < "$D/.names"; fi   # tags came in
  if [ -f "$D/.relist" ]; then rm -f "$D/.relist"; where; [ "$WSRC" = nc ] || [ "$WSRC" = local ] && relist "$WPATH"; fi
  # a listener on the screen page came or went: what plays moves over (before "it ended": the old pipe is still open)
  w=; web_up && w=1
  if [ "$w" != "$WEB" ]; then
    WEB=$w
    if [ "$STATE" != stop ]; then
      was=$STATE
      if [ "$was" = pause ]; then el=$(( PAUSED - T0 )); else el=$(( $(date +%s) - T0 )); fi
      halt; [ -n "$w" ] && { STATE=stop; own_close; }
      if [ "$SRC" = radio ]; then start 0; else start $el; fi
      if [ "$was" = pause ] && [ -n "$PID" ]; then pause 1; kill -STOP -"$PID" 2>/dev/null; STATE=pause; PAUSED=$(date +%s); now; fi
    elif [ -n "$w" ]; then own_close; fi
  fi
  if [ "$STATE" = play ] && [ -n "$PID" ] && ! kill -0 "$PID" 2>/dev/null; then   # it ended
    PID=
    if [ "$SRC" = radio ]; then STATE=stop; status "error: the station stopped sending"; now
    elif [ $((IDX + 1)) -lt "$COUNT" ]; then IDX=$((IDX + 1)); start 0
    else STATE=stop; now; fi
  fi
  tick=$((tick + 1))
  [ $tick = 90 ] && sync   # what you keep offline: fetch what is new, once after each start
  [ $((tick % 30)) = 0 ] && btmanager
  if [ $((tick % 5)) = 0 ]; then
    [ "$STATE" = play ] && now
    [ -f "$D/active" ] && [ $((tick % 10)) = 0 ] && btstate
  fi
  pause 1
done
