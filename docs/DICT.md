# Dict: an offline dictionary

Dict looks words up without a network. To start it has **English -> German** from [FreeDict](https://freedict.org)
(the Ding dictionary, edition 1.9-fd1, 367,499 headwords). Other FreeDict dictionaries are in the list under
Dictionaries. The Kindle downloads each one from download.freedict.org over Wi-Fi and makes it into a pack itself.
This project hosts no dictionary data.

## Using it

- **Look up**: type and the list narrows with every letter (a prefix match on the headwords; case, accents,
  apostrophes and hyphens do not matter: *cafe* finds *café*, *vis-a-vis* finds *vis-à-vis*). Each row shows the
  headword in bold and the first translation. Tap a row, or press return: the exact word, else its base form, else
  the first in the list.
- **Base forms**: a word that is not in the dictionary is tried without -s, -es, -ies, -ed, -d, -ing (also with a
  doubled consonant: *running* -> *run*), -er and -est. The entry then says so under the pronunciation, e.g.
  *"emailing" is not in it: showing email*. A possessive goes to the word itself: *shelter's* and *shelter’s* (the
  curly apostrophe of books) open *shelter*, not the plural *shelters*.
- **Entry**: the headword, its pronunciation, then the senses numbered, each with its translations (bold),
  up to three examples, synonyms and notes. Swipe or < > to turn pages, « » for the previous and next headword.
  **Wiki** shows when the Wiki app has an article of that title kept (a Wikipedia one with the same title, case and
  accents aside), and opens it there.
- **Keep in my word list**: a checkbox on every entry. On: the word goes to your word list (`PALM/Dict/words`).
  Off again: it is taken out.
