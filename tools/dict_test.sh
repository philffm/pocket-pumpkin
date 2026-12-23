#!/bin/sh
# Dict: tools/dictbuild (its xz, tar and gzip decoders, the pack it builds) and pumpkinos-kindle/dict.sh (the catalog,
# downloads streamed into dictbuild, checks, stop, removal), against tools/maps-mock/mock.py (a local web server) and
# a tiny made-up dictd pair (tools/dictbuild/test, made by make_fixture.py). One turn per step (DICT_ONCE), Wi-Fi
# faked with DICT_WIFI, room and memory with DICT_FREEKB / DICT_MEMKB.
# Needs python3, curl, xz, gzip, tar and a C compiler (CC, default cc). Run: sh tools/dict_test.sh
# (SH="busybox sh" or SH=dash for the helper). DICT_REAL=<dir with FreeDict's eng-deu.index and eng-deu.dict.dz or
# eng-deu.dict> also builds the real English-German pack and checks 20 entries against the source; DICT_BIN=<a
# dictbuild> uses that one for it (e.g. the ARM build under qemu-arm-static: DICT_BIN="qemu-arm-static dictbuild").
H=$(cd "$(dirname "$0")/../pumpkinos-kindle" && pwd)
TL=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d)
PORT=${PORT:-$((20000 + $$ % 20000))}
B=http://127.0.0.1:$PORT
mkdir -p "$T/www" "$T/P/Dict" "$T/src/tst-eng"
python3 -I "$TL/maps-mock/mock.py" "$PORT" "$T/www" > "$T/mock.log" 2>&1 & MP=$!
trap 'kill $MP 2>/dev/null; wait $MP 2>/dev/null; rm -rf "$T"' EXIT
export DICT_PALM=$T/P DICT_URL=$B/dicts.txt DICT_WIFI=1 DICT_ONCE=1 DICT_LOG=$T/log PAUSESLEEP=1 TMPDIR=$T
SH=${SH:-sh}
D=$T/P/Dict
fail=0 n=0
chk() { n=$((n + 1)); if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got '$2' want '$3'"; fail=$((fail + 1)); fi; }
has() { [ -e "$1" ] && echo y || echo n; }
run() { for r in "$@"; do printf '%s\n' "$r" >> "$D/req"; done; $SH "$H/dict.sh"; }
st() { cat "$D/status"; }
row() { grep "^$1|" "$D/dictlist"; }
left() { ls -a "$D" 2>/dev/null | grep '^\.[a-z]' | tr '\n' ' '; }   # what a download leaves behind (it must not)
sz() { wc -c < "$1" | tr -d ' '; }
s512() { if command -v sha512sum >/dev/null 2>&1; then sha512sum "$1" | cut -d' ' -f1; else shasum -a 512 "$1" | cut -d' ' -f1; fi; }

${CC:-cc} -O2 -Wall -o "$T/dictbuild" "$TL/dictbuild/dictbuild.c" || { echo "FAIL cannot compile dictbuild"; exit 1; }
DB=$T/dictbuild
export DICT_BUILD=$DB

# ---------------------------------------------------------------- the fixture as FreeDict ships it: a .dictd.tar.xz
F=$TL/dictbuild/test
cp "$F/tst-eng.index" "$T/src/tst-eng/"
gzip -9 -n -c < "$F/tst-eng.dict" > "$T/src/tst-eng/tst-eng.dict.dz"
printf 'Test licence text: GPLv3 and AGPLv3 (made up for the tests).\n' > "$T/src/tst-eng/COPYING"
printf 'not wanted\n' > "$T/src/tst-eng/README"
(cd "$T/src" && tar -cf - tst-eng/tst-eng.dict.dz tst-eng/tst-eng.index tst-eng/COPYING tst-eng/README) | xz -c > "$T/www/tst.tar.xz"
# the same with a link in place of COPYING, a name outside the folder and a folder: none of them is written
python3 -I -c "
import io, tarfile, sys
d, src = sys.argv[1], sys.argv[2]
with tarfile.open(d + '/evil.tar', 'w', format=tarfile.USTAR_FORMAT) as t:
    t.add(src + '/tst-eng/tst-eng.dict.dz', 'tst-eng/tst-eng.dict.dz'); t.add(src + '/tst-eng/tst-eng.index', 'tst-eng/tst-eng.index')
    ti = tarfile.TarInfo('tst-eng/COPYING'); ti.type = tarfile.SYMTYPE; ti.linkname = '/etc/passwd'; t.addfile(ti)
    ti = tarfile.TarInfo('../../evil.index'); ti.size = 4; t.addfile(ti, io.BytesIO(b'evil'))
    ti = tarfile.TarInfo('tst-eng/sub'); ti.type = tarfile.DIRTYPE; t.addfile(ti)
" "$T" "$T/src"
xz -c < "$T/evil.tar" > "$T/www/evil.tar.xz"
(cd "$T/src" && tar -cf - tst-eng/tst-eng.dict.dz tst-eng/COPYING) | xz -c > "$T/www/noindex.tar.xz"
head -c 2000 "$T/www/tst.tar.xz" > "$T/www/cut.tar.xz"
gzip -c < "$T/evil.tar" > "$T/www/notxz.tar.xz"
TB=$(sz "$T/www/tst.tar.xz") TS=$(s512 "$T/www/tst.tar.xz")

# ---------------------------------------------------------------- dictbuild on its own
chk "unxz: the same bytes as xz -dc" "$($DB unxz < "$T/www/tst.tar.xz" | cksum)" "$(xz -dc < "$T/www/tst.tar.xz" | cksum)"
chk "gunzip: the same bytes as gzip -dc" "$($DB gunzip < "$T/src/tst-eng/tst-eng.dict.dz" | cksum)" "$(gzip -dc < "$T/src/tst-eng/tst-eng.dict.dz" | cksum)"
chk "unxz: a cut file fails" "$($DB unxz < "$T/www/cut.tar.xz" > /dev/null 2>&1; echo $?)" 1
"$DB" unpack "$T/w1" < "$T/www/tst.tar.xz" 2>/dev/null
chk "unpack: only the dictionary files, flat" "$(ls "$T/w1" | tr '\n' ' ')" "COPYING tst-eng.dict.dz tst-eng.index "
chk "unpack: as they were" "$(cmp "$T/w1/tst-eng.index" "$F/tst-eng.index" && echo same)" same
"$DB" unpack "$T/w2" < "$T/www/evil.tar.xz" 2>/dev/null
chk "unpack: no link, nothing outside, no folder" "$(ls -a "$T/w2" | tr '\n' ' ')$(has "$T/evil.index")" ". .. tst-eng.dict.dz tst-eng.index n"
chk "unpack: the right SHA-512" "$("$DB" unpack "$T/w3" --sha512 "$TS" < "$T/www/tst.tar.xz" 2>/dev/null; echo $?)" 0
chk "unpack: a wrong SHA-512" "$("$DB" unpack "$T/w4" --sha512 "$(echo "$TS" | tr 'a-f0-9' 'b-f0-9a')" < "$T/www/tst.tar.xz" 2>&1)" "dictbuild: the download is not what the list says (SHA-512)"
"$DB" build "$T/w1" "$T/pk" --name "Test -> German" --progress "$T/prog" 2>/dev/null
chk "build: the pack" "$(ls "$T/pk" | tr '\n' ' ')" "COPYING entries index info licence "
chk "build: info" "$(grep -E '^(name|edition|licence|headwords) ' "$T/pk/info" | cut -d' ' -f2- | tr '\n' '|')$(grep -c '' "$T/pk/info")" "Test -> German|0.1-test|GPLv3 and AGPLv3|29|9"
chk "build: the licence is the info entry" "$(head -n 1 "$T/pk/licence")" "Test English - German, a made-up dictionary for the tests of tools/dictbuild"
chk "build: progress done" "$(cat "$T/prog")" "done 100"
chk "build: no work file left" "$(ls -a "$T/w1" | tr '\n' ' ')" ". .. COPYING tst-eng.dict.dz tst-eng.index "
chk "build: OUTDIR must be new" "$("$DB" build "$T/w1" "$T/pk" 2>&1)" "dictbuild: cannot make $T/pk: File exists"
mkdir "$T/w6"; cp "$T/w1/tst-eng.dict.dz" "$T/w6/"
chk "build: no .index, nothing made" "$("$DB" build "$T/w6" "$T/pk6" 2>&1)$(has "$T/pk6")" "dictbuild: the download should hold one .index filen"
mkdir "$T/w5"; cp "$T/w1/tst-eng.index" "$T/w5/"; head -c 300 "$T/w1/tst-eng.dict.dz" > "$T/w5/tst-eng.dict.dz"
chk "build: a cut .dict.dz fails, nothing made" "$("$DB" build "$T/w5" "$T/pk5" > /dev/null 2>&1; echo $?)$(has "$T/pk5")" 1n
chk "look: shell, three senses as the source has them" "$("$DB" look "$T/pk" shell | grep -c '^=')" 3
chk "look: case and accents (Café, LODZ, Strasse, vis-a-vis)" "$("$DB" look "$T/pk" Café | head -n 1)|$("$DB" look "$T/pk" LODZ | head -n 1)|$("$DB" look "$T/pk" Strasse | head -n 1)|$("$DB" look "$T/pk" vis-a-vis | head -n 1)" "café|ŁÓDŹ|straße|vis-à-vis"
chk "look: a form only in brackets (2L8)" "$("$DB" look "$T/pk" 2l8 | head -n 2 | tr '\n' '|')" "2L8|=too late	/tˈuː lˈeɪt/	(2L8 /tˈuː ˈɛl ˈeɪt/)|"
chk "look: us before US, the other shown" "$("$DB" look "$T/pk" US | tr '\n' '|')" "|=US	/jˌuːˈɛs/	|TUSA <pl>|=	/ʌs/	|Tuns|"
chk "look: see: lists go, examples after 3 go" "$("$DB" look "$T/pk" shelf | grep -c '^E')$("$DB" look "$T/pk" shell | grep -c 'see')" 30
chk "prefix: she" "$("$DB" prefix "$T/pk" she 10 | tr '\n' ' ')" "5 shelf shell shells shelter sheltered "
chk "prefix: nothing" "$("$DB" prefix "$T/pk" xyz 3)" 0
v=$(python3 -I "$TL/dictbuild/verify.py" "$T/w1" "$T/pk" "$DB" shell shelf shelter sheltered run running US us polish Polish 2L8 café facade naive resume vis-a-vis lodz strasse "look up" "run out of" water city cities stop box make dog hope "and Bob's your uncle" nothing 2>&1)
chk "verify: every entry as the rules say (verify.py)" "$(echo "$v" | grep -c '^ok')/$(echo "$v" | grep -c '^BAD')" "30/0"
[ -n "$(echo "$v" | grep -v '^ok')" ] && echo "$v" | grep -v '^ok'

# ---------------------------------------------------------------- the catalog
cat > "$T/www/dicts.txt" <<EOF
# a comment
tst|Test -> German|$TB|dictd|$B/tst.tar.xz|GPLv3 and AGPLv3|$TS
nosum|No sum|$TB|dictd|$B/tst.tar.xz|GPL|
badsum|Wrong sum|$TB|dictd|$B/tst.tar.xz|GPL|$(echo "$TS" | tr 'a-f0-9' 'b-f0-9a')
half|Half way|$TB|dictd|$B/half/tst.tar.xz|GPL|
slow|Stalls|$TB|dictd|$B/slow/tst.tar.xz|GPL|
drip|Slowly|$TB|dictd|$B/drip/tst.tar.xz|GPL|
asked|Size asked|0|dictd|$B/tst.tar.xz|GPL|
gone|Not there|$TB|dictd|$B/nothing.tar.xz|GPL|
evil|Evil|$(sz "$T/www/evil.tar.xz")|dictd|$B/evil.tar.xz|GPL|
noindex|No index|$(sz "$T/www/noindex.tar.xz")|dictd|$B/noindex.tar.xz|GPL|
notxz|Not xz|$(sz "$T/www/notxz.tar.xz")|dictd|$B/notxz.tar.xz|GPL|
big|Too big|900000000|dictd|$B/tst.tar.xz|GPL|
Bad Id|Bad|$TB|dictd|$B/tst.tar.xz|GPL|
osm|Not dictd|$TB|osm|$B/tst.tar.xz|GPL|
gzip|Not .tar.xz|$TB|dictd|$B/tst.tar.gz|GPL|
short|Short sum|$TB|dictd|$B/tst.tar.xz|GPL|abc
EOF
DICT_ONCE= $SH "$H/dict.sh" > /dev/null 2>&1 & BG=$!   # a first start: idle, nothing asked
sleep 2; kill $BG; wait $BG 2>/dev/null
chk "start: idle" "$(st)" "idle"
(export DICT_WIFI=0; run list)
chk "list without Wi-Fi: refused" "$(st)" "error: No Wi-Fi. Dictionaries and their list come only over Wi-Fi."
chk "list without Wi-Fi: nothing asked" "$(has "$D/dicts.txt")" n
run list
chk "list: status" "$(st)" "ok 12 dictionaries in the list."
chk "list: good lines only, in order" "$(cut -d'|' -f1 "$D/dictlist" | tr '\n' ' ')" "tst nosum badsum half slow drip asked gone evil noindex notxz big "
chk "list: a row" "$(row tst)" "tst|Test -> German|$TB|new|GPLv3 and AGPLv3"
(export DICT_URL=$B/nothing.txt; run list)
chk "list from a wrong address: error, the old list kept" "$(st)|$(grep -c '' "$D/dictlist")" "error: Could not fetch the list of dictionaries (curl 22).|12"

# ---------------------------------------------------------------- getting one
(export DICT_WIFI=0; run "get tst")
chk "get without Wi-Fi: refused" "$(st)$(has "$D/tst")$(left)" "error: No Wi-Fi. Dictionaries come only over Wi-Fi.n"
(export DICT_BUILD=$T/nothing; run "get tst")
chk "get without the builder: refused" "$(st)" "error: The dictionary builder is missing (bin/dictbuild). Install Palm OS again."
(export DICT_FREEKB=1000; run "get tst")
chk "get without room: refused" "$(st)" "error: Not enough room on the Kindle for Test -> German ($(( (TB / 1024 * 6 + 16384) / 1024 + 1 )) MB needed)."
(export DICT_MEMKB=1000; run "get tst")
chk "get without memory: refused" "$(st)" "error: Not enough free memory for Test -> German ($(( (TB / 1024 * 3 / 2 + 16384) / 1024 + 1 )) MB needed). Close other apps and try again."
chk "refusals: nothing made" "$(has "$D/tst")$(left)" n
run "get tst"
chk "get: status" "$(st)" "ok Test -> German is installed."
chk "get: the pack" "$(ls "$D/tst" | tr '\n' ' ')" "COPYING entries index info licence "
chk "get: the same pack as dictbuild makes" "$(cmp "$D/tst/entries" "$T/pk/entries" && cmp "$D/tst/index" "$T/pk/index" && echo same)" same
chk "get: the download not kept, no work files" "$(left)" ""
chk "get: the list says have, its size and licence" "$(row tst | cut -d'|' -f4,5)|$(row tst | cut -d'|' -f3 | grep -c '^[1-9][0-9]*$')" "have|GPLv3 and AGPLv3|1"
run "get tst"
chk "get again: nothing fetched" "$(st)" "ok Test -> German is installed."
run "get nosum"
chk "get without a sum: installed" "$(st)$(has "$D/nosum/info")" "ok No sum is installed.y"
run "get asked"
chk "get, size asked from the server: installed" "$(st)" "ok Size asked is installed."
run "get badsum"
chk "wrong SHA-512: refused" "$(st)" "error: Could not unpack Wrong sum: the download is not what the list says (SHA-512). Nothing was installed."
chk "wrong SHA-512: nothing installed, nothing left" "$(has "$D/badsum")$(left)" n
run "get half"
chk "stops half way: error" "$(st)" "error: The download of Half way stopped (curl 18). Nothing was installed."
chk "stops half way: nothing installed, nothing left" "$(has "$D/half")$(left)" n
(export DICT_STALL=2; run "get slow")
chk "stalls: error" "$(st)" "error: The download of Stalls stopped (curl 28). Nothing was installed."
chk "stalls: nothing installed, nothing left" "$(has "$D/slow")$(left)" n
run "get gone"
chk "not on the server: error" "$(st)" "error: The download of Not there stopped (curl 22). Nothing was installed."
run "get evil"
chk "a link and a name outside: installed without them" "$(st)|$(ls "$D/evil" | tr '\n' ' ')|$(has "$T/evil.index")$(has "$D/evil.index")" "ok Evil is installed.|entries index info licence |nn"
run "get noindex"
chk "no .index: refused" "$(st)" "error: Could not build No index: the download should hold one .index file. Nothing was installed."
chk "no .index: nothing installed, nothing left" "$(has "$D/noindex")$(left)" n
run "get notxz"
chk "not xz: refused" "$(st)" "error: Could not unpack Not xz: the download is not an xz file. Nothing was installed."
(export DICT_FREEKB=2000000; run "get big")
chk "too big for the card: refused" "$(st | cut -c1-40)" "error: Not enough room on the Kindle for"
run "get Bad"
chk "a bad id: refused" "$(st)" "error: No such dictionary."
run "get osm"
chk "a line of another kind: not in the list" "$(st)" "error: osm is not in the list of dictionaries."
run "get ../tst"
chk "a path as id: refused" "$(st)" "error: No such dictionary."

# ---------------------------------------------------------------- copied by hand, remove
mkdir -p "$D/hand"; cp "$T/pk/"* "$D/hand/"
run list
chk "copied by hand, not in the catalog: local" "$(row hand | cut -d'|' -f2,4,5)" "Test -> German|local|GPLv3 and AGPLv3"
run "remove hand"
chk "remove: status, gone, and from the list" "$(st)$(has "$D/hand")$(row hand)" "ok Removed.n"
run "remove ../Dict"
chk "remove a path: refused" "$(st)$(has "$D")" "error: No such dictionary on the Kindle.y"

# ---------------------------------------------------------------- the helper running: progress, stop, TERM
rm -f "$D/req" "$D/status"; rm -rf "$D/drip"
DICT_ONCE= $SH "$H/dict.sh" > /dev/null 2>&1 & BG=$!
sleep 1
echo "get drip" >> "$D/req"
i=0; until grep -q '^busy get drip [1-9]' "$D/status" 2>/dev/null; do i=$((i + 1)); [ $i -gt 60 ] && break; sleep 0.25; done
chk "running: progress in steps of 5" "$(st | sed 's/ [1-9][05]*$/ N/')" "busy get drip N"
chk "running: only the work files on the card, no download" "$(left | sed 's/\.drip\.cst //')" ".drip.cpid .drip.err .drip.meter .drip.work "
echo stop >> "$D/req"
i=0; until grep -q '^ok' "$D/status" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
chk "stop: status" "$(st)" "ok Stopped. Nothing was installed."
chk "stop: nothing left" "$(has "$D/drip")$(left)" n
echo "get drip" >> "$D/req"
i=0; until grep -q '^busy get drip' "$D/status" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
kill $BG
i=0; while kill -0 $BG 2>/dev/null; do i=$((i + 1)); [ $i -gt 16 ] && break; sleep 0.25; done
chk "TERM during a download: the helper ends" "$(kill -0 $BG 2>/dev/null && echo runs || echo ended)" ended
sleep 1
DICT_ONCE=1 $SH "$H/dict.sh"
chk "next start: what was cut short is gone" "$(has "$D/drip")$(left)" n
# Wi-Fi going away while it downloads
echo 1 > "$T/wifi"
(export DICT_WIFI=@$T/wifi DICT_ONCE=; $SH "$H/dict.sh" > /dev/null 2>&1) & BG=$!
sleep 1; echo "get drip" >> "$D/req"
i=0; until grep -q '^busy get drip' "$D/status" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
echo 0 > "$T/wifi"
i=0; until grep -q '^error' "$D/status" 2>/dev/null; do i=$((i + 1)); [ $i -gt 40 ] && break; sleep 0.25; done
chk "Wi-Fi gone while downloading: error, nothing left" "$(st)|$(has "$D/drip")$(left)" "error: Wi-Fi went away while downloading Slowly. Nothing was installed.|n"
kill $BG 2>/dev/null; wait $BG 2>/dev/null

# ---------------------------------------------------------------- encryption on: the packs on the drive, linked into RAM
# PALM_PACKS is what run.sh sets with encryption on. The RAM disk ($T/ram) and the drive ($T/drive) are two folders; a
# made-up df tells them apart: the RAM disk nearly full (FAKE_RAMKB, 1 MB), the drive with 5 GB (FAKE_DRIVEKB).
E=$T/ram/P/Dict K=$T/drive/packs/Dict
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
cp "$D/dicts.txt" "$E/"; echo 'tst|shelter' > "$E/history"
erun() { (unset DICT_FREEKB; export DICT_PALM=$T/ram/P PALM_PACKS=$T/drive/packs PATH=$T/fbin:$PATH
          for r in "$@"; do printf '%s\n' "$r" >> "$E/req"; done; $SH "$H/dict.sh"); }
est() { cat "$E/status"; }
eleft() { ls -a "$E" "$K" 2>/dev/null | grep '^\.[a-z]' | tr '\n' ' '; }
kind() { if [ -h "$1" ]; then echo link; elif [ -d "$1" ]; then echo dir; elif [ -e "$1" ]; then echo file; else echo none; fi; }
(unset DICT_FREEKB; export DICT_PALM=$T/ram/P PATH=$T/fbin:$PATH; echo "get tst" >> "$E/req"; $SH "$H/dict.sh")
chk "encrypted, without PALM_PACKS: the RAM disk is measured and refuses (as 1.3.1 did)" "$(est | cut -c1-41)|$(kind "$E/tst")" "error: Not enough room on the Kindle for |none"
erun "get tst"
chk "encrypted: the drive is measured, installed" "$(est)" "ok Test -> German is installed."
chk "encrypted: PALM/Dict/tst links to the pack on the drive" "$(kind "$E/tst")|$(readlink "$E/tst")|$(kind "$K/tst")" "link|$K/tst|dir"
chk "encrypted: the same pack, read through the link" "$(cmp "$E/tst/entries" "$T/pk/entries" && cmp "$E/tst/index" "$T/pk/index" && echo same)" same
chk "encrypted: no work files left in RAM or on the drive" "$(eleft)" ""
chk "encrypted: the history stays a file in RAM" "$(kind "$E/history")$(cat "$E/history")" "filetst|shelter"
chk "encrypted: the list says have, with the size on the drive" "$(grep '^tst|' "$E/dictlist" | cut -d'|' -f4)|$([ "$(grep '^tst|' "$E/dictlist" | cut -d'|' -f3)" -ge "$(wc -c < "$K/tst/entries")" ] && echo size)" "have|size"
(export FAKE_DRIVEKB=1000; erun "get nosum")
chk "encrypted, the drive full: refused, nothing made" "$(est)|$(kind "$E/nosum")$(kind "$K/nosum")$(eleft)" "error: Not enough room on the Kindle for No sum ($(( (TB / 1024 * 6 + 16384) / 1024 + 1 )) MB needed).|nonenone"
mkdir -p "$E/nosum"; cp "$T/pk/"* "$E/nosum/"   # a pack built inside the vault before this version
erun "get nosum"
chk "encrypted, a pack from the vault: installed, left as it is" "$(est)|$(kind "$E/nosum")" "ok No sum is installed.|dir"
mkdir -p "$K/asked"; cp "$T/pk/"* "$K/asked/"   # on the drive, not linked yet
(export DICT_WIFI=0; erun "get asked")
chk "encrypted, a pack on the drive not linked: linked, nothing fetched" "$(est)|$(kind "$E/asked")" "ok Size asked is installed.|link"
erun "remove tst"
chk "encrypted, remove: the link and the pack on the drive gone" "$(est)|$(kind "$E/tst")$(kind "$K/tst")$(eleft)" "ok Removed.|nonenone"
erun "remove nosum"
chk "encrypted, remove a pack from the vault" "$(est)|$(kind "$E/nosum")" "ok Removed.|none"
chk "encrypted, remove: the others stay" "$(kind "$E/asked")$(kind "$K/asked")$(kind "$E/history")" linkdirfile
# while it downloads and builds, its work files are on the drive, never in RAM
rm -f "$E/req" "$E/status"
(unset DICT_FREEKB; export DICT_PALM=$T/ram/P PALM_PACKS=$T/drive/packs PATH=$T/fbin:$PATH DICT_ONCE=; exec $SH "$H/dict.sh") > /dev/null 2>&1 & BG=$!
sleep 1; echo "get drip" >> "$E/req"
i=0; until grep -q '^busy get drip [1-9]' "$E/status" 2>/dev/null; do i=$((i + 1)); [ $i -gt 60 ] && break; sleep 0.25; done
chk "encrypted, running: the work files on the drive, none in RAM" "$(ls -a "$K" | grep -c '^\.drip\.work$')|$(ls -a "$E" | grep -c '^\.drip')" "1|0"
kill $BG; i=0; while kill -0 $BG 2>/dev/null; do i=$((i + 1)); [ $i -gt 16 ] && break; sleep 0.25; done
sleep 1
erun
chk "encrypted, next start: what was cut short is gone from the drive" "$(kind "$E/drip")$(kind "$K/drip")$(eleft)" nonenone

# ---------------------------------------------------------------- the real English-German dictionary (optional)
if [ -n "${DICT_REAL:-}" ]; then
  RB=${DICT_BIN:-$DB}
  mkdir -p "$T/real"
  for f in "$DICT_REAL"/*.index "$DICT_REAL"/*.dict.dz "$DICT_REAL"/COPYING; do [ -f "$f" ] && ln -s "$f" "$T/real/"; done
  [ -n "$(ls "$T/real" | grep 'dict.dz$')" ] || for f in "$DICT_REAL"/*.dict; do ln -s "$f" "$T/real/"; done
  t0=$(date +%s)
  if /usr/bin/time -v true > /dev/null 2>&1; then /usr/bin/time -v $RB build "$T/real" "$T/rpk" --name "English -> German" 2> "$T/rtime"; r=$?; rss=$(sed -n 's/.*Maximum resident set size (kbytes): //p' "$T/rtime")
  elif /usr/bin/time -l true > /dev/null 2>&1; then /usr/bin/time -l $RB build "$T/real" "$T/rpk" --name "English -> German" 2> "$T/rtime"; r=$?; rss=$(( $(sed -n 's/ *\([0-9]*\) *maximum resident set size/\1/p' "$T/rtime") / 1024 ))
  else $RB build "$T/real" "$T/rpk" --name "English -> German" 2> "$T/rtime"; r=$?; rss=?; fi
  t1=$(date +%s)
  grep '^dictbuild' "$T/rtime"
  echo "real: build $((t1 - t0)) s, peak memory ${rss} KB, pack $(du -sk "$T/rpk" | cut -f1) KB ($(ls -l "$T/rpk" | awk 'NR > 1 { printf "%s %s  ", $9, $5 }'))"
  chk "real: built" "$r" 0
  v=$(python3 -I "$TL/dictbuild/verify.py" "$DICT_REAL" "$T/rpk" "$DB" shelter shell shelf spring water run set go house book light fair bank bear letter time take about cat hello 2>&1)
  echo "$v" | sed 's/^/     /'
  chk "real: 20 entries as the source has them" "$(echo "$v" | grep -c '^ok')" 20
fi

echo "$((n - fail)) of $n ok"
[ $fail = 0 ]
