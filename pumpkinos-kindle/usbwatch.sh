#!/bin/sh
# usbwatch.sh <pumpkin folder>: after "Mount the drive", waits (from RAM, holding nothing on the drive) until the
# drive has gone to the computer and come back, then starts Palm OS again. Or, when it never went, until the cable
# has been out for a minute. run.sh copies it to /tmp and starts it there.
cd /
P=$1
LOG=${USBLOG:-/tmp/usb.log}
STEP=${USBSTEP:-2}
log() { echo "$(date '+%F %T') watch: $*" >> "$LOG"; }
here() { [ -r "$P/run.sh" ]; }
plugged() {
  [ -n "$USBPLUG" ] && { [ -e "$USBPLUG" ]; return; }
  for b in ${DEV_POWER_SUPPLY_DIR:-/sys/class/power_supply}/*; do
    case "$(cat "$b/type" 2>/dev/null)" in
      Battery) [ "$(cat "$b/status" 2>/dev/null)" = Charging ] && return 0 ;;
      ?*) [ "$(cat "$b/online" 2>/dev/null)" = 1 ] && return 0 ;;
    esac
  done
  [ "$(lipc-get-prop com.lab126.powerd isCharging 2>/dev/null)" = 1 ]
}
holders() {   # who still has something open on the drive, which would keep the Kindle from handing it over
  for p in /proc/[0-9]*; do
    ls -l $p/cwd $p/exe $p/fd 2>/dev/null | grep -q " ${P%/*}" && log "holds the drive: ${p##*/} $(tr '\0' ' ' < $p/cmdline 2>/dev/null)"
  done
}

sleep $STEP
holders
i=0 out=0 told=
while here; do
  if plugged; then out=0; else out=$((out + 1)); fi
  [ $out -ge 30 ] && { log "never mounted, cable out"; break; }
  i=$((i + 1))
  if [ $i = 8 ] && [ -z "$told" ] && plugged; then   # a cable that was in already may go unnoticed
    told=1; log "not mounted yet"; holders
    eips 2 2 " To mount: unplug the cable and plug it in again " >/dev/null 2>&1
  fi
  sleep $STEP
done
if ! here; then
  log "drive with the computer"
  while ! here; do sleep $STEP; done
  log "drive back"
  sleep $STEP
fi
pgrep -x pumpkin >/dev/null 2>&1 && { log "Palm OS runs already"; exit 0; }
[ -s /tmp/pumpkin-ssh ] && ! pgrep dropbear >/dev/null 2>&1 && { read -r d; read -r cmd; } < /tmp/pumpkin-ssh && (cd "$d" && $cmd)
log "starting Palm OS"
cp "$LOG" "$P/usb.log" 2>/dev/null
PUMPKIN_UPDATED=1 sh "$P/kual.sh"
