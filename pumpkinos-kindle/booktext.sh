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
log() { echo "$(date '+%F %T') $*" >> ./booktext.log; }

may() { [ -e "$V/asleep" ] || [ "$(lipc-get-prop com.lab126.powerd isCharging 2>/dev/null)" = 1 ]; }
answer() {
  [ -f "$V/Search/request" ] || return 0
  mv "$V/Search/request" "$T/q"
  u=0; [ -f "$V/Reader/utf8" ] && u=1
  { printf '?%s\n' "$(head -n 1 "$T/q")"; [ -s "$I/keys" ] && lua ./booktext.lua find "$I" "$T/q" $u 2>>./booktext.log; } > "$T/found"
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
    if may; then
      # after a full pass, look again for new books only after the next lock, or an hour on the charger
      if [ -z "$full" ] || [ $k -ge 3600 ]; then full=; k=0; pass && full=1; fi
    else full=
    fi
  fi
  k=$((k + 1))
  pause 1
done
