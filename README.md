# kindle-palmos
Palm OS on a Kindle (11th gen, 3:4, 1072x1448) via the Mu emulator (m515 = OS 4).

- `./fetch-sources.sh` downloads Mu, FBInk and PumpkinOS into `src/` (untracked)
- `./setup.sh` installs zig as the cross compiler; `make` builds `build/libmu.a` (armv7 hf, static musl)
- ROM: bring your own Palm m515 dump (palmos41-en-m515.rom + bootloader). Not included.

## Next
1. frontend/main.c: load ROM, emulatorInit, loop emulatorRunFrame, blit framebuffer with FBInk, map touch to pen
2. fetch FBInk submodules, cross-compile it
3. KUAL launcher entry, test on device

## Kindle 11th gen facts (from SSH)
armv7l hf + NEON, kernel 4.9.77, glibc 2.20 -> zig target `arm-linux-gnueabihf.2.20 -mcpu=cortex_a53`.
/dev/fb0 1072x2896 8bpp (2 pages of 1448), input event0/event1, 474MB RAM (~67MB free with stock UI).

## Status
- Mu core cross-compiles to ARM (`make`); not run yet. PumpkinOS builds natively (libfb ok); Kindle cross-build pending.
- `dist/hello_kindle`: test binary (glibc 2.20 armhf). Run it on the Kindle to verify the toolchain.

## PumpkinOS build (untested on device)
`dist/pumpkin-kindle-armhf.tar.gz`: PumpkinOS cross-built with zig (armv7 hf, glibc 2.20, libfb backend, 32-bit).
Cross-build recipe (run on Linux, after `./fetch-sources.sh` and `./setup.sh`): build natively first for the host tools (pilrc, prcbuild),
then `make MACHINE=armv7l BITS=32 CC=<zig cc wrapper> AR=<zig ar wrapper> STRIP=true ERROR= WINDOW_MODULE=libfb BASE_MODULES="libpit lua libpumpkin libos BOOT Launcher Preferences Command LuaSyntax Japanese compat" EXTRA_MODULES="libfb linux"` (rerun once; parallel link order races).
Still needed: e-ink refresh in libfb (FBInk / MXCFB), touch input mapping, a Kindle launch script.

## Apps to bundle (FOSS only)
Candidates found on PalmOpenSource / SourceForge, check each license before bundling:
- Frotz / CliFrotz (Infocom interpreter, GPL), good fit for e-ink
- Plucker (reader, GPL) and Weasel Reader (GPL)
- Vexed (puzzle), Boulder Palm (Boulder Dash clone, GPL)
- Simon Tatham's Portable Puzzles, Palm port (MIT)
PumpkinOS already ships Palm SDK sample apps (MemoPad, AddressBook, MineHunt...). Real Palm .prc apps need 68k support in PumpkinOS (unverified).

## Toolchain note
zig 0.17 links its own std runtime (TLS, 0x74 relocs) into shared libs and the Kindle's glibc 2.20 loader rejects it (`unexpected reloc type 0x74`). Use `pip install ziglang==0.13.0` (venv `~/zig13`). Wrappers are just `zig cc -target arm-linux-gnueabihf.2.20 -mcpu=cortex_a53` and `zig ar`.
`pumpkin-soname.patch` (apply to PumpkinOS) gives each library an explicit soname (DT_NEEDED `libpit.so`, not `../../bin/libpit.so`) and builds stb_image without thread-locals (-DSTBI_NO_THREAD_LOCALS), which crashed the Kindle loader.

