#!/bin/sh
# books_cache_test.sh: Reader's book list (books.sh list, with its cache PALM/Reader/.listcache) must give the same
# PALM/Reader/books and index, byte for byte, as the one-book-at-a-time list of 0.114 (commit 4ec4e45): cold, warm and
# after changes (a book added, removed, touched; our place written; KOReader's notes changed; a title kept; the UTF-8
# mode switched; a broken cache). Opening an EPUB and a TXT must give the same book, pieces and marks as before.
# A fake documents tree: EPUBs (real little ones), TXT, HTML, PDF (not listed), names with spaces, | _ ' and umlauts,
# KOReader notes beside the books and in koreader/docsettings, broken and compiled ones.
#   sh tools/books_cache_test.sh                 the Mac's sh (or SH=dash, SH="busybox sh")
#   BOOKS_TEST_BUSYBOX=1 sh tools/books_cache_test.sh   every tool busybox has comes from busybox (as on the Kindle)
#   BENCH=300 sh tools/books_cache_test.sh       also times old and new with 300 books (this computer, not a Kindle)
#   BOOKS_REF=dir                                the old books.sh, books.lua, private.sh (else taken from git)
# needs python3 (makes the tree) and a Lua 5.1 (lua5.1 or luajit; the Kindle has 5.1).
R=$(cd "$(dirname "$0")/.." && pwd)
W=$(mktemp -d "${TMPDIR:-/tmp}/bookscache.XXXXXX")
[ -n "${KEEP:-}" ] || trap 'rm -rf "$W"' EXIT; echo "work: $W"
fail=0
chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1"; echo "     got:  $2"; echo "     want: $3"; fail=1; fi; }

mkdir -p "$W/bin"
if [ -n "${BOOKS_TEST_BUSYBOX:-}" ]; then   # busybox's applets first on the PATH (the ones it lacks, like cksum here, stay)
  bb=$(command -v busybox) || { echo "skip: no busybox"; exit 0; }
  for a in $(busybox --list); do case $a in busybox|lua*) ;; *) ln -s "$bb" "$W/bin/$a" ;; esac; done
  SH=${SH:-busybox sh}
fi
SH=${SH:-sh}
L=$(command -v lua5.1 || command -v luajit)
[ -z "$L" ] && lua -v 2>&1 | grep -q 'Lua 5\.1' && L=$(command -v lua)
[ -n "$L" ] || { echo "skip: no Lua 5.1 (lua5.1 or luajit)"; exit 0; }
printf '#!/bin/sh\nexec "%s" "$@"\n' "$L" > "$W/bin/lua"; chmod +x "$W/bin/lua"
PATH=$W/bin:$PATH; export PATH

# the helpers: new (this tree) and old (0.114)
mkdir -p "$W/new" "$W/old"
for f in books.sh books.lua private.sh emoji.lua; do cp "$R/pumpkinos-kindle/$f" "$W/new/"; done
cp "$R/pumpkinos-kindle/emoji.lua" "$W/old/"
if [ -n "${BOOKS_REF:-}" ]; then cp "$BOOKS_REF/books.sh" "$BOOKS_REF/books.lua" "$BOOKS_REF/private.sh" "$W/old/"
else for f in books.sh books.lua private.sh; do git -C "$R" show "4ec4e45:pumpkinos-kindle/$f" > "$W/old/$f" || { echo "skip: no git copy of 0.114 (set BOOKS_REF)"; exit 0; }; done; fi

# the fake tree: $W/docs and $W/more (the roots), $W/home (KOReader's home_dir), $W/ko (KOReader), $W/Dtpl (PALM/Reader)
cat > "$W/mk.py" <<'EOF'
import os, sys, zipfile
W, bench = sys.argv[1], int(sys.argv[2])
def cksum(b):   # POSIX cksum, for the keys of PALM/Reader/pos
    t = []
    for i in range(256):
        c = i << 24
        for _ in range(8): c = ((c << 1) ^ 0x04C11DB7) if c & 0x80000000 else (c << 1)
        t.append(c & 0xFFFFFFFF)
    crc = 0
    def add(x):
        nonlocal crc
        crc = ((crc << 8) & 0xFFFFFFFF) ^ t[((crc >> 24) ^ x) & 0xFF]
    for x in b: add(x)
    n = len(b)
    while n: add(n & 0xFF); n >>= 8
    return str(~crc & 0xFFFFFFFF)
