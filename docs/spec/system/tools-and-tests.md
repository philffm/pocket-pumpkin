# Tools and tests

Host tests, mock servers and generators.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## apps/Graffiti/test/run.sh

`apps/Graffiti/test/run.sh`

```text
Feeds every stroke in ../glyphs.h through PumpkinOS's own recognizer (libpumpkin/grail.c) and checks the character.
usage: sh run.sh /path/to/PumpkinOS/src      (needs a C compiler; nothing is installed or written outside this folder)
```

## tools/accounts_fake_server.py

`tools/accounts_fake_server.py`

```text
A fake server for testing accounts.sh: made-up user "anna" with password "secret" (nothing real).
Answers like a Nextcloud (files, calendars, address books, Notes), like a plain CalDAV/CardDAV server (well-known,
principal, home sets), like a WebDAV folder, and like an S3 bucket (checks only that the request is signed).
   python3 tools/accounts_fake_server.py 8931
```

## tools/accounts_helper_test.sh

`tools/accounts_helper_test.sh`

```text
test of pumpkinos-kindle/accounts.sh against the fake server (made-up account anna/secret), in a temp folder
  sh tools/accounts_helper_test.sh
```

## tools/accounts_test.sh

`tools/accounts_test.sh`

```text
test of the accounts part of pumpkinos-kindle/syncconf.sh, with made-up accounts in a temp folder
  sh tools/accounts_test.sh pumpkinos-kindle/syncconf.sh
```

## tools/apps_public.sh

`tools/apps_public.sh`

```text
apps_public.sh: the list of public app databases for "Apps on the drive" (APPS_PUBLIC in pumpkinos-kindle/vault/vault.sh,
docs/ENCRYPTION.md). Prints the folder name PumpkinOS gives each app database (StoEscapeName: the name from the first
32 bytes of the .prc, see vault_prc_esc) for every .prc of type 'appl' that anybody can get: the base package
(vfs/app_install and bundled/ in dist/pumpkin-kindle-armhf.tar.gz) and Shelf's store/apps. Sorted, one line.
  sh tools/apps_public.sh            print the list
  sh tools/apps_public.sh FILE...    only these .prc files
After a new app in store/apps or the package: paste the line into APPS_PUBLIC (tools/vault_apps_test.sh checks it).
```

## tools/books_cache_test.sh

`tools/books_cache_test.sh`

```text
books_cache_test.sh: Reader's book list (books.sh list, with its cache PALM/Reader/.listcache) must give the same
PALM/Reader/books and index, byte for byte, as the one-book-at-a-time list of 0.114 (commit 4ec4e45): cold, warm and
after changes (a book added, removed, touched; our place written; KOReader's notes changed; a title kept; the UTF-8
mode switched; a broken cache). Opening an EPUB and a TXT must give the same book, pieces and marks as before.
A fake documents tree: EPUBs (real little ones), TXT, HTML, PDF (not listed), names with spaces, | _ ' and umlauts,
KOReader notes beside the books and in koreader/docsettings, broken and compiled ones.
  sh tools/books_cache_test.sh                 the Mac's sh (or SH=dash, SH="busybox sh")
  BOOKS_TEST_BUSYBOX=1 sh tools/books_cache_test.sh   every tool busybox has comes from busybox (as on the Kindle)
  BENCH=300 sh tools/books_cache_test.sh       also times old and new with 300 books (this computer, not a Kindle)
  BOOKS_REF=dir                                the old books.sh, books.lua, private.sh (else taken from git)
needs python3 (makes the tree) and a Lua 5.1 (lua5.1 or luajit; the Kindle has 5.1).
```

## tools/books_covers_test.sh

`tools/books_covers_test.sh`

```text
books_covers_test.sh: the covers for Reader's tiles view (pumpkinos-kindle/books.sh: covers_plan, cover_step, cover_make).
The helper is run as it runs on the Kindle (its main loop, in the background), with a fake documents tree of EPUBs made
here (a zip with a little generated PNG, no download): made-up titles, no real books.
  - a list is answered first, the covers come after it, one at a time, at low priority (nice -n 19: a stand-in for nice
    logs its calls) and never while a request is being handled; an open request waits for one cover at most
  - the cover is the picture called cover*, else one with cover in the name, else the first of 3000 bytes or more
  - covers are made for new books only; a book with no picture, or a picture that cannot be read, gets a .no marker and
    is not tried again; a book that changes is tried again; the cover of a removed book goes with it
  - TXT, HTML and private books get none; 4 bits per pixel (3.1 KB, one 4 KB page of the RAM disk), at most 64 x 96;
    covers made at another size (covers/.v) are made again
  sh tools/books_covers_test.sh                 the Mac's sh (or SH=dash, SH="busybox sh")
  BOOKS_TEST_BUSYBOX=1 sh tools/books_covers_test.sh   every tool busybox has comes from busybox (as on the Kindle)
  MUTATIONS=1 sh tools/books_covers_test.sh     breaks books.sh in five ways, each must make the test fail
needs cc (imgdither is built from tools/imgdither), python3 (the fake books) and a Lua 5.1 (lua5.1 or luajit).
```

## tools/books_get_test.sh

`tools/books_get_test.sh`

```text
books_get_test.sh: Reader's free books (books.sh find and get) against a fake Project Gutenberg on this computer.
Needs python3, curl, lua. Run from the repo: sh tools/books_get_test.sh
```

## tools/books_opds_test.sh

`tools/books_opds_test.sh`

```text
books_opds_test.sh: Reader's own catalogues (books.sh opds, opds-search, opds-get) against a fake OPDS server
with a password, on this computer. Needs python3, curl, lua. Run from the repo: sh tools/books_opds_test.sh
```

## tools/build-imgdither.sh

`tools/build-imgdither.sh`

```text
imgdither (the Reader's picture maker) for the Kindle, in the build VM where libkindle is built: compiled with zig,
linked with GNU ld against the Kindle's own libc, like usbask (tools/build-usbask.sh). Needs /tmp/kl/klibc/libc-2.20.so.
  sh tools/build-imgdither.sh tools/imgdither imgdither
```

## tools/build-usbask.sh

`tools/build-usbask.sh`

```text
usbask (the "mount the drive?" dialog, bootui -m) for the Kindle, in the build VM where libkindle is built:
compiled with zig, linked with GNU ld against the Kindle's own libc. Needs /tmp/kl/{inc/fbink.h,
lib/libfbink.so.1,klibc/libc-2.20.so} as buildlibkindle-gnu.sh leaves them.
  sh tools/build-usbask.sh pumpkinos-kindle/bootui usbask
```

