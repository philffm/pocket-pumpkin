#!/bin/sh
# books.sh: the Reader app's helper. Started by run.sh. Finds the books on the Kindle (TXT, HTML, EPUB) and turns the
# one you open into small Windows-1252 pieces. The books, and KOReader's .sdr folders beside them, are only read.
#   PALM/Reader/request   "list" or "open <key>", written by the app
#   PALM/Reader/books     key|percent|title|author|read      read ones first, newest first
#   PALM/Reader/book      "key<TAB>title<TAB>start", then books.lua split's lines
#   PALM/Reader/marks     what KOReader has highlighted in the open book, one a line
#   PALM/Reader/cache/    c1.txt ..: the open book; i<id>: its pictures, made small by bin/imgdither
#   PALM/Reader/covers/   <key>.kim: the small cover of an EPUB for the tiles view (made in the background, one at a
#                         a time, after the list is answered), <key>.no: it has no picture, .v: the size they were made at
#   PALM/Reader/coverbatch how many covers are still to make (written after a list, every 10 covers, and at the end)
#   PALM/Reader/pictures  1 (default): pictures dithered to black and white, 4: 16 grays, 0: no pictures (written by the app)
#   PALM/Reader/pos/<key> "offset length", written by the app; where you are
#   PALM/Reader/request   also "find <words>" (Project Gutenberg's catalogue; no words: the most downloaded) and "get <n>"
#                         (the n-th line of found, as an EPUB in /mnt/us/books, where the next "list" finds it)
#   PALM/Reader/found     "id|title|author", the answer to find; found.q: what was asked
#   Your own OPDS catalogues: PALM/Reader/catalogs "address|user|password" (written by the app); requests
#   "opds <address>", "opds-search <words>", "opds-get <n>" (the n-th line of cat); PALM/Reader/cat the answer
#   (books.lua feed's lines); "ok opds". http only inside a home network, else https with the certificate checked.
#   PALM/Reader/status    "ok list", "ok open", "ok find", "ok get <id>", "busy ...", "error: ...", written last
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
cd "$(dirname "$0")"
D=${RDDIR:-vfs/app_card/PALM/Reader}
KO=${KODIR_:-/mnt/us/koreader}
ROOTS=${RDROOTS:-/mnt/us/documents /mnt/us/books}
T=${RDTMP:-/tmp/reader}
log() { echo "$(date '+%F %T') $*" >> ./books.log; }
status() { echo "$*" > "$D/status"; }
lu() { lua ./books.lua "$@" 2>>./books.log; }
TAB=$(printf '\t')
setmode() {  # the app writes PALM/Reader/utf8 when it shows UTF-8 (Unicode plugin); a change drops what was kept in the other form
  m=0; [ -f "$D/utf8" ] && m=1
  if [ "$(cat "$D/.mode" 2>/dev/null || echo 0)" != "$m" ]; then rm -rf "$T/meta"; rm -f "$D"/pos/*.title; echo $m > "$D/.mode"; fi
  BOOKS_UTF8=$m; export BOOKS_UTF8
}

UNZIP=
if command -v unzip >/dev/null 2>&1; then UNZIP=unzip; elif busybox unzip 2>&1 | grep -q '^Usage'; then UNZIP="busybox unzip"; fi
LP=; UZ=$UNZIP   # while a cover is made: LP is "nice -n 19", UZ the unzip that nice can start
unz() { $LP $UZ -p "$1" "$(printf %s "$2" | sed 's/[][*?\\]/\\&/g')" 2>/dev/null; }   # one file of a zip, to stdout
# nice must find unzip, too (a shell may know "unzip" as an applet that has no file: then "busybox unzip")
NICE=; UZN=$UNZIP
if [ -n "$UNZIP" ]; then
  nice -n 19 $UNZIP >/dev/null 2>&1
  if [ $? != 127 ]; then NICE="nice -n 19"
  else nice -n 19 busybox unzip >/dev/null 2>&1; [ $? = 127 ] || { NICE="nice -n 19"; UZN="busybox unzip"; }; fi
fi

key() { printf %s "$1" | cksum | cut -d' ' -f1; }
mtime() { date -r "$1" +%s 2>/dev/null || echo 0; }
# "mtime path" for each file, with one program for all of them (busybox stat -c; stat -f on a Mac for the tests)
if stat -c %Y . >/dev/null 2>&1; then mtimes() { stat -c '%Y %n' "$@" 2>/dev/null; }
elif stat -f %m . >/dev/null 2>&1; then mtimes() { stat -f '%m %N' "$@" 2>/dev/null; }
else mtimes() { for x; do echo "$(mtime "$x") $x"; done; }; fi
# hundredths of a second, in TK, without starting a program on the Kindle
tick() { if [ -r /proc/uptime ]; then read -r TK _ < /proc/uptime; TK=${TK%.*}${TK#*.}; while [ "${TK#0}" != "$TK" ] && [ ${#TK} -gt 1 ]; do TK=${TK#0}; done; else TK=$(( $(date +%s) * 100 )); fi; }
hs() { printf '%d.%02d' $(( $1 / 100 )) $(( $1 % 100 )); }   # hundredths -> "s.hh"
since() { s=$TK; tick; hs $(( TK - s )); TK=$s; }   # seconds since the last tick
sidecar() {   # KOReader's notes about a book: beside it, or in its docsettings folder
  e=${1##*.}; b=${1%.*}
  for f in "$b.sdr/metadata.$e.lua" "$KO/docsettings$b.sdr/metadata.$e.lua"; do [ -f "$f" ] && { echo "$f"; return 0; }; done
  return 1
}
meta() {   # meta BOOK KEY -> the file with what books.lua reads from the sidecar (kept until it changes)
  m=$(sidecar "$1") || return 1
  c=$T/meta/$2
  if [ ! -f "$c" ] || [ "$m" -nt "$c" ]; then lu meta "$m" > "$c" || { rm -f "$c"; return 1; }; fi
  echo "$c"
}
# how far: sets PCT (0..1, or empty) and AT (when last read, 0 never), from our place or KOReader's, the newer one
progress() {   # progress BOOK KEY
  PCT= AT=0 MINE= MF=
  p=$D/pos/$2
  if s=$(sidecar "$1"); then
    MF=$(meta "$1" "$2") && { PCT=$(head -n 1 "$MF" | cut -f1); [ "$PCT" = - ] && PCT=; AT=$(mtime "$s"); }
  fi
  if [ -f "$p" ] && [ "$(mtime "$p")" -ge "$AT" ]; then
    read -r off len < "$p"
    AT=$(mtime "$p"); MINE=$off
    PCT=$(awk -v o="${off:-0}" -v l="${len:-0}" 'BEGIN { if (l > 0) printf "%.4f", o / l }')
  fi
}

roots() {
  h=$(sed -n 's/.*\["home_dir"\] *= *"\([^"]*\)".*/\1/p' "$KO/settings.reader.lua" 2>/dev/null | head -n 1)
  { for r in $ROOTS; do echo "$r"; done; [ -n "$h" ] && echo "$h"; } | awk '{ sub(/\/$/, "") } $0 != "" && !seen[$0]++'
}
books() {
  roots | while read -r r; do
    [ -d "$r" ] || continue
    find "$r" -type f 2>/dev/null
  done | awk '!seen[$0]++' | while IFS= read -r f; do
    # with encryption on, what waits in the private folder is not a book of the library
    case $f in */private-books/*) pv_on && continue ;; esac
    case $f in */.*|*.sdr/*|*/system/*|*/koreader/*|*/pumpkin/*|*/extensions/*|*/palm/*|*"/My Clippings.txt") continue ;; esac
    case $f in *.[eE][pP][uU][bB]|*.[pP][dD][fF]|*.[tT][xX][tT]|*.[mM][dD]|*.[hH][tT][mM]|*.[hH][tT][mM][lL]|*.[xX][hH][tT][mM][lL]) echo "$f" ;; esac
  done
}

# EPUB and PDF first, then text files, then web pages: a folder full of saved pages must not push the books off the list
byType() { awk '{ l = tolower($0); p = l ~ /\.(epub|pdf)$/ ? 1 : l ~ /\.(txt|md)$/ ? 2 : 3; print p "\t" $0 }' | sort | cut -f2-; }

# The list. On the Kindle every program started costs time (cksum, awk, date, a Lua for each book made 300 books take
# about 20 s), so it is built with a few programs for all books together:
#   - the key and the title made from the file name depend only on the path (and the UTF-8 mode): they are kept in
#     PALM/Reader/.listcache ("key<TAB>path<TAB>name title", about 50 KB for 300 books; it holds titles, so it stays
#     with the Palm data, encrypted with it when encryption is on) and worked out only for books not seen before;
#   - how far and when (KOReader's notes, our place) change without the book changing: looked at every time, the
#     dates with one stat for all, KOReader's notes read by one Lua for all that changed (kept in $T/meta as before).
# The result is the same, line for line, as the one-book-at-a-time way (tools/books_cache_test.sh compares them).
# ------------------------------------------------------------------ free books: Project Gutenberg (public domain)
# The catalogue is its OPDS search, the books its EPUBs, over https with the certificate check (tlsget.sh, never -k).
[ -r ./tlsget.sh ] && . ./tlsget.sh
GUT=${RDGUT:-https://www.gutenberg.org}
UA="PocketPumpkin/1.5 (Kindle reader; +https://github.com/philffm/pocket-pumpkin)"
urlenc() { printf %s "$1" | od -An -v -tx1 | tr -d ' \n' | sed 's/../%&/g'; }
find_books() {   # find_books WORDS
  w=$1
  status "busy looking for books"
  mkdir -p "$T"
  if [ -n "$w" ]; then u="$GUT/ebooks/search.opds/?query=$(urlenc "$w")"; else u="$GUT/ebooks/search.opds/?sort_order=downloads"; fi
  rm -f "$T/opds"
  vget "$u" "$T/opds" -L -m 40 -A "$UA" 2>>./books.log; r=$?
  if [ $r != 0 ]; then
    if tls_bad $r; then status "error: the Kindle can't check the certificate of gutenberg.org"; else status "error: Project Gutenberg did not answer"; fi
    return
  fi
  lu opds < "$T/opds" > "$D/found.new" || { rm -f "$D/found.new"; status "error: the answer of Project Gutenberg was unreadable"; return; }
  mv "$D/found.new" "$D/found"; printf '%s\n' "$w" > "$D/found.q"
  status "ok find"
}
get_book() {   # get_book N: the N-th line of found, as an EPUB
  line=$(sed -n "${1}p" "$D/found" 2>/dev/null)
  [ -n "$line" ] || { status "error: no such book in the list"; return; }
  id=${line%%|*}; rest=${line#*|}; title=${rest%%|*}; auth=${rest#*|}
  case $id in ''|*[!0-9]*) status "error: no such book in the list"; return ;; esac
  name=$(printf '%s - %s' "$title" "$auth" | tr -c 'A-Za-z0-9 ._-' '_' | sed 's/__*/_/g; s/^[ _]*//; s/[ _]*$//' | cut -c1-80)
  dir=${RDGET:-/mnt/us/books}
  mkdir -p "$dir" 2>/dev/null || { status "error: can't write to $dir"; return; }
  dest="$dir/$name ($id).epub"
  [ -s "$dest" ] && { status "ok get $id"; return; }   # already there
  status "busy downloading"
  mkdir -p "$T"; rm -f "$T/dl.epub"
  vget "$GUT/ebooks/$id.epub3.images" "$T/dl.epub" -L -m 240 -A "$UA" --max-filesize 40000000 2>>./books.log; r=$?
  if [ $r != 0 ]; then
    rm -f "$T/dl.epub"
    if tls_bad $r; then status "error: the Kindle can't check the certificate of gutenberg.org"; else status "error: the download did not work"; fi
    return
  fi
  [ "$(head -c 2 "$T/dl.epub")" = PK ] || { rm -f "$T/dl.epub"; status "error: that was not an EPUB file"; return; }
  mv "$T/dl.epub" "$dest" && status "ok get $id" || status "error: can't write to $dir"
}

