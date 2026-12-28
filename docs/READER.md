# Reader

**PDF** (`pdftext.lua`, called by `books.sh`): only the text is read, in the order the file draws it. It follows the page tree, inflates the pages (with `gzip`), reads the text operators and turns each font's codes into Unicode with its ToUnicode table (Windows-1252 or MacRoman when there is none), joins the lines of a paragraph and words broken at a line end. The pictures of the pages come along where they are drawn (a JPEG as it is, a Flate bitmap of gray or RGB with or without a PNG predictor, made into a BMP first; each picture once, at most 60), made small and dithered by `imgdither` like an EPUB's: `pdftext.lua` writes them to the cache and leaves a `[[IMG:id w h]]` line, which `books.sh` turns into the Reader's picture line. No layout, no columns. A heading or a change of the text size starts a new paragraph. Scanned PDFs without text show their page pictures (small) or say "no text"; protected ones are refused. `tools/pdftext_test.sh` tests it.

Reader shows the books on the Kindle's drive (EPUB, PDF, TXT, HTML; not MOBI, KFX). The app asks its helper `pumpkinos-kindle/books.sh` (with `books.lua`) through files in `PALM/Reader/`; the books themselves are only read. The file list is at the top of `books.sh`.

## Markdown, links and notes

Reader also shows Markdown files (`.md`), the way the user's guide is written (`docs/manual/Pocket_Pumpkin_Guide.md`, put in `/mnt/us/books` once by `run.sh` from `pumpkin/bundled/`). `books.lua md` turns them into the same text as other books, with three extra kinds of lines:

| In Markdown | In Reader |
|---|---|
| `#`, `##`, `###` | a heading (bold, in the chapter list) |
| a list item or a paragraph that is only `[text](#heading)` | a **link line**: underlined, with an arrow at the right edge; a tap jumps to that heading. The line shows the heading's own text, and the target is the heading with the same text (the first 59 characters). Other links lose their marks and keep their text |
| `> [!TIP]`, `> [!NOTE]`, `> [!CAUTION]` (or `> **Tip** ...`) | a **note**: its word, then the text, in a frame with a thick bar at the left edge |
| `- [ ]` and `- [x]` | `[ ]` and `[x]` before the text (not yet tickable) |
| `**bold**`, `*italic*`, `` `code` `` | plain text (Reader has no bold or italic in the text) |
| a table | one line a row, the cells joined by ` - ` |
| `---` | `* * *` |
| `![Figure 2-1 The dock](dir/dock.png)` alone on a line | a **picture**, made small and dithered like an EPUB's (the file is next to the `.md`; `[alt]` when the tool cannot), and the alt text as a centred caption |
| `# 2. Home` (level 1, a number and a dot) | a **chapter opener**: a big number in a frame, CHAPTER, the title, a thick rule; always at the top of a page |
| `[Open Clock](app:Clock)`, alone or after a few words | a framed line with a black **app button**; a tap opens that app (its database name: `Clock`, `Mail`, `System` for Settings, `Note Pad` ...); `app:@kindle` is not an app: the button ends Palm OS and gives the Kindle back (the same way System's Exit to Kindle does), as in the book `docs/manual/Back_to_Kindle.md` |
| `- [ ] step` and `- [x] step` | a **step** with a box at the right edge; a tap ticks it (while the book is open) |
| `~ text`, `~# text` | a centred line, a centred big heading (a cover) |
| `<!-- page -->` | a page break |
| `#### A` | a letter bar (an index) |
| `___` (three or more underscores) alone on a line | an **answer line**: a block of three dotted rows with a Write chip; a tap opens a small form, the answer (up to 119 characters) is shown on the rows and kept in `PALM/Reader/answers/<book key>` as lines `number<TAB>text`, the number being the place of the answer line in the book. The book is never changed. The family book (`docs/familybook/`) is made of these |
| a table row whose first cell is `` `Cmd`+`Tab` `` | a **key row**: the key caps, then what they do |
| `[Dock](#21-the-dock)` with another label than the heading | a link line that shows its own label and goes to that heading |

After a link has been followed, **Back** takes the place of Books in the bar (and appears as a chip at the bottom left when the dock has its own reading bar). It returns to where you were and remembers the last eight places; leaving the book clears them. Test: `sh tools/md_test.sh`. The guide's pictures are in `<name>_files/` next to it; `run.sh` keeps both in `/mnt/us/books` from `pumpkin/bundled/`. Not done yet: ticks that stay when the book is closed; pictures were not seen drawn in the simulator (the files are right), so look at them on the Kindle.

## The list

`list` looks in `documents`, `books` and KOReader's home folder and shows up to 300 books: EPUB first, then text, then web pages; read ones first, newest first.

- **What makes a line:** the key (cksum of the path), the title and author (KOReader's notes, else the title kept when the book was last opened, else the file name), how far (percent), and whether it was read.
- **Cache:** the key and the title made from the file name depend only on the path, so they are kept in `PALM/Reader/.listcache` (about 50 KB for 300 books) and worked out only for books not seen before. How far and when are looked at every time, because they change without the book changing. All books are handled together, with a few programs: one `stat` for the dates, and one Lua run for all KOReader notes that changed. Starting a program costs a lot on the Kindle; one at a time, with Lua for each book, 300 books took about 20 s.
- **Where it lives:** the cache holds titles, so it stays with the Palm data in `PALM/Reader/`. With encryption on that is the encrypted RAM disk. It is small and is written only when it changed. KOReader's notes, as read, are kept in `/tmp/reader/meta`. That is RAM, not the drive, and it is gone after a restart, but it is outside the encrypted storage, also with encryption on.
- `books.log` says `list: 300 books (K changed) in S s`. K counts the books seen for the first time plus the KOReader notes read again.
- Test: `sh tools/books_cache_test.sh` compares the list with the one-book-at-a-time list of 0.114, byte for byte. It runs cold, warm and after changes, under the Mac's `sh` and under busybox (`BOOKS_TEST_BUSYBOX=1`). `BENCH=300` also times both versions.

## Rows and tiles

The list has two views. **List** (the default) is the rows above. **Tiles** shows the books' covers. Both are set in the menu at the top right (tap the Show button or the List / Tiles button); the menu stays open while you change several things and closes with a tap beside it.

| Menu | Choices |
|---|---|
| Show | All, Reading, New, Done |
| View | List, Tiles |
| Tiles across, upright | 3 or 4, with the title under each cover. A turned screen always shows 5. As many rows as fit. |
| Sort | Last read (the order of the list), Title, Author (a book with no author comes last) |

The choices are kept in `PALM/Reader/view` (four characters: the show digit, `L` or `T`, `4` `6` `9`, `L` `T` `A`; an older file of one character is the show only, the rest stays at List, 6, Last read).

- **The Continue card** is the first thing on the first page of All and Reading: the cover, title, author (if known), how far, and a button that opens the book. It is the newest book that was read and is not done. Only what the list knows is shown: Reader does not know the chapter or the time left of a book that is not open, so they are not shown. The book on the card is not in the grid.
- **A tile** is the cover (a frame around it), then NEW, a bar of how far, or a check mark and Done. A tap opens the book, as a row does. Page 1 has fewer tiles when the card is there (the rows that fit under it).
- **A typographic tile** (the title in the frame, where the cover would be) is shown for a book that has no cover: TXT, HTML and PDF (MOBI is not listed at all), an EPUB without a picture or with one that cannot be read, a private book, and any book whose cover is not made yet. A grid never has holes.
- **Covers** are made by `books.sh` in the background, after the list has been answered: one at a time, between two requests (so opening a book waits for one cover at most), under `nice -n 19`, only for EPUBs that have none yet or that changed. `unzip -l` finds the picture (a name starting with `cover`, else one with `cover` in it, else the first of 3000 bytes or more; the OPF's cover entry is not read, it would cost two more programs a book), `unzip -p` takes it out and `bin/imgdither` makes `PALM/Reader/covers/<key>.kim`: at most 64 × 96 points, 4 bits (16 grays), the same KIM1 file as the pictures in a book, read and drawn by the same code. A book with no picture, or whose picture cannot be converted, gets `<key>.no`, and is tried again only when the book changes. When a book is removed its cover goes with the next list. `covers/.v` holds the size they were made at; a new size makes them all again. `coverbatch` says how many are left. Private books get no cover.
- **Size:** a cover file is 3.1 KB, one 4 KB page of the RAM disk, so 300 books are about 1.2 MB. With encryption on the covers are in the encrypted Palm data like `.listcache` (and are saved with it). At 1 bit a file would be 0.8 KB and take a 4 KB page too, so 4 bits cost no more RAM.
- **Drawing:** the app draws what is there and does not wait. While tiles are on screen and some have no cover, it looks every 4 s at `coverbatch`, and when its count has moved (every 10 covers) at those tiles' files; when one has come, the page is drawn once more, not while you are turning pages (3 s after the last touch). Tiles without a cover in sight, or with every cover done, cost no looking at all.
- Test: `sh tools/books_covers_test.sh` (the helper's own loop with made-up EPUBs, a stand-in `nice` that logs, an `imgdither` wrapper; `MUTATIONS=1` breaks the helper five ways and each must be caught).

## Opening a book

An EPUB is converted chapter by chapter. Each chapter is one `unzip -p` and one Lua run, and each picture is one more `unzip` and `imgdither`. The text is then cut into pieces of 30 KB (`cache/c<n>.txt`). The whole book is converted before the first page shows. The last two books stay converted (`PALM/Reader/cache.<key>`, a few MB each) and open at once.

`books.log` says, without names: `open: epub 812 KB converted in S s (text S s for N chapters, pieces S s, N pieces)` and `open: ready in S s`.

## KOReader

Reader reads what KOReader keeps about a book: `<book>.sdr/metadata.<ext>.lua` beside the book, or under `koreader/docsettings/`. These files are **only read, never written**. They are loaded as data, with nothing they could call, and compiled files are refused.

| What | How | Exact? |
|---|---|---|
| Title, author | `doc_props.title`, first line of `doc_props.authors` | yes |
| How far (list) | `percent_finished`, as a percent | KOReader's own number |
| Where the book opens | your own place (`PALM/Reader/pos/<key>`) if it is newer than KOReader's notes; else `percent_finished` × the length of Reader's text | **approximate.** KOReader counts its pages, with its fonts, pictures and margins. Reader counts characters of the converted text, so the place can be off by a few pages, or more in books with many pictures or a long front matter. |
| Read lately (list order) | the date of KOReader's notes file or of your place, the newer one | approximate: the date of KOReader's file can move without reading on |
| Highlights | the text of annotations that have a `drawer` (highlights), up to 200 lines of 300 characters, shown underlined, **read-only** | a passage is underlined where its exact text is found in the piece on screen. One across a page boundary, or found twice, may be underlined partly or in the wrong place. KOReader's notes typed onto a highlight, and its bookmarks, are not shown. |

**Not synced:**

- **Your place goes back to KOReader (EPUB, new).** When you leave a book (Reader asks the helper for the list), the place you read to is written into KOReader's notes file `<book>.sdr/metadata.epub.lua`, if your place is newer than that file: `last_xpointer` becomes the start of your chapter (`/body/DocFragment[N]/body`, chapter exact, not the paragraph) and `percent_finished` your percent. Only those two lines change; `books.lua koback` checks that the file still parses and holds the same keys before it is put in place, and the first version of each file is kept in `PALM/Reader/kobak/<key>.lua`. KOReader is not running while Palm OS is, so nothing writes at the same time. A book that KOReader never opened has no notes file and is skipped; one converted before this change needs to be opened once. Off: a file `PALM/Reader/koback_off`.
- Passages you mark in Reader (`PALM/Highlights/palm`) stay in Palm OS and do not appear in KOReader.
- KOReader's "finished" or "on hold" status is not read. Reader's own done list (`PALM/Reader/done`) is separate.
- The Kindle's own reader is not read here. Its highlights (`My Clippings.txt`) are in the Highlights app.

## Free books

**Free books** (at the bottom of the list) opens Project Gutenberg's catalogue: public-domain books in many languages. **Search** takes a title or an author; without a search it shows the most read. Tap a book: its EPUB is downloaded over Wi-Fi (with the certificate check, `tlsget.sh`) into `/mnt/us/books`, and the next **Refresh** (it happens by itself) lists it in Reader. The helper `books.sh` answers the app's requests `find <words>` and `get <n>` (see its header); `tools/books_get_test.sh` tests both against a fake server on a computer.

### Your own catalogues (OPDS)

The list at the top right of Free books chooses the catalogue: Gutenberg, or one of up to four of your own (Calibre's content server, Calibre-Web, any OPDS server). **Add…** asks for its address (`https://` is added when you leave it out) and, if it needs one, a user name and password. **Remove this one** deletes the catalogue shown.

- Folders open with a tap, **Back** goes up, `>` goes on to the feed's next page, **Search** uses the catalogue's own search when it has one. A book is downloaded as EPUB; entries without an EPUB are not listed.
- `https` is checked against the certificate, so a self-signed certificate is refused. Plain `http` is accepted only for an address of your home network (`192.168.…`, `10.…`, `172.16–31.…`, `localhost`, `….local`), and the screen says it is not encrypted: there, others on that network can read your password.
- The address, user name and password are kept in `PALM/Reader/catalogs` (encrypted with the rest of the Palm data when encryption is on). The password is sent only to that catalogue's own server.

The requests are `opds <address>`, `opds-search <words>` and `opds-get <n>`; `tools/books_opds_test.sh` tests them against a fake server.