## tools/calc_test.c

`tools/calc_test.c`

Host test of the calculator logic.

## tools/calc_test.sh

`tools/calc_test.sh`

```text
The arithmetic of Calc (apps/Calc/calcmath.h) against the C library on this computer: numbers, expressions, units, dates, bases.
  sh tools/calc_test.sh
```

## tools/chat_bitchat_test.py

`tools/chat_bitchat_test.py`

```text
Tests pumpkin-bitchat (the location channels of Chat) against a made-up relay on 127.0.0.1 with its own test
certificate. Signatures are made and checked here with a second implementation of BIP-340. Nothing leaves the machine.
Linux: python3 tools/chat_bitchat_test.py /path/to/pumpkin-bitchat    (needs the openssl program)
```

## tools/chat_matrix_test.py

`tools/chat_matrix_test.py`

```text
Tests the Matrix side of Chat (chat.sh with matrix.lua) against a made-up homeserver on 127.0.0.1 over TLS.
python3 tools/chat_matrix_test.py    (needs sh, curl, lua and the openssl program)
```

## tools/chat_test.py

`tools/chat_test.py`

```text
Tests pumpkin-chat (the XMPP helper of Chat) against a made-up server on 127.0.0.1 with its own test certificates.
Linux: python3 tools/chat_test.py /path/to/pumpkin-chat    (needs the openssl program)
```

## tools/chess_test.c

`tools/chess_test.c`

```text
chess_test.c: chess.h against the known move counts ("perft") and a few games. cc -O2 tools/chess_test.c -o /tmp/ct && /tmp/ct
```

## tools/desk/desk.py

`tools/desk/desk.py`

```text
The Mac side of the Kindle's Desk app: collects a short status and sends it over SSH. See README.md.
```

## tools/desk/test_desk.py

`tools/desk/test_desk.py`

```text
Tests for desk.py and pumpkinos-kindle/desk.sh. Everything here is made up.
```

## tools/desksign_test.sh

`tools/desksign_test.sh`

```text
apps/desksign.h: free or busy from a day's appointments
```

## tools/device-report.sh

`tools/device-report.sh`

```text
Facts about an e-reader, for a compatibility report (docs/COMPATIBILITY.md). Only reads; writes nothing.
Run it on the device:  sh device-report.sh
It prints no serial number and no network names. Input device names can include the name of a paired Bluetooth
device: look through the output before you post it.
```

## tools/device_test.sh

`tools/device_test.sh`

```text
device.sh (pumpkinos-kindle) on made-up devices: a fake /sys, /proc and /etc under DEV_ROOT, a stand-in lipc-get-prop.
Which model is chosen and how, the DEV_* values, PALM/System/caps, PALM/System/hardware (no serial, no address, no
Bluetooth device name), run.sh's way of taking the values, and the helpers' old values when there is no device.sh.
Run: sh tools/device_test.sh   (SH=dash or SH="busybox sh" picks the shell device.sh runs under)
```

## tools/dict_entry_test.sh

`tools/dict_entry_test.sh`

```text
Dict's openEntry (apps/Dict/dict.c) on the host, under AddressSanitizer: its toShow and openEntry are cut out of
dict.c as they are and built with small stand-ins for the Palm calls. Crafted pack entries: a normal one (laid out as
before), '=' sense lines that repeat a stale pronunciation, a run of "Y" lines, a huge "M" count. None may write
past etext; the long ones end with "...". Needs a C compiler with -fsanitize=address (CC, default cc).
Run: sh tools/dict_entry_test.sh
```

## tools/dict_test.sh

`tools/dict_test.sh`

```text
Dict: tools/dictbuild (its xz, tar and gzip decoders, the pack it builds) and pumpkinos-kindle/dict.sh (the catalog,
downloads streamed into dictbuild, checks, stop, removal), against tools/maps-mock/mock.py (a local web server) and
a tiny made-up dictd pair (tools/dictbuild/test, made by make_fixture.py). One turn per step (DICT_ONCE), Wi-Fi
faked with DICT_WIFI, room and memory with DICT_FREEKB / DICT_MEMKB.
Needs python3, curl, xz, gzip, tar and a C compiler (CC, default cc). Run: sh tools/dict_test.sh
(SH="busybox sh" or SH=dash for the helper). DICT_REAL=<dir with FreeDict's eng-deu.index and eng-deu.dict.dz or
eng-deu.dict> also builds the real English-German pack and checks 20 entries against the source; DICT_BIN=<a
dictbuild> uses that one for it (e.g. the ARM build under qemu-arm-static: DICT_BIN="qemu-arm-static dictbuild").
```

## tools/familybook.py

`tools/familybook.py`

```text
Writes the family book for Reader: docs/familybook/Tell_Me_More.md (English) and Erzaehl_mir_mehr.md (German).
100 questions in 10 chapters; "___" alone on a line is an answer line (Reader: tap it and write).
  python3 tools/familybook.py
```

## tools/findmy_where.py

`tools/findmy_where.py`

```text
Where was my Kindle last seen? For the Beacon app (apps/Beacon).

usage: findmy_where.py [folder]     folder: where accessory.json is (default: the current one)

Needs FindMy.py (pip install findmy; Python 3.10 to 3.14). Asks for your Apple Account and the two-factor code
once; the password is not saved. The folder then holds account.json (the sign-in), anisette.bin (Apple's library,
fetched by FindMy.py on the first run) and accessory.state.json. All are private: they stay readable by you only.
```

## tools/fonts/emoji_noto.py

`tools/fonts/emoji_noto.py`

```text
The emoji page of the Unicode plug-in, drawn from Noto Emoji (monochrome, SIL OFL; not in the repo).

usage: emoji_noto.py NotoEmoji.woff2 EMOJI.LUA DST WORKDIR [CHROME]

Takes every code point that emoji.lua knows (its set(...) lines), draws each with Chrome at a large size, shrinks it to
16x16 (and 8x8) and keeps it if it comes out dark enough. Writes DST/unscii_8_E0_{high,low}.txt (and E1... if more than 256),
the U+E000.. order into DST/emoji_pic.lua (code point -> index) for emoji.lua, and WORKDIR/preview.png.
```

## tools/fonts/emoji_page.py

`tools/fonts/emoji_page.py`

