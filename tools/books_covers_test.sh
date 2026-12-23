#!/bin/sh
# books_covers_test.sh: the covers for Reader's tiles view (pumpkinos-kindle/books.sh: covers_plan, cover_step, cover_make).
# The helper is run as it runs on the Kindle (its main loop, in the background), with a fake documents tree of EPUBs made
# here (a zip with a little generated PNG, no download): made-up titles, no real books.
#   - a list is answered first, the covers come after it, one at a time, at low priority (nice -n 19: a stand-in for nice
#     logs its calls) and never while a request is being handled; an open request waits for one cover at most
#   - the cover is the picture called cover*, else one with cover in the name, else the first of 3000 bytes or more
#   - covers are made for new books only; a book with no picture, or a picture that cannot be read, gets a .no marker and
#     is not tried again; a book that changes is tried again; the cover of a removed book goes with it
#   - TXT, HTML and private books get none; 4 bits per pixel (3.1 KB, one 4 KB page of the RAM disk), at most 64 x 96;
#     covers made at another size (covers/.v) are made again
#   sh tools/books_covers_test.sh                 the Mac's sh (or SH=dash, SH="busybox sh")
#   BOOKS_TEST_BUSYBOX=1 sh tools/books_covers_test.sh   every tool busybox has comes from busybox (as on the Kindle)
#   MUTATIONS=1 sh tools/books_covers_test.sh     breaks books.sh in five ways, each must make the test fail
# needs cc (imgdither is built from tools/imgdither), python3 (the fake books) and a Lua 5.1 (lua5.1 or luajit).
R=$(cd "$(dirname "$0")/.." && pwd)
W=$(mktemp -d "${TMPDIR:-/tmp}/bookscovers.XXXXXX")
HP=
stop() { [ -n "$HP" ] && { kill "$HP" 2>/dev/null; wait "$HP" 2>/dev/null; }; HP=; }
cleanup() { stop; rm -rf "$W"; }
[ -n "${KEEP:-}" ] || trap cleanup EXIT; echo "work: $W"
fail=0
chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "     got:  $2"; echo "     want: $3"; fail=1; fi; }

if [ -n "${MUTATIONS:-}" ] && [ -z "${MUTATE:-}" ]; then   # every mutation of books.sh must be caught
  rm -rf "$W"; trap - EXIT; bad=0; mo=${TMPDIR:-/tmp}/bookscovers.mut.$$
  for m in nice retry remove size threshold; do
    if MUTATIONS= MUTATE=$m KEEP= sh "$0" > "$mo" 2>&1; then echo "mutation $m: NOT caught"; bad=1
    else echo "mutation $m: caught ($(grep -c '^FAIL' "$mo") checks failed)"; fi
  done
  rm -f "$mo"
  exit $bad
fi

mkdir -p "$W/bin" "$W/fbin"
if [ -n "${BOOKS_TEST_BUSYBOX:-}" ]; then
  bb=$(command -v busybox) || { echo "skip: no busybox"; exit 0; }
  for a in $(busybox --list); do case $a in busybox|lua*|nice) ;; *) ln -s "$bb" "$W/bin/$a" ;; esac; done
  SH=${SH:-busybox sh}
fi
SH=${SH:-sh}
L=$(command -v lua5.1 || command -v luajit)
[ -z "$L" ] && lua -v 2>&1 | grep -q 'Lua 5\.1' && L=$(command -v lua)
[ -n "$L" ] || { echo "skip: no Lua 5.1 (lua5.1 or luajit)"; exit 0; }
printf '#!/bin/sh\nexec "%s" "$@"\n' "$L" > "$W/bin/lua"; chmod +x "$W/bin/lua"
command -v cc >/dev/null 2>&1 || { echo "skip: no cc for imgdither"; exit 0; }
cc -O2 -I"$R/tools/imgdither" -o "$W/imgdither.real" "$R/tools/imgdither/imgdither.c" 2>/dev/null || { echo "skip: imgdither does not build here"; exit 0; }
# nice -n 19 CMD: written to nice.log, then CMD runs (a stand-in: the real one is not asked what it did)
cat > "$W/fbin/nice" <<EOF
#!/bin/sh
[ "\$1" = -n ] && [ "\$2" = 19 ] || exit 1
shift 2
[ "\$1" = true ] || echo "\$*" >> "$W/nice.log"
exec "\$@"
EOF
chmod +x "$W/fbin/nice"
PATH=$W/fbin:$W/bin:$PATH; export PATH

