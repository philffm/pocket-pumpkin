#!/bin/sh
# mapbuild (tools/mapbuild): the same pack as tools/osmpack/osmpack.py + graph.py make from the same extract, and no pack
# from a cut, broken or unsorted one. The extract is tools/mapbuild/test.osm (made up: streets, a cycleway one way, a lake
# from a relation, a loop, a way cut at the edge, names with &amp; and umlauts ...). With MAPBUILD_OSM=REGION.osm.gz also a
# real one (Frankfurt: a minute for mapbuild, two for Python and about 1 GB of memory for it).
# graph.py puts nodes of the same 10 m cell in Python's set order; mapbuild by node: the graph is compared byte for byte
# with graph.py so changed (sorted(sorted(used), key=z)), and segment by segment with graph.py as it is.
# Needs python3, gzip and a C compiler (CC, default cc). Run: sh tools/mapbuild_test.sh
TL=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
trap 'rm -rf "$T"' EXIT
fail=0 n=0
chk() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=$((fail + 1)); fi; }
${CC:-cc} -O2 -Wall -ffp-contract=off -o "$T/mapbuild" "$TL/mapbuild/mapbuild.c" -lm || { echo "FAIL cannot compile mapbuild"; exit 1; }
sed 's/gn = sorted(used, key=z)/gn = sorted(sorted(used), key=z)/' "$TL/osmpack/graph.py" > "$T/graph_sorted.py"
cat > "$T/canon.py" <<'EOF'
import sys, collections
sys.path.insert(0, sys.argv[3])
from graph import Graph
def swap(fl): return (fl & ~3) | ((fl & 1) << 1) | ((fl & 2) >> 1)
def canon(path):
    g = Graph(path); out = collections.Counter()
    for a, b, L, c, fl, f, sh in g.segs:
        A, B = g.nodes[a], g.nodes[b]
        if (A, sh) > (B, sh[::-1]) if A == B else A > B: A, B, sh, fl = B, A, sh[::-1], swap(fl)
        out[(A, B, L, c, fl, f, tuple(sh))] += 1
    return sorted(g.nodes), out
print("same" if canon(sys.argv[1]) == canon(sys.argv[2]) else "differ")
EOF

same() {   # same NAME OSM.gz: mapbuild and the Python tools on one extract
  py=$T/py-$1 mb=$T/mb-$1
  python3 -I "$TL/osmpack/osmpack.py" extract "$2" "$T/cache" 2>/dev/null &&
    python3 -I "$TL/osmpack/osmpack.py" build "$T/cache" "$py" --name "Test Land" --date 2026-12-21 --source "a test" 2>/dev/null &&
    python3 -I "$TL/osmpack/graph.py" build "$2" "$py/graph" 2>/dev/null &&
    python3 -I "$T/graph_sorted.py" build "$2" "$T/graph_sorted" 2>/dev/null || { echo "FAIL $1: the Python tools failed"; fail=$((fail + 1)); return; }
  gzip -dc "$2" | "$T/mapbuild" "$mb" "$T/work" --name "Test Land" --date 2026-12-21 --source "a test" 2>"$T/err"
  chk "$1: mapbuild ends well" "$?" 0
  chk "$1: the same files" "$(ls "$mb" | tr '\n' ' ')" "$(ls "$py" | tr '\n' ' ')"
  for f in info l0.idx l0.dat l1.idx l1.dat l2.idx l2.dat places; do
    [ -f "$py/$f" ] || continue
    chk "$1: $f byte for byte" "$(cmp "$py/$f" "$mb/$f" >/dev/null 2>&1 && echo same)" same
  done
  chk "$1: graph byte for byte (graph.py sorted)" "$(cmp "$T/graph_sorted" "$mb/graph" >/dev/null 2>&1 && echo same)" same
  chk "$1: graph segment by segment (graph.py as it is)" "$(python3 -I "$T/canon.py" "$py/graph" "$mb/graph" "$TL/osmpack")" same
  chk "$1: the work folder gone" "$(ls "$T/work" 2>&1 | grep -c .)" 1
}

gzip -c < "$TL/mapbuild/test.osm" > "$T/test.osm.gz"
same "made up" "$T/test.osm.gz"
grep -q '^places: [1-9]' "$T/err" && grep -q '^graph: [1-9]' "$T/err"
chk "made up: places and a graph in it" "$?" 0
# more places than the app reads (osmpack PLACES_MAX): no places file, the rest as osmpack (the made up one and 40001 taps)
awk '/<way id="100"/ { for (i = 1; i <= 40001; i++) printf "  <node id=\"%d\" lat=\"50.0%04d\" lon=\"8.01%02d\">\n    <tag k=\"amenity\" v=\"drinking_water\"/>\n  </node>\n", 1000 + i, i % 2000, int(i / 2000) } { print }' \
  "$TL/mapbuild/test.osm" | gzip -c > "$T/many.osm.gz"
same "too many places" "$T/many.osm.gz"
chk "too many places: no places file" "$(ls "$T/mb-too many places/places" 2>/dev/null)" ""
[ -n "${MAPBUILD_OSM:-}" ] && same "$(basename "$MAPBUILD_OSM")" "$MAPBUILD_OSM"

# what must give no pack: exit 1, nothing in the pack's folder, the work folder gone
bad() {   # bad WHAT WANT-IN-MESSAGE < XML (not in a pipe: the counts would stay in a subshell)
  rm -rf "$T/o" "$T/w"
  "$T/mapbuild" "$T/o" "$T/w" > /dev/null 2> "$T/err"
  chk "$1: refused" "$?" 1
  chk "$1: the reason" "$(grep -c "$2" "$T/err")" 1
  chk "$1: no pack, no work files" "$(ls -d "$T/o" "$T/w" 2>/dev/null)" ""
}
head -c 3000 "$TL/mapbuild/test.osm" > "$T/in"; bad "cut short" "stopped before </osm>" < "$T/in"
head -c 50000 /dev/urandom | gzip -dc > "$T/in" 2>/dev/null; bad "not XML" "stopped before </osm>" < "$T/in"
bad "nothing" "stopped before </osm>" < /dev/null
sed 's/<node id="2" /<node id="0" /' "$TL/mapbuild/test.osm" > "$T/in"; bad "nodes not sorted" "not sorted" < "$T/in"
awk '/<way id="101"/ { print "  <node id=\"5000\" lat=\"50.001\" lon=\"8.001\"/>" } { print }' "$TL/mapbuild/test.osm" > "$T/in"
bad "a node after the ways" "not sorted" < "$T/in"
rm -rf "$T/o"; mkdir "$T/o"; : > "$T/o/keep"
gzip -dc "$T/test.osm.gz" | head -c 5000 | "$T/mapbuild" "$T/o" "$T/w" 2>/dev/null
chk "a folder that was there: kept, with what was in it" "$(ls "$T/o")" keep
gzip -dc "$T/test.osm.gz" | "$T/mapbuild" "$T/o2" "$T/w" --no-graph --no-places 2>/dev/null
chk "--no-graph --no-places" "$(ls "$T/o2" | tr '\n' ' ')" "info l0.dat l0.idx l1.dat l1.idx l2.dat l2.idx "
echo "$((n - fail)) ok, $fail failed"
[ $fail = 0 ]
