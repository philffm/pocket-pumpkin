#!/bin/sh
# device.sh: which device Palm OS runs on, and what it has. Reads only; writes nothing but the two files below.
# The values come from devices/<model>.conf ("key value" lines, docs/DEVICES.md); devices/generic.conf when the
# model is not known. Every helper that uses a value keeps its old one as the default, so a missing or failing
# device.sh changes nothing.
#   . ./device.sh         defines and exports DEV_* (DEV_MODEL, DEV_NAME, DEV_MATCH and one per key of the conf)
#   sh device.sh show     prints what was found and the values
#   sh device.sh env      DEV_X=value lines for run.sh, and writes PALM/System/caps
#   sh device.sh caps     writes PALM/System/caps only ("name 0|1" lines; none for the generic device)
#   sh device.sh report   writes PALM/System/hardware: facts a new device can be added from. No serial number,
#                         no MAC address, no network or Bluetooth device names
# The model, first that answers: $DEVICE (tests), PALM/device (one word, your choice), a serial_prefix of a conf,
# the screen library's name for it (fbink_name) in an earlier log, the match_* fingerprint of a conf, else generic.
# Tests (tools/device_test.sh): DEV_ROOT (put in front of /sys, /proc, /etc, /lib), DEV_PALM, DEV_CONFDIR, DEV_LOGDIR,
# DEV_WAIT (seconds a lipc call may take).
# Every name here starts with dev_ or DEV_: run.sh may source it.

case ${0##*/} in device.sh) dev_here=$(dirname "$0");; *) dev_here=.;; esac
dev_root=${DEV_ROOT:-}
dev_confdir=${DEV_CONFDIR:-${PUMPKIN_HOME:-$dev_here}/devices}
dev_palm=${DEV_PALM:-$dev_here/vfs/app_card/PALM}
dev_logdir=${DEV_LOGDIR:-${PUMPKIN_HOME:-$dev_here}}

dev_rd() { dev_v=; { IFS= read -r dev_v; } 2>/dev/null < "$1" || dev_v=; }   # first line of a file, or nothing
dev_name_ok() { case $1 in ''|*[!a-z0-9_-]*) return 1;; esac; [ -r "$dev_confdir/$1.conf" ]; }
dev_conf_get() {   # $1 conf file, $2 key: every value of that key, one per line
  awk -v k="$2" '{ sub(/^[ \t]+/, "") } /^#/ { next } { sub(/[ \t]+#.*$/, ""); sub(/[ \t]+$/, "") }
    $1 == k { sub(/^[^ \t]+[ \t]*/, ""); if ($0 != "") print }' "$1" 2>/dev/null
}

dev_panel_is() {   # $1 "WxH": the frame buffer is that size, either way up (virtual_size may be taller: buffers)
  dev_w=${1%x*} dev_h=${1#*x}
  dev_rd "$dev_root/sys/class/graphics/fb0/modes"
  case $dev_v in *"${dev_w}x$dev_h"*|*"${dev_h}x$dev_w"*) return 0;; esac
  dev_rd "$dev_root/sys/class/graphics/fb0/virtual_size"
  dev_a=${dev_v%%,*} dev_b=${dev_v#*,}
  case $dev_a$dev_b in ''|*[!0-9]*) return 1;; esac
  { [ "$dev_a" = "$dev_w" ] && [ "$dev_b" -ge "$dev_h" ]; } || { [ "$dev_a" = "$dev_h" ] && [ "$dev_b" -ge "$dev_w" ]; }
}

