#!/bin/sh
# maps.sh (pumpkinos-kindle): the map catalog, downloads, checks and removal for Offgrid, against tools/maps-mock/mock.py
# (a local web server) and made-up packs. One turn per step (MAPS_ONCE), Wi-Fi faked with MAPS_WIFI.
# Then maps built on the Kindle ("osm" lines, "build"): tools/mapbuild/test.osm served as an .osm.gz and streamed
# through gzip into tools/mapbuild compiled for this computer (CC, default cc), never saved; room and memory faked with
# MAPS_FREEKB and MAPS_MEMKB (room also with a made-up df), Wi-Fi going away with MAPS_WIFI=@FILE.
# Needs python3, curl, gzip and a C compiler. Run: sh tools/maps_test.sh   (SH="busybox sh" or SH=dash for the helper)
H=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd)
TL=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
PORT=${PORT:-$((20000 + $$ % 20000))}
B=http://127.0.0.1:$PORT
mkdir -p "$T/www" "$T/pk" "$T/P/Offgrid"
python3 -I "$TL/maps-mock/mock.py" "$PORT" "$T/www" > "$T/mock.log" 2>&1 & MP=$!
trap 'kill $MP 2>/dev/null; wait $MP 2>/dev/null; rm -rf "$T"' EXIT
export MAPS_PALM=$T/P MAPS_URL=$B/maps.txt MAPS_WIFI=1 MAPS_ONCE=1 MAPS_LOG=$T/log PAUSESLEEP=1 TMPDIR=$T
SH=${SH:-sh}
O=$T/P/Offgrid MD=$T/P/Offgrid/maps
fail=0 n=0
chk() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=$((fail + 1)); fi; }
has() { [ -e "$1" ] && echo y || echo n; }
run() { for r in "$@"; do printf '%s\n' "$r" >> "$O/mapreq"; done; $SH "$H/maps.sh"; }
st() { cat "$O/mapstatus"; }
row() { grep "^$1|" "$O/maplist"; }
left() { ls -a "$MD" 2>/dev/null | grep '^\.[a-z]' | tr '\n' ' '; }   # what a download leaves behind (it must not)

# a small pack (random tiles: 60 KB, so a download takes a moment) and its tarball
printf 'name Testland\nbbox 50 8 50.1 8.1\nlat0 50\nlevels 400 1600 6400\ngrid0 1 1\ndate 2026-12-21\n' > "$T/pk/info"
head -c 60000 /dev/urandom > "$T/pk/l0.dat"; head -c 16 /dev/urandom > "$T/pk/l0.idx"
LINE=$(python3 -I "$TL/osmpack/make_catalog.py" "$T/pk" small "$T/www/small.tar" "$B/small.tar")
SUM=$(echo "$LINE" | cut -d'|' -f4) BYTES=$(echo "$LINE" | cut -d'|' -f3)
chk "make_catalog: the line" "$(echo "$LINE" | cut -d'|' -f1,2,5,6)" "small|Testland|$B/small.tar|info,l0.dat,l0.idx"
chk "make_catalog: the same tarball twice" "$(python3 -I "$TL/osmpack/make_catalog.py" "$T/pk" small "$T/b.tar" "$B/small.tar")" "$LINE"
chk "make_catalog: no ._ files or folders inside" "$(tar -tf "$T/www/small.tar" | tr '\n' ' ')" "info l0.dat l0.idx "
# a tarball with a name outside the folder, one with info as a link to /etc/passwd
python3 -I -c "
import io, tarfile, sys
d = sys.argv[1]
with tarfile.open(d + '/evil.tar', 'w', format=tarfile.USTAR_FORMAT) as t:
    for n in ('info', '../evil'):
        ti = tarfile.TarInfo(n); ti.size = 4; t.addfile(ti, io.BytesIO(b'evil'))
with tarfile.open(d + '/link.tar', 'w', format=tarfile.USTAR_FORMAT) as t:
    ti = tarfile.TarInfo('info'); ti.type = tarfile.SYMTYPE; ti.linkname = '/etc/passwd'; t.addfile(ti)