# ------------------------------------------------------------------ your own OPDS catalogues (Calibre, Calibre-Web, ...)
origin() { printf %s "$1" | sed -n 's#^\(https\{0,1\}://[^/?\#]*\).*#\1#p'; }
home_host() {   # true for an address of this home network: the only place plain http is allowed
  h=${1#*://}; h=${h%%[/?#]*}
  case $h in *@*) return 1 ;; '[::1]'*) return 0 ;; esac
  h=${h%:*}
  case $h in localhost|*.local) return 0 ;; esac
  case $h in *[!0-9.]*) return 1 ;; esac
  case $h in 10.*|127.*|192.168.*|169.254.*|172.1[6-9].*|172.2[0-9].*|172.3[01].*) return 0 ;; esac
  return 1
}
cat_get() {   # cat_get URL OUT MAXBYTES SECONDS: 0, or an error in the status. The password goes only to its own catalogue.
  cu=$1; co=$2
  case $cu in
    https://*) ;;
    http://*) home_host "$cu" || { status "error: this catalogue needs https"; return 1; } ;;
    *) status "error: that is not a web address"; return 1 ;;
  esac
  mkdir -p "$T"; o=$(origin "$cu"); cfg=$T/curl.cfg
  ( umask 077; : > "$cfg" )
  if [ -f "$D/catalogs" ]; then
    while IFS='|' read -r c_url c_user c_pass || [ -n "$c_url" ]; do
      [ -n "$c_user" ] && [ "$(origin "$c_url")" = "$o" ] || continue
      printf 'user = "%s"\nanyauth\n' "$(printf '%s:%s' "$c_user" "$c_pass" | sed 's/\\/\\\\/g; s/"/\\"/g')" > "$cfg"
      break
    done < "$D/catalogs"
  fi
  rm -f "$co"
  case $cu in https://*) rp='=https' ;; *) rp='=http,https' ;; esac
  code=$(vget "$cu" "$co" -g -K "$cfg" -L --proto '=http,https' --proto-redir "$rp" -m "$4" --max-filesize "$3" -A "$UA" -w '%{http_code}' 2>>./books.log); r=$?
  rm -f "$cfg"
  [ $r = 0 ] && return 0
  rm -f "$co"
  if tls_bad $r; then status "error: the Kindle can't check this server's certificate"
  else case $code in 401|403) status "error: wrong user name or password" ;; 404) status "error: no catalogue at this address" ;;
    *) if [ $r = 63 ]; then status "error: too big for the Kindle"; else status "error: the catalogue did not answer"; fi ;; esac
  fi
  return 1
}
open_feed() {   # open_feed URL
  status "busy opening the catalogue"
  cat_get "$1" "$T/feed" 1500000 40 || return
  lu feed "$1" < "$T/feed" > "$D/cat.new" || { rm -f "$D/cat.new"; status "error: that is not an OPDS catalogue"; return; }
  # how this catalogue is searched is said on its first page: kept while you browse the same server
  s=$(awk -F'|' '$1 == "s" { print $2 "|" $3; exit }' "$D/cat.new")
  if [ -n "$s" ]; then printf '%s|%s\n' "$(origin "$1")" "$s" > "$D/cat.search"
  elif [ "$(cut -d'|' -f1 "$D/cat.search" 2>/dev/null)" != "$(origin "$1")" ]; then rm -f "$D/cat.search"; fi
  awk -F'|' '$1 == "n" { print $2; exit }' "$D/cat.new" > "$D/cat.next"
  grep '^[fb]|' "$D/cat.new" > "$D/cat"; rm -f "$D/cat.new"
  printf '%s\n' "$1" > "$D/cat.url"   # where we are: a search result is a place Back can return to
  status "ok opds"
}
search_feed() {   # search_feed WORDS
  IFS='|' read -r _ t kind < "$D/cat.search" 2>/dev/null || { status "error: this catalogue has no search"; return; }
  status "busy looking for books"
  if [ "$kind" = osd ]; then
    cat_get "$t" "$T/osd" 100000 30 || return
    o=$(origin "$t"); t=$(lu osd < "$T/osd")
    case $t in http://*|https://*) ;; /*) t=$o$t ;; *) status "error: this catalogue has no search"; return ;; esac
  fi
  q=$(urlenc "$1")
  u=$(printf %s "$t" | sed "s/{searchTerms}/$q/g; s/{[^}]*?}//g; s/{startPage}/1/g; s/{startIndex}/0/g; s/{count}/50/g; s/{[^}]*}//g")
  [ "$u" != "$t" ] || { status "error: this catalogue has no search"; return; }
  open_feed "$u"
}
feed_book() {   # feed_book N: the N-th line of cat, as an EPUB
  IFS='|' read -r kind u title auth <<EOF
$(sed -n "${1}p" "$D/cat" 2>/dev/null)
EOF
  [ "$kind" = b ] || { status "error: no such book in the list"; return; }
  name=$(printf '%s - %s' "$title" "$auth" | tr -c 'A-Za-z0-9 ._-' '_' | sed 's/__*/_/g; s/^[ _]*//; s/[ _.-]*$//; s/^\.*//' | cut -c1-80)
  id=$(printf %s "$u" | cksum | cut -d' ' -f1)
  dir=${RDGET:-/mnt/us/books}
  mkdir -p "$dir" 2>/dev/null || { status "error: can't write to $dir"; return; }
  dest="$dir/${name:-book} ($id).epub"
  [ -s "$dest" ] && { status "ok get $id"; return; }
  status "busy downloading"
  part="$dir/.download.part"   # on the drive, not in /tmp: that is RAM, and a book may be 40 MB
  cat_get "$u" "$part" 40000000 240 || return
  [ "$(head -c 2 "$part")" = PK ] || { rm -f "$part"; status "error: that was not an EPUB file"; return; }
  mv "$part" "$dest" && status "ok get $id" || status "error: can't write to $dir"
}

