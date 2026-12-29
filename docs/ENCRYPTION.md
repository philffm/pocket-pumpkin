# Encryption

Optional. When it's on, your Palm data is stored encrypted on the Kindle and can't be read over USB or SSH. The data covered is the Palm databases (Date Book, Address Book, Memo Pad, To Do, Deck, all apps), the Nextcloud files and every account of the Accounts app (Nextcloud, Mail, Phone, Mastodon, Claude, Home Assistant, music player, News). Not covered: the Kindle's own Wi-Fi and Bluetooth keys, books (other than the private ones, below) and music on the drive, the dictionary and map packs (below), and the log files of the helpers.

- **Full start of Palm OS**: you type your passphrase on an on-screen keyboard, before Palm OS runs.
- **Wake from sleep**: only the PIN, if you set one (System ▸ Settings ▸ Privacy and security ▸ PIN lock).

## Dictionaries and maps stay on the drive

The dictionaries of **Dict** and the map packs of **Offgrid** are big (an English-German dictionary is 52 MB, a city map 10 MB), the same for everyone and can be fetched again at any time. With encryption on they are **not** encrypted: they stay on the drive in `pumpkin/packs/` (`pumpkin/packs/Dict/<id>/`, `pumpkin/packs/Offgrid/maps/<id>/`), and the unlocked copy in RAM only links them (`PALM/Dict/<id>`, `PALM/Offgrid/maps/<id>`). This keeps them out of the RAM disk and out of `vault.enc`, which would otherwise have to hold them, and write them again, every 5 minutes. Dict and Offgrid read them as before.