" "$T/www"
sz() { wc -c < "$1" | tr -d ' '; }
sm() { if command -v sha256sum >/dev/null 2>&1; then sha256sum "$1" | cut -d' ' -f1; else shasum -a 256 "$1" | cut -d' ' -f1; fi; }
cat > "$T/www/maps.txt" <<EOF
# a comment
small|Testland|$BYTES|$SUM|$B/small.tar|info,l0.dat,l0.idx
badsum|Wrong sum|$BYTES|$(echo "$SUM" | tr 'a-f0-9' 'b-f0-9a')|$B/small.tar|info,l0.dat,l0.idx
half|Half way|$BYTES|$SUM|$B/half/small.tar|info,l0.dat,l0.idx
slow|Stalls|$BYTES|$SUM|$B/slow/small.tar|info,l0.dat,l0.idx
gone|Not there|$BYTES|$SUM|$B/nothing.tar|info,l0.dat,l0.idx
small2|Wrong size|$((BYTES + 512))|$SUM|$B/small.tar|info,l0.dat,l0.idx
evil|Evil|$(sz "$T/www/evil.tar")|$(sm "$T/www/evil.tar")|$B/evil.tar|info
link|Link|$(sz "$T/www/link.tar")|$(sm "$T/www/link.tar")|$B/link.tar|info
Bad Id|Bad|$BYTES|$SUM|$B/small.tar|info
short|Short sum|$BYTES|abc|$B/small.tar|info
dots|Dots|$BYTES|$SUM|$B/small.tar|info,../x
ftp|Not http|$BYTES|$SUM|ftp://127.0.0.1/small.tar|info
EOF

# ---------------------------------------------------------------- the list
MAPS_ONCE= $SH "$H/maps.sh" > /dev/null 2>&1 & BG=$!   # a first start: idle, nothing asked
sleep 2; kill $BG; wait $BG 2>/dev/null
chk "start: idle" "$(st)" "idle"
(export MAPS_WIFI=0; run list)   # in a subshell: only for this step
chk "list without Wi-Fi: refused" "$(st)" "error: No Wi-Fi. Maps and their list come only over Wi-Fi."
chk "list without Wi-Fi: nothing asked" "$(has "$O/mapcat.txt")" n
run list
chk "list: status" "$(st)" "ok 8 maps in the list."
chk "list: good lines only, in order" "$(cut -d'|' -f1 "$O/maplist" | tr '\n' ' ')" "small badsum half slow gone small2 evil link "
chk "list: a row" "$(row small)" "small|Testland|$BYTES|new"
chk "list: the catalog kept" "$(has "$O/mapcat.txt")" y
(export MAPS_URL=$B/nothing.txt; run list)   # in a subshell: only for this step
chk "list from a wrong address: error" "$(st)" "error: Could not fetch the list of maps (curl 22)."
chk "list from a wrong address: the old list kept" "$(wc -l < "$O/maplist" | tr -d ' ')" 8

# ---------------------------------------------------------------- downloads
(export MAPS_WIFI=0; run "get small")   # in a subshell: only for this step
chk "get without Wi-Fi: refused" "$(st)" "error: No Wi-Fi. Maps come only over Wi-Fi."
chk "get without Wi-Fi: nothing there" "$(has "$MD/small")$(left)" n
run "get small"
chk "get: status" "$(st)" "ok Testland is installed."
chk "get: the files" "$(ls "$MD/small" | tr '\n' ' ')" "info l0.dat l0.idx sha256 "
chk "get: as they were" "$(cmp "$T/pk/l0.dat" "$MD/small/l0.dat" && echo same)" same
chk "get: the tarball deleted" "$(left)" ""
chk "get: the list says have" "$(row small | cut -d'|' -f4)" have
run "get small"
chk "get again: nothing fetched" "$(st)" "ok Testland is installed."
run "get badsum"
chk "wrong SHA-256: refused" "$(st)" "error: Wrong sum is not what the list says (SHA-256). Deleted."
chk "wrong SHA-256: nothing installed, nothing left" "$(has "$MD/badsum")$(left)" n
run "get half"
chk "stops half way: error" "$(st)" "error: The download of Half way stopped (curl 18). Nothing was installed."
chk "stops half way: nothing installed, nothing left" "$(has "$MD/half")$(left)" n
(export MAPS_STALL=2; run "get slow")   # in a subshell: only for this step
chk "stalls: error" "$(st)" "error: The download of Stalls stopped (curl 28). Nothing was installed."
chk "stalls: nothing installed, nothing left" "$(has "$MD/slow")$(left)" n
run "get gone"
chk "not on the server: error" "$(st)" "error: The download of Not there stopped (curl 22). Nothing was installed."
chk "not on the server: nothing left" "$(has "$MD/gone")$(left)" n
run "get small2"
chk "other size: refused" "$(st)" "error: Wrong size came in a different size than the list says. Deleted."
chk "other size: nothing installed, nothing left" "$(has "$MD/small2")$(left)" n
run "get evil"
chk "a name outside the folder: refused" "$(st)" "error: Evil holds other files than the list says. Deleted."
chk "a name outside the folder: nothing written" "$(has "$MD/evil")$(has "$O/evil")$(has "$T/P/evil")$(left)" nnn
run "get link"
chk "a link in place of a file: refused" "$(st)" "error: Link holds other files than the list says. Deleted."
chk "a link: nothing installed, nothing left" "$(has "$MD/link")$(left)" n
run "get Bad"
chk "a bad id: refused" "$(st)" "error: No such map."
run "get dots"
chk "a bad line: not in the list" "$(st)" "error: dots is not in the list of maps."
run "get ../small"
chk "a path as id: refused" "$(st)" "error: No such map."
chk "after all that: only small installed" "$(ls -a "$MD" | tr '\n' ' ')" ". .. small "

