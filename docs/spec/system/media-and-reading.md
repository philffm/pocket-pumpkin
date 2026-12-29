# Sound, books and reference

Playback, the library, dictionaries and the wiki.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## audio.sh

`pumpkinos-kindle/audio.sh`

```text
audio.sh: sound for Palm OS on the Kindle, over Bluetooth. Started by run.sh. The Kindle has no speaker: sound goes
through the firmware's own audio path (GStreamer's mixersink, as for Audible and VoiceView) to the connected
Bluetooth headphones or speaker. Files are decoded by a small static ffmpeg, fetched from the store on first use.

The apps write lines to PALM/Audio/request:
  radio <url> <name>         play an internet radio station (the name may have spaces)
  clip <file> <name>         play Backspin's recorded song from /tmp (listen.sh)
  episode <seconds> <url> <title>|<podcast>   play a podcast episode from <seconds> on (Listen); it pauses and
                             resumes like a song, and ends without an error
  find <words>               look for stations on radio-browser.info -> PALM/Audio/found (url|name|info)
  open nc|local [<i>]        (songs are named by their tags: see "tags" below) list your Nextcloud music folders, or the offline copies, or open entry <i> of the list
  up                         one folder up
  play <i>                   play entry <i> of the list and the songs after it, or a playlist (.m3u)
  playdir nc|local <i>        open folder <i> and play everything in it (the play button of a folder row)
  playall                    play every song in this folder and the folders inside it
  save <i> | unsave <i>      keep entry <i> (folder, song, playlist) offline in /mnt/us/palm/Music, or remove it
  keep <url> <Folder/Name>   download a web address (http or https, certificate checked) into /mnt/us/palm/Music/Folder/Name.mp3, so
                             it is in Offline like any song (the name: Windows-1252, folders with "/", may have spaces)
  sync                       fetch what is new in what you keep offline (also done after each start)
  pick [<i>] | use           choose a music folder: browse your Nextcloud Files, then use the folder shown
  folders | rmfolder <i>     list your music folders, or stop using one
  pause | resume | toggle | next | prev | stop | volume <0-100>
  sound <name> [<event> [<percent>]]  a system sound (chime, beep, startup, click, pop); <event> is checked
                             against Sounds, <percent> makes it quieter than the set volume (the alarm)
  bt on|off|scan|pair <mac>|confirm|connect <mac>|disconnect <mac>|forget <mac>|refresh
  wifi on|off              the Wi-Fi radio (Home: tap the signal in the title bar)
and read PALM/Audio/now ("key: value": state, title, artist, source, elapsed, duration, index, count, volume),
list (the list shown: "#src nc|local", "#path ...", then "d|name|saved" or "f|name|saved" lines), found,
bt ("enabled 0/1", "connected <name>", "p|mac|name" paired, "f|mac|name" found, "pairing <number>"), saving and
status ("ok", "busy ...", "error ...", "setup"). Texts for Palm OS are in Windows-1252.
```

## books.lua

`pumpkinos-kindle/books.lua`

```text
books.lua: the Reader app's converter. Books and KOReader's files are only read.
  meta FILE          a KOReader metadata.<ext>.lua -> "percent<TAB>title<TAB>author" then "m<TAB>highlight" lines
  container          (stdin: META-INF/container.xml) -> the path of the OPF
  opf                (stdin: the OPF) -> "t<TAB>title", "a<TAB>author", "s<TAB>href" in reading order
  html | txt | md    (stdin) -> the text in Windows-1252; a heading is a line starting with byte 1; a picture is a line
                     "byte 3, id, width, height" (html EPUB-FILE CHAPTER-PATH makes it: the picture is taken out of the
                     EPUB and made small by imgdither into CACHE/i<id>; settings come from BOOKS_* environment variables)
  split DIR          (stdin: that text, byte 12 between chapters) -> DIR/c1.txt ..; "c<TAB>start" for each piece,
                     "h<TAB>offset<TAB>heading" for the chapter list, "l<TAB>length"
  koback FILE XPOINTER FRACTION   writes where you read to into KOReader's notes FILE (last_xpointer, percent_finished): only
                     those two lines are changed, in the text of the file; the result must parse and hold the same keys,
                     or nothing is written. Prints "ok", or "skip: why".
Lua 5.1 (the Kindle's).
```

## books.sh

`pumpkinos-kindle/books.sh`

