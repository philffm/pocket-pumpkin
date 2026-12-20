#!/bin/sh
# booktext.sh: full-text search in the books, for the Search app. Started by run.sh.
# While the Kindle is locked or charging it reads one book after another into booktext/ (beside this script, not in the
# encrypted storage: the books themselves are not encrypted either). Only new or changed books are read again.
#   pumpkin/booktext/<key>.text .low .meta .stamp   a book's text, the same in lower case, "title|author|path", size and time
#   PALM/Search/request    the words to look for (written by Search)
#   PALM/Search/books      "?<words>", then "key|title|snippet" a line
#   PALM/Search/indexing   "done|total" while books are being read (Lock shows it)
cd "$(dirname "$0")"
# with encryption on, this runs from the RAM disk through a link: the index goes to the drive, beside the real script
I=${BTDIR:-$(dirname "$(readlink -f "$0")")/booktext}
V=${BTVFS:-vfs/app_card/PALM}
T=${BTTMP:-/tmp/booktext}
set -- source
RDDIR=$T/rd; RDTMP=$T
. ./books.sh   # its way of finding books and of getting the text out of them
PAUSE_LOCKED=   # this helper works while the screen is locked
BOOKS_UTF8=1; export BOOKS_UTF8
unset BOOKS_TOOL
NOCOVER=1
log() { echo "$(date '+%F %T') $*" >> ./booktext.log; }
. ./private.sh
PT=${PVTEXT:-$PVRAM/booktext-private}   # the private books' text while Palm OS runs: in RAM, gone at the end

