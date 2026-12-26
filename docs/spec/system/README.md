# System components

The other folders under [spec](../) say what the screens look like. This folder says what runs underneath them.

## The pieces

```text
 Kindle             screen, touch, power, Wi-Fi, sound                      not ours
 run.sh             starts and stops everything, updates, hands back        shell
 helpers            one background script per job (mail, maps, audio, ...)  shell and Lua
 libkindle          puts Palm's picture on the panel, reads touch and keys  C
 PumpkinOS          the Palm OS API, with our patches                       C, upstream + patches
 apps               the Palm programs you see                               C
```

[ARCHITECTURE.md](../../ARCHITECTURE.md) has the layers in detail, the screen geometry and the rules for where a change belongs.
[INTERNALS.md](../../INTERNALS.md) explains single mechanisms.

## How an app and its helper talk

A Palm app never opens a network connection itself. It writes a small file under `PALM/<Name>/` and a helper answers in another:

- `request`: what the app asks for, one line per request;
- `status`: what the helper is doing or what became of it (`busy ...`, `ok ...`, `error: ...`);
- `active`: present while the app is open, so a helper can poll less or forget typed data;
- result files the app draws from (lists, pages, pictures).

A helper looks for its request every second or two and sleeps otherwise. Each helper's entry below, taken from its header, says which
files it reads and writes. Settings that reach the screen or the hardware work the same way (`PALM/rotate`, `PALM/lefthand`, `PALM/dark`).

## From start to stop

1. `run.sh` is started from KUAL or from the book launcher in the library. It makes sure only one Palm OS runs.
2. With encryption on, the vault asks for the passphrase and unpacks the data into RAM ([ENCRYPTION.md](../../ENCRYPTION.md)).
3. `run.sh` installs new apps from `bundled/` once, then starts the helpers and Palm OS.
4. An update is offered when `dist/latest.txt` on the `main` branch names a newer version; the package is checked against its SHA-256
   before it is installed ([UPDATES.md](../../UPDATES.md)).
5. Leaving Palm OS stops the helpers and returns to the Kindle or to KOReader.

## The parts

| Page | What is in it |
|---|---|
| [Start, stop and power](boot-and-power.md) | run script, boot screen, sleep, lock, alarms, USB |
| [Screen, touch, keyboard and Bluetooth](screen-and-input.md) | libkindle, keyboard art, dock, headsets and keyboards |
| [Changes to PumpkinOS](os-changes.md) | the patches, one line each |
| [Encryption, secrets and certificates](storage-and-safety.md) | vault, private files, TLS checks |
| [Accounts, sync and online services](accounts-and-services.md) | accounts, mail, social, feeds, games, phone, screen sharing, the Claude bridge |
| [Sound, books and reference](media-and-reading.md) | playback, library, dictionaries, wiki |
| [Maps, transit, offgrid and mesh](maps-and-travel.md) | map packs, departures, routing, radio nodes |
| [App Shelf, updates and own apps](shelf-and-updates.md) | store, releases, Create and community apps |
| [Code the apps share](shared-code.md) | `apps/*.h` |
| [Apps](apps.md) | every Palm app and its modules |
| [Tools and tests](tools-and-tests.md) | host tests, mock servers, generators |

## Keeping it current

All pages except this one are made from the source files: `python3 tools/spec_components.py`. Change the header comment of a file to
change its entry. `python3 tools/spec_components.py --check` fails when a file has no description or a page is out of date.

These pages describe what the code is meant to do, as its headers say. They are not a test report: much of it is checked only on a
computer and in the simulator, not on every device.
