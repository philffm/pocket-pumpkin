#!/bin/sh
# offgrid.sh (pumpkinos-kindle): track recording while the Offgrid app is closed, with a made-up PALM folder, a made-up node
# position (PALM/Mesh/fix, as meshd writes it), a made-up clock (OGNOW) and a made-up battery (OGSYS).
# Run: sh tools/track_test.sh   (SH=dash or SH="busybox sh" to use another shell)
H=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd)
D=$(mktemp -d)
P=$D/PALM O=$D/PALM/Offgrid M=$D/PALM/Mesh B=$D/bat
export OGPALM=$P OGNOW=$D/now OGONCE=1 OGHOLD=$D/hold OGLOG=$D/log OGSYS=$B TZ=UTC
SH=${SH:-sh}
fail=0
chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
at() { echo "$1" > $D/now; }
turn() { $SH "$H/offgrid.sh"; }
has() { [ -e "$1" ] && echo y || echo n; }
pts() { grep -c '^[0-9]' $O/track.csv 2>/dev/null || echo 0; }
segs() { grep -c '^seg,' $O/track.csv 2>/dev/null || echo 0; }
# the node's fix: WHEN GOT LAT LON ALT
fix() { printf '%s %s %s %s %s\n' "$1" "$2" "$3" "$4" "${5:--}" > $M/fix; }
# north of a start point by metres (1 m = 1/111195 degrees)
north() { awk -v a="$1" -v m="$2" 'BEGIN{printf "%.6f", a + m / 111195}'; }
T0=1800000000   # 2027-01-15 08:00 UTC
LA=50.110900 LO=8.682100
reset() { rm -rf $P $B $D/hold $D/log $D/tick; mkdir -p $O $M $B; echo 87 > $B/capacity; printf '%s\n' -123456 > $B/current_now; }
rec() { echo "$T0 ${1:-normal} ${2:-rec}" > $O/record; }

# nothing recorded and nothing held without the record file
reset; at $T0; fix $T0 $T0 $LA $LO 112; turn
chk "no record file: nothing" "$(has $O/track.csv)$(has $M/use)$(has $O/awake)" nnn

# a recording, Normal: the first fresh fix is the first point; node held, Kindle awake, battery logged
reset; rec; at $((T0 + 5)); fix $((T0 + 3)) $((T0 + 4)) $LA $LO 112; turn
chk "first line" "$(head -1 $O/track.csv)" "start,$T0"
chk "first point" "$(sed -n 2p $O/track.csv)" "$((T0 + 3)),$LA,$LO,112"
chk "normal: node held, awake" "$(has $M/use)$(has $O/awake)" yy
chk "asks the node for its position" "$(grep -c '^sense on' $M/request)" 1
chk "battery: the start sample" "$(cat $O/recpower)" "start $T0 $((T0 + 5)) 87 -123456"

# the same fix again: not twice
at $((T0 + 10)); turn
chk "same fix: one point" "$(pts)" 1
chk "battery: one sample yet" "$(wc -l < $O/recpower | tr -d ' ')" 1
# 10 m on after 20 s: not yet; 30 m on: a point; no height: an empty field
L2=$(north $LA 10); at $((T0 + 25)); fix $((T0 + 23)) $((T0 + 24)) $L2 $LO 113; turn
chk "10 m: no point" "$(pts)" 1
L3=$(north $LA 30); at $((T0 + 35)); fix $((T0 + 33)) $((T0 + 34)) $L3 $LO; turn
chk "30 m: a point" "$(tail -1 $O/track.csv)" "$((T0 + 33)),$L3,$LO,"
# 60 s on, moved 14 m: a point; another 60 s, moved 5 m (standing, the node rounds): none
L4=$(north $L3 14); at $((T0 + 95)); fix $((T0 + 94)) $((T0 + 94)) $L4 $LO 115; turn
chk "60 s and 14 m: a point" "$(pts)" 3
L5=$(north $L4 5); at $((T0 + 160)); fix $((T0 + 158)) $((T0 + 159)) $L5 $LO 115; turn
chk "standing: no point" "$(pts)" 3
# stale: meshd got it 3 min ago; a fix that was 5 min old when it came (the node list at connect); one from the future
L6=$(north $L4 200)
at $((T0 + 400)); fix $((T0 + 220)) $((T0 + 220)) $L6 $LO; turn
chk "stale (got 3 min ago): no point" "$(pts)" 3
fix $((T0 + 100)) $((T0 + 399)) $L6 $LO; turn
chk "stale (old when it came): no point" "$(pts)" 3
fix $((T0 + 900)) $((T0 + 900)) $L6 $LO; turn
chk "from the future: no point" "$(pts)" 3
fix nonsense $((T0 + 399)) $L6 $LO; turn
chk "broken fix line: no point" "$(pts)" 3
fix $((T0 + 398)) $((T0 + 399)) $L6 $LO 120; turn
chk "fresh again: a point" "$(pts)" 4