# ------------------------------------------------------------------ the place you read to, back into KOReader
# For an EPUB that has KOReader's notes file (<book>.sdr/metadata.epub.lua, made when KOReader opened it once): when your
# place in Reader (PALM/Reader/pos/<key>, "offset length") is newer than that file, its last_xpointer is set to the start of
# your chapter (/body/DocFragment[N]/body: chapter exact, not the paragraph) and percent_finished to your percent; nothing else
# in the file changes (books.lua koback checks that), the first version of a file is kept in PALM/Reader/kobak/<key>.lua.
# KOReader is not running while Palm OS is (run.sh closes it), so nothing writes at the same time. Switch off: PALM/Reader/koback_off.
# The chapter comes from cache/spine (books.lua split: where each chapter starts in the text), so only a book converted since 1.7 has one.
koback() {
  [ -f "$D/koback_off" ] && return
  [ -d "$D/pos" ] || return
  for pf in "$D"/pos/*; do
    [ -f "$pf" ] || continue
    k=${pf##*/}; case $k in *[!0-9]*) continue ;; esac   # a key is a number: not .title, not .ko
    read -r off tot < "$pf" 2>/dev/null
    case $off in ''|*[!0-9]*) continue ;; esac
    case $tot in ''|*[!0-9]*) continue ;; esac
    [ "$tot" -gt 0 ] || continue
    [ "$(cat "$pf.ko" 2>/dev/null)" = "$off $tot" ] && continue   # written already
    f=$(awk -F'\t' -v k="$k" '$6 == k { print $5; exit }' "$D/index" 2>/dev/null)
    case $f in *.[eE][pP][uU][bB]) ;; *) continue ;; esac
    md="${f%.*}.sdr/metadata.${f##*.}.lua"
    [ -f "$md" ] || continue
    [ "$pf" -nt "$md" ] || continue                       # you read on in KOReader since: its place wins
    sp=; if [ "${cur_key:-}" = "$k" ] || [ "$(cut -d' ' -f1 "$D/cache/stamp" 2>/dev/null)" = "$k" ]; then sp=$D/cache/spine; elif [ -f "$D/cache.$k/spine" ]; then sp=$D/cache.$k/spine; fi
    [ -n "$sp" ] && [ -f "$sp" ] || { log "koback: $k has no chapter list yet (open it once)"; continue; }
    n=1; while read -r b; do [ "$b" -le "$off" ] 2>/dev/null && n=$((n + 1)); done < "$sp"
    pct=$(awk -v o="$off" -v t="$tot" 'BEGIN { printf "%.6f", o / t }')
    mkdir -p "$D/kobak"; [ -f "$D/kobak/$k.lua" ] || cp "$md" "$D/kobak/$k.lua"
    r=$(lu koback "$md" "/body/DocFragment[$n]/body" "$pct")
    log "koback: $k chapter $n, $pct: $r"
    case $r in ok*) echo "$off $tot" > "$pf.ko"; touch "$pf" ;; esac   # touch: your place stays the newer one
  done
}

