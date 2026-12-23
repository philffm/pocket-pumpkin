# Reader

Reader shows the books on the Kindle's drive (EPUB, TXT, HTML; not PDF, MOBI, KFX). The app asks its helper `pumpkinos-kindle/books.sh` (with `books.lua`) through files in `PALM/Reader/`; the books themselves are only read. The file list is at the top of `books.sh`.

## The list

`list` looks in `documents`, `books` and KOReader's home folder and shows up to 300 books: EPUB first, then text, then web pages; read ones first, newest first.

- **What makes a line:** the key (cksum of the path), the title and author (KOReader's notes, else the title kept when the book was last opened, else the file name), how far (percent), and whether it was read.
- **Cache:** the key and the title made from the file name depend only on the path, so they are kept in `PALM/Reader/.listcache` (about 50 KB for 300 books) and worked out only for books not seen before. How far and when are looked at every time, because they change without the book changing. All books are handled together, with a few programs: one `stat` for the dates, and one Lua run for all KOReader notes that changed. Starting a program costs a lot on the Kindle; one at a time, with Lua for each book, 300 books took about 20 s.
- **Where it lives:** the cache holds titles, so it stays with the Palm data in `PALM/Reader/`. With encryption on that is the encrypted RAM disk. It is small and is written only when it changed. KOReader's notes, as read, are kept in `/tmp/reader/meta`. That is RAM, not the drive, and it is gone after a restart, but it is outside the encrypted storage, also with encryption on.
- `books.log` says `list: 300 books (K changed) in S s`. K counts the books seen for the first time plus the KOReader notes read again.
- Test: `sh tools/books_cache_test.sh` compares the list with the one-book-at-a-time list of 0.114, byte for byte. It runs cold, warm and after changes, under the Mac's `sh` and under busybox (`BOOKS_TEST_BUSYBOX=1`). `BENCH=300` also times both versions.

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

- Reading in Reader does not move KOReader's place, and KOReader does not see your place in Palm OS.
- Passages you mark in Reader (`PALM/Highlights/palm`) stay in Palm OS and do not appear in KOReader.
- KOReader's "finished" or "on hold" status is not read. Reader's own done list (`PALM/Reader/done`) is separate.
- The Kindle's own reader is not read here. Its highlights (`My Clippings.txt`) are in the Highlights app.
