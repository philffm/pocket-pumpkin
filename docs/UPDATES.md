# Software updates

Palm OS updates itself; SSH or USB is only needed for the first install.

## On the Kindle

- **System** (an app in Home) shows the installed version and the update state: *Up to date*, *0.29 available* with **Install**, the download with a bar, or *ready* with **Restart**. **Look for updates** cycles Daily, Weekly and Never. It also shows free storage, battery and Wi-Fi, and has **Exit to Kindle**.
- **Home** shows a card above the page bar while an update is available, downloading or ready. **Install** starts the download and opens System; **Restart** installs.
- Restart: Palm OS closes, the package is unpacked over `pumpkin/` and Palm OS starts again, in about a minute. Your data (`pumpkin/vfs/app_card`, `vfs/app_storage`) and the `.conf` files in `/mnt/us` are not in the package and stay as they are. If KOReader ran before Palm OS, Exit to Kindle still goes back to it.

Apps from App Shelf update in App Shelf, as before.

## How it works

| Step | Who | What |
|---|---|---|
| Check | `shelf.sh` | reads `dist/latest.txt` from GitHub (daily, weekly or on request) into `PALM/Update/latest`, compares its version with `pumpkin/VERSION`, writes `PALM/Update/state` |
| Install | `shelf.sh` | downloads the package to `/mnt/us/pumpkin-update.tgz`, checks its SHA-256 against `latest.txt`, writes `pumpkin-update.tgz.ok` |
| Restart | System or Home | writes `PALM/Kindle/launch` = `update` and closes Palm OS |
| Unpack | `run.sh` | checks the SHA-256 again and reads the package's list (`tar tzf`: whole, with `pumpkin/run.sh` and `pumpkin/VERSION`, nothing outside `pumpkin/` and `extensions/`); then writes a short script to `/tmp` (it replaces `run.sh` itself) that unpacks into `/mnt/us/pumpkin-update.new`, and only when tar reports success moves the files into place one by one, `run.sh` and `VERSION` last; deletes the package and starts `run.sh`; the Kindle UI stays paused. Meanwhile `bootui -u` from the new package shows Diskette installing, its bar following the files unpacked |

Nothing downloads before you tap Install. A failed download or a wrong checksum changes nothing, and the old version keeps running. `shelf.log` has each step (`update: ...`).

A package that can't be read or unpacked changes nothing either: the old `run.sh` starts again with the old `VERSION`, System says *update could not be unpacked* (`pumpkin-update.tgz.failed`, read once by `shelf.sh`) and offers the update again. Files are merged into `pumpkin/` and `extensions/`, never replaced as folders, so your data and other KUAL extensions stay.

### A new version is on trial

Before the files are moved into place, the ones being replaced are copied to `/mnt/us/pumpkin-update.old/` (program files, never your data under `vfs/`). A package whose `run.sh` does not parse is not installed at all. After the move, `pumpkin/update.trial` marks the new version as on trial (`rollback.sh`):

- **It is kept** once Palm OS has run for 90 seconds, or ended the normal way. The copy is then removed.
- **The old version comes back** when Palm OS dies before that, when its programs no longer load, or when two starts never got that far (a hang you ended with the power button). System then says that the new version did not start. It is still offered afterwards.

This works from the second update on: the copy is made by the version that installs, so the update that brings `rollback.sh` itself is not yet covered. A `run.sh` that parses but goes wrong before it reaches Palm OS is not caught either.

### Certificates

The update (`latest.txt` and the package), App Shelf's lists and apps, and the programs Listen and Phone fetch (ffmpeg, baresip, with `SHA256SUMS`) are downloaded only with the server's certificate checked (`tlsget.sh`, `vget`). There is no second try without the check (`curl -k`): the SHA-256 that checks a download comes from the same server, so on a hostile Wi-Fi a forged certificate would otherwise deliver code that runs as root. When the check fails, System says *certificate not verified, no update*, App Shelf *the server's certificate could not be verified*, and `shelf.log` *Update server certificate could not be verified; not updating*; nothing is downloaded or installed.

Certificates are looked up in this order, each try checked: `pumpkin/etc/cacert.pem` (if a package brings one), `/etc/ssl/certs/ca-certificates.crt`, `/etc/pki/tls/certs/ca-bundle.crt`, `/etc/ssl/cert.pem`, then curl's built-in list. `PUMPKIN_CAFILE` (a list of files) replaces them. Test: `sh tools/update_tls_test.sh`.

`UPDATE_URL` (environment or `pumpkin/shelf.conf`) points at another `dist/` folder, for a fork or a test server.

Releases: `python3 pumpkinos-kindle/release.py <staging>` (see [BUILDING.md](BUILDING.md)).

## Proposal: signed updates and pinned home servers (not built, for decision)

### (i) Signing `latest.txt`

