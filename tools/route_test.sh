#!/bin/sh
# Bike routes for Offgrid: tools/osmpack/graph.py (which ways, one way streets), tools/route/route.c (the shortest allowed way)
# and pumpkinos-kindle/route.sh (the app's requests), on a small made-up street grid.
# Needs python3 and a C compiler (CC, default cc). Run: sh tools/route_test.sh   (SH="busybox sh" or SH=dash for the helper)
#
#   lat 50.0030  D0 ---- D1 ---- D2 ---- D3 ---- D4    one way, west only (oneway=-1)
#                |       |                       |
#   lat 50.0020  C0 -->- C1 -->- C2 -->- C3 -->- C4    one way, east only;  C1-B1 motorway, C3-D3 service access=private
#                |       |               |       |                          B3-C3 footway (no bicycle)
#   lat 50.0010  B0 ---- B1 ---- B2 ---- B3 ---- B4    oneway=yes + oneway:bicycle=no (both ways by bike)
#                |    /          |       |       |     A2-B2 steps, A3-B3 footway bicycle=yes, A0-B1 residential surface=sand
#   lat 50.0000  A0 ---- A1 ---- A2 ---- A3 ---- A4    two way;  A1-D1 primary bridge over B and C (no shared node)
#   lon 8.000 to 8.004 (71.5 m apart); rows 111.2 m apart. Columns 0 and 4 are two way streets.
TL=$(cd "$(dirname "$0")" && pwd)
H=$(cd "$TL/../pumpkinos-kindle" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
SH=${SH:-sh}
fail=0 n=0
chk() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=$((fail + 1)); fi; }
near() { [ "$2" -ge $(($3 - 2)) ] 2>/dev/null && [ "$2" -le $(($3 + 2)) ] && chk "$1" "$3" "$3" || chk "$1" "$2" "$3 (+-2)"; }

# ---------------------------------------------------------------- the street grid
{
  echo '<?xml version="1.0" encoding="UTF-8"?>'; echo '<osm version="0.6">'
  for r in 0 1 2 3; do for c in 0 1 2 3 4; do
    echo " <node id=\"$((r * 10 + c + 1))\" lat=\"50.00${r}0\" lon=\"8.00${c}0\"/>"; done; done
  echo ' <node id="91" lat="50.0010" lon="8.0011"/>'; echo ' <node id="92" lat="50.0020" lon="8.0011"/>'
  way() { id=$1 nodes=$2; shift 2; echo " <way id=\"$id\">"; for x in $nodes; do echo "  <nd ref=\"$x\"/>"; done
          for kv in "$@"; do echo "  <tag k=\"${kv%%=*}\" v=\"${kv#*=}\"/>"; done; echo " </way>"; }
  way 1 "1 2 3 4 5" highway=residential
  way 2 "11 12 13 14 15" highway=residential oneway=yes oneway:bicycle=no
  way 3 "21 22 23 24 25" highway=residential oneway=yes
  way 4 "31 32 33 34 35" highway=residential oneway=-1
  way 5 "1 11 21 31" highway=residential
  way 6 "5 15 25 35" highway=residential
  way 7 "3 13" highway=steps
  way 8 "12 22" highway=motorway
  way 9 "24 34" highway=service access=private
  way 10 "14 24" highway=footway
  way 11 "4 14" highway=footway bicycle=yes
  way 12 "2 91 92 32" highway=primary bridge=yes layer=1
  way 13 "1 12" highway=residential surface=sand
  way 14 "22 32" highway=construction
  echo '</osm>'
} > "$T/grid.osm"
mkdir -p "$T/P/Offgrid/maps/test" "$T/P/Offgrid/maps/nograph"
python3 -I "$TL/osmpack/graph.py" build "$T/grid.osm" "$T/P/Offgrid/maps/test/graph" 2> "$T/build.log"
G=$T/P/Offgrid/maps/test/graph
chk "graph: built" "$(test -s "$G" && echo y)" y
# 12 junctions: a node where only two alike segments meet is none (A2, A4, B2, C1-C3, D2, D3); the bridge's own points
# are shape (2), and so is A4, the corner (1)
chk "graph: junctions only, none where the bridge crosses B and C" "$(python3 -I "$TL/osmpack/graph.py" stats "$G" | head -1 | sed 's/.*MB; //')" \
    "12 nodes, 17 segments, 3 shape points"
