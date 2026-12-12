# Software updates

From 0.28 on, Palm OS updates itself; SSH and wget are only needed once, to install 0.28.

## On the Kindle

- **System** (an app in Home) shows the installed version and the update state: *Up to date*, *0.29 available* with **Install**, the download with a bar, or *ready* with **Restart**. **Look for updates** cycles Daily, Weekly and Never. It also shows free storage, battery and Wi-Fi, and has **Exit to Kindle**.
- **Home** shows a card above the page bar while an update is available, downloading or ready. **Install** starts the download and opens System; **Restart** installs.
- Restart: Palm OS closes, the package is unpacked over `pumpkin/` and Palm OS starts again, in about a minute. Your data (`pumpkin/vfs/app_card`, `vfs/app_storage`) and the `.conf` files in `/mnt/us` are not in the package and stay as they are. If KOReader ran before Palm OS, Exit to Kindle still goes back to it.

Apps from Shelf update in Shelf, as before.

## How it works

| Step | Who | What |
|---|---|---|
| Check | `shelf.sh` | reads `dist/latest.txt` from GitHub (daily, weekly or on request) into `PALM/Update/latest`, compares its version with `pumpkin/VERSION`, writes `PALM/Update/state` |
| Install | `shelf.sh` | downloads the package to `/mnt/us/pumpkin-update.tgz`, checks its SHA-256 against `latest.txt`, writes `pumpkin-update.tgz.ok` |
| Restart | System or Home | writes `PALM/Kindle/launch` = `update` and closes Palm OS |
| Unpack | `run.sh` | checks the SHA-256 again, writes a short script to `/tmp` (it replaces `run.sh` itself), unpacks the package into `/mnt/us`, deletes it and starts the new `run.sh`; the Kindle UI stays paused. Meanwhile `bootui -u` from the new package shows Diskette installing, its bar following the files unpacked |

Nothing downloads before you tap Install. A failed download or a wrong checksum changes nothing, and the old version keeps running. `shelf.log` has each step (`update: ...`).

`UPDATE_URL` (environment or `pumpkin/shelf.conf`) points at another `dist/` folder, for a fork or a test server.

Releases: `python3 pumpkinos-kindle/release.py <staging>` (see [BUILDING.md](BUILDING.md)).
