# Accounts

The **Accounts** app (App Shelf, Cloud) holds every service the Kindle signs in to. Add one once, then say what it is used for.

## Using it

1. **Add account...**, then the service (the table below). Mail, Phone, Mastodon, Claude, Home Assistant, the music player and News are set up in their own apps or files; Accounts takes their settings over.
2. Fill in the sign-in (name, server, user, password; for S3 endpoint, access key, secret, bucket, region) and tap **Check**. The Kindle asks the server what it offers.
3. Tick what the account is used for and **Save**. Later, tap the account to change that, to sign in again, or to remove it.

A use (calendar, contacts, notes, deck, files, readlater) belongs to one account at a time: giving it to a new account takes it from the old one.

## Files

`/mnt/us/accounts/<id>.conf`, mode 600, folder mode 700, outside the `pumpkin` folder so updates keep them:

```
SYNC_NAME='Fastmail'  SYNC_KIND='caldav'  SYNC_URL='https://...'  SYNC_USER='...'  SYNC_PASS='...'
SYNC_USES='calendar'  ACC_CAL_URL='...' (found by the check)  ACC_OFFERS='calendar'
```

`pumpkinos-kindle/syncconf.sh` is the library: `acc_for <use>` prints the file of the account used for that, `acc_save`, `acc_list`, `acc_set_uses`, `acc_remove`. A helper calls `acc_for files` when it needs the account; it never keeps one. The first start with only `sync.conf` (or `nextcloud.conf`) makes `accounts/nextcloud.conf` from it, with calendar, contacts, notes, deck and files on; the old file stays.

`accounts.sh` is the helper of the app (requests `list`, `probe`, `save`, `uses`, `show`, `remove`; answers in `PALM/Accounts/status`). The password is typed into the app, handed over in the file `new` while the app is open, and the helper removes that file when the app is closed. It is never on a command line or in a log.

## What each service can offer

| Service | Check | Uses |
|---|---|---|
| Nextcloud | WebDAV files, CalDAV, CardDAV, Notes and Deck APIs | files, calendar, contacts, notes, deck, podcasts |
| CalDAV server | `.well-known/caldav`, principal, calendar home | calendar (contacts later) |
| WebDAV | PROPFIND on the address | files |
| S3 | signed list request (`curl --aws-sigv4`) | files |
| Wallabag, Kaivou | a sign-in to the server or library | readlater (Reader's Refresh fetches your saved articles) |
| Bluesky | handle and app password | Bluesky |
| XMPP, Matrix | | Chat ([CHAT.md](CHAT.md)) |
| AI server (OpenRouter or OpenAI-compatible) | `/key` on OpenRouter, else `/models` | ai (the Create app). User field: model name, password: API key |

## Tests

`sh tools/accounts_test.sh pumpkinos-kindle/syncconf.sh` (the files), `sh tools/accounts_helper_test.sh` (the helper against `tools/accounts_fake_server.py`, a made-up user). Both run with the Mac's shell and BusyBox.
