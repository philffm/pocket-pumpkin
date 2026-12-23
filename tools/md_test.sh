#!/bin/sh
# Markdown in Reader: books.lua md turns a .md file into Reader text (byte 1 heading, byte 5 link line, byte 6 note).
#   sh tools/md_test.sh        (needs luajit or lua5.1; the Kindle's Lua is 5.1)
cd "$(dirname "$0")/.." || exit 1
L=$(command -v luajit || command -v lua5.1) || { echo "no luajit or lua5.1"; exit 1; }
out=$(mktemp); fails=0; TAB=$(printf '\t')
cat > "$out.md" <<'EOF'
# Title

Some **bold** and *italic* text with `code` and a [link](https://x.y).
It goes on here.

## Part one

- [Part two](#part-two)
- plain item
- [ ] open box
- [x] ticked box

> [!TIP]
> A tip that
> runs two lines.

1. first
2. [Part two](#part-two)

| Key | Does |
|-----|------|
| Esc | Back |

A question?

___

Another?

_____


[Part one](#part-one)

## Part two

---
End.

# 2. Part B

<!-- page -->

Want to see it? [Open Clock](app:Clock)

~ Centred

~# Big

#### A

| `Cmd`+`Tab` | Back one |
EOF
$L pumpkinos-kindle/books.lua md < "$out.md" > "$out.txt"
check() { if printf '%s' "$2" | grep -q "$1"; then echo "ok   $3"; else echo "FAIL $3"; fails=$((fails + 1)); fi; }
t=$(cat -v "$out.txt")
check '^^ATitle$' "$t" "heading is byte 1"
check '^^APart one$' "$t" "second heading"
check 'Some bold and italic text with code and a link. It goes on here.$' "$t" "inline marks and joined lines"
check '^^EPart two$' "$t" "list link to a heading is a link line"
check 'M-^U plain item$' "$t" "plain list item has a bullet"
check '^^Popen box$' "$t" "open step is byte 16"
check '^^Qticked box$' "$t" "ticked step is byte 17"
check '^^FTIP: A tip that runs two lines.$' "$t" "callout is byte 6 with its word"
check '^1. first$' "$t" "numbered item"
check '^^H2. Part B$' "$t" "chapter opener is byte 8"
check '^^N$' "$t" "page break is byte 14"
check "^^GWant to see it?${TAB}Open Clock${TAB}Clock\$" "$t" "app button line"
check '^^BCentred$' "$t" "centred line"
check '^^OBig$' "$t" "centred big heading"
check '^^DA$' "$t" "letter bar"
check "^^KCmd + Tab${TAB}Back one\$" "$t" "key row"
[ "$(printf '%s\n' "$t" | grep -c '^^EPart two$')" = 2 ] && echo "ok   a numbered link is a link line too" || { echo "FAIL numbered link line"; fails=$((fails + 1)); }
check '^Key - Does$' "$t" "table row"
check '^Esc - Back$' "$t" "table separator row dropped"
check '^^EPart one$' "$t" "paragraph link line"
check '^^S1$' "$t" "first answer line is number 1"
check '^^S2$' "$t" "second answer line is number 2"
check '^\* \* \*$' "$t" "rule"
rm -f "$out" "$out.md" "$out.txt"
[ $fails = 0 ] && echo "all ok" || { echo "$fails failed"; exit 1; }
