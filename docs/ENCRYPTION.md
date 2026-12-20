# Encryption

Optional. When it's on, your Palm data is stored encrypted on the Kindle and can't be read over USB or SSH. The data covered is the Palm databases (Date Book, Address Book, Memo Pad, To Do, Deck, all apps), the Nextcloud files and every account of the Accounts app (Nextcloud, Mail, Phone, Mastodon, Claude, Home Assistant, music player, News). Not covered: the Kindle's own Wi-Fi and Bluetooth keys, books (other than the private ones, below) and music on the drive, and the log files of the helpers.

- **Full start of Palm OS**: you type your passphrase on an on-screen keyboard, before Palm OS runs.
- **Wake from sleep**: only the PIN, if you set one (System ▸ Settings ▸ PIN lock).

## Private books

With encryption on, there is a folder `private-books` on the Kindle's drive. Copy EPUB, TXT or HTML files into it over USB. While the Kindle is locked or charging, each one is encrypted into `pumpkin/private/`, checked, and the original is overwritten and deleted. The books then show up in **Reader** and in **Search** like any other, but only inside Palm OS; the Kindle's own library and KOReader don't see them.

- Their names, text and search index are encrypted too. While Palm OS runs, decrypted copies are in RAM only. There is no cover on the lock screen.
- The key for the books is random and lives in the encrypted Palm storage, so changing the passphrase doesn't touch the books. **Forgetting the passphrase loses them.** Keep a copy somewhere else.
- **Turn off** decrypts the books back into `private-books` first.
- Not taken: KFX, MOBI and PDF files and files over 30 MB; they stay in the folder, unencrypted.
- A book you move in from `documents` loses its old search index and reading notes. KOReader's history may still list its file name.
- Overwriting on flash memory is best effort, as below.

## Turn it on, change it, turn it off

**System ▸ Settings ▸ Encryption**. Palm OS closes, the encryption screens take over, and Palm OS starts again.

1. **Choose a passphrase**: at least 10 characters. A short sentence works well.
2. **Type it again**, and tick "I wrote it down". There is no reset: if you forget the passphrase, your Palm data is gone. What is in Nextcloud comes back with the next sync.
3. **Encrypting**: the data is copied into memory and encrypted into `pumpkin/vault.enc`. The encrypted copy is checked with your passphrase. Only then are the unencrypted files on the drive overwritten and deleted.

With encryption on, the same menu offers **Change passphrase** and **Turn off**. Both ask for the current passphrase first. Turn off puts the data back on the drive, unencrypted.

## How it works

- **`pumpkin/vault.enc`** holds `vfs/app_storage`, `vfs/app_card` and the account file (`sync.conf`; inside the archive it keeps the name `nextcloud.conf`, so older versions can open it) as one tar archive, encrypted with **ChaCha20-Poly1305** (RFC 8439), in chunks of 1 MiB (format KPV2): each chunk has its own tag, and the position and the end are part of what is signed, so chunks cannot be reordered or cut off. All tags are checked before the first byte is output. Vaults of the first format (KPV1) can still be opened; the next save writes KPV2. The key comes from the passphrase with **PBKDF2-HMAC-SHA256** (120,000 rounds, random salt).
  - A wrong passphrase and a damaged file are both detected. Nothing is ever half-decrypted.
  - The vault is written to `vault.enc.tmp` first and then renamed, so a crash never leaves a broken vault.
- **At start**, `run.sh` runs `vaultui`. It draws the passphrase screen with FBInk and reads the touchscreen.
  - The passphrase goes from `vaultui` through a pipe into `vault`, never into a file.
  - The data is unpacked into `/tmp/palmvault`, a RAM disk of its own, and Palm OS runs from there. Its programs are linked from `pumpkin/`.
  - After 3 wrong tries, each try waits longer: 4 s, 8 s and so on, up to 5 minutes.
- **While it runs**, the derived key stays in RAM (`/tmp/palmvault/key`), so saving needs no passphrase.
  - The vault is written again every 5 minutes when something changed, when the Kindle goes to sleep, and when Palm OS exits.
  - A crash or a pulled battery loses at most the last 5 minutes.
- **On exit**, the vault is saved and the RAM copy is deleted. If saving fails, the RAM copy is kept until the Kindle restarts, and `pumpkin/vault.log` says so.

- **A backup of the old settings:** when encryption is turned on, the old settings files (Mail, Phone and the others, and the accounts folder) are first put into `pumpkin/before-encryption.enc`, encrypted with the same passphrase, and only then overwritten. It is an extra copy, not a second key: with a forgotten passphrase it is lost too. Delete it when you don't need it any more.

## Limits

- **Memory:** The unlocked data lives in a RAM disk of its own (`/tmp/palmvault`, tmpfs), limited to the memory available when Palm OS starts minus 40 MB; `/tmp` itself is too small on the Kindle. The data has to fit once, plus a reserve of 40 MB for the system; encrypting and opening work in 1 MiB pieces and need only a few MB themselves. If it doesn't fit, the screen says how much is needed and how much is free, and nothing changes. Restarting the Kindle frees memory. `pumpkin/vault.log` has the numbers.
- **Overwriting deleted files:** Turning encryption on overwrites the old files before deleting them. Flash memory can still keep old blocks, so for data that was on the Kindle before, that's best effort.
- **The PIN isn't the key:** The PIN only guards the screen while Palm OS runs. Security rests on the passphrase.
- **While Palm OS runs**, anyone with root on the Kindle (SSH) can read the RAM copy. Close Palm OS to lock everything.

## Files

| File | |
|---|---|
| `pumpkin/vault.enc` | the encrypted data |
| `pumpkin/vault.log` | what happened (no data, no passphrase) |
| `pumpkin/bin/vault` | encrypt, decrypt, derive the key (`vault test` runs the RFC test vectors) |
| `pumpkin/bin/vaultui` | the screens before Palm OS |
| `pumpkin/vault.sh` | the steps, used by `run.sh` |

Sources: `pumpkinos-kindle/vault/`.
