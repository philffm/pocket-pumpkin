# private.sh: private books. Sourced by books.sh and booktext.sh; "sh private.sh restore VFS" is run by vault.sh.
# Put EPUB, TXT or HTML files into /mnt/us/private-books (over USB). With encryption on, each one is encrypted into
# pumpkin/private/ and the original is overwritten and deleted. The key for the books is random and lives in the
# encrypted Palm storage (PALM/private/key), so changing the passphrase does not touch the books.
#   pumpkin/private/<id>.book  .text  .meta   the book, its text and "title|author|file name", each encrypted
PH=$(dirname "$(readlink -f ./books.sh)")
PVIN=${PVIN:-/mnt/us/private-books}
PVST=${PVST:-$PH/private}
PVRAM=${PVRAM:-/tmp/palmvault}
PVKEY=${PVKEY:-vfs/app_card/PALM/private/key}
VB=${VB:-$PH/bin/vault}
plog() { echo "$(date '+%F %T') $*" >> ./private.log; }   # numbers only, never a title or a file name

pv_on() { [ -f "${PVVAULT:-$PH/vault.enc}" ]; }
pv_is() { case $1 in 7??????????) [ -f "$PVST/$1.book" ] ;; *) return 1 ;; esac; }
pv_dec() { "$VB" dec "$PVKEY" "$PVST/$1" 2>>./private.log; }   # pv_dec <id>.book|text|meta
pv_ids() { [ -f "$PVKEY" ] && ls "$PVST" 2>/dev/null | sed -n 's/\.meta$//p'; }

# 0: the key exists and the encrypted storage was saved with it. Only then may an original be deleted.
pv_ready() {
  if [ ! -s "$PVKEY" ]; then
    ls "$PVST"/*.book >/dev/null 2>&1 && { plog "the key is missing although books are stored: nothing is done"; return 1; }
    mkdir -p "${PVKEY%/*}"
    head -c 48 /dev/urandom | od -An -tx1 | tr -d ' \n' | "$VB" new "$PVKEY" 2>>./private.log || return 1
    plog "made the key for private books"
  fi
  [ -n "${PVNOWAIT:-}" ] && return 0
  [ -f "$PVRAM/sealed" ] || return 1
  made=$(date -r "$PVKEY" +%s) saved=$(date -r "$PVRAM/sealed" +%s)
  [ $((saved - made)) -ge 120 ] && return 0
  [ $(($(date +%s) - made)) -ge 130 ] && touch "${PVKEY%/*}/save-again"   # makes the saver write it once more
  return 1
}

# encrypt stdin-file $1 to $2 and check that it comes back the same
pv_put() {
  "$VB" seal "$PVKEY" "$2" < "$1" 2>>./private.log || return 1
  "$VB" dec "$PVKEY" "$2" 2>>./private.log | cmp -s - "$1"
}
pv_wipe() {   # overwrite, then delete (best effort on flash memory)
  s=$(wc -c < "$1"); dd if=/dev/zero of="$1" bs=4096 count=$(( (s + 4095) / 4096 )) conv=notrunc 2>/dev/null; rm -f "$1"
}

pv_restore() {   # everything back into the inbox, readable again; 0 only when all of it came back
  [ -s "$PVKEY" ] || { ls "$PVST"/*.book >/dev/null 2>&1 && return 1; return 0; }
  mkdir -p "$PVIN" || return 1
  for m in "$PVST"/*.meta; do
    [ -f "$m" ] || continue
    id=${m##*/}; id=${id%.meta}
    name=$(pv_dec "$id.meta" | cut -d'|' -f3-)
    [ -n "$name" ] || return 1
    out=$PVIN/$name; [ -e "$out" ] && out=$PVIN/$id-$name
    pv_dec "$id.book" > "$out.part" && mv "$out.part" "$out" || { rm -f "$out.part"; return 1; }
    rm -f "$PVST/$id.book" "$PVST/$id.text" "$PVST/$id.meta"
  done
  return 0
}

[ "$1" = restore ] && { cd "$(dirname "$0")" && PVKEY=$2/app_card/PALM/private/key; pv_restore; exit $?; }
true
