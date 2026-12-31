# Building

Everything here is cross-compiled on an x86_64 Linux machine. Use a case-sensitive filesystem: PumpkinOS has files whose names differ only by case.

## Sources

`./fetch-sources.sh` downloads PumpkinOS and FBInk into `src/` (untracked). It also downloads Mu, which is left over from the first attempt and not needed.

The PumpkinOS patch in this repo is made against upstream commit `8e21469` (migueletto/PumpkinOS). Later commits may need small fixes.

```sh
cd src/PumpkinOS
patch -p1 < ../../pumpkinos-kindle/pumpkinos-kindle.patch   # not git apply: inside this repository it skips every file
cp -r ../../pumpkinos-kindle/libkindle ../../pumpkinos-kindle/libkindlesim src/
cp ../../pumpkinos-kindle/pumpkin_kindle.lua ../../pumpkinos-kindle/pumpkin_sim.lua script/
```

## Toolchain

Use KOReader's prebuilt GCC for Kindle hard-float. zig/lld-built shared libraries crash the Kindle's glibc 2.20 loader.

```sh
# https://github.com/koreader/koxtoolchain/releases/download/2026.08/kindlehf.tar.zst
# extract to /opt/x-tools/arm-kindlehf-linux-gnueabihf
T=/opt/x-tools/arm-kindlehf-linux-gnueabihf/bin/arm-kindlehf-linux-gnueabihf
```

Target facts: armv7l hard-float, kernel 4.9, glibc 2.20, `/dev/fb0` 1072×1448 at 8 bpp.

## FBInk

```sh
cd src/FBInk && make CROSS_TC=arm-kindlehf-linux-gnueabihf KINDLE=1 MINIMAL=1 sharedlib
```

This produces `Release/libfbink.so.1`, which ships in `pumpkin/bin/`. The libkindle Makefile looks for FBInk in `FBINK=` (default `/home/claude/FBInk`), so set it to your path.

## Apps

Copy each app folder from `apps/` into PumpkinOS `src/`, all the headers (`apps/*.h`) next to them, together with `apps/common.h` and `apps/appmain.h` (one level up, as `src/appmain.h`). Home and Lock also need `apps/pin.h` in their folders. Home and System use `apps/dock.h`: copy it one level up, next to `common.h`.

**Lock**, **Emergency** and **System** also compile the QR code library: copy `qrcodegen.c` and `qrcodegen.h` from `apps/NCSync` into all three folders, and `apps/emergency.h` next to them in `src/`.

**Nextcloud**, **Lock**, **Today**, **Desk**, **Home** and **Departures** compile Date Book's own database code, and Nextcloud also Address Book's. Copy these files into their folders:

- From `src/DateBook`: `DateDB.c`, `Date*.h`, `Datebook.h`, `DatebookRsc.h`, `sections.h`, `ToDo.h`
- From `src/AddressBook` (Nextcloud only): `AddressDB.c`, `Addr*.h`, `Address*.h`, `sec.h`, `SysDebug.h`
- From `src/MemoPad` (Nextcloud only): `MemoDB.c`, `MemoDB.h`, `MemoMain.h`

**Deck** shares `deckdb.h` with Nextcloud and uses `apps/common.h` like the games. **Intro** needs nothing else: its pictures are in `intro_data.h`, made by `apps/Intro/tools/pack.py` from the promo video and simulator screenshots.

Lock, Today and Home share `apps/wxquote.h` (weather and quote; icons in `apps/wx_icons.h` from `gen_wxicons.py`) and `apps/agenda.h` (next events, open To Dos); copy them next to the app folders in `src/`.

