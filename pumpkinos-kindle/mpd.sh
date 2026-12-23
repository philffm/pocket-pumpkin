#!/bin/sh
# mpd.sh: network side of Listen's Speakers view, a remote for MPD (Music Player Daemon). Started by run.sh; works
# only while that view is open (PALM/Music/active: the folder keeps the name of the app Music, which Listen replaced)
# and /mnt/us/mpd.conf exists:
#   MPD_HOST=192.168.1.20      MPD_PORT=6600 (optional)      MPD_PASS=... (optional)
# Every 3 seconds it writes PALM/Music/now ("key: value" lines from MPD's status and currentsong, Windows-1252)
# and, when the queue changed, PALM/Music/queue ("pos|title|artist|seconds" lines).
# The app's commands come as PALM/Music/request lines: pause, play, next, previous, volume <0-100>, playpos <n>.
cd "$(dirname "$0")"
. ./syncconf.sh
D=./vfs/app_card/PALM/Music
CONF=
# the account: an account of the Accounts app with the use "music" (encrypted with the rest when the device is); the first time
# the old /mnt/us/mpd.conf is taken over
resolve() {
  acc_migrate; acc_take music /mnt/us/mpd.conf mpd "Music player (MPD)"
  CONF=$(acc_find music) || CONF=
}
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./mpd.log; }

latin() {  # UTF-8 -> Windows-1252 for the letters Palm fonts have
  set -- 'ä' "$(printf '\344')" 'ö' "$(printf '\366')" 'ü' "$(printf '\374')" 'Ä' "$(printf '\304')" 'Ö' "$(printf '\326')" \
         'Ü' "$(printf '\334')" 'ß' "$(printf '\337')" 'é' "$(printf '\351')" 'è' "$(printf '\350')" 'à' "$(printf '\340')" \
         'á' "$(printf '\341')" 'í' "$(printf '\355')" 'ó' "$(printf '\363')" 'ú' "$(printf '\372')" 'ñ' "$(printf '\361')" \
         'ç' "$(printf '\347')" 'å' "$(printf '\345')" 'ø' "$(printf '\370')" '’' "'" '–' '-'
  e=""
  while [ $# -ge 2 ]; do e="$e;s/$1/$2/g"; shift 2; done
  LC_ALL=C sed "${e#;}"
}

mpc() {  # mpc COMMAND...: one MPD connection, the answers on stdout
  { [ -n "$MPD_PASS" ] && printf 'password "%s"\n' "$MPD_PASS"; for c in "$@"; do printf '%s\n' "$c"; done; printf 'close\n'; } |
    nc -w 4 "$MPD_HOST" "${MPD_PORT:-6600}" 2>>./mpd.log
}

refresh() {
  if mpc status currentsong > "$D/now.tmp" && grep -q '^state:' "$D/now.tmp"; then
    grep -E '^(state|volume|elapsed|duration|song|playlist|playlistlength|Title|Artist|Album|Name|file):' "$D/now.tmp" | latin > "$D/now.new"
    mv "$D/now.new" "$D/now"
    pl=$(sed -n 's/^playlist: //p' "$D/now")
    if [ "$pl" != "$(cat "$D/.queue_version" 2>/dev/null)" ]; then
      mpc playlistinfo | awk -F': ' '
        /^file:/ { if (n++) print pos "|" (t != "" ? t : f) "|" a "|" s; f = $2; sub(/.*\//, "", f); t = ""; a = ""; s = 0 }
        /^Title:/ { t = substr($0, 8) } /^Artist:/ { a = substr($0, 9) } /^Time:/ { s = $2 } /^Pos:/ { pos = $2 }
        END { if (n) print pos "|" (t != "" ? t : f) "|" a "|" s }' | head -200 | latin > "$D/queue.new" && mv "$D/queue.new" "$D/queue"
      echo "$pl" > "$D/.queue_version"
    fi
    echo ok > "$D/status"
  else
    echo "error: MPD at ${MPD_HOST}:${MPD_PORT:-6600} didn't answer" > "$D/status"
  fi
  rm -f "$D/now.tmp"
}

mkdir -p "$D"
log "mpd started"
while :; do
  if [ -f "$D/active" ]; then
    resolve
    if [ -n "$CONF" ] && [ -f "$CONF" ]; then
      . "$CONF"
      if [ -s "$D/request" ]; then
        mv "$D/request" "$D/request.run"
        while read -r verb arg; do
          case $verb in
            pause|play|next|previous) mpc "$verb" >/dev/null;;
            volume) case $arg in *[!0-9]*|'') ;; *) mpc "setvol $arg" >/dev/null;; esac;;
            playpos) case $arg in *[!0-9]*|'') ;; *) mpc "play $arg" >/dev/null;; esac;;
          esac
        done < "$D/request.run"
        rm -f "$D/request.run"
      fi
      refresh
    else
      echo setup > "$D/status"
    fi
    pause 3
  else
    pause 3
  fi
done