- **History**: the last 50 words looked up, newest first. Clear empties it.
- **Dictionaries**: the ones on the Kindle (with the room they take and their licence) and the ones to get (with
  the size of the download). Tap one for its licence text (the dictionary's own info entry), Use, Remove (tap twice)
  or Get. Downloads only over Wi-Fi; Stop ends one, and nothing of it is left. "▾ change" on Look up switches between
  the dictionaries on the Kindle.

## Licence of the data

FreeDict's English-German dictionary is under the **GPLv3 and AGPLv3**, copyright Frank Richter 1995-2020,
Einhard Leichtfuß 2020-2022, Sebastian Humenda 2021 (see its `00-database-info` entry). The pack keeps the licence
with the data: `PALM/Dict/<id>/licence` is that info entry as it is, `COPYING` the licence file from the download.
Dict shows both under Dictionaries. Every other dictionary carries its own licence in the same way; the catalog
names it only once one has been tried.

## Files on the card (`PALM/Dict/`)

| File | Who writes it | What |
| --- | --- | --- |
| `<id>/` | dict.sh | a pack (below), only when it is whole; with encryption on a link to `pumpkin/packs/Dict/<id>/` |
| `current` | Dict | the id of the dictionary in use |
| `history` | Dict | `id\|word` per line, newest first, at most 50 |
| `words` | Dict | your word list: `word\|source\|sentence` per line |
| `lookup` | other apps | one line `word\|source\|sentence`: Dict opens on that word, then deletes the file |
| `req` | Dict | requests to dict.sh: `list`, `get <id>`, `remove <id>`, `stop` |
| `status` | dict.sh | `idle`, `busy list`, `busy get <id> <pct>` (download 0-59), `busy get <id> <pct> build` (60-99), `ok <text>`, `error: <text>` |
| `dictlist` | dict.sh | `id\|Name\|bytes\|state\|licence`; state `new` (to get; bytes: the download), `have` (installed; bytes: on the card), `local` (on the card, not in the catalog) |
| `dicts.txt` | dict.sh | the catalog as last fetched |
| `dictsurl` | you | another catalog address (one line); default: `store/dicts.txt` of this repo on GitHub |

### Cards: your word list as a deck

Cards makes a deck **My words** from `PALM/Dict/words` when it starts: each word you kept in Dict becomes a card, the word in front and its first
translations (up to three, without the grammar notes) from the dictionary in use at the back. Only words that are not in the deck yet are added, at
the end, so the progress on the others stays. A word the dictionary does not have (its base form is tried too) is left until it has. The reader of the
pack for other apps is `apps/dictlook.h` (`dlOpen`, `dlLookup`, `dlClose`).

### Opening a word from another app

Write one line to `PALM/Dict/lookup` and launch Dict (creator `Kdic`, e.g. `SysUIAppSwitch`):

```
word|source|sentence
```

`source` is a short name of the app (Reader, Highlights, ...) or the title of the text, `sentence` the sentence the
word came from (may be empty; `|`, tabs and line breaks are not allowed in the fields). Dict keeps at most 23 bytes of
the source and 199 of the sentence.

Reader and Wiki do this from the menu at marked text (`apps/ksel.h`): **Look up** on one marked word writes the word
without the punctuation around it (a possessive stays, Dict handles it), the book's or article's title as the source
(cut to 23 bytes) and the sentence around the word (control characters and `|` as spaces, cut at a space before 190
bytes), then starts Dict. Before it leaves, Reader writes `PALM/Reader/goto` (its place is in `pos/`) and Wiki
`PALM/Wiki/open` (`art<TAB>n<TAB>offset`), so started again they open the same book or article at the same page. Without Dict installed the menu says "Install Dict in App Shelf". Dict opens the entry (or its base form, or the
list for it), adds the word to the history, and puts it in `words` **only** when the user ticks *Keep in my word
list*; that line carries the given source and sentence. A word looked up in Dict itself has the source `Dict` and
no sentence. In `words` the word is the headword shown.

## The catalog (`store/dicts.txt`)

```
id|Name|bytes|dictd|url|licence|sha512
```

`bytes` and `sha512` are those of the `.dictd.tar.xz` as FreeDict's own database lists them
(`freedict.org/freedict-database.json`); dict.sh checks the SHA-512 of the whole download. `licence` is a few words
for the list. Only English -> German has been tried; the others say "not tried yet".

## How a dictionary gets onto the Kindle (dict.sh, tools/dictbuild)

`get <id>`:

1. Checks: Wi-Fi on and connected, `bin/dictbuild` there. Room on the card: 6 times the download plus 16 MB
   (130 MB for English -> German). Free memory: 1.5 times the download plus 16 MB (45 MB for English -> German).
2. `curl ... | bin/dictbuild unpack .<id>.work --sha512 <sum>`. The download is never saved. dictbuild has its own
   xz (LZMA2, CRC64 checked) and tar reader, so the Kindle needs neither `xz` nor `tar -J`. It keeps only the
   `.index`, `.dict.dz` and `COPYING` files, as plain files, flat; links, folders and names with `..` are skipped.
   A download that stalls (below 1 KB/s for 60 s) is ended. When Wi-Fi goes away, the download is ended and nothing
   is installed.
3. `bin/dictbuild build .<id>.work .<id>.new --drop-input` makes the pack (it reads the gzip `.dict.dz` itself,
   CRC32 and length checked) and deletes its input as soon as it has read it.
4. `mv .<id>.new <id>`. The work files are deleted, also when something fails or Stop is tapped, and when dict.sh
   starts again.

**With encryption on** ([Encryption](ENCRYPTION.md)) the packs are not encrypted and stay out of RAM: steps 2 to 4
happen in `pumpkin/packs/Dict/` on the drive (`PALM_PACKS`, set by run.sh), the room in step 1 is measured there,
and `PALM/Dict/<id>` in the unlocked RAM copy is a link to `pumpkin/packs/Dict/<id>`; Dict reads it through the link
as before. `remove` deletes the link and the pack on the drive. The history and the word list stay in the encrypted
data. Before this (1.3.1 and earlier) the room was measured on the RAM disk, so a dictionary could be refused with
"Not enough room on the Kindle" though the drive had gigabytes free. A dictionary got with encryption on before then
lies inside the vault: it keeps working; remove it and get it again to move it to the drive.

Measured for English -> German (19,145,688 bytes download):

| | |
| --- | --- |
| unpacked work files | 26.2 MB (`.dict.dz` 15.3 MB, `.index` 10.8 MB) |
| work file while building | about 35 MB |
| the pack | 51.9 MB: `entries` 46,000,385 bytes, `index` 5,880,000, `licence` 3,666, `COPYING` 17,982, `info` 199 |
| build on a Mac (native) | 1.6 to 2.2 s, 33 to 36 MB peak memory |
| unpack under qemu-arm-static (ARM build) | 1.4 s, 15.8 MB peak (qemu included) |
| build under qemu-arm-static (ARM build) | 5.9 s, 35.4 MB peak (qemu included); the pack is byte for byte the same as the native one |

On the Kindle (Cortex-A9) this has **not been measured**; an estimate is half a minute to two minutes for the build
after the download.

## The pack (`PALM/Dict/<id>/`, format 1)

- `index`: `KDI1`, then u32 count, u32 12 (key prefix length), u32 size of `entries` (little endian); then one
  16-byte record per headword, sorted by key: the first 12 bytes of the key (zero padded) and the u32 offset of its
  record in `entries`. Dict finds a word by binary search, reading through VFS.
- `entries`: per headword `keytail\0` (the key past 12 bytes), the headword as shown (empty when it is the key),
  `\n`, then its senses: `=hw\tpron\trest\n` (hw empty when it is the headword shown; pron empty: as the sense
  before, `-`: none), then lines `T` translation, `E` example (at most 3 a sense), `Y` synonyms, `N` note, and
  `M<n>` when n senses were left out (only past 16,000 senses). UTF-8. A record ends with `\0`. FreeDict's `see:`
  cross references are left out.
- `info`: `format 1`, `name`, `short`, `edition`, `licence`, `headwords`, `senses`, `entries`, `built`. It is
  written last: a pack without it is not whole.
- `licence`: the dictionary's `00-database-info` entry, as it is. `COPYING`: the licence file of the download.

The key of a word (`apps/Dict/dictfold.h`, the same in the app and in dictbuild): lowercase a-z 0-9 and single
spaces, accents folded (ß -> ss, æ -> ae, Ł -> l, ...), apostrophes and hyphens dropped, at most 63 bytes. The
input is UTF-8, or Windows-1252 where it is not valid UTF-8.

Not compressed on purpose: a lookup is one binary search and one read. Deflate in blocks would bring the pack to
about 12 MB on the card. That can come later as format 2.

## Pronunciation

FreeDict writes IPA. The Palm fonts have no IPA, so Dict shows it in an ASCII spelling after X-SAMPA:
ˈ ' · ˌ , · ː : · ə @ · ɪ I · ʊ U · ɛ E · ɑ A · ɒ Q · ɔ O · ʌ V · ʃ S · ʒ Z · θ T · ŋ N · ɹ r · ɜ 3 · ɐ 6.
*shelter* /ʃˈɛltə/ shows as /S'Elt@/. Other text is drawn in UTF-8 when the Unicode plug-in is installed, else in
Windows-1252 (letters it has not become `?`).

## Tests

`sh tools/dict_test.sh` (also with `SH=dash` and `SH="busybox sh"`): dictbuild's decoders against `xz` and `gzip`,
the unpack filter, the pack against `tools/dictbuild/verify.py` (a second, independent implementation of the
rules) on the made-up fixture in `tools/dictbuild/test/`, and dict.sh against a local mock server: list, get,
wrong sum, cut and stalled downloads, no room, no memory, no Wi-Fi, Wi-Fi gone while downloading, Stop, TERM,
remove; and the same with encryption on (`PALM_PACKS`, a folder for the RAM disk and one for the drive, a made-up `df`
for their room): the room measured on the drive, the work files and the pack there, the link, remove, a pack from the
vault left alone. Moving packs when encryption is turned on or off: `sh tools/vault_packs_test.sh`. With `DICT_REAL=<folder with eng-deu.index and eng-deu.dict.dz>` it also builds the real pack and checks 20
entries (shelter, shell, shelf, spring, water, run, set, ...) against the source.

Build dictbuild for the Kindle with `sh tools/dictbuild/build.sh` (zig, static armv7); it goes to `bin/dictbuild`
in the package.
