# Internals

How PumpkinOS is fitted to the Kindle, and what the patch changes.

## Screen layout

PumpkinOS runs in single-app mode (`mode = 1`) with its Dynamic Input Area (DIA): the Graffiti box plus the strip below it. The logical screen depends on the Resolution setting ([SHARP.md](SHARP.md)); with *Larger* (Retro) it is 402×544:

- 402 is 544 × 1072 / 1448, so the screen fills the panel's width.
- The app area is above the DIA.
- The DIA is 320 wide (double density) and centered.

`script/pumpkin_kindle.lua` sets this up. `KINDLE_LAYOUT=bar` selects an experimental layout without the DIA; touch is broken in it on the device.

## libkindle (window provider)

`pumpkinos-kindle/libkindle/libkindle.c` draws PumpkinOS's screen on e-ink through FBInk:

- **Scaling:** RGB565 is converted to 8-bit gray and scaled uniformly by 1072/402 (fixed point, 1/1024 steps).
- **DIA colors:** the DIA artwork is dark, so libkindle draws it inverted. Its edge colors are extended to the screen edges.
- **Refresh:** libkindle keeps a copy of what the panel shows and compares each drawn area with it, so only pixels that really changed are refreshed, as up to six bands of changed rows (typing changes a key at the bottom and a letter at the top: two small refreshes, not one over the whole screen; a form redrawn the same refreshes nothing). Big changes (over 40 % of the panel really changed) flash; small ones (under an eighth) use GL16, made for text on white and without flashing the line; DU for small pen-down updates inside the keyboard or Graffiti area only (a letter appearing in a field while a key is down goes in GL16); GC16 for the rest. A refresh that overlaps one sent less than 600 ms ago waits for it to finish, so two pictures never mix on the panel. A cleaning flash comes after about five screens' worth of small refreshes (two in dark mode).
- **Touch:** read from the auto-detected multitouch device. PumpkinOS expects a motion to the press position before button-down, so libkindle sends one.
- **Power button:** reads `KINDLE_POWER_FIFO` (see Lock screen below).

- **Cursor:** the insertion point doesn't blink on e-ink. It is hidden while the text changes and drawn steady after about a second without typing (`InsPoint.c`).
- **Dark mode:** when the file `vfs/app_card/PALM/dark` exists (System ▸ Settings creates or deletes it), every pixel is drawn inverted and the cleaning flash comes after two screens' worth of refreshes instead of five. libkindle checks for the file once a second. When it changes, libkindle inverts what is on screen and flashes, so nothing needs redrawing.

`libkindlesim` is the same code with a fake FBInk, for the desktop simulator (see BUILDING.md).

## Dock and hard buttons

By default the dock is one row (`onerow.patch`, see [BUILDING.md](BUILDING.md)). In the two-row dock the DIA's bottom strip (76 rows) is drawn from `dock_img.h`, which `dockgen/gen.py` renders from the design canvas icons. It replaces PumpkinOS's skeuomorphic bitmap. Tap areas follow the new layout: four circles and the up/down pill.

Changes to stock PumpkinOS:

- **Hard buttons:** stock PumpkinOS never acted on hard-button keys (`vchrHard1`–`4`). `SysHandleEvent` now launches the app set in Preferences ▸ Buttons (defaults date/addr/todo/memo). From inside another app it stops that app and the launcher starts the new one; from Home it starts directly.
- **Show/hide chevron:** every form with the default DIA policy switched the trigger off, and the trigger's handler deadlocked on the pumpkin mutex. Both are fixed. Hiding Graffiti makes apps taller: each task's display is allocated for the tall size, and forms are re-laid out on `winDisplayChangedEvent`.

## Keyboard

The keyboard icon in the dock cycles Graffiti → letters → 123 → Graffiti. `pumpkin_kbd_draw` in pumpkin.c draws the three pages into the DIA's offscreen windows: the letter pages are built from `kbd_layouts` (QWERTZ, QWERTY, AZERTY, Spanish, Nordic; System ▸ Settings ▸ Typing and sound ▸ Keyboard writes the choice to `PALM/keyboard`, read again whenever the keyboard opens), capitals made from the small letters; the 123 page is `kbd_number`, with letters from `kbd_font.h` (Inter Medium, made by `pumpkinos-kindle/kbd/gen_kbdfont.py` 80 % wide).