def put(p, data, mt=None):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with open(p, 'wb') as f: f.write(data if isinstance(data, bytes) else data.encode())
    if mt: os.utime(p, (mt, mt))
def epub(p, title, author, chapters=2):
    os.makedirs(os.path.dirname(p), exist_ok=True)
    with zipfile.ZipFile(p, 'w') as z:
        z.writestr('mimetype', 'application/epub+zip')
        z.writestr('META-INF/container.xml', '<?xml version="1.0"?><container><rootfiles><rootfile full-path="OEBPS/content.opf"/></rootfiles></container>')
        items = ''.join('<item id="c%d" href="ch%d.xhtml"/>' % (i, i) for i in range(chapters))
        spine = ''.join('<itemref idref="c%d"/>' % i for i in range(chapters))
        z.writestr('OEBPS/content.opf', '<package><metadata><dc:title>%s</dc:title><dc:creator>%s</dc:creator></metadata><manifest>%s</manifest><spine>%s</spine></package>' % (title, author, items, spine))
        for i in range(chapters):
            z.writestr('OEBPS/ch%d.xhtml' % i, '<html><head><title>x</title></head><body><h1>Kapitel %d</h1>%s</body></html>' % (i + 1, '<p>Ein Satz &amp; noch einer, über Straßen. </p>' * 300))
def sidecar(book, body, mt, ko=False):
    b, e = book.rsplit('.', 1)
    p = (W + '/ko/docsettings' + b + '.sdr/metadata.' + e + '.lua') if ko else (b + '.sdr/metadata.' + e + '.lua')
    put(p, body, mt)
def ko(pct=None, title=None, authors=None, marks=()):
    s = 'return {\n'
    if pct is not None: s += '    ["percent_finished"] = %s,\n' % pct
    if title is not None or authors is not None:
        s += '    ["doc_props"] = {\n'
        if title is not None: s += '        ["title"] = "%s",\n' % title
        if authors is not None: s += '        ["authors"] = "%s",\n' % authors
        s += '    },\n'
    if marks:
        s += '    ["annotations"] = {\n' + ''.join('        [%d] = { ["drawer"] = "lighten", ["text"] = "%s" },\n' % (i + 1, m) for i, m in enumerate(marks)) + '    },\n'
    return s + '}\n'
D = W + '/Dtpl'
def pos(book, text, mt):
    put(D + '/pos/' + cksum(book.encode()), text, mt)
def ptitle(book, text, mt):
    put(D + '/pos/' + cksum(book.encode()) + '.title', text, mt)
docs, more, home = W + '/docs', W + '/more', W + '/home'
put(W + '/ko/settings.reader.lua', 'return {\n    ["home_dir"] = "%s/",\n}\n' % home)
T0 = 1700000000
if bench:   # just many books, a third read in KOReader, a sixth with our place
    for i in range(bench):
        p = '%s/Autor %03d/Buch_%03d.%s' % (docs, i % 40, i, ['epub', 'txt', 'html'][i % 3])
        if p.endswith('.epub'): epub(p, 'Buch %d' % i, 'Autor %d' % (i % 40), 1)
        else: put(p, 'Text %d\n' % i)
        if i % 3 == 0: sidecar(p, ko(0.1 + (i % 9) / 10, 'Buch %d' % i, 'Autor %d' % (i % 40), ['eine Stelle %d' % i]), T0 + i * 60)
        if i % 6 == 1: pos(p, '%d 100000\n' % (i * 100), T0 + i * 61)
    sys.exit(0)
names = ['Der Zauberberg.epub', 'krieg_und_frieden.epub', 'Ä Ö Ü ß.epub', 'O\'Brien - "Quotes".txt', 'a|pipe|name.txt',
         'Leerzeichen  doppelt.txt', 'Cyrillic Война.epub', 'emoji 📚 book.txt', 'UPPER.EPUB', 'mixed.Txt', 'page.html',
         'page2.HTM', 'page3.xhtml', 'nodots', 'notes.pdf', 'book.mobi', '_.txt', 'x.y.z.epub', 'tab-free [brackets] (1).epub',
         '#hash & amp.txt', 'Ünïcödé_Fíle.TXT']
