# Code the apps share

Headers in apps/ that several apps include.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## apps/AtlasQuiz/atlas.h

`apps/AtlasQuiz/atlas.h`

```text
AtlasQuiz: capitals of the countries in ../Travel/countries.h, in the same order. "" = not sure or no single capital: no capital question.
Written from common knowledge; South Africa has three capitals, so it is left empty.
```

## apps/Body/cards.h

`apps/Body/cards.h`

```text
What Body says. Reworded; facts checked 13 Dec 2026 against the pages listed in docs/BODY.md.
Change a number or a warning sign only with a page to show for it, and update the date.
```

## apps/Calc/calcmath.h

`apps/Calc/calcmath.h`

```text
calcmath.h: the arithmetic of Calc, in plain C without libm or libc (Palm OS apps have neither): number text, an expression
evaluator with the scientific functions, unit tables, dates and the programmer's bases. Tested on the Mac: tools/calc_test.sh.
```

## apps/Cards/cards_decks.h

`apps/Cards/cards_decks.h`

```text
cards_decks.h: the starter decks, written to PALM/Cards when the folder has no deck yet.
Windows-1252: an accented letter is a \x escape followed by "" so the next letter is not read as a hex digit.
```

## apps/Cards/cards_logic.h

`apps/Cards/cards_logic.h`

```text
cards_logic.h: the pure part of Cards (deck parsing, Leitner scheduling, queue). No Palm calls, no libc:
the app includes it, and cards_test.c tests it on the Mac.
```

## apps/Chat/meshsvc.h

`apps/Chat/meshsvc.h`

```text
meshsvc.h: the radio mesh (Meshtastic, MeshCore) as one of Chat's services. The files are the ones of PALM/Mesh that
meshd writes (tools/mesh/meshd.c): status, channels, nodes, msgs; "send KEY TEXT" goes to request; "active" keeps
meshd running while Chat is open. seen (read up to) and marks (your names, hidden nodes) are shared with the Mesh app.
Included by chat.c after its readAll, fields and copy.
```

## apps/Clock/worldmap.h

`apps/Clock/worldmap.h`

```text
worldmap.h: the coastlines of the world (mapWorld of Departures/map.h, Natural Earth, public domain). Do not edit.
```

## apps/Create/mkprc.py

`apps/Create/mkprc.py`

```text
mkprc.py Name Crtr app.lua out.prc [icon] : pack a described app with the Create kit into a Palm database.
```

## apps/Deck/deckdb.h

`apps/Deck/deckdb.h`

```text
NCDeckDB: the Nextcloud Deck boards on the Kindle, shared by the Nextcloud app (which rebuilds it from the
server on every sync) and the Deck app (which shows it and records changes as API calls in
/PALM/Nextcloud/out/deck_*.api for the next sync).

One record per board, stack or card, in the server's order: a board, its stacks, each followed by its cards.
Record = DeckHdr, then the title and the description, each 0-terminated.
```

## apps/Departures/gen_map.py

`apps/Departures/gen_map.py`

```text
Makes map.h, the outlines the Departures map draws: coastlines of the world, and coastlines and borders
of Europe in more detail. Source: Natural Earth (public domain), github.com/nvkelso/natural-earth-vector/geojson:
ne_110m_land, ne_50m_land, ne_50m_admin_0_boundary_lines_land.
usage: gen_map.py <folder with the three .geojson files> > map.h
```

## apps/Departures/map.h

`apps/Departures/map.h`

```text
map.h: made by gen_map.py from Natural Earth (public domain). Do not edit.
```

## apps/Departures/net.h

`apps/Departures/net.h`

```text
net.h: the line network around a place, drawn from the stations and stretches that departures.sh puts into
PALM/Departures/net_<place> (see departures.lua, mode "net"). Positions come spread already; here they are only scaled.
```

## apps/Dict/dictfold.h

`apps/Dict/dictfold.h`