mkdir -p "$W/new/bin"
for f in books.sh books.lua private.sh emoji.lua; do cp "$R/pumpkinos-kindle/$f" "$W/new/"; done
# imgdither as the helper calls it: a wrapper that logs (the output, size, bits, and whether a request was being handled)
cat > "$W/new/bin/imgdither" <<EOF
#!/bin/sh
b=\${2##*/}
r=0; [ -e "$W/D/request.run" ] && r=1
echo "\$b \$3 \$4 \$5 handling=\$r" >> "$W/img.log"
[ -n "\${SLOWCOVER:-}" ] && sleep "\$SLOWCOVER"
exec "$W/imgdither.real" "\$@"
EOF
chmod +x "$W/new/bin/imgdither"

case ${MUTATE:-} in
  nice) sed 's/^LP=\$NICE$/LP=/; s/^  LP=\$NICE$/  LP=/' "$W/new/books.sh" > "$W/m" ;;
  retry) sed 's/: > "\$c\/\$1\.no"/:/' "$W/new/books.sh" > "$W/m" ;;
  remove) sed 's/while IFS= read -r f; do rm -f "\$c\/\$f"; done/while IFS= read -r f; do :; done/' "$W/new/books.sh" > "$W/m" ;;
  size) sed 's/|| { rm -f "\$c"\/\*\.kim "\$c"\/\*\.no "\$c"\/\*\.part; echo/|| { echo/' "$W/new/books.sh" > "$W/m" ;;
  threshold) sed 's/\$1 >= 3000/$1 >= 0/' "$W/new/books.sh" > "$W/m" ;;
  "") : > "$W/m" ;;
esac
if [ -n "${MUTATE:-}" ]; then
  cmp -s "$W/m" "$W/new/books.sh" && { echo "FAIL the mutation $MUTATE changed nothing"; exit 1; }
  cp "$W/m" "$W/new/books.sh"
fi

# ---- the fake tree: EPUBs with a generated PNG (grey, with noise so it is not tiny), made-up titles
cat > "$W/mk.py" <<'EOF'
import os, sys, zipfile, zlib, struct
W = sys.argv[1]
def png(w, h, pat, noise=True):
    seed = [12345 + pat]
    def rnd():
        seed[0] = (seed[0] * 1103515245 + 12345) & 0x7fffffff
        return seed[0] >> 16
    rows = b''
    for y in range(h):
        row = bytearray([0])
        for x in range(w):
            if pat == 0: v = 220 if (y // 12) % 2 else 20
            elif pat == 1: v = 20 if (x - w // 2) ** 2 + (y - h // 3) ** 2 < (w // 3) ** 2 else 235
            else: v = 20 if (x + y) % 20 < 8 else 225
            if noise: v = max(0, min(255, v + rnd() % 21 - 10))
            row.append(v)
        rows += bytes(row)
    def chunk(t, d): return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)
    return b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0)) + chunk(b'IDAT', zlib.compress(rows)) + chunk(b'IEND', b'')
def epub(p, title, author, images):   # images: [(name in the zip, bytes)]
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with zipfile.ZipFile(p, 'w') as z:
        z.writestr('mimetype', 'application/epub+zip')
        z.writestr('META-INF/container.xml', '<?xml version="1.0"?><container><rootfiles><rootfile full-path="OEBPS/content.opf"/></rootfiles></container>')
        z.writestr('OEBPS/content.opf', '<package><metadata><dc:title>%s</dc:title><dc:creator>%s</dc:creator></metadata><manifest><item id="c0" href="ch0.xhtml"/></manifest><spine><itemref idref="c0"/></spine></package>' % (title, author))
        z.writestr('OEBPS/ch0.xhtml', '<html><body><h1>One</h1>%s</body></html>' % ('<p>Made up words for a made up book. </p>' * 40))
        for n, b in images: z.writestr(n, b)