```text
books.sh: the Reader app's helper. Started by run.sh. Finds the books on the Kindle (TXT, HTML, EPUB) and turns the
one you open into small Windows-1252 pieces. The books, and KOReader's .sdr folders beside them, are only read.
  PALM/Reader/request   "list" or "open <key>", written by the app
  PALM/Reader/books     key|percent|title|author|read      read ones first, newest first
  PALM/Reader/book      "key<TAB>title<TAB>start", then books.lua split's lines
  PALM/Reader/marks     what KOReader has highlighted in the open book, one a line
  PALM/Reader/cache/    c1.txt ..: the open book; i<id>: its pictures, made small by bin/imgdither
  PALM/Reader/covers/   <key>.kim: the small cover of an EPUB for the tiles view (made in the background, one at a
                        a time, after the list is answered), <key>.no: it has no picture, .v: the size they were made at
  PALM/Reader/coverbatch how many covers are still to make (written after a list, every 10 covers, and at the end)
  PALM/Reader/pictures  1 (default): pictures dithered to black and white, 4: 16 grays, 0: no pictures (written by the app)
  PALM/Reader/pos/<key> "offset length", written by the app; where you are
  PALM/Reader/request   also "find <words>" (Project Gutenberg's catalogue; no words: the most downloaded) and "get <n>"
                        (the n-th line of found, as an EPUB in /mnt/us/books, where the next "list" finds it)
  PALM/Reader/found     "id|title|author", the answer to find; found.q: what was asked
  Your own OPDS catalogues: PALM/Reader/catalogs "address|user|password" (written by the app); requests
  "opds <address>", "opds-search <words>", "opds-get <n>" (the n-th line of cat); PALM/Reader/cat the answer
  (books.lua feed's lines); "ok opds". http only inside a home network, else https with the certificate checked.
  PALM/Reader/status    "ok list", "ok open", "ok find", "ok get <id>", "busy ...", "error: ...", written last
```

## booktext.lua

`pumpkinos-kindle/booktext.lua`

```text
booktext.lua: the book text index of booktext.sh.
  lua booktext.lua low  < text > lower           lower case with the same length, so a hit's place fits both files
  lua booktext.lua find DIR QUERYFILE UTF8       the books holding the query, "key|title|snippet" a line
```

## booktext.sh

`pumpkinos-kindle/booktext.sh`

```text
booktext.sh: full-text search in the books, for the Search app. Started by run.sh.
While the Kindle is locked or charging it reads one book after another into booktext/ (beside this script, not in the
encrypted storage: the books themselves are not encrypted either). Only new or changed books are read again.
  pumpkin/booktext/<key>.text .low .meta .stamp   a book's text, the same in lower case, "title|author|path", size and time
  PALM/Search/request    the words to look for (written by Search)
  PALM/Search/books      "?<words>", then "key|title|snippet" a line
  PALM/Search/indexing   "done|total" while books are being read (Lock shows it)
```

## dict.sh

`pumpkinos-kindle/dict.sh`

```text
dict.sh: dictionaries for the Dict app, from a catalog on the internet (Dict > Dictionaries). Started by run.sh.
Looking a word up needs no helper: the app reads the packs itself. This one only gets, builds and removes them.
The catalog (store/dicts.txt of the repo, Windows-1252), # lines are comments:
  id|Name|bytes|dictd|url|licence|sha512    a FreeDict .dictd.tar.xz that the Kindle downloads and makes into a pack
                                           itself with bin/dictbuild (tools/dictbuild); bytes: how big the download
                                           is (0: ask the server), sha512: its sum (empty: not checked)
The app writes lines to PALM/Dict/req:
  list          fetch the catalog again (kept in PALM/Dict/dicts.txt) and write dictlist
  get <id>      check the room on the card and the free memory, then stream the download from the server (Wi-Fi only)
                through bin/dictbuild (curl | dictbuild unpack: its own xz and tar, the download is never saved, only
                the .index, .dict.dz and COPYING it holds), then build the pack (dictbuild build) in .<id>.new and
                move it to PALM/Dict/<id>/ when it is whole; the work files are deleted, also when it fails
  remove <id>   delete PALM/Dict/<id>/
  stop          stop a download or a build that runs (all it made is deleted)
and reads PALM/Dict/status, one line: "idle", "busy list", "busy get <id> <percent, in steps of 5>" (0 to 59 while
it downloads and unpacks), "busy get <id> <percent> build" (60 to 99), "ok <text>", "error: <text>"; and
PALM/Dict/dictlist, "id|Name|bytes|state|licence" per dictionary, state: new (not on the Kindle), have (installed;
bytes: what it takes on the card, licence: from its own info), local (on the Kindle, not in the catalog).
Network only over Wi-Fi (the catalog too): no download when Wi-Fi is off or not connected.
The catalog's address: PALM/Dict/dictsurl (one line) if it is there, else the repo's store/dicts.txt on GitHub.
Only answers the app: holds while the screen is locked (PAUSE_LOCKED).
Tests: DICT_PALM (the PALM folder), DICT_URL (the catalog), DICT_WIFI (1: there, 0: not, @FILE: as FILE says),
       DICT_ONCE=1 (one turn), DICT_LOG, DICT_STALL (seconds below 1 KB/s before a download counts as stopped,
       default 60), DICT_BUILD (the builder, default ./bin/dictbuild), DICT_FREEKB / DICT_MEMKB (room, free memory).
Encryption on (docs/ENCRYPTION.md): run.sh sets PALM_PACKS, a folder on the drive outside the vault. The packs, and the
work files while one is made, are then in PALM_PACKS/Dict/<id>, and PALM/Dict/<id> (in RAM) is a link to it; the room
is measured there. Unset (encryption off, tests): everything in PALM/Dict, as before.
```