```text
dictfold.h: the one collation key of the Dict packs, shared by the app (apps/Dict/dict.c) and the builder
(tools/dictbuild/dictbuild.c), so a typed word and a stored headword always fold the same way.
The key: lowercase ASCII letters and digits, single spaces between words, nothing else. Accents go (é -> e, ä -> a,
ß -> ss, æ -> ae), apostrophes, hyphens and other signs are dropped without a space ("vis-à-vis" -> "visavis",
"Bob's" -> "bobs"), as dictd does it for its own index. Input is UTF-8 where the bytes are valid UTF-8, else
Windows-1252 byte for byte (what the Palm keyboard types), so both work. No library calls.
```

## apps/Elements/elements.h

`apps/Elements/elements.h`

```text
Elements data: the 118 elements. Masses are standard atomic weights rounded to 2 decimals; [N] = mass number of the longest-lived isotope.
cat: 0 alkali, 1 alkaline earth, 2 transition, 3 post-transition, 4 metalloid, 5 nonmetal, 6 halogen, 7 noble gas, 8 lanthanide, 9 actinide. state: 0 solid, 1 liquid, 2 gas, 3 unknown.
```

## apps/Family/famsync.h

`apps/Family/famsync.h`

```text
Family sync: the merge of the op logs of the family's Kindles. No Palm calls in here, so it can be tested on a computer.
A log line: "<seconds> <op> <hash8> <payload>"; op a = the entry exists (payload who|kind|list|day|mins|pad|text),
d = it is gone, c = ticked (payload 0 or 1). The hash is the identity of an entry (its content). The newest line of a
hash wins, separately for "exists" and "ticked". Every Kindle appends to its own log (ops-<id>.log); the others' logs
are read as one text (remote.txt). Clocks of the Kindles should be right (they are set from the network).
```

## apps/Games/pixelart.h

`apps/Games/pixelart.h`

```text
NoBoredGames' pixel art for the Palm app. Generated by tools/pixels.py of the games repository. Do not edit.
```

## apps/Games/qrcodegen.h

`apps/Games/qrcodegen.h`

```text
QR Code generator library (C)

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:
- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```

## apps/Graffiti/glyphs.h

`apps/Graffiti/glyphs.h`

```text
Strokes for the Graffiti teacher: one polyline per character on a 0..100 grid, y down.
Each is checked against PumpkinOS's own recognizer (grail.c) by test_grail.c.
```

## apps/Home/iconsets.h

`apps/Home/iconsets.h`

```text
iconsets.h: the icon styles of Home (made by tools/iconset/pack.py from the design page, do not edit).
44 x 44 pixels, 2 bits each: 0 background, 1 light gray, 2 dark gray, 3 black. Styles: Line, Tile, Two-tone.
```

## apps/Home/launchers.h

`apps/Home/launchers.h`

```text
The other start screens of Home (System > Settings > Home screen; PALM/launcher holds one word):
  daily  a sheet like a newspaper: date, weather, next events and To Dos, the book, apps by purpose; "All apps"
         is a register from A to Z
  write  one line: write the start of an app's name; below it the apps opened last
  town   the Kiez, a little town: every house holds a group of apps; apps can move (PALM/town: "CREA" + a letter
         per app that was moved) and new ones arrive with a removal van (PALM/town_seen: the apps that live here)
Anything else is the classic grid. All draw in double-density coordinates, below the title bar and above the
status line; game.c keeps title, battery, network, update card and status line for all of them.
Included by game.c after its app list; uses kui.h, wxquote.h and agenda.h.
```

## apps/Home/shapeicon.h

`apps/Home/shapeicon.h`

```text
shapeicon.h: an icon drawn as a few shapes on a 48 x 48 canvas, rendered in Home's icon styles. Created and
community apps carry such a drawing (resource tISH), written by an AI in the app's "--|" lines. The commands:
  line x1 y1 x2 y2 | poly x y x y ... (open) | shape x y x y ... (closed) | circle cx cy r | rect x y w h r
  curve x1 y1 cx cy x2 y2 (quadratic)        "fill " before one: solid; "tint ": gray, shown by Two-tone only
The text comes from outside: unknown lines are skipped, and lines, points and numbers are all capped.
Plain C, no Palm calls. The result is 44 x 44, 2 bits a pixel (0 white ... 3 black), as in iconsets.h.
```

## apps/Intro/intro_data.h

