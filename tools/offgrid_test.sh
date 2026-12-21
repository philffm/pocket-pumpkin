#!/bin/sh
# offgrid.sh (pumpkinos-kindle): safety timer and barometer while the Offgrid app is closed. One turn per step (OGONCE)
# on a made-up clock (OGNOW) and a made-up PALM folder. Run: sh tools/offgrid_test.sh  (SH=busybox sh to use busybox)
H=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd)
D=$(mktemp -d)
P=$D/PALM O=$D/PALM/Offgrid M=$D/PALM/Mesh
export OGPALM=$P OGNOW=$D/now OGONCE=1 OGHOLD=$D/hold OGLOG=$D/log TZ=UTC
SH=${SH:-sh}
fail=0
chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=1; fi; }
at() { echo "$1" > $D/now; }
turn() { $SH "$H/offgrid.sh"; }
has() { [ -e "$1" ] && echo y || echo n; }
sends() { cat $M/request 2>/dev/null | grep -c '^send c0 '; }
fresh() { printf 't|%s\ng|%s\nm|1|pressure|%s\nv|gps|on\n' "$1" "$2" "$3" > $M/sensors; }
T0=1800000000   # 2027-01-15 08:00 UTC
reset() { rm -rf $P $D/hold $D/log; mkdir -p $O $M; }

reset; at $T0; turn
chk "nothing to do: only the helper's own file" "$(find $O $M -type f | sed 's#.*/##' | tr '\n' ' ')" "helper "

# a timer that runs: node held, Kindle kept awake, nothing sent
reset; at $T0; echo "$((T0 + 3600)) 3600" > $O/timer; echo "50.11090 8.68210 112 $((T0 - 900))" > $O/last
printf 'rev 1\nstate connecting\n' > $M/status
turn
chk "running: awake marker" "$(has $O/awake)" y
chk "running: Mesh/use kept" "$(has $M/use)" y
chk "running: heartbeat" "$(has $O/helper)" y
chk "running: asks for the position" "$(grep -c '^sense on' $M/request)" 1
chk "running: no alarm" "$(has $O/alarm)" n

# it runs out while the app is closed; the node is not connected
at $((T0 + 3601)); turn
chk "ran out: alarm kept" "$(head -1 $O/alarm)" "$((T0 + 3600)) 0 0"
chk "ran out: text" "$(sed -n 2p $O/alarm)" "Offgrid alarm: no I'm OK since 08:00 (1 h timer). Last position geo:50.11090,8.68210 112 m at 07:45."
chk "ran out: sos written" "$(sed -n 3p $O/sos)" "$(sed -n 2p $O/alarm)"
chk "not connected: not sent" "$(sends)" 0
at $((T0 + 3631)); turn
chk "still not connected: not sent" "$(sends)" 0

# the node connects
printf 'rev 2\nstate on\n' > $M/status
at $((T0 + 3661)); turn
chk "connected: sent once" "$(sends)" 1
chk "sent line" "$(grep '^send' $M/request)" "send c0 $(sed -n 2p $O/alarm)"
chk "alarm: sent and tries" "$(head -1 $O/alarm)" "$((T0 + 3600)) $((T0 + 3661)) 1"
TEXT=$(sed -n 2p $O/alarm)
printf '7|c0||sent|%s|%s\n' $((T0 + 3661)) "$TEXT" > $M/msgs
at $((T0 + 3691)); turn
chk "next turn: not again" "$(sends)" 1

# meshd reports it failed: again after 60 s, not before
printf '7|c0||failed|%s|%s\n' $((T0 + 3661)) "$TEXT" > $M/msgs
at $((T0 + 3700)); turn
chk "failed, 39 s: not yet" "$(sends)" 1
at $((T0 + 3722)); turn
chk "failed, 61 s: sent again" "$(sends)" 2
chk "tries 2" "$(head -1 $O/alarm | cut -d' ' -f3)" 2
printf '7|c0||failed|1|%s\n8|c0||delivered|2|%s\n' "$TEXT" "$TEXT" > $M/msgs
at $((T0 + 9000)); turn
chk "delivered: no more" "$(sends)" 2

# meshd never took it (no line): again after 5 minutes, at most five sends in all
: > $M/msgs; : > $M/request
for k in 1 2 3 4 5 6; do at $((T0 + 9000 + k * 301)); turn; done
chk "lost requests: up to five sends in all" "$(head -1 $O/alarm | cut -d' ' -f3)" 5
chk "lost requests: three more lines" "$(sends)" 3

# I'm OK (the app deletes the timer): the node and the Kindle are let go, nothing more is sent
rm $O/timer; : > $M/request; at $((T0 + 20000)); turn
chk "I'm OK: awake gone" "$(has $O/awake)" n
chk "I'm OK: Mesh/use gone" "$(has $M/use)" n
chk "I'm OK: nothing sent" "$(sends)" 0