## highlights.sh

`pumpkinos-kindle/highlights.sh`

```text
Highlights app: what you marked in books on this Kindle (documents/My Clippings.txt) and the words you looked
up (system/vocabulary/vocab.db), turned into small files the app can read. Both are only read.
  PALM/Highlights/request   written by the app when it opens
  PALM/Highlights/books     n|highlights|title|author          newest first
  PALM/Highlights/b<n>      place|text                         in the book's order of marking
  PALM/Highlights/words     word|book|sentence                 newest first
  PALM/Highlights/status    "ok <books> <words> <time>", written last: the app reloads when it changes
```

## listen.lua

`pumpkinos-kindle/listen.lua`

```text
listen.lua: the text and JSON side of listen.sh (Lua 5.1, what the Kindle has). Everything kept for the helper is UTF-8;
everything written for the Palm app is Windows-1252 with "|" and line breaks taken out.
  lua listen.lua stations FILE           radio-browser.info /json/stations/search answer -> "url|name|info|uuid" lines
                                         (only streams audio.sh's FFmpeg plays: MP3, AAC, AAC+, OGG, OPUS, FLAC; no HLS,
                                         none that failed radio-browser's last check)
  lua listen.lua clickurl FILE           the stream address of a /json/url/<uuid> answer (empty when none)
  lua listen.lua servers FILE            the host names of a /json/servers answer
  lua listen.lua feed FILE               an RSS (or Atom) podcast feed -> "#title<TAB>name", then
                                         "guid<TAB>url<TAB>pub<TAB>secs<TAB>title" lines, newest first, at most 150
  lua listen.lua dirsearch FILE OUTDIR   gpodder.net /search.json answer -> OUTDIR/podfound ("title|info") and
                                         OUTDIR/pod/found (the feed addresses, one a line, same order)
  lua listen.lua librivox FILE OUTDIR    LibriVox /api/feed/audiobooks answer -> OUTDIR/podfound ("title|author, language, length") and
                                         OUTDIR/pod/found (the RSS addresses, same order): a book is a podcast, its chapters are episodes
  lua listen.lua views DIR [ID]          DIR/podcasts for the app (and DIR/episodes for podcast ID) from DIR/pod
  lua listen.lua palm                    stdin UTF-8 -> stdout Windows-1252 (one line)
  lua listen.lua subsin FILE             GPodderSync GET subscriptions -> "ts N", then "+url" / "-url" lines
  lua listen.lua subsout FILE            "+url" / "-url" lines -> the JSON body of subscription_change/create
  lua listen.lua actsin FILE DIR         GPodderSync GET episode_action -> merged into DIR/pod/pos (latest wins);
                                         prints "ts N" and "changed N"
  lua listen.lua actsout FILE            pending actions (TSV) -> the JSON body of episode_action/create
  lua listen.lua ts FILE                 the "timestamp" of an answer
  lua listen.lua mbrainz FILE ARTIST TITLE  the same line from a MusicBrainz recording search (when iTunes has none)
  lua listen.lua icy                     stdin: a stream fetched with "Icy-MetaData: 1" and curl -i -> "artist<TAB>title"
                                         of the song playing (nothing when the station names none)
  lua listen.lua itunes FILE ARTIST TITLE  an iTunes search answer -> "year|artist|title|seconds" of the earliest release by
                                         that artist under that title (nothing when unsure)
```