`apps/Intro/intro_data.h`

```text
generated by video/introD/pack.py from the design canvas (story D): 1-bit, rows MSB first, LZSS
```

## apps/Intro/tools/pack.py

`apps/Intro/tools/pack.py`

```text
Packs the rendered story frames (render.py) into intro_data.h for the Intro app: 1-bit, LZSS.
```

## apps/Intro/tools/render.py

`apps/Intro/tools/render.py`

```text
Renders story D of the design canvas for the Kindle Intro app: 402x450 (the app area with Graffiti hidden,
double density), Press Start 2P snapped to 8 px, then 1-bit with Atkinson dithering for the grays.
Usage: python3 render.py <design-canvas project folder with IntroD1..9.dc.html>; then pack.py writes ../intro_data.h
```

## apps/Intro/tools/stills.py

`apps/Intro/tools/stills.py`

Cuts the still pictures of the intro from a video.

## apps/Intro/tools/style.py

`apps/Intro/tools/style.py`

```text
Atkinson dithering to 1 bit (1 = white), as the Mac did it
```

## apps/Listen/mpdview.h

`apps/Listen/mpdview.h`

Listen: the Speakers view, a remote for MPD.

## apps/Listen/visuals.h

`apps/Listen/visuals.h`

```text
The "now playing" pictures (design "Visual 1, 4, 5"): a jukebox's title strips, a record with its tone arm,
and a linocut night whose hills and trees come from the artist's name. Drawn by the app itself, in integers
(the app is linked without libm). Moving parts repaint only their own patch: e-ink.
Included by listen.c after its files and state (it came from the old app Music).
```

## apps/Mahjong/gen_tiles.py

`apps/Mahjong/gen_tiles.py`

```text
gen_tiles.py: the 34 tile faces + flowers + back as 1-bit pictures at two sizes, for tiles.h
Characters and honours are drawn with Noto Sans CJK (SIL OFL 1.1).
```

## apps/Mahjong/tiles.h

`apps/Mahjong/tiles.h`

```text
tiles.h: tile faces from gen_tiles.py (1 bit, rows of bytes, MSB left). Noto Sans CJK: SIL OFL 1.1.
```

## apps/Mainhattan/art.h

`apps/Mainhattan/art.h`

```text
generated by tools/mainhattan_art/gen_art.py: 1-bit pictures as runs (w, h, then per row: count, x, length ...)
```

## apps/Mastodon/qrcodegen.h

`apps/Mastodon/qrcodegen.h`

```text
QR Code generator library (C)

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:
- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```

## apps/MentalMath/mathcore.h

`apps/MentalMath/mathcore.h`

```text
mathcore.h: the pure parts of Mental Math (no Palm calls): task generation, level rule, streak, history, state text.
Tested on a desktop with cc (mathtest.c).
```

## apps/NCSync/debug.h

`apps/NCSync/debug.h`

Debug macros for the sync app.

## apps/NCSync/deckdb.h

`apps/NCSync/deckdb.h`

```text
NCDeckDB: the Nextcloud Deck boards on the Kindle, shared by the Nextcloud app (which rebuilds it from the
server on every sync) and the Deck app (which shows it and records changes as API calls in
/PALM/Nextcloud/out/deck_*.api for the next sync).

One record per board, stack or card, in the server's order: a board, its stacks, each followed by its cards.
Record = DeckHdr, then the title and the description, each 0-terminated.
```

## apps/NCSync/qrcodegen.h

`apps/NCSync/qrcodegen.h`

```text
QR Code generator library (C)

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:
- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```

## apps/Nonogram/gen_pack.py

`apps/Nonogram/gen_pack.py`

```text
gen_pack.py: a year of 10 x 10 nonograms for the Nonogram app, as pack.h. Each picture is mirror-symmetric
(it reads as a figure rather than noise), has at most 4 clues per line, and is solvable by line logic alone:
no guessing, one answer. Picture n is the one for day n of the year.
```

## apps/Nonogram/pack.h

`apps/Nonogram/pack.h`

```text
generated by gen_pack.py: 366 pictures, 10 x 10, 13 bytes each (100 bits, row by row)
```