chk "graph: no steps, motorway, private service, plain footway or construction" \
    "$(python3 -I "$TL/osmpack/graph.py" stats "$G" | sed -n 's/.*km per class: //p' | sed 's/ [0-9]*//g')" "footway,residential,primary"
chk "graph: one way segments (C0-C4; D0-D1 and D1-D4)" "$(python3 -I "$TL/osmpack/graph.py" stats "$G" | sed -n 's/.*one way: \([0-9]*\).*/\1/p')" 3

# ---------------------------------------------------------------- the router
R=${ROUTE_BIN:-$T/route}
[ -n "${ROUTE_BIN:-}" ] || ${CC:-cc} -O2 -Wall -o "$R" "$TL/route/route.c" -lm || { echo "FAIL route.c does not build"; exit 1; }
A0="50.0000 8.0000" A2="50.0000 8.0020" B0="50.0010 8.0000" B1="50.0010 8.0010" B2="50.0010 8.0020" B3="50.0010 8.0030" B4="50.0010 8.0040"
C0="50.0020 8.0000" C1="50.0020 8.0010" C3="50.0020 8.0030" C4="50.0020 8.0040" D0="50.0030 8.0000" D3="50.0030 8.0030" D4="50.0030 8.0040"
rt() {   # name, from, to, metres: the length, and every segment allowed and the right way
  name=$1; shift
  "$R" -s "$G" $1 $2 $3 $4 > "$T/r.txt"; m=$(head -n 1 "$T/r.txt" | cut -d' ' -f2)
  near "$name: length" "$m" "$5"
  chk "$name: allowed segments only, joined, the right way" "$(python3 -I "$TL/osmpack/graph.py" verify "$G" "$T/r.txt" | tail -n 1 | sed 's/.* checked, //')" "0 problems"
}
rt "C0 to C4, with the one way" $C0 $C4 286
rt "C4 to C0, against the one way: round by B or D" $C4 $C0 508
rt "D0 to D4, against oneway=-1: round by C" $D0 $D4 508
rt "B4 to B0, oneway:bicycle=no: straight" $B4 $B0 286
rt "A2 to B2, no steps: by the footway with bicycle=yes" $A2 $B2 254
rt "B1 to C1, no motorway, no turn off the bridge" $B1 $C1 254
rt "C3 to D3, no private service" $C3 $D3 254
rt "B3 to C3, no footway without bicycle, no one way the wrong way" $B3 $C3 540
rt "A0 to B1, not over the sand" $A0 $B1 183
"$R" "$G" $C1 $C3 > "$T/r.txt"
chk "a route: points start and end at the places" "$(sed -n '2p;$p' "$T/r.txt" | tr '\n' ' ')" "50.00200 8.00100 50.00200 8.00300 "
chk "a route: the count of points is right" "$(($(wc -l < "$T/r.txt") - 1))" "$(head -n 1 "$T/r.txt" | cut -d' ' -f6)"
chk "a route: minutes at 18 km/h" "$(head -n 1 "$T/r.txt" | cut -d' ' -f3)" 1
"$R" "$G" 50.0006 8.0022 $C3 > "$T/r.txt"
chk "a point between ways: put on the nearest (B, 44 m away)" "$(head -n 1 "$T/r.txt" | cut -d' ' -f4)" 44
"$R" "$G" 50.0050 8.0020 $C3 > "$T/r.txt"
chk "a point 200 m off: a note" "$(sed -n 2p "$T/r.txt")" "note The start is 222 m from the nearest way."
"$R" "$G" 50.1000 8.0000 $C3 > "$T/r.txt"; r=$?
chk "a point 11 km away: refused" "$r $(cat "$T/r.txt")" "1 error: The start is more than 5 km from any way on this map."
"$R" "$G" $C3 91 8 > "$T/r.txt"; r=$?
chk "not on the earth: refused" "$r $(cat "$T/r.txt")" "1 error: The points are not on the earth."
"$R" "$T/none" $C3 $C1 > "$T/r.txt"; r=$?
chk "no graph: refused" "$r $(cat "$T/r.txt")" "1 error: This map has no route data. Make it with tools/osmpack/graph.py."
head -c 200 "$G" > "$T/cut"; "$R" "$T/cut" $C3 $C1 > "$T/r.txt"; r=$?
chk "a cut graph: refused" "$r $(cat "$T/r.txt")" "1 error: The route data of this map is damaged."

