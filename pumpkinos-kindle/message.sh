#!/bin/sh
# message.sh: a message.pdf in the Kindle's documents folder (or in PALM/Intro) becomes the last page of the intro.
# run.sh calls it at every start; it does nothing when the file is the same as last time (size and date), and removes the page when
# the file is gone. The text and the pictures come from pdftext.lua and imgdither, like a PDF in Reader; the result is in
# PALM/Intro/message/: text (Windows-1252, one paragraph a line, "\3id w h" for a picture), i<id> (the pictures, KIM1) and stamp.
cd "$(dirname "$0")" 2>/dev/null || exit 0
D=vfs/app_card/PALM/Intro/message
SRC=
for f in /mnt/us/documents/message.pdf vfs/app_card/PALM/Intro/message.pdf; do [ -f "$f" ] && { SRC=$f; break; }; done
if [ -z "$SRC" ]; then rm -f "$D/text" "$D/stamp" "$D"/i*; exit 0; fi
stamp="$(ls -ln "$SRC" | awk '{ print $5, $6, $7, $8 }')"
[ "$(cat "$D/stamp" 2>/dev/null)" = "$stamp" ] && [ -s "$D/text" ] && exit 0
mkdir -p "$D" || exit 0
rm -f "$D/text" "$D/stamp" "$D"/i*
[ "$(wc -c < "$SRC")" -le 20000000 ] || exit 0
export BOOKS_TOOL=./bin/imgdither BOOKS_CACHE="$D" BOOKS_IMGBITS=4
[ -x "$BOOKS_TOOL" ] || BOOKS_IMGBITS=0
lua ./pdftext.lua "$SRC" "$D/title" > "$D/raw" 2>>./books.log || { rm -f "$D/raw" "$D/title"; exit 0; }
lua ./books.lua txt < "$D/raw" 2>>./books.log | awk '/^\[\[IMG:/ { s = $0; sub(/^\[\[IMG:/, "", s); sub(/\]\]$/, "", s); printf "\003%s\n", s; next } { print }' > "$D/text.new"
rm -f "$D/raw" "$D/title"
[ -s "$D/text.new" ] && mv "$D/text.new" "$D/text" && echo "$stamp" > "$D/stamp" || rm -f "$D/text.new"
exit 0
