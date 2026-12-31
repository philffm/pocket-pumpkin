#!/bin/sh
# The choice of the pixel grid at start (docs/SHARP.md): runs the real start scripts, pumpkin_kindle.lua and
# pumpkin_sim.lua, under a desktop Lua with pit, libkindle and libos stubbed, in a folder with made-up PALM files,
# and checks what they hand to pumpkin.start. Needs lua 5.3 or later (the scripts use //). sh tools/pixelstyle_test.sh
cd "$(dirname "$0")/.." || exit 1
ROOT=$PWD
LUA=${LUA:-$(command -v lua5.4 || command -v lua5.3 || command -v lua)}
[ -n "$LUA" ] || { echo "skip: no lua"; exit 0; }
"$LUA" -e 'assert(7 // 2 == 3)' 2>/dev/null || { echo "skip: $LUA has no // (needs 5.3 or later)"; exit 0; }
T=$(mktemp -d); trap 'rm -rf "$T"' EXIT
cat > "$T/stub.lua" <<'EOF'
-- arg: script, panel width, panel height; prints "width height" of what pumpkin.start got
local script, sw, sh = arg[1], tonumber(arg[2]), tonumber(arg[3])
pit = { cleanup = function() end, mount = function() end, finish = function() end, getenv = function() return nil end,
        loadlib = function(name)
          if name == "libos" then
            return { init = function() end, finish = function() end,
                     start = function(t) io.stdout:write(string.format("%d %d %s %s\n", t.width, t.height, tostring(t.dia), t.launcher)) end }
          end
          return { setup = function() end, screen_width = sw, screen_height = sh, hdepth = 16 }
        end }
print = function(...) io.stderr:write(table.concat({...}, " "), "\n") end   -- the log line, kept apart
dofile(script)
EOF
fail=0 n=0
# check SCRIPT PANEL STYLE ROTATE EXPECTED   (STYLE/ROTATE "-": no file; EXPECTED "width height")
check() {
  rm -rf "$T/run"; mkdir -p "$T/run/vfs/app_card/PALM"
  [ "$3" = - ] || printf '%s\n' "$3" > "$T/run/vfs/app_card/PALM/pixelstyle"
  [ "$4" = - ] || printf '%s\n' "$4" > "$T/run/vfs/app_card/PALM/rotate"
  got=$(cd "$T/run" && "$LUA" "$T/stub.lua" "$ROOT/pumpkinos-kindle/$1" "${2%x*}" "${2#*x}" 2>"$T/log")
  n=$((n + 1))
  if [ "$got" = "$5 true Home" ]; then echo "ok   $1 $2 style=$3 rotate=$4: $5 ($(cat "$T/log"))"
  else echo "FAIL $1 $2 style=$3 rotate=$4: got '$got', want '$5 true Home' ($(cat "$T/log"))"; fail=$((fail + 1)); fi
}
for s in pumpkin_kindle.lua pumpkin_sim.lua; do
  # Sharp is the default: no file, an empty one or any other word. Only the word retro gives Retro, exactly what the scripts passed
  # before pixel styles existed ((544 * w) // h, 480)
  check $s 1072x1448 - - "536 660"
  check $s 1072x1448 retro - "402 480"
  check $s 1072x1448 "  retro  " - "402 480"
  check $s 1072x1448 garbage - "536 660"
  check $s 1072x1448 "" - "536 660"
  check $s 1072x1448 Sharp - "536 660"
  check $s 1072x1448 sharp - "536 660"
  check $s 1072x1448 "  sharp  " - "536 660"    # spaces around it
  check $s 1072x1448 sharp 0 "536 660"
  check $s 1072x1448 sharp 180 "536 660"        # upside down: the same grid
  check $s 1072x1448 sharp 90 "536 660"         # turned at start: the same grid, so upright is sharp again
  check $s 1072x1448 sharp 270 "536 660"
  check $s 1072x1448 retro 90 "402 480"
  check $s 1264x1680 - - "632 776"
  check $s 1264x1680 retro - "409 480"
  check $s 1264x1680 sharp - "632 776"
  check $s 1263x1679 sharp - "631 775"          # odd sizes: rounded down
  check $s 758x1024 - - "402 480"          # the default Sharp is too low here: Retro
  check $s 758x1024 sharp - "402 480"           # 1024 / 2 - 64 = 448: lower than 480, Retro
  check $s 1100x1088 sharp - "550 480"          # 1088 / 2 - 64 = 480: just enough
  check $s 1100x1086 sharp - "551 480"          # 479: Retro ((544 * 1100) // 1086)
done
echo "$((n - fail)) of $n passed"
[ $fail = 0 ]
