#!/bin/sh
# usb.sh: when a cable goes in, asks on top of whatever is open whether to mount the drive. Palm OS runs from that
# drive, so "Mount" closes it (launch "usb"); run.sh then hands over to usbwatch.sh, which starts Palm OS again
# once the drive is back. Started by run.sh. What it sees is logged to usb.log.
S=${USBSYS:-${DEV_POWER_SUPPLY_DIR:-/sys/class/power_supply}}   # DEV_*: device.sh, through run.sh
U=${USBUDC:-${DEV_UDC_DIR:-/sys/class/udc}}
LOG=${USBLOG:-/tmp/usb.log}
D=vfs/app_card/PALM
BOOTUI=${USBUI:-${PUMPKIN_HOME:-.}/bin/usbask}
[ "$(cat "$LOG" 2>/dev/null | wc -c)" -gt 60000 ] && mv "$LOG" "$LOG.old"
keep() { [ -n "$USBLOG" ] || cp "$LOG" "${PUMPKIN_HOME:-.}/usb.log" 2>/dev/null; }
log() { echo "$(date '+%F %T') $*" >> "$LOG"; keep; }

# Files are read with the shell's own "read": a "cat" started for each would be 15 to 20 programs a second.
rd() { RV=; { read -r RV < "$1"; } 2>/dev/null; }
# external power: a supply that isn't the battery is online, the battery charges, or powerd says so. powerd is a call
# over D-Bus, so it is asked every fifth look only and its last answer stands in between.
LIPCV=0 LK=0
plugged() {
  for b in "$S"/*; do
    [ -e "$b/type" ] || continue
    rd "$b/type"
    case "$RV" in
      Battery) rd "$b/status"; [ "$RV" = Charging ] && return 0 ;;
      ?*) rd "$b/online"; [ "$RV" = 1 ] && return 0 ;;
    esac
  done
  LK=$((LK + 1))
  if [ $LK -ge ${USBLIPC:-5} ]; then LK=0; LIPCV=$(lipc-get-prop com.lab126.powerd isCharging 2>/dev/null); fi
  [ "$LIPCV" = 1 ]
}
# everything that might tell a computer from a charger
state() {
  for b in "$S"/*; do
    printf '%s=%s/%s/%s/%s ' "${b##*/}" "$(cat "$b/type" 2>/dev/null)" "$(cat "$b/online" 2>/dev/null)" \
      "$(cat "$b/status" 2>/dev/null)" "$(cat "$b/usb_type" 2>/dev/null)"
  done
  for u in "$U"/*; do [ -e "$u/state" ] && printf 'udc:%s=%s ' "${u##*/}" "$(cat "$u/state" 2>/dev/null)"; done
  printf 'isCharging=%s drive=%s volumd=%s' "$(lipc-get-prop com.lab126.powerd isCharging 2>/dev/null)" \
    "$(grep -c ' /mnt/us ' /proc/mounts 2>/dev/null)" "$(ps 2>/dev/null | awk '/[v]olumd/ { print $3; exit }')"
}

