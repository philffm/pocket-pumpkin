#!/bin/sh
# Launch PumpkinOS on a Kindle (over SSH, or from KUAL via kual.sh). Pauses the Kindle UI and closes KOReader while
# running, and brings them back on exit (Home menu > Exit to Kindle).
# If it ever hangs, over SSH:  killall pumpkin; killall -CONT cvm awesome; start lab126_gui; then start KOReader from KUAL
cd "$(dirname "$0")"
export LD_LIBRARY_PATH="$PWD/bin"
export LIBC_FATAL_STDERR_=1   # a crash message from the C library goes to the log, not to a terminal nobody sees
export PUMPKIN_ROTLAST="$PWD/rotate.last"   # the way up the screen was last used, for the screens before Palm OS
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
# a software update on trial (rollback.sh, docs/UPDATES.md)
[ -r ./rollback.sh ] && . ./rollback.sh || { trial_start() { return 1; }; trial_end() { return 1; }; trial_watch() { :; }; trial_back() { return 1; }; trial_on() { return 1; }; }
# A build for another kind of firmware cannot start (the package here needs hard-float, 5.16.3 and later): say so
# before the Kindle screen is paused
if ! LD_TRACE_LOADED_OBJECTS=1 ./pumpkin >/dev/null 2>&1; then
  trial_on && trial_back && PUMPKIN_UPDATED=1 exec sh ./run.sh
  echo "Palm OS cannot run on this Kindle: this build needs firmware 5.16.3 or later. See docs/COMPATIBILITY.md" >&2
  exit 1
fi
# guard: one Palm OS at a time. Two sets of helpers would answer the same request files. The main run's process number
# is kept in a file (its own background loops also show up as "run.sh"; a software update keeps the number).
RUNPID=${RUNPID:-/tmp/pumpkin-run.pid} JOBS=${JOBS:-/tmp/pumpkin-run.jobs}
old=$(cat "$RUNPID" 2>/dev/null)
if [ -n "$old" ] && [ "$old" != $$ ] && cat "/proc/$old/cmdline" 2>/dev/null | tr '\0' ' ' | grep -qE 'run\.sh|pumpkin-update\.sh' || pgrep -f '^\./pumpkin ' >/dev/null 2>&1; then
  echo "Palm OS is already running: not started again (to stop it: killall pumpkin)" >&2
  exit 1
fi
echo $$ > "$RUNPID"
# what an earlier run left behind when it ended badly: its background loops, its helpers, its event listener
for j in $(cat "$JOBS" 2>/dev/null); do cat "/proc/$j/cmdline" 2>/dev/null | tr '\0' ' ' | grep -qE 'run\.sh|pumpkin-update\.sh' && kill "$j" 2>/dev/null; done
rm -f "$JOBS"
for h in accounts alarm audio bluesky books btvoice claude create departures dict ha highlights mail listen maps mastodon mesh monitor mpd ncsync offgrid phone \
         power quiet readlater ride route rss share shelf usb videotext weather web wifi wiki; do pkill -f "\./$h\.sh" 2>/dev/null; done
