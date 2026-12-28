#!/bin/sh
# power.sh and quiet.sh with a stand-in lipc-set-prop / lipc-get-prop (the radio state lives in a file):
# Wi-Fi off while locked by mode, back on at unlock, not while playing; flight mode (PALM/flightmode) with Bluetooth
# remembered; the heal at start and exit (power.sh heal). Run as: sh tools/power_test.sh  (SH=dash or "busybox sh"
# picks the shell the scripts run under)
SH=${SH:-sh}
D=$(mktemp -d); cd "$(dirname "$0")/../pumpkinos-kindle" || exit 1
mkdir -p $D/PALM/Audio $D/bin; LOG=$D/radio.log ST=$D/state
# set: logged, and wirelessEnable kept in $ST; get: prints $ST, or fails (no file), or garbage ($D/garbage)
printf '#!/bin/sh\necho "$@" >> %s\n[ "$2" = wirelessEnable ] && echo "$3" > %s\nexit 0\n' $LOG $ST > $D/bin/lipc-set-prop
printf '#!/bin/sh\n[ -f %s/garbage ] && { echo "lipc error: no such property"; exit 0; }\n[ -f %s ] || exit 1\ncat %s\n' $D $ST $ST > $D/bin/lipc-get-prop
chmod +x $D/bin/lipc-set-prop $D/bin/lipc-get-prop
case $(uname) in Darwin) export POWERMTIME="stat -f %m";; esac
export PATH=$D/bin:$PATH POWERPALM=$D/PALM POWERMARK=$D/mark QUIETMARK=$D/qmark POWERSLEEP=sleep RADIOLOG=$D/heal.log \
       QUIETFILE=$D/PALM/quiet PAUSESLEEP=1 POWERHEALTRIES=2 POWERHEALWAIT=0
fail=0; chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
sed 's/\${POWERSLEEP:-pause} 3/sleep 1/' power.sh > $D/p.sh
sed 's/\${QUIETSLEEP:-pause} 5/sleep 1/' quiet.sh > $D/q.sh
runp() { $SH $D/p.sh & P=$!; sleep ${1:-3}; kill $P 2>/dev/null; wait $P 2>/dev/null; }
runq() { $SH $D/q.sh & P=$!; sleep ${1:-3}; kill $P 2>/dev/null; wait $P 2>/dev/null; }
heal() { $SH ./power.sh heal "$1"; }
offs() { grep -c 'wirelessEnable 0' $LOG; }
ons() { grep -c 'wirelessEnable 1' $LOG; }
there() { [ -e "$1" ] && echo y || echo n; }
reset() { : > $LOG; rm -rf $D/PALM/Radio $D/PALM/flightmode $D/PALM/quiet $D/PALM/asleep $D/PALM/powermode $D/mark $D/qmark \
          $D/PALM/Audio/request $D/PALM/Audio/bt $D/PALM/Audio/now $D/garbage $D/heal.log; echo 1 > $ST; }

echo "-- power mode"
reset; echo saver > $D/PALM/powermode; : > $D/PALM/asleep
runp; chk "saver, locked: Wi-Fi off" "$(grep -c '^com.lab126.cmd wirelessEnable 0' $LOG)" 1; chk "marker set" "$(there $D/mark)" y
chk "lasting marker set" "$(there $D/PALM/Radio/power)" y
rm $D/PALM/asleep; : > $LOG; runp; chk "unlocked: Wi-Fi on again" "$(ons)" 1; chk "marker gone" "$(there $D/mark)" n
chk "lasting marker gone" "$(there $D/PALM/Radio/power)" n
: > $LOG; echo balanced > $D/PALM/powermode; : > $D/PALM/asleep; runp; chk "balanced: not yet after 3 s" "$(offs)" 0
touch -t 202001010000 $D/PALM/asleep; runp; chk "balanced: off after 2 min" "$(offs)" 1
rm -f $D/mark $D/PALM/Radio/power; : > $LOG; echo "state: play" > $D/PALM/Audio/now; runp; chk "music playing: stays on" "$(offs)" 0
rm -f $D/PALM/Audio/now; echo normal > $D/PALM/powermode; runp; chk "normal: stays on" "$(offs)" 0
: > $D/qmark; echo saver > $D/PALM/powermode; runp; chk "quiet hour owns Wi-Fi" "$(offs)" 0

echo "-- heal at start and exit"
reset; echo 0 > $ST; heal start
chk "off, no marker (lost with /tmp), no flight mode: on" "$(cat $ST)" 1; chk "one line in radio.log" "$(grep -c 'switched on' $D/heal.log)" 1
reset; echo 0 > $ST; : > $D/PALM/flightmode; heal start
chk "flight mode chosen: not touched" "$(cat $ST)|$(grep -c . $LOG)" "0|0"
reset; rm -f $ST; heal start; chk "property missing, no marker: nothing" "$(grep -c . $LOG)" 0
reset; : > $D/garbage; heal start; chk "property answers oddly, no marker: nothing" "$(grep -c . $LOG)" 0
reset; rm -f $ST; mkdir -p $D/PALM/Radio; echo "power 1" > $D/PALM/Radio/power; heal start
chk "property missing, our lasting marker: on" "$(ons)" 1; chk "  and the marker gone" "$(there $D/PALM/Radio/power)" n
reset; echo 0 > $ST; : > $D/mark; : > $D/qmark; heal exit
chk "normal exit: wirelessEnable 1" "$(cat $ST)" 1; chk "  markers gone" "$(there $D/mark)$(there $D/qmark)" nn
reset; echo 0 > $ST; : > $D/PALM/flightmode; : > $D/mark; heal exit
chk "exit with flight mode chosen: stays 0" "$(cat $ST)" 0; chk "  power's marker dropped" "$(there $D/mark)" n
reset; heal start; chk "radio on: nothing switched, nothing logged" "$(grep -c . $LOG)|$(there $D/heal.log)" "0|n"