books = []
for i, n in enumerate(names):
    p = '%s/%s' % (docs if i % 2 == 0 else more, n)
    if p.lower().endswith('.epub'): epub(p, 'EPUB %d' % i, 'Wer %d' % i)
    else: put(p, 'Hallo Welt %d\n\nZweiter Absatz.\n' % i)
    books.append(p)
for i in range(30):   # more ordinary books in folders, in all three roots
    root = [docs, more, home][i % 3]
    p = '%s/Reihe %d/Band_%02d.%s' % (root, i % 4, i, ['epub', 'txt', 'html', 'epub'][i % 4])
    if p.endswith('.epub'): epub(p, 'Band %d' % i, 'Reihe %d' % (i % 4), 1)
    else: put(p, 'Band %d\n' % i)
    books.append(p)
for skip in ['.hidden/x.epub', 'b.sdr/y.epub', 'system/z.epub', 'koreader/k.epub', 'pumpkin/p.epub', 'extensions/e.txt', 'palm/q.txt', 'My Clippings.txt', '.dot.txt']:
    put(docs + '/' + skip, 'skip')
# KOReader's notes: percent, title, author, marks; beside the book or in docsettings; broken, compiled, no percent
for i, p in enumerate(books[:60]):
    if i % 3 == 0 and p.rsplit('/', 1)[1] not in ('book.mobi', 'notes.pdf', 'nodots'): sidecar(p, ko(round(0.05 + i / 70, 4), 'KO Titel %d' % i if i % 2 else '', 'KO Autor %d\\nZweiter' % i, ['markiert %d' % i, 'kurz', 'zwei\\nZeilen hier']), T0 + i * 1000, ko=(i % 4 == 0))
sidecar(books[1], 'return { this is not lua', T0 + 5)
sidecar(books[5], b'\x1bLuaQ compiled', T0 + 6)
sidecar(books[7], ko(None, 'Ohne Prozent', None), T0 + 7)
sidecar(books[11], ko('1.7', 'Zu weit', 'X|Y'), T0 + 8)
# our place: newer and older than KOReader's, empty, odd
pos(books[0], '1200 5000\n', T0 + 99999)          # newer than its sidecar
pos(books[3], '10 100\n', T0 + 1)                 # older: KOReader's counts
pos(books[2], '', T0 + 50000)
pos(books[4], '  12\t300  \n', T0 + 60000)
pos(books[6], 'abc\n', T0 + 70000)
pos(books[8], '7 0\n', T0 + 70001)
pos(books[10], '42\n', T0 + 70002)
pos(books[25], '5 50 extra\n', T0 + 70003)
pos(books[26], '100 400\n', T0 + 70004)
ptitle(books[12], 'Aus dem EPUB\tAutorin\n', T0)
ptitle(books[14], '\tNur Autor\n', T0)
ptitle(books[16], 'Nur Titel', T0)
ptitle(books[3], 'Nicht gebraucht\tweil KO\n', T0)
ptitle(books[18], 'T\t\tmit\tTabs\t\n', T0)
EOF
python3 -I "$W/mk.py" "$W" 0 || { echo "FAIL could not make the fake tree"; exit 1; }

D0=$W/Dtpl
run() {   # run old|new: one list, PALM/Reader in $W/D.$1, the RAM folder in $W/T.$1
  (cd "$W/$1" && RDDIR=$W/D.$1 RDROOTS="$W/docs $W/more" KODIR_=$W/ko RDTMP=$W/T.$1 PVVAULT=$W/none PVKEY=$W/none \
    $SH -c 'set -- source; . ./books.sh; setmode; list' 2>>"$W/$1/err.log")
}
both() { for s in old new; do (cd "$W/D.$s" && eval "$1"); done; }   # the same change in both PALM/Reader folders
same() {   # same NAME: old and new lists are byte for byte the same
  run old; run new
  if cmp -s "$W/D.old/books" "$W/D.new/books" && cmp -s "$W/D.old/index" "$W/D.new/index" && [ -s "$W/D.new/books" ]; then
    chk "$1: books and index the same ($(grep -c . "$W/D.new/books") books)" y y
  else chk "$1: books and index the same" n y; diff "$W/D.old/index" "$W/D.new/index" | head -20; fi
}
changed() { sed -n 's/.*list: [0-9]* books (\([0-9]*\) changed).*/\1/p' "$W/new/books.log" | tail -n 1; }
key() { printf %s "$1" | cksum | cut -d' ' -f1; }
notes() { find "$W/docs" "$W/more" "$W/home" "$W/ko" -name 'metadata.*.lua' | grep -c .; }