Home, Calculator, Note Pad, Expense, Clock, App Shelf, Today, Emergency, Travel, Wiki, Ride, Reader, Monitor, Graffiti and Body share `apps/kui.h` (drawing, buttons, checkboxes and segment digits in double-density coordinates); copy it and `apps/ktokens.h`, which it includes, next to the app folders in `src/`. `apps/mkicon.py` draws their launcher icons. Home's other start screens (System > Settings > Home screen) are in `apps/Home/launchers.h`. Reader and Wiki also need the folder `apps/readfonts` next to their app folders (as `src/readfonts`): it holds their larger text sizes, made by `apps/readfonts/gen.py`, and `apps/readfont.h` loads them.

## Cross-build

First build the host tools natively (pilrc, prcbuild). Then:

```sh
make MACHINE=armv7l BITS=32 CC=$T-gcc AR=$T-ar STRIP=$T-strip ERROR= WINDOW_MODULE=libfb \
  OPTIMIZATION=-O2 LOGTRAP= BUILD_DEBUG= \
  BASE_MODULES="libpit lua libpumpkin libos BOOT Launcher Preferences Command LuaSyntax Japanese compat \
    MemoPad AddressBook ToDoList DateBook MineHunt Edit T2048 FourRow LightsOut Home NCSync Lock Deck Intro Mainhattan Synergy Claude NotePad Calc Clock Expense Shelf Today System Emergency Travel Wiki Ride Reader Monitor Graffiti Body \
    Departures FreeCell Highlights HomeCtl Mahjong Mastodon Listen News Nonogram Phone" \
  EXTRA_MODULES="libkindle linux"
```

