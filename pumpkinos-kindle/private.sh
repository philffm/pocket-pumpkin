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

pv_on() { [ -f "${PVVAULT:-$PH/vault.enc}" ] || [ -f "${PVVAULT:-$PH/vault.enc}.prev" ]; }   # (.prev: vault.sh, a save between its renames)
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

# Turning encryption off (vault.sh vault_off), in two steps: pv_restore LIST decrypts every book back into the inbox and
# writes what it made to LIST ("id<TAB>file", in the RAM disk: it names the books); the encrypted copies stay. Then, when
# the rest of turning off worked, pv_restored LIST deletes those encrypted copies; when it failed, pv_unrestore LIST wipes
# the decrypted books again (the encrypted ones are still there). A pv_restore that fails half way wipes what it made itself.
PVTAB=$(printf '\t')
pv_unrestore() {
  [ -f "$1" ] || return 0
  while IFS=$PVTAB read -r _id _f; do [ -f "$_f" ] && pv_wipe "$_f"; done < "$1"
  : > "$1"
}
pv_restored() {
  [ -f "$1" ] || return 0
  while IFS=$PVTAB read -r _id _f; do case $_id in 7??????????) rm -f "$PVST/$_id.book" "$PVST/$_id.text" "$PVST/$_id.meta";; esac; done < "$1"
}
pv_restore() {   # everything back into the inbox, readable again; 0 only when all of it came back
  _made=${1:-$PVRAM/private.made}; : > "$_made" || return 1
  [ -s "$PVKEY" ] || { ls "$PVST"/*.book >/dev/null 2>&1 && return 1; return 0; }
  mkdir -p "$PVIN" || return 1
  for m in "$PVST"/*.meta; do
    [ -f "$m" ] || continue
    id=${m##*/}; id=${id%.meta}
    name=$(pv_dec "$id.meta" | cut -d'|' -f3-)
    [ -n "$name" ] || { plog "restore: a name could not be decrypted"; pv_unrestore "$_made"; return 1; }
    out=$PVIN/$name; [ -e "$out" ] && out=$PVIN/$id-$name; k=0
    while [ -e "$out" ] || [ -e "$out.part" ]; do k=$((k + 1)); out=$PVIN/$id-$k-$name; done   # never over a file that is there
    if pv_dec "$id.book" > "$out.part" && mv "$out.part" "$out"; then printf '%s\t%s\n' "$id" "$out" >> "$_made"
    else [ -f "$out.part" ] && pv_wipe "$out.part"; plog "restore: a book could not be decrypted"; pv_unrestore "$_made"; return 1; fi
  done
  return 0
}

case $1 in
  restore) cd "$(dirname "$0")" && PVKEY=$2/app_card/PALM/private/key; pv_restore "$3"; exit $? ;;
  unrestore) cd "$(dirname "$0")" && pv_unrestore "$2"; exit $? ;;
  restored) cd "$(dirname "$0")" && pv_restored "$2"; exit $? ;;
esac
true
