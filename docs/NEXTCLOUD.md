# Nextcloud sync

(Since 0.83 the sign-in is an account in the Accounts app, see ACCOUNTS.md; everything below still holds for the Nextcloud account.)

Two-way sync between Nextcloud and the Palm apps:

- Calendar (CalDAV) with Date Book
- Contacts (CardDAV) with Address Book
- Notes (Notes app API) with Memo Pad
- Deck (Deck app API) with the Deck app

The **Nextcloud** app comes from App Shelf (Cloud) since 0.34; Home's setup list (Nextcloud row) gets it for you. The sync itself (`ncsync.sh`) is part of the package and starts once the app has signed you in. A Kindle updated from an earlier version keeps the app it has.

## How it fits together

There are two halves. They talk through files in `/PALM/Nextcloud` on the Palm card volume, which on the Kindle is `pumpkin/vfs/app_card/PALM/Nextcloud`.

- **`apps/NCSync`, the Nextcloud Palm app.** It reads and writes Date Book and Address Book records using those apps' own database code (`DateDB.c`, `AddressDB.c`), so the records always match their formats. It also keeps a mapping database, `NextcloudMapDB`, that links each Palm record to its Nextcloud item.
- **`ncsync.sh`, the network side.** `run.sh` starts it, and it uses `curl`. It waits for a request from the app, does the HTTP work, and answers.

| File | Written by | Meaning |
|---|---|---|
| `request` | app | `sync`, or `login <server>` |
| `push` | app (started by Home) | send what is in `out/` now, download nothing |
| `done` | ncsync.sh | the request is finished |
| `progress` | ncsync.sh | current step, shown in the app |
| `status` | ncsync.sh | `ok HH:MM: …` or `error …`, shown in the app, Home and the lock screen |
| `out/<calendar>__<uid>.ics`, `.del` | app | events to upload or delete |
| `out/<book>__<uid>.vcf`, `.vdel` | app | contacts to upload or delete |
| `in/<calendar>.xml` | ncsync.sh | CalDAV REPORT answer: events from 30 days back to 180 days ahead, repeating events expanded, times in UTC |
| `in/ab_<book>.vcf` | ncsync.sh | address book export (`?export`) |
| `in/o_*` | app | the previous download of each collection, used for merging |
| `out/note_<id>.api`, `out/deck_*.api` | app, Deck app | Notes and Deck changes: first line `METHOD /path`, then the JSON body; sent in name order |
| `in/r_<name>.json` | ncsync.sh | Nextcloud's answer to a POST (the id of a note made on the Kindle) |
| `in/notes.json` | ncsync.sh | all notes (`GET /apps/notes/api/v1/notes`) |
| `in/deck_boards.json`, `in/deck_<id>.json` | ncsync.sh | Deck boards, and each board's stacks with their cards |
| `account`, `server`, `defaultcal`, `defaultab` | ncsync.sh | shown in the app |

A sync runs in this order:

1. The app writes out what changed on the Kindle.
2. `ncsync.sh` uploads it first, then downloads only the collections that changed in Nextcloud (see Performance).
3. The app imports what changed in Nextcloud.

Items are matched by UID. A hash of each item makes re-imports cheap: an item that didn't change is skipped.

A change made on the Kindle is found by comparing each Palm record with its hash from the last sync (`local` in `NextcloudMapDB`). The record's dirty flag can't be used: PumpkinOS clears it as soon as the record is written to disk.

## Sending changes right away

New, changed and deleted events and contacts don't wait for the next sync. When Home is in front again, it looks at the modification numbers of Date Book's and Address Book's databases (`apps/ncpush.h`, two lookups). If either changed, it runs the Nextcloud app in the background with a custom launch code. The app writes only those records to `out/`, then drops `push`, and `ncsync.sh` uploads them without downloading anything. The status line keeps the last full sync; only a failure shows there (`ncsync.log` has `push: N sent`).

Notes and Deck changes still go with the full sync, because a note made on the Kindle only learns its Nextcloud id there. Nothing happens while Nextcloud isn't set up.

## Setup and credentials

Setup uses Nextcloud Login Flow v2:

1. The app shows a QR code with the login link.
2. You approve on your phone.
3. `ncsync.sh` receives an app password.

The password is written to `/mnt/us/sync.conf` with mode 600, outside the Palm folders, and never into the repo. You can revoke it under Nextcloud ▸ Settings ▸ Security.

For a manual setup, copy `sync.conf.example` (keys `SYNC_URL`, `SYNC_USER`, `SYNC_PASS`; with 0.82.4 the file is called `sync.conf`; an older `nextcloud.conf` with `NC_URL`, `NC_USER` and `NC_PASS` is copied to it at the first start, the old file stays where it is, and it is still read if `sync.conf` is missing). Optional settings:

| Setting | Effect |
|---|---|
| `NC_DEFAULT_CAL` | calendar for events created on the Kindle (default `personal`) |
| `NC_DEFAULT_AB` | address book for contacts created on the Kindle (default `contacts`) |
| `NC_CALENDARS` | sync only these calendars (default: all) |
| `NC_ADDRESSBOOKS` | sync only these address books (default: all) |

## What to sync