echo "-- the list"
for s in old new; do rm -rf "$W/D.$s" "$W/T.$s"; cp -Rp "$D0" "$W/D.$s"; done
same "cold"
nb=$(grep -c . "$W/D.new/books")
chk "cold: every book and every KOReader note read" "$(changed)" "$((nb + $(notes)))"
chk "the cache is in PALM/Reader, one line a book and its header" "$(grep -c . "$W/D.new/.listcache")" "$((nb + 1))"
chk "nothing on stderr" "$(cat "$W/new/err.log")" ""
same "warm"
chk "warm: nothing read again (broken notes are remembered as broken)" "$(changed)" 0
touch -t 200001010000 "$W/D.new/.listcache"; touch -t 200001020000 "$W/mark2000"; run new
[ "$W/D.new/.listcache" -nt "$W/mark2000" ]; chk "warm: the cache is not written again when nothing changed" $? 1
rm -rf "$W/T.old" "$W/T.new"
same "after a restart (no notes in RAM, the cache kept)"
chk "after a restart: only KOReader's notes read again" "$(changed)" "$(notes)"

echo "-- changes"
printf 'neu\n' > "$W/docs/Neu hinzu.txt"; rm -f "$W/docs/a|pipe|name.txt"; touch "$W/docs/Der Zauberberg.epub"
same "a book added, one removed, one touched"
chk "only the new book read" "$(changed)" 1
chk "the removed book left the cache" "$(grep -c -F "a|pipe|name" "$W/D.new/.listcache")" 0
k=$(key "$W/docs/Neu hinzu.txt"); both "printf '50 100\n' > pos/$k; touch -t 203001010000 pos/$k"
same "our place written for the new book"
chk "our place: nothing read again" "$(changed)" 0
grep -q "^$k|50|" "$W/D.new/books"; chk "our place: 50 % shown" $? 0
sc="$W/ko/docsettings$W/docs/Der Zauberberg.sdr/metadata.epub.lua"
sleep 1; printf 'return { ["percent_finished"] = 0.9, ["doc_props"] = { ["title"] = "Neuer Titel" } }\n' > "$sc"
same "KOReader's notes changed"
chk "KOReader's notes: one read again" "$(changed)" 1
k=$(key "$W/docs/Reihe 2/Band_02.html"); both "printf 'Gemerkter Titel\tJemand\n' > pos/$k.title"
same "a title kept by opening"
both "printf 'x' > utf8"
same "UTF-8 mode on"
chk "UTF-8 mode: every book read again" "$(changed)" "$(( $(grep -c . "$W/D.new/books") + $(notes) ))"
both "rm -f utf8"
same "UTF-8 mode off again"
printf 'garbage\nno tabs here\n\t\t\n' >> "$W/D.new/.listcache"
same "a cache with garbage lines"
printf 'books-list-1 u0\n123\t%s\tFalscher Name\n' "$W/docs/Neu hinzu.txt" > "$W/D.new/.listcache.bad"
printf 'books-list-0 u0\n' > "$W/D.new/.listcache"
same "a cache of another version"
both "rm -rf pos"
same "no places at all"

mkdir -p "$W/cks"; printf '#!/bin/sh\n[ $# -gt 1 ] && exit 1\nexec %s "$@"\n' "$(command -v cksum)" > "$W/cks/cksum"; chmod +x "$W/cks/cksum"
rm -f "$W/D.new/.listcache"; PATH=$W/cks:$PATH same "a cksum that takes one file only (keys one by one)"
chk "  ... and the log says so" "$(grep -c 'cksum for all at once did not work' "$W/new/books.log")" 1
echo "-- names and keys, also bytes a Mac can't put in a file name"
printf '%s\n' "/a/Latin1 \351t\351.txt" "/a/b/x_y|z.epub" "/a/ trailing .txt" "/a/b.c/noext" "/a/b/.epub" "/a/\303\244\303\266 mix \344.txt" \
  "/a/emoji 📚.txt" "/a/soft­hyphen.txt" "/a/Ζεύς.epub" "/a/日本語.epub" > "$W/names"
