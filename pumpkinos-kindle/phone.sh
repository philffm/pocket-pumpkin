#!/bin/sh
# phone.sh: the Phone app's network side (experimental): SIP calls with baresip (BSD), fetched from the store on
# first use like ffmpeg. Started by run.sh; does nothing until there is an account with the use "voip" (accounts/voip.conf,
# made by the app or by the Accounts app; older versions kept /mnt/us/sip.conf, which the first start takes over). The file has:
#   SIP_USER=phil  SIP_DOMAIN=sipgate.de  SIP_PASS=...  [SIP_SERVER=sipconnect.sipgate.de]  [SIP_NAME=Phil]
# TLS: SIP_SERVER=tls (the address's own server), tls:host:port, or host:port;transport=tls. The call's sound is
# then encrypted too (SRTP; end it with ;srtp, or SIP_MEDIAENC=srtp, for a server with TLS but no encrypted audio).
# You hear the call over Bluetooth (baresip writes the call's sound to a FIFO, ffmpeg turns it into what mixersink
# plays). You speak with a USB-C headset or audio dongle (ALSA), or with a Bluetooth headset through btvoice.sh
# (experimental, "mic bt"); without either the other side hears silence.
# The app writes lines to PALM/Phone/request:
#   setup <user@domain> <password> [server] [name]   write sip.conf (the line is deleted at once)
#   dial <number or sip address> | accept | hangup | mute | dtmf <digits> | signout
# and reads PALM/Phone/status ("off", "setup", "registering", "ready <user@domain>", "error ..."), call
# ("state idle|incoming|calling|ringing|talking", "peer <number or name>", "since <unix time>", "mic usb|bt|none",
# "muted 0|1") and recent ("<unix time>|in|out|missed|<peer>|<seconds>|<local dd.mm. HH:MM>" lines, newest first).
cd "$(dirname "$0")"
. ./syncconf.sh
D=./vfs/app_card/PALM/Phone
AD=./vfs/app_card/PALM/Audio
CONF=
OLDCONF=/mnt/us/sip.conf
# the account: SIP_CONF (a test) or accounts/<id>.conf with the use "voip"; the first time the old sip.conf is taken over
resolve() {
  if [ -n "${SIP_CONF:-}" ]; then CONF=$SIP_CONF; return; fi
  acc_migrate; acc_take voip "$OLDCONF" voip Phone
  CONF=$(acc_find voip) || CONF=
}
resolve
CACHE=./audio
STORE=${SHELF_URL:-https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/store}
B=/tmp/baresip
CAFILES=${SIP_CAFILES:-"/etc/ssl/certs/ca-certificates.crt /etc/pki/tls/certs/ca-bundle.crt /etc/ssl/cert.pem"}
log() { echo "$(date '+%Y-%m-%d %H:%M:%S') $*" >> ./phone.log; }
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
status() { echo "$*" > "$D/status.tmp"; mv "$D/status.tmp" "$D/status"; }
mkdir -p "$D" "$CACHE"
GST=$(command -v gst-launch || command -v gst-launch-0.10)
SINK="fdsrc fd=0 ! audio/x-raw-int,rate=48000,channels=2,width=16,depth=16,signed=true,endianness=1234 ! mixersink"
# programs from the store: always with the certificate check (tlsget.sh; without it plain curl, which checks too)
[ -r ./tlsget.sh ] && . ./tlsget.sh || { vget() { vget_u=$1; vget_o=$2; shift 2; curl -fsS "$@" -o "$vget_o" "$vget_u"; }; tls_bad() { case $1 in 35|51|58|59|60|77|83|90|91) return 0;; esac; return 1; }; }
fetch() { vget "$1" "$2" -m 600 --retry 2 2>>./phone.log; }
sha() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else openssl dgst -sha256 "$1" | sed 's/.*= //'; fi; }
tool() {  # tool NAME: bin/NAME-armhf.gz from the store, checked against bin/SHA256SUMS
  [ -x "$CACHE/$1" ] && return 0
  status "busy getting $1 (once)"
  fetch "$STORE/bin/SHA256SUMS" "$CACHE/.sums" && fetch "$STORE/bin/$1-armhf.gz" "$CACHE/.$1.gz"; tool_r=$?
  if [ $tool_r != 0 ]; then rm -f "$CACHE/.sums" "$CACHE/.$1.gz"
    if tls_bad $tool_r; then status "error: certificate not verified, $1 not installed"; else status "error: couldn't download $1"; fi; return 1
  fi
  want=$(grep " $1-armhf.gz\$" "$CACHE/.sums" | cut -d' ' -f1)
  if [ -z "$want" ] || [ "$(sha "$CACHE/.$1.gz")" != "$want" ]; then status "error: $1 download was damaged"; rm -f "$CACHE/.$1.gz"; return 1; fi
  gunzip -c "$CACHE/.$1.gz" > "$CACHE/$1.new" && chmod 755 "$CACHE/$1.new" && mv "$CACHE/$1.new" "$CACHE/$1"
  rm -f "$CACHE/.$1.gz"
}
utf8() { LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i }
  function enc(u) { if (u < 128) return sprintf("%c", u); return sprintf("%c%c", 192 + int(u / 64), 128 + u % 64) }
  { o = ""; for (i = 1; i <= length($0); i++) o = o enc(ord[substr($0, i, 1)]); print o }'; }