# ---------------------------------------------------------------- update, packs copied by hand, remove
sed "s/^small|Testland|$BYTES|$SUM|/small|Testland|$BYTES|$(echo "$SUM" | tr 'a-f0-9' 'b-f0-9a')|/" "$T/www/maps.txt" > "$T/www/m2" && mv "$T/www/m2" "$T/www/maps.txt"
run list
chk "a new version in the catalog: update" "$(row small | cut -d'|' -f4)" update
mkdir -p "$MD/hand" "$MD/half"; cp "$T/pk/info" "$MD/hand/"; cp "$T/pk/info" "$MD/half/"
run list
chk "copied by hand, not in the catalog: local" "$(row hand | cut -d'|' -f2,4)" "Testland|local"
chk "copied by hand, in the catalog: have" "$(row half | cut -d'|' -f4)" have
run "remove hand"
chk "remove: status" "$(st)" "ok Removed."
chk "remove: gone, and from the list" "$(has "$MD/hand")$(row hand)" n
run "remove ../Offgrid"
chk "remove a path: refused" "$(st)$(has "$O")" "error: No such map on the Kindle.y"
run "remove nothere"
chk "remove what is not there: error" "$(st)" "error: No such map on the Kindle."
# an update that fails keeps the installed pack
run "get small"
chk "a failed update: refused" "$(st)" "error: Testland is not what the list says (SHA-256). Deleted."
chk "a failed update: the old pack kept" "$(ls "$MD/small" | tr '\n' ' ')" "info l0.dat l0.idx sha256 "

# ---------------------------------------------------------------- the helper running: progress, stop, TERM
rm -f "$O/mapreq" "$O/mapstatus"
MAPS_ONCE= MAPS_STALL=60 $SH "$H/maps.sh" > /dev/null 2>&1 & BG=$!
sleep 1
echo "get slow" >> "$O/mapreq"
i=0; until grep -q '^busy get slow [1-9]' "$O/mapstatus" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
chk "running: progress in steps of 5 (half sent: 40 to 50, as curl writes)" "$(st | sed 's/ 4[05]$/ 50/')" "busy get slow 50"
chk "running: a part on the card meanwhile" "$(left)" ".slow.part "
echo stop >> "$O/mapreq"
i=0; until grep -q '^ok' "$O/mapstatus" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
chk "stop: status" "$(st)" "ok Stopped."
chk "stop: nothing left" "$(has "$MD/slow")$(left)" n
echo "get slow" >> "$O/mapreq"
i=0; until grep -q '^busy get slow' "$O/mapstatus" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
kill $BG
i=0; while kill -0 $BG 2>/dev/null; do i=$((i + 1)); [ $i -gt 16 ] && break; sleep 0.25; done   # it ends after its 1 s wait
chk "TERM during a download: the helper ends" "$(kill -0 $BG 2>/dev/null && echo runs || echo ended)" ended
MAPS_ONCE=1 $SH "$H/maps.sh"
chk "next start: what was cut short is gone" "$(has "$MD/slow")$(left)" n
# ---------------------------------------------------------------- maps built on the Kindle from an OSM extract
${CC:-cc} -O2 -ffp-contract=off -o "$T/mapbuild" "$TL/mapbuild/mapbuild.c" -lm || { echo "FAIL cannot compile mapbuild"; exit 1; }
export MAPS_MAPBUILD=$T/mapbuild
gzip -c < "$TL/mapbuild/test.osm" > "$T/www/fx.osm.gz"
head -c 4000 "$TL/mapbuild/test.osm" | gzip -c > "$T/www/cut.osm.gz"   # gzip whole, the XML cut
head -c 3000 /dev/urandom > "$T/www/bad.osm.gz"                         # no gzip at all
# a bigger one, whole and sorted (60 000 more nodes): cut half way it is still a good gzip, so mapbuild reads it as it comes
awk '/<way id="100"/ { for (i = 0; i < 60000; i++) printf "  <node id=\"%d\" lat=\"50.001\" lon=\"8.001\" user=\"padding padding padding padding\"/>\n", 100000 + i } { print }' \
  "$TL/mapbuild/test.osm" | gzip -c > "$T/www/big.osm.gz"
