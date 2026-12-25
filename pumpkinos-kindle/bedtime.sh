#!/bin/sh
# bedtime.sh on|off|check: Bedtime mode, offered by usb.sh when a charger goes in at night (docs/USING.md).
#   on:    Wi-Fi off until the morning (the Quiet hour, quiet.sh: until the alarm if one is set, else 7:00), the front
#          light off, the night stand clock (PALM/nightstand, the lock screen sideways), and the Kindle locks.
#   off:   gives back what was changed (the cable out, or the morning came). Only what this script changed.
#   check: runs "off" when the end has passed.
# What it keeps is in PALM/Bedtime: end (Unix seconds), light, stand ("none" or the old value).
D=${BEDDIR:-vfs/app_card/PALM}
B=$D/Bedtime
mkdir -p "$B" 2>/dev/null
case $1 in
  on)
    [ -f "$B/end" ] && exit 0                       # already on
    now=${BEDNOW:-$(date +%s)}
    t=$(head -n 1 "$D/Alarm/set" 2>/dev/null); t=${t%% *}
    case $t in [0-2][0-9]:[0-5][0-9]) ;; *) t=07:00 ;; esac
    h=${t%%:*}; m=${t##*:}; h=${h#0}; m=${m#0}
    sod=$(( $(date +%H | sed 's/^0//; s/^$/0/') * 3600 + $(date +%M | sed 's/^0//; s/^$/0/') * 60 ))
    [ -n "$BEDSOD" ] && sod=$BEDSOD
    delta=$(( ${h:-0} * 3600 + ${m:-0} * 60 - sod ))
    [ $delta -le 60 ] && delta=$((delta + 86400))
    end=$((now + delta))
    # a Quiet hour that is already on and longer stays as it is
    old=; [ -f "$D/quiet" ] && read -r old < "$D/quiet" 2>/dev/null
    case $old in ''|*[!0-9]*) old=0 ;; esac
    echo "$end" > "$B/end.new"
    [ "$old" -lt "$end" ] && echo "$end" > "$D/quiet"
    if [ -f "$D/nightstand" ]; then cp "$D/nightstand" "$B/stand"; else echo none > "$B/stand"; echo 1 > "$D/nightstand"; fi
    if [ -f "$D/light" ]; then cp "$D/light" "$B/light"; else echo none > "$B/light"; fi
    echo 0 > "$D/light"
    lipc-set-prop com.lab126.powerd flIntensity 0 >/dev/null 2>&1
    mv "$B/end.new" "$B/end"
    [ -e "$D/asleep" ] || lipc-set-prop com.lab126.powerd powerButton 1 >/dev/null 2>&1   # lock: the clock shows
    ;;
  off)
    [ -f "$B/end" ] || exit 0
    read -r end < "$B/end" 2>/dev/null
    read -r q < "$D/quiet" 2>/dev/null
    [ "$q" = "$end" ] && rm -f "$D/quiet"           # ours; a Quiet hour you set in between stays
    read -r st < "$B/stand" 2>/dev/null
    if [ "$st" = none ]; then rm -f "$D/nightstand"; elif [ -n "$st" ]; then echo "$st" > "$D/nightstand"; fi
    read -r lt < "$B/light" 2>/dev/null
    if [ "$lt" = none ]; then rm -f "$D/light"; elif [ -n "$lt" ]; then echo "$lt" > "$D/light"; fi
    rm -f "$B/end" "$B/stand" "$B/light"
    ;;
  check)
    [ -f "$B/end" ] || exit 0
    read -r end < "$B/end" 2>/dev/null
    now=${BEDNOW:-$(date +%s)}
    case $end in ''|*[!0-9]*) end=0 ;; esac
    [ "$now" -ge "$end" ] && sh "$0" off
    ;;
esac
exit 0