pkill -f '\./local-[^ /]*\.sh' 2>/dev/null
pkill -f "lipc-wait-event -m com.lab126.powerd goingToScreenSaver" 2>/dev/null
# guard end
# Clock follows the Kindle's time zone. If it is off, put a zone like Europe/Berlin in pumpkin/tz
[ -s ./tz ] && export TZ="$(cat ./tz)"
# Country for Palm's time zone and formats, from the Kindle's zone name (Europe/Madrid -> ES); logged to tz.log
zone=$(cat ./tz 2>/dev/null)
[ -z "$zone" ] && zone=$(readlink /etc/localtime 2>/dev/null | sed 's#.*zoneinfo/##')
[ -z "$zone" ] && zone=$(cat /var/local/system/tz /etc/timezone 2>/dev/null | head -1)
[ -z "$zone" ] && zone="$TZ"
case "$zone" in
  Europe/Madrid|Atlantic/Canary|Africa/Ceuta) cc=ES ;;   Europe/Berlin|Europe/Busingen) cc=DE ;;
  Europe/Paris) cc=FR ;;   Europe/London) cc=GB ;;   Europe/Dublin) cc=IE ;;   Europe/Rome) cc=IT ;;
  Europe/Amsterdam) cc=NL ;;   Europe/Brussels) cc=BE ;;   Europe/Luxembourg) cc=LU ;;   Europe/Zurich) cc=CH ;;
  Europe/Vienna) cc=AT ;;   Europe/Lisbon|Atlantic/Madeira|Atlantic/Azores) cc=PT ;;   Europe/Stockholm) cc=SE ;;
  Europe/Oslo) cc=NO ;;   Europe/Copenhagen) cc=DK ;;   Europe/Helsinki) cc=FI ;;   Europe/Warsaw) cc=PL ;;
  Europe/Prague) cc=CZ ;;   Europe/Athens) cc=GR ;;   Europe/Budapest) cc=HU ;;   Europe/Istanbul) cc=TR ;;
  America/Toronto|America/Vancouver|America/Montreal|America/Edmonton|America/Winnipeg|America/Halifax) cc=CA ;;
  America/Mexico_City|America/Cancun|America/Tijuana) cc=MX ;;   America/Sao_Paulo) cc=BR ;;   America/Argentina/*) cc=AR ;;
  America/*|US/*) cc=US ;;   Asia/Tokyo) cc=JP ;;   Asia/Shanghai) cc=CN ;;   Asia/Hong_Kong) cc=HK ;;   Asia/Seoul) cc=KR ;;
  Asia/Singapore) cc=SG ;;   Asia/Kolkata|Asia/Calcutta) cc=IN ;;   Australia/*) cc=AU ;;   Pacific/Auckland) cc=NZ ;;
  *) cc= ;;
esac
[ -n "$cc" ] && export PALM_COUNTRY=$cc
echo "$(date '+%F %T') zone '$zone' country '${cc:-unknown}' offset $(date +%z)" > tz.log
# Palm OS reads the power button itself (lock screen, apps/Lock) and keeps the Kindle awake, so unlocking is
# instant. With a file pumpkin/deepsleep the Kindle sleeps as usual instead: less battery, but a few seconds
# before it answers again after waking.
if [ -e ./deepsleep ]; then
  lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
else
  lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null
fi
# the touchscreen may still be off from an earlier power-key sleep (see libkindle: unlock turns it on again)
lipc-set-prop com.lab126.powerd wakeUp 1 2>/dev/null
lipc-set-prop com.lab126.deviced enable_touch 1 2>/dev/null
# KOReader grabs the touchscreen for itself (EVIOCGRAB). Paused, it would keep the grab and Palm OS would get no
# touches, so close it and start it again on exit. Its SSH server should survive that; if it doesn't, start it
# again the way it ran.
KO=$(pgrep -f reader.lua | head -1)
# started again by a software update (see do_update): KOReader was closed by the run before, so remember it
[ -z "$KO" ] && [ -n "$PUMPKIN_KODIR" ] && { KO=update; KODIR=$PUMPKIN_KODIR; }
# installed by an older run.sh, which unpacked without a picture: Diskette shows it was done
if [ -n "${PUMPKIN_KODIR+x}" ] && [ -z "$PUMPKIN_UPDATED" ] && [ -x ./bin/bootui ]; then
  ./bin/bootui $([ -e vfs/app_card/PALM/dark ] && echo -d) -u "$(cat ./VERSION 2>/dev/null)"
fi
unset PUMPKIN_UPDATED
# an SSH server that runs now (Jobman's dropbear on Kindles without KOReader): remember how it was started, so System can switch it
# off and on again (shelf.sh, ssh_cmd). The KOReader block below writes the same file.
SSHD0=$(pgrep dropbear | head -1)
[ -n "$SSHD0" ] && [ ! -s /tmp/pumpkin-ssh ] && printf '%s\n%s\n' "$(readlink /proc/$SSHD0/cwd)" "$(tr '\0' ' ' < /proc/$SSHD0/cmdline | sed 's/ *$//')" > /tmp/pumpkin-ssh
if [ -n "$KO" ]; then
  [ "$KO" = update ] || KODIR=$(readlink /proc/$KO/cwd)
  SSHD=$(pgrep dropbear | head -1)
  [ -n "$SSHD" ] && SSHCMD=$(tr '\0' ' ' < /proc/$SSHD/cmdline) && SSHCWD=$(readlink /proc/$SSHD/cwd)
  [ -n "$SSHCMD" ] && printf '%s\n%s\n' "$SSHCWD" "$SSHCMD" > /tmp/pumpkin-ssh   # System can start it again the same way
  pkill -TERM -f koreader.sh 2>/dev/null    # its launcher first, so it doesn't start KOReader again
  pkill -TERM -f reader.lua 2>/dev/null
  for i in 1 2 3 4 5 6 7 8 9 10; do pgrep -f reader.lua >/dev/null || break; sleep 1; done
  pkill -KILL -f reader.lua 2>/dev/null
  sleep 1
  if [ -n "$SSHCMD" ] && ! pgrep dropbear >/dev/null; then (cd "$SSHCWD" && $SSHCMD); fi
  echo "$(date '+%F %T') closed KOReader in $KODIR; ssh: ${SSHCMD:-none}" >> kual.log
fi
# PUMPKIN_STOPFW=1 (KUAL: "Start Pocket Pumpkin", the default; PUMPKIN_KEEPFW=1 is "keep the Kindle UI paused"): the Kindle framework is stopped, not just frozen, which
# frees its memory; it is started again when Palm OS ends (about half a minute until the Kindle home shows).
# If it is ever missing after a crash:  start lab126_gui   (older firmware: /etc/init.d/framework start)
fw_stop() {
  if command -v initctl >/dev/null 2>&1 && initctl list 2>/dev/null | grep -q '^lab126_gui '; then stop lab126_gui; FWHOW=upstart
  elif [ -x /etc/init.d/framework ]; then /etc/init.d/framework stop; FWHOW=initd
  else return 1; fi
  echo "$FWHOW" > /tmp/pumpkin-fw-stopped
}
fw_start() {
  [ -f /tmp/pumpkin-fw-stopped ] || return 0
  case "$(cat /tmp/pumpkin-fw-stopped)" in
    upstart) start lab126_gui ;;
    *) /etc/init.d/framework start ;;
  esac >/dev/null 2>&1
  rm -f /tmp/pumpkin-fw-stopped
  for i in 1 2 3 4 5 6 7 8 9 10 11 12 13 14 15 16 17 18 19 20; do lipc-probe com.lab126.appmgrd >/dev/null 2>&1 && break; sleep 2; done
}
if [ "$PUMPKIN_STOPFW" = 1 ] && [ ! -f /tmp/pumpkin-fw-stopped ]; then
  echo "$(date '+%F %T') stopping the Kindle framework" >> kual.log
  fw_stop 2>>kual.log || { echo "$(date '+%F %T') no way to stop it, frozen instead" >> kual.log; killall -STOP cvm awesome 2>/dev/null; }
else
  [ -f /tmp/pumpkin-fw-stopped ] || killall -STOP cvm awesome 2>/dev/null
fi
killall -STOP volumd 2>/dev/null   # no USB drive under Palm OS (it runs from there): usb.sh asks instead

# Power button -> lock screen: powerd's sleep/wake events go to PumpkinOS through a FIFO (libkindle reads it)
FIFO=/tmp/pumpkin_power
rm -f "$FIFO"; mkfifo "$FIFO" && export KINDLE_POWER_FIFO="$FIFO"
# Every event is logged to power.log, to see what powerd sends on this Kindle.
command -v lipc-wait-event >/dev/null || echo "$(date '+%F %T') lipc-wait-event not found: no lock screen" >> power.log
( lipc-wait-event -m com.lab126.powerd goingToScreenSaver,outOfScreenSaver 2>>power.log | while read ev rest; do
    echo "$(date '+%F %T') $ev $rest" >> power.log
    case "$ev" in
      goingToScreenSaver) pkill -x pumpkin-vmac 2>/dev/null   # the Mac full screen has Palm OS frozen: give it back to lock
        echo L > "$FIFO"; [ -f vault.enc ] && [ -s /tmp/palmvault/key ] && (. ./vault.sh; vault_seal) ;;
      outOfScreenSaver)   echo U > "$FIFO" ;;
    esac
  done ) &
PWPID=$!

# Battery level for Home and the lock screen: /PALM/battery = "<percent> <charging 0|1>", every minute
battery() {
  lvl=$(lipc-get-prop com.lab126.powerd battLevel 2>/dev/null)
  chg=$(lipc-get-prop com.lab126.powerd isCharging 2>/dev/null)
  # plugged in also counts when powerd doesn't say so (Kindle UI paused, or full): any external supply online,
  # a battery reporting Charging, or powerd's status text
  for b in ${DEV_POWER_SUPPLY_DIR:-/sys/class/power_supply}/*; do
    case "$(cat "$b/type" 2>/dev/null)" in
      Battery) [ -z "$lvl" ] && [ -r "$b/capacity" ] && lvl=$(cat "$b/capacity")
               [ "$(cat "$b/status" 2>/dev/null)" = Charging ] && chg=1;;
      *) [ "$(cat "$b/online" 2>/dev/null)" = 1 ] && chg=1;;
    esac
  done
  [ "$chg" = 1 ] || { lipc-get-prop com.lab126.powerd status 2>/dev/null | grep -qi 'charging: *yes' && chg=1; }
  [ -n "$lvl" ] && echo "$lvl ${chg:-0}" > vfs/app_card/PALM/battery.tmp && mv vfs/app_card/PALM/battery.tmp vfs/app_card/PALM/battery
}

# Network for Home's title bar and its connection panel: /PALM/net, "key value" lines (state online|wifi|off,
# signal 0-100, ssid, ip, ping ms or -, rx/tx bytes, answer: ssh and phone listening, radio 0 in flight mode). Every 20 s, every 2 s while
# the panel is open (Home leaves /PALM/netwatch); the internet is checked every minute, every 6 s with the panel.
NETN=0
network() {
  n=vfs/app_card/PALM; st=off sig=0 ssid= ip= rx=0 tx=0
  if [ "$(cat /sys/class/net/${DEV_WIFI_IF:-wlan0}/operstate 2>/dev/null)" = up ] || ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | grep -q 'inet addr'; then
    st=wifi
    ip=$(ifconfig "${DEV_WIFI_IF:-wlan0}" 2>/dev/null | sed -n 's/.*inet addr:\([0-9.]*\).*/\1/p')
    ssid=$(wpa_cli -i "${DEV_WIFI_IF:-wlan0}" status 2>/dev/null | sed -n 's/^ssid=//p')
    [ -n "$ssid" ] || ssid=$(lipc-get-prop com.lab126.wifid currentEssid 2>/dev/null)
    # /proc/net/wireless: "wlan0: status link level noise ...": level in dBm (-90 poor .. -40 great), else link of 70
    sig=$(awk -v w="${DEV_WIFI_IF:-wlan0}:" 'index($0, w) { l = $4 + 0; q = $3 + 0; if (l > 63) l -= 256; if (l < 0) s = (l + 90) * 2; else s = q * 100 / 70; if (s > 100) s = 100; if (s < 0) s = 0; printf "%d", s }' /proc/net/wireless 2>/dev/null)
    rx=$(cat /sys/class/net/${DEV_WIFI_IF:-wlan0}/statistics/rx_bytes 2>/dev/null); tx=$(cat /sys/class/net/${DEV_WIFI_IF:-wlan0}/statistics/tx_bytes 2>/dev/null)
  fi
  radio=1   # 0: the Kindle's flight mode (wirelessEnable 0), for Home's panel; asked only while there is no Wi-Fi
  [ $st = off ] && [ "$(echo $(lipc-get-prop com.lab126.cmd wirelessEnable 2>/dev/null))" = 0 ] && radio=0
  if [ $st = off ]; then PING=- NETOK=0
  elif [ -e vfs/app_card/PALM/asleep ] && [ ! -e vfs/app_card/PALM/netwatch ] && [ "$NETST" = "$st" ]; then :   # locked: no ping, the last answer stands
  elif [ $((NETN % 3)) = 0 ] || [ "$NETST" != "$st" ]; then   # every third call (a minute; 6 s with the panel)
    PING=$(ping -c 1 -W 3 1.1.1.1 2>/dev/null | sed -n 's/.*time=\([0-9]*\).*/\1/p' | head -1)
    [ -n "$PING" ] || PING=$(ping6 -c 1 -W 3 2606:4700:4700::1111 2>/dev/null | sed -n 's/.*time=\([0-9]*\).*/\1/p' | head -1)
    if [ -n "$PING" ]; then NETOK=1
    elif wget -q -T 5 -O /dev/null http://connectivitycheck.gstatic.com/generate_204 2>/dev/null; then NETOK=1 PING=-
    else NETOK=0 PING=-; fi
  fi
  NETST=$st; NETN=$((NETN + 1))
  [ $st = wifi ] && [ "$NETOK" = 1 ] && st=online
  ans=
  pgrep dropbear >/dev/null 2>&1 && ans="ssh"
  grep -q '^ready' $n/Phone/status 2>/dev/null && ans="${ans:+$ans }phone"
  # the panel shows the byte counters, so while it is open every answer is written; otherwise only a change
  key="$st|$sig|$ssid|$ip|${PING:--}|$ans|$radio"
  [ ! -e vfs/app_card/PALM/netwatch ] && [ "$key" = "$NETKEY" ] && [ -f $n/net ] && return 0
  NETKEY=$key
  { echo "state $st"; echo "signal ${sig:-0}"; echo "ssid $ssid"; echo "ip $ip"; echo "ping ${PING:--}"
    echo "rx ${rx:-0}"; echo "tx ${tx:-0}"; echo "answer $ans"; echo "radio $radio"; } > $n/net.tmp && mv $n/net.tmp $n/net
}

