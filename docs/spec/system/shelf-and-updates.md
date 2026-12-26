# App Shelf, updates and own apps

How apps and releases reach a device.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## apps/Create/check.lua

`apps/Create/check.lua`

```text
check.lua app.prc : open a packed app with stand-in drawing, tap everything on the first two screens,
print what it showed. Exit code 1 if it stopped.
```

## apps/Create/examples/hostile.lua

`apps/Create/examples/hostile.lua`

Test app for the Create sandbox: things a bad generation might try.

## apps/Create/examples/tally.lua

`apps/Create/examples/tally.lua`

Example app for Create: a tally counter.

## apps/Create/kit.lua

`apps/Create/kit.lua`

```text
Create kit: runs a described app inside a sandbox and draws it in the Palm style.
The packer puts "local SOURCE = [[...the app...]]" in front of this file. The app sees only what is in `env`
below: no files, no system, no network, no other databases.
```

## community/build.py

`community/build.py`

```text
The community apps: community/<id>.lua -> store/apps/community-<id>.prc and their lines in store/apps.txt.

  build.py --check     validate and run every app (needs lua; CI builds the Kindle's, see .github/workflows)
  build.py             validate and pack (does not run the apps); then run store/make_index.py

Only the source is ever taken from a contributor: the database is packed here, with the kit of this repository.
```

## community/coffee-tally.lua

`community/coffee-tally.lua`

```text
 name: Coffee Tally
 by: pocket-pumpkin
 about: Count your cups of coffee, with the last ones listed.
|shape 10 18 32 18 30 40 27 43 15 43 12 40
|tint shape 10 18 32 18 30 40 27 43 15 43 12 40
|curve 32 22 45 25 30 34
|curve 17 13 14 10 17 6
|curve 25 13 22 10 25 6
```

## community/lua.sh

`community/lua.sh`

```text
lua.sh OUT: build the Lua the Kindle runs (PumpkinOS's copy, 32-bit integers) as the program OUT, for the checks.
```

## fetch-sources.sh

`fetch-sources.sh`

```text
Downloads upstream sources into src/ (not tracked in this repo).
NOTE: PumpkinOS has files that differ only by case; extract it on a case-sensitive filesystem (Linux), not default macOS.
```

## create.lua

`pumpkinos-kindle/create.lua`

```text
create.lua: the text work of create.sh (Lua 5.1 and up, no libraries).
  create.lua ask MODEL GUIDE SAY [OLD]   the request for an OpenAI-compatible server (stdout)
  create.lua bridge SAY [OLD]            the request for the Claude bridge
  create.lua openai < answer.json        the app's Lua out of the server's answer, for the Palm (Windows-1252)
  create.lua code < app.lua              the bridge's answer, for the Palm
  create.lua heard < words.txt           what the bridge heard, for the Palm
SAY and OLD are as the app wrote them (Windows-1252).
```

## create.sh

`pumpkinos-kindle/create.sh`

```text
create.sh: network side of the Create app. Started by run.sh. It asks an AI for an app and nothing else: an account
of the Accounts app with the use "ai" (OpenRouter or another OpenAI-compatible server) when there is one, else the
Claude bridge (the account the Claude app uses). Only the description, and the app being changed, are sent.
  PALM/Create/request   "make", "change" or "hear", written by the app, with say.txt (and old.lua) beside it
  PALM/Create/mic       exists where a headset microphone can be used (the Speak button); heard.txt: what was heard
  PALM/Create/made.lua  the answer;  PALM/Create/status   busy | ok | error: ...
The key is never on a command line or in a log.
```

## release.py

`pumpkinos-kindle/release.py`

```text
release.py STAGING [REPO]: build the Kindle package and the update file for the System app.

STAGING is the folder holding pumpkin/ and extensions/ (see docs/BUILDING.md). The version and the
"What's new" lines come from the first section of CHANGELOG.md ("## 0.28: title" and its "- " lines).
Writes pumpkin/VERSION, dist/pumpkin-kindle-armhf.tar.gz and dist/latest.txt:

  version 0.28
  file pumpkin-kindle-armhf.tar.gz
  size 2345678
  sha256 ...
  - What changed, one line each
```

## shelf.sh

`pumpkinos-kindle/shelf.sh`

```text
shelf.sh: network side of Shelf (more apps, from this repository and other sources: docs/SHELF-SOURCES.md).
Started by run.sh. Waits for the Palm app to drop PALM/Shelf/request:
  index      fetch every source's index.txt and merge them into PALM/Shelf/index.txt
  get <id>   fetch that app's files (index columns 5 and 6) into PALM/Shelf/dl/, each checked against its
             SHA-256; Shelf then installs them. A file that doesn't match is deleted.
  usb        your own Palm files: the .prc and .pdb in /mnt/us/palm (put there over USB) are copied into
             PALM/Shelf/dl/usb/ and listed in PALM/Shelf/usb.txt; Shelf installs them. The originals move to
             /mnt/us/palm/installed/, so the folder shows what is still to come.
  unstale F..  database folders in vfs/app_storage that Palm OS doesn't know (left over, they block a new
             install) are moved aside to pumpkin/stale/ (encrypted: PALM/Shelf/stale); see unstale() below.
Then writes PALM/Shelf/status ("ok ..." or "error ...") and PALM/Shelf/done.
SHELF_URL (environment or pumpkin/shelf.conf) points the main source elsewhere, e.g. a fork or a test server.
SHELF_SOURCES in shelf.conf adds sources of your own: name=url, separated by spaces.

Software updates (the System app, and Home's update card) go through PALM/Update:
  request "check"    read dist/latest.txt (version, size, sha256, what's new) into PALM/Update/latest
  request "install"  download the package to /mnt/us/pumpkin-update.tgz, check its SHA-256, write
                     pumpkin-update.ok; run.sh unpacks it once Palm OS has closed (launch "update")
  request "info"     free storage, Wi-Fi state and the radio (radio 0: flight mode) into PALM/System/info
  PALM/Update/state  "current 0.28" | "available 0.29" | "downloading 45" | "ready 0.29" | "error ..."
  PALM/Update/auto   "daily" (default), "weekly" or "off": how often to check on its own
Nothing is downloaded until "install". UPDATE_URL points at the dist folder (forks, test servers).
```

## store/make_index.py

`store/make_index.py`

```text
make_index.py: store/apps.txt + the files in store/apps/ -> store/index.txt (sizes, SHA-256 sums and when the
files last changed: Shelf offers an update for an app from the base package when the store's file is newer)
  make_index.py [DIR]   DIR holds apps.txt, apps/ and (optional) changes.txt, default: this folder. The same
index serves as a Shelf source in any repository (docs/SHELF-SOURCES.md).
```