# ---------------------------------------------------------------- the helper
O=$T/P/Offgrid
export ROUTE_PALM=$T/P ROUTE_BIN=$R ROUTE_ONCE=1 ROUTE_LOG=$T/log PAUSESLEEP=1
run() { for r in "$@"; do printf '%s\n' "$r" >> "$O/routereq"; done; $SH "$H/route.sh"; }
st() { cat "$O/routestatus"; }
has() { [ -e "$1" ] && echo y || echo n; }
ROUTE_ONCE= $SH "$H/route.sh" > /dev/null 2>&1 & BG=$!   # a first start: idle
sleep 2; kill $BG; wait $BG 2>/dev/null
chk "helper start: idle" "$(st)" idle
run "route test $C4 $C0"
chk "helper: a route" "$(st) $(head -n 1 "$O/route" | cut -d' ' -f1,2)" "ok ok 508"
chk "helper: nothing left over" "$(ls "$O" | tr '\n' ' ')" "maps route routestatus "
run clear
chk "helper: clear" "$(st) $(has "$O/route")" "idle n"
run "route test $C0 $C4" "route test $C4 $C0"
chk "helper: of two requests the last" "$(head -n 1 "$O/route" | cut -d' ' -f2)" 508
run "route ../test $C0 $C4"
chk "helper: a path as map: refused, the old route gone" "$(st) $(has "$O/route")" "error: No such map. n"
run "route test 50.0x 8 50 8"
chk "helper: not a number: refused" "$(st)" "error: That is not a place."
run "route test 5-0 8 50 8"
chk "helper: a minus inside: refused" "$(st)" "error: That is not a place."
run 'route test * * * *'
chk "helper: a star: refused (no file names)" "$(st)" "error: That is not a place."
run "route test $C0"
chk "helper: too few numbers: refused" "$(st)" "error: That is not a place."
run "route nograph $C0 $C4"
chk "helper: a map without route data" "$(st)" "error: This map has no route data yet. Get the map again when it has."
run "route test 50.1 8.0 $C4"
chk "helper: the program's own error" "$(st) $(has "$O/route")" "error: The start is more than 5 km from any way on this map. n"
(export ROUTE_BIN=$T/nothere; run "route test $C0 $C4")
chk "helper: no program" "$(st)" "error: The route program is missing (bin/route). Install Palm OS again."
printf '#!/bin/sh\nsleep 30\n' > "$T/slow"; chmod +x "$T/slow"
(export ROUTE_BIN=$T/slow ROUTE_WAIT=1; run "route test $C0 $C4")
chk "helper: a program that hangs is stopped" "$(st) $(has "$O/route.tmp")" "error: The route took too long. n"
printf '#!/bin/sh\necho garbage\n' > "$T/bad"; chmod +x "$T/bad"
(export ROUTE_BIN=$T/bad; run "route test $C0 $C4")
chk "helper: output that is not a route" "$(st) $(has "$O/route")" "error: The route could not be made. n"
# running: answers within a few seconds
rm -f "$O/routereq"
ROUTE_ONCE= $SH "$H/route.sh" > /dev/null 2>&1 & BG=$!
sleep 1; echo "route test $C4 $C0" >> "$O/routereq"
i=0; until [ "$(st)" = ok ]; do i=$((i + 1)); [ $i -gt 20 ] && break; sleep 0.25; done
chk "helper running: answers" "$(st) $(head -n 1 "$O/route" | cut -d' ' -f2)" "ok 508"
kill $BG; i=0; while kill -0 $BG 2>/dev/null; do i=$((i + 1)); [ $i -gt 12 ] && break; sleep 0.25; done
chk "helper: ends on TERM" "$(kill -0 $BG 2>/dev/null && echo runs || echo ended)" ended
grep -q '50\.0\|8\.00' "$T/log" && { echo "FAIL the log holds a place"; fail=$((fail + 1)); }
echo "$((n - fail)) ok, $fail failed"
[ $fail = 0 ]
