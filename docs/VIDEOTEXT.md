# Videotext

Teletext on e-ink: 40 columns by 24 rows of block characters, from several broadcasters, in one app.

## Parts

| Part | File | What it does |
|---|---|---|
| App | `apps/Videotext/videotext.c` | Draws a page, takes taps and keys, asks for the next one. No network. |
| Helper | `pumpkinos-kindle/videotext.sh` | Waits for a request, fetches what it needs, runs the converter. |
| Converter | `pumpkinos-kindle/videotext.lua` | Turns a source (HTML, archive file, news feed, own files) into one page. |

The app and the helper only share files, in `PALM/Videotext/` on the card:

```
app  --> request   "station page sub n"
helper -> status   "busy n", then "ok n" or "error n: why"
helper -> page     the page (below)
```

`n` counts the requests, so an answer to an older one is ignored. The app looks twice a second while it waits and gives up
after two minutes.

### The page file

The first line is `station page sub prev next nextsub stamp`; `prev`, `next` and `nextsub` are 0 when there is none.
Then, for each of the 24 rows, one line of 40 characters (Windows-1252) and one line of 40 attributes: `t` text, `i` text
on black, `m` block graphic, `n` graphic on black. A block graphic is `'0' + mask`, a bit for each of its two by three
blocks.

Page `0` in a request means the contents, page `1` the list of sources. Both come back as ordinary pages.

## Sources

| Station | From | How fresh | Network |
|---|---|---|---|
| ORF 1, 2, III, Sport+ | `text.orf.at` | live | one request per page |
| HR | `www.hr-text.de`, the broadcaster's own web teletext | live | one request per page |
| ARD | `www.ard-text.de`, the broadcaster's own web teletext; its contents page comes from the archive below | live | one request per page |
| NOS (Netherlands) | `teletekst-data.nos.nl/json` | live | one request per page |
| SVT (Sweden) | `api.texttv.nu`, a third party's copy of SVT Text-TV; its graphics are pictures and are left blank | live | one request per page |
| WDR, NDR, SWR, SR | the community scraper `github.com/defgsus/teletext-archive-YEAR` | updated a few times a day | one file per station, up to 8 MB, fetched again only when changed (asked at most every 5 minutes) |
| BBC | `feeds.bbci.co.uk` news feeds; the BBC has no teletext any more, the pages are made here | the feeds | four small files, fetched again after a minute |
| My pages | the weather and departures files the Kindle already has | as those | none of its own |

Nothing is committed or copied into this repository: each Kindle fetches for itself. The pages belong to their
broadcasters. The archive states no licence.

With a connection you always get what is new: ORF, ARD, HR, NOS and SVT pages are read each time, and the kept copies are only for
being offline.

Large files are kept on the drive (`cache/videotext/`), not in memory. Offline, the last fetched station file or feed is
used. ORF, ARD, HR, NOS and SVT pages are kept as they are seen, and from there the station loads itself in the background: each
page gives its next subpage, the next page and the page numbers it names to a queue, one page at a time, requests first. At
most 600 pages after the last request (so it ends soon after the app is put away), each page once in 3 hours. So the
station is there offline too; such a page says `offline` behind its time. All requests are HTTPS with certificates checked (`tlsget.sh`).

## In the app

- **Page numbers** on the page can be tapped. The pages it points to are also buttons beneath it, or beside it when the
  screen is turned.
- **Arrow keys** (the dock's, or a keyboard's) turn to the next or previous page or subpage.
- **Menu > Contents**: for the archive stations, every page with its first telling line, built from the station file. For
  HR its own A to Z (page 102), elsewhere page 100.
- **Menu > Sources**: where the pages come from.

## Adding a station

1. Add its name and id at the **end** of `stName` and `stId` in `videotext.c` (the choice is saved as a number).
2. Add a branch for the id in `page()` in `videotext.sh`.
3. Add a converter in `videotext.lua` that fills the grid with `segment`, `text`, `bar` and `mask`, then calls `emit`.
4. Add it to `sources()` and to the table above.

## Sources looked at

Seen answering on 2026-12-26, not built because their text is not found yet: SRF, RTS, RSI (`teletext.ch`), RAI
Televideo, RTVE Teletexto, Česká televize, `teletext.hu`, DR. RTP (Portugal) sends pictures only. SWR Rheinland-Pfalz is
in the archive. The web teletext of ZDF, 3sat and rbb redirected to their news sites.
