#!/bin/sh
# pdftext_test.sh: pdftext.lua (the PDF text for Reader) on PDFs made here: plain text, an object-stream copy, no text, garbage.
# Needs luajit or lua, cupsfilter (macOS) and optionally qpdf. Run from the repository root.
L=$(command -v luajit || command -v lua) || { echo "skip: no lua"; exit 0; }
command -v cupsfilter >/dev/null || { echo "skip: no cupsfilter"; exit 0; }
W=$(mktemp -d); trap 'rm -rf "$W"' EXIT
fail=0; chk() { if [ "$2" = "$3" ]; then echo "ok   $1"; else echo "FAIL $1: got [$2] want [$3]"; fail=1; fi; }
printf 'Pocket Pumpkin liest PDF.\nUmlaute: \303\244 \303\266 \303\274 \303\237 und ein Preis von 12,50 \342\202\254.\n' > "$W/a.txt"
cupsfilter -m application/pdf "$W/a.txt" > "$W/a.pdf" 2>/dev/null
out=$($L pumpkinos-kindle/pdftext.lua "$W/a.pdf" "$W/title"); chk "text and umlauts" "$out" "Pocket Pumpkin liest PDF. Umlaute: ä ö ü ß und ein Preis von 12,50 €."
if command -v qpdf >/dev/null; then qpdf --object-streams=generate "$W/a.pdf" "$W/b.pdf"; out=$($L pumpkinos-kindle/pdftext.lua "$W/b.pdf"); chk "object streams" "$out" "Pocket Pumpkin liest PDF. Umlaute: ä ö ü ß und ein Preis von 12,50 €."; fi
printf '%%PDF-1.4\n1 0 obj << /Type /Catalog /Pages 2 0 R >> endobj\n2 0 obj << /Type /Pages /Kids [3 0 R] /Count 1 >> endobj\n3 0 obj << /Type /Page /Parent 2 0 R >> endobj\n%%%%EOF\n' > "$W/n.pdf"
$L pumpkinos-kindle/pdftext.lua "$W/n.pdf" >/dev/null 2>&1; chk "no text: exit 3" "$?" 3
printf '%%PDF-1.4\n%%padding padding padding padding padding padding padding padding padding padding padding padding\n1 0 obj << /Type /Catalog >> endobj\ntrailer << /Encrypt 5 0 R >>\n' > "$W/e.pdf"
$L pumpkinos-kindle/pdftext.lua "$W/e.pdf" >/dev/null 2>&1; chk "encrypted: exit 2" "$?" 2
head -c 300 /dev/urandom > "$W/g.pdf"; $L pumpkinos-kindle/pdftext.lua "$W/g.pdf" >/dev/null 2>&1; chk "garbage: exit 1" "$?" 1
exit $fail