## listen.sh

`pumpkinos-kindle/listen.sh`

```text
listen.sh: the network side of the Listen app (Library, Radio, Podcasts, Speakers). Started by run.sh.
Sound itself is audio.sh's: this helper only appends lines to PALM/Audio/request ("radio <url> <name>", or
"episode <seconds> <url> <title>|<podcast>" once audio.sh knows that line, see canresume below) and reads PALM/Audio/now.
Library and Speakers need nothing here: the app talks to audio.sh and mpd.sh directly.

The app writes lines to PALM/Listen/request:
  find name|country|language|tag <words>   radio-browser.info -> found ("url|name|info|uuid"), found.q (what was asked)
  rplay found|fav <i>        play station <i> of found, or of your stations (PALM/Audio/stations);
                             radio-browser.info counts the click (/json/url/<uuid>), as its rules ask
  add <feed address>         subscribe to a podcast
  search <words>             find podcasts (gpodder.net directory; only while PALM/Listen/dirsearch exists) -> podfound
  books <words>              find audiobooks on LibriVox (public domain; title, else author) -> podfound; a book is a podcast feed whose
                             chapters are its episodes (it keeps your place like any podcast)
  sub <i>                    subscribe to podcast <i> of podfound
  unsub <id> | open <id>     stop a subscription | the episodes of a podcast -> episodes
  refresh [<id>]             fetch the feeds again
  play <id> <i>              play episode <i> of a podcast, from where you stopped
  played|unplayed <id> <i>   mark an episode;   allplayed <id>   every episode of it
  stop                       stop what plays (the position is kept)
  skip <+-seconds>           jump in the episode that plays (needs canresume)
  sleep <minutes>|off        stop playing after a while -> sleep ("<unix end>")
  sync                       sync with Nextcloud now (GPodderSync), when PALM/Listen/sync says "on"
and reads: status ("ok ...", "busy ...", "error: ...", "setup ..."), podcasts ("id|new|unplayed|count|newest|fetched|title"),
episodes ("#pod id", "#title t", then "pub|secs|pos|played|new|title"), podfound ("title|info"), acct ("name|host" of the
Nextcloud account used for "podcasts"), synced ("<unix>|<what>"), canresume and cansearch (there when possible).
Times are unix seconds, UTC. Texts for Palm OS are Windows-1252. Everything else (pod/) is UTF-8.

Podcast data in PALM/Listen/pod: subs ("id<TAB>feed<TAB>title<TAB>seen<TAB>fetched"), <id>.eps (listen.lua feed),
pos ("key<TAB>position<TAB>total<TAB>played<TAB>changed"), subchg ("+feed"/"-feed" not yet synced), acts (episode actions
not yet synced), since_s and since_a (GPodderSync's timestamps).
The Nextcloud account is the one of the Accounts app used for "podcasts" (kind nextcloud, an app password). The password
never goes on a command line or into a log: curl reads it from a file of mode 600 in /tmp that is removed at once.
Runs on while the screen is locked (no PAUSE_LOCKED): that is when people listen.
Tests: LISTEN_DIR, LISTEN_AUDIO (the two PALM folders), LISTEN_RB (radio-browser base URL, no server lookup),
       LISTEN_GPDIR (gpodder.net base URL), LISTEN_CONF (the account file), LISTEN_AUDIOSH, LISTEN_ONCE=1 (one turn),
       LISTEN_GRACE (seconds before a missing episode counts as stopped).
```

## mpd.sh

`pumpkinos-kindle/mpd.sh`

```text
mpd.sh: network side of Listen's Speakers view, a remote for MPD (Music Player Daemon). Started by run.sh; works
only while that view is open (PALM/Music/active: the folder keeps the name of the app Music, which Listen replaced)
and /mnt/us/mpd.conf exists:
  MPD_HOST=192.168.1.20      MPD_PORT=6600 (optional)      MPD_PASS=... (optional)
Every 3 seconds it writes PALM/Music/now ("key: value" lines from MPD's status and currentsong, Windows-1252)
and, when the queue changed, PALM/Music/queue ("pos|title|artist|seconds" lines).
The app's commands come as PALM/Music/request lines: pause, play, next, previous, volume <0-100>, playpos <n>.
```