# ------------------------------------------------------------------ the account
cp1252() { LC_ALL=C awk 'BEGIN { for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i }
  { o = ""; for (i = 1; i <= length($0); i++) { c = ord[substr($0, i, 1)]
      if (c >= 192 && c < 224) { u = (c - 192) * 64 + ord[substr($0, ++i, 1)] - 128; c = u < 256 ? u : 63 } else if (c >= 224) { i += 2; c = 63 }
      o = o sprintf("%c", c) } print o }'; }
settings() {  # what the account screen shows: everything but the password
  ( SIP_USER= SIP_DOMAIN= SIP_SERVER= SIP_NAME= SIP_PASS=
    [ -f "$CONF" ] && . "$CONF"
    [ -n "$SIP_USER" ] && printf 'addr %s@%s\n' "$SIP_USER" "$SIP_DOMAIN"
    printf 'server %s\n' "$SIP_SERVER"
    printf 'name %s\n' "$SIP_NAME" | cp1252
    [ -n "$SIP_PASS" ] && echo "pass 1" || echo "pass 0" ) > "$D/settings.tmp" 2>/dev/null
  mv "$D/settings.tmp" "$D/settings"
}
sq() { printf "'"; printf %s "$1" | sed "s/'/'\\\\''/g"; printf "'"; }   # quoted for sip.conf, which is sourced
write_conf() {  # write_conf ADDRESS PASSWORD SERVER NAME (UTF-8; an empty password keeps the saved one)
  u=${1%@*}; dom=${1#*@}
  [ "$u" != "$1" ] && [ -n "$u" ] && [ -n "$dom" ] || { status "error: type the address as name@server"; return 1; }
  resolve
  pw=$2; [ -n "$pw" ] || pw=$( [ -f "$CONF" ] && . "$CONF" && printf %s "$SIP_PASS" )
  [ -n "$pw" ] || { status "error: type the password"; return 1; }
  # the other keys of the account (SIP_JITTER, SIP_MEDIAENC ...) are kept
  more=$( [ -f "$CONF" ] && grep -Ev '^(SIP_(USER|DOMAIN|PASS|SERVER|NAME)=|SYNC_)|^$' "$CONF" )
  set -- "$u" "$dom" "$pw" "$3" "$4"
  tmp=/tmp/phone-conf.$$
  ( umask 077
    { printf 'SIP_USER=%s\nSIP_DOMAIN=%s\nSIP_PASS=%s\n' "$(sq "$1")" "$(sq "$2")" "$(sq "$3")"
      [ -n "$4" ] && [ "$4" != - ] && printf 'SIP_SERVER=%s\n' "$(sq "$4")"
      [ -n "$5" ] && printf 'SIP_NAME=%s\n' "$(sq "$5")"
      [ -z "$more" ] || printf '%s\n' "$more"; } > "$tmp" )
  if [ -n "${SIP_CONF:-}" ]; then mv "$tmp" "$SIP_CONF"; chmod 600 "$SIP_CONF" 2>/dev/null
  else
    set --; while IFS= read -r l; do set -- "$@" "$l"; done < "$tmp"
    rm -f "$tmp"; svc_put "" voip voip Phone "$@"
  fi
  resolve; return 0
}
save_account() {  # the app's account screen: read its file, delete it, then write sip.conf
  [ -f "$D/account" ] || return 1
  a=$(utf8 < "$D/account"); rm -f "$D/account"
  val() { printf '%s\n' "$a" | sed -n "s/^$1 //p" | head -n 1; }
  write_conf "$(val addr)" "$(val pass)" "$(val server)" "$(val name)"; ok=$?
  a=; settings; return $ok
}

# ------------------------------------------------------------------ call state for the app
STATE=idle PEER= SINCE=0 MUTED=0 DIR=
usbmic() { grep -qi usb /proc/asound/cards 2>/dev/null; }
mic() {  # before a call: what it would use; during one: what it does use
  if usbmic; then echo usb; elif [ -n "$BT" ] || { [ "$STATE" = idle ] && ./btvoice.sh can; }; then echo bt; else echo none; fi
}
BT= MUSIC=
headset_on() {  # Bluetooth headset for this call: both directions over its voice link, if it comes up in time
  [ -n "$BT" ] && return
  usbmic && return 0
  ./btvoice.sh can || return 0
  # kbt keeps the speaker and mixes what is played into the call: the music waits meanwhile. The older way hands the
  # radio over, and then nothing else can sound.
  own=; [ -s /tmp/kbt.pid ] && kill -0 "$(cat /tmp/kbt.pid)" 2>/dev/null && own=1
  [ -n "$own" ] && grep -q '^state: play' "$AD/now" 2>/dev/null && { echo pause >> "$AD/request"; MUSIC=1; }
  [ "$1" = dial ] && { echo "sound call-dial" >> "$AD/request"; [ -n "$own" ] || sleep 3; }   # the older way: the tone first
  rm -f /tmp/btvoice.log
  ./btvoice.sh call & BT=$!
  callfile
  i=0
  while [ $i -lt 40 ]; do   # handing the radio over and calling the speaker takes over 20 s
    grep -q "audio up" /tmp/btvoice.log 2>/dev/null && { say "/auplay alsa,plughw:Loopback,0,1"; say "/ausrc alsa,plughw:Loopback,1,0"; log "headset microphone on"; return; }
    kill -0 $BT 2>/dev/null || break
    i=$((i + 1)); sleep 1
  done
  log "no headset microphone: $(tail -n 1 /tmp/btvoice.log 2>/dev/null)"
  headset_off
}
headset_off() {
  [ -n "$MUSIC" ] && { echo resume >> "$AD/request"; MUSIC=; }
  [ -n "$BT" ] || return 0
  say "/auplay aufile,/tmp/phone-out.wav"; say "/ausrc alsa,null"
  sleep 1
  kill $BT 2>/dev/null; wait $BT 2>/dev/null; BT= LEVEL=
}
callfile() { { echo "state $STATE"; echo "peer $PEER"; echo "since $SINCE"; echo "mic $(mic)"; echo "muted $MUTED"; echo "level ${LEVEL:-0}"; } > "$D/call.tmp"; mv "$D/call.tmp" "$D/call"; }
recent() {  # recent KIND: a line on top of the list, 50 kept
  secs=0; [ "$SINCE" -gt 0 ] 2>/dev/null && secs=$(( $(date +%s) - SINCE ))
  { echo "$(date +%s)|$1|$PEER|$secs|$(date '+%d.%m. %H:%M')"; head -n 49 "$D/recent" 2>/dev/null; } > "$D/recent.tmp"; mv "$D/recent.tmp" "$D/recent"
}
ring() {  # somebody calls: the ring tune over Bluetooth, every 4 seconds while it rings
  ( while [ -f /tmp/phone-ringing ]; do echo "sound call-incoming alarm" >> "$AD/request"; sleep 4; done ) &
}
# what you hear while your own call goes out: /tmp/phone-tone says "wait" (dialled, no answer yet) or "ring"
tones() {
  echo wait > /tmp/phone-tone
  [ -n "$TONEPID" ] && kill -0 "$TONEPID" 2>/dev/null && return
  ( echo "sound call-dial" >> "$AD/request"; sleep 2
    was=
    n=0
    while [ -f /tmp/phone-tone ]; do   # every second: play when due, at once when it starts to ring
      now=$(cat /tmp/phone-tone 2>/dev/null)
      if [ $n -le 0 ] || [ "$now" != "$was" ]; then
        case $now in ring) echo "sound call-ring" >> "$AD/request"; n=5;; wait) echo "sound call-wait" >> "$AD/request"; n=3;; esac
        was=$now
      fi
      sleep 1; n=$((n - 1))
    done ) &
  TONEPID=$!
}
tones_off() { rm -f /tmp/phone-tone; TONEPID=; }
hear() {  # what the other side says: baresip's FIFO -> Bluetooth
  [ -n "$BT" ] && return   # the headset gets the call directly
  # started before baresip is told to dial or answer: it stands still until somebody reads the FIFO, and
  # would neither report the call as established nor obey "hang up"
  touch /tmp/phone-incall
  [ -n "$EARPID" ] && kill -0 "$EARPID" 2>/dev/null && return
  setsid sh -c "while [ -f /tmp/phone-incall ]; do $CACHE/ffmpeg -v error -nostdin -f wav -i /tmp/phone-out.wav -ac 2 -ar 48000 -f s16le pipe:1 | $GST -q $SINK; done" >/dev/null 2>>/tmp/phone-gst.log &
  EARPID=$!
}
quiet() { rm -f /tmp/phone-incall; [ -n "$EARPID" ] && kill -TERM -"$EARPID" 2>/dev/null; EARPID=; }

