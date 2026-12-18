#!/bin/sh
# lua.sh OUT: build the Lua the Kindle runs (PumpkinOS's copy, 32-bit integers) as the program OUT, for the checks.
set -e
out=$(cd "$(dirname "$1")" && pwd)/$(basename "$1")
d=$(mktemp -d)
curl -fsSL https://codeload.github.com/migueletto/PumpkinOS/tar.gz/8e21469 | tar xz -C "$d" --strip-components=1
cd "$d/src/lua"
cc -O1 -o "$out" -DLUA_COMPAT_5_2 -DLUA_INT_TYPE=1 -DLUA_FLOAT_TYPE=2 -DLUA_USE_POSIX \
   $(ls *.c | grep -v -e '^luac\.c$' -e '^script_lua\.c$') -lm