## apps/Offgrid/library.h

`apps/Offgrid/library.h`

```text
library.h: the Library view of Offgrid, included by offgrid.c. The articles are the Wiki app's: what you read there and
the survival pack, kept by wiki.sh (pumpkinos-kindle) in PALM/Wiki: list ("n<TAB>site<TAB>lang<TAB>title" a line, newest
first), art/<n>.txt and .meta, pack ("n<TAB>lang<TAB>title asked for": the articles of the pack). Nothing is copied:
Library lists them and the Wiki app shows one (PALM/Wiki/open "art<TAB>n", then the app is started). With encryption on
most texts are not in RAM (encrypted on the drive): their size is in sizes ("n<TAB>bytes of the text").
Get survival pack: "pack<TAB>survival<TAB>en|de|both" or "pack<TAB>stop" appended to PALM/Wiki/request; wiki.sh says how far
it is in packstatus (busy pack N/M, done pack M NEW HAD FAILED, stopped pack N/M NEW HAD FAILED, error: why), the
titles that did not come in packfail ("lang<TAB>title<TAB>why") and how many titles each list has in packinfo.
A place's panel on the map shows the kept article that goes with its kind (lbFor).
Texts: the Wikipedia authors, CC BY-SA 4.0.
```

## apps/Offgrid/map.h

`apps/Offgrid/map.h`

```text
map.h: the Map view of Offgrid, included by offgrid.c (it uses its globals: the fix, the points, the target).
The pack, its tiles and their drawing are in ../map.h, which Mesh uses too; here is what is Offgrid's own:
the view kept in PALM/Offgrid/map, you and your points on the map, the places (symbols, list, legend), the regions,
a tap on a place.
```

## apps/Offgrid/track.h

`apps/Offgrid/track.h`

```text
track.h: recording a track, the app's side (included by offgrid.c after map.h). The recording itself is offgrid.sh's
(pumpkinos-kindle), so it goes on with Offgrid closed and the screen off. The app writes PALM/Offgrid/record
"START MODE STATE" (MODE normal or light, STATE rec, pause or stop), shows what PALM/Offgrid/track.csv holds, draws it on the
map, lists the kept tracks (PALM/Offgrid/tracks/START.csv, the last ten, kept there by the helper on Stop), exports GPX 1.1
(PALM/Offgrid/track-YYYY-MM-DD-HHMM.gpx, by the start in local time) and shows what recording costs from PALM/Offgrid/recpower.
track.csv: "start,START", then "unix,lat,lon,alt" (alt may be empty) and "seg,unix" before a new piece. A line that does not
read as one of these (one cut by a power cut) is skipped. The app never writes track.csv; it only copies it when the helper
does not run.
```

## apps/Travel/countries.h

`apps/Travel/countries.h`

```text
Travel's facts, written by hand from common knowledge and NOT checked against a source: check before relying on them.
```

## apps/Travel/phrases.h

`apps/Travel/phrases.h`

```text
generated by tools/gen_phrases.py from Noto Sans CJK Bold (SIL OFL): do not edit here
```

## apps/Travel/tools/gen_phrases.py

`apps/Travel/tools/gen_phrases.py`

```text
Writes ../phrases.h: nine phrases to show, for the countries whose script Palm OS cannot draw large, as 1-bit pictures.
  python3 gen_phrases.py DIR     DIR holds NotoSansSC-Bold.otf, NotoSansJP-Bold.otf, NotoSansKR-Bold.otf
(Noto Sans CJK, SIL Open Font License, github.com/notofonts/noto-cjk, Sans/SubsetOTF; the JP file also draws Russian.)
The phrases were written by hand and NOT checked by a native speaker.
```

## apps/Type/typecore.h

`apps/Type/typecore.h`

```text
typecore.h: the pure parts of Type (no Palm calls): speed, accuracy, weak keys, the state text, word wrap by widths.
Tested on a desktop with cc (typetest.c).
```

## apps/agenda.h

`apps/agenda.h`

```text
agenda.h: the next Date Book events (today's still to come and the next 7 days), sorted; and the open
To Do items. Shared by the lock screen (Lock) and Today. Include after DateDB.h (Date Book's record code).
```

