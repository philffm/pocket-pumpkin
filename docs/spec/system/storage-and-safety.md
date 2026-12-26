# Encryption, secrets and certificates

The vault, private files and how servers are checked.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## private.sh

`pumpkinos-kindle/private.sh`

```text
private.sh: private books. Sourced by books.sh and booktext.sh; "sh private.sh restore VFS" is run by vault.sh.
Put EPUB, TXT or HTML files into /mnt/us/private-books (over USB). With encryption on, each one is encrypted into
pumpkin/private/ and the original is overwritten and deleted. The key for the books is random and lives in the
encrypted Palm storage (PALM/private/key), so changing the passphrase does not touch the books.
  pumpkin/private/<id>.book  .text  .meta   the book, its text and "title|author|file name", each encrypted
```

## syncconf.sh

`pumpkinos-kindle/syncconf.sh`

```text
syncconf.sh: where the account of the sync helpers is kept. Sourced by ncsync.sh and audio.sh (sh, not bash).

  /mnt/us/sync.conf   the account (mode 600, outside the pumpkin folder so updates keep it):
      SYNC_KIND=nextcloud          nextcloud, later also caldav or webdav
      SYNC_URL=https://cloud.example.com
      SYNC_USER=you
      SYNC_PASS=app-password
    other settings (NC_DEFAULT_CAL, NC_CALENDARS ...) keep their names.
  /mnt/us/nextcloud.conf   what 0.82.2 and earlier wrote (NC_URL, NC_USER, NC_PASS). It is never changed or deleted
    here: the first start with no sync.conf copies it to sync.conf (checked before it is put in place), and the
    old name is still read when sync.conf is missing, so going back to an older version keeps working.

Several accounts (0.83): /mnt/us/accounts/<id>.conf, one file each (mode 600), the same keys plus
    SYNC_NAME="Fastmail"        what the list shows
    SYNC_USES="calendar contacts"   what this account is used for: calendar contacts notes deck files readlater ...
  Every use belongs to one account at a time. acc_for <use> prints the file of the account that has it.
  The first start with only sync.conf (or nextcloud.conf) makes accounts/nextcloud.conf from it, with every
  Nextcloud use switched on; the old file stays where it is. With ACC_DIR set by run.sh (encrypted data, a copy in
  memory) that folder is used as it is.

sync_conf          prints the file to read: $SYNC_CONF or $NC_CONF when run.sh sets one (the encrypted copy in memory),
                   otherwise sync.conf (made from nextcloud.conf first, when only that exists)
sync_map           after ". $file": SYNC_URL/USER/PASS become NC_URL/USER/PASS, which the helpers use inside
```

## tlsget.sh

`pumpkinos-kindle/tlsget.sh`

```text
tlsget.sh: the one way to download code, and the lists that decide which code runs: the software update
(latest.txt and the package), Shelf's lists and apps, ffmpeg and baresip. Sourced by shelf.sh, audio.sh, phone.sh.
Always with the certificate check, never curl -k: the SHA-256 that checks a download comes from the same server,
so on a hostile Wi-Fi a forged certificate must stop the download, not switch the check off.
  vget URL OUT [curl args]   curl's own exit code; OUT is whole only when it is 0. Errors go to stderr.
  tls_bad CODE               true when CODE is curl's code for a certificate or TLS failure
The certificates: pumpkin/etc/cacert.pem when the package brings one, then the Kindle's own bundles, then curl's
built-in list. The next one is tried only when curl could not verify the server (60) or not read the file (77),
so every try is checked. PUMPKIN_CAFILE (a list) replaces the files.
```

## vault/gen_font.py

`pumpkinos-kindle/vault/gen_font.py`

Makes the passphrase screen font header.

## vault/vault.c

`pumpkinos-kindle/vault/vault.c`

```text
vault: encrypted storage of the Palm OS data on the Kindle (kindle-palmos).

  vault new  KEYFILE          passphrase on stdin: new random salt, derive the key, write KEYFILE
  vault open VAULT KEYFILE    passphrase on stdin: derive the key from VAULT's salt, decrypt VAULT to stdout
                              (only after the tag checked out), then write KEYFILE. Exit 2: wrong passphrase
  vault seal KEYFILE VAULT    data on stdin: encrypt with a fresh nonce into VAULT.tmp, then rename to VAULT
  vault test                  self-test against RFC 8439 and RFC 6070-style vectors

VAULT (KPV2, what seal writes) = "KPV2" | salt[16] | rounds (u32 LE) | nonce[12] | chunk | chunk ...
A chunk is up to 1 MiB of ciphertext and its tag[16]. The last chunk is the first one shorter than 1 MiB + 16 bytes
(empty, just a tag, when the data is a whole number of MiB). Chunk i has the nonce of the header with i xored into its
last four bytes; its associated data is the 36 header bytes and one byte, 1 for the last chunk. So chunks cannot be
reordered, dropped or cut off without a tag failing. Nothing but one chunk is ever in memory: sealing and opening take
the same few MB however big the data is. open checks every tag before it writes the first byte.
KPV1 (the first format: one ciphertext and one tag over everything) is still read by open, but needs the whole file in memory.
VAULT (KPV1) = "KPV1" | salt[16] | rounds (u32 LE) | nonce[12] | ciphertext | tag[16]; the first 36 bytes are the
associated data. Key = PBKDF2-HMAC-SHA256(passphrase, salt, rounds, 32). Cipher = ChaCha20-Poly1305 (RFC 8439).
KEYFILE = salt[16] | rounds (u32 LE) | key[32], kept in RAM (/tmp) while Palm OS runs, so saving needs no
passphrase. The passphrase is read from stdin and never written anywhere.
```

## vault/vault.sh

`pumpkinos-kindle/vault/vault.sh`

```text
vault.sh: the Palm data encryption, sourced by run.sh (kindle-palmos). See docs/ENCRYPTION.md.

Off: Palm OS runs in pumpkin/ with its data in pumpkin/vfs, as always.
On:  pumpkin/vault.enc holds vfs/app_storage, vfs/app_card and nextcloud.conf, encrypted. At start the passphrase
     opens it into RAM ($RAM/run); Palm OS runs from there (programs linked from pumpkin/). The vault is written
     again every 5 minutes when something changed, when the Kindle goes to sleep and when Palm OS exits.
     Dictionary and map packs stay on the drive, in pumpkin/packs (vault_packs_link below). The texts of the kept Wiki
     articles are encrypted one by one into pumpkin/private/wiki by wiki.sh, with a key of their own kept in the vault.
Home (menu > Encryption) asks for changes with PALM/Security/request ("on", "change" or "off") and closes
Palm OS; run.sh then calls vault_request and starts Palm OS again.
```

## vault/vaultui.c

`pumpkinos-kindle/vault/vaultui.c`

```text
vaultui: the screens of the Palm OS data encryption that run before Palm OS (kindle-palmos).
It draws straight into the Kindle framebuffer (through FBInk for the refreshes) and reads the touchscreen.

  vaultui unlock [-t TITLE] [-m MESSAGE] [-w SECONDS]   passphrase screen; prints the passphrase on stdout
  vaultui new                                            choose and repeat a passphrase, with the warning
  vaultui msg TITLE TEXT [PERCENT]                       a progress screen; returns at once
Exit 0 with the passphrase on stdout, 1 when cancelled. The passphrase is only ever written to stdout,
which run.sh pipes straight into `vault`.

Built with -DSIM for the desktop: the framebuffer is memory, every refresh is saved as a PGM in
$VAULTUI_SIM, and taps come from $SIM_TAPS ("delay-ms x y" per line).
```