# not sorted at the top, then 7 MB more (mapbuild reads 2 to 4 MB ahead): mapbuild stops early, gzip loses its reader (the reason must be mapbuild's)
sed 's/<node id="2" /<node id="0" /' "$TL/mapbuild/test.osm" |
  awk '/<way id="100"/ { for (i = 0; i < 60000; i++) printf "  <node id=\"%d\" lat=\"50.001\" lon=\"8.001\" user=\"padding padding padding padding\"/>\n", 100000 + i } { print }' |
  gzip -c > "$T/www/unsorted.osm.gz"
GZB=$(sz "$T/www/fx.osm.gz") BIGB=$(sz "$T/www/big.osm.gz")
HHB=231500000   # Hamburg's size: 1.2 asked 304 MB of room for it
cat > "$T/www/maps.txt" <<EOF
fx|Fixland|$GZB|osm|$B/fx.osm.gz|50,8,50.02,8.03
fxnull|Size asked|0|osm|$B/fx.osm.gz|
fxhalf|Half way|$GZB|osm|$B/half/fx.osm.gz|
fxslow|Stalls|$BIGB|osm|$B/slow/big.osm.gz|
fxbig|Big|$BIGB|osm|$B/drip/big.osm.gz|
fxbhalf|Big half way|$BIGB|osm|$B/half/big.osm.gz|
hh|Hamburg size|$HHB|osm|$B/fx.osm.gz|
fxcut|Cut XML|$(sz "$T/www/cut.osm.gz")|osm|$B/cut.osm.gz|
fxbad|Not gzip|3000|osm|$B/bad.osm.gz|
fxgone|Not there|0|osm|$B/nothing.osm.gz|
fxuns|Unsorted|$(sz "$T/www/unsorted.osm.gz")|osm|$B/unsorted.osm.gz|
small|Testland|$BYTES|$SUM|$B/small.tar|info,l0.dat,l0.idx
notgz|Not an extract|100|osm|$B/small.tar|
badbox|Bad bbox|100|osm|$B/fx.osm.gz|50;8
EOF
rm -rf "$MD"; mkdir -p "$MD"
run list
chk "osm lines: in the list" "$(st)" "ok 12 maps in the list."
chk "osm lines: rows, bad ones left out" "$(cut -d'|' -f1 "$O/maplist" | tr '\n' ' ')" "fx fxnull fxhalf fxslow fxbig fxbhalf hh fxcut fxbad fxgone fxuns small "
chk "osm line: a row" "$(row fx)" "fx|Fixland|$GZB|new"
(export MAPS_WIFI=0; run "build fx")
chk "build without Wi-Fi: refused" "$(st)" "error: No Wi-Fi. Maps come only over Wi-Fi."
(export MAPS_MAPBUILD=$T/nothing; run "build fx")
chk "build without the builder: refused" "$(st)" "error: The map builder is missing (bin/mapbuild). Install Palm OS again."
(export MAPS_FREEKB=1000; run "build fx")
chk "build without room: refused" "$(st)" "error: Not enough room on the Kindle to build Fixland ($(( (GZB / 1024 * 395 / 1000 + 24576) / 1024 + 1 )) MB needed)."
(export MAPS_MEMKB=1000; run "build fx")
chk "build without memory: refused" "$(st)" "error: Not enough free memory to build Fixland ($(( (GZB / 1024 * 6 / 10 + 20480) / 1024 + 1 )) MB needed). Close other apps and try again."
# room as df tells it (a Kindle's df -Pk), not faked by MAPS_FREEKB
mkdir -p "$T/bin"; printf '#!/bin/sh\necho "Filesystem 1024-blocks Used Available Capacity Mounted on"\necho "/dev/loop/0 3100000 3080000 20000 99%% /mnt/us"\n' > "$T/bin/df"; chmod +x "$T/bin/df"
(PATH=$T/bin:$PATH; export PATH MAPS_MEMKB=400000; run "build hh")
chk "room from df: a Hamburg-sized extract refused, the new need" "$(st)" "error: Not enough room on the Kindle to build Hamburg size (112 MB needed)."
(export MAPS_FREEKB=150000 MAPS_MEMKB=400000; run "build hh")   # 1.2 asked 304 MB: the extract is not saved now
chk "room for the work files and the pack, not the extract: built" "$(st)" "ok Hamburg size is built and installed."
(export MAPS_MEMKB=150000; run "build hh")
chk "memory for a Hamburg-sized extract: refused" "$(st)" "error: Not enough free memory to build Hamburg size (153 MB needed). Close other apps and try again."
rm -rf "$MD/hh"
chk "refused: nothing fetched, nothing left" "$(has "$MD/fx")$(left)" n
run "build small"
chk "build a ready-made pack: refused" "$(st)" "error: Testland is a ready-made map: Get it."
run "get fx"
chk "get on an osm line: built" "$(st)" "ok Fixland is built and installed."
chk "built: the files of a pack" "$(ls "$MD/fx" | tr '\n' ' ')" "graph info l0.dat l0.idx l1.dat l1.idx l2.dat l2.idx places "
gzip -dc "$T/www/fx.osm.gz" | "$T/mapbuild" "$T/direct" "$T/dwork" --name Fixland --date "$(date +%Y-%m-%d)" --source "OpenStreetMap extract" 2>/dev/null
chk "built: as mapbuild makes it" "$(for f in info l0.dat l1.dat l2.dat places graph; do cmp -s "$T/direct/$f" "$MD/fx/$f" || echo "$f "; done)" ""
chk "built: the extract and the work files deleted" "$(left)" ""
chk "built: the list says have" "$(row fx | cut -d'|' -f4)" have
chk "built: ODbL credit in the pack" "$(LC_ALL=C grep -c 'OpenStreetMap contributors (ODbL)' "$MD/fx/info")" 1
run "get fx"
chk "get again: nothing fetched" "$(st)" "ok Fixland is installed."
echo junk > "$MD/fx/old"
run "build fx"
chk "build again: made anew" "$(st)$(has "$MD/fx/old")" "ok Fixland is built and installed.n"
run "build fxnull"
chk "size 0: asked from the server, built" "$(st)" "ok Size asked is built and installed."
run "build fxgone"
chk "size 0, not on the server: error" "$(st)" "error: Could not find out how big the download for Not there is."
run "build fxhalf"
chk "download stops half way: error" "$(st)" "error: The download for Half way stopped (curl 18); nothing was changed. Try again."
chk "download stops half way: nothing installed, nothing left" "$(has "$MD/fxhalf")$(left)" n
run "build fxbhalf"
chk "cut mid-stream, mapbuild reading: error" "$(st)" "error: The download for Big half way stopped (curl 18); nothing was changed. Try again."
chk "cut mid-stream: nothing installed, nothing left" "$(has "$MD/fxbhalf")$(left)" n
chk "cut mid-stream: the log says why" "$(grep -c 'build fxbhalf: curl 18,' "$T/log")" 1
(export MAPS_STALL=2; run "build fxslow")
chk "stalls mid-stream: error" "$(st)" "error: The download for Stalls stopped (curl 28); nothing was changed. Try again."
chk "stalls mid-stream: nothing installed, nothing left" "$(has "$MD/fxslow")$(left)" n
run "build fxcut"
chk "XML cut short: error" "$(st)" "error: Could not build Cut XML: the input stopped before </osm> (a download cut short, or a broken gzip): no pack. Nothing was installed."
chk "XML cut short: nothing installed, nothing left" "$(has "$MD/fxcut")$(left)" n
run "build fxbad"
chk "not gzip: error" "$(st)" "error: The download for Not gzip is damaged (gzip). Nothing was installed."
chk "not gzip: nothing installed, nothing left" "$(has "$MD/fxbad")$(left)" n
run "build fxuns"
chk "mapbuild stops early: its reason, not gzip's" "$(st)" "error: Could not build Unsorted: the extract is not sorted by id (0 after 1): use one from osmium or BBBike. Nothing was installed."
chk "mapbuild stops early: nothing installed, nothing left" "$(has "$MD/fxuns")$(left)" n
echo 0000000000000000000000000000000000000000000000000000000000000000 > "$MD/fx/sha256"   # as a tarball's pack has
run list
chk "a pack with a tarball's sum, the line an osm one: have, not update" "$(row fx | cut -d'|' -f4)" have
rm -f "$MD/fx/sha256"
run "build ../fx"
chk "build a path: refused" "$(st)" "error: No such map."
run "build notgz"
chk "build a bad line: not in the list" "$(st)" "error: notgz is not in the list of maps."