may() { [ -e "$V/asleep" ] || [ "$(lipc-get-prop com.lab126.powerd isCharging 2>/dev/null)" = 1 ]; }
private_text() {   # decrypted once, into RAM
  pv_on && [ -f "$PVKEY" ] || return 1
  mkdir -p "$PT" && chmod 700 "$PT"
  for id in $(pv_ids); do
    [ -f "$PT/$id.meta" ] && continue
    meta=$(pv_dec "$id.meta") || continue
    pv_dec "$id.text" > "$PT/$id.text" || continue
    lua ./booktext.lua low < "$PT/$id.text" > "$PT/$id.low"
    printf '%s|%s|%s\n' "$(echo "$meta" | cut -d'|' -f1)" "$(echo "$meta" | cut -d'|' -f2)" "$PVST/$id.book" > "$PT/$id.meta"
  done
  ls "$PT" | sed -n 's/\.meta$//p' > "$PT/keys"
  [ -s "$PT/keys" ]
}
unindex() {   # one entry of the plain index, overwritten
  for x in text low meta stamp; do [ -f "$I/$1.$x" ] && pv_wipe "$I/$1.$x"; done
}
forget_gone() {   # books that are no longer where they were: their plain text does not stay on the drive
  [ -d "$I" ] || return 0
  for m in "$I"/*.meta; do
    [ -f "$m" ] || continue
    at=$(cut -d'|' -f3- "$m")
    [ -e "$at" ] && continue
    g=${m##*/}; unindex "${g%.meta}"
  done
}
# the book $1 (name without ending) went into the private folder: KOReader's and the Kindle's notes about it,
# left where it used to be, hold its name and highlights
forget_moved() {
  { roots; echo "$KO/docsettings"; } | while read -r r; do [ -d "$r" ] && find "$r" -type d -name '*.sdr' 2>/dev/null; done > "$T/sdr"
  while IFS= read -r s; do
    b=${s##*/}; [ "${b%.sdr}" = "$1" ] || continue
    here=${s%.sdr}; there=${here#"$KO/docsettings"}
    ls "$here".[eEtThHxX]* "$there".[eEtThHxX]* 2>/dev/null | grep -v '\.sdr' | grep -q . && continue   # a book of that name is still there
    find "$s" -type f 2>/dev/null | while IFS= read -r x; do pv_wipe "$x"; done
    rm -rf "$s"
  done < "$T/sdr"
}
take_one() {   # one FILE of the inbox: encrypt it, check it, then delete the original
  f=$1
  case $f in *.[eE][pP][uU][bB]) ext=epub ;; *.[tT][xX][tT]) ext=txt ;; *.[hH][tT][mM]|*.[hH][tT][mM][lL]) ext=html ;; *) return 0 ;; esac
  size=$(wc -c < "$f")
  [ "$size" -gt 0 ] && [ "$size" -le 30000000 ] || return 0
  cp "$f" "$T/in.$ext" || return 1
  rm -f "$T/title" "$T/text"
  case $ext in
    epub) epub "$T/in.$ext" 2>/dev/null | head -c 4000000 > "$T/text" ;;
    txt) lu txt < "$T/in.$ext" | head -c 4000000 > "$T/text" ;;
    html) lu html < "$T/in.$ext" | head -c 4000000 > "$T/text" ;;
  esac
  [ -s "$T/text" ] || { log "a private book could not be read, left where it is"; rm -f "$T/in.$ext"; return 1; }
  title= who=
  [ -s "$T/title" ] && IFS="$TAB" read -r title who < "$T/title"
  name=${f##*/}
  [ -n "$title" ] || title=$(printf %s "${name%.*}" | tr '_|' '  ')
  while :; do   # "7" and ten random digits (as a string: awk would cut large numbers), never one that is taken
    id=7$(od -An -N4 -tu4 /dev/urandom | tr -d ' ' | sed 's/^/0000000000/; s/.*\(..........\)$/\1/')
    [ -e "$PVST/$id.book" ] || break
  done
  printf '%s|%s|%s\n' "$(printf %s "$title" | tr '|' ' ')" "$(printf %s "$who" | tr '|' ' ')" "$name" > "$T/meta.txt"
  mkdir -p "$PVST"
  if pv_put "$T/in.$ext" "$PVST/$id.book" && pv_put "$T/text" "$PVST/$id.text" && pv_put "$T/meta.txt" "$PVST/$id.meta" &&
     cmp -s "$T/in.$ext" "$f"; then
    sync
    rm -rf "${f%.*}.sdr"
    forget_moved "${name%.*}"
    pv_wipe "$f"
    log "private book $id stored"
  else
    rm -f "$PVST/$id.book" "$PVST/$id.text" "$PVST/$id.meta"
    log "a private book could not be encrypted, left where it is"
  fi
  rm -f "$T/in.$ext" "$T/text" "$T/meta.txt" "$T/title"
}
take_private() {
  pv_on || return 0
  [ -d "$PVIN" ] || mkdir -p "$PVIN" 2>/dev/null || return 0   # the inbox is there to copy into over USB
  [ -n "$(find "$PVIN" -maxdepth 1 -type f 2>/dev/null | head -n 1)" ] || return 0
  pv_ready || return 0
  find "$PVIN" -maxdepth 1 -type f 2>/dev/null > "$T/inbox"
  while IFS= read -r f; do take_one "$f"; done < "$T/inbox"
  keys
}
answer() {
  [ -f "$V/Search/request" ] || return 0
  mv "$V/Search/request" "$T/q"
  u=0; [ -f "$V/Reader/utf8" ] && u=1
  { printf '?%s\n' "$(head -n 1 "$T/q")"
    { private_text && lua ./booktext.lua find "$PT" "$T/q" $u
      [ -s "$I/keys" ] && lua ./booktext.lua find "$I" "$T/q" $u; } 2>>./booktext.log | head -n 8; } > "$T/found"
  mkdir -p "$V/Search"; cp "$T/found" "$V/Search/books"
}
keys() { ls "$I" | sed -n 's/\.stamp$//p' > "$I/keys.new" && mv "$I/keys.new" "$I/keys"; }
one() {   # one BOOK KEY STAMP
  rm -f "$T/title" "$T/text"; : > "$T/text"
  case $1 in
    *.[eE][pP][uU][bB]) epub "$1" 2>/dev/null | head -c 4000000 > "$T/text" ;;   # no more than that of one book: RAM is small
    *) if [ "$(wc -c < "$1")" -le 4000000 ]; then
         case $1 in *.[tT][xX][tT]) lu txt < "$1" > "$T/text" ;; *) lu html < "$1" > "$T/text" ;; esac
       fi ;;
  esac
  title= who=
  [ -s "$T/title" ] && IFS="$TAB" read -r title who < "$T/title"
  [ -n "$title" ] || { name=${1##*/}; title=$(printf %s "${name%.*}" | tr '_|' '  '); }
  lua ./booktext.lua low < "$T/text" > "$I/$2.low.new" && mv "$I/$2.low.new" "$I/$2.low" &&
    cp "$T/text" "$I/$2.text" && printf '%s|%s|%s\n' "$(printf %s "$title" | tr '|' ' ')" "$(printf %s "$who" | tr '|' ' ')" "$1" > "$I/$2.meta" &&
    echo "$3" > "$I/$2.stamp"   # last: without it the book is read again
}
pass() {   # everything not read yet, for as long as we may; 0: nothing is left
  # (bk, btotal: k is the main loop's count, and epub() of books.sh sets total)
  # EPUB first, then text files, then web pages
  books 2>/dev/null | byType > "$T/books"
  btotal=$(grep -c . "$T/books"); done_=0 n=0
  while IFS= read -r f; do
    bk=$(key "$f"); st=$(ls -ln "$f" 2>/dev/null | awk '{ print $5, $6, $7, $8 }')
    done_=$((done_ + 1))
    [ "$(cat "$I/$bk.stamp" 2>/dev/null)" = "$st" ] && continue
    may || { rm -f "$V/Search/indexing"; [ $n -gt 0 ] && log "stopped at $done_ of $btotal, $n read"; return 1; }
    mkdir -p "$V/Search"; echo "$done_|$btotal" > "$V/Search/indexing"
    one "$f" "$bk" "$st" 2>>./booktext.log; n=$((n + 1))
    [ $((n % 10)) = 1 ] && keys
  done < "$T/books"
  keys; rm -f "$V/Search/indexing"
  [ $n -gt 0 ] && log "done: $btotal books, $n read"
  return 0
}

[ "$BTTEST" = source ] && return 0 2>/dev/null
mkdir -p "$I" "$T/rd/cache"
rm -f "$V/Search/request" "$V/Search/indexing"
keys
# questions are answered beside the reading, so that a big book never holds up a search
( while :; do answer; pause 1; done ) &
ANSWER=$!
trap 'kill $ANSWER 2>/dev/null' EXIT
trap 'exit 0' TERM INT HUP
k=0 full=
while :; do
  if [ $((k % 10)) = 0 ]; then
    take_private 2>>./booktext.log
    forget_gone 2>>./booktext.log
    if may; then
      # after a full pass, look again for new books only after the next lock, or an hour on the charger
      if [ -z "$full" ] || [ $k -ge 3600 ]; then full=; k=0; pass && full=1; fi
    else full=
    fi
  fi
  k=$((k + 1))
  pause 1
done