## Toolchain: use koxtoolchain, not zig
zig/lld-built shared libraries crashed the Kindle's glibc 2.20 loader (ld.so segfault during relocation, any lib). The working build uses KOReader's prebuilt GCC toolchain:
`https://github.com/koreader/koxtoolchain/releases/download/2026.08/kindlehf.tar.zst` (x86_64 Linux host, extract to /opt).
Build PumpkinOS: native `make ERROR= BASE_MODULES="pilrc prcbuild" EXTRA_MODULES=` for host tools, then
`make MACHINE=armv7l BITS=32 CC=arm-kindlehf-linux-gnueabihf-gcc AR=...-ar STRIP=...-strip ERROR= WINDOW_MODULE=libfb BASE_MODULES="libpit lua libpumpkin libos BOOT Launcher Preferences Command LuaSyntax Japanese compat" EXTRA_MODULES="libfb linux"` (run twice).
On the Kindle: unpack and run `pumpkin/run.sh`.

## Kindle display module
`pumpkinos-kindle/libkindle` is a PumpkinOS window provider for the Kindle: draws a 320x480 logical Palm screen scaled 3x through FBInk (8bpp gray, partial e-ink refreshes, full flash every 30), reads multitouch from the auto-detected touch device. Copy it to PumpkinOS `src/libkindle`, build FBInk with `make CROSS_TC=arm-kindlehf-linux-gnueabihf KINDLE=1 MINIMAL=1 sharedlib`, then `make -C libkindle ... FBINK=<path>` and ship `libfbink.so.1` in `bin/`. `run.sh` pauses the Kindle UI (cvm/awesome) while PumpkinOS runs.

## Layout and apps (v0.2)
- No Palm silkscreen: the app screen is panel/3 (357x442 logical at 3x) and libkindle draws a button bar: HOME, MENU, FIND, KEYS (on-screen keyboard), UP, DOWN. `event-vchr.patch` lets those virtual keys through PumpkinOS.
- Bundled: PumpkinOS MemoPad, AddressBook, ToDoList, DateBook, MineHunt, Edit; Vexed 2.2 (GPL-2.0) with level packs; Simon Tatham's Puzzles Palm port (MIT). Licenses in `pumpkin/licenses/`.

## v0.3: Palm layout fitted to the panel
- PumpkinOS patch (`pumpkinos-kindle/pumpkinos-kindle.patch`): the DIA (Graffiti + icon bar) may sit on a wider screen, centered; apps get the full width (402x320, or 402x450 with Graffiti collapsed via the down-arrow). Also lets virtual keys (menu/find/keyboard) through.
- libkindle draws the DIA inverted (dark-on-light for e-ink) and scales 402x544 to 1070x1448.
- `libkindlesim`: desktop simulator of libkindle (fake framebuffer -> PGM frames, scripted taps via SIM_TAPS) to test without a device.

![simulator](docs/sim-launcher.png)

## Games (v0.4)
`apps/`: three games written for this port in the classic Palm look (title tab, system fonts, New button, Game menu), drawn black-on-white for e-ink: **2048** (swipe or tap a side), **Four in a Row** (you against a 6-ply search), **Lights Out** (endless solvable levels). Build: copy a folder plus `common.h` into PumpkinOS `src/` and `appmain.h` next to it, then `make -C <dir>` with the same cross flags.

## Home launcher (v0.5)
`apps/Home`: classic Palm launcher used instead of the stock one (`launcher = "Home"` in `pumpkin_kindle.lua`): time in the title tab, a category picker (All / Apps / Games / Nextcloud), a 4-column icon grid with paging, and a status line. The dock is the strip under the Graffiti area, drawn as in the design canvas: flat icon row (Home, Menu, Find, Keyboard, show/hide chevron) and four round buttons with the up/down pill: Date Book, Address Book, To Do, Memo Pad. `dockgen/gen.py` renders it from the canvas icons into `dock_img.h` (in the patch); libkindle extends the strip to the screen edges. Stock PumpkinOS never acted on hard-button keys, and its show/hide trigger was switched off by every form; the patch fixes both. Buttons follow Preferences ▸ Buttons (defaults date/addr/todo/memo). Hiding Graffiti doesn't make apps taller yet (PumpkinOS limit).

![dock](docs/dock.png)
Known limit: in PumpkinOS mode 1 an app's screen cannot grow after launch, so Home does not use the extra rows when Graffiti is collapsed.