dev_detect() {   # DEV_MODEL and how it was found (DEV_MATCH)
  DEV_MODEL= DEV_MATCH=
  if dev_name_ok "$DEVICE"; then DEV_MODEL=$DEVICE DEV_MATCH=env; return; fi
  dev_rd "$dev_palm/device"; dev_v=${dev_v%% *}
  if dev_name_ok "$dev_v"; then DEV_MODEL=$dev_v DEV_MATCH=override; return; fi
  dev_rd "$dev_root/proc/usid"; dev_s=$dev_v dev_v=   # the serial number: compared here, kept nowhere
  for dev_c in "$dev_confdir"/*.conf; do
    [ -r "$dev_c" ] && [ -n "$dev_s" ] || break
    for dev_p in $(dev_conf_get "$dev_c" serial_prefix); do
      case $dev_s in "$dev_p"*) dev_s= DEV_MODEL=$(basename "$dev_c" .conf) DEV_MATCH=serial; return;; esac
    done
  done
  dev_s=
  for dev_c in "$dev_confdir"/*.conf; do   # the screen library names the device in the log of an earlier start
    [ -r "$dev_c" ] || continue
    dev_n=$(dev_conf_get "$dev_c" fbink_name | head -n 1)
    [ -n "$dev_n" ] || continue
    for dev_l in pumpkin.log kual.log previous-kual.log; do
      if [ -r "$dev_logdir/$dev_l" ] && head -n 300 "$dev_logdir/$dev_l" 2>/dev/null | grep -qF "$dev_n"; then   # said at the start
        DEV_MODEL=$(basename "$dev_c" .conf) DEV_MATCH=fbink; return
      fi
    done
  done
  for dev_c in "$dev_confdir"/*.conf; do   # a fingerprint: every match_ key of a conf holds (a guess, docs/DEVICES.md)
    [ -r "$dev_c" ] || continue
    dev_b=$(dev_conf_get "$dev_c" match_battery | head -n 1); dev_p=$(dev_conf_get "$dev_c" match_panel | head -n 1)
    [ -n "$dev_b$dev_p" ] || continue
    [ -z "$dev_b" ] || [ -d "$dev_root/sys/class/power_supply/$dev_b" ] || continue
    [ -z "$dev_p" ] || dev_panel_is "$dev_p" || continue
    DEV_MODEL=$(basename "$dev_c" .conf) DEV_MATCH=fingerprint; return
  done
  DEV_MODEL=generic DEV_MATCH=none
}

dev_keys=
dev_load() {   # DEV_<KEY> for every key of the chosen conf (the first value where a key comes more than once)
  dev_detect
  dev_f=$dev_confdir/$DEV_MODEL.conf
  [ -r "$dev_f" ] || { DEV_MODEL=generic; dev_f=$dev_confdir/generic.conf; }
  dev_keys=
  dev_t=$(awk '{ sub(/^[ \t]+/, "") } /^#/ { next } { sub(/[ \t]+#.*$/, ""); sub(/[ \t]+$/, "") }
    $1 ~ /^[a-z][a-z0-9_]*$/ && !($1 in seen) { seen[$1] = 1; k = toupper($1); sub(/^[^ \t]+[ \t]*/, ""); print k "\t" $0 }' "$dev_f" 2>/dev/null)
  dev_nl='
'
  dev_ifs=$IFS
  IFS=$dev_nl
  for dev_l in $dev_t; do
    dev_k=${dev_l%%	*} dev_val=${dev_l#*	}
    case $dev_k in ''|*[!A-Z0-9_]*|MODEL|MATCH|ROOT|PALM|CONFDIR|LOGDIR|WAIT) continue;; esac   # names device.sh keeps for itself
    eval "DEV_$dev_k=\$dev_val"
    export "DEV_$dev_k"
    [ $dev_k = NAME ] || dev_keys="$dev_keys $dev_k"
  done
  IFS=$dev_ifs
  [ -n "$DEV_NAME" ] || DEV_NAME=$DEV_MODEL
  export DEV_MODEL DEV_MATCH DEV_NAME
}

dev_caps() {   # PALM/System/caps; none for the generic device, so nothing is hidden where nothing is known
  if [ "$DEV_MODEL" = generic ]; then rm -f "$dev_palm/System/caps" "$dev_palm/System/inset"; return 0; fi
  mkdir -p "$dev_palm/System" 2>/dev/null || return 1
  # PALM/System/inset "right bottom": pixels of the frame buffer the glass does not show (screen_inset, or the frame buffer minus panel_width x
  # panel_height when the conf gives both); libkindle draws into the visible part only. No file: the whole frame buffer, as before.
  dev_i=$(dev_conf_get "$dev_confdir/$DEV_MODEL.conf" screen_inset | head -n 1)
  case $dev_i in [0-9]*" "[0-9]*) ;; *) dev_i=;; esac
  case $dev_i in *[!0-9\ ]*) dev_i=;; esac
  if [ -n "$dev_i" ]; then echo "$dev_i" > "$dev_palm/System/inset"; else rm -f "$dev_palm/System/inset"; fi
  for dev_c in bluetooth:BLUETOOTH frontlight:FRONTLIGHT warmlight:WARM_LIGHT color:COLOR touch:TOUCH \
               battery_current:BATTERY_CURRENT usb_wet:USB_WET adc:ADC accel:ACCEL uwb:UWB; do
    eval "dev_v=\${DEV_HAS_${dev_c#*:}:-}"
    case $dev_v in 0|1) echo "${dev_c%%:*} $dev_v";; esac   # a capability the conf doesn't know: no line, shown
  done > "$dev_palm/System/caps.tmp" && mv "$dev_palm/System/caps.tmp" "$dev_palm/System/caps"
}

dev_env() {
  for dev_k in MODEL MATCH NAME $dev_keys; do eval "printf 'DEV_%s=%s\n' \"\$dev_k\" \"\$DEV_$dev_k\""; done
}

dev_try() {   # a command that may hang (lipc): its status, or 124 after DEV_WAIT seconds; its output is dropped
  "$@" >/dev/null 2>&1 &
  dev_pid=$! dev_i=0
  while kill -0 $dev_pid 2>/dev/null; do
    dev_i=$((dev_i + 1))
    [ $dev_i -gt "${DEV_WAIT:-10}" ] && { kill $dev_pid 2>/dev/null; wait $dev_pid 2>/dev/null; return 124; }
    sleep 1
  done
  wait $dev_pid
}