```text
The emoji page of the Unicode plug-in: a few pixel pictures at U+E000.. (private use), written as a page font
(unscii_8_E0_high.txt 16x16 at 144 dpi, unscii_8_E0_low.txt 8x8 at 72 dpi) like the Unscii pages.
mail.lua writes these characters for the emoji in emoji.lua's PIC table when the app shows UTF-8.

usage: emoji_page.py DST [ASCENT]
```

## tools/fonts/gen_rcp.py

`tools/fonts/gen_rcp.py`

```text
Make the resource.rcp of the Unicode plug-in from page files.

usage: gen_rcp.py DIR PAGE...   (PAGE = two hex digits: the high byte of the characters, e.g. 04 = Cyrillic)

DIR holds, for every page, <prefix>_XX_low.txt (72 dpi) and <prefix>_XX_high.txt (144 dpi), in the font text format
of PumpkinOS's pilrc (the Unscii pages in PumpkinOS's src/unscii are in it; hex2pages.py makes the same from a
GNU Unifont .hex). Pages that are missing are left out. Prints the rcp.
```

## tools/fonts/hex2pages.py

`tools/fonts/hex2pages.py`

```text
Make page fonts of the Unicode plug-in from a GNU Unifont .hex file.

usage: hex2pages.py UNIFONT.hex DST PAGE...      (PAGE = two hex digits, the high byte of the characters: 30 = kana, 4e..9f = Han)

Writes DST/unscii_8_XX_high.txt (16 rows, 144 dpi, the Unifont pixels as they are: 8 or 16 wide) and DST/unscii_8_XX_low.txt
(8 rows, 72 dpi: every 2x2 block becomes one pixel if two of its four are set), in the font text format of pilrc, the same
names as the Unscii pages so that gen_rcp.py makes the resource file. Characters the .hex has no picture for are left out
(an app shows them as a blank). The ascent is 14 and the descent 2 for 16 rows, so the glyphs sit on the Latin baseline.
```

## tools/fonts/scale_pages.py

`tools/fonts/scale_pages.py`

```text
Scale Unscii pages (font text format) for the Kindle: unscii_8_XX_{low,high}.txt are 8x8 pixels at 144 dpi, which is
tiny next to the Kindle's text. Writes SRC's pages to DST with the 144 dpi font enlarged SCALE times (pixels doubled)
and PAD blank rows on top (so the baseline meets the Latin font's), and the 72 dpi font as the original 8x8.

usage: scale_pages.py SRC DST SCALE PAD PAGE...
```

## tools/guard_test.sh

`tools/guard_test.sh`

```text
The "one Palm OS at a time" guard of run.sh, run by itself in a scratch folder (Linux, needs /proc, pgrep, pkill).
Do not run it on a machine where Palm OS or helpers of the same names are running.
```

## tools/hfpprobe.sh

`tools/hfpprobe.sh`

```text
Read-only probe: can the Kindle's Bluetooth stack do the headset profile (HFP/HSP, the mic side)?
Changes nothing. Full output also goes to /mnt/us/hfpprobe.txt
```

## tools/iconset/add_icon.py

`tools/iconset/add_icon.py`

```text
add_icon.py NAME CREATOR: adds (or replaces) one icon in apps/Home/iconsets.h in the three styles Line, Tile and Two-tone.

pack.py makes the whole file from the design page; when only one icon is new this draws it the same way (176 px sheet cell, box-reduced
to 44 px, four gray levels) and writes it into the file. Only 'search' is drawn here; add a drawing to DRAW for more.
Usage (from the repository root):  python3 tools/iconset/add_icon.py search Ksrc
Other apps are made from their Classic icon (--bmp): the drawing is cut to its content and scaled to fit; Tile is the same in white on a
black tile; Two-tone fills what the lines enclose with gray. A hand drawing (like search) is better when an icon matters; this one is
consistent and fast, and can be replaced later by adding a drawing to DRAW.
    python3 tools/iconset/add_icon.py games Kgam --bmp apps/Games/icon_large_x2.bmp
```

## tools/iconset/pack.py

`tools/iconset/pack.py`

Packs the icon set into one picture.

## tools/iconset/render_sheets.py

`tools/iconset/render_sheets.py`

Renders preview sheets of the icons.

## tools/imgdither/imgdither.c

`tools/imgdither/imgdither.c`

```text
imgdither: a picture of a book (JPEG, PNG, GIF, BMP ...) made small, gray and dithered for the Reader.
  imgdither IN OUT MAXW MAXH [1|4]
Fits the picture into MAXW x MAXH (never enlarged), averages it down (box filter), stretches the contrast a little
(so a flat scan uses the whole range), then dithers: 1 = black and white by error diffusion (Floyd-Steinberg),
4 = 16 grays. OUT is "KIM1", width and height (16 bit, big endian), bits per pixel and a zero byte, then the rows
as a Palm bitmap wants them (most significant bit first, 1 = black in 1 bit, 0 = white in 4 bits, a row padded to
an even number of bytes). Prints "WIDTH HEIGHT" on success; exit 1: not a picture, 2: too big to try, 3: other error.
No math library is needed. Plain C99.
```

## tools/imgdither/stb_image.h

`tools/imgdither/stb_image.h`