echo "-- flight mode"
reset; echo "enabled 1" > $D/PALM/Audio/bt; : > $D/PALM/flightmode; runp
chk "flight on: Wi-Fi off once" "$(offs)|$(cat $ST)" "1|0"; chk "  Bluetooth off asked" "$(cat $D/PALM/Audio/request)" "bt off"
chk "  Bluetooth remembered" "$(cut -d' ' -f3- $D/PALM/Radio/flight)" "bt 1"
: > $LOG; rm -f $D/PALM/Audio/request; echo "enabled 0" > $D/PALM/Audio/bt; runp; chk "flight on, again: nothing twice" "$(grep -c . $LOG)|$(there $D/PALM/Audio/request)" "0|n"
rm $D/PALM/flightmode; runp; chk "flight off: Wi-Fi on" "$(ons)|$(cat $ST)" "1|1"; chk "  Bluetooth on again" "$(cat $D/PALM/Audio/request)" "bt on"
chk "  marker gone" "$(there $D/PALM/Radio/flight)" n
reset; echo "enabled 0" > $D/PALM/Audio/bt; : > $D/PALM/flightmode; runp; rm $D/PALM/flightmode; runp
chk "Bluetooth was off: neither off nor on asked" "$(there $D/PALM/Audio/request)" n
reset; : > $D/PALM/flightmode; echo saver > $D/PALM/powermode; : > $D/PALM/asleep; runp; rm $D/PALM/asleep; runp
chk "flight survives lock and unlock" "$(offs)|$(ons)|$(cat $ST)" "1|0|0"; chk "  power mode set no marker" "$(there $D/mark)" n
reset; : > $D/PALM/flightmode; runp 2; echo saver > $D/PALM/powermode; : > $D/PALM/asleep; : > $D/mark; runp 2
chk "power's marker during flight: dropped, not on" "$(ons)|$(there $D/mark)" "0|n"
reset; : > $D/PALM/flightmode; runp 2; : > $LOG; echo $(( $(date +%s) + 600 )) > $D/PALM/quiet; runq
chk "flight + quiet hour: quiet switches nothing" "$(grep -c . $LOG)|$(there $D/qmark)" "0|n"
: > $D/qmark; runq; chk "  quiet's old marker: dropped, Wi-Fi stays off" "$(ons)|$(there $D/qmark)|$(cat $ST)" "0|n|0"
echo $(( $(date +%s) - 5 )) > $D/PALM/quiet; : > $D/qmark; runq; chk "  quiet hour ends: not on" "$(ons)|$(cat $ST)" "0|0"
reset; echo $(( $(date +%s) + 600 )) > $D/PALM/quiet; runq; chk "quiet hour alone: off, lasting marker" "$(offs)|$(there $D/PALM/Radio/quiet)" "1|y"
rm $D/PALM/quiet; : > $LOG; runq; chk "  ends: on, markers gone" "$(ons)|$(there $D/qmark)$(there $D/PALM/Radio/quiet)" "1|nn"

echo "-- Wi-Fi that died with the radio on"
printf '#!/bin/sh\n[ -f %s/up ] && echo "  inet addr:10.0.0.2"\nexit 0\n' $D > $D/bin/ifconfig; chmod +x $D/bin/ifconfig
export WIFILOST=2 WIFIOFF=0 SYSLOG=$D/syslog
printf 'x wifid[1]: ssid=MyHome, bssid=aa:bb:cc:dd:ee:ff failed\nother line\n' > $D/syslog
reset; rm -f $D/up; runp 5; chk "never connected: left alone" "$(offs)" 0
reset; : > $D/up; ( sleep 2; rm $D/up ) & runp 8; chk "connection lost: radio off and on, once" "$(offs)|$(ons)|$(cat $ST)" "1|1|1"
chk "  and said so" "$(grep -c 'restarting it' $D/heal.log)" 1
chk "  and the log lines are kept, masked" "$(cat $D/wifi-lost.log)" "x wifid[1]: ssid=-, bssid=xx failed"
reset; : > $D/up; ( sleep 2; rm $D/up; : > $D/PALM/asleep ) & runp 7; chk "lost while locked: left alone" "$(offs)" 0
reset; : > $D/up; ( sleep 2; rm $D/up; echo 0 > $ST ) & runp 7; chk "radio switched off by someone: left off" "$(offs)|$(cat $ST)" "0|0"
rm -f $D/up $D/bin/ifconfig

rm -rf $D; exit $fail