dev_report() {   # PALM/System/hardware
  mkdir -p "$dev_palm/System" 2>/dev/null || return 1
  dev_rd "$dev_root/proc/usid"; dev_s=$dev_v   # only to take it out again, should a value below carry it
  case $dev_s in *[!A-Za-z0-9]*|?|??|???|????|?????) dev_s=;; esac
  {
    echo "model $DEV_MODEL"
    echo "match $DEV_MATCH"
    echo "name $DEV_NAME"
    dev_rd "$dev_root/etc/prettyversion.txt"; [ -n "$dev_v" ] || dev_rd "$dev_root/etc/version.txt"
    echo "firmware ${dev_v:-unknown}"
    if [ -z "$dev_root" ]; then echo "kernel $(uname -r 2>/dev/null)"; echo "arch $(uname -m 2>/dev/null)"; fi
    echo "cpu_hardware $(sed -n 's/^Hardware[^:]*: *//p' "$dev_root/proc/cpuinfo" 2>/dev/null | head -n 1)"
    echo "cpu_count $(grep -c '^processor' "$dev_root/proc/cpuinfo" 2>/dev/null)"
    echo "mem_total_kb $(awk '/^MemTotal:/ { print $2 }' "$dev_root/proc/meminfo" 2>/dev/null)"
    for dev_k in virtual_size bits_per_pixel rotate stride name modes; do
      dev_rd "$dev_root/sys/class/graphics/fb0/$dev_k"; echo "fb_$dev_k $dev_v"
    done
    for dev_k in model compatible; do   # the device tree's own words for the board
      [ -r "$dev_root/proc/device-tree/$dev_k" ] && echo "dt_$dev_k $(tr '\0' ' ' < "$dev_root/proc/device-tree/$dev_k" 2>/dev/null)"
    done
    for dev_k in $dev_keys; do   # the paths the conf names: there or not
      case $dev_k in *_DIR) eval "dev_p=\$DEV_$dev_k"
        [ -n "$dev_p" ] && { if [ -e "$dev_root$dev_p" ]; then echo "path $dev_p found"; else echo "path $dev_p missing"; fi; };; esac
    done
    # input devices by name, only the built-in ones (I2C 0018, the board itself 0019): a keyboard or headset, also one
    # a Bluetooth program passes on over USB (0003) or a virtual bus (0006), may carry a person's name
    awk '/^I:/ { b = $2; sub(/^Bus=/, "", b) } /^N: Name=/ { n = $0; sub(/^N: Name=/, "", n); gsub(/"/, "", n)
         if (b == "0018" || b == "0019") print "input " n; else print "input (bus " b ", name left out)" }' "$dev_root/proc/bus/input/devices" 2>/dev/null
    for dev_p in "$dev_root"/sys/class/power_supply/*; do
      [ -e "$dev_p" ] || continue
      dev_rd "$dev_p/type"; echo "power_supply ${dev_p##*/} $dev_v"
    done
    for dev_p in "$dev_root"/sys/class/thermal/thermal_zone*; do
      [ -e "$dev_p" ] || continue
      dev_rd "$dev_p/type"; echo "thermal ${dev_p##*/} $dev_v"
    done
    dev_v=$(ls "$dev_root"/lib/libc-*.so 2>/dev/null | head -n 1); dev_v=${dev_v##*/libc-}; dev_v=${dev_v%.so}
    [ -n "$dev_v" ] || { [ -z "$dev_root" ] && dev_v=$(ldd --version 2>&1 | head -n 1 | sed -n 's/.* \([0-9][0-9]*\.[0-9][0-9]*\)$/\1/p'); }
    echo "glibc ${dev_v:-unknown}"
    if command -v lipc-get-prop >/dev/null 2>&1; then
      if dev_try lipc-get-prop com.lab126.powerd status; then echo "lipc works"; else echo "lipc fails"; fi
    else echo "lipc missing"; fi
    if ls "$dev_root"/sys/class/bluetooth/* >/dev/null 2>&1; then echo "bluetooth present"; else echo "bluetooth absent"; fi
    dev_rd "${PUMPKIN_HOME:-$dev_here}/VERSION"; echo "palm_os ${dev_v:-unknown}"
    echo "written $(date '+%F %T')"
  } 2>/dev/null | sed 's/[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]:[0-9A-Fa-f][0-9A-Fa-f]/(address)/g' |
    if [ -n "$dev_s" ]; then sed "s/$dev_s/(serial)/g"; else cat; fi > "$dev_palm/System/hardware.tmp" &&
    mv "$dev_palm/System/hardware.tmp" "$dev_palm/System/hardware"
  dev_s=
}

dev_load
case ${0##*/} in
  device.sh)
    case $1 in
      show) echo "model $DEV_MODEL ($DEV_MATCH)"; dev_env | sed 's/^DEV_//';;
      env) dev_caps; dev_env;;
      caps) dev_caps;;
      report) dev_caps; dev_report;;
      *) echo "usage: sh device.sh show|env|caps|report" >&2; exit 2;;
    esac;;
esac
