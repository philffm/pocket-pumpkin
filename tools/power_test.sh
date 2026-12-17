#!/bin/sh
# power.sh: Wi-Fi off while locked by mode; back on at unlock; not while playing; marker logic
D=$(mktemp -d); cd /Users/phil/dev/kindle-palmos-repo/pumpkinos-kindle || exit 1
mkdir -p $D/PALM/Audio $D/bin; LOG=$D/radio.log
printf '#!/bin/sh\necho "$@" >> %s\n' $LOG > $D/bin/lipc-set-prop; chmod +x $D/bin/lipc-set-prop
case $(uname) in Darwin) export POWERMTIME="stat -f %m";; esac
export PATH=$D/bin:$PATH POWERPALM=$D/PALM POWERMARK=$D/mark QUIETMARK=$D/qmark POWERSLEEP=sleep
fail=0; chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
run() { sh ./power.sh & P=$!; sleep ${1:-4}; kill $P 2>/dev/null; wait $P 2>/dev/null; }
sed 's/pause 3/sleep 1/;s/\${POWERSLEEP:-pause} 3/sleep 1/' power.sh > $D/p.sh
runp() { ( cd $(pwd); sh $D/p.sh & P=$!; sleep ${1:-4}; kill $P 2>/dev/null; wait $P 2>/dev/null ); }
echo saver > $D/PALM/powermode; : > $D/PALM/asleep
runp 3; chk "saver, locked: Wi-Fi off" "$(grep -c '^com.lab126.cmd wirelessEnable 0' $LOG)" 1; chk "marker set" "$([ -f $D/mark ] && echo y)" y
rm $D/PALM/asleep; : > $LOG; runp 3; chk "unlocked: Wi-Fi on again" "$(grep -c 'wirelessEnable 1' $LOG)" 1; chk "marker gone" "$([ -f $D/mark ] && echo y || echo n)" n
: > $LOG; echo balanced > $D/PALM/powermode; : > $D/PALM/asleep; runp 3; chk "balanced: not yet after 3 s" "$(grep -c 'wirelessEnable 0' $LOG)" 0
touch -t 202001010000 $D/PALM/asleep; runp 3; chk "balanced: off after 2 min" "$(grep -c 'wirelessEnable 0' $LOG)" 1
rm -f $D/mark; : > $LOG; echo "state: play" > $D/PALM/Audio/now; runp 3; chk "music playing: stays on" "$(grep -c 'wirelessEnable 0' $LOG)" 0
rm -f $D/PALM/Audio/now; echo normal > $D/PALM/powermode; runp 3; chk "normal: stays on" "$(grep -c 'wirelessEnable 0' $LOG)" 0
: > $D/qmark; echo saver > $D/PALM/powermode; runp 3; chk "quiet hour owns Wi-Fi" "$(grep -c 'wirelessEnable 0' $LOG)" 0
rm -rf $D; exit $fail
