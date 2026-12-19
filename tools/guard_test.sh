#!/bin/sh
# The "one Palm OS at a time" guard of run.sh, run by itself in a scratch folder (Linux, needs /proc, pgrep, pkill).
# Do not run it on a machine where Palm OS or helpers of the same names are running.
R=$(cd "$(dirname "$0")/.." && pwd)
T=$(mktemp -d); cd "$T" || exit 1
export RUNPID=$T/run.pid JOBS=$T/run.jobs
{ echo '#!/bin/sh'; sed -n '/^# guard:/,/^# guard end/p' "$R/pumpkinos-kindle/run.sh"; cat <<'BODY'
( while :; do sleep 1; done ) &   # a loop of its own, like battery and network
echo $! > "$JOBS"
./wifi.sh &
echo started
while :; do sleep 1; done
BODY
} > run.sh
printf '#!/bin/sh\nwhile :; do sleep 1; done\n' > wifi.sh; chmod +x run.sh wifi.sh
fail=0; ok() { if eval "$2"; then echo "ok   $1"; else echo "FAIL $1"; fail=1; fi; }
helpers() { pgrep -f '\./wifi\.sh' | wc -l | tr -d ' '; }
./run.sh > one.log 2>&1 & one=$!; sleep 2
ok "first start runs" 'grep -q started one.log && [ "$(helpers)" = 1 ]'
./run.sh > two.log 2>&1; two=$?; sleep 1
ok "second start is refused" '[ $two = 1 ] && grep -q "already running" two.log'
ok "and leaves the first one alone" 'kill -0 $one && [ "$(helpers)" = 1 ]'
loop=$(cat "$JOBS"); kill -9 $one; sleep 1
ok "after a crash the old loop and helper are still there" 'kill -0 $loop && [ "$(helpers)" = 1 ]'
./run.sh > three.log 2>&1 & three=$!; sleep 2
ok "the next start runs" 'grep -q started three.log'
ok "and clears them out first: one helper, old loop gone" '! kill -0 $loop 2>/dev/null && [ "$(helpers)" = 1 ]'
# a software update: the same process goes on as a new run.sh and must not refuse itself
printf '#!/bin/sh\necho $$ > "$RUNPID"\nexec ./run.sh\n' > pumpkin-update.sh; chmod +x pumpkin-update.sh
kill $three $(cat "$JOBS") 2>/dev/null; pkill -f '\./wifi\.sh'; sleep 1
./pumpkin-update.sh > four.log 2>&1 & four=$!; sleep 2
ok "a run that replaces itself starts" 'grep -q started four.log'
echo 1 > "$RUNPID"; kill $four $(cat "$JOBS") 2>/dev/null; pkill -f '\./wifi\.sh'; sleep 1
./run.sh > five.log 2>&1 & five=$!; sleep 2
ok "a number now used by another program is ignored" 'grep -q started five.log'
kill $five $(cat "$JOBS") 2>/dev/null; pkill -f '\./wifi\.sh'; sleep 1
# Palm OS itself still running, its run.sh gone
cp "$(command -v sleep)" pumpkin; rm -f "$RUNPID"
./pumpkin 30 & palm=$!; sleep 1
./run.sh > six.log 2>&1; six=$?
ok "refused while Palm OS still runs" '[ $six = 1 ] && grep -q "already running" six.log'
kill $palm
cd /; rm -rf "$T"
exit $fail