The shipped `libpumpkin.so` is built with `OPTIMIZATION="-O2 -march=armv7-a -mfpu=neon-vfpv4 -mfloat-abi=hard -mtune=cortex-a53 -fno-semantic-interposition"` (this Kindle's Cortex-A53 has NEON and VFPv4; other Kindles may not). `OPTIMIZATION=-O2 LOGTRAP= BUILD_DEBUG=` makes an optimized build. Without them, PumpkinOS builds with `-g` (no optimization) and logs every Palm OS trap, which is much slower. `TYPE=release` would also do that, but it defines `MUTE_DEBUG`, which removes all logging, including errors and the power events in `pumpkin.log`. After changing these flags, delete the modules' `.o` files first.

Run it twice: the parallel link steps race the first time. To rebuild one module, use `make -C src/<module>` with the same variables. The Makefiles don't track header changes, so `touch` the `.c` files after changing a header.

**One app, without building all of PumpkinOS** (also works on an arm64 host with `arm-linux-gnueabihf-gcc`): build `src/pilrc` and `src/prcbuild` (`make HOSTCC=gcc`), generate the two headers (`make -C src/libpumpkin launch_serde.c notif_serde.c`), copy `libpumpkin.so` and `libpit.so` from the Kindle's `pumpkin/bin/`, and run `make` in the app's folder with the variables above plus `OSNAME=GNU/Linux LIBS="-Wl,--no-as-needed -L<folder of the two> -lpumpkin -lpit -lc"`. `run.sh` deletes `vfs/app_install/Claude.prc` (and other store apps) at start, so copy a rebuilt one there under another name.

## Simulator

On an arm64 Linux host build with `MACHINE=aarch64 BITS=64 OSNAME=GNU/Linux`, from `src/`, without `HOSTCC`, with `WARN_FLAGS="-U_FORTIFY_SOURCE -D_FORTIFY_SOURCE=0"` (the 64-bit build otherwise stops with "buffer overflow detected"). Copy `dock_hi.h` from `libkindle` into `libkindlesim`, and `mkdir /tmp/sim` before starting.

`libkindlesim` is libkindle with a fake FBInk. It writes every e-ink refresh as a PGM frame to `/tmp/sim` and replays scripted input, so you can test without a Kindle. Build natively, with the same module list but `EXTRA_MODULES="libkindlesim linux"`, then:

```sh
printf '3000 110 580\n2000 125 812\n' > /tmp/taps.txt   # "delay_ms x y" taps in panel pixels; "delay_ms T text" types
mkfifo /tmp/pp                                          # optional: power button, write L (sleep) / U (wake)
KINDLE_POWER_FIFO=/tmp/pp SIM_TAPS=/tmp/taps.txt LD_LIBRARY_PATH=$PWD/bin TZ=Europe/Berlin \
  ./pumpkin -d 1 -f /tmp/sim.log -s libscriptlua ./script/pumpkin_sim.lua
```

**Another panel size:** add `SIM_PANEL=1264x1680` (any `WIDTHxHEIGHT`) to that line; without it the panel is 1072×1448 as before. Taps stay in panel pixels of that size, frames come out at that size. What changes with the size, and what was seen at 1264×1680, 758×1024 and turned: [DEVICES.md, Other panel sizes](DEVICES.md#other-panel-sizes).

## App Shelf (the app store)

The package ships the core apps only; the rest are in `store/apps/` as armhf PRCs (and Vexed's level packs). `store/apps.txt` lists them (id, name, category, files, creator, text); `python3 store/make_index.py` adds sizes and SHA-256 sums and writes `store/index.txt`. After rebuilding an app, copy its `.prc` to `store/apps/`, run `make_index.py` and commit both: App Shelf on the Kindle offers an update when an app's checksum changed. Add a line to `store/changes.txt` too: App Shelf shows it under **What's new** on the app's page and in the box of updates. An app that needs a newer system says "(needs 0.43)" in its text (or has that release as a seventh column in `apps.txt`); App Shelf then offers **System** instead of **Update**.

To add an app: put its files in `store/apps/` (no spaces in the names), add a line to `apps.txt`, run `make_index.py`. For a test against a local server, put `SHELF_URL=http://...` in `pumpkin/shelf.conf`.

For sync tests, run `ncsync.sh` from the PumpkinOS folder against a fake DAV server. Its paths are relative: `./vfs/app_card/PALM/Nextcloud`.

## Dock artwork

`pumpkinos-kindle/dockgen/gen.py` builds the dock from the pictures in `dockgen/icons/` (PIL only): `dock_img.h` (16 gray levels, 320×76, what dia.c draws) and `dock_hi.h` (1072×203, the Kindle's own pixels). After a change, copy `dock_img.h` to libpumpkin (it is part of the patch) and both headers to libkindle and libkindlesim, then rebuild. The dock height also lives in dia.c (`DIA_GHEIGHT`) and libkindle (`DOCK_TEX_H`); see ARCHITECTURE.md.

`pumpkinos-kindle/kbd/gen_kbdfont.py` makes `kbd_font.h` (the keyboard letters) for libpumpkin.

## Start screen and encryption helpers

`pumpkinos-kindle/bootui/` is the start screen (a 90s self test with a touch test on the first start, then a loading bar until Palm OS draws; libkindle tells it to finish). `bootui -m` is the "mount the drive?" dialog that `usb.sh` shows when a cable goes in; it ships as `bin/usbask`, built in the VM with `tools/build-usbask.sh`. `bin/bootui` itself is built the same way (`sh tools/build-usbask.sh pumpkinos-kindle/bootui bootui`, with `/tmp/kl/klibc/libc-2.20.so` taken from the Kindle's own `/lib`): a first try that linked with zig alone gave a binary that crashed with "Segmentation fault" on the Paperwhite 2024, the documented way did not. `pumpkinos-kindle/vault/` holds `vault` and `vaultui` for the data encryption. Both draw with FBInk and build with `make` (set `T` to the toolchain prefix and `FBINK` to the FBInk tree); `make sim` builds desktop versions that save PGM frames. The pixel font is GNU Unifont, made into `font8x16.h` by `gen_font.py`.

## Package

The tarball holds two folders that unpack into `/mnt/us`:

```
pumpkin/
  run.sh  reset.sh  kual.sh  ncsync.sh  sync.conf.example  pumpkin
  bin/      libpit.so libpumpkin.so libos.so libkindle.so libscriptlua.so libfbink.so.1 bootui usbask vault vaultui
  script/   pumpkin_kindle.lua
  vfs/app_install/   *.prc (apps), *.pdb (Vexed levels)
  licenses/
extensions/palmos/   config.xml menu.json   (KUAL)
```

```sh
python3 pumpkinos-kindle/release.py <staging>
```

Which number to choose and the release checklist: [VERSIONING.md](VERSIONING.md).

`release.py` first checks the staging folder: an app in `base/` and its copy in `vfs/app_install/` must be identical (updates install the second one), and every script that `run.sh` reads must be there. It lists the scripts that differ from the repository, which is meant only when a change waits for its binary. It then takes the version and the "What's new" lines from the first section of `CHANGELOG.md`, writes `pumpkin/VERSION`, builds `dist/pumpkin-kindle-armhf.tar.gz` and writes `dist/latest.txt` (version, size, SHA-256, notes). The System app on the Kindle reads `latest.txt` to offer the update (see [UPDATES.md](UPDATES.md)), so start a release with a new CHANGELOG section.

PumpkinOS installs anything in `vfs/app_install` on start, so updating a `.prc` there updates the app.

## Old files

The first attempt (the Mu emulator built with zig: `Makefile`, `setup.sh`, `pumpkin-soname.patch`) and the toolchain smoke test `dist/hello_kindle` were removed; they are in the git history before this change.

`pumpkinos-kindle/keyfx.patch` goes on top of the main patch (`patch -p1 < ../../pumpkinos-kindle/keyfx.patch`, from the PumpkinOS folder): the key under the pen is inverted on the keyboard only when `PALM/keyfx` exists (System > Settings > Typing and sound > Key press). Without it a touch makes no extra e-ink refresh.

`pumpkinos-kindle/kbdhid.patch` goes on top of those two, the same way: it lets the key presses of a real keyboard through and makes the left and right arrows move the cursor in a text field. The keyboard itself is read by libkindle (`libkindle/kbdhid.h`).


`pumpkinos-kindle/homekey.patch` goes on top of those: it marks the stop request that the Home key makes, so Home can ignore it (`HOME_KEY_STOP` in `apps/Home/game.c`).

`pumpkinos-kindle/shortcuts.patch` goes on top of those: Ctrl or Cmd with a letter on a real keyboard (menu commands, select all, copy, cut, paste) the key that goes back to the app before, and walking an open menu with the arrows.

`pumpkinos-kindle/keys.patch` goes on top of that: while Cmd or the Windows key is held, a sheet with the shortcuts, including the app's own menu commands; with a keyboard connected the menus show a key cap in place of the Graffiti stroke.

`pumpkinos-kindle/rotate.patch` goes on top of that: the picture can be turned while Palm OS runs (Quick settings > Turn, file `PALM/rotate`). `libkindle/turn.h` turns what is drawn into the panel's memory; Palm OS only changes its logical width. On its side the on-screen keys are split, a half at each edge: dia.c writes where each row is cut to `PALM/kbdsplit`, libkindle draws the halves. Not yet covered: the touches and picture of Screen in browser are untested when turned, and the start and passphrase screens stay upright.

`pumpkinos-kindle/readbar.patch` (after keyfx.patch, with `dockgen/lean_img.h` next to `dia.c`) gives the input area the slim reading bar that replaces the dock while a book is open in Reader.

`pumpkinos-kindle/pixelstyle.patch` goes on top of all of those: a taller screen than Palm's 480 + 64 for the pixel style Sharp ([SHARP.md](SHARP.md)). libos keeps a height other than 480 that the start script asks for, and the input area (dia.c) sits at the bottom of the window's full height. With Retro's 480 nothing changes.

`pumpkinos-kindle/kbdhold.patch` (after kbdfit) reads `PALM/holdms` for the long-press time of the keyboard (System > Settings > Typing and sound > Long press; 450 ms without the file).

`pumpkinos-kindle/kbdholdnear.patch` (after kbdhold) puts the variants of a held key (umlauts and so on) above that key instead of across the whole keyboard, the most used one nearest to it (`dia_sel_center()` in dia.c says where the held key is).

`pumpkinos-kindle/kbdrepeat.patch` (after kbdholdnear) makes the held delete key delete on, one character about every 110 ms after the long-press time.

`pumpkinos-kindle/kbdclosed.patch` (after kbdrepeat) starts the input area closed unless the file `PALM/kbopen` exists (System > Settings > Typing and sound > Keyboard closed at start), so the keyboard is not drawn at the start only to be closed a moment later by Home.

`pumpkinos-kindle/keyoutline.patch` (after kbdclosed) lets a touched key show an outline instead of being filled: `PALM/keyfx` containing the word `outline` (System > Settings > Typing and sound > Key press: Nothing, Outline, Filled).

`pumpkinos-kindle/sharpkbd.patch` (after keyoutline) draws the keyboard at the panel's own resolution when the file `PALM/sharpkbd` exists (System > Settings > Typing and sound > Sharp keyboard, off by default): libpumpkin keeps a second picture of each page (`kbd/khires.h`, `kbd/kbd_font_w.h`: copy both next to `pumpkin.c`) and libkindle draws it 1:1 over the stretched strip. Round corners stay round, letters keep their width; touch, press feedback and the variants are those of the strip. Needs the new `libkindle.so` too.

`pumpkinos-kindle/keyfxdefault.patch` (after sharpkbd) makes the outline the default look of a touched key: without `PALM/keyfx` the key shows its ring, the file containing `none` shows nothing, anything else (the old files) the filled key. System > Settings > Typing and sound > Key press writes `none`, `outline` or `fill`.

`pumpkinos-kindle/lefthand.patch` (after keyfxdefault) mirrors the dock's icon row when the file `PALM/lefthand` exists (System > Settings > Home and lock screen > Dock buttons > Hand): Keys and Settings left, Find, Menu and Home right. The art is the same: dia.c reads each cell from the cell on the other side, libkindle does the same for its sharp pictures.

`pumpkinos-kindle/sharpalt.patch` (after lefthand) gives the sharp keyboard a fourth picture, the page with a held key's variants (umlauts) or the layouts, so the plain keyboard no longer shows through; the pressed key's ring comes off the page it was put on.

`pumpkinos-kindle/splitrow.patch` (after sharpalt, with the `dock_img.h` that `dockgen/gen.py` writes) splits the dock's icon row at the full width (`PALM/dockfull`): Home, Menu and Find at the left edge, Settings and the input key at the right edge, 40 strip columns each; the compact dock keeps its five equal cells. It also makes taps, the open-app marks and the left-handed mirror follow the cells' places. The round buttons stay spread over the whole width.

`pumpkinos-kindle/pagekeys.patch` (after splitrow, again with the `dock_img.h` from `dockgen/gen.py`) puts the page keys one above the other in the gap of the split row at the full width: Page up above Page down, 18.7 mm wide, each half about 6.4 mm tall and reaching up into the icon row. A touch there is turned into a touch of the old page button, so the keys and the swipe-away handling stay as they were; the pressed look and the release follow the tall keys. The compact dock keeps its pill.

`pumpkinos-kindle/kbdfit.patch` makes the keyboard as much taller as the upright screen is wider than Retro (188 x width / 402), so the keys keep their shape when libkindle stretches the 320 columns across the screen (squeezed on Sharp, worst on the Paperwhite 2024: stretch 1.98 against the 1.26 the keys were drawn for). It needs the libkindle of the same version, which recognises the strip by its height (`kbd_alpha`). Only tried in the simulator at 1072 x 1448 and 1264 x 1680.

`pumpkinos-kindle/puzzles.patch` goes last, after all of those (it applies with or without pixelstyle.patch). It changes libpumpkin only, so a rebuilt `libpumpkin.so` is all that changes in the package. The fixes were found with Puzzles. The display window keeps its bounds in standard coordinates, so an app that sizes its form from it fits the screen. `PINSetInputAreaState(pinInputAreaUser)` leaves the input area as it is. `dock_press` copies no more rows than the strip has. Without the last two, leaving Puzzles and tapping the bottom bar overflowed the heap and ended in SIGABRT.

`pumpkinos-kindle/landdock.patch` (last) spreads the dock over a screen turned on its side when Width is Full screen (pictures keep their size, taps mapped back by `land_col`; libkindle draws the same).

`pumpkinos-kindle/menutouch.patch` (after shortcuts, it only touches `Menu.c`) makes the rows of the pull-down menus tall enough for a finger: 22 units (about 7 mm), 28 with System > Settings > Display > Touch size = Large (`PALM/touchsize`, the same switch as the rows of the apps); on a menu that would not fit the screen the rows shrink to what fits. The text sits in the middle of the row and the window height follows.

`pumpkinos-kindle/onerow.patch` (after landdock) adds the dock in one row (System > Home and lock screen > Dock buttons > Width: One row, the file `PALM/dockrow`): Home, Menu, Find, Page up, Page down, the four apps behind one key, Settings, keyboard, 104 px with Resolution Sharp instead of 152 (139 instead of 203 with Retro). Its art comes from `dockgen/onegen.py`: copy `dockgen/one_img.h` next to `dia.c`. After running `onegen.py`, move `one_hi.h` to `one_hi4.h` to `libkindle/` and copy `one_img.h` there too. The simulator build also needs `libkindle/one_*.h` next to `libkindlesim.c`. On a screen on its side the row runs along the long edge.

`pumpkinos-kindle/dateexcept.patch` and `pumpkinos-kindle/keepsafe.patch` go on top of all of those: fixes in PumpkinOS itself. A deleted day of a repeating event is read back right; a new record never takes the ID of the newest one; closing all forms no longer walks freed memory; `ErrTry` / `ErrThrow` jump back and carry the error code. Apps must be built against the patched headers too (`libpit/sys.h`).

`pumpkinos-kindle/quickcard.patch` (after keepsafe) draws the quick settings as a card above the dock's key on the roomy resolutions, over the app and without starting System; the card itself is `pumpkinos-kindle/quickcard/quickcard.h` (copy it to `src/libpumpkin/`). Its gear buttons and "Settings" start System on the page named in `PALM/quick`.

`pumpkinos-kindle/appstree.patch` (last) gives the dock's apps key three columns: the dock's apps and All apps, the categories of Home, and the apps of one (`pumpkinos-kindle/quickcard/appstree.h`, copied to `src/libpumpkin/` too).

`pumpkinos-kindle/caret.patch`, `guards.patch`, `dialogs.patch` and `untimed.patch` go last, in that order. They are fixes in PumpkinOS itself, sent in by someone who built this project for the Kindle 10th generation: the cursor in text fields; crashes in tables, the keyboard and Graffiti; taps under the open keyboard reaching the hidden dock; dialogs, categories and records kept after a crash; untimed events in Date Book.

The full order on a fresh upstream tree: pumpkinos-kindle, keyfx, kbdhid, homekey, shortcuts, keys, rotate, readbar, kbdbar, pixelstyle, puzzles, kbdfit, kbdhold (crashtrace goes anywhere after the first). Then copy `dockgen/bar_img.h` and `dockgen/lean_img.h` next to `dia.c`. The `bar_img.h` in the main patch is older and lacks the `bar_hw_*` tables that dia.c uses.

`pumpkinos-kindle/screen/screen.c` is System > Connections > Screen in browser, a static program that goes into the package as `bin/pumpkin-screen` (`screen.sh` starts it, `libkindle/remote.h` reads what the page sends):

    zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O2 -static -s -o pumpkin-screen screen.c

The Chromecast button on that page is `cast.sh` (finds the devices, opens the connection with the Kindle's `openssl`) and `cast.lua` (the Cast protocol). The page is shown by DashCast, a receiver app made by others, which is told the address and the code.