The keyboard area is taller than Graffiti (design "Keyboard A"): `dia_set_mode` calls `dia_resize`, which gives the strip `KBD_ALPHA_HEIGHT` (104) instead of 65 and makes its surface, texture and window again at that height; the app's display shrinks through the usual display-change path, and `FrmFitToDisplay` moves the bottom button row up and ends fields and tables above it. The strip stays 320 wide, but libkindle stretches the keyboard rows (texture height 284) across the whole panel, and `dia_clicked` maps taps there back by the same factor; the glyphs are drawn 80 % wide so they come out right after the stretch. Each key's rectangle is stored at the index of the character it sends; dia.c inverts the key on press and forwards the index as `MSG_KEY`. Codes 158 (shift) and 159 (123/ABC) are handled in dia.c. Characters are Windows-1252, so ä is 0xE4; none of them collide with PumpkinOS's window key codes 0x81–0xA5.

## Lock screen

1. libkindle finds the input device that has `KEY_POWER` and reads it next to the touchscreen. powerd sends no sleep events while the Kindle UI is paused, so the key is read directly.
2. `run.sh` also forwards powerd's `goingToScreenSaver` / `outOfScreenSaver` through the FIFO `/tmp/pumpkin_power` as `L` / `U`, in case they come. Each event is logged to `power.log`.
3. libkindle keeps the locked state. A key press toggles it, and `L`/`U` set it, so duplicates do nothing. Locking sends hard key 7 and unlocking hard key 8, and each schedules one full-screen flash once nothing has been drawn for 0.6 s, so the flash shows the finished screen without ghosting.
4. `SysHandleEvent` runs `apps/Lock` (creator `Klck`, hidden from Home) nested in the current app on hard key 7. Hard key 8 outside the lock screen does nothing.
5. The power key also starts powerd's own sleep, which switches the touchscreen off, and with the Kindle UI paused nothing would switch it on again. So on unlock libkindle runs `lipc-set-prop com.lab126.powerd wakeUp 1` and `lipc-set-prop com.lab126.deviced enable_touch 1`; `run.sh` does the same at start.
6. Lock closes Graffiti and draws the screen, then redraws the clock every minute while the Kindle stays awake. On hard key 8 it returns, Graffiti comes back, and the app underneath gets a redraw.

With **Power saving** (`PALM/powersave`, System ▸ Settings) Lock draws once and then waits: no clock, no Unlock button, and hard key 8 unlocks at once (or shows the PIN pad). While locked it keeps `PALM/asleep`; a loop in `run.sh` sets `preventScreenSaver` to 0 while that file exists and back to 1 otherwise, every 2 s, so the setting also holds when something else changes it.

PumpkinOS drops window key presses in mode 1 when the DIA is on; F7 and F8 are exempted from that.

## Weather and quote

`weather.sh` (started by `run.sh`) reads `PALM/Weather/place`, which Home's Weather dialog writes, looks the place up once with Open-Meteo's geocoding API (`PALM/Weather/location`), and every 30 minutes (every 2 while it has nothing yet) writes `PALM/Weather/days` (three days: code, high, low, for Today) and `PALM/Weather/now`: WMO weather code, temperature, today's high and low, the first hour from now with a 50 % rain chance (or -1), and the time it was fetched. The lock screen only reads that file when it redraws for the clock, so the weather costs no extra refresh. Icons are `apps/wx_icons.h` (`gen_wxicons.py`, 4-bit gray, 40 and 80 px). The drawing code is shared with Today in `apps/wxquote.h`.

The quote changes at midnight: line *day number mod count* of `PALM/quotes.txt` if it exists, else of the built-in list in `lock.c`.