want=$(while IFS= read -r f; do n=${f##*/}; n=${n%.*}; printf %s "$n" | tr '_|' '  ' | (cd "$W/old" && lua ./books.lua txt); echo; done < "$W/names")
got=$(cd "$W/new" && lua ./books.lua names < "$W/names")
chk "names: as tr | books.lua txt one by one (Windows-1252)" "$got" "$want"
want=$(while IFS= read -r f; do n=${f##*/}; n=${n%.*}; printf %s "$n" | tr '_|' '  ' | (cd "$W/old" && BOOKS_UTF8=1 lua ./books.lua txt); echo; done < "$W/names")
got=$(cd "$W/new" && BOOKS_UTF8=1 lua ./books.lua names < "$W/names")
chk "names: the same in UTF-8 mode" "$got" "$want"

echo "-- opening"
for b in "$W/docs/Ä Ö Ü ß.epub" "$W/more/O'Brien - \"Quotes\".txt" "$W/docs/Der Zauberberg.epub"; do
  k=$(key "$b"); nm=${b##*/}
  for s in old new; do
    (cd "$W/$s" && RDDIR=$W/D.$s RDROOTS="$W/docs $W/more" KODIR_=$W/ko RDTMP=$W/T.$s PVVAULT=$W/none PVKEY=$W/none \
      $SH -c 'k=$1; set -- source; . ./books.sh; setmode; open "$k"' x "$k" 2>>"$W/$s/err.log")
  done
  ok=y
  for f in book marks status cache/parts cache/c1.txt; do cmp -s "$W/D.old/$f" "$W/D.new/$f" || ok="n ($f)"; done
  chk "open $nm: book, marks, pieces the same" "$ok" y
done
chk "open: the log has kind, size and seconds, no name" \
  "$(grep -c 'open: epub [0-9]* KB converted in [0-9]*\.[0-9][0-9] s (text [0-9.]* s for 2 chapters, pieces [0-9.]* s, [0-9]* pieces)' "$W/new/books.log")" 2
chk "open: the log says when the book was ready" "$(grep -c 'open: ready in [0-9]*\.[0-9][0-9] s' "$W/new/books.log")" 3
chk "open: no book name in the log" "$(grep -c -e Zauberberg -e Brien -e 'Ö Ü' "$W/new/books.log")" 0
chk "nothing on stderr (new)" "$(cat "$W/new/err.log")" ""

if [ "${BENCH:-0}" -gt 0 ]; then
  echo "-- timing with $BENCH books, a third with KOReader notes ($(uname -sm), this computer, not a Kindle)"
  rm -rf "$W/docs" "$W/more" "$W/home" "$W/ko" "$W/Dtpl" "$W/D.old" "$W/D.new" "$W/T.old" "$W/T.new"
  python3 -I "$W/mk.py" "$W" "$BENCH" || exit 1
  mkdir -p "$W/Dtpl"; for s in old new; do cp -Rp "$W/Dtpl" "$W/D.$s"; done
  now() { python3 -I -c 'import time; print("%.2f" % time.time())'; }
  secs() { a=$(now); run "$1"; b=$(now); echo "$a $b" | awk '{ printf "%.2f", $2 - $1 }'; }
  echo "old, cold:     $(secs old) s"
  echo "old, again:    $(secs old) s"
  echo "new, cold:     $(secs new) s"
  echo "new, warm:     $(secs new) s"
  rm -rf "$W/T.new"; echo "new, restart:  $(secs new) s (cache kept, KOReader notes read again)"
  cmp -s "$W/D.old/index" "$W/D.new/index"; r=$?; chk "timing run: the same list" $r 0
  [ $r = 0 ] || { diff "$W/D.old/index" "$W/D.new/index" | head -20; cat "$W/old/err.log" "$W/new/err.log" | tail -20; }
fi
[ $fail = 0 ] && echo "all ok" || echo "SOME FAILED"
exit $fail