## pdftext.lua

`pumpkinos-kindle/pdftext.lua`

```text
pdftext.lua: the text of a PDF for the Reader (books.sh). No library: the file is read as it is.
  lua pdftext.lua FILE [TITLEFILE]      the text on stdout (UTF-8, paragraphs separated by a blank line)
  exit status: 0 text, 1 unreadable, 2 protected (encrypted), 3 no text in it (a scan, only pictures)
What it does: finds every object (also those inside object streams), follows Root > Pages > Kids for the page order,
inflates the content streams (FlateDecode, with gzip, which is on the Kindle and on the Mac), reads the text operators
(Tj TJ ' " Td TD T* Tm) and turns the character codes into Unicode with each font's ToUnicode table, or as Windows-1252 when
there is none. Lines of one paragraph are joined and words broken by a hyphen at the end of a line are put together again.
What it cannot do: scanned pages (pictures), text in fonts without ToUnicode and with an odd encoding (it reads wrong),
columns (read in the order the file draws them), protected files. A best effort, for reading, not for copying a layout.
```

## videotext.lua

`pumpkinos-kindle/videotext.lua`

```text
videotext.lua: one teletext page as a 40x24 grid for the Videotext app (apps/Videotext), from ORF's text page,
from the community scraper's station file, or made here from the weather and departures files.
  lua videotext.lua orf  page.html  STATION PAGE SUB STAMP
  lua videotext.lua snap file.ndjson STATION PAGE SUB
  lua videotext.lua hr   page.html  PAGE SUB STAMP    (HR's own web teletext)
  lua videotext.lua feed DIR STATION PAGE STAMP       (pages made from the news feeds in DIR: BBC, ABC, RNZ, Japan Times)
  lua videotext.lua srf|rtve file PAGE SUB STAMP      (SRF's raw teletext, RTVE's web pages)
  lua videotext.lua ct   all.json PAGE SUB STAMP      (CT's file with every page)
  lua videotext.lua toc  file.ndjson STATION SUB     (contents of a station file)
  lua videotext.lua sources STATION                  (where the pages come from)
  lua videotext.lua own  APPCARD    PAGE              (APPCARD: the folder that holds Weather/ and Departures/)
Output: "station page sub prev next nextsub stamp", then for each of the 24 rows a line of 40 characters and a line
of 40 attributes. Characters are Windows-1252; a block graphic is '0' + its mask (bit 0 top left, 1 top right, 2 middle
left, 3 middle right, 4 bottom left, 5 bottom right). Attributes: t text, i text on black, m graphic, n graphic on black.
```

## videotext.sh

`pumpkinos-kindle/videotext.sh`

```text
videotext.sh: the pages for the Videotext app. Waits for its requests (PALM/Videotext/request: "station page sub n")
and writes PALM/Videotext/page (videotext.lua) and status ("ok n" or "error n: why"). ORF is read live from
text.orf.at, one page per request; ARD, HR, NOS (Netherlands) and SVT (Sweden, via texttv.nu) likewise from their
web teletext; also SRF (Switzerland, raw teletext), CT (Czechia, one file) and RTVE (Spain). WDR, NDR, SWR and SR come from the community scraper
github.com/defgsus/teletext-archive-YEAR (a few times a day, no licence stated); a station's file is kept, and fetched
again when the server has a newer one. BBC has
no teletext any more: its pages are made from the BBC's news feeds, fetched again after a minute. Without a connection the kept files and pages
are shown. ABC (Australia), RNZ (New Zealand) and the Japan Times are made from news feeds like the BBC's. No account,
nothing sent but the page number.
```

## web.lua

`pumpkinos-kindle/web.lua`

```text
web.lua: a web page cut down to its article for the Web app (apps/Web), which draws it with apps/khtml.h. No script is
run. Text that a script-built page embeds for search engines (JSON-LD articleBody, <noscript>, the description) is used
when the page itself has next to none.
  lua web.lua address WORDS         the address for what was typed: an address, or a search for the words
  lua web.lua page FILE URL TYPE    the title (Windows-1252), the address, then the article as small UTF-8 HTML
```

## web.sh

`pumpkinos-kindle/web.sh`