# Wi-Fi power saving hands packets over in bursts, which makes a call stutter: off while a call lasts
wifi_awake() { [ -f /tmp/phone-wifi ] || { iw dev "${DEV_WIFI_IF:-wlan0}" get power_save 2>/dev/null | grep -q ': on' && iw dev "${DEV_WIFI_IF:-wlan0}" set power_save off 2>/dev/null && touch /tmp/phone-wifi; }; }
wifi_rest() { [ -f /tmp/phone-wifi ] && { iw dev "${DEV_WIFI_IF:-wlan0}" set power_save on 2>/dev/null; rm -f /tmp/phone-wifi; }; }

# ------------------------------------------------------------------ baresip
start_baresip() {
  resolve
  [ -n "$CONF" ] && [ -f "$CONF" ] || { status setup; return 1; }
  . "$CONF"
  # baresip2 adds G.722 (HD): a new name, so it is fetched even where the older one is already there
  BS=baresip2; tool $BS || { [ -x "$CACHE/baresip" ] && BS=baresip; } || return 1
  [ -x "$CACHE/ffmpeg" ] || tool ffmpeg || return 1
  umask 077; mkdir -p "$B"
  src="alsa,null"; [ "$(mic)" = usb ] && src="alsa,plughw:$(grep -i usb /proc/asound/cards | head -1 | awk '{print $1}'),0"
  rm -f /tmp/phone-out.wav; mkfifo /tmp/phone-out.wav
  cat > "$B/config" <<EOF
poll_method		epoll
sip_listen		0.0.0.0:5060
audio_player		aufile,/tmp/phone-out.wav
audio_source		$src
audio_alert		aufile,/dev/null
ausrc_srate		16000
auplay_srate		16000
audio_jitter_buffer_type	adaptive
audio_jitter_buffer_ms	${SIP_JITTER:-100-400}
module			stdio.so
module			menu.so
module			srtp.so
module			account.so
module			contact.so
module			g722.so
module			g711.so
module			aufile.so
module			alsa.so
module			auconv.so
module			auresamp.so
module			stun.so
module			ice.so
EOF
  server=$SIP_SERVER tp= enc= media=${SIP_MEDIAENC:-srtp-mand}   # never quietly unencrypted
  case $server in *';srtp') server=${server%;srtp}; media=srtp;; esac   # typed in Proxy: no SSH needed
  case $server in
    tls) server=; tp=';transport=tls';;
    tls:*) server=${server#tls:}; tp=';transport=tls';;
    *';transport=tls'*) server=${server%%;*}; tp=';transport=tls';;
  esac
  if [ -n "$tp" ]; then
    # baresip is linked statically, so it has to be told where the Kindle keeps its certificates
    ca=; for f in $CAFILES; do [ -s "$f" ] && { ca=$f; break; }; done
    [ -n "$ca" ] || { status "error: no certificates for TLS on this Kindle"; return 1; }
    printf 'sip_cafile\t\t%s\nsip_verify_server\tyes\n' "$ca" >> "$B/config"
    enc=";mediaenc=$media"
    [ -n "$server" ] || server=$SIP_DOMAIN
  fi
  printf '"%s" <sip:%s@%s%s>;auth_pass=%s%s%s;regint=600\n' "${SIP_NAME:-Kindle}" "$SIP_USER" "$SIP_DOMAIN" "$tp" "$SIP_PASS" \
    "${server:+;outbound=\"sip:$server$tp\"}" "$enc" > "$B/accounts"
  : > "$B/contacts"; umask 022
  # one left over from before (frozen, it ignores a normal kill) would still hold the SIP port
  pkill -9 -f "baresip[0-9]* -f $B" 2>/dev/null && { log "stopped a phone left over from before"; sleep 1; }
  rm -f /tmp/phone-in; mkfifo /tmp/phone-in
  ( tail -f /dev/null > /tmp/phone-in & echo $! > /tmp/phone-hold ) 2>/dev/null   # keeps the FIFO open
  "$CACHE/$BS" -f "$B" < /tmp/phone-in > /tmp/phone-out.log 2>&1 &
  BPID=$!
  exec 3> /tmp/phone-in
  REG=registering REGT=$(date +%s) SEEN=0 BACK=0
  status "registering"
  log "baresip started (mic $(mic))"
}
say() { [ -n "$BPID" ] && printf '%s\n' "$1" >&3; }
stop_baresip() { headset_off; wifi_rest; say "/quit"; sleep 1; [ -n "$BPID" ] && { kill "$BPID" 2>/dev/null; kill -9 "$BPID" 2>/dev/null; }; BPID=; exec 3>&-; kill "$(cat /tmp/phone-hold 2>/dev/null)" 2>/dev/null; quiet; rm -f /tmp/phone-ringing; tones_off; }