## apps/appmain.h

`apps/appmain.h`

The entry point and event loop shared by the small games.

## apps/common.h

`apps/common.h`

Small drawing and file helpers shared by the older apps.

## apps/depline.h

`apps/depline.h`

```text
depline.h: the next connection, one line for Home and the lock screen ("To work 7:42 S8 +3  -  there 7:57").
Reads PALM/Departures/trip_next, which departures.sh keeps: from where you are to the next sensible place;
live data while it is fresh, else the saved timetable. Nothing to show: false.
```

## apps/desksign.h

`apps/desksign.h`

```text
desksign.h: free or busy, from today's timed appointments. No Palm OS calls, so tools/desksign_test.sh can run it.
```

## apps/dictlook.h

`apps/dictlook.h`

```text
dictlook.h: a word looked up in an installed Dict pack (PALM/Dict/<the one in use>), for apps other than Dict. The pack format is in
docs/DICT.md; the key of a word is the one of apps/Dict/dictfold.h. Use: dlOpen(vol), then dlLookup() as often as needed, dlClose().
Text comes out as Windows-1252 (what the Palm fonts draw): accents of Latin-1 stay, a few signs become ASCII, the rest "?".
```

## apps/dock.h

`apps/dock.h`

```text
The four dock buttons open whatever Palm's own preferences say (prefHard1CharAppCreator...). Palm OS writes
preferences only when it shuts down cleanly, so the choice is also kept in PALM/dock (four creator codes,
one a line): System writes it, Home applies it at every start.
```

## apps/emergency.h

`apps/emergency.h`

```text
The emergency pass, drawn by Lock (from the locked screen) and by Emergency (Preview). Both read only
PALM/Emergency/locked, which holds nothing but the fields ticked "show when locked" (Emergency writes it):
"N name", "B born", "L languages", "T blood type", "A allergies", "C conditions", "M medication", "D organ donor",
"I insurance", up to two "P name<TAB>phone", and "O" when the first contact is also printed on the lock picture.
Each line: the letter, a tab, the text. Include after PalmOS.h and VFSMgr.h; include "qrcodegen.h" first
(copied next to the app from ../NCSync).
```

## apps/emoji.h

`apps/emoji.h`

```text
made by tools/mesh/gen_emoji.py from emoji_pic.lua: do not edit. The one place that knows which emoji has a picture
on the Unicode plug-in's pages (shown as U+E000 + picture number): used by the plug-in, apps and helpers.
```

## apps/gen_wxicons.py

`apps/gen_wxicons.py`

```text
wx_icons.h for the lock screen: weather icons (the design canvas set), 4-bit gray, drawn at SIZE px
```

## apps/kchat.h

`apps/kchat.h`

```text
kchat.h: what every messaging screen here is made of (design/LANGUAGE.md, pattern 25): the list of conversations and
the messages of one. Chat (XMPP, Matrix) and Mesh draw with it, so they look and behave the same. Include after kui.h.
```

## apps/khtml.h

`apps/khtml.h`

```text
khtml.h: a lean HTML reader for the apps (mail, news, read later, wiki ...). It is not a browser: no CSS, no scripts, no images.
It keeps what makes text readable on an e-ink screen: paragraphs, headings, lists, quotes, rules, bold, links (tappable, underlined),
"[image: alt]" for pictures with an alt text, tables as lines. Black on white, generous line spacing, text only changes at a page.

  KHtml *d = khtmlNew(html, len, u8);   // parse (html: UTF-8, ends with a NUL); u8: the Unicode plug-in is on, so the text stays UTF-8 (else Windows-1252)
  khtmlLayout(d, width, largeFont);     // wrap for this width and body font; returns the number of lines
  n = khtmlFit(d, first, height);       // how many lines from `first` fit in `height` (never 0; keeps a heading with its text)
  khtmlDraw(d, first, n, x, y);         // draw them; link places are remembered for khtmlLinkAt
  url = khtmlLinkAt(d, penX, penY);     // the address of the link under the pen, or NULL
  khtmlFree(d);
The decoded plain text (blocks separated by NUL) is d->txt, for search or copying. Include after kui.h.
```