# Data encryption (optional, Home menu > Encryption): the passphrase is asked here, before Palm OS starts
. ./vault.sh
# a desk sign that was not closed (a crash, a reboot) leaves the idle lock off: put the chosen time back
[ -f vfs/app_card/PALM/autolock.sign ] && mv -f vfs/app_card/PALM/autolock.sign vfs/app_card/PALM/autolock
. ./watch.sh
export PUMPKIN_HOME="$P"   # pumpkin/ on the drive, also when Palm OS runs from RAM (shelf.sh: software update)

LAUNCH=
stop_sound() {  # the player audio.sh started (its own process group), also one left over from before
  p=$(cat /tmp/audio-play.pid 2>/dev/null)
  if [ -n "$p" ] && grep -q audio-pipe "/proc/$p/cmdline" 2>/dev/null; then kill -CONT "-$p" 2>/dev/null; kill -TERM "-$p" 2>/dev/null; fi
  rm -f /tmp/audio-play.pid
  pkill -f "fdsrc fd=0" 2>/dev/null   # and whatever else still feeds the mixer
}
stop_sound
cleanup() {
  kill $NCPID $WXPID $SHPID $HAPID $SHOMEPID $ACCPID $RSPID $MPPID $PWPID $BTPID $SVPID $PSPID $LIGHTPID $ALPID $QTPID $DPPID $WKPID $HLPID $WFPID $SRPID $RDPID $BKPID $BXPID $MNPID $USPID $AUPID $PHPID $MDPID $MLPID $CLPID $CRPID $KBPID 2>/dev/null
  [ -n "${MACPID:-}" ] && { kill "$MACPID" 2>/dev/null; wait "$MACPID" 2>/dev/null; }   # the Mac closes its disk first
  stop_sound
  pkill -f quiet.sh 2>/dev/null; pkill -f power.sh 2>/dev/null
  # Wi-Fi off by the power mode, a quiet hour or anything but your flight mode: back on. Only once Palm data was
  # readable (encrypted: PALM/flightmode is not to be seen before the passphrase)
  if [ -n "$HEALED" ]; then sh ./power.sh heal exit
  else   # ended before that: what the helpers marked in /tmp (they drop their marks in flight mode) is safe to undo
    [ -f /tmp/power-wifi-off ] && { lipc-set-prop com.lab126.cmd wirelessEnable 1 2>/dev/null; rm -f /tmp/power-wifi-off; }
    [ -f /tmp/quiet-wifi-off ] && { lipc-set-prop com.lab126.cmd wirelessEnable 1 2>/dev/null; rm -f /tmp/quiet-wifi-off; }
  fi
  pkill -f "lipc-wait-event -m com.lab126.powerd goingToScreenSaver" 2>/dev/null
  rm -f "$FIFO"
  [ -s /tmp/bootui.pid ] && kill $(cat /tmp/bootui.pid) 2>/dev/null
  vault_close
  lipc-set-prop com.lab126.powerd preventScreenSaver 0 2>/dev/null
  # the Kindle screens take a while to come back: say so, or it looks frozen and gets the power button
  [ "$LAUNCH" = usb ] || eips 2 2 " Pocket Pumpkin closed. The Kindle is starting, please wait up to a minute. " >/dev/null 2>&1
  killall -CONT cvm awesome 2>/dev/null
  fw_start
  [ "$LAUNCH" = usb ] || killall -CONT volumd 2>/dev/null   # for usb, usb_handover wakes it once the drive is free
  case "$LAUNCH" in
    usb) usb_handover ;;                                                                        # chosen when plugging in
    koreader) (cd "$(ko_dir)" && nohup ./koreader.sh >/dev/null 2>&1 &) ;;                     # chosen in Home
    kual) lipc-set-prop com.lab126.appmgrd start app://com.mobileread.ixtab.kindlelauncher 2>/dev/null ;;
    home) lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null ;;
    gameboy) lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null; gameboy & ;;
    *)
      if [ -n "$KO" ] && [ -x "$KODIR/koreader.sh" ]; then
        (cd "$KODIR" && nohup ./koreader.sh >/dev/null 2>&1 &)   # back to KOReader
      else
        lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null   # Kindle home screen
      fi ;;
  esac
}
# "Mount the drive": the Kindle gets the screen, nothing stays open on the drive, and usbwatch.sh (from RAM)
# starts Palm OS again when the drive is back
usb_handover() {
  for p in $(pidof dropbear 2>/dev/null); do   # KOReader's SSH server lives on the drive
    ls -l /proc/$p/cwd /proc/$p/exe 2>/dev/null | grep -q ' /mnt/us' && kill $p
  done
  # what the helpers left running (a sleep they were in) would keep the drive busy
  (cd / && for p in /proc/[0-9]*; do
    p=${p#/proc/}
    [ $p != $$ ] && case "$(readlink /proc/$p/cwd 2>/dev/null)" in "$P"|"$P"/*) kill $p 2>/dev/null ;; esac
  done)
  killall -CONT volumd 2>/dev/null
  lipc-set-prop com.lab126.appmgrd start app://com.lab126.booklet.home 2>/dev/null
  cp "$P/usbwatch.sh" /tmp/usbwatch.sh &&
    (cd / && PUMPKIN_KODIR="$KODIR" nohup sh /tmp/usbwatch.sh "$P" </dev/null >/tmp/usbwatch.out 2>&1 &)
}
# KOReader: where it ran before Palm OS, else the usual place
ko_dir() { if [ -n "$KODIR" ] && [ -x "$KODIR/koreader.sh" ]; then echo "$KODIR"; else echo /mnt/us/koreader; fi; }
# KUAL: the launcher of /mnt/us/extensions, a Kindlet in documents/
GB=/mnt/us/extensions/gambatte-k2/gambatte-k2-armhf   # gambatte-k2, if you installed it (docs/GAMEBOY.md)
gameboy() {   # it needs the Kindle's window system: wait until that is back
  i=0; while [ $i -lt 90 ] && ! pidof awesome >/dev/null; do sleep 1; i=$((i + 1)); done
  sleep 8; cd "${GB%/*}" && exec "$GB" >/dev/null 2>&1
}
kual_installed() { ls /mnt/us/documents/KUAL*.azw2 /mnt/us/documents/kual*.azw2 >/dev/null 2>&1; }
trap cleanup EXIT INT TERM

# your own Palm apps: a folder at the top of the Kindle's USB drive; Shelf ▸ USB installs what is in it
mkdir -p /mnt/us/palm 2>/dev/null && [ -f /mnt/us/palm/README.txt ] || printf '%s\r\n' \
  "Palm apps of your own: put .prc files (and the .pdb files that go with them) in this folder," \
  "then open App Shelf on the Kindle and tap USB. Installed files move to the folder installed." \
  "Classic 68k Palm apps run in an emulator; see docs/APPS.md in github.com/philffm/pocket-pumpkin." > /mnt/us/palm/README.txt 2>/dev/null

# Software update (System app): shelf.sh downloaded and checked the package; Palm OS has closed with launch
# "update". Unpack it over pumpkin/ (as wget + tar over SSH would) and start the new run.sh in place of this one,
# with the Kindle UI still paused. The unpacking runs from /tmp, since it replaces this very script.
UPD="$(dirname "$P")/pumpkin-update.tgz"
do_update() {
  [ -f "$UPD" ] && [ -f "$UPD.ok" ] || return 1
  sum=$( (sha256sum "$UPD" 2>/dev/null || openssl dgst -sha256 "$UPD" 2>/dev/null) | sed 's/.*= //; s/ .*//')
  if [ "$sum" != "$(cat "$UPD.ok")" ]; then
    echo "$(date '+%F %T') update: checksum changed, not installed" >> "$P/shelf.log"; rm -f "$UPD" "$UPD.ok"; return 1
  fi
  # the whole list readable (a cut-off package fails here), with run.sh and VERSION, and nothing outside
  # pumpkin/ and extensions/ (no /, no ..): else back to Palm OS, nothing changed, and System says so
  if ! tar tzf "$UPD" > /tmp/pumpkin-update.list 2>/dev/null || ! grep -qx 'pumpkin/run.sh' /tmp/pumpkin-update.list \
     || ! grep -qx 'pumpkin/VERSION' /tmp/pumpkin-update.list || grep -Ev '^(pumpkin|extensions)(/|$)' /tmp/pumpkin-update.list | grep -q . \
     || grep -Eq '(^|/)\.\.(/|$)' /tmp/pumpkin-update.list; then
    echo "$(date '+%F %T') update: the package is damaged or not ours, not installed" >> "$P/shelf.log"
    echo "error: update package damaged, not installed" > "$UPD.failed"   # shelf.sh shows it when it starts again
    rm -f "$UPD" "$UPD.ok" /tmp/pumpkin-update.list; return 1
  fi
  kill $PWPID 2>/dev/null
  pkill -f "lipc-wait-event -m com.lab126.powerd goingToScreenSaver" 2>/dev/null
  rm -f "$FIFO"
  [ -s /tmp/bootui.pid ] && kill $(cat /tmp/bootui.pid) 2>/dev/null
  {
    echo "cd '$(dirname "$P")'"
    # Diskette installs, with the bootui of the new package (the old one may not know -u); the bar follows
    # the files unpacked, counted against the list
    echo "D=; [ -e '$P/vfs/app_card/PALM/dark' ] && D=-d"
    echo "rm -f /tmp/pumpkin-update.pct; echo 0 > /tmp/pumpkin-update.pct"
    echo "if tar xzf '$UPD' -O pumpkin/bin/bootui > /tmp/bootui-update 2>/dev/null && [ -s /tmp/bootui-update ]; then"
    echo "  chmod +x /tmp/bootui-update; /tmp/bootui-update \$D -u \"\$(tar xzf '$UPD' -O pumpkin/VERSION 2>/dev/null)\" /tmp/pumpkin-update.pct & UI=\$!"
    echo "fi"
    echo "UPD='$UPD' P='$P'"
    # Unpacked beside pumpkin/ first (same drive); only a package that unpacked whole (tar's own status) is moved
    # into place, file by file: pumpkin/ holds your data and extensions/ other KUAL extensions, so they are
    # merged, never replaced. run.sh and VERSION go last: when anything fails, the old run.sh starts again with
    # the old number, and System offers the update again.
    cat <<'EOF'
R=$(dirname "$P"); N=$R/pumpkin-update.new; L=/tmp/pumpkin-update.list; ok=
log() { echo "$(date '+%F %T') update: $*" >> "$P/shelf.log"; }
rm -rf "$N" /tmp/pumpkin-update.rc
if mkdir -p "$N"; then
  { tar xzvf "$UPD" -C "$N"; echo $? > /tmp/pumpkin-update.rc; } | awk -v t="$(wc -l < "$L")" '{ if (++n % 20 == 0 && t > 0) { print int(n * 99 / t) > "/tmp/pumpkin-update.pct"; close("/tmp/pumpkin-update.pct") } }'
  [ "$(cat /tmp/pumpkin-update.rc 2>/dev/null)" = 0 ] && [ -s "$N/pumpkin/run.sh" ] && [ -s "$N/pumpkin/VERSION" ] && ok=1
fi
[ -n "$ok" ] || log "unpacking failed (tar $(cat /tmp/pumpkin-update.rc 2>/dev/null)), nothing changed"
# a package whose scripts don't even parse never replaces a working one
[ -n "$ok" ] && { sh -n "$N/pumpkin/run.sh" && { [ ! -f "$N/pumpkin/rollback.sh" ] || sh -n "$N/pumpkin/rollback.sh"; } || { log "the new run.sh is broken, nothing changed"; ok=; }; }
if [ -n "$ok" ]; then
  # what gets replaced is kept until the new version has run (rollback.sh); your data under vfs/ is not part of it
  O=$R/pumpkin-update.old; rm -rf "$O" "$P/update.trial"
  (cd "$N" && find . ! -type d) | grep -v '^\./pumpkin/vfs/' | while IFS= read -r f; do
    [ -f "$R/$f" ] || continue
    mkdir -p "$O/${f%/*}" && cp "$R/$f" "$O/$f" || exit 1
  done || { log "no room to keep the old version, nothing changed"; ok=; rm -rf "$O"; }
fi
if [ -n "$ok" ]; then
  (cd "$N" && find . -type d) | while IFS= read -r d; do mkdir -p "$R/$d"; done
  { (cd "$N" && find . ! -type d) | grep -vx -e ./pumpkin/run.sh -e ./pumpkin/VERSION; echo ./pumpkin/run.sh; echo ./pumpkin/VERSION; } > "$L.files"
  while IFS= read -r f; do mv -f "$N/$f" "$R/$f" || { log "could not move $f into place, the old run.sh and VERSION stay"; ok=; break; }; done < "$L.files"
fi
if [ -n "$ok" ]; then log "installed $(cat "$P/VERSION")"; [ -f "$P/rollback.sh" ] && echo "$(cat "$P/VERSION") 0" > "$P/update.trial"
else echo "error: update could not be unpacked" > "$UPD.failed"; fi
rm -rf "$N" "$L" "$L.files" /tmp/pumpkin-update.rc
EOF
    echo "echo 100 > /tmp/pumpkin-update.pct; [ -n \"\$UI\" ] && wait \$UI"
    echo "rm -f '$UPD' '$UPD.ok' /tmp/bootui-update /tmp/pumpkin-update.pct"
    echo "PUMPKIN_UPDATED=1 exec sh '$P/run.sh'"
  } > /tmp/pumpkin-update.sh
  trap - EXIT INT TERM
  export PUMPKIN_KODIR="$KODIR"
  exec sh /tmp/pumpkin-update.sh
}

if encrypted && [ ! -s "$KEY" ]; then vault_unlock || exit 0; fi

# the version on trial did not start: the old files are back (trial_back), start them as after an update
do_rollback() {
  trial_back || return 1
  kill $PWPID 2>/dev/null
  pkill -f "lipc-wait-event -m com.lab126.powerd goingToScreenSaver" 2>/dev/null
  rm -f "$FIFO"
  trap - EXIT INT TERM
  export PUMPKIN_KODIR="$KODIR"
  PUMPKIN_UPDATED=1 exec sh "$P/run.sh"
}

while :; do
  # where Palm OS runs: pumpkin/ itself, or the unlocked copy in RAM
  encrypted && vault_rundir   # also after an update in place, which brings new helpers the RAM folder lacks
  encrypted || vault_packs_home   # dictionary and map packs left in pumpkin/packs (encryption turned off or not turned on): back into vfs
  if encrypted; then cd "$RUN"; unset NC_CONF SYNC_CONF; export ACC_DIR="$RUN/vfs/accounts" SYNC_OLD="$RUN/vfs/nextcloud.conf" SYNC_NEW="$RUN/vfs/sync.conf"; else cd "$P"; unset NC_CONF SYNC_CONF ACC_DIR SYNC_OLD SYNC_NEW; fi   # plain: the helpers find sync.conf (or the old nextcloud.conf) themselves
  # encrypted: dict.sh and maps.sh make and keep their packs on the drive, outside the vault (vault.sh, vault_packs_link)
  if encrypted; then export PALM_PACKS="$P/packs"; else unset PALM_PACKS; fi
  mkdir -p vfs/app_card/PALM/Security
  if encrypted; then touch vfs/app_card/PALM/Security/encrypted; else rm -f vfs/app_card/PALM/Security/encrypted; fi
  # up to 1.6 the Bluetooth bridge used the folder PALM/Keyboard; the drive takes no difference in capitals, so it was in the
  # way of the keyboard layout setting (PALM/keyboard). It held passing state only; it is PALM/BtState now.
  if [ -d vfs/app_card/PALM/Keyboard ]; then
    for f in state request active findmy.msg; do rm -f "vfs/app_card/PALM/Keyboard/$f"; done
    rmdir vfs/app_card/PALM/Keyboard 2>/dev/null
  fi
  # the dock in one row is the default: set once, unless the full screen dock or the left hand was chosen (one row has
  # no left-handed form). After that System > Dock buttons > Width decides.
  if [ ! -e vfs/app_card/PALM/dockrow.default ]; then
    [ -e vfs/app_card/PALM/dockfull ] || [ -e vfs/app_card/PALM/lefthand ] || : > vfs/app_card/PALM/dockrow
    : > vfs/app_card/PALM/dockrow.default
  fi
  # the radio off (the Kindle's flight mode) though you did not choose flight mode: Palm OS or the Kindle ended while
  # the power mode or a quiet hour had it off. Switched on before the helpers start (power.sh heal; see docs/POWER.md).
  sh ./power.sh heal start
  HEALED=1
  # the device (device.sh, docs/DEVICES.md): DEV_* for the helpers, PALM/System/caps for System. Read line by line,
  # never run as code: whatever device.sh does, each helper keeps its old value when a DEV_ value is missing
  while IFS='=' read -r k v; do case $k in DEV_*[!A-Z0-9_]*) ;; DEV_?*) export "$k=$v" ;; esac; done <<DEVEOF