# the helper running: progress over the stream, stop while downloading, Wi-Fi going away, stop while building (the old
# pack kept), TERM; no curl left running after any of them
curls() { ps ax -o command= 2>/dev/null | grep -c "^curl .*127\.0\.0\.1:$PORT/"; }
waitst() { i=0; until grep -q "$1" "$O/mapstatus" 2>/dev/null; do i=$((i + 1)); [ $i -gt 60 ] && break; sleep 0.25; done; }
echo 1 > "$T/wifi"
rm -f "$O/mapreq" "$O/mapstatus"
MAPS_ONCE= MAPS_STALL=60 MAPS_WIFI=@$T/wifi $SH "$H/maps.sh" > /dev/null 2>&1 & BG=$!
sleep 1
# streaming whole, a few seconds: the percent only goes up, no copy of the extract on the card at any time
echo "build fxbig" >> "$O/mapreq"
: > "$T/seen"
i=0; until grep -q '^ok\|^error' "$O/mapstatus" 2>/dev/null; do
  i=$((i + 1)); [ $i -gt 120 ] && break
  { st; left; echo; } >> "$T/seen"; sleep 0.1
done
chk "streaming: built" "$(st)" "ok Big is built and installed."
chk "streaming: the status as before, busy get <id> <percent> build" "$(grep -c '^busy get fxbig [0-9]* build$' "$T/seen" | sed 's/^[1-9][0-9]*$/some/')" some
chk "streaming: the percent never goes back" "$(grep '^busy get fxbig' "$T/seen" | awk '{ if ($4 < m) print "back " m " " $4; m = $4 }')" ""
chk "streaming: the percent moves while it downloads" "$(grep '^busy get fxbig' "$T/seen" | awk '$4 > 0 && $4 < 90' | sort -u | wc -l | tr -d ' ' | sed 's/^[2-9]$/some/;s/^[1-9][0-9]$/some/')" some
chk "streaming: never a copy of the extract on the card" "$(grep -c 'part' "$T/seen")" 0
chk "streaming: nothing left" "$(left)" ""
chk "streaming: the pack" "$(ls "$MD/fxbig" | tr '\n' ' ')" "graph info l0.dat l0.idx l1.dat l1.idx l2.dat l2.idx places "
rm -rf "$MD/fxbig"
# stalled half way: the percent of what came, then Stop
echo "build fxslow" >> "$O/mapreq"
waitst '^busy get fxslow [1-9]'
sleep 1.5
chk "running: download progress (half sent: 44 of 89, in steps of 5)" "$(st)" "busy get fxslow 40 build"
chk "running: no extract on the card, mapbuild's work files" "$(left | tr ' ' '\n' | grep -c '^\.fxslow\.\(part\|work\|new\)$')" 2
echo stop >> "$O/mapreq"
waitst '^ok'
chk "stop while downloading: status" "$(st)" "ok Stopped."
chk "stop while downloading: nothing left" "$(has "$MD/fxslow")$(left)" n
chk "stop while downloading: curl ended" "$(curls)" 0
# Wi-Fi goes away while it downloads
echo "build fxslow" >> "$O/mapreq"
waitst '^busy get fxslow [1-9]'
echo 0 > "$T/wifi"
waitst '^error'
chk "Wi-Fi gone while downloading: error" "$(st)" "error: Wi-Fi went away while downloading Stalls. Nothing was changed. Try again."
chk "Wi-Fi gone while downloading: nothing left" "$(has "$MD/fxslow")$(left)" n
chk "Wi-Fi gone while downloading: curl ended" "$(curls)" 0
echo 1 > "$T/wifi"
# TERM while it downloads, then a new start cleans up
echo "build fxslow" >> "$O/mapreq"
waitst '^busy get fxslow [1-9]'
kill $BG
i=0; while kill -0 $BG 2>/dev/null; do i=$((i + 1)); [ $i -gt 16 ] && break; sleep 0.25; done
chk "TERM while downloading: the helper ends" "$(kill -0 $BG 2>/dev/null && echo runs || echo ended)" ended
sleep 1
chk "TERM while downloading: curl ended" "$(curls)" 0
MAPS_ONCE=1 $SH "$H/maps.sh"
chk "next start: what was cut short is gone" "$(has "$MD/fxslow")$(left)" n
# the build itself: offline, Wi-Fi may go; Stop keeps the old pack
printf '#!/bin/sh\nsleep 6\nexec "%s" "$@"\n' "$T/mapbuild" > "$T/slowbuild"; chmod +x "$T/slowbuild"   # a build that takes a while
rm -f "$O/mapreq" "$O/mapstatus"
MAPS_ONCE= MAPS_WIFI=@$T/wifi MAPS_MAPBUILD=$T/slowbuild $SH "$H/maps.sh" > /dev/null 2>&1 & BG=$!
sleep 1
echo "build fx" >> "$O/mapreq"
waitst '^busy get fx 85 build'
chk "running: downloaded, mapbuild not yet through" "$(st)" "busy get fx 85 build"
echo 0 > "$T/wifi"
waitst '^ok\|^error'
chk "Wi-Fi gone after the download: built all the same" "$(st)" "ok Fixland is built and installed."
chk "Wi-Fi gone after the download: nothing left" "$(left)" ""
echo 1 > "$T/wifi"
echo "build fx" >> "$O/mapreq"
waitst '^busy get fx 85 build'
echo stop >> "$O/mapreq"
waitst '^ok'
chk "stop while building: status" "$(st)" "ok Stopped."
chk "stop while building: nothing left, the old pack kept" "$(left)$(ls "$MD/fx" | wc -l | tr -d ' ')" 9
echo "build fx" >> "$O/mapreq"
waitst '^busy get fx 85 build'
kill $BG
i=0; while kill -0 $BG 2>/dev/null; do i=$((i + 1)); [ $i -gt 16 ] && break; sleep 0.25; done
chk "TERM while building: the helper ends" "$(kill -0 $BG 2>/dev/null && echo runs || echo ended)" ended
sleep 1
MAPS_ONCE=1 $SH "$H/maps.sh"
chk "next start: what was cut short is gone, the old pack kept" "$(left)$(ls "$MD/fx" | wc -l | tr -d ' ')" 9
sleep 5   # the stopped builds' sleep ends
run "remove fx"
chk "remove a built pack" "$(st)$(has "$MD/fx")" "ok Removed.n"