The lock screen hides the dock with `StatHide()` (implemented in the patch: the DIA strip isn't drawn, taps go to the app, the display grows to the full 544 rows) and shows it again with `StatShow()` on unlock.

## Battery

`run.sh` writes `vfs/app_card/PALM/battery` as `<percent> <charging 0|1>` at start and then every minute. It reads `lipc-get-prop com.lab126.powerd battLevel` / `isCharging`, or `/sys/class/power_supply/*/capacity` and `status` if lipc gives nothing. Home draws it in the title bar (a cell filled to the level, the percentage, a bolt while charging). The lock screen shows "Battery 87%" or "Charging 54%" next to the sync time.

## KOReader

KOReader grabs the touchscreen (`EVIOCGRAB`), so while it holds it no other program gets touches, not even `cat /dev/input/event1`. A paused (`SIGSTOP`) KOReader keeps the grab. `run.sh` therefore closes KOReader before starting PumpkinOS: first its `koreader.sh` launcher, then `reader.lua`. Before that it notes the running `dropbear` (KOReader's SSH server) with its command line and working folder, and starts it again the same way if it went down with KOReader. On exit, `koreader.sh` is started again from KOReader's folder.

## Brightness

Home's Brightness dialog writes the level (0 to 24) to `vfs/app_card/PALM/light`. libkindle reads that file every 0.3 s and, when the level changes, runs `lipc-set-prop com.lab126.powerd flIntensity <level>`. The level found at start is only a baseline, so a light level set in KOReader meanwhile isn't overridden. `run.sh` writes the current level to `PALM/light_now` at start, where the slider begins.

The warm light works the same way, only through System's Quick settings (the Warmth bar next to Light, and the tile "Warm light"): the level (0 to 24) goes to `vfs/app_card/PALM/warm`, libkindle runs `lipc-set-prop com.lab126.powerd currentAmberLevel <level>` when it changes, and `run.sh` writes the current level to `PALM/warm_now` (and `warm`) at start, only if powerd has that property; otherwise it removes both files. `PALM/warm_was` keeps the last level above 0 (the bar writes it too), which a tap on the tile turned back on; the tile shows only On or Off, so moving the bar redraws it only when the level crosses 0. The bar and the tile are shown only when `PALM/System/caps` says `warmlight 1`; then Light and Warmth are half a width each, 6 steps (4 levels a step). powerd mixes the two channels itself, so no sysfs path is written.

## Exit

Home returning ends PumpkinOS, and `run.sh` then resumes the Kindle:

- **KOReader was running:** it's resumed (`SIGCONT`).
- **Otherwise:** `cvm` is resumed and the Kindle home screen is opened.

Home ignores the Home key while it's already in front, so a tap there can't quit.

## Patch contents (`pumpkinos-kindle/pumpkinos-kindle.patch`)

- **Libraries:** sonames, so DT_NEEDED is `libpit.so` and not a relative path; stb_image without thread-locals. Both were needed for the Kindle's glibc 2.20 loader.
- **DIA on a wider screen:** centered with an x offset; apps get the full width.
- **Keys:**
  - virtual keys 0x101–0x1FF pass through with `commandKeyMask`
  - in mode 1 with the DIA, characters typed with Graffiti or the on-screen keyboard (`MSG_KEY`) become key presses (text input)
- **Clock and time zone:** time from the system (`sys_gmtoff`), so the Palm clock follows the Kindle. At every start the time zone preferences follow too: offset and daylight saving from the system time, the country from `$PALM_COUNTRY`, which `run.sh` derives from the Kindle's zone name (`/etc/localtime`, `pumpkin/tz` or `$TZ`). When that country differs from the saved one, its formats are applied as Preferences ▸ Formats would.
- **Dock:** strip artwork, tap areas, chevron, hard buttons, lock key.
- **Text collation:** `StrCompare`, `TxtCompare` and their caseless forms compare like Palm OS 4 for Windows-1252: case and accents are ignored first, and the exact bytes break ties. Before, sorting was byte order while Look Up searched caselessly, so Look Up dropped valid letters. The old code also read past the end of equal strings.
- **StatHide / StatShow:** hide and show the dock strip; the app's display grows by its height.
- **Alerts with a text field:** the field goes below the message (it was placed below the icon and covered longer messages).
- **Database changes:** `modNum` goes up with every record change that reaches the disk; stock PumpkinOS never changed it.
- **Tables:** custom-drawn cells are cleared before drawing, so scrolled lists leave no remains of longer names.
- **Address Book bugs:**
  - phone labels were stored in the wrong bits (new entries showed Work, Work, E-mail, Work, Fax)
  - delete from the record view failed with `memErrChunkLocked`