ended() {  # the call is over: list it, stop sound and ringing, back to idle (safe to call twice)
  rm -f /tmp/phone-ringing
  tones_off
  wifi_rest
  [ "$STATE" = idle ] && return
  if [ "$STATE" = incoming ]; then recent missed; elif [ -n "$DIR" ]; then recent "$DIR"; fi
  quiet; headset_off; STATE=idle; PEER=; SINCE=0; MUTED=0; DIR=
}

why() {  # baresip's own words for what went wrong
  w=$(tr -d '\033' < /tmp/phone-out.log 2>/dev/null | sed 's/\[[;0-9]*m//g' | grep -i -E 'error|failed|in use' | head -n 1 | cut -c1-70)
  echo "${w:-see phone.log}"
}

# A call that doesn't get through says why on the main screen, for a minute
CALLT=0 SENT=0 BACK=0
REG=registering REGT=0   # what the server last said about the login, and when we started asking
login() { REG=$1; [ "$BACK" -gt 0 ] || status "$1"; }   # a call's reason stays up for its minute
callfail() {
  case $1 in
    *488*) m="488, try ;srtp after Proxy";;
    *404*) m="number not found (404)";;
    *486*|*603*) m="busy or declined";;
    *403*) m="the server doesn't allow it (403)";;
    *) m=$(printf %s "$1" | tr -cd ' -~' | cut -c1-45);;
  esac
  status "error: call failed: $m"; log "call to $PEER failed: $1"
  BACK=$(( $(date +%s) + ${CALL_SHOW:-60} ))
}
overdue() {  # nothing came back: give up and say what was missing
  now=$(date +%s)
  if [ "$BACK" -gt 0 ] && [ "$now" -ge "$BACK" ]; then
    BACK=0; grep -q "^error: call failed" "$D/status" && status "$REG"
  fi
  if [ -n "$BPID" ] && [ "$REG" = registering ] && [ $((now - REGT)) -ge ${REG_WAIT:-45} ]; then
    log "no answer to the login"; login "error: the server didn't answer the login"
  fi
  case $STATE in
    calling)
      [ $((now - CALLT)) -ge ${CALL_WAIT:-40} ] || return
      say "/hangup"
      if [ "$SENT" = 1 ]; then callfail "the server didn't answer"; ended
      else ended; stop_baresip; start_baresip; callfail "the phone didn't react"; fi
      callfile;;
    ringing) [ $((now - CALLT)) -ge ${RING_WAIT:-90} ] && { say "/hangup"; callfail "nobody answered"; ended; callfile; };;
  esac
}

