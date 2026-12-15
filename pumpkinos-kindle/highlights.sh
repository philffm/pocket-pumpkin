#!/bin/sh
# Highlights app: what you marked in books on this Kindle (documents/My Clippings.txt) and the words you looked
# up (system/vocabulary/vocab.db), turned into small files the app can read. Both are only read.
#   PALM/Highlights/request   written by the app when it opens
#   PALM/Highlights/books     n|highlights|title|author          newest first
#   PALM/Highlights/b<n>      place|text                         in the book's order of marking
#   PALM/Highlights/words     word|book|sentence                 newest first
#   PALM/Highlights/status    "ok <books> <words> <time>", written last: the app reloads when it changes
PAUSE_LOCKED=1   # nobody asks this helper anything while the screen is locked
[ -r ./pause.sh ] && . ./pause.sh || pause() { sleep "$1"; }   # a wait that starts no program (see pause.sh)
CLIPS=${CLIPS:-"/mnt/us/documents/My Clippings.txt"}
VOCAB=${VOCAB:-/mnt/us/system/vocabulary/vocab.db}
D=${HLDIR:-vfs/app_card/PALM/Highlights}
TMP=${HLTMP:-/tmp/highlights}
LOG=${HLLOG:-/tmp/highlights.log}

latin() {  # UTF-8 -> Windows-1252 for the letters Palm fonts have
  LC_ALL=C awk 'BEGIN { split("8364 8218 402 8222 8230 8224 8225 710 8240 352 8249 338 381 8216 8217 8220 8221 8226 8211 8212 732 8482 353 8250 339 382 376", u, " ")
      split("128 130 131 132 133 134 135 136 137 138 139 140 142 145 146 147 148 149 150 151 152 153 154 155 156 158 159", c, " ")
      for (i in u) cp[u[i] + 0] = c[i] + 0
      for (i = 0; i < 256; i++) ord[sprintf("%c", i)] = i }
    { o = ""; n = length($0)
      for (i = 1; i <= n; i++) { b = ord[substr($0, i, 1)]
        if (b < 128) { o = o substr($0, i, 1); continue }
        if (b >= 224 && i + 2 <= n) { v = (b - 224) * 4096 + (ord[substr($0, i + 1, 1)] - 128) * 64 + ord[substr($0, i + 2, 1)] - 128; i += 2 }
        else if (b >= 192 && i + 1 <= n) { v = (b - 192) * 64 + ord[substr($0, i + 1, 1)] - 128; i += 1 }
        else v = 63
        if (v >= 160 && v < 256) o = o sprintf("%c", v); else if (v in cp) o = o sprintf("%c", cp[v]); else if (v != 65279) o = o "?" }
      print o }'
}

# Entries are: title (author) / "- <what, place> | <date>" / empty / text / ==========. The middle line is in
# the Kindle's language, so only its shape is used: the numbers before the date are the place. Marking the same
# passage again appends a new entry; the newer one replaces the older.
clips() {
  [ -r "$CLIPS" ] || return 0
  latin < "$CLIPS" | LC_ALL=C awk -v out="$TMP" '
    { sub(/\r$/, "") }
    /^==========/ {
      if (title != "" && text != "") add()
      title = ""; meta = ""; text = ""; row = 0; next }
    { row++
      if (row == 1) title = $0
      else if (row == 2) meta = $0
      else if ($0 != "") { gsub(/\|/, "/"); text = text == "" ? $0 : text " " $0 } }
    function add(   b, n, p, place, a, z, i, k, at) {
      if (!(title in id)) { id[title] = ++nb; name[nb] = title }
      b = id[title]; last[b] = ++seq
      n = split(meta, p, "|")
      place = n > 1 ? p[n - 1] : meta
      a = z = ""
      if (match(place, /[0-9]+(-[0-9]+)?[^0-9]*$/)) { place = substr(place, RSTART); sub(/[^0-9]+$/, "", place)
        a = place; z = ""; k = index(place, "-"); if (k) { a = substr(place, 1, k - 1); z = substr(place, k + 1) } }
      else place = ""
      # a range replaces the range that starts or ends where it does; a single place (a note) its own
      at = 0
      if (z != "") { if ((b, "a", a) in starts) at = starts[b, "a", a]; else if ((b, "z", z) in ends) at = ends[b, "z", z] }
      else if (a != "" && (b, a) in one) at = one[b, a]
      if (!at) { at = ++cnt[b] }
      if (z != "") { starts[b, "a", a] = at; ends[b, "z", z] = at } else if (a != "") one[b, a] = at
      if (length(text) > 1500) text = substr(text, 1, 1500) "..."
      line[b, at] = place "|" text }
    END {
      for (b = 1; b <= nb; b++) {
        t = name[b]; who = ""
        if (match(t, / \([^()]*(\([^()]*\))?[^()]*\)$/)) { who = substr(t, RSTART + 2, RLENGTH - 3); t = substr(t, 1, RSTART - 1) }
        gsub(/\|/, "/", t); gsub(/\|/, "/", who)
        f = out "/b" b
        for (i = 1; i <= cnt[b]; i++) print line[b, i] > f
        close(f)
        printf "%d|%d|%d|%s|%s\n", last[b], b, cnt[b], t, who > (out "/books.raw")
      } }'
  [ -f "$TMP/books.raw" ] && sort -t'|' -k1,1nr "$TMP/books.raw" | cut -d'|' -f2- > "$TMP/books"
}

words() {
  [ -r "$VOCAB" ] && command -v sqlite3 >/dev/null 2>&1 || return 0
  cp "$VOCAB" "$TMP/vocab.db" || return 0     # a copy: the Kindle's own file is never opened or locked
  q="replace(replace(replace(coalesce(%s,''), char(10), ' '), char(13), ' '), '|', '/')"
  sqlite3 -separator '|' "$TMP/vocab.db" "select $(printf "$q" w.word), $(printf "$q" b.title), $(printf "$q" l.usage)
      from LOOKUPS l join WORDS w on w.id = l.word_key left join BOOK_INFO b on b.id = l.book_key
      order by l.timestamp desc limit 3000;" 2>>"$LOG" | latin > "$TMP/words"
  rm -f "$TMP/vocab.db"
}

convert() {
  rm -rf "$TMP"; mkdir -p "$TMP" "$D" || return
  : > "$TMP/books"; : > "$TMP/words"
  clips; words
  rm -f "$D"/b[0-9]* "$D/books" "$D/words" "$D/status"
  for f in "$TMP"/b[0-9]* "$TMP/books" "$TMP/words"; do [ -f "$f" ] && cp "$f" "$D/"; done
  echo "ok $(grep -c . "$D/books") $(grep -c . "$D/words") $(date +%s)" > "$D/status"
  stamp > "$D/.stamp"
  rm -rf "$TMP"
}

stamp() { ls -ln "$CLIPS" "$VOCAB" 2>/dev/null | awk '{ print $5, $6, $7, $8 }'; }   # changes when either file does

if [ "$1" = once ]; then convert 2>>"$LOG"; exit; fi
renice -n 19 $$ >/dev/null 2>&1   # a large clippings file must not get in the way of music
while :; do
  if [ -f "$D/request" ]; then
    # converted again only when one of the Kindle's two files has changed, also after a restart
    if [ "$(stamp)" != "$(cat "$D/.stamp" 2>/dev/null)" ] || [ ! -f "$D/status" ]; then
      rm -f "$D/status" "$D/request"   # in this order: the app takes "request gone, status there" as done
      convert 2>>"$LOG"
    else rm -f "$D/request"; fi
  fi
  pause 2
done