# I'm OK before it runs out: never an alarm
reset; printf 'rev 1\nstate on\n' > $M/status; at $T0; echo "$((T0 + 600)) 3600" > $O/timer; turn
rm $O/timer; at $((T0 + 700)); turn
chk "OK in time: no alarm" "$(has $O/alarm)$(sends)" n0
chk "OK in time: let go" "$(has $M/use)$(has $O/awake)" nn

# the app's own Mesh/use is not taken away
reset; at $T0; : > $M/use; turn
chk "app's use stays" "$(has $M/use)" y

# a broken timer file: left alone, nothing sent, the Kindle not kept awake
reset; printf 'rev 1\nstate on\n' > $M/status; at $T0; echo "x1y z" > $O/timer; turn; turn
chk "broken: kept as it is" "$(cat $O/timer)" "x1y z"
chk "broken: no alarm, no send" "$(has $O/alarm)$(sends)" n0
chk "broken: not awake" "$(has $O/awake)" n
chk "broken: logged once per run (two runs here)" "$(grep -c 'not readable' $D/log)" 2
: > $O/timer; turn
chk "empty timer: no alarm" "$(has $O/alarm)" n

# an alarm left from an earlier timer is not taken for this one; no position at all
reset; printf 'rev 1\nstate on\n' > $M/status; at $T0
printf '%s 99 1\nold text\n' $((T0 - 99999)) > $O/alarm; echo "$((T0 - 10)) 7200" > $O/timer; turn
chk "new alarm for the new timer" "$(sed -n 2p $O/alarm)" "Offgrid alarm: no I'm OK since 05:59 (2 h timer). Position unknown."
chk "and sent" "$(sends)" 1

# the first Offgrid's single file (END off by the zone): left for the app, no alarm, nothing held
reset; printf 'rev 1\nstate on\n' > $M/status; at $T0
printf '%s 3600 1 0 0\n\n' $((T0 - 36000 + 600)) > $O/timer; turn
chk "old format, running: no alarm" "$(has $O/alarm)$(sends)" n0
chk "old format: left as it was" "$(head -1 $O/timer)" "$((T0 - 36000 + 600)) 3600 1 0 0"
chk "old format: not awake" "$(has $O/awake)" n
printf '%s 3600 2 %s 1\nOffgrid alarm: old\n' $((T0 - 100)) $((T0 - 50)) > $O/timer; turn
chk "old format, sent: not again" "$(sends)" 0

# a fresh report from the node: its position, and PALM/Offgrid/last kept up to date
reset; printf 'rev 1\nstate on\n' > $M/status; at $T0
fresh $((T0 - 20)) "48.1|11.55|520" 950.0
echo "$((T0 + 60)) 3600" > $O/timer; turn
chk "last from the node" "$(cat $O/last)" "48.10000 11.55000 520 $((T0 - 20))"
at $((T0 + 61)); turn
chk "text with the node's position" "$(sed -n 2p $O/alarm)" "Offgrid alarm: no I'm OK since 07:01 (1 h timer). Last position geo:48.10000,11.55000 520 m at 07:59."

# barometer in the background
reset; at $T0; : > $O/barolog
printf '%s 10100\n%s 10110\n' $((T0 - 50000)) $((T0 - 1200)) > $O/baro
fresh $((T0 - 30)) "0|0|0" 1012.34; turn
chk "baro: sample added, old one dropped" "$(cat $O/baro | tr '\n' ' ')" "$((T0 - 1200)) 10110 $T0 10123 "
chk "baro: holds the node" "$(has $M/use)" y
chk "baro: Kindle not kept awake" "$(has $O/awake)" n
at $((T0 + 300)); fresh $((T0 + 290)) "0|0|0" 1011.0; turn
chk "baro: not again within 10 min" "$(wc -l < $O/baro | tr -d ' ')" 2
at $((T0 + 650)); fresh $((T0 + 400)) "0|0|0" 1011.0; turn
chk "baro: stale report, no sample" "$(wc -l < $O/baro | tr -d ' ')" 2
fresh $((T0 + 640)) "0|0|0" 1011.0; turn
chk "baro: fresh again, sample" "$(tail -1 $O/baro)" "$((T0 + 650)) 10110"
fresh $((T0 + 1290)) "0|0|0" 99999; at $((T0 + 1300)); turn
chk "baro: nonsense pressure skipped" "$(wc -l < $O/baro | tr -d ' ')" 3
rm $O/barolog; turn
chk "baro off: node let go" "$(has $M/use)" n

# stopped by run.sh (TERM): its files go
reset; at $T0; echo "$((T0 + 3600)) 3600" > $O/timer
OGONCE= OGWAIT=1 $SH "$H/offgrid.sh" > /dev/null 2>&1 & BG=$!
sleep 8; kill $BG; sleep 2; kill -9 $BG 2>/dev/null
chk "stopped: helper, awake and use gone" "$(has $O/helper)$(has $O/awake)$(has $M/use)" nnn
grep -q 'geo:\|Offgrid alarm' $D/log && { echo "FAIL the log holds a position or a message"; fail=1; }
rm -rf $D
exit $fail
