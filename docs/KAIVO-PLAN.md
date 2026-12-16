# Kaivou on Palm OS: a plan (nothing built yet)

Kaivou (formerly AI Summary Helper, repo `~/dev/kaivo`) keeps a reading library: AI summaries, saved articles, highlights and notes, in an **encrypted sync place** on the user's Nextcloud/WebDAV or on byPhil Cloud. The KOReader plugin `aish.koplugin` already puts that library on a Kindle as one EPUB per article. This page is how the same library could reach Palm OS **without** what makes the KOReader plugin heavy. It is also the answer to "S3, read-later" in the MoSCoW list. Read from the Kaivou sources on 2026-12-16; the Kindle side was looked at (OpenSSL 1.0.2q, Lua 5.1, curl, gzip) but nothing has been run.

## What the place looks like (from `koreader/aish.koplugin/aishlib/crypto.lua` and `library.lua`)

- `meta.json` at the root: `mode: "encrypted"`, `salt`, `iterations` (600,000), `check`.
- Key: `PBKDF2-HMAC-SHA256(passphrase, salt, 600000)` gives a master key; HKDF-SHA256 gives an AES key and a file-name key (HMAC-SHA256, so file names are opaque).
- A file: `version byte (1) | 12-byte nonce | AES-256-GCM(gzip(JSON)) + 16-byte tag`. One file per record (article, highlight, collection, note, activity, deletion marker); records carry per-field time stamps (newer wins).
- A file is written back only with `If-Match` on its ETag; a record that cannot be read is skipped, never treated as deleted.

## Why the KOReader side is choppy (a guess to verify, not measured)

It builds an EPUB for every article (zip, table of contents, a made cover, up to 12 MB of images each), keeps 138 KB of Lua in memory, derives keys with 600,000 rounds, and merges both ways. Most of that is not needed to *read*.

## The light version for Palm OS

Read first, write later. Three parts:

1. **`kaivo-dec`, a small C program** (about 15 KB, like `vault`): `kaivo-dec key <salt> <iterations>` derives the master key once; `kaivo-dec open <file>` decrypts one record to stdout. The Kindle's own `openssl` command cannot do AES-GCM (1.0.2), so the program calls the system `libcrypto.so.1.0.0` (it has `EVP_aes_256_gcm`, `PKCS5_PBKDF2_HMAC`) the way the KOReader plugin does through FFI; `gzip -dc` handles the rest. 600,000 rounds take a few seconds once; the **derived key**, not the passphrase, is kept in `/mnt/us/kaivo.conf` (mode 600, outside the `pumpkin` folder), like the other tokens.
2. **Helper `kaivo.sh` plus `kaivo.lua`** (about 6 KB, with `lib/json.lua` that is already in 0.82.2): lists the place (WebDAV PROPFIND, ETags, only changed files), downloads only the **newest N** records (default 30), decrypts, and writes for each article one plain text file in `/mnt/us/documents/Kaivo/`: title, source and date, the **summary**, the **key points**, then the article, and the highlights and notes at the end. No images, no covers, no EPUB.
3. **Reading with what exists**: the Reader app already scans `/mnt/us/documents` and shows the highlights KOReader has for a book, so **no new app is needed for phase 1** (0 KB on the Palm side). A small own app (about 25 KB, a list like Mail's with Inbox / Read / Favourites and a detail page) is phase 2, once the files prove right.

Cost on the Kindle: a sync is a few small requests and N small decrypts; nothing stays in memory between syncs; the helper sleeps unless the app (or the Reader's list) is open, like the others.

## Phases

| Phase | What | Palm app | Helper | Effort |
|---|---|---|---|---|
| 1 | Read-only: summaries and articles as text files in the Reader | 0 KB | about 6 KB + 15 KB `kaivo-dec` | M (3 to 4 days) |
| 2 | Own list app: Inbox, Read, Favourites, sync button, status | about 25 KB | +2 KB | M |
| 3 | Back to Kaivou: read state first, then highlights and notes (needs the per-field stamps, `If-Match`, tests against the extension's test vector in `koreader/tests`) | +3 KB | +8 KB | L; the risky part, since a wrong write could damage the library |
| 4 | byPhil Cloud as the store (batch requests, `koreader/aish.koplugin/aishlib/cloud.lua`) | 0 | +4 KB | S to M |

The same text-file trick would also serve **Wallabag** and **Readwise Reader** (S3 in the MoSCoW list): a helper turns saved articles into text files in the same folder, with no app change. Kaivou covers it better because summaries come with it, so it goes first.

## Open questions

- Does the user's place use a passphrase the Kindle may hold as a derived key? (The same trust as the KOReader plugin, which keeps it too.) Needs a decision before phase 1.
- Is the record JSON stable enough to read without the whole merge logic? `library.lua` and `stamps.lua` say which fields matter; phase 1 only reads.
- Check the real size of a library (number of records, bytes) on the user's Nextcloud before choosing N.
- Unicode: articles are UTF-8; the helper uses the same `u8()` path as Mail (Latin, Cyrillic work; Chinese/Japanese/Korean still need a font).
- Phase 3 should share code with the plugin instead of copying it, or at least the same test vector, so both sides keep agreeing.

## Decision of 2026-12-16: Kaivou and Wallabag are the read-later sources

Readwise Reader and Instapaper are left out for now (paid, or an older API). Both chosen sources use the same way into the Palm: a helper writes one plain text file per article into `/mnt/us/documents/<source>/`, the Reader app lists it, and its highlights come from KOReader as for any book.

**Wallabag (self-hosted or wallabag.it)**, from what I know of its API (to be checked against a test instance before building):
- Sign-in: an API client (client id and secret, made in Wallabag under "API clients management") plus user and password; the token comes from `POST /oauth/v2/token` (`grant_type=password`). The refresh token keeps it going. Kept in `sync.conf` with `SYNC_KIND=wallabag` (a new kind next to `nextcloud`, `caldav`, `webdav`, `s3`), mode 600.
- Reading: `GET /api/entries.json` (unread first, newest N), each entry has title, URL, tags, reading time and `content` as HTML; the helper turns HTML into text with the code Reader and News already have.
- Back to Wallabag later: archive (`PATCH /api/entries/<id>` with `archive=1`) when the article is finished, as Kaivou's "finished archives it" does. Highlights go to Wallabag's annotations only in a later phase.
- Size: helper about 4 KB, no new app (0 KB), effort S to M. Test against a Wallabag in a container, with test data only.

**Order:** podcasts and OPDS first (they reuse News and the music player), then Kaivou phase 1, then Wallabag with the same folder trick, then the own list app (phase 2) that shows both.