watch() {  # read what baresip said since last time, and follow the call
  [ -f /tmp/phone-out.log ] || return
  n=$(wc -l < /tmp/phone-out.log); [ "$n" -gt "${SEEN:-0}" ] || return
  # whole lines only, from where we stopped: "tail -n N" counts a half-written last line and drops an older one
  tail -n +$((${SEEN:-0} + 1)) /tmp/phone-out.log | head -n $((n - ${SEEN:-0})) > /tmp/phone-new
  SEEN=$n
  while read -r l; do
    case $l in *"call: "*|*"SIP Progress"*|*"session closed"*|*"ua_connect"*|*"could not find UA"*) log "$l";; esac
    case $STATE,$l in   # first: a 403 or 404 for a call is not a problem with the login
      calling,*"session closed: "*|ringing,*"session closed: "*) callfail "${l##*session closed: }"; ended; continue;;
      calling,*"ua_connect failed: "*) callfail "${l##*ua_connect failed: }"; ended; continue;;
      calling,*"could not find UA"*) callfail "not logged in yet"; ended; continue;;
    esac
    case $l in
      *"registered successfully"*|*"} 200 "*|*"200 OK"*) login "ready $SIP_USER@$SIP_DOMAIN";;   # baresip: "{0/TLS/v4} 200 Registration successful"
      *" 401 "*|*" 403 "*|*"Unauthorized"*|*"Forbidden"*) login "error: the server refused the login (check sip.conf)"; log "$l";;
      *"certificate verify failed"*) login "error: the server's certificate was not accepted"; log "$l";;
      *"Register: "*) case $REG in *certificate*) ;; *) login "error: $(printf %s "${l##*Register: }" | tr -cd ' -~' | cut -c1-50)";; esac; log "$l";;
      *"Incoming call from:"*) STATE=incoming; DIR=in; PEER=$(printf %s "$l" | sed 's/.*Incoming call from: *//; s/ - audio.*//; s/.*<sip:\([^@>]*\).*/\1/; s/sip:\([^@]*\)@.*/\1/'); SINCE=0
                               touch /tmp/phone-ringing; ring; echo "wake" > ./vfs/app_card/PALM/wake 2>/dev/null; log "incoming $PEER";;
      *"call: connecting to"*) STATE=calling; DIR=out; SINCE=0; SENT=1;;
      *"180 Ringing"*) [ "$STATE" = calling ] && { STATE=ringing; echo ring > /tmp/phone-tone; };;
      *"183 Session"*) [ "$STATE" = calling ] && STATE=ringing; tones_off;;   # the other side sends its own sound
      *"Call established"*) tones_off; STATE=talking; SINCE=$(date +%s); rm -f /tmp/phone-ringing; touch /tmp/phone-incall; hear; log "talking $PEER";;
      *"session closed"*|*"Call terminated"*|*"terminated (duration"*|*"ua_connect failed"*)
        ended; log "closed: $l";;
    esac
  done < /tmp/phone-new
  callfile
}