```text
 stb_image - v2.27 - public domain image loader - http://nothings.org/stb
no warranty implied; use at your own risk

Do this:
#define STB_IMAGE_IMPLEMENTATION
before you include this file in *one* C or C++ file to create the implementation.

// i.e. it should look like this:
#include ...
#include ...
#include ...
#define STB_IMAGE_IMPLEMENTATION
#include "stb_image.h"

You can #define STBI_ASSERT(x) before the #include to avoid using assert.h.
And #define STBI_MALLOC, STBI_REALLOC, and STBI_FREE to avoid using malloc,realloc,free


QUICK NOTES:
Primarily of interest to game developers and other people who can
avoid problematic images and only need the trivial interface

JPEG baseline & progressive (12 bpc/arithmetic not supported, same as stock IJG lib)
PNG 1/2/4/8/16-bit-per-channel

TGA (not sure what subset, if a subset)
BMP non-1bpp, non-RLE
PSD (composited view only, no extra channels, 8/16 bit-per-channel)

GIF (*comp always reports as 4-channel)
HDR (radiance rgbE format)
PIC (Softimage PIC)
PNM (PPM and PGM binary only)

Animated GIF still needs a proper API, but here's one way to do it:
http://gist.github.com/urraka/685d9a6340b26b830d49

- decode from memory or through FILE (define STBI_NO_STDIO to remove code)
- decode from arbitrary I/O callbacks
- SIMD acceleration on x86/x64 (SSE2) and ARM (NEON)

Full documentation under "DOCUMENTATION" below.


LICENSE

See end of file for license information.

RECENT REVISION HISTORY:

2.27  (2021-07-11) document stbi_info better, 16-bit PNM support, bug fixes
2.26  (2020-07-13) many minor fixes
2.25  (2020-02-02) fix warnings
2.24  (2020-02-02) fix warnings; thread-local failure_reason and flip_vertically
2.23  (2019-08-11) fix clang static analysis warning
2.22  (2019-03-04) gif fixes, fix warnings
2.21  (2019-02-25) fix typo in comment
2.20  (2019-02-07) support utf8 filenames in Windows; fix warnings and platform ifdefs
2.19  (2018-02-11) fix warning
2.18  (2018-01-30) fix warnings
2.17  (2018-01-29) bugfix, 1-bit BMP, 16-bitness query, fix warnings
2.16  (2017-07-23) all functions have 16-bit variants; optimizations; bugfixes
2.15  (2017-03-18) fix png-1,2,4; all Imagenet JPGs; no runtime SSE detection on GCC
2.14  (2017-03-03) remove deprecated STBI_JPEG_OLD; fixes for Imagenet JPGs
2.13  (2016-12-04) experimental 16-bit API, only for PNG so far; fixes
2.12  (2016-04-02) fix typo in 2.11 PSD fix that caused crashes
2.11  (2016-04-02) 16-bit PNGS; enable SSE2 in non-gcc x64
RGB-format JPEG; remove white matting in PSD;
allocate large structures on the stack;
correct channel count for PNG & BMP
2.10  (2016-01-22) avoid warning introduced in 2.09
2.09  (2016-01-16) 16-bit TGA; comments in PNM files; STBI_REALLOC_SIZED

See end of file for full revision history.


============================    Contributors    =========================

Image formats                          Extensions, features
Sean Barrett (jpeg, png, bmp)          Jetro Lauha (stbi_info)
Nicolas Schulz (hdr, psd)              Martin "SpartanJ" Golini (stbi_info)
Jonathan Dummer (tga)                  James "moose2000" Brown (iPhone PNG)
Jean-Marc Lienher (gif)                Ben "Disch" Wenger (io callbacks)
Tom Seddon (pic)                       Omar Cornut (1/2/4-bit PNG)
Thatcher Ulrich (psd)                  Nicolas Guillemot (vertical flip)
Ken Miller (pgm, ppm)                  Richard Mitton (16-bit PSD)
github:urraka (animated gif)           Junggon Kim (PNM comments)
Christopher Forseth (animated gif)     Daniel Gibson (16-bit TGA)
socks-the-fox (16-bit PNG)
Jeremy Sawicki (handle all ImageNet JPGs)
```

## tools/juke_test.sh

`tools/juke_test.sh`

```text
audio.sh's party jukebox ("party on", "add <id>"), with a fake ffmpeg and gst-launch. Run: sh tools/juke_test.sh
```

## tools/kaivo-mock/make_place.py

`tools/kaivo-mock/make_place.py`

```text
Builds an encrypted Kaivou sync place for the tests of kaivo.sh / kaivo-dec (test data only, all invented).

    python3 make_place.py OUTDIR [--iterations N] [--passphrase TEXT]

OUTDIR gets meta.json and r/<opaque name> files in the extension's format (crypto.lua / syncCrypto.js):
    master  = PBKDF2-HMAC-SHA256(passphrase, salt, iterations)
    encKey  = HKDF-SHA256(master, info "aish-sync-enc-v1"), nameKey = HKDF(master, "aish-sync-name-v1") (empty salt)
    file    = 0x01 | nonce[12] | AES-256-GCM(gzip(JSON)) + tag[16];  name = hex HMAC(nameKey, "type:id")
AES-GCM comes from Python's `cryptography` when it is installed, otherwise from the small pure-Python one below.
The default passphrase is six BIP-39 words; the tests type it as "Ocean-Pilot ..." to check the spelling rule.
The place holds every case kaivo.sh must handle; expected.json says which articles should become files.
```

## tools/kaivo-mock/serve.py

`tools/kaivo-mock/serve.py`

```text
A test server for kaivo.sh: one storage folder served the three ways a Kaivou library is reached (test data only).

    python3 serve.py STORAGE PORT [--no-batch]

STORAGE holds the library folders (STORAGE/kaivo-sync/meta.json, STORAGE/kaivo-sync/r/...).
  byPhil Cloud   GET /v1/cloud/list?prefix=P, GET /v1/cloud/file?path=P, POST /v1/cloud/files (the batch answer of
                 cloud.lua: 4-byte big-endian length, the JSON list, then the bytes); "Authorization: Bearer test-token"
  WebDAV         PROPFIND (Depth 1) and GET under /dav/; Basic auth "reader" / "dav pass/ü"
  S3             GET /s3/<bucket>?list-type=2 (ListObjectsV2, 3 keys a page, continuation tokens) and GET of objects;
                 every request must carry a valid AWS SigV4 signature (key "AKTEST", secret "s3/secret+key", region test-1)
Every request is logged to stderr as one line; a request that brings no or a wrong login gets 401/403.
```

## tools/kaivo-mock/test.sh

`tools/kaivo-mock/test.sh`

```text
The whole path of kaivo.sh against the mock server, for the three stores, and against a place the extension made.
  bash tools/kaivo-mock/test.sh HELPERDIR [EXTPLACE]
HELPERDIR: a copy of kaivo.sh, kaivo.lua, syncconf.sh, pause.sh, lib/, kaivo-dec.c (built here with gcc).
EXTPLACE: optional, the output of the Kaivou repo's koreader/tests/make-place.mjs (snap1, snap2), made by the extension's
own sync engine with the passphrase "orbit lemon tunnel paper river cloud". Test data only.
```

## tools/keep_test.sh

`tools/keep_test.sh`

```text
keep_test.sh: "keep <url> <Folder/Name>" of pumpkinos-kindle/audio.sh: a web address kept offline, so Offline lists and plays it.
  sh tools/keep_test.sh        (or SH="busybox sh" sh tools/keep_test.sh; SRC=<folder> tests another copy of the scripts)
The real audio.sh runs in a temp folder with stubs for lipc and a fake ffmpeg; the files come from
python3 -m http.server on 127.0.0.1. A curl wrapper on the PATH logs every call (no -k, no Nextcloud request).
```