LC_HDR=books-list-1
list() {
  status "busy looking for books"
  koback
  tick
  [ -x ./bin/imgdither ] && echo 1 > "$D/coverbatch"   # "some may come": the app looks again until covers_plan has counted
  mkdir -p "$T/meta" "$D/pos"
  : > "$T/all"
  books | byType | head -n 300 > "$T/files"
  nfiles=$(grep -c . "$T/files")
  rm -f "$T/new"
  C=$D/.listcache
  # what the cache knows (only if made in the same mode); the paths it doesn't know go to $T/new
  [ -f "$C" ] || C=/dev/null
  awk -F'\t' -v hdr="$LC_HDR u$BOOKS_UTF8" -v new="$T/new" '
    FILENAME == ARGV[1] { if (FNR == 1) ok = ($0 == hdr); else if (ok && NF >= 2) { k[$2] = $1; n[$2] = $3 }; next }
    !($0 in k) && !seen[$0]++ { print > new }
    END { close(new) }' "$C" "$T/files" > /dev/null
  [ -f "$T/new" ] || : > "$T/new"
  nnew=$(grep -c . "$T/new")
  if [ "$nnew" -gt 0 ]; then
    # keys: cksum of each path, as key() does, with one cksum for all (each path written into a file of its own,
    # named 1..N and given in that order: line i is book i); if that doesn't come out right, one cksum per book
    rm -rf "$T/k"; mkdir -p "$T/k"; i=0; set --
    while IFS= read -r f; do i=$((i + 1)); printf %s "$f" > "$T/k/$i"; set -- "$@" "$i"; done < "$T/new"
    (cd "$T/k" && cksum "$@") 2>/dev/null | cut -d' ' -f1 > "$T/newkeys"; set --
    rm -rf "$T/k"
    if [ "$(grep -c '^[0-9][0-9]*$' "$T/newkeys")" != "$nnew" ] || [ "$(grep -c . "$T/newkeys")" != "$nnew" ]; then
      log "list: cksum for all at once did not work, one by one"
      while IFS= read -r f; do key "$f"; done < "$T/new" > "$T/newkeys"
    fi
    lu names < "$T/new" > "$T/newnames"
    awk -v keys="$T/newkeys" -v names="$T/newnames" '
      { k = ""; getline k < keys; nm = ""; getline nm < names; print k "\t" $0 "\t" nm }' "$T/new" > "$T/newrows"
  else : > "$T/newrows"; fi
  awk -F'\t' -v hdr="$LC_HDR u$BOOKS_UTF8" -v newrows="$T/newrows" -v cache="$T/cache.new" '
    FILENAME == ARGV[1] { if (FNR == 1) ok = ($0 == hdr); else if (ok && NF >= 2) row[$2] = $0; next }
    FNR == 1 { while ((getline l < newrows) > 0) { split(l, a, "\t"); row[a[2]] = l }; print hdr > cache }
    !seen[$0]++ { print row[$0]; print row[$0] > cache }' "$C" "$T/files" > "$T/rows"
  # keep what was learned (only when something changed: with encryption on, PALM is saved again after a change)
  if [ "$nfiles" -gt 0 ] && ! cmp -s "$T/cache.new" "$D/.listcache"; then
    cp "$T/cache.new" "$D/.listcache.part" && mv "$D/.listcache.part" "$D/.listcache"
  fi
  rm -f "$T/new" "$T/newkeys" "$T/newnames" "$T/newrows" "$T/cache.new"
  # what each book has beside it: only tests built into the shell here, no program per book
  : > "$T/metajobs"; : > "$T/mt"; set --
  while IFS="$TAB" read -r k f nt; do
    e=${f##*.}; b=${f%.*}; sc=
    if [ -f "$b.sdr/metadata.$e.lua" ]; then sc=$b.sdr/metadata.$e.lua
    elif [ -f "$KO/docsettings$b.sdr/metadata.$e.lua" ]; then sc=$KO/docsettings$b.sdr/metadata.$e.lua; fi
    pf=0; [ -f "$D/pos/$k" ] && { pf=1; set -- "$@" "$D/pos/$k"; }
    tf=0; [ -f "$D/pos/$k.title" ] && tf=1
    if [ -n "$sc" ]; then
      set -- "$@" "$sc"
      c=$T/meta/$k   # read again when it changed (a broken one, c.bad, too)
      if { [ ! -f "$c" ] || [ "$sc" -nt "$c" ]; } && { [ ! -f "$c.bad" ] || [ "$sc" -nt "$c.bad" ]; }; then
        printf '%s\t%s\n' "$c" "$sc" >> "$T/metajobs"
      fi
    fi
    [ $# -ge 100 ] && { mtimes "$@" >> "$T/mt"; set --; }
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$k" "$pf" "$tf" "$f" "$sc" "$nt"
  done < "$T/rows" > "$T/probe"
  [ $# -gt 0 ] && mtimes "$@" >> "$T/mt"; set --
  nmeta=$(grep -c . "$T/metajobs")
  [ "$nmeta" -gt 0 ] && lu metas < "$T/metajobs"
  # the rows, as progress() and the loop of old made them: the newer of KOReader's percent and our place wins
  awk -F'\t' -v M="$T/meta/" -v P="$D/pos/" '
    function num(s) { return s ~ /^[ \t\n]*[-+]?([0-9]+\.?[0-9]*|\.[0-9]+)([eE][-+]?[0-9]+)?[ \t\n]*$/ }
    FILENAME == ARGV[1] { i = index($0, " "); mt[substr($0, i + 1)] = substr($0, 1, i - 1) + 0; next }
    {
      k = $1; f = $4; sc = $5; nt = $6; AT = 0; pct = ""; title = ""; who = ""
      if (sc != "") {
        c = M k; l = ""
        if ((getline l < c) > 0) { split(l, a, "\t"); pct = a[1]; if (pct == "-") pct = ""; title = a[2]; who = a[3]; AT = (sc in mt) ? mt[sc] : 0 }
        close(c)
      }
      p = P k
      if ($2 == 1 && ((p in mt) ? mt[p] : 0) >= AT) {   # read -r off len < pos
        l = ""; getline l < p; close(p)
        sub(/^[ \t]+/, "", l); i = match(l, /[ \t]/)
        if (i) { off = substr(l, 1, i - 1); len = substr(l, i); sub(/^[ \t]+/, "", len); sub(/[ \t]+$/, "", len) } else { off = l; len = "" }
        if (off == "") off = "0"; if (len == "") len = "0"
        AT = (p in mt) ? mt[p] : 0; pct = ""
        if (num(len) ? len + 0 > 0 : len > "0") { if (len + 0 != 0) pct = sprintf("%.4f", off / len) }
      }
      if (title == "" && $3 == 1) {   # IFS=<tab> read -r title who < pos/<key>.title
        t = p ".title"; l = ""; getline l < t; close(t)
        sub(/^\t+/, "", l); i = index(l, "\t")
        if (i) { title = substr(l, 1, i - 1); who = substr(l, i); sub(/^\t+/, "", who); sub(/\t+$/, "", who) } else { title = l; who = "" }
      }
      if (title == "") title = nt
      pc = ""; if (pct != "") pc = sprintf("%d", pct * 100 + 0.5)
      printf "%s\t%s\t%s\t%s\t%s\t%s\n", AT, title, who, pc, f, k
    }' "$T/mt" "$T/probe" >> "$T/all"
  rm -f "$T/rows" "$T/probe" "$T/mt" "$T/metajobs"
  # the private books (private.sh): their names exist only inside the encrypted storage
  for id in $(pv_ids); do
    meta=$(pv_dec "$id.meta") || continue
    progress "$PVST/$id.book" "$id"
    pc=; [ -n "$PCT" ] && pc=$(awk -v p="$PCT" 'BEGIN { printf "%d", p * 100 + 0.5 }')
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$AT" "$(echo "$meta" | cut -d'|' -f1)" "$(echo "$meta" | cut -d'|' -f2)" "$pc" "$PVST/$id.book" "$id" >> "$T/all"
  done
  # a scan that finds nothing (a drive that wasn't ready, an unlucky moment) must not wipe a list that worked
  if [ ! -s "$T/all" ] && [ -s "$D/index" ]; then log "list: the scan found no books ($nfiles files), keeping the old list"; status "ok list"; COVLEFT=0; covsignal; return; fi
  sort -t "$TAB" -k1,1nr -k2,2f "$T/all" > "$D/index"
  awk -F'\t' '{ printf "%s|%s|%s|%s|%d\n", $6, $4, $2, $3, ($1 > 0) }' "$D/index" > "$D/books"
  log "list: $(grep -c . "$D/books") books ($((nnew + nmeta)) changed) in $(since) s"
  status "ok list"
  covers_plan   # after the answer: the app is not kept waiting
}

# The covers for the tiles view. After a list has been answered, covers_plan makes the list of the EPUBs that have no
# cover yet (or changed since), and the main loop makes one cover between two requests, at low priority, so an open
# request waits for one cover at most. Nothing is made for a private book (its picture must not be kept in the clear).
#   covers/<key>.kim  KIM1 file made by imgdither, at most 64 x 96, 4 bits (16 grays): 3.1 KB, so one 4 KB page of the RAM
#                     disk (with encryption on that is where PALM lives); 300 books take about 1.2 MB
#   covers/<key>.no   no picture in the book, or it could not be converted: not tried again until the book changes
# The picture: a name starting with "cover", else one containing it, else the first picture of 3000 bytes or more.
CW=64 CH=96
COVLEFT=0 COVMADE=0
covsignal() { echo "$COVLEFT" > "$D/coverbatch.part" && mv "$D/coverbatch.part" "$D/coverbatch"; }
cover_pick() {   # the name of the picture in the EPUB $1: unzip -l, the name is what follows size, date and time
  $LP $UZ -l "$1" 2>/dev/null | awk '
    $2 ~ /^[0-9][0-9\/-]*$/ && $3 ~ /^[0-9][0-9:]*$/ {
      n = $0; sub(/^[ \t]*[^ \t]+[ \t]+[^ \t]+[ \t]+[^ \t]+[ \t]+/, "", n)
      l = tolower(n); b = l; sub(/.*\//, "", b)
      if (l !~ /\.(jpe?g|png|gif)$/) next
      s = b ~ /^cover/ ? 3 : b ~ /cover/ ? 2 : $1 >= 3000 ? 1 : 0
      if (s > best) { best = s; pick = n }
    }
    END { print pick }'
}
cover_make() {   # cover_make KEY BOOK
  c=$D/covers
  rm -f "$c/$1.kim" "$c/$1.no" "$c/$1.part"
  LP=$NICE; UZ=$UZN
  name=$(cover_pick "$2")
  if [ -n "$name" ] && unz "$2" "$name" > "$T/cover.in" && [ -s "$T/cover.in" ] &&
     $LP ./bin/imgdither "$T/cover.in" "$c/$1.part" $CW $CH 4 >/dev/null 2>&1 && [ -s "$c/$1.part" ]; then
    mv "$c/$1.part" "$c/$1.kim"
  else
    rm -f "$c/$1.part"; : > "$c/$1.no"
  fi
  LP=; UZ=$UNZIP; rm -f "$T/cover.in"
}
covers_plan() {   # after a list: drop the covers of books that are gone, queue the ones to make
  c=$D/covers; : > "$T/covjobs"
  if [ ! -x ./bin/imgdither ] || [ -z "$UNZIP" ]; then COVLEFT=0; covsignal; return; fi
  mkdir -p "$c"
  [ "$(cat "$c/.v" 2>/dev/null)" = "$CW $CH" ] || { rm -f "$c"/*.kim "$c"/*.no "$c"/*.part; echo "$CW $CH" > "$c/.v"; }   # another size: all again
  ls "$c" | awk -F'\t' -v idx="$D/index" '
    BEGIN { while ((getline l < idx) > 0) { split(l, a, "\t"); k[a[6]] = 1 } }
    { s = $0; sub(/\.[a-z]+$/, "", s); if (!(s in k)) print }' | while IFS= read -r f; do rm -f "$c/$f"; done
  awk -F'\t' 'tolower($5) ~ /\.epub$/ { print $6 "\t" $5 }' "$D/index" | while IFS="$TAB" read -r k f; do
    pv_is "$k" && continue
    if [ -f "$c/$k.kim" ] && [ ! "$f" -nt "$c/$k.kim" ]; then continue; fi
    if [ -f "$c/$k.no" ] && [ ! "$f" -nt "$c/$k.no" ]; then continue; fi
    printf '%s\t%s\n' "$k" "$f"
  done > "$T/covjobs"
  COVLEFT=$(grep -c . "$T/covjobs"); COVMADE=0
  covsignal
}
cover_step() {   # one cover; 1: nothing to do (or the screen is locked)
  [ -s "$T/covjobs" ] || return 1
  [ -e "${PAUSE_FLAG:-vfs/app_card/PALM/asleep}" ] && return 1
  IFS="$TAB" read -r k f < "$T/covjobs"
  tail -n +2 "$T/covjobs" > "$T/covjobs.n"; mv "$T/covjobs.n" "$T/covjobs"
  [ -f "$f" ] && cover_make "$k" "$f"
  COVLEFT=$((COVLEFT - 1)); COVMADE=$((COVMADE + 1))
  if [ "$COVLEFT" -le 0 ] || [ $((COVMADE % 10)) = 0 ]; then
    covsignal
    [ "$COVLEFT" -le 0 ] && log "covers: $COVMADE done"
  fi
  return 0
}

epub() {   # epub BOOK -> the text on stdout, "title<TAB>author" in $T/title; 2: protected, 1: unreadable
  [ -n "$UNZIP" ] || return 3
  if unz "$1" META-INF/encryption.xml | tr '>' '\n' | grep 'Algorithm=' | grep -qv -e 'idpf.org/2008/embedding' -e 'ns.adobe.com/pdf/enc#RC'; then return 2; fi
  opf=$(unz "$1" META-INF/container.xml | lu container) || return 1
  unz "$1" "$opf" | lu opf > "$T/opf" || return 1
  dir=${opf%/*}; [ "$dir" = "$opf" ] && dir= || dir=$dir/
  printf '%s\t%s\n' "$(sed -n 's/^t\t//p' "$T/opf" | head -n 1)" "$(sed -n 's/^a\t//p' "$T/opf" | head -n 1)" > "$T/title"
  # the cover, for the lock screen while this book is open (Lock draws PALM/Reader/cache/cover): 390 x 412, 16 grays
  ch=$(sed -n 's/^c\t//p' "$T/opf" | head -n 1)
  if [ -n "$ch" ] && [ -x ./bin/imgdither ] && [ -z "${NOCOVER:-}" ]; then
    path=$dir$ch
    while :; do case $path in */../*|*/..) path=$(printf %s "$path" | sed 's#[^/]*/\.\./##') ;; *) break ;; esac; done
    unz "$1" "$path" > "$T/cover.in" 2>/dev/null && ./bin/imgdither "$T/cover.in" "$D/cache/cover" 390 412 4 >/dev/null 2>&1
    rm -f "$T/cover.in"
  fi
  nsp=$(grep -c '^s'"$TAB" "$T/opf")
  total=0
  sed -n 's/^s\t//p' "$T/opf" | while IFS= read -r h; do
    path=$dir$h
    while :; do case $path in */../*|*/..) path=$(printf %s "$path" | sed 's#[^/]*/\.\./##') ;; *) break ;; esac; done
    unz "$1" "$path" | lu html "$1" "$path"; printf '\f'
    total=$((total + 1)); [ $((total % 5)) = 0 ] && status "busy converting, part $total of $nsp"
  done
  return 0
}

open() {   # open KEY (not a row: the list may have been reordered since the app read it)
  line=$(awk -F'\t' -v k="$1" '$6 == k { print; exit }' "$D/index" 2>/dev/null)
  f=$(printf %s "$line" | cut -f5); title=$(printf %s "$line" | cut -f2)
  # a book found by Search that the list does not hold (it shows 300): booktext/ knows where it is
  [ -n "$f" ] || { f=$(cut -d'|' -f3- "${BTDIR:-$(dirname "$(readlink -f ./books.sh)")/booktext}/$1.meta" 2>/dev/null); title=${f##*/}; title=${title%.*}; }
  private= NOCOVER=
  if pv_is "$1"; then
    private=$PVST/$1.book; f=$private; NOCOVER=1   # no cover: the lock screen would show it
    title=$(pv_dec "$1.meta" | cut -d'|' -f1)
  fi
  [ -f "$f" ] || { status "error: the book is gone"; return; }
  status "busy opening"
  tick; o0=$TK
  k=$(key "$f"); [ -n "$private" ] && k=$1
  mkdir -p "$T/meta" "$D/pos" "$D/cache"
  bits=$(cat "$D/pictures" 2>/dev/null); case $bits in 0|1|4) ;; *) bits=1 ;; esac
  [ -x ./bin/imgdither ] || bits=0
  export BOOKS_TOOL=./bin/imgdither BOOKS_CACHE="$D/cache" BOOKS_UNZIP="$UNZIP" BOOKS_IMGBITS=$bits
  stamp="$k $(ls -ln "$f" | awk '{ print $5, $6, $7, $8 }') p$bits c4 u$BOOKS_UTF8"
  # The converted book stays: the open book is put away as cache.<key> (the two last books are kept, about 4 MB each) and
  # one that was put away comes back at once; only a book not seen lately is converted.
  cur=$(cat "$D/cache/stamp" 2>/dev/null)
  if [ "$cur" != "$stamp" ]; then
    ck=${cur%% *}
    if [ -n "$ck" ]; then rm -rf "$D/cache.$ck"; mv "$D/cache" "$D/cache.$ck" 2>/dev/null; touch "$D/cache.$ck"; fi
    rm -rf "$D/cache"
    if [ "$(cat "$D/cache.$k/stamp" 2>/dev/null)" = "$stamp" ]; then
      mv "$D/cache.$k" "$D/cache"; log "open: $k from the kept books"
    else
      rm -rf "$D/cache.$k"; mkdir -p "$D/cache"; log "open: converting $k"
    fi
    ls -td "$D"/cache.* 2>/dev/null | tail -n +3 | while IFS= read -r old; do rm -rf "$old"; done
  fi
  if [ "$(cat "$D/cache/stamp" 2>/dev/null)" != "$stamp" ]; then
    if [ -n "$private" ]; then   # decrypted into RAM for the conversion only
      name=$(pv_dec "$k.meta" | cut -d'|' -f3-); f=$T/private.${name##*.}
      pv_dec "$k.book" > "$f" || { rm -f "$f"; status "error: could not decrypt"; return; }
      rm -f "$D/cache/cover"
    fi
    rm -f "$T/title"
    # for the log: the kind and size of the book, never its name (decrypted private books: the copy in RAM)
    ext=$(printf %s "${f##*.}" | tr 'A-Z' 'a-z'); kb=$(( $(wc -c < "$f") / 1024 )); nsp=
    tick; c0=$TK
    case $f in
      *.[eE][pP][uU][bB])
        epub "$f" > "$D/cache/text"; r=$?
        case $r in 2) status "error: this book is copy protected"; return ;; 3) status "error: no unzip on this Kindle"; return ;; 1) status "error: can't read this EPUB"; return ;; esac ;;
      *.[pP][dD][fF])   # the text of the PDF (pdftext.lua: no layout, no pictures), then as a text book
        [ "$(wc -c < "$f")" -le 20000000 ] || { status "error: the file is too big"; return; }
        lua ./pdftext.lua "$f" "$T/title" > "$T/pdftext" 2>>./books.log; r=$?
        case $r in 2) rm -f "$T/pdftext"; status "error: this PDF is protected"; return ;; 3) rm -f "$T/pdftext"; status "error: no text in this PDF (a scan or pictures)"; return ;; 0) ;; *) rm -f "$T/pdftext"; status "error: can't read this PDF"; return ;; esac
        # pdftext.lua made the pictures (cache/i<id>) and left "[[IMG:id w h]]" lines in the text: the Reader's picture line is \3 and the same words
        lu txt < "$T/pdftext" | awk '/^\[\[IMG:/ { s = $0; sub(/^\[\[IMG:/, "", s); sub(/\]\]$/, "", s); printf "\003%s\n", s; next } { print }' > "$D/cache/text"; rm -f "$T/pdftext" ;;
      *)
        [ "$(wc -c < "$f")" -le 4000000 ] || { status "error: the file is too big"; return; }
        case $f in *.[tT][xX][tT]) lu txt < "$f" > "$D/cache/text" ;; *.[mM][dD]) lu md "${f%/*}" < "$f" > "$D/cache/text" ;; *) lu html < "$f" > "$D/cache/text" ;; esac ;;
    esac
    [ -n "$private" ] && rm -f "$f" && f=$private
    [ -s "$D/cache/text" ] || { status "error: no text in this book"; return; }
    tick; c1=$TK
    lu split "$D/cache" < "$D/cache/text" > "$D/cache/parts" || { status "error: could not convert"; return; }
    [ -s "$T/title" ] && cp "$T/title" "$D/pos/$k.title"
    rm -f "$D/cache/text"
    echo "$stamp" > "$D/cache/stamp"
    tick
    log "open: $ext $kb KB converted in $(hs $((TK - c0))) s (text $(hs $((c1 - c0))) s${nsp:+ for $nsp chapters}, pieces $(hs $((TK - c1))) s, $(grep -c '^c' "$D/cache/parts") pieces)"
  fi
  [ -s "$D/pos/$k.title" ] && { t=$(cut -f1 "$D/pos/$k.title"); [ -n "$t" ] && title=$t; }
  progress "$f" "$k"
  len=$(sed -n 's/^l\t//p' "$D/cache/parts")
  start=$MINE
  [ -n "$start" ] || start=$(awk -v p="${PCT:-0}" -v l="${len:-0}" 'BEGIN { printf "%d", p * l }')   # KOReader counts pages: about there
  if [ -n "$MF" ]; then sed -n 's/^m\t//p' "$MF" > "$D/marks"; else : > "$D/marks"; fi
  { printf '%s\t%s\t%s\n' "$k" "$title" "${start:-0}"; cat "$D/cache/parts"; } > "$D/book"
  status "ok open"
  tick; log "open: ready in $(hs $((TK - o0))) s"
}

. ./private.sh
[ "$1" = source ] && return 0 2>/dev/null
mkdir -p "$D"; rm -f "$D/request"
log "start, unzip: ${UNZIP:-none}${NICE:+, covers at low priority}"
rm -f "$T"/private.*
while :; do
  setmode
  if [ -f "$D/request" ]; then
    mv "$D/request" "$D/request.run"
    read -r verb n < "$D/request.run"
    case $verb in
      list) list 2>>./books.log ;;
      find) find_books "$n" 2>>./books.log ;;
      opds) open_feed "$n" 2>>./books.log ;;
      opds-search) search_feed "$n" 2>>./books.log ;;
      opds-get) case $n in ''|*[!0-9]*) ;; *) feed_book "$n" 2>>./books.log ;; esac ;;
      get) case $n in ''|*[!0-9]*) ;; *) get_book "$n" 2>>./books.log ;; esac ;;
      open) case $n in ''|*[!0-9]*) ;; *) open "$n" 2>>./books.log; rm -f "$T"/private.* ;; esac ;;
    esac
    rm -f "$D/request.run"
  elif cover_step 2>>./books.log; then continue   # a cover between requests, then look for a request again
  fi
  pause 1
done