```text
web.sh: the pages for the Web app, a small reading browser. Waits for its request (PALM/Web/request: a number, a tab,
then an address or search words), fetches the page over http or https and writes it cut down to the article
(web.lua) to PALM/Web/page, with status "ok n" or "error n: why". No cookies, no scripts, nothing kept but that page.
Words that are not an address are searched at lite.duckduckgo.com.
```

## wiki.lua

`pumpkinos-kindle/wiki.lua`

```text
wiki.lua: a Wikipedia or Wikivoyage API answer (JSON on stdin) -> what the Wiki app reads (Windows-1252).
usage: lua wiki.lua find|page|meta "site lang"     (or utf8: Windows-1252 text on stdin -> UTF-8)
  find: "#site lang", then "title<TAB>snippet" a line
  page: the title, "site lang", then the article; a heading is a line starting with byte 1
  meta: "c<TAB>category" and "l<TAB>linked article" lines, and "q<TAB>Q123" (the Wikidata item: the same thing in every language)
  facts (action=parse, section 0): "f<TAB>label<TAB>value" lines from the article's infobox (Type, Place of origin, ...)
Lua 5.1 (the Kindle's). The JSON reader is the one of departures.lua.
```

## wiki.sh

`pumpkinos-kindle/wiki.sh`

```text
Wiki: fetches Wikipedia and Wikivoyage for the Wiki app (PALM/Wiki). Every article read is kept, so it can be
read again without a network; the oldest go when there are more than 40 (articles of a pack do not count and stay).
Requests, one a line:
  find<TAB>site<TAB>lang<TAB>words      -> found
  get<TAB>site<TAB>lang<TAB>title       -> art/<n>.txt, listed in "list", its number in "latest"
  remove<TAB>n
  related<TAB>n                          -> related, "related" in status: the kept articles that share a category with
                                           article n or link to it or from it (art/<n>.meta holds an article's
                                           categories and links, fetched with it)
  pack<TAB>NAME<TAB>en|de|both           -> keeps the Wikipedia articles listed in NAME-en.txt / NAME-de.txt (next to
                                           this script; NAME: survival) one a turn, as "get" keeps them, over Wi-Fi
                                           only. Kept ones are skipped (never fetched again), so starting again goes
                                           on where it stopped. State in packstatus (not status: the Wiki app's own
                                           requests are served between two articles):
                                             busy pack N/M, done pack M NEW HAD FAILED, stopped pack N/M NEW HAD FAILED,
                                             error: why
                                           packfail: "lang<TAB>title<TAB>why" of the titles that did not come;
                                           pack: "n<TAB>lang<TAB>title asked for" of the kept articles of the pack
                                           (they do not count against the 40 and stay until removed by hand);
                                           packinfo: "NAME lang count" of the lists there are.
  pack<TAB>stop                          -> the pack stops after the article it is fetching
  load<TAB>n                             -> art/<n>.txt is there (decrypted into RAM if it was out), its number in
                                           "latest", status "ok" (or "error: ..."): the Wiki app asks so for a kept
                                           article it cannot find
With encryption on (pumpkin/vault.enc) and a Wiki app that asks with "load" (it writes PALM/Wiki/ondemand), the texts of
the kept articles (art/<n>.txt) do not stay in the RAM copy: each is encrypted into pumpkin/private/wiki/<n>.a on the
drive (padded to 4 KiB, a random key of its own in PALM/Wiki/.key, so a new passphrase changes nothing), and only the
last WIKI_CACHE (4) opened stay decrypted in RAM ("load" brings one back). list, pack, sizes (n<TAB>bytes of the text,
for Offgrid's Library) and art/<n>.meta stay in the RAM copy (small; Knowledge and "related" read them). See
docs/ENCRYPTION.md. "sh wiki.sh restore VFS" (vault.sh, turning encryption off) decrypts them all back into VFS.
Tests: WIKI_PALM (the PALM folder), WIKI_API (a stand-in for https://LANG.SITE.org/w/api.php: WIKI_API/LANG.SITE/api.php),
       WIKI_WIFI (1, 0, or @FILE: as FILE says), WIKI_ONCE=1 (one turn), WIKI_LOG, WIKI_PACKS (where the lists are),
       WIKI_PACKPAUSE (seconds between two articles of a pack, default 1, plus the turn's 1);
       encrypted: WIKI_VAULT (vault.enc), WIKI_STORE (pumpkin/private/wiki), WIKI_VB (bin/vault), WIKI_SEALED (the
       vault's "sealed" mark), WIKI_NOWAIT=1 (do not wait for the key to be saved), WIKI_CACHE.
```