## tools/khtml_test.sh

`tools/khtml_test.sh`

```text
The shared HTML reader (apps/khtml.h) on the computer, under AddressSanitizer: hostile markup as Mail and Web may get
it, then random markup. Palm OS calls are stood in for; nothing is drawn. Needs a C compiler with -fsanitize.
```

## tools/library_test.sh

`tools/library_test.sh`

```text
wiki.sh (pumpkinos-kindle): the packs for Offgrid's Library ("pack<TAB>survival<TAB>en|de|both", "pack<TAB>stop")
and what they change in keeping articles, against tools/wiki-mock/mock.py (a stand-in for the Wikipedia API on
127.0.0.1) with made-up lists. One turn per step (WIKI_ONCE), Wi-Fi faked with WIKI_WIFI.
Needs python3, curl and lua. Run: sh tools/library_test.sh   (SH=dash or SH="busybox sh" for the helper)
```

## tools/listen-mock/mock.py

`tools/listen-mock/mock.py`

```text
A stand-in for the servers listen.sh talks to, for tools/listen_test.sh. All data is invented.

    python3 -I mock.py PORT

  radio-browser.info shape: GET /json/servers, /json/stations/search?name=|country=|language=|tag=, /json/url/<uuid>
  gpodder.net directory:    GET /search.json?q=
  podcast feeds:            GET /feeds/<name>.xml (slow, latin1, atom, big), /feeds/notafeed.xml, /media/<x>.mp3
  GPodderSync (Nextcloud):  /index.php/apps/gpoddersync/subscriptions, subscription_change/create, episode_action,
                            episode_action/create, with HTTP basic auth (user "tester", password "app-pass-123")
  for the test:             GET /mock/state (JSON: clicks, user agents seen, subscriptions, actions),
                            POST /mock/device (JSON {"add":[], "remove":[], "actions":[]}: another device syncs)
```

## tools/listen_test.sh

`tools/listen_test.sh`

```text
listen.sh (pumpkinos-kindle): radio-browser.info search and play, podcasts from feeds, positions, sleep timer and the
Nextcloud sync (GPodderSync), against tools/listen-mock/mock.py (invented data). One turn per step (LISTEN_ONCE).
Needs python3, curl and lua (5.1, as on the Kindle). Run: sh tools/listen_test.sh   (SH="busybox sh" to use busybox)
```

## tools/mailtest/fake_mail_server.py

`tools/mailtest/fake_mail_server.py`

```text
A small IMAP and SMTP server for testing pumpkinos-kindle/mail.sh with curl. No TLS (use MAIL_TLS=none), one user, in memory.
  fake_mail_server.py [--imap 1143] [--smtp 1025] [--user test --password secret] [--dir mails]
Mails in --dir (*.eml, in name order) are the Inbox; folders Sent, Drafts, Archive, Trash start empty. Mail sent by SMTP lands in
<dir>/_sent/ as a file and is appended to nothing (the client does that with APPEND). Test only: it knows what curl asks.
```

## tools/mailtest/mail_account_test.sh

`tools/mailtest/mail_account_test.sh`

```text
mail_account_test.sh: mail.sh against the fake IMAP/SMTP server, the way the app uses it since 0.84: the account lands in accounts/
(not in /mnt/us/mail.conf), the password only in mode-600 files, sign out removes it. Test data only. Needs python3 and curl.
```

## tools/mainhattan_art/chars.py

`tools/mainhattan_art/chars.py`

Draws the characters of the Mainhattan game.

## tools/mainhattan_art/gen_art.py

`tools/mainhattan_art/gen_art.py`

```text
gen_art.py: draws the 1-bit pictures of Mainhattan (the six characters, the nine goods) and writes apps/Mainhattan/art.h.
Each picture is a list of runs: w, h, then per row the number of black runs and (x, length) pairs. Pure Python, no libraries.
  python3 tools/mainhattan_art/gen_art.py
```

## tools/mainhattan_art/lib.py

`tools/mainhattan_art/lib.py`

Small drawing library for the Mainhattan art.

## tools/mainhattan_art/scenes.py

`tools/mainhattan_art/scenes.py`

Draws the scenes of the Mainhattan game.

## tools/mapbuild_test.sh

`tools/mapbuild_test.sh`

```text
mapbuild (tools/mapbuild): the same pack as tools/osmpack/osmpack.py + graph.py make from the same extract, and no pack
from a cut, broken or unsorted one. The extract is tools/mapbuild/test.osm (made up: streets, a cycleway one way, a lake
from a relation, a loop, a way cut at the edge, names with &amp; and umlauts ...). With MAPBUILD_OSM=REGION.osm.gz also a
real one (Frankfurt: a minute for mapbuild, two for Python and about 1 GB of memory for it).
graph.py puts nodes of the same 10 m cell in Python's set order; mapbuild by node: the graph is compared byte for byte
with graph.py so changed (sorted(sorted(used), key=z)), and segment by segment with graph.py as it is.
Needs python3, gzip and a C compiler (CC, default cc). Run: sh tools/mapbuild_test.sh
```

## tools/maps-mock/mock.py

`tools/maps-mock/mock.py`

```text
A stand-in for GitHub in tools/maps_test.sh: serves the files of DIR on 127.0.0.1:PORT.
  /<name>        the file
  /half/<name>   the file's full Content-Length, then only half of it, then the connection closes
  /slow/<name>   half of it, then nothing for a long while (a download that stalls)
  /drip/<name>   all of it, in ten pieces 0.4 s apart (a download that takes a few seconds)
HEAD gives the headers only (maps.sh asks the size of an extract that way).
Run: python3 -I mock.py PORT DIR
```

## tools/maps_test.sh

`tools/maps_test.sh`

```text
maps.sh (pumpkinos-kindle): the map catalog, downloads, checks and removal for Offgrid, against tools/maps-mock/mock.py
(a local web server) and made-up packs. One turn per step (MAPS_ONCE), Wi-Fi faked with MAPS_WIFI.
Then maps built on the Kindle ("osm" lines, "build"): tools/mapbuild/test.osm served as an .osm.gz and streamed
through gzip into tools/mapbuild compiled for this computer (CC, default cc), never saved; room and memory faked with
MAPS_FREEKB and MAPS_MEMKB (room also with a made-up df), Wi-Fi going away with MAPS_WIFI=@FILE.
Needs python3, curl, gzip and a C compiler. Run: sh tools/maps_test.sh   (SH="busybox sh" or SH=dash for the helper)
```