## apps/kim.h

`apps/kim.h`

```text
kim.h: a picture made by bin/imgdither ("KIM1", width, height (16 bit), bits per pixel, a zero, then the rows of a
Palm bitmap), read from a file's bytes and drawn. The same layout the Reader draws.
```

## apps/kqr.h

`apps/kqr.h`

```text
kqr.h: a QR code on the screen (qrcodegen by Project Nayuki, MIT, kept with Mastodon). Include after kui.h.
```

## apps/ksel.h

`apps/ksel.h`

```text
Highlighting, the same in every reading screen (docs/DESIGN.md), as in KOReader: hold to mark a word (hold it again
for its sentence), or hold and drag (or just drag along a line) to mark exactly the words you pass. The marked part
can then be stretched or shortened: tap or drag another word, or use the Start and End arrows in the bar. A small
menu opens at the marked text: Look up (one word: Dict), Highlight (Remove, Save), Copy and a close cross; the bar
at the bottom keeps the arrows and Cancel. Highlights are kept in PALM/Highlights/palm, one "source|title|text" per
line, and show in the Highlights app.
An app calls ksOpen when a text is opened, ksBegin and then ksLine for each line it draws, ksBar (last: it draws
the menu too) instead of its own buttons while ksActive, ksPen for a pen-down that hit no button and ksButton for
ids from KS_ID .. KS_ID + KS_N - 1. ksAway, when the app sets it, runs before Look up leaves for Dict (to come back
to the same text).
```

## apps/ktokens.h

`apps/ktokens.h`

Sizes and spacing of the design language, as constants (design/tokens.json).

## apps/kui.h

`apps/kui.h`

```text
kui.h: small drawing helpers for the Kindle tool apps (Note Pad, Expense, Clock), in double-density
coordinates (the app sets kCoordinatesDouble and keeps it, so pen events come in the same units).
Buttons are drawn by the app and hit-tested here: the layout follows the screen, Graffiti open or not.
```

## apps/lockart.h

`apps/lockart.h`

```text
Lock pictures: twelve patterns that the Kindle draws itself (no picture files). Settings > Lock picture picks one
("/PALM/lockart": 1 to 9 and a, b, c, "d" a different one each day, no file: the usual lock screen). Drawn in a 300 x 405
grid scaled to the screen; whole numbers only. Design: the "Sperrbilder" board.
```

## apps/map.h

`apps/map.h`

```text
map.h: the offline map, shared by Offgrid (its Map view, apps/Offgrid/map.h) and Mesh (where the nodes are).
The map comes from a pack made by tools/osmpack from an OpenStreetMap extract, in PALM/Offgrid/maps/<name>/:
  info (text), l0/l1/l2.idx (u32 offsets per tile) and .dat (the tiles); the format is described in tools/osmpack/osmpack.py.
Three levels: tiles of 400 m, 1600 m and 6400 m, each drawn 256 screen units wide. Tile-local coordinates are 0..4096,
so a vertex is placed with a shift and an add; doubles only once per redraw, for the centre.
Only the tiles on screen are read, with plain seeks; the last MCACHE tiles stay in memory.
The look follows Ride (Velin): thin quiet streets, place labels as framed boxes with a short kind ("Wa", "WC", "Stn").
The app includes kui.h first and has "static UInt16 vol" (the card). It sets mL, mT, mR, mB (the map on screen), mapLvl and
the centre (mapCx, mapCy), then: mapBegin(), its own boxes no label may cover (mapAvoid), mapDrawTiles() inside a clip,
its own marks on top (mapSX/mapSY place them), and scaleBar() with the credit.
```

## apps/mapreq.h

`apps/mapreq.h`

```text
mapreq.h: asking the map helper (maps.sh): a line appended to PALM/Offgrid/mapreq ("list", "get <id>",
"area <lat> <lon>", "remove <id>", "stop"); the helper takes the file whole. The app has "static UInt16 vol".
```

## apps/mapui.h

`apps/mapui.h`