Today the package is trusted because `latest.txt` came over a checked TLS connection. Anyone who can change the GitHub repository (a stolen token, a bad merge) or a CA that misissues can still ship code. A signature made on the owner's Mac closes that.

| Option | On the Kindle | Notes |
|---|---|---|
| A. `openssl dgst -sha256 -verify pub.pem -signature latest.sig latest.txt` with an ECDSA P-256 (or RSA-3072) key | the Kindle's own `openssl` (already used by `cast.sh`, `shelf.sh sha()`) | works on any openssl since 1.0; nothing new to build |
| B. Ed25519 (minisign or `openssl pkeyutl -verify -rawin`) | `pkeyutl -rawin` needs openssl 3.0; busybox has no Ed25519 | check on the device: `openssl version`; else a verifier has to be built |
| C. a `verify` command in our `vault` C tool (TweetNaCl Ed25519, ~1 kB of code) | `bin/vault` is already shipped and static | independent of the Kindle's openssl; needs a vault release first |
| D. the SHA-256 pinned through a second channel (Kaivou, a DNS TXT record) | curl | a second server to trust and keep in step; weakest |

**Recommendation: A**, with C as the fallback if `openssl version` on the device turns out not to do ECDSA verify. Smallest implementation:

1. Owner, once on the Mac: `openssl ecparam -name prime256v1 -genkey -noout -out ~/.pocket-pumpkin/update-key.pem` (never in the repo; keep a backup offline), `openssl ec -in … -pubout -out pumpkinos-kindle/update-pub.pem` (committed, shipped in the package).
2. `release.py` after writing `latest.txt`: `openssl dgst -sha256 -sign ~/.pocket-pumpkin/update-key.pem -out dist/latest.sig dist/latest.txt` (path from `PUMPKIN_SIGN_KEY`; refuse to release without it).
3. `shelf.sh check_update`: also fetch `latest.sig`; `openssl dgst -sha256 -verify ./update-pub.pem -signature latest.sig latest.tmp` must print `Verified OK`, else state *update not signed, not installed*. `run.sh do_update` needs no change (the SHA-256 in the signed file still checks the package).
4. Key rotation: `latest.txt` may carry `nextkey <base64 public key>`; a package signed by the old key ships the new `update-pub.pem`; once installed, the next release is signed with the new key. Keep accepting both for one release. A lost key means a manual (USB/SSH) install of a package with the new key.
5. First install (USB or SSH, README) has no key yet: it trusts the download as today (the README shows the checksum to compare). From then on every update is checked. A device on a version before the signing release accepts the first signed release without checking (it doesn't know the key yet); that is the one unprotected step, and it needs a working certificate check (done now).

### (ii) Account passwords and certificates (`curl -k` in accounts.sh, audio.sh, ha.sh, rss.sh)

These send a password, token or API key with `-k` always, so on a hostile Wi-Fi anyone can read them. It is there for home servers with self-signed certificates.

Proposal: **checked by default, plus "trust this server" per account, pinned to its key.**

- Each account in `vfs/accounts` gets `TLS=verify` (default) or `TLS=pin` and `PIN=sha256//<base64>`. Requests use `curl` without `-k` for `verify`, and `curl -k --pinnedpubkey "$PIN"` for `pin`. With `-k` curl skips the chain and name check but still refuses any other key (exit 90), so a pinned self-signed server is as safe as a CA-checked one, safer against a misissuing CA.
- Pinning: when a check fails (curl 60), the helper reads the server's key once (`openssl s_client -connect host:443 </dev/null | openssl x509 -pubkey -noout | openssl pkey -pubin -outform der | openssl dgst -sha256 -binary | openssl base64`) and writes `PALM/Accounts/pin` with the host and a short fingerprint (first 16 hex). Nothing is sent yet.
- Palm UI: the account's dialog shows *"This server's certificate is not from a known authority. Fingerprint AB12 CD34 … Trust this server?"* with **Trust** / **Cancel**. One new row in Accounts, "Certificate: checked | trusted (AB12…) | Forget". The owner compares the fingerprint with the server (`openssl x509 -fingerprint` there) or trusts it on a home network.
- When the key changes (a renewed self-signed certificate), curl fails with 90: the account says *the server's key changed*, and the same dialog asks again. A Let's Encrypt server needs no pin at all.
- Migration without breaking: on the first run of the new version, every existing account is tried once without `-k`. If that works, `TLS=verify` is saved, so nothing changes for the user. If it fails with 60, the account keeps working as today (`TLS=legacy`, still `-k`) but shows a warning line *not checked: tap to trust this server* until the owner pins it. The release after that can drop `legacy`. (The alternative, stopping the account until the owner pins it, is safer but breaks sync without warning for every self-signed user.)

Decisions for the owner: (i) A, C or not at all, and where the private key lives; (ii) whether existing self-signed accounts keep `-k` with a warning (`legacy`) or stop until pinned.