## tools/md_test.sh

`tools/md_test.sh`

```text
Markdown in Reader: books.lua md turns a .md file into Reader text (byte 1 heading, byte 5 link line, byte 6 note).
  sh tools/md_test.sh        (needs luajit or lua5.1; the Kindle's Lua is 5.1)
```

## tools/net_test.sh

`tools/net_test.sh`

```text
The line network of Transit (departures.lua, mode "net") on a small made-up answer. usage: sh tools/net_test.sh
```

## tools/offgrid_test.sh

`tools/offgrid_test.sh`

```text
offgrid.sh (pumpkinos-kindle): safety timer and barometer while the Offgrid app is closed. One turn per step (OGONCE)
on a made-up clock (OGNOW) and a made-up PALM folder. Run: sh tools/offgrid_test.sh  (SH=busybox sh to use busybox)
```

## tools/otgprobe.sh

`tools/otgprobe.sh`

```text
Read-only probe: can the Kindle's USB-C port be switched to host mode (for a USB headset)? Changes nothing.
```

## tools/pdftext_test.sh

`tools/pdftext_test.sh`

```text
pdftext_test.sh: pdftext.lua (the PDF text for Reader) on PDFs made here: plain text, an object-stream copy, no text, garbage.
Needs luajit or lua, cupsfilter (macOS) and optionally qpdf. Run from the repository root.
```

## tools/phone/build-baresip.sh

`tools/phone/build-baresip.sh`

```text
Builds store/bin/baresip2-armhf.gz, the SIP program behind the Phone app: a static armv7 (musl) binary.
Run on Linux with cmake, autoconf, automake, libtool, curl and zig ("pip install ziglang" in ~/zigenv):
  tools/phone/build-baresip.sh [work folder, default ~/voip]      -> <work folder>/baresip2-armhf.gz
```

## tools/pixelstyle_test.sh

`tools/pixelstyle_test.sh`

```text
The choice of the pixel grid at start (docs/SHARP.md): runs the real start scripts, pumpkin_kindle.lua and
pumpkin_sim.lua, under a desktop Lua with pit, libkindle and libos stubbed, in a folder with made-up PALM files,
and checks what they hand to pumpkin.start. Needs lua 5.3 or later (the scripts use //). sh tools/pixelstyle_test.sh
```

## tools/places_test.sh

`tools/places_test.sh`

```text
The places file of an Offgrid map pack (tools/osmpack/osmpack.py: kinds, short tags, what is left out, the format) on a
small made-up mountain valley with every kind of place, and that make_catalog.py puts the file into the pack's tarball.
Needs python3. Run: sh tools/places_test.sh   (under dash or busybox: SH is not used, the script itself is plain sh)
```

## tools/power_test.sh

`tools/power_test.sh`

```text
power.sh and quiet.sh with a stand-in lipc-set-prop / lipc-get-prop (the radio state lives in a file):
Wi-Fi off while locked by mode, back on at unlock, not while playing; flight mode (PALM/flightmode) with Bluetooth
remembered; the heal at start and exit (power.sh heal). Run as: sh tools/power_test.sh  (SH=dash or "busybox sh"
picks the shell the scripts run under)
```

## tools/ratetest.sh

`tools/ratetest.sh`

```text
ratetest.sh: plays 8 seconds of one of your songs twice, at 44.1 kHz and at 48 kHz, to hear which one sounds right.
Stop the music in Palm OS first (Listen > Menu > Stop).
```

## tools/route_test.sh

`tools/route_test.sh`

```text
Bike routes for Offgrid: tools/osmpack/graph.py (which ways, one way streets), tools/route/route.c (the shortest allowed way)
and pumpkinos-kindle/route.sh (the app's requests), on a small made-up street grid.
Needs python3 and a C compiler (CC, default cc). Run: sh tools/route_test.sh   (SH="busybox sh" or SH=dash for the helper)

  lat 50.0030  D0 ---- D1 ---- D2 ---- D3 ---- D4    one way, west only (oneway=-1)
               |       |                       |
  lat 50.0020  C0 -->- C1 -->- C2 -->- C3 -->- C4    one way, east only;  C1-B1 motorway, C3-D3 service access=private
               |       |               |       |                          B3-C3 footway (no bicycle)
  lat 50.0010  B0 ---- B1 ---- B2 ---- B3 ---- B4    oneway=yes + oneway:bicycle=no (both ways by bike)
               |    /          |       |       |     A2-B2 steps, A3-B3 footway bicycle=yes, A0-B1 residential surface=sand
  lat 50.0000  A0 ---- A1 ---- A2 ---- A3 ---- A4    two way;  A1-D1 primary bridge over B and C (no shared node)
  lon 8.000 to 8.004 (71.5 m apart); rows 111.2 m apart. Columns 0 and 4 are two way streets.
```

## tools/scoprobe.sh

`tools/scoprobe.sh`

```text
Read-only probe: where would a Bluetooth headset's voice (SCO) go on this Kindle: to the CPU (HCI)
or to the chip's PCM pins? Changes nothing. Full output also goes to /mnt/us/scoprobe.txt
```

## tools/services_test.sh

`tools/services_test.sh`

```text
services_test.sh: the old per-service files (mail, sip, mastodon ...) become accounts, and only those are named for wiping. Test data only.
```

## tools/shelf_stale_test.sh

`tools/shelf_stale_test.sh`

```text
test of shelf.sh "unstale": database folders Palm OS no longer knows are moved aside, never deleted
  sh tools/shelf_stale_test.sh
Runs the helper in a temp folder (no network: nothing but "unstale" is asked, and the update check is off).
```

## tools/spec_areas.py

`tools/spec_areas.py`

```text
Which area a design board belongs to, for docs/spec/ (and as the proposal for the canvas pages).

The canvas pages grew in the order the work happened; the areas here are what a reader looks for: one area per thing a person
uses. area_of(canvas_page_name, board_title) returns the area; the first matching rule wins, the page decides otherwise.
```

## tools/spec_components.py

`tools/spec_components.py`