The Nextcloud app's **What to sync** (below the arrows, or Menu) turns each part on or off: Calendar (Date Book), Contacts (Address), Notes (Memo Pad), Deck, and Sketches and expenses (Files). A part that is off is neither downloaded nor sent; changes made on the Kindle meanwhile wait and go up once it is on again. The choice is kept in `PALM/Nextcloud/settings` and wins over `nextcloud.conf`.

Home says "synced" unless more steps failed than worked. What the last sync could not fetch is shown in the Nextcloud app under **Log**, and the main screen says so (from `PALM/Nextcloud/failed`); the details are in `ncsync.log`.

Very large note collections (well over a thousand) don't arrive: the server gives up on the single download (HTTP 504).

## Files: sketches and expenses

Note Pad and Expense work without Nextcloud: they keep their data on the Kindle and write `PALM/Sketches/*.svg` and `PALM/Expense/expenses.csv` there. When Nextcloud is set up, new or changed ones are copied to Nextcloud Files within about 30 seconds (and with each sync), into the folders *Palm Sketches* and *Palm Expense*. `NC_FILES=0` in `nextcloud.conf` turns that off.

## What maps to what

**Events**

| Nextcloud | Date Book |
|---|---|
| SUMMARY (empty → "(no title)") | description |
| DTSTART, DTEND | date, start and end time (converted to the Kindle's time zone; all-day events become untimed) |
| LOCATION + DESCRIPTION | note (location on the first line) |

**Contacts**

| Nextcloud | Address Book |
|---|---|
| N, or FN if N is empty | last name, first name |
| ORG | company |
| TITLE | title |
| TEL and EMAIL, in order | the five phone slots, labelled mobile, work, home, fax, pager, other or e-mail |
| first ADR | address, city, state, zip, country |
| NOTE | note |

Empty fields are skipped, because Address Book refuses empty strings.

**Notes**

| Nextcloud | Memo Pad |
|---|---|
| content (its first line is the title on both sides) | the memo's text |
| category | Memo Pad category of the same name, made if one of the 15 is free (longer names are cut to 15 characters; the full name is kept and sent back) |

A note over 4,000 characters comes shortened, with a line saying so, and is read-only on the Kindle. A memo made on the Kindle becomes a new note; deleting a memo deletes the note.

**Deck**

The Deck app's database, `NCDeckDB`, is rebuilt from Nextcloud on every sync: boards that aren't archived, their stacks in order, and the cards that aren't archived. Changes made in the Deck app are saved at once and queued as Deck API calls:

| On the Kindle | Sent to Deck |
|---|---|
| tick or untick a card | `PUT` the card with `done` set or cleared (needs a Deck version with "done"; older ones ignore it) |
| edit title or description | `PUT` the card (title, description, due date, owner, order) |
| move to another stack | `PUT …/reorder` with the new stack |
| new card | `POST` to the stack; edits before the next sync change that request |
| delete | `DELETE` the card |

Due dates are shown, not edited, on the Kindle. Labels, assignees, comments and attachments stay as they are in Nextcloud.

**Text encoding.** Palm text is Windows-1252, and Nextcloud uses UTF-8. The app converts in both directions, so umlauts and accents work. Characters Palm fonts don't have, such as emoji, are left out on the Kindle, and the item becomes read-only there so that an edit can't drop them in Nextcloud.

**Sort order.** Once after the update that fixed collation (marker `sorted-v2`), Address Book is re-sorted with Palm OS collation (case and accents ignored first), which its Look Up field relies on.

## Edits keep what Palm can't show

Palm records hold fewer fields than Nextcloud items. When you edit an item on the Kindle, the app takes the item from the last download (`in/o_*`) and replaces only the fields above. Everything else stays: photos, birthdays, extra addresses, alarms, attendees and categories.

Some items are read-only on the Kindle, so nothing gets lost:

- single instances of a repeating event
- contacts with more than 5 numbers and e-mails, or more than one address

## Conflicts and deletions

- **Deleted in Nextcloud:** the item is removed on the Kindle.
- **Deleted on the Kindle:** the item is deleted in Nextcloud (this includes Address Book's "archive" delete).
- **Edited on the Kindle, deleted in Nextcloud:** the Kindle's version wins and comes back to Nextcloud.

## Limits

- A repeating event created on the Kindle is sent as a series (daily, weekly, monthly or yearly, with its end date if it has one). Exceptions aren't sent, and "monthly by weekday" is sent as plain monthly.
- Events that span midnight end at 23:55 in Date Book.
- No alarms on the Kindle side; alarms set in Nextcloud are kept.
- If Date Book or Address Book were never opened, the sync creates their databases, with Address Book's field labels taken from the app.

## Performance

With large address books (1,000+ contacts), everything is looked up through in-memory indexes rather than per-item scans. The originals are kept as one file per collection, not one per item. The app shows each step: sending N of M, downloading, importing contact N of M.

Unchanged collections are not downloaded again. One PROPFIND per kind asks Nextcloud for each calendar's and address book's CTag; when it matches the last download (`PALM/Nextcloud/state/`), that collection is skipped, and since nothing for it lands in `in/`, the app doesn't import it either. Notes and each Deck board are asked with `If-None-Match` and come back as `304 Not Modified` when nothing changed; Deck is only rebuilt when a board changed. Once a day (and after a change of account) everything is downloaded anyway, because the calendar window moves on. The status line says how many collections changed: `ok 09:12: 1 changed, 6 unchanged, 2 sent`.
