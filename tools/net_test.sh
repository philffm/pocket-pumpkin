#!/bin/sh
# The line network of Transit (departures.lua, mode "net") on a small made-up answer. usage: sh tools/net_test.sh
cd "$(dirname "$0")/../pumpkinos-kindle" || exit 1
LUA=${LUA:-$(command -v lua5.1 || command -v lua || command -v luajit)}
[ -n "$LUA" ] || { echo "no lua here: skipped"; exit 0; }
seg() {  # seg MODE LINE FROM LAT LON TO LAT LON
  printf '{"mode":"%s","trips":[{"routeShortName":"%s"}],"from":{"name":"%s","lat":%s,"lon":%s},"to":{"name":"%s","lat":%s,"lon":%s},"polyline":"??"}' "$@"
}
out=$( { printf '['
  seg SUBWAY U1 "Town (River) Old Market" 50.100 8.600 "Town (River) Central" 50.110 8.610; printf ,
  seg SUBWAY U1 "Town (River) Central" 50.110 8.610 "Town (River) Old Market" 50.100 8.600; printf ,
  seg SUBWAY U1 "Town (River) Central" 50.110 8.610 "Town (River) Hill" 50.120 8.620; printf ,
  seg METRO S1 "Town (River) West" 50.110 8.560 "Town (River) Central tief" 50.1105 8.6105; printf ,
  seg BUS 30 "Town (River) Central" 50.110 8.610 "Town (River) Depot" 50.140 8.650
  printf ']'; } | "$LUA" departures.lua net 0 50.110 8.610 )
fail=0
check() { if printf '%s\n' "$out" | grep -q "$1"; then echo "ok   $2"; else echo "FAIL $2"; fail=1; fi; }
count() { n=$(printf '%s\n' "$out" | grep -c "^$1"); if [ "$n" = "$2" ]; then echo "ok   $3"; else echo "FAIL $3 ($n)"; fail=1; fi; }
count S 4 "four stations: the low-level platform joins its station, the bus stop is left out"
count E 3 "three stretches: both directions are one"
check '	1	Central	S1$' "the station where two kinds meet is marked (the S1 ends there), and the town's name is left off"
check '	Old Market	U1$' "a line's end carries its number"
check '	West	S1$' "a suburban train is told from the underground"
check '^H	' "the place itself is told"
# a town with more stops than the app holds: the trams are left out, the rest stays
out=$( { printf '['
  seg SUBWAY U1 "Old Market" 50.100 8.600 "Central" 50.110 8.610
  i=0; while [ $i -lt 520 ]; do printf ,; seg TRAM 1 "Stop $i" 50.$((200 + i)) 8.700 "Stop $((i + 1))" 50.$((201 + i)) 8.700; i=$((i + 1)); done
  printf ']'; } | "$LUA" departures.lua net 0 50.110 8.610 )
count S 2 "too many stops: the trams are left out"
count E 1 "and the underground stays"
exit $fail