# the battery: again after 5 min, not before; 48 lines at most, the start line kept
chk "battery: a second sample after 5 min" "$(tail -1 $O/recpower)" "$((T0 + 400)) 87 -123456"
echo 80 > $B/capacity; at $((T0 + 410)); turn
chk "battery: not again within 5 min" "$(wc -l < $O/recpower | tr -d ' ')" 2
k=0; while [ $k -lt 60 ]; do k=$((k + 1)); at $((T0 + 410 + k * 301)); turn; done
chk "battery: 48 lines at most" "$(wc -l < $O/recpower | tr -d ' ')" 48
chk "battery: the start line stays" "$(head -1 $O/recpower)" "start $T0 $((T0 + 5)) 87 -123456"
rm $B/current_now; at $((T0 + 410 + 61 * 301)); turn
chk "battery: no current_now: -" "$(tail -1 $O/recpower)" "$((T0 + 410 + 61 * 301)) 80 -"
rm $B/capacity; at $((T0 + 410 + 62 * 301)); turn
chk "battery: no sysfs at all: -" "$(tail -1 $O/recpower)" "$((T0 + 410 + 62 * 301)) - -"

# after a long gap (the Kindle slept): a new piece, from wherever
reset; rec; at $T0; fix $T0 $T0 $LA $LO; turn
L7=$(north $LA 3000); at $((T0 + 3600)); fix $((T0 + 3599)) $((T0 + 3600)) $L7 $LO; turn
chk "gap: seg and point" "$(tail -2 $O/track.csv | tr '\n' ' ')" "seg,$((T0 + 3599)) $((T0 + 3599)),$L7,$LO, "

# pause: nothing recorded, nothing held; on again: a new piece
rec normal pause; at $((T0 + 3700)); L8=$(north $L7 500); fix $((T0 + 3699)) $((T0 + 3700)) $L8 $LO; turn
chk "pause: no point" "$(pts)" 2
chk "pause: let go, not awake" "$(has $M/use)$(has $O/awake)" nn
chk "pause: a new piece marked" "$(tail -1 $O/track.csv)" "seg,$((T0 + 3700))"
at $((T0 + 3710)); turn
chk "pause: marked once" "$(segs)" 2
rec; L9=$(north $L8 40); at $((T0 + 3760)); fix $((T0 + 3759)) $((T0 + 3760)) $L9 $LO; turn
chk "on again: the point after the mark" "$(tail -2 $O/track.csv | tr '\n' ' ')" "seg,$((T0 + 3700)) $((T0 + 3759)),$L9,$LO, "

# Light: the node held, the Kindle let sleep
reset; rec light; at $T0; fix $T0 $T0 $LA $LO; turn
chk "light: node held, not awake" "$(has $M/use)$(has $O/awake)" yn
chk "light: recorded" "$(pts)" 1
# with a timer as well: awake for the timer
echo "$((T0 + 3600)) 3600" > $O/timer; turn
chk "light + timer: awake" "$(has $O/awake)" y
rm $O/timer; turn
chk "light, timer gone: not awake, still held" "$(has $O/awake)$(has $M/use)" ny

# full: every second point of the older half goes; the file stays whole
reset; rec; i=0; t=$T0; la=$LA
while [ $i -lt 10 ]; do i=$((i + 1)); t=$((t + 20)); la=$(north $la 30); at $t; fix $t $t $la $LO 100; OGRECMAX=10 $SH "$H/offgrid.sh"; done
chk "full: thinned" "$(pts)" 8
chk "full: the first point kept" "$(sed -n 2p $O/track.csv | cut -d, -f1)" "$((T0 + 20))"
chk "full: the newest kept" "$(tail -1 $O/track.csv | cut -d, -f1)" "$t"
chk "full: start line kept" "$(head -1 $O/track.csv)" "start,$T0"

# a power cut mid-line: the cut-off line is taken away, the next point goes on a line of its own
reset; rec; printf 'start,%s\n%s,%s,%s,100\n%s,50.12' $T0 $T0 $LA $LO $((T0 + 20)) > $O/track.csv
at $((T0 + 60)); fix $((T0 + 60)) $((T0 + 60)) $(north $LA 50) $LO 101; turn
chk "power cut: the cut line gone, the point on its own line" "$(cat $O/track.csv | tr '\n' ' ')" "start,$T0 $T0,$LA,$LO,100 $((T0 + 60)),$(north $LA 50),$LO,101 "
printf '\000\000\000\000' >> $O/track.csv   # FAT may leave zeros at the end
at $((T0 + 120)); fix $((T0 + 120)) $((T0 + 120)) $(north $LA 100) $LO 102; turn
chk "power cut (zeros): taken away" "$(pts)" 3
chk "power cut (zeros): the file ends whole" "$(tail -c 1 $O/track.csv | od -An -tx1 | tr -d ' \n')" 0a
chk "power cut: a line in the log" "$(grep -c 'cut-off line' $D/log)" 2