d = W + '/docs/'
epub(d + 'Alpha Book.epub', 'Alpha Book', 'Ann Author', [('OEBPS/Images/cover.png', png(240, 360, 0))])
epub(d + 'Beta Two.epub', 'Beta Two', 'Ben Maker', [('OEBPS/art/i.png', png(16, 16, 2, False)), ('OEBPS/art/p01.png', png(240, 340, 1))])
epub(d + 'Gamma.epub', 'Gamma', 'Cy Writer', [])
epub(d + 'Delta.epub', 'Delta', 'Di Writer', [('OEBPS/cover.jpg', b'not a picture at all, a made up file ' * 200)])
epub(d + 'Epsilon Three.epub', 'Epsilon Three', 'Ed Writer', [('OEBPS/my pics/title page.png', png(200, 300, 2)), ('OEBPS/the-cover-art.png', png(220, 300, 0))])
os.makedirs(d, exist_ok=True)
open(d + 'Plain.txt', 'w').write('Some made up text.\n')
open(d + 'Page.html', 'w').write('<html><body>Made up.</body></html>')
EOF
python3 -I "$W/mk.py" "$W" || { echo "FAIL could not make the fake tree"; exit 1; }
cp "$W/mk.py" "$W/mk2.py"

# private books: a stand-in vault program that "decrypts" by copying; one private book exists
mkdir -p "$W/pvst"
printf 'Secret Title|Secret Author|secret.epub' > "$W/pvst/7000000001.meta"
cp "$W/docs/Alpha Book.epub" "$W/pvst/7000000001.book"
printf 'key' > "$W/pvkey"
printf '#!/bin/sh\n[ "$1" = dec ] && cat "$3"\n' > "$W/vb"; chmod +x "$W/vb"

D=$W/D; mkdir -p "$D"
HELPER_ENV="RDDIR=$D RDROOTS=$W/docs KODIR_=$W/ko RDTMP=$W/T PVVAULT=${ENC:-$W/none} PVKEY=$W/pvkey PVST=$W/pvst VB=$W/vb"
start() {   # start [SLOW]: the helper's own loop, in the background
  stop
  ( cd "$W/new" && exec env $HELPER_ENV SLOWCOVER="${1:-}" $SH ./books.sh 2>>"$W/err.log" ) &
  HP=$!; sleep 1
}
ask() {   # ask "list" | "open KEY": as the app does; waits for the answer
  rm -f "$D/status"; printf '%s\n' "$1" > "$D/request.new"; mv "$D/request.new" "$D/request"
  i=0; while [ $i -lt 90 ]; do case $(cat "$D/status" 2>/dev/null) in "ok "*|error*) return 0 ;; esac; sleep 1; i=$((i + 1)); done
  return 1
}
covdone() {   # waits until books.sh says no cover is left
  i=0; while [ $i -lt 120 ]; do [ "$(cat "$D/coverbatch" 2>/dev/null)" = 0 ] && return 0; sleep 1; i=$((i + 1)); done
  return 1
}
key() { printf %s "$1" | cksum | cut -d' ' -f1; }
kim() { printf '%s' "$D/covers/$(key "$W/docs/$1").kim"; }
no() { printf '%s' "$D/covers/$(key "$W/docs/$1").no"; }
has() { if [ -e "$1" ]; then echo y; else echo n; fi; }
hdr() { echo "$(head -c4 "$1") $(od -An -tu1 -j4 -N5 "$1" | awk 'NF { print $1 * 256 + $2, $3 * 256 + $4, $5 }')"; }   # "KIM1 w h bits" of a cover file
imgcalls() { c=$(grep -c . "$W/img.log" 2>/dev/null); echo "${c:-0}"; }

