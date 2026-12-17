#!/bin/sh
# watch_test.sh: run_pumpkin ends a Palm OS that hangs after "pit stopping", and leaves a normal one alone. Test data only.
R=$(cd "$(dirname "$0")/.." && pwd); T=$(mktemp -d)
. "$R/pumpkinos-kindle/watch.sh"
export WATCH_SECS=4 WATCH_TICK=1 WATCH_NOTE=$T/note
fail=0; ok() { [ "$2" = "$3" ] && echo "ok   $1" || { echo "FAIL $1: got '$2', wanted '$3'"; fail=1; }; }
cat > "$T/hang" <<X
#!/bin/sh
echo "line" > "$T/log"; sleep 1; echo "MAIN: pit stopping" >> "$T/log"; while :; do :; done
X
cat > "$T/fine" <<X
#!/bin/sh
echo "line" > "$T/log"; sleep 1; echo "MAIN: pit stopping" >> "$T/log"; sleep 1; exit 0
X
cat > "$T/long" <<X
#!/bin/sh
echo "line" > "$T/log"; sleep 9; exit 3
X
chmod +x "$T/hang" "$T/fine" "$T/long"
PUMPKIN_BIN=$T/hang; s=$(date +%s); run_pumpkin "$T/log"; rc=$?; e=$(( $(date +%s) - s ))
ok "a hung Palm OS is killed" "$([ $rc -ne 0 ] && [ $e -le 12 ] && echo yes)" "yes"
ok "and it is noted" "$(grep -c 'did not exit' "$T/note")" "1"
PUMPKIN_BIN=$T/fine; run_pumpkin "$T/log"; ok "a normal exit stays 0" "$?" "0"
PUMPKIN_BIN=$T/long; run_pumpkin "$T/log"; ok "running without 'pit stopping' is left alone, status kept" "$?" "3"
ok "no helper left behind" "$(pgrep -f "$T/" | wc -l | tr -d ' ')" "0"
rm -rf "$T"; exit $fail