## tools/audio/build-ffmpeg.sh

`tools/audio/build-ffmpeg.sh`

```text
The ffmpeg that audio.sh downloads as ffmpeg2: decoders for music, volume and tone filters, raw PCM out.
Static (musl) for the Kindle's armv7, cross-compiled with zig. Needs zig in $ZIGENV (./setup.sh), make, curl.
  sh tools/audio/build-ffmpeg.sh [workdir]   -> <workdir>/ffmpeg2-armhf.gz
```

## tools/audio_index_test.sh

`tools/audio_index_test.sh`

```text
audio.sh's Nextcloud folder listing and index, with a stand-in curl. Run as: sh tools/audio_index_test.sh
```

## tools/audiotest.sh

`tools/audiotest.sh`

```text
audiotest.sh: can this Kindle play sound over Bluetooth? The firmware's GStreamer has only a few elements, so
raw sound (16-bit stereo, 44.1 kHz) goes straight into mixersink. Connect headphones in Kindle Settings first.
The result is also in /mnt/us/audiotest.txt.
```

## tools/dictbuild/build.sh

`tools/dictbuild/build.sh`

Builds the dictionary converter for the Kindle.

## tools/dictbuild/dictbuild.c

`tools/dictbuild/dictbuild.c`

```text
dictbuild: a dictd dictionary (FreeDict's .dictd.tar.xz) made into a Dict pack on the Kindle itself; nothing of the
dictionary is ever uploaded by us. Static, libc only; built for the Kindle by build.sh. Started by
pumpkinos-kindle/dict.sh ("get <id>"). Pack format and protocols: docs/DICT.md.

  curl ... | dictbuild unpack WORKDIR [--sha512 HEX]
                                                 the .tar.xz from stdin: its .index, .dict.dz (or .dict) and COPYING
                                                 into WORKDIR (made if missing, flat, nothing else is written); with
                                                 --sha512 the whole download must have that sum (FreeDict's own)
  dictbuild build WORKDIR OUTDIR [--name NAME] [--progress FILE] [--drop-input]
                                                 the pack from those files into OUTDIR (must not exist yet);
                                                 --drop-input deletes the .index and .dict.dz once read (less room)
  dictbuild look PACKDIR WORD                    the entry of WORD as the app finds it (tests)
  dictbuild prefix PACKDIR TEXT [N]              how many headwords start with TEXT, and the first N (tests)
  dictbuild unxz < a.xz > a  |  dictbuild gunzip < a.gz > a     the two decoders on their own (tests)

No library: the xz (LZMA2) and gzip (deflate) decoders are here, so the Kindle needs neither xz nor a tar that
knows -J. A broken or cut download (CRC-64 of xz, CRC-32 and length of gzip, an archive without its end) gives
exit status 1 and nothing written in OUTDIR; WORKDIR is the caller's to delete.

Memory: unpack about 9 MB (the 8 MiB window of LZMA2); build about 1.1 times the text it keeps plus 25 bytes a
headword (English-German: 460 000 headwords, see docs/DICT.md for the measured peak). The .dict.dz and .index
are mapped, not read.
```

## tools/dictbuild/test/make_fixture.py

`tools/dictbuild/test/make_fixture.py`

```text
make_fixture.py: writes tst-eng.dict and tst-eng.index (a tiny made-up dictd pair in the shape of FreeDict's
eng-deu) from entries.txt. Entries there are separated by lines "%%"; a line "@keys a|b" before an entry gives extra
index keys (as dictd lists an entry under every form). The index keys are folded the way dictfmt does it:
lowercase, everything but letters, digits and spaces dropped, accents kept. Run: python3 make_fixture.py (in this folder).
```

## tools/dictbuild/verify.py

`tools/dictbuild/verify.py`

```text
verify.py: checks entries of a Dict pack against the dictd source, with the rules of docs/DICT.md written a second
time here, independent of dictbuild.c (only the pack's reading goes through "dictbuild look").
  python3 verify.py DICTDIR PACKDIR DICTBUILD WORD...
DICTDIR holds <x>.index and <x>.dict (plain) or <x>.dict.dz. Prints one line per word, exit status 1 if one differs.
```