```text
spec_components.py: the component reference under docs/spec/system/.

    python3 tools/spec_components.py          write the pages
    python3 tools/spec_components.py --check  write nothing; fail when a file has no group or no description, or a page is out of date

One page per group, one entry per source file git knows. The text of an entry is the file's own header comment, so the code stays the
place where it is written. Files that cannot carry one (patches, data headers, small tools) are described in EXTRA below.
README.md in the same folder is written by hand and is not touched.
```

## tools/spec_export.py

`tools/spec_export.py`

```text
Export boards of the design canvas (*.dc.html) as standalone specification pages for docs/spec/.

One board:   tools/spec_export.py BOARD.dc.html OUT.html [--title "..."] [--status built|partly|decided] [--ticket "#12"]
All built:   tools/spec_export.py --all CANVAS_PROJECT_DIR docs/spec [--date YYYY-MM-DD]
             (every board whose title in canvas.json starts with a check mark or a half mark; the page goes
              to docs/spec/<area>/<board>.html, the index is rewritten)

Every page has the same two columns: on the left the specification as running text, on the right the
screen as HTML. The text lives in a file next to the page (OUT.md). It is created once, with the texts that
are on the screen as a start, and NEVER overwritten: write the real description there, then run the
exporter again and the page picks it up. A small subset of Markdown works: # headings, paragraphs,
- lists, **bold**, *italic*, `code`, [links](url).

The dock is not part of a page: wherever a board has one, it is replaced by <div data-dock></div> and
docs/spec/dock.js draws the newest dock, so changing dock.js changes every page.

Also dropped: the canvas wrapper, web-font links (no request leaves the reader's browser). Things that look
like a real person's are replaced (REDACT); boards that show a photo of a real device are skipped.
```

## tools/sync-velin.sh

`tools/sync-velin.sh`

```text
Velin (the bike display) lives in github.com/philffm/velin-nav; Palm OS takes its app and helper from there.
Change them there and commit, then run this to bring the committed files over. --check only compares.
The app is then built here (Ride.prc); the helper ships with the system package.
  tools/sync-velin.sh [--check] [path to a velin-nav checkout]
```

## tools/syncconf_test.sh

`tools/syncconf_test.sh`

```text
test of syncconf.sh with made-up accounts in a temp folder
```

## tools/track_test.sh

`tools/track_test.sh`

```text
offgrid.sh (pumpkinos-kindle): track recording while the Offgrid app is closed, with a made-up PALM folder, a made-up node
position (PALM/Mesh/fix, as meshd writes it), a made-up clock (OGNOW) and a made-up battery (OGSYS).
Run: sh tools/track_test.sh   (SH=dash or SH="busybox sh" to use another shell)
```

## tools/tunprobe.sh

`tools/tunprobe.sh`

```text
Read-only probe: can the Kindle run Tailscale? Full mode needs a TUN device; otherwise Tailscale runs in
userspace networking (apps reach the tailnet through a local proxy). Changes nothing.
```

## tools/update_tls_test.sh

`tools/update_tls_test.sh`

```text
test of the software update and the store downloads on a hostile network (no curl -k, nothing half installed)
  sh tools/update_tls_test.sh          (or SH=dash sh tools/update_tls_test.sh)
A fake curl on the PATH serves files from a folder, or fails as told (60: certificate, 7: no connection) and logs
every call. shelf.sh runs in a temp folder (as in shelf_stale_test.sh); run.sh's do_update is cut out of run.sh
and run with its /tmp paths moved into the temp folder, with a fake tar for a tar that fails.
```

## tools/usbprobe.sh

`tools/usbprobe.sh`

```text
usbprobe.sh: can the Kindle's USB-C port act as host (for a USB-C headset with a microphone)? Changes nothing.
Run it once without anything plugged in, then again with the headset (or an OTG adapter plus headset) plugged in.
The result is also in /mnt/us/usbprobe.txt.
```

## tools/vault_apps_test.sh

`tools/vault_apps_test.sh`

```text
vault_apps_test.sh: "Apps on the drive" with encryption (pumpkinos-kindle/vault/vault.sh vault_apps_*, shelf.sh unstale_link,
docs/ENCRYPTION.md). Only with the switch pumpkin/appsout: turned on, the folders of public apps (header: a resource
database of type 'appl'; name in APPS_PUBLIC) move from pumpkin/vfs/app_storage to pumpkin/apps (a rename); every data
database stays in the vault. At every start the RAM copy links them, drops links to nothing or to an emptied folder,
brings back into RAM what Palm OS installs again from vfs/app_install, and moves out public apps installed since (a
copy, checked). The sealed vault holds the links, never the code. Turned off, they come back into vfs as folders.
Shelf's "unstale" drops a link of ours (the remove/update case). Stand-ins for vault and vaultui (no real encryption);
the "RAM disk" is a temp folder. Test data only. Run: sh tools/vault_apps_test.sh  (VAULT_SH=... or SHELF_SH=... to test another copy)
```

## tools/vault_packs_test.sh

`tools/vault_packs_test.sh`

```text
vault_packs_test.sh: Dict's dictionaries and Offgrid's maps with encryption (pumpkinos-kindle/vault/vault.sh, docs/ENCRYPTION.md).
Turned on, whole packs move from pumpkin/vfs to pumpkin/packs on the drive (a rename) before anything is measured or
sealed; the RAM copy links them; the sealed vault holds the links, never the pack data; links to nothing are dropped.
Change keeps them. Turned off, they come back into vfs as plain folders (the drive's FAT takes no links). Failures
(cancelled, a move that fails, a name taken, another drive, a copy that fails) leave every pack whole where it was.
Stand-ins for the vault and vaultui programs (no real encryption, as vault_services_test.sh); the "RAM disk" is a temp
folder: no root, no tmpfs. Test data only. Run: sh tools/vault_packs_test.sh  (also dash, busybox sh)
```

## tools/vault_seal_test.sh

`tools/vault_seal_test.sh`

```text
vault_seal_test.sh: saving, opening and changing the encrypted Palm data when things go wrong (pumpkinos-kindle/vault/vault.sh,
private.sh; docs/ENCRYPTION.md "When something fails"). A tar that dies half way never replaces vault.enc; a save keeps
the one before as vault.enc.prev and a damaged vault.enc falls back to it, with a message, deleting nothing; two saves at
once never mix; a failed save is shown (vault.warn, PALM/Security/sealfail); changing the passphrase is undone on any
failure; turning on stops before wiping when the copy into RAM fails; turning off removes what it copied (and the
private books it decrypted) when it fails; the survival lists are found from the RAM copy; logs carry no names.
The REAL vault program (vault.c built with cc), behind a wrapper that can be told to fail; vaultui is a stand-in that
writes what it shows to a file; the "RAM disk" is a temp folder (no root, no tmpfs). Made-up data only.
Needs cc. Run: sh tools/vault_seal_test.sh
```