- **What anyone with the drive can see:** which dictionaries and map regions you have, by their folder names, file sizes and dates. A map pack names a region, which can say where you live or travel. The contents are public data (FreeDict, OpenStreetMap).
- **What stays encrypted:** everything else in those apps: Dict's history and word list (`PALM/Dict/history`, `words`), Offgrid's points, tracks, routes and settings. The Wiki articles (Wiki and Offgrid's Library) stay encrypted too: they show what you read. Their texts are not kept in RAM, though (below).
- **Turning encryption on** first moves every whole pack from `pumpkin/vfs` to `pumpkin/packs`, by a rename on the drive (nothing is copied), before anything is measured, copied into RAM or encrypted. A pack that cannot be moved that way (the name is taken in `pumpkin/packs`, or it is on another file system) stays where it was and is encrypted with the rest, as before. If turning on stops half way, the next start without encryption moves the packs back.
- **Turning encryption off** puts them back into `pumpkin/vfs` as plain folders, again by a rename. A pack whose name is taken there stays in `pumpkin/packs` and `vault.log` says so.
- **Getting a dictionary or a map** with encryption on: the room is measured on the drive, the download and the work files are on the drive too, and the finished pack goes to `pumpkin/packs`.
- **Packs got with 1.3.1 or earlier while encryption was on** (so they are inside the vault): they keep working, from RAM, and are not moved automatically. To move one out, remove it in Dict (or Offgrid ▸ Get maps) and get it again; or turn encryption off and on again.
- Deleting `pumpkin/packs` over USB is safe: the links are tidied up at the next start, and the packs can be fetched again.
- How: `vault_packs_*` in `vault/vault.sh`, `PALM_PACKS` (set by `run.sh`) in `dict.sh` and `maps.sh`. The drive's FAT file system cannot hold links, so the links live only in the RAM copy; `vault.enc` stores them as links (a few bytes), never what they point to. Tests: `sh tools/vault_packs_test.sh`, and the "encrypted" parts of `tools/dict_test.sh` and `tools/maps_test.sh` (stand-ins for the vault programs, two folders for the RAM disk and the drive; not tried on a Kindle yet).

## Wiki articles: encrypted on the drive, a few in RAM

The articles Wiki keeps (the last 40 read and the survival pack, up to about 60 KB each) can grow, and they show what you read. With encryption on, their **texts** do not stay in the RAM copy: `wiki.sh` encrypts each one into `pumpkin/private/wiki/<n>.a` on the drive and keeps only the **last 4 opened** decrypted in RAM. Opening another one decrypts it into RAM (Wiki shows "opening..." for a moment); the oldest of the 4 is dropped from RAM.

- **What is where.** On the drive, encrypted: each text, as `<n>.a` (`n` is the article's number, counted up as articles are kept). In the vault (RAM, and `vault.enc`): the list of titles, which ones are of the survival pack, the sizes, each article's categories and links (`art/<n>.meta`, read by Knowledge and Wiki's Links), the key, and the up to 4 decrypted texts.
- **What anyone with the drive can see:** how many articles there are, their numbers, when each was written (file dates) and their size rounded up to 4 KiB (the texts are padded with zero bytes, so a size does not point to one article). Not the titles, the texts or the language.
- **The key** is random and of its own (`PALM/Wiki/.key`, made with `vault new` from random bytes), kept inside the vault like the private books' key. So **changing the passphrase** changes nothing for the articles. A text leaves RAM only once the vault has been saved with that key in it (the same rule as the private books): until then, and while the drive cannot be written, it stays in RAM and is tried again later.
- Each text is written with `vault seal` (ChaCha20-Poly1305, KPV2 as `vault.enc`, a fresh nonce for every file), then decrypted again and compared before the copy in RAM may go. Decrypting (`vault dec`) checks every tag first: a damaged file gives "could not decrypt it" in Wiki and nothing half decrypted.
- **Needs the Wiki app of this version** (it writes `PALM/Wiki/ondemand` and asks for a text that is not in RAM with `load<TAB>n`). With an older Wiki app the texts stay in RAM, as before.
- **Turning encryption on:** the texts are copied into RAM with the rest, as before, and move out to the drive in the first minutes (after the first saves of the vault). If that stops, the next start goes on. **Turning it off** decrypts every text back into the RAM copy first; if one cannot be decrypted, encryption stays on ("Not turned off") and nothing changes. The encrypted copies are deleted only after the data is back on the drive; if off stops in between, the next start without encryption decrypts what is missing and then deletes them.
- How: `wk_*` in `wiki.sh`, `wiki.sh restore` in `vault/vault.sh` (off). Tests: `sh tools/wiki_private_test.sh` (48 checks, with the real `vault` built for the computer with `cc`, a stand-in for `vaultui`, two folders for the RAM disk and the drive; not tried on a Kindle yet).

## Private books

With encryption on, there is a folder `private-books` on the Kindle's drive. Copy EPUB, TXT or HTML files into it over USB. While the Kindle is locked or charging, each one is encrypted into `pumpkin/private/`, checked, and the original is overwritten and deleted. The books then show up in **Reader** and in **Search** like any other, but only inside Palm OS; the Kindle's own library and KOReader don't see them.

- Their names, text and search index are encrypted too. While Palm OS runs, decrypted copies are in RAM only. There is no cover on the lock screen.
- The key for the books is random and lives in the encrypted Palm storage, so changing the passphrase doesn't touch the books. **Forgetting the passphrase loses them.** Keep a copy somewhere else.
- **Turn off** decrypts the books back into `private-books` first.
- Not taken: KFX, MOBI and PDF files and files over 30 MB; they stay in the folder, unencrypted.
- A book you move in from `documents` loses its old search index and reading notes. KOReader's history may still list its file name.
- Overwriting on flash memory is best effort, as below.

## Turn it on, change it, turn it off

**System ▸ Settings ▸ Privacy and security ▸ Encryption**. Palm OS closes, the encryption screens take over, and Palm OS starts again.

1. **Choose a passphrase**: at least 10 characters. A short sentence works well.
2. **Type it again**, and tick "I wrote it down". There is no reset: if you forget the passphrase, your Palm data is gone. What is in Nextcloud comes back with the next sync.
3. **Encrypting**: the data is copied into memory and encrypted into `pumpkin/vault.enc`. The encrypted copy is checked with your passphrase. Only then are the unencrypted files on the drive overwritten and deleted.

With encryption on, the same menu offers **Change passphrase** and **Turn off**. Both ask for the current passphrase first. Turn off puts the data back on the drive, unencrypted.

## How it works

- **`pumpkin/vault.enc`** holds `vfs/app_storage`, `vfs/app_card` and the account file (`sync.conf`; inside the archive it keeps the name `nextcloud.conf`, so older versions can open it) as one tar archive, encrypted with **ChaCha20-Poly1305** (RFC 8439), in chunks of 1 MiB (format KPV2): each chunk has its own tag, and the position and the end are part of what is signed, so chunks cannot be reordered or cut off. All tags are checked before the first byte is output. Vaults of the first format (KPV1) can still be opened; the next save writes KPV2. The key comes from the passphrase with **PBKDF2-HMAC-SHA256** (120,000 rounds, random salt).
  - A wrong passphrase and a damaged file are both detected. Nothing is ever half-decrypted.
  - A save writes a new file first (`vault.enc.new.<number>`), and only when tar read all the data and `vault seal` wrote and synced all of it are the files renamed: the old `vault.enc` becomes `vault.enc.prev`, the new one `vault.enc`. A save that fails half way never replaces the vault (below, "When something fails").
- **At start**, `run.sh` runs `vaultui`. It draws the passphrase screen with FBInk and reads the touchscreen.
  - The passphrase goes from `vaultui` through a pipe into `vault`, never into a file.
  - The data is unpacked into `/tmp/palmvault`, a RAM disk of its own, and Palm OS runs from there. Its programs are linked from `pumpkin/`.
  - After 3 wrong tries, each try waits longer: 4 s, 8 s and so on, up to 5 minutes. A damaged vault is not a wrong passphrase: it says so and does not wait (below).
- **While it runs**, the derived key stays in RAM (`/tmp/palmvault/key`), so saving needs no passphrase.
  - The vault is written again every 5 minutes when something changed, when the Kindle goes to sleep, and when Palm OS exits.
  - A crash or a pulled battery loses at most the last 5 minutes.
- **On exit**, the vault is saved and the RAM copy is deleted. If saving fails, the RAM copy is kept until the Kindle restarts, and `pumpkin/vault.log` and `pumpkin/vault.warn` say so.
- **Logs.** With encryption on, Palm OS writes `pumpkin.log` into the RAM disk (it names apps, databases and folders). On exit a copy goes to `pumpkin/pumpkin.log` (and `previous-`, `died-pumpkin.log`) without the storage lines, without quoted names and without paths. A log that died with the Kindle (pulled battery, frozen) is lost with the RAM disk. `vault.log` gets no file names: of tar's and cp's errors only how many there were and why ("No space left on device").

- **A backup of the old settings:** when encryption is turned on, the old settings files (Mail, Phone and the others, and the accounts folder) are first put into `pumpkin/before-encryption.enc`, encrypted with the same passphrase, and only then overwritten. It is an extra copy, not a second key: with a forgotten passphrase it is lost too. Delete it when you don't need it any more.

## What lives in RAM (an estimate)

With encryption on, everything in `vfs/app_storage` and `vfs/app_card` (minus the packs and the Wiki texts, above) is in the RAM disk while Palm OS runs. **This table is an estimate** from the code and from one device (December 2026: 76 MB in the RAM disk, 47 MB `app_storage`, 29 MB `app_card`); nothing below is measured per folder except the sizes the owner read off. Kinds: **(a)** public or rebuildable, could stay plain on the drive; **(b)** private and big or growing, wants the Wiki pattern (encrypted on the drive, decrypted when needed); **(c)** small and private, stays in RAM.

| Data | Where | Size (est.) | Kind | Note |
|---|---|---|---|---|
| Installed apps (their code: resource databases of type `appl`) | `app_storage/<name>/` | ~3 MB (base apps), up to ~7 MB with every App Shelf app | a | the same bytes as the `.prc` files of the package and of App Shelf; which apps you have is all it tells. Counted from the `.prc` files: each resource is a file, and the RAM disk takes at least 4 KiB for each. The earlier guess of ~44 MB was wrong (below) |
| System databases (BOOT, Unicode and Japanese fonts, CompatDB, plug-ins) | `app_storage/<name>/` | ~5 MB | a | public too, but needed before anything else runs; not moved |
| The rest of `app_storage` (~35 MB on the owner's Kindle, not measured per folder) | `app_storage/<name>/` | ~35 MB | c | most likely the record databases: every record (an event, a contact, a memo) is a file of its own, and on the RAM disk each takes at least 4 KiB, so 3,000 events take ~12 MB however short they are. Private |
| Palm databases (Date Book, Address Book, Memo, To Do, Deck, Expense, preferences) | `app_storage/` | 1 to 3 MB | c | the core of what encryption is for |
| Reader's converted books (open book + the 2 last, about 4 MB each, pictures, covers) | `PALM/Reader/cache*` | ~9 MB | a, but not for a private book | made from books that lie plain on the drive anyway; a private book's cache must stay in RAM |
| Offgrid: most of its ~7 MB, not known which | `PALM/Offgrid/` | ~6 MB | a or b | if it is a map pack got with 1.3.1 or earlier: kind a, moves out when removed and got again (above); if it is recorded tracks: kind b |
| Offgrid: points, routes, settings / tracks | `PALM/Offgrid/` | < 1 MB / grows | c / b | a long recording (`track.csv`, `tracks/`) is the one part that grows |
| Nextcloud: calendar and contacts as last downloaded (`in/o_*`), last versions (`orig/`), outbox, notes and Deck answers | `PALM/Nextcloud/` | ~6 MB | b | private; the last download is kept on purpose (edits made on the Kindle are merged into it), so it cannot simply go. Must never lie plain on the drive |
| Highlights: from `My Clippings.txt` and `vocab.db` | `PALM/Highlights/` | ~3 MB | a | the same text is plain on the drive in the Kindle's own files |
| Listen: feeds, episodes, stations | `PALM/Listen/` | ~1.4 MB | c (subscriptions), a (feed copies) | feeds come again from the network |
| Wiki: list, `.meta`, the 4 open texts | `PALM/Wiki/` | < 1 MB | c | the texts themselves are out (above) |
| Mail (index of 40 messages, the open message), Dict history, accounts, keys | `PALM/Mail`, `PALM/Dict`, `accounts/` | < 1 MB | c | |

**What would give the most back for the least risk** (in this order; none of it is built):

1. **App code out of the vault**: built, off unless switched on (below, "Apps on the drive"). Gives back ~2 to 6 MB, not the 44 MB first guessed.
2. **Reader's cache on the drive for books that are not private** (~9 MB): the converted text is no more private than the book beside it. Risk: low to medium (the private books' cache must be told apart and stay in RAM).
3. **Highlights on the drive** (~3 MB): the same, made from plain Kindle files. Risk: low.
4. Old map packs: already possible by hand (remove and get again).
5. Nextcloud (~6 MB, kind b) only with the Wiki pattern, and that is more work: the Nextcloud app reads these files itself while it merges, so they would have to be decrypted for each sync. Not worth it before 1 to 3.

Together 1 to 4 would give back roughly 20 MB of the 76 MB. Most of what is left is your own records, one 4 KiB page each; making that small would need PumpkinOS to keep a database in fewer files (a change to its storage), or a RAM disk that packs small files, and is not planned.

**The size of the RAM disk.** `vault_room` limits the tmpfs to the memory available at start minus 40 MB. A tmpfs takes only what it holds, so the limit itself costs nothing; the gain is in what is held. With far less held, the limit could also be lowered (for example twice the data plus 32 MB, at most the memory available minus 40 MB), so that a helper that writes too much fills its own disk and not the Kindle's memory. Not changed.

## Apps on the drive (off unless you switch it on)

With encryption on, the installed **apps' code** can stay plain on the drive, like the packs: `pumpkin/apps/<folder>` on the drive, linked into the RAM copy. It is **off** until you create an empty file `pumpkin/appsout` (over USB or SSH); the next start of Palm OS with encryption moves the apps out. Not yet tried on a Kindle.

- **What moves:** only a folder whose PumpkinOS header (`storage.c`, `StoWriteHeader`: `ftype=3`, `type='appl'`, `attributes` with the resource-database bit) says it is an app, whose name is one of the apps of the package or of App Shelf (`APPS_PUBLIC` in `vault.sh`, made by `tools/apps_public.sh` from the `.prc` files) and which holds nothing but files. The same bytes as the `.prc` everyone can download.
- **What stays in the vault:** every data database (Date Book, Address Book, Memo Pad, To Do, the records of every app), Saved Preferences, the system databases (BOOT, fonts), apps you made in Create, your own `.prc` files from the `palm` folder, and anything that does not fit the rule above. Also, on purpose, **Home, System, App Shelf, Launcher and Lock** (`APPS_KEEP`, ~0.8 MB): without them there would be no way back if `pumpkin/apps` were lost.
- **What anyone with the drive can see:** which of the public apps you have installed. Nothing of your data.
- **When:** turning encryption on (with the switch) moves them by a rename on the drive before anything is copied into RAM. At every start with encryption: links to nothing are dropped (one would hide every database from PumpkinOS), apps that the package is about to install again (`vfs/app_install`, after an update) are brought back into RAM first, and (with the switch) public apps installed since are copied out, checked file by file, and only then linked. Turning encryption off puts them back into `pumpkin/vfs` as plain folders; a name taken there stays in `pumpkin/apps` and `vault.log` says so. A folder in `pumpkin/apps` is never overwritten: the same app is used as it is, another one of that name is moved to `pumpkin/stale` first. Deleting `pumpkin/appsout` stops new moves; what is out stays linked until encryption is turned off.
- **App Shelf:** PumpkinOS cannot delete a database through a link (it empties the folder, then `rmdir` fails on the link and the new install fails with "File exists"). App Shelf already asks `shelf.sh` to tidy up after such a failure (`unstale`); for a link of ours it now drops the link (and the empty folder on the drive), so App Shelf's second try installs the app into RAM. App Shelf then says "old files in stale/" although usually nothing was kept. The next start moves the new version out.
- **Risks, not tried on a Kindle:** PumpkinOS writes each app's `lock` file (and sometimes its header) through the link, onto the drive: slower than RAM, on FAT. Apps start from the drive, a little slower. Deleting `pumpkin/apps` over USB removes those apps (the links are tidied up): install them again with App Shelf (Home, System and App Shelf stay in the vault, so App Shelf and Software update still work). Someone who can write to the drive could change an app's code there, but they can change `run.sh` and the programs in `pumpkin/` just as well, with or without this. Other ways PumpkinOS installs apps (a file dropped on the Launcher) would meet the same link problem; they are not used on the Kindle.
- **Saving:** an estimate, ~2 MB (base apps, without the five kept) to ~6 MB (every App Shelf app) of the RAM disk and of `vault.enc`. To see what really fills the RAM disk, over SSH while Palm OS runs: `du -sk /tmp/palmvault/run/vfs/app_storage/* | sort -n | tail -20` and `find /tmp/palmvault/run/vfs/app_storage -type f | wc -l`.
- **`vault.sh`, `run.sh` and `shelf.sh` go together:** with apps out, an older `run.sh` or `shelf.sh` (an update that leaves one of them out, a downgrade) lets PumpkinOS install over a link, and that app is gone until installed again.
- How: `vault_apps_*` in `vault/vault.sh`, one line in `run.sh` (after `vfs/app_install` is filled), `unstale_link` in `shelf.sh`. Tests: `sh tools/vault_apps_test.sh` (69 checks; stand-ins for the vault programs, two folders for the RAM disk and the drive).

## When something fails

- **A save that fails** (a database changed while it was read, the drive full or not writable) leaves `vault.enc` as it was. A save where tar did not end well is tried once more a second later. When there is not room for one more whole copy on the drive, `vault.enc.prev` is deleted first to make room; `vault.enc` is never touched.
  - It is shown: `pumpkin/vault.warn` on the drive and `PALM/Security/sealfail` in the RAM copy, both one line `YYYY-MM-DD HH:MM:SS save failed: <reason>` (reasons: `the data could not be read`, `the drive is full`, `the drive could not be written`, `another save did not end`, `the last save was cut off`; never a name). The next save that works removes both. The unlock screen of the next start says "The last save failed (date)"; Settings shows it too: the Privacy row says "last save failed" and Privacy > Encryption says "On, save failed" until a save works.
- **One save at a time.** The 5-minute saver, the sleep hook and exit can meet: a lock in the RAM disk (`seal.lock`) makes each wait for the other (exit waits up to 2 minutes; the saver skips its turn). Stopped while it saves, the saver ends that save first. A lock left by a save that was killed is taken over.
- **A damaged vault.** If `vault.enc` cannot be opened although the passphrase is right (a tag fails after the first MiB, it is cut off, or not a vault at all), the screen says "Vault file is damaged" and tries `vault.enc.prev` with the same passphrase. If that opens, Palm OS starts with it (the changes of the last save are missing), the damaged file is kept as `pumpkin/vault.enc.damaged` (`-1`, `-2` ... if there is one) and the previous copy becomes `vault.enc`. Nothing is deleted; delete `vault.enc.damaged` when all is well. Damage in the first MiB looks like a wrong passphrase to `vault` (the format cannot tell them apart). Once a damaged `vault.enc` was seen, a passphrase it does not take is also tried on `vault.enc.prev` (the old passphrase, when it was changed just before).
  - A vault that decrypts but whose archive ends early (made by a version before this one, when tar died half way) opens with what it holds, after a copy of it was kept as `vault.enc.damaged`, and says so.
- **Cut off between the two renames** of a save, only `vault.enc.prev` is there: the next start makes it `vault.enc` again, and says so.
- **Turning on** stops before anything on the drive is wiped if the copy into RAM fails, if it does not hold the same files and bytes as the drive, or if the encrypted copy does not open with the passphrase or holds fewer files.
- **Changing the passphrase** keeps the old key until the new `vault.enc` has opened with the new passphrase; any failure puts the old key back (and the old `vault.enc`), and the screen says "Passphrase not changed". After a change, **`vault.enc.prev` still opens with the old passphrase** until the next save (at most 5 minutes after something changed, or when the Kindle sleeps or Palm OS closes): who knows the old passphrase can read that copy until then.
- **Turning off** first checks the room on the drive, then copies everything to new names (`pumpkin/vfs/.off-new`, `sync.conf.off-new`, `accounts.off-new`), compares, and renames into place only when all of it is there. If anything fails, what it wrote is overwritten and deleted, the private books it decrypted into `private-books` are too (their encrypted copies and key were kept until the end), encryption stays on and the screen says "Not turned off".
- Tests: `sh tools/vault_seal_test.sh` (the real `vault` built with `cc`, a tar that dies half way, a cp that fails, three saves at once, a damaged and a cut-off vault, the passphrase change failing at each step; not tried on a Kindle: busybox tar on a file that shrinks while read, renames on the Kindle's FAT).
- **Room on the drive:** while a save runs there are three copies: `vault.enc`, `vault.enc.prev` and the new one.

## Limits

- **Memory:** The unlocked data lives in a RAM disk of its own (`/tmp/palmvault`, tmpfs), limited to the memory available when Palm OS starts minus 40 MB; `/tmp` itself is too small on the Kindle. The data has to fit once, plus a reserve of 40 MB for the system; encrypting and opening work in 1 MiB pieces and need only a few MB themselves. If it doesn't fit, the screen says how much is needed and how much is free, and nothing changes. Restarting the Kindle frees memory. `pumpkin/vault.log` has the numbers.
- **Overwriting deleted files:** Turning encryption on overwrites the old files before deleting them. Flash memory can still keep old blocks, so for data that was on the Kindle before, that's best effort.
- **The PIN isn't the key:** The PIN only guards the screen while Palm OS runs. Security rests on the passphrase.
- **While Palm OS runs**, anyone with root on the Kindle (SSH) can read the RAM copy. Close Palm OS to lock everything.

## Files

| File | |
|---|---|
| `pumpkin/vault.enc` | the encrypted data |
| `pumpkin/vault.log` | what happened (no data, no passphrase, no names) |
| `pumpkin/vault.enc.prev` | the vault before the last save (the old passphrase right after a change) |
| `pumpkin/vault.enc.damaged` | a damaged `vault.enc`, kept when the previous copy was opened instead |
| `pumpkin/vault.warn` | the last save failed: when and why (one line); gone after a save that works |
| `pumpkin/packs/` | with encryption on: the dictionary and map packs, not encrypted (above) |
| `pumpkin/apps/` | with encryption on and `pumpkin/appsout`: the public apps' code, not encrypted (above) |
| `pumpkin/appsout` | an empty file: the switch for "Apps on the drive" |
| `pumpkin/private/wiki/` | with encryption on: the texts of the kept Wiki articles, each encrypted (above) |
| `pumpkin/bin/vault` | encrypt, decrypt, derive the key (`vault test` runs the RFC test vectors) |
| `pumpkin/bin/vaultui` | the screens before Palm OS |
| `pumpkin/vault.sh` | the steps, used by `run.sh` |

Sources: `pumpkinos-kindle/vault/`.