# stop: the track goes to tracks/START.csv, the last ten kept; record file and markers go
mkdir -p $O/tracks; for k in 1 2 3 4 5 6 7 8 9 10; do echo "start,$k" > $O/tracks/$((T0 - 100000 + k)).csv; done
rec normal stop; at $((T0 + 200)); turn
chk "stop: kept" "$(grep -c '^[0-9]' $O/tracks/$T0.csv)" 3
chk "stop: record and track.csv gone" "$(has $O/record)$(has $O/track.csv)" nn
chk "stop: ten kept, the oldest gone" "$(ls $O/tracks | wc -l | tr -d ' ') $(has $O/tracks/$((T0 - 100000 + 1)).csv)" "10 n"
chk "stop: let go, not awake" "$(has $M/use)$(has $O/awake)" nn
# stop without a point: nothing kept
reset; rec; at $T0; turn; rec normal stop; turn
chk "stop, no point: no track" "$(ls $O/tracks 2>/dev/null | wc -l | tr -d ' ')$(has $O/track.csv)" 0n
# a track.csv left from another recording: kept first, then the new one starts
reset; printf 'start,%s\n%s,%s,%s,1\n' $((T0 - 5000)) $((T0 - 5000)) $LA $LO > $O/track.csv; rec; at $T0; fix $T0 $T0 $LA $LO; turn
chk "left over: kept as its own" "$(grep -c '^[0-9]' $O/tracks/$((T0 - 5000)).csv)" 1
chk "left over: new recording" "$(head -1 $O/track.csv) $(pts)" "start,$T0 1"
# a broken record file: left alone, nothing recorded
reset; echo "x y z" > $O/record; at $T0; fix $T0 $T0 $LA $LO; turn
chk "broken record file: nothing" "$(has $O/track.csv)$(has $M/use)$(cat $O/record)" "nnx y z"

# a jump (the GPS was wrong): not taken; three in a row that agree are (the first was wrong). Needs the helper running:
# what it remembers between turns. OGTICK counts its turns.
reset; rec; at $T0; fix $T0 $T0 $LA $LO 100
OGONCE= OGTICK=$D/tick OGRECWAIT=1 $SH "$H/offgrid.sh" > /dev/null 2>&1 & BG=$!
step() {   # waits for two turns after a change
  n0=$(cat $D/tick 2>/dev/null || echo 0); w=0
  while [ "$(cat $D/tick 2>/dev/null || echo 0)" -lt $((n0 + 2)) ] && [ $w -lt 100 ]; do sleep 0.1; w=$((w + 1)); done
}
step
J=$(north $LA 5000); at $((T0 + 10)); fix $((T0 + 10)) $((T0 + 10)) $J $LO 100; step
chk "jump of 5 km in 10 s: not taken" "$(pts)" 1
at $((T0 + 20)); fix $((T0 + 20)) $((T0 + 20)) $(north $LA 30) $LO 100; step
chk "back near the track: taken" "$(pts)" 2
at $((T0 + 30)); fix $((T0 + 30)) $((T0 + 30)) $J $LO; step
at $((T0 + 40)); fix $((T0 + 40)) $((T0 + 40)) $(north $J 40) $LO; step
chk "two that agree: not yet" "$(pts)" 2
at $((T0 + 50)); fix $((T0 + 50)) $((T0 + 50)) $(north $J 80) $LO; step
chk "the third: taken, a new piece" "$(tail -2 $O/track.csv | tr '\n' ' ')" "seg,$((T0 + 50)) $((T0 + 50)),$(north $J 80),$LO, "
at $((T0 + 55)); step
chk "running: the same fix not twice" "$(pts)" 3
# standing still for 16 min without Pause (lunch): no point, and then no new piece; a jump after such a stop is still caught
P=$(north $J 80) k=0
while [ $k -lt 8 ]; do k=$((k + 1)); tt=$((T0 + 50 + k * 120)); at $tt; fix $tt $tt $(north $P 3) $LO; step; done
chk "standing 16 min: no point" "$(pts)" 3
tt=$((tt + 5)); at $tt; fix $tt $tt $(north $P 33) $LO; step
chk "moving on after the stop: a point, no new piece" "$(segs) $(tail -1 $O/track.csv)" "1 $tt,$(north $P 33),$LO,"
k=0; while [ $k -lt 8 ]; do k=$((k + 1)); tt=$((tt + 120)); at $tt; fix $tt $tt $(north $P 35) $LO; step; done
tt=$((tt + 5)); at $tt; fix $tt $tt $(north $P 5000) $LO; step
chk "a jump after a long stop: not taken" "$(pts)" 4
kill $BG; sleep 2; kill -9 $BG 2>/dev/null
chk "stopped: helper, awake and use gone" "$(has $O/helper)$(has $O/awake)$(has $M/use)" nnn

grep -q '50\.1\|8\.68' $D/log && { echo "FAIL the log holds a position"; fail=1; }
rm -rf $D
exit $fail