```text
mapui.h: what the maps of the apps (Transit, Mesh, Offgrid) share on top of map.h: moving (arrow buttons or a drag, never
a tap), the arrows at the map's bottom left and the zoom buttons stacked at its bottom right, and "Get map" (the helper maps.sh fetches the map of a place as an offline pack). Include after kui.h and map.h.
```

## apps/mkicon.py

`apps/mkicon.py`

```text
mkicon.py OUTDIR KIND: Palm launcher icons in the style of the other Kindle apps (black on transparent green)
```

## apps/ncpush.h

`apps/ncpush.h`

```text
ncpush.h: send what changed in Date Book and Address Book to Nextcloud right away, without a full sync.
Home calls ncPushIfChanged() when it is back in front. When either database changed since the last look,
it runs the Nextcloud app in the background (launch code ncPushCmd): the app writes only the changed,
new and deleted records to /PALM/Nextcloud/out and drops a "push" request, which ncsync.sh sends
without downloading anything. Nothing happens when Nextcloud isn't set up. Cost when nothing changed:
two database lookups.
```

## apps/nowline.h

`apps/nowline.h`

```text
What plays (audio.sh, started from Listen), for Home and the lock screen. Reads PALM/Audio/now, which audio.sh keeps ("key: value").
0 nothing, 1 playing, 2 paused; out: "Title - Artist" (a station: its name), at least 64 long.
```

## apps/pin.h

`apps/pin.h`

```text
PIN lock for PumpkinOS on Kindle, shared by Home (set, change, turn off) and Lock (enter to unlock).
The PIN itself is never stored: /PALM/Security/pin holds a random salt and SHA-256 iterated PIN_ROUNDS times
over salt and PIN, as hex. This keeps the PIN out of plain sight; it doesn't make a 4-digit PIN strong
against someone who copies the file (10,000 tries), which is why the data encryption uses a passphrase.
```

## apps/readfont.h

`apps/readfont.h`

```text
Text size for reading (Reader and Wiki): Palm's standard font (small), its large font, or one of two larger
sizes made from DejaVu (apps/readfonts, their FONTFAMILY resources come with each of the two apps). One setting
for both, PALM/textsize (3 small, 0, 1, 2), changed with the "Aa" button. Needs kui.h before it.
```

## apps/readfonts/gen.py

`apps/readfonts/gen.py`

```text
The larger text sizes of Reader and Wiki: DejaVu Sans, one bit per pixel, as Palm font sources for pilrc (both
densities) and readfonts.rcp. Heights are in double-density points; Palm's own large font is 28.
Run: python3 gen.py FOLDER_WITH_DejaVuSans.ttf_AND_DejaVuSans-Bold.ttf   (needs PIL; the DejaVu licence is free)
```

## apps/sunpos.h

`apps/sunpos.h`

```text
sunpos.h: where the sun stands over the earth: the point under it (latitude = declination, longitude) for a moment in time.
Without libm, as in Offgrid: its own cos, atan and square root. Good to a fraction of a degree for 2000 to 2100.
```

## apps/tz.h

`apps/tz.h`

```text
tz.h: the time zone of the Palm clock, and UTC, for apps that talk to the outside (node times, servers' time stamps).
TimGetSeconds() is UTC (libpumpkin: sys_time()); the date and time that TimSecondsToDateTime() gives are local, because
libpumpkin adds the host's zone (DateTime.c, sys_gmtoff). PrefGetPreference(prefTimeZone) is NOT reliable for this: it is
only what Preferences kept, and it can be another zone than the clock shows. So the offset is taken from the clock itself.
```

## apps/weather.h

`apps/weather.h`

```text
The weather page: warnings, now, what to wear, sun, moon, air, pollen and seven days. Shared by the Weather app and
Today (tap the weather there). weather.sh wrote PALM/Weather/full; the moon is worked out here. Include after kui.h,
wxquote.h and sunpos.h.
```

## apps/wxquote.h

`apps/wxquote.h`

```text
wxquote.h: today's weather and the quote of the day, shared by the lock screen (Lock) and Today.
weather.sh writes /PALM/Weather/now and /PALM/Weather/days; quotes come from /PALM/quotes.txt or the list here.
Draws in double coordinates. Uses PalmOS.h and VFSMgr.h.
```