![Home](docs/home-launcher.png)

## Nextcloud Calendar and Contacts sync (v0.7)
Two-way sync between Nextcloud Calendar (CalDAV) and Date Book, and between Nextcloud Contacts (CardDAV) and Address Book.
- `apps/NCSync`: the **Nextcloud** Palm app (Sync now). It compiles Date Book's own `DateDB.c` and Address Book's own `AddressDB.c` (copy them with the `Date*.h`, `sections.h`, `ToDo.h`, `Addr*.h`, `AddressDB.h`, `AddressRsc.h`, `sec.h`, `SysDebug.h` headers from PumpkinOS `src/DateBook` and `src/AddressBook`), so records always match the apps' formats.
- `ncsync.sh`: network side on the Kindle, started by `run.sh`; uses `curl`. Pulls every calendar from 30 days back to 180 days ahead with repeating events expanded (times in UTC) and every address book (`?export`), and pushes new, changed and deleted events and contacts.
- Edits keep what Palm can't show: the last download of each calendar and address book is kept as `PALM/Nextcloud/in/o_*`, and an edit made on the Kindle replaces only the fields Palm knows (title, times, note; name, company, title, phones, e-mails, address, note). Photos, birthdays, alarms, attendees and other fields stay.
- Contacts: up to 5 phone numbers and e-mails go into Address Book's five phone slots (mobile, work, home, fax, pager, other, e-mail labels); the first address into the address fields. A contact with more than 5 numbers/e-mails or more than one address is read-only on the Kindle, so nothing gets lost. New contacts go to the `contacts` address book (`NC_DEFAULT_AB` to change).
- The Nextcloud app shows each step while it runs (sending N of M, downloading, contact N of M). Large address books (1,000+ contacts) import with in-memory indexes rather than per-item lookups.
- The sync creates Date Book's and Address Book's databases if those apps were never opened.
- An edit made on the Kindle wins over a deletion made in Nextcloud at the same time.
- Setup on the Kindle: Nextcloud ▸ Set up, enter the server address, Connect, scan the QR code with a phone, sign in and Grant access (Nextcloud Login Flow v2). `ncsync.sh` receives an app password and writes `/mnt/us/nextcloud.conf` (mode 600; `nextcloud.conf.example` shows the format for manual setup). QR codes: Nayuki's qrcodegen (MIT).

![setup](docs/nextcloud-setup.png)
- Limits: instances of repeating Nextcloud events are read-only on the Kindle; a repeating event created on the Kindle is sent as a series. Events spanning midnight end at 23:55 in Date Book.
- PumpkinOS Address Book fixes in the patch: phone labels were stored in the wrong bits (new entries showed Work, Work, E-mail, Work, Fax), and deleting from the record view failed (`memErrChunkLocked`).

## Lock screen, KUAL, exit (v0.8)
- **Lock screen:** the power button puts the Kindle to sleep with a Palm screen: date, large clock, the next Date Book events (7 days) and the Nextcloud sync status. E-ink keeps it without power. The next press goes back to the app you were in. How: `run.sh` listens to powerd (`lipc-wait-event … goingToScreenSaver,outOfScreenSaver`) and writes to a FIFO; libkindle turns that into hard key 7 and does a full flash once the screen is drawn; `SysHandleEvent` runs `apps/Lock` (creator `Klck`, hidden from Home) nested in the current app. Lock compiles Date Book's `DateDB.c` like the Nextcloud app.

![lock](docs/lock.png)
- **KUAL:** the package installs `extensions/palmos` (menu *Palm OS ▸ Start Palm OS / Stop Palm OS*), which starts `pumpkin/kual.sh`.
- **Exit:** Home menu ▸ *Exit to Kindle* closes PumpkinOS; `run.sh` resumes KOReader, or shows the Kindle home screen if Palm OS was started from KUAL. Tapping the Home icon while already in Home no longer quits.