# 0: a computer is there (the controller is configured, or the port says a data port); 1: not (yet): only power so far;
# 2: this Kindle tells neither way (no controller, no port type): then it is asked, as before
data_host() {
  seen=0
  for u in "$U"/*; do
    [ -e "$u/state" ] || continue
    seen=1; rd "$u/state"
    case "$RV" in configured|addressed|suspended) return 0 ;; esac
  done
  for b in "$S"/*; do
    [ -e "$b/usb_type" ] || continue
    rd "$b/usb_type"
    case "$RV" in *'[SDP]'*|*'[CDP]'*|*'[PD'*|SDP|CDP) return 0 ;; *'[DCP]'*|DCP) seen=1 ;; esac
  done
  [ $seen = 1 ] && return 1
  return 2
}

ask() {
  [ -x "$BOOTUI" ] || { log "no usbask"; return; }
  # the Mac full screen holds the touch screen and has Palm OS frozen: end it first, or the question cannot be answered
  pkill -x pumpkin-vmac 2>/dev/null && sleep 2
  app=$(pidof pumpkin 2>/dev/null)
  [ -n "$app" ] && kill -STOP $app
  "$BOOTUI" $([ -e $D/dark ] && echo -d) -m 2>>"$LOG"
  r=$?
  [ -n "$app" ] && kill -CONT $app
  log "asked, answer $r"
  [ $r = 0 ] || return
  mkdir -p $D/Kindle && echo usb > $D/Kindle/launch
  [ -n "$app" ] && kill $app
}

# Bedtime mode (bedtime.sh): a charger goes in at night, with the Kindle awake: offer it. Settings off (System): the file PALM/bedtime_off.
# Only between 20:00 and 4:00 (BEDHOUR: a test sets the hour), and not twice.
bedask() {
  [ -x "$BOOTUI" ] || return
  [ -e "$D/bedtime_off" ] && return
  [ -f "$D/Bedtime/end" ] && return
  hr=${BEDHOUR:-$(date +%H)}; hr=${hr#0}; hr=${hr:-0}
  [ "$hr" -ge 20 ] || [ "$hr" -lt 4 ] || return
  app=$(pidof pumpkin 2>/dev/null)
  [ -n "$app" ] && kill -STOP $app
  "$BOOTUI" $([ -e $D/dark ] && echo -d) -b 2>>"$LOG"
  r=$?
  [ -n "$app" ] && kill -CONT $app
  log "bedtime asked, answer $r"
  [ $r = 0 ] && sh "${PUMPKIN_HOME:-.}/bedtime.sh" on
}
EVPIDS=
for s in com.lab126.hal com.lab126.volumd com.lab126.powerd; do   # for the log: what the Kindle announces
  command -v lipc-wait-event >/dev/null 2>&1 || break
  ( cd / && exec lipc-wait-event -m $s '*' 2>/dev/null ) | while read -r ev; do echo "$(date '+%F %T') $s $ev" >> "$LOG"; done &
  EVPIDS=1
done
bye() {
  [ -n "$EVPIDS" ] && for s in hal volumd powerd; do pkill -f "lipc-wait-event -m com.lab126.$s \*" 2>/dev/null; done
  app=$(pidof pumpkin 2>/dev/null); [ -n "$app" ] && kill -CONT $app 2>/dev/null
  keep
  exit 0
}
trap bye TERM INT

# ask once per plugging in; a cable that is already in at the start doesn't count
if plugged; then was=1; else was=0; fi
old=$(state)
log "start plugged=$was $old"
if [ -n "$USBPOLL" ]; then pause() { sleep "$1"; }; else . "${PUMPKIN_HOME:-.}/pause.sh"; fi   # USBPOLL: a test sets its own pace
last=$was TICK=0
while :; do
  pause ${USBPOLL:-1}
  if plugged; then now=1; else now=0; fi
  TICK=$((TICK + 1))   # what the Kindle reports is written when the cable changes, and every half minute
  if [ $now != $last ] || [ $TICK -ge 30 ]; then
    TICK=0; last=$now
    new=$(state)
    [ "$new" = "$old" ] || { log "plugged=$now $new"; old=$new; }
  fi
  if [ $now = 1 ] && [ $was = 0 ] && [ -e $D/asleep ]; then   # locked: the PIN stays in charge; ask after unlocking
    [ -n "$held" ] || log "cable in while locked: asking later"
    held=1
    [ -n "$USBONCE" ] && break
    continue
  fi
  if [ $now = 1 ] && [ $was = 0 ]; then
    pause ${USBPOLL:-1}    # settle: the computer enumerates the Kindle
    log "cable in $(state)"
    host=0; w=0
    while :; do   # a computer enumerates within a second or two; a plain charger never does
      data_host; h=$?
      [ $h != 1 ] && { host=$h; break; }
      w=$((w + 1)); [ $w -ge ${USBWAIT:-6} ] && { host=1; break; }
      pause ${USBPOLL:-1}
    done
    if [ $host = 1 ]; then log "a charger, no data: not asking to mount"; bedask; else ask; fi
  fi
  if [ $now = 0 ] && [ $was = 1 ]; then sh "${PUMPKIN_HOME:-.}/bedtime.sh" off; fi   # the cable is out: Bedtime mode ends
  [ $TICK = 0 ] && sh "${PUMPKIN_HOME:-.}/bedtime.sh" check                            # or the morning came
  was=$now
  held=
  [ -n "$USBONCE" ] && [ $now = 1 ] && break
done