# ------------------------------------------------------------------ the loop
rm -f "$D/account" /tmp/phone-tone /tmp/phone-ringing
wifi_rest   # left off by a phone that was stopped mid-call
settings
callfile
if [ -n "$CONF" ] && [ -f "$CONF" ]; then start_baresip; else status setup; fi   # a failed start keeps its own message
log "phone started"
trap 'tones_off; quiet; headset_off; wifi_rest; exit 0' INT TERM HUP   # leaving Palm OS during a call: Bluetooth comes back
while :; do
  if [ -s "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    while read -r verb a b c d; do
      case $verb in
        save) save_account && { stop_baresip; start_baresip; };;
        setup) write_conf "$a" "$b" "$c" "$d" && { settings; stop_baresip; start_baresip; };;   # the older app
        dial) n=$(printf %s "$a" | tr -cd '0-9+*#A-Za-z@._:-'); [ -n "$n" ] && { PEER=$n; STATE=calling; DIR=out; CALLT=$(date +%s); SENT=0; BACK=0; callfile; wifi_awake; headset_on dial; hear; tones; say "/dial $n"; callfile; };;
        accept) rm -f /tmp/phone-ringing; wifi_awake; headset_on; hear; say "/accept"; callfile;;
        hangup) say "/hangup"; ended; log "hung up"; callfile;;
        mute) say "/mute"; MUTED=$((1 - MUTED)); callfile;;
        dtmf) printf %s "$a" | tr -cd '0-9*#' | fold -w1 | while read -r k; do say "$k"; sleep 0.2; done;;
        signout) stop_baresip; svc_del "${SIP_CONF:-}" voip; resolve; settings; status setup;;
      esac
    done < "$D/request.run"
    rm -f "$D/request.run"
  fi
  # an account made meanwhile (the Accounts app writes the same file) starts the phone
  if [ -z "$BPID" ] && [ "$(cat "$D/status" 2>/dev/null)" = setup ]; then resolve; [ -n "$CONF" ] && [ -f "$CONF" ] && { settings; start_baresip; }; fi
  [ -n "$BPID" ] && ! kill -0 "$BPID" 2>/dev/null && { log "baresip ended: $(why)"; BPID=; status "error: the phone stopped: $(why)"; quiet; STATE=idle; callfile; }
  [ -n "$BPID" ] && watch
  overdue
  if [ -n "$BT" ]; then   # the app's level meter
    l=$(cat /tmp/btvoice.level 2>/dev/null); [ "${l:-0}" = "${LEVEL:-0}" ] || { LEVEL=$l; callfile; }
  fi
  pause 1
done
