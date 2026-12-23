# Our apps on real Palm devices

A first sorting from the sources (December 2026). Nothing here is built yet.

## What stands in the way

- The PRCs in `store/` hold ARM code for PumpkinOS. A real Palm needs a 68k build (prc-tools / `m68k-palmos-gcc`), or an ARM PNO build for the later ARM models.
- The apps are laid out for 402 x 468 units in double density (`kui.h`). A real Palm has 160 x 160 or 320 x 320, little RAM and, mostly, no VFS card.
- Helper scripts do not exist there.

## Group A: self-contained, good candidates

| App | Note |
|---|---|
| FreeCell, FourRow, LightsOut, T2048, Mahjong, Nonogram, Mainhattan, Synergy | games, no files, no helpers |
| Calc, Graffiti (teacher), Today | tools without files |
| Expense, NotePad | Palm databases only |
| Deck | own databases; the cards come in through the Nextcloud sync, so it works with what is on the device |

## Group B: files only, no helper process

Body, Clock, Emergency, Template, Travel, Highlights, Knowledge, Monitor, HomeCtl. They read and write files under `/PALM/...`; on a real Palm this has to become Palm databases.

## Group C: need the helper scripts

Mail, Mastodon, Wiki, Reader, News, Listen, Ride, Phone, Claude, Departures, Accounts, App Shelf, System, Home, Lock. They talk to shell scripts (network, Bluetooth, audio, update) through request files. Without those scripts they do nothing. A Palm with a Wi-Fi card would need a new app, not a port.

## State of the toolchain (checked in the build VM)

No 68k compiler is installed there (`m68k-palmos-gcc`, `m68k-elf-gcc` and `m68k-linux-gnu-gcc` are all missing). `pilrc` and `prcbuild` from PumpkinOS are there. Getting a toolchain means downloading one (prc-tools or a Palm SDK), which needs a decision first.

## Suggested first step

FreeCell as a 68k build: no files, no helpers, one screen. It shows how much work resolution, font and memory really are.