echo "-- the first list: answered first, then the covers"
: > "$W/img.log"; : > "$W/nice.log"
start 1
: > "$W/nice.log"   # (the helper tried nice with unzip when it started)
ask list; chk "the list is answered" "$(cat "$D/status")" "ok list"
chk "  ... before the covers: some are still to make" "$([ "$(cat "$D/coverbatch")" -gt 0 ] && echo y || echo n)" y
chk "  ... and none has been made yet, or not all" "$([ "$(imgcalls)" -lt 4 ] && echo y || echo n)" y
# a request in the middle of the covers: it is answered between two covers, and no cover is made while it runs
k=$(key "$W/docs/Plain.txt"); ask "open $k"
chk "an open request is answered while the covers are made" "$(cat "$D/status")" "ok open"
covdone; chk "the covers are done" "$(cat "$D/coverbatch")" 0
chk "no cover was made while a request was handled" "$(grep -c 'handling=1' "$W/img.log")" 0
chk "covers made: Alpha" "$(has "$(kim 'Alpha Book.epub')")" y
chk "covers made: Beta (the picture is the 340 high one, not the 16 pixel icon)" "$(hdr "$(kim 'Beta Two.epub')")" "KIM1 64 90 4"
chk "covers made: Epsilon" "$(has "$(kim 'Epsilon Three.epub')")" y
chk "Gamma has no picture: marked, no cover" "$(has "$(no 'Gamma.epub')")$(has "$(kim 'Gamma.epub')")" yn
chk "Delta's cover is not a picture: marked, no cover" "$(has "$(no 'Delta.epub')")$(has "$(kim 'Delta.epub')")" yn
chk "no cover for the TXT and the HTML page" "$(ls "$D/covers" | grep -c -e "$(key "$W/docs/Plain.txt")" -e "$(key "$W/docs/Page.html")")" 0
chk "none for the private book" "$(ls "$D/covers" | grep -c 7000000001)" 0
chk "Alpha: 'KIM1', at most 64 x 96, 4 bits" "$(hdr "$(kim 'Alpha Book.epub')")" "KIM1 64 96 4"
chk "a cover file fits one 4 KB page of the RAM disk" "$([ "$(wc -c < "$(kim 'Alpha Book.epub')")" -le 4096 ] && echo y || echo n)" y
chk "Epsilon: the picture with cover in its name, not the first one" "$(hdr "$(kim 'Epsilon Three.epub')")" "KIM1 64 87 4"
n=$(imgcalls); chk "imgdither ran once for each book that has a picture file (Alpha, Beta, Delta, Epsilon)" "$n" 4
chk "every program of a cover ran under nice -n 19 (unzip -l, unzip -p, imgdither)" "$(grep -c -e imgdither -e unzip "$W/nice.log")" "13"
chk "  ... the imgdither ones" "$(grep -c imgdither "$W/nice.log")" "$n"
chk "nothing on stderr" "$(cat "$W/err.log" 2>/dev/null)" ""

echo "-- not made again"
ask list; covdone
chk "a second list: no cover made again, none retried" "$(imgcalls)" "$n"
chk "  ... the covers are still there" "$(ls "$D/covers" | grep -c '\.kim$')" 3

echo "-- changes"
python3 -I - "$W" <<'EOF'
import sys
sys.argv = ['x', sys.argv[1]]
exec(open(sys.argv[1] + '/mk2.py').read().split("d = W + '/docs/'")[0])
d = sys.argv[1] + '/docs/'
epub(d + 'Zeta New.epub', 'Zeta New', 'Zo Writer', [('OEBPS/cover.png', png(300, 300, 1))])
EOF
ask list; covdone
chk "a new book: one more cover, only that one made" "$(imgcalls)" "$((n + 1))"
chk "  ... its size fits the box (square picture: 64 x 64)" "$(hdr "$(kim 'Zeta New.epub')")" "KIM1 64 64 4"
# Gamma gets a picture (the book changed): tried again
sleep 1
python3 -I - "$W" <<'EOF'
import sys
sys.argv = ['x', sys.argv[1]]
exec(open(sys.argv[1] + '/mk2.py').read().split("d = W + '/docs/'")[0])
d = sys.argv[1] + '/docs/'
epub(d + 'Gamma.epub', 'Gamma', 'Cy Writer', [('OEBPS/cover.png', png(100, 100, 0))])
EOF
ask list; covdone
chk "a book that changed: tried again, now it has a cover, the marker is gone" "$(has "$(kim 'Gamma.epub')")$(has "$(no 'Gamma.epub')")" yn
chk "  ... only that one was made again" "$(imgcalls)" "$((n + 2))"
rm -f "$W/docs/Beta Two.epub" "$W/docs/Delta.epub"
ask list; covdone
chk "a book removed: its cover goes with the next list" "$(has "$(kim 'Beta Two.epub')")" n
chk "  ... and a removed book's marker" "$(has "$(no 'Delta.epub')")" n
chk "  ... the others stay" "$(ls "$D/covers" | grep -c '\.kim$')" 4
chk "  ... nothing was made again" "$(imgcalls)" "$((n + 2))"

echo "-- another size: all again"
stop
echo "99 99" > "$D/covers/.v"; rm -f "$W/img.log"; : > "$W/img.log"
start
ask list; covdone
chk "covers made at another size are made again (4 books with a picture file now: Alpha, Epsilon, Gamma, Zeta)" "$(imgcalls)" 4
chk "  ... and the size is written down" "$(cat "$D/covers/.v")" "64 96"
chk "nothing on stderr (all)" "$(cat "$W/err.log" 2>/dev/null)" ""
stop

[ $fail = 0 ] && echo "all ok" || echo "SOME FAILED"
exit $fail