# ---------------------------------------------------------------- encryption on: the packs on the drive, linked into RAM
# PALM_PACKS is what run.sh sets with encryption on. The RAM disk ($T/ram) and the drive ($T/drive) are two folders; a
# made-up df tells them apart: the RAM disk nearly full (FAKE_RAMKB, 1 MB), the drive with 5 GB (FAKE_DRIVEKB).
E=$T/ram/P/Offgrid EM=$T/ram/P/Offgrid/maps K=$T/drive/packs/Offgrid/maps
mkdir -p "$E" "$T/drive/packs" "$T/fbin"
RAMR=$(cd "$T/ram" && pwd -P)
cat > "$T/fbin/df" <<EOF
#!/bin/sh
for a; do p=\$a; done
r=\$(cd "\$p" 2>/dev/null && pwd -P)
case \$r in "$RAMR"|"$RAMR"/*) f=\${FAKE_RAMKB:-1000};; *) f=\${FAKE_DRIVEKB:-5000000};; esac
echo "Filesystem 1024-blocks Used Available Capacity Mounted on"
echo "/dev/x 9999999 1 \$f 1% /x"
EOF
chmod +x "$T/fbin/df"
cp "$O/mapcat.txt" "$E/"; echo 'my points' > "$E/points"
erun() { (unset MAPS_FREEKB; export MAPS_PALM=$T/ram/P PALM_PACKS=$T/drive/packs PATH=$T/fbin:$PATH MAPS_MEMKB=400000 MAPS_WIFI=1
          for r in "$@"; do printf '%s\n' "$r" >> "$E/mapreq"; done; $SH "$H/maps.sh"); }
est() { cat "$E/mapstatus"; }
eleft() { ls -a "$EM" "$K" 2>/dev/null | grep '^\.[a-z]' | tr '\n' ' '; }
kind() { if [ -h "$1" ]; then echo link; elif [ -d "$1" ]; then echo dir; elif [ -e "$1" ]; then echo file; else echo none; fi; }
(unset MAPS_FREEKB; export MAPS_PALM=$T/ram/P PATH=$T/fbin:$PATH MAPS_WIFI=1; echo "get small" >> "$E/mapreq"; $SH "$H/maps.sh")
chk "encrypted, without PALM_PACKS: the RAM disk is measured and refuses (as 1.3.1 did)" "$(est)|$(kind "$EM/small")" "error: Not enough room on the Kindle for Testland (1 MB needed).|none"
erun "get small"
chk "encrypted, get: the drive is measured, installed" "$(est)" "ok Testland is installed."
chk "encrypted, get: maps/small links to the pack on the drive" "$(kind "$EM/small")|$(readlink "$EM/small")|$(kind "$K/small")" "link|$K/small|dir"
chk "encrypted, get: read through the link" "$(cmp "$T/pk/l0.dat" "$EM/small/l0.dat" && echo same)" same
chk "encrypted, get: no tarball or work files in RAM or on the drive" "$(eleft)" ""
erun "build fx"
chk "encrypted, build: the drive is measured, built" "$(est)" "ok Fixland is built and installed."
chk "encrypted, build: linked, the pack on the drive" "$(kind "$EM/fx")$(ls "$K/fx" | tr '\n' ' ')" "linkgraph info l0.dat l0.idx l1.dat l1.idx l2.dat l2.idx places "
chk "encrypted, build: nothing left" "$(eleft)" ""
chk "encrypted: the list from the packs through the links" "$(grep -c '|have$' "$E/maplist")" 2
chk "encrypted: Offgrid's own files stay in RAM" "$(kind "$E/points")" file
(export FAKE_DRIVEKB=1000; erun "build fxnull")
chk "encrypted, the drive full: refused, nothing made" "$(est | cut -c1-58)|$(kind "$EM/fxnull")$(kind "$K/fxnull")$(eleft)" "error: Not enough room on the Kindle to build Size asked (|nonenone"
# a pack from the vault (made before this version), then a new version of it: made on the drive, the RAM copy goes
rm -f "$EM/small"; rm -rf "$K/small"; mkdir -p "$EM/small"; cp "$T/pk/"* "$EM/small/"; echo 0000 > "$EM/small/sha256"
erun list
chk "encrypted, a pack from the vault: update offered" "$(grep '^small|' "$E/maplist" | cut -d'|' -f4)" update
erun "get small"
chk "encrypted, its update: on the drive, linked, the RAM copy gone" "$(est)|$(kind "$EM/small")$(kind "$K/small")$(cat "$EM/small/sha256")" "ok Testland is installed.|linkdir$SUM"
erun "remove fx"
chk "encrypted, remove: the link and the pack on the drive gone" "$(est)|$(kind "$EM/fx")$(kind "$K/fx")$(eleft)" "ok Removed.|nonenone"
chk "encrypted, remove: the others stay" "$(kind "$EM/small")$(kind "$K/small")" linkdir
mkdir -p "$EM/old"; cp "$T/pk/info" "$EM/old/"
erun "remove old"
chk "encrypted, remove a pack from the vault" "$(est)|$(kind "$EM/old")" "ok Removed.|none"
# while it builds, the work files are on the drive, never in RAM
rm -f "$E/mapreq" "$E/mapstatus"
(unset MAPS_FREEKB; export MAPS_PALM=$T/ram/P PALM_PACKS=$T/drive/packs PATH=$T/fbin:$PATH MAPS_MEMKB=400000 MAPS_WIFI=1 MAPS_ONCE= MAPS_STALL=60; exec $SH "$H/maps.sh") > /dev/null 2>&1 & BG=$!
sleep 1; echo "build fxslow" >> "$E/mapreq"
i=0; until grep -q '^busy get fxslow [1-9]' "$E/mapstatus" 2>/dev/null; do i=$((i + 1)); [ $i -gt 60 ] && break; sleep 0.25; done
chk "encrypted, running: mapbuild's work files on the drive, none in RAM" "$(ls -a "$K" | grep -c '^\.fxslow\.\(work\|new\)$')|$(ls -a "$EM" | grep -c '^\.fxslow')" "2|0"
echo stop >> "$E/mapreq"
i=0; until grep -q '^ok' "$E/mapstatus" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
chk "encrypted, stop: nothing left on the drive" "$(est)|$(kind "$K/fxslow")$(eleft)" "ok Stopped.|none"
kill $BG 2>/dev/null; wait $BG 2>/dev/null
# a place's map with the Kindle's own Wi-Fi question: the box sent to the server is still four numbers
mkdir -p "$T/stub"
printf '#!/bin/sh\necho CONNECTED\n' > "$T/stub/lipc-get-prop"
printf '#!/bin/sh\nfor a in "$@"; do case $a in data@*) cp "${a#data@}" "%s/asked";; esac; done\nexit 22\n' "$T" > "$T/stub/curl"
chmod +x "$T/stub/lipc-get-prop" "$T/stub/curl"
(unset MAPS_WIFI; PATH="$T/stub:$PATH" MAPS_MAPBUILD=/bin/cat; export PATH MAPS_MAPBUILD; run "area 50.11 8.68")
chk "area: the box is numbers" "$(grep -c '(50\.[0-9]*,8\.[0-9]*,50\.[0-9]*,8\.[0-9]*)' "$T/asked" 2>/dev/null | awk '{ print ($1 > 0) ? "yes" : "no" }')" yes

grep -q '127.0.0.1\|http' "$T/log" && { echo "FAIL the log holds an address"; fail=$((fail + 1)); }
echo "$((n - fail)) ok, $fail failed"
[ $fail = 0 ]