## tools/vault_services_test.sh

`tools/vault_services_test.sh`

```text
vault_services_test.sh: turn encryption on with the real vault.sh (request "on") in a temp folder, with a stand-in for the
vault and vaultui programs (no real encryption: this tests the steps and what is wiped). Test data only. Needs no root.
```

## tools/vmac/OSGLUKND.c

`tools/vmac/OSGLUKND.c`

```text
OSGLUKND.c: Mini vMac on a pipe, for e-ink viewers.

Modelled on OSGLUNDS.c of Mini vMac, Copyright (C) 2012 Paul C. Pratt, Lazyone, Michael Hanni.
You can redistribute it and/or modify it under the terms of version 2 of the GNU General Public
License as published by the Free Software Foundation. It is distributed in the hope that it will
be useful, but WITHOUT ANY WARRANTY; see the license for more details (COPYING.txt).

No window, no sound. Changed rows go to stdout; the mouse and the keys come in on stdin ("k CODE 1|0": a Mac key code
down or up):
out: 'F', top, bottom (16 bit, big endian), then (bottom - top) * 64 bytes, 1 = black
in:  "m x y\n" move, "d\n" button down, "u\n" button up, "q\n" or end of file: stop
vMac.ROM and disk1.dsk ... disk9.dsk are read from the working directory.
```

## tools/vmac/build.sh

`tools/vmac/build.sh`

```text
Builds the emulator: Mini vMac 36.04 (Mac Plus, 512x342 in black and white, no sound) with OSGLUKND.c.
  sh build.sh minivmac-36.04.src.tgz OUT "cc -O2 -static"
The source archive is from https://www.gryphel.com/c/minivmac/ and is not in this repository.
```

## tools/vmac/viewer.c

`tools/vmac/viewer.c`

```text
viewer.c: the Mac full screen. The Mac app's helper (mac.sh) freezes Palm OS and runs this on the Mac that is
already running: it takes over the emulator's two pipes (OSGLUKND.c), draws the picture sideways (the Kindle turned
onto its long edge) across the whole width, turns the finger and a Bluetooth mouse into the Mac's mouse, and leaves
on "Back" below the picture, a right click or the power button. GPL-3.0 (links FBInk).
  pumpkin-vmac PIPEDIR 90|270 EMULATOR_PID
PIPEDIR has mac.out, mac.in and mac.keep (the picture and a half-read piece, as apps/Mac/mac.c keeps them).
```

## tools/voiceprobe.sh

`tools/voiceprobe.sh`

```text
voiceprobe.sh: could this Kindle ever do calls? Looks for the pieces a call needs and changes nothing:
a microphone or sound input, Bluetooth hands-free (HFP/HSP, SCO), USB host for a USB headset.
Headphones connected helps. The result is also in /mnt/us/voiceprobe.txt.
```

## tools/watch_test.sh

`tools/watch_test.sh`

```text
watch_test.sh: run_pumpkin ends a Palm OS that hangs after "pit stopping", and leaves a normal one alone. Test data only.
```

## tools/widgets_style_test.sh

`tools/widgets_style_test.sh`

```text
Widget styles (pumpkinos-kindle/libkindle/widgets.h): the same facts, put into one line in the style the config names
("clock:words", "weather:number" ...). Compiles widgets.h with a tiny main on this machine and reads the lines it writes.
```

## tools/wiki-mock/mock.py

`tools/wiki-mock/mock.py`

```text
A stand-in for the Wikipedia API in tools/library_test.sh: answers /<lang>.<site>/api.php on 127.0.0.1:PORT.
  prop=extracts      a short made-up article; titles starting with "Nope" are missing; "Hypothermy" is a redirect
                     to "Hypothermia"; titles starting with "Down" give HTTP 500 (no answer)
  prop=categories... categories, links and the Wikidata item
  action=parse       section 0 without an infobox
Every question is logged as "lang<TAB>what<TAB>title" to LOG.
Run: python3 -I mock.py PORT LOG
```

## tools/wiki_private_test.sh

`tools/wiki_private_test.sh`

```text
wiki_private_test.sh: the kept Wiki texts with encryption on (pumpkinos-kindle/wiki.sh, vault/vault.sh, docs/ENCRYPTION.md).
With encryption on and a Wiki app that asks with "load" (PALM/Wiki/ondemand), each text goes encrypted to
pumpkin/private/wiki/<n>.a on the drive (only once the key of its own is saved in the vault), only the last 4 opened stay
decrypted in RAM, "load<TAB>n" brings one back. Turning encryption on, changing the passphrase and turning it off
(vault.sh) with the texts out; a damaged text, a missing key, a move cut short.
Uses the REAL vault program (vault.c built with cc into a temp folder; a stand-in that only reverses bytes if there is
no cc). vaultui is a stand-in; the "RAM disk" is a temp folder (no root, no tmpfs). Made-up articles only.
Needs cc, python3, curl and lua (for one "get" against tools/wiki-mock). Run: sh tools/wiki_private_test.sh
(SH=dash for the helper)
```

## web-demo/pumpkinos-web.patch

`web-demo/pumpkinos-web.patch`

Changes to PumpkinOS for the WebAssembly demo in the browser.

## web-demo/src/gendata.py

`web-demo/src/gendata.py`

```text
gendata.py <out dir>: what Shelf in the browser build installs from. Writes <out>/PALM/Shelf/store/ (the store's
files), index.txt (store/index.txt without what has no code here) and PALM/System/info. Copy <out>/PALM into
src/emscripten/vfs/app_card/ before linking. The page (docs/demo/index.html) answers Shelf in shelf.sh's place.
```

## web-demo/src/genweb.py

`web-demo/src/genweb.py`

```text
genweb.py: links the apps into the browser build. Run where the source tree is (the VM):
  python3 genweb.py Home,Clock,... [source tree]        then: make OSNAME=Emscripten pumpkin.html
Writes emscripten/webapps.c (which PilotMain belongs to which creator) and webapps.mk, compiles the apps and,
where two of them define the same global name, renames it per app (webren.mk): in one linked program the
second would silently use the first one's.
```