$( [ -r ./device.sh ] && sh ./device.sh env 2>/dev/null )
DEVEOF
  # once: what the hardware is, for adding a device (in the background; it waits at most 10 s for lipc)
  [ -r ./device.sh ] && [ ! -s vfs/app_card/PALM/System/hardware ] && { sh ./device.sh report </dev/null >/dev/null 2>&1 & }
  # current front light level (0..24) for Home's Brightness, which writes PALM/light to change it (libkindle applies)
  lipc-get-prop com.lab126.powerd flIntensity > vfs/app_card/PALM/light_now 2>/dev/null && cp vfs/app_card/PALM/light_now vfs/app_card/PALM/light
  # the warm light (0..24), only where powerd has it (a Paperwhite 12th gen: currentAmberLevel); System's "Warm light" tile writes PALM/warm
  w=$(lipc-get-prop com.lab126.powerd currentAmberLevel 2>/dev/null)
  case $w in ''|*[!0-9]*) rm -f vfs/app_card/PALM/warm_now vfs/app_card/PALM/warm ;; *) echo "$w" > vfs/app_card/PALM/warm_now; cp vfs/app_card/PALM/warm_now vfs/app_card/PALM/warm ;; esac
  # Kindle programs for Home's "Kindle" category (Home writes PALM/Kindle/launch to open one after Palm OS closes)
  # 0.20 moved these apps to Shelf: drop the copies an older package left, so Palm OS doesn't install
  # them again at every start (apps already installed stay; Shelf can remove them)
  for f in T2048.prc FourRow.prc LightsOut.prc MineHunt.prc puzzles.prc vexed-hires.prc Mainhattan.prc Synergy.prc \
           Expense.prc Deck.prc Claude.prc Create.prc Departures.prc Phone.prc Music.prc Nextcloud.prc Highlights.prc "Classic Levels.pdb" "Classic II Levels.pdb" \
           "Childrens Pack.pdb" "Variety Pack.pdb"; do rm -f "vfs/app_install/$f"; done
  # Apps that come with the package but can be removed (Calc, Clock, Note Pad, Emergency, Graffiti, Reader):
  # bundled/ holds them; each is put in app_install once, and its name goes in bundled.done. What you remove
  # stays removed, also after an update; Shelf has them all to install again.
  mkdir -p vfs/app_install
  for f in "$P"/bundled/*.prc; do
    [ -f "$f" ] || continue; b=${f##*/}
    if grep -qxF "$b" "$P/bundled.done" 2>/dev/null; then rm -f "$P/vfs/app_install/$b"
    else cp "$f" "$P/vfs/app_install/$b" && echo "$b" >> "$P/bundled.done"; fi
  done
  # books that come with it (the user's guide, a Markdown file Reader shows, and its pictures in <name>_files): kept in
  # /mnt/us/books the way the package has them, so an update brings the new guide; only a changed file is written
  for f in "$P"/bundled/*.md "$P"/bundled/*.epub; do
    [ -f "$f" ] || continue; b=${f##*/}
    mkdir -p /mnt/us/books 2>/dev/null
    cmp -s "$f" "/mnt/us/books/$b" 2>/dev/null || cp "$f" "/mnt/us/books/$b" 2>/dev/null
    if [ -d "$P/bundled/${b%.*}_files" ]; then
      mkdir -p "/mnt/us/books/${b%.*}_files" 2>/dev/null
      for g in "$P/bundled/${b%.*}_files"/*; do
        [ -f "$g" ] || continue
        cmp -s "$g" "/mnt/us/books/${b%.*}_files/${g##*/}" 2>/dev/null || cp "$g" "/mnt/us/books/${b%.*}_files/${g##*/}" 2>/dev/null
      done
    fi
  done
  # apps kept on the drive with encryption (vault.sh, docs/ENCRYPTION.md): now that app_install is filled, before Palm OS installs from it
  if encrypted; then vault_apps_link; else vault_apps_home; fi
  mkdir -p vfs/app_card/PALM/Kindle
  rm -f vfs/app_card/PALM/Kindle/launch
  rm -f vfs/app_card/PALM/Update/go   # a "close Palm OS" note nobody acted on would close this run later
  {
    [ -x "$(ko_dir)/koreader.sh" ] && echo "KOReader|koreader"
    kual_installed && echo "KUAL|kual"
    [ -x "$GB" ] && echo "Game Boy|gameboy"
    echo "Kindle|home"
  } > vfs/app_card/PALM/Kindle/programs
  ( k=0; while :; do [ $((k % 10)) = 0 ] && battery; network; k=$((k + 1))   # every 20 s: plugging in shows soon
      if [ -f vfs/app_card/PALM/netwatch ]; then pause 2; else k=0; pause 20; fi; done ) &
  BTPID=$!
  rm -f vfs/app_card/PALM/asleep vfs/app_card/PALM/fast   # fast: an app that did not end properly
  # power saving (Home menu): let the Kindle sleep while locked (PALM/asleep, written by Lock), keep it awake
  # while in use. Set again and again: something else may change it. pumpkin/deepsleep lets it sleep always.
  ( [ -e "$P/deepsleep" ] && exit 0
    while :; do
      if [ -e vfs/app_card/PALM/powersave ]; then
        # an alarm that is set keeps the Kindle awake: waking it from sleep for the alarm is not built yet
        if [ -e vfs/app_card/PALM/asleep ] && [ ! -s vfs/app_card/PALM/Alarm/set ] && [ ! -e vfs/app_card/PALM/Alarm/ringing ] && [ ! -e vfs/app_card/PALM/Offgrid/awake ]; then want=0; else want=1; fi
        # only when it differs: every write starts powerd's sleep timer again, so it would never run out
        [ "$(lipc-get-prop com.lab126.powerd preventScreenSaver 2>/dev/null)" = "$want" ] ||
          lipc-set-prop com.lab126.powerd preventScreenSaver $want 2>/dev/null
        was=1
      elif [ -n "$was" ]; then
        lipc-set-prop com.lab126.powerd preventScreenSaver 1 2>/dev/null; was=
      fi
      pause 2
    done ) &
  PSPID=$!
  # the front light off while locked, and back on unlock: libkindle's own command for this fails to start on some
  # Kindles. Once per lock, so that an alarm may still light the screen.
  ( dark= was= lost=0
    while :; do
      if [ -e vfs/app_card/PALM/asleep ]; then
        if [ -z "$dark" ] && [ ! -e vfs/app_card/PALM/Alarm/ringing ]; then
          was=$(cat /tmp/pumpkin_dimsave 2>/dev/null || lipc-get-prop com.lab126.powerd flIntensity 2>/dev/null)
          lipc-set-prop com.lab126.powerd flIntensity 0 2>/dev/null
          dark=1
        fi
      elif [ -n "$dark" ]; then
        [ "$(lipc-get-prop com.lab126.powerd flIntensity 2>/dev/null)" = 0 ] && [ "${was:-0}" -gt 0 ] &&
          lipc-set-prop com.lab126.powerd flIntensity "$was" 2>/dev/null
        dark=
      elif [ ! -e vfs/app_card/PALM/Alarm/ringing ]; then   # (an alarm blinks the light itself)
        # a command that got lost (lock and unlock in quick succession on a busy Kindle): unlocked, Palm OS wants
        # light, the Kindle has none. Looked at every few seconds; twice in a row, then set it again.
        lost=$((lost + 1))
        if [ $((lost % 4)) = 0 ]; then
          want=$(cat vfs/app_card/PALM/light 2>/dev/null)
          if [ "${want:-0}" -gt 0 ] 2>/dev/null && [ "$(lipc-get-prop com.lab126.powerd flIntensity 2>/dev/null)" = 0 ]; then
            if [ $lost -ge 8 ]; then lipc-set-prop com.lab126.powerd flIntensity "$want" 2>/dev/null; lost=0; fi
          else lost=0; fi
        fi
      fi
      pause 1
    done ) &
  LIGHTPID=$!
  # Nextcloud sync helper (waits for the Nextcloud app's "Sync now")
  ./ncsync.sh &
  NCPID=$!
  # weather for the lock screen (only once a place is set in Home > Menu > Weather...)
  ./weather.sh &
  WXPID=$!
  # Shelf: more apps from the repository (waits for the Shelf app's requests)
  ./shelf.sh &
  [ -f ./tailscale.sh ] && { sh ./tailscale.sh boot >> ./shelf.log 2>&1 & }
  SHPID=$!
  # Home Control (Home Assistant): only works while that app is open and homeassistant.conf exists
  ./ha.sh &
  HAPID=$!
  # the smart home layer (Listen: At home): only works while that page is open
  ./smarthome.sh &
  SHOMEPID=$!
  # Accounts: checks and stores the accounts (/mnt/us/accounts); waits for the app's requests
  ./accounts.sh &
  ACCPID=$!
  # Create: asks an AI (an account with the use "ai", or the Claude bridge) for an app (PALM/Create)
  ./create.sh &
  CRPID=$!
  # System > Bluetooth > Keyboard: pairs a keyboard through kindle-hid-passthrough, if that is installed
  rm -f /tmp/kbt.failed   # our Bluetooth program gets another try with every start
  ./keyboard.sh &
  KBPID=$!
  sh ./mac.sh >/dev/null 2>&1 &   # the Mac app's emulator
  MACPID=$!
  # your own helpers, not part of Palm OS: every local-*.sh next to this script starts and ends with it
  for l in ./local-*.sh; do [ -f "$l" ] && sh "$l" & done
  # System > Connections > Screen in browser: off until switched on there
  [ -x bin/pumpkin-screen ] && { ./screen.sh & SCPID=$!; }
  [ -x bin/pumpkin-games ] && { ./games.sh & GMPID=$!; }   # the games table: off until the Games app switches it on
  # News (FreshRSS / Miniflux): waits for the app's requests
  ./rss.sh &
  RSPID=$!
  ./mpd.sh &
  MPPID=$!
  # Mastodon: waits for the app's requests; the account stays in /mnt/us/mastodon.conf
  ./mastodon.sh &
  MDPID=$!
  # Bluesky: waits for the app's requests; the account is one of the Accounts app
  ./bluesky.sh &
  # Read later: Wallabag articles as files for Reader, on request (PALM/ReadLater)
  ./readlater.sh &
  # Mesh: the link to a Meshtastic or MeshCore node, while that app is in use (PALM/Mesh)
  ./mesh.sh &
  # Chat: XMPP, Matrix and bitchat places, while that app is open (PALM/Chat)
  ./chat.sh &
  # Offgrid: the safety timer's alarm and the barometer log with the app closed or the screen locked (PALM/Offgrid)
  ./offgrid.sh &
  # Offgrid's map packs: the catalog, downloads over Wi-Fi and removal, on request (PALM/Offgrid/mapreq)
  ./maps.sh &
  # Dict's dictionaries: the catalog, downloads and building them (dict.sh)
  ./dict.sh &
  # Offgrid's bike routes: bin/route on a map pack's graph, on request (PALM/Offgrid/routereq)
  ./route.sh &
  # Listen: radio search, podcasts and their Nextcloud sync, on request (PALM/Listen)
  ./listen.sh &
  # Mail: IMAP and SMTP through curl, waits for the app's requests (PALM/Mail); the account stays in /mnt/us/mail.conf and mail.netrc
  ./mail.sh &
  MLPID=$!
  # Departures: trains from where you are to your places (PALM/Departures)
  ./departures.sh &
  DPPID=$!
  # Wiki: Wikipedia and Wikivoyage, kept for reading offline (PALM/Wiki)
  ./wiki.sh &
  WKPID=$!
  # Highlights: what was marked in books here, and the looked-up words (only read), for that app
  ./highlights.sh &
  HLPID=$!
  # Videotext: teletext pages, fetched when the app asks (PALM/Videotext)
  ./videotext.sh &
  # Web: pages cut down to their article, fetched when the app asks (PALM/Web)
  ./web.sh &
  ./wifi.sh &
  WFPID=$!
  # Wi-Fi sharing (System > Wi-Fi > Share), through the kindle-repeater extension if it is installed
  ./share.sh &
  SRPID=$!
  # Ride: the bike display for Velin on the phone (PALM/Ride)
  ./ride.sh &
  RDPID=$!
  # Reader: books on this Kindle, read where they are (PALM/Reader)
  ./books.sh &
  BKPID=$!
  # full-text search in the books: reads them while locked or charging, answers the Search app
  nice -n 19 ./booktext.sh &
  BXPID=$!
  # Monitor: writes down how busy the Kindle is, for that app (pumpkin/monitor.log)
  PLOG=$(vault_plog); export MONLOG="$PLOG"   # pumpkin.log: in the RAM disk with encryption on (vault.sh vault_plog), for monitor.sh too
  ./monitor.sh &
  MNPID=$!
  # a cable goes in: ask whether to mount the drive
  ./usb.sh &
  USPID=$!
  # Claude: talks to the Claude bridge on your computer once /mnt/us/claude.conf exists (PALM/Claude)
  ./claude.sh &
  CLPID=$!
  # the Clock app's alarm: blinks the front light and beeps over Bluetooth
  ./alarm.sh &
  ALPID=$!
  # Settings > Quiet hour: Wi-Fi off for a while (PALM/quiet holds the end), back on afterwards
  ./quiet.sh &
  # Settings > Power mode: Wi-Fi off while locked (Balanced after 2 minutes, Saver and Maximum at once)
  ./power.sh &
  QTPID=$!
  # sound over Bluetooth: music, radio, system sounds, Bluetooth pairing (PALM/Audio)
  ./audio.sh &
  AUPID=$!
  # Bluetooth headset microphone (experimental): kernel modules, only if tools/btmic's files are in ./audio
  ./btvoice.sh load
  # Phone (experimental): SIP calls with baresip, only once /mnt/us/sip.conf exists
  ./phone.sh &
  PHPID=$!
  SVPID=
  if encrypted; then vault_saver & SVPID=$!; fi
  echo "$PWPID $BTPID $PSPID $LIGHTPID $SVPID" > "$JOBS"   # for the guard at the top, should this run end badly

  [ -f ./message.sh ] && sh ./message.sh   # a message.pdf in the documents folder becomes the last page of the intro
  rm -f vfs/app_card/PALM/Reader/reading   # "a book is open": left over from a Palm OS that did not end properly
  # start screen: a 90s self test, then a loading bar until Palm OS draws (libkindle stops it).
  # The first start after an install also asks to tap three targets (a touch test).
  BOOTARGS=
  [ -e "$P/.touchtested" ] || BOOTARGS=-t
  [ -e vfs/app_card/PALM/dark ] && BOOTARGS="$BOOTARGS -d"
  # The start question (bootui -q): START (QUIT KINDLE UI) stops it, the default (no Kindle UI glitching through, more memory),
  # START keeps the Kindle UI paused, BACK ends this run. pumpkin/start holds the chip that starts chosen, "stop" (default) or "pause",
  # and "now" after it to skip the question ("stop now" always stops, "pause now" always pauses). Asked once per run
  # (not again after an update or an encryption change), and not when KUAL asked for "stop the Kindle UI" already.
  rm -f /tmp/bootui.choice
  if [ -z "$ASKED" ] && [ "$PUMPKIN_STOPFW" != 1 ] && [ ! -f /tmp/pumpkin-fw-stopped ]; then
    ASKDEF=stop; ASKNOW=
    [ -r "$P/start" ] && read ASKDEF ASKNOW < "$P/start"
    case "$ASKDEF" in pause) ;; *) ASKDEF=stop ;; esac
    [ "$PUMPKIN_KEEPFW" = 1 ] && { ASKDEF=pause; ASKNOW=now; }   # KUAL "keep the Kindle UI paused": no question
    if [ "$ASKNOW" = now ]; then echo "$ASKDEF" > /tmp/bootui.choice; else BOOTARGS="$BOOTARGS -q $ASKDEF"; fi
  fi
  ASKED=1
  "$P/bin/bootui" $BOOTARGS && touch "$P/.touchtested"
  case "$(cat /tmp/bootui.choice 2>/dev/null)" in
    stop) killall -CONT cvm awesome 2>/dev/null
          fw_stop 2>>kual.log || { echo "$(date '+%F %T') no way to stop the Kindle UI, paused instead" >> kual.log; killall -STOP cvm awesome 2>/dev/null; } ;;
    back) BACKED=1 ;;
  esac
  rm -f /tmp/bootui.choice
  ROLLBACK=
  if [ -n "$BACKED" ]; then :
  elif trial_start; then ROLLBACK=1   # two starts with the new version never got through
  else
    trial_watch
    run_pumpkin "$PLOG" -d 1 -f "$PLOG" -s libscriptlua ./script/pumpkin_kindle.lua "$@"
    trial_end $? "$PLOG" && ROLLBACK=1
  fi

  kill $NCPID $WXPID $SHPID $HAPID $SHOMEPID $ACCPID $RSPID $MPPID $MDPID $MLPID $CLPID $AUPID $PHPID $BTPID $SVPID $PSPID $LIGHTPID $ALPID $QTPID $DPPID $WKPID $HLPID $WFPID $SRPID $RDPID $BKPID $BXPID $MNPID $USPID $CRPID $KBPID 2>/dev/null
  [ -n "${MACPID:-}" ] && { kill "$MACPID" 2>/dev/null; wait "$MACPID" 2>/dev/null; }   # the Mac closes its disk first
  pkill -f ncsync.sh 2>/dev/null
  pkill -f weather.sh 2>/dev/null
  pkill -f alarm.sh 2>/dev/null
  pkill -f quiet.sh 2>/dev/null
  pkill -f power.sh 2>/dev/null
  sh ./power.sh heal exit   # the Kindle is not left in flight mode when Palm OS ends, unless you chose flight mode
  pkill btmusic 2>/dev/null
  pkill -f shelf.sh 2>/dev/null
  pkill -f ha.sh 2>/dev/null
  pkill -f smarthome.sh 2>/dev/null
  pkill -f accounts.sh 2>/dev/null
  pkill -f create.sh 2>/dev/null
  pkill -f keyboard.sh 2>/dev/null
  pkill -f kbt.sh 2>/dev/null
  [ -s /tmp/kbt.pid ] && kill "$(cat /tmp/kbt.pid)" 2>/dev/null
  pkill -f '\./local-[^ /]*\.sh' 2>/dev/null
  [ -n "${SCPID:-}" ] && { kill "$SCPID" 2>/dev/null; sleep 3; }   # it shuts its server and the firewall door
  [ -n "${GMPID:-}" ] && { kill "$GMPID" 2>/dev/null; sleep 1; }   # likewise
  pkill -x pumpkin-screen 2>/dev/null
  pkill -f rss.sh 2>/dev/null
  pkill -f mpd.sh 2>/dev/null
  pkill -f mastodon.sh 2>/dev/null
  pkill -f bluesky.sh 2>/dev/null
  pkill -f readlater.sh 2>/dev/null
  pkill -f kaivo.sh 2>/dev/null
  pkill -f offgrid.sh 2>/dev/null
  pkill -f maps.sh 2>/dev/null
  pkill -f dict.sh 2>/dev/null
  pkill -f route.sh 2>/dev/null
  pkill -f listen.sh 2>/dev/null
  pkill -f mail.sh 2>/dev/null
  pkill -f departures.sh 2>/dev/null
  pkill -f wiki.sh 2>/dev/null
  pkill -f highlights.sh 2>/dev/null
  pkill -f videotext.sh 2>/dev/null
  pkill -f "\./web\.sh" 2>/dev/null
  pkill -f mesh.sh 2>/dev/null
  pkill -f chat.sh 2>/dev/null; pkill -x pumpkin-chat 2>/dev/null; pkill -x pumpkin-bitchat 2>/dev/null
  pkill -f wifi.sh 2>/dev/null
  pkill -f share.sh 2>/dev/null
  pkill -f ride.sh 2>/dev/null
  pkill -f books.sh 2>/dev/null
  pkill -f booktext.sh 2>/dev/null
  pkill -f monitor.sh 2>/dev/null
  pkill -f claude.sh 2>/dev/null
  pkill -f phone.sh 2>/dev/null; pkill baresip 2>/dev/null; pkill -f btvoice.sh 2>/dev/null
  pkill -f audio.sh 2>/dev/null; stop_sound
  LAUNCH=$(cat vfs/app_card/PALM/Kindle/launch 2>/dev/null); rm -f vfs/app_card/PALM/Kindle/launch
  encrypted && vault_seal
  [ -n "$ROLLBACK" ] && do_rollback
  [ -n "$BACKED" ] && break   # BACK on the start screen: the Kindle comes back (cleanup)
  # System > Reset OS (reset.sh): after the passphrase, everything you made goes; 2 = the passphrase was cancelled, nothing changed
  case "$LAUNCH" in reset|reset-all) . "$P/reset.sh"; do_reset "$LAUNCH"; [ $? = 2 ] && break; continue ;; esac
  if [ "$LAUNCH" = update ]; then do_update; continue; fi   # back to Palm OS when there is nothing to install
  # Home asked to turn encryption on, change the passphrase or turn it off: do it, then start Palm OS again
  vault_request "$(pwd)/vfs" || break
done
