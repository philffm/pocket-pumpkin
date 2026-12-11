# How we got here

## The Palm in the drawer

I have a Palm Tungsten E2 at home. Its battery is dead, but I always liked Palm OS: instant on, Graffiti, the four buttons, an organizer that did exactly what it should and then got out of the way. A jailbroken Kindle has a lot of what that needs: a calm e-ink screen, touch, weeks of battery, Wi-Fi. So the idea was to put Palm OS on the Kindle and make it a real pocket organizer again, synced with my own Nextcloud.

All of it happened in one day, December 11, 2026, from 10:16 to the evening, built together with Claude: about 50 commits. These are the iterations, as the Git history has them.

## 1. Getting anything to run (10:16 to 11:08)

- **First try: an emulator.** The start was the [Mu](https://github.com/libretro/Mu) Palm emulator core, cross-compiled for the Kindle 11th gen with zig. It builds, and a hello-world binary ran on the device, but Mu needs a real Palm ROM.
- **Switch to PumpkinOS.** [PumpkinOS](https://github.com/migueletto/PumpkinOS) reimplements Palm OS itself, so no ROM is needed and apps run natively. Getting it to start on the Kindle was the first real fight:
  - The Kindle's dynamic loader (glibc 2.20) crashed on libraries linked by zig/lld. We tried zig 0.13, sonames for every library, a crash reporter loaded with `LD_PRELOAD`, building without thread-local storage, and link-layout variants to bisect the crash.
  - What worked in the end was the Kindle community's koxtoolchain GCC.

## 2. A screen and a pen (11:11 to 11:43)

- **libkindle**, a PumpkinOS window module that draws through [FBInk](https://github.com/NiLuJe/FBInk) and reads the touchscreen.
- First attempts scaled a 320×480 Palm screen 3×. Then fractional scaling filled the panel. Then a Kindle-style button bar instead of the Graffiti area, which went back behind an option because Graffiti is the point.
- The Graffiti area (Palm's "DIA") fitted to the panel width, collapsible, drawn inverted so it looks right on e-ink.
- A desktop **simulator** of the Kindle driver, so most testing could happen without the device.
- Games written for the e-ink look: 2048, Four in a Row and Lights Out.

## 3. An organizer (11:54 to 12:21)

- **Home**, a classic Palm launcher: categories, a 4-column grid, the time in the title tab.
- **Nextcloud Calendar sync**, both ways. A Palm app does the Palm side; `ncsync.sh` with curl does the network side, and they talk through files.
- **Setting up Nextcloud without typing a password**: the Kindle shows a QR code (Login Flow v2), the phone approves, and the Kindle gets its own app password.
- Text input was broken in this mode: Graffiti and keyboard characters were dropped. That was the first PumpkinOS patch.

## 4. Designed, not just working (12:44 to 13:31)

- **Contacts sync** with Address Book, merge-safe: edits on the Kindle only replace the fields Palm knows, so photos and birthdays in Nextcloud survive.
- A **design canvas** came in here. Screens were drawn first in two looks, a modern e-ink one and the native Palm one, and then built to match. The **dock** (Home, Menu, Find, Keyboard and four round app buttons) came out of it.
- Sync made fast for 1,200+ contacts: indexes instead of scans, and progress on screen.
- A **lock screen** on the power button, a **KUAL** menu entry, and **Exit to Kindle**.
- First proper docs.

## 5. Living with it (13:47 to 15:28)

The first rounds of real use on the device, each fix from a photo of the Kindle:

- Look Up in Address Book dropped letters, because sorting and searching used different collations. Umlauts from Nextcloud were garbled.
- The lock screen didn't trigger, because powerd sends no events while the Kindle UI is paused, so libkindle reads the power key directly. Then it ghosted, then it froze on wake. The fix was to keep the Kindle awake and switch touch back on.
- Dark mode, battery level, time zone and country following the Kindle.
- An optimized `-O2` build. "Touch doesn't work in the release": one cause was a microseconds-for-milliseconds busy loop that only showed when optimized. The real cause was KOReader keeping an exclusive grab on the touchscreen even while paused. So run.sh closes KOReader now and starts it again on exit.

## 6. More than an organizer (15:57 to 17:24)

- **Brightness**: first a dialog, then "Light A" from three dock variants on the canvas, a 10-step bar right in the dock.
- **Nextcloud Deck** as its own app, and **Notes ↔ Memo Pad**. A test found a bug where an import saved empty memos, and the next sync would have blanked the notes. Since then an empty memo can never overwrite a note.
- A **promo video**: clips directed in Google Flow with people from my own project, cut together with real screenshots in a 90s VHS look. On Phil's Kindle in the café, the screen was tracked and replaced with the real Home screen.
- **Intro**: the same story as a 25 KB 1-bit film that plays on the Kindle itself. A fast A2 display mode was added to libkindle for it. The 2022 Kindle manages about 3 frames a second, so that's the default.
- **Graffiti really works.** PumpkinOS's single-app mode had the pen-move handling commented out, so every stroke arrived as a tap. That was found with scripted pen strokes in the simulator. The ink became black instead of a faint gray.
- Games for fun: **Mainhattan** (Dope Wars in Frankfurt: Ebbelwoi, Grie Soß, the Kredithai in the Bahnhofsviertel, the Ordnungsamt) and **Synergy** (an office career: meetings as turn-based fights, "Circle back", "Go on mute").
- A **Claude** app to see sessions and usage at a glance, fed by a file.

## 7. Making it mine (17:33 onwards)

- **PIN lock** at start and on every wake-up.
- The fast display mode used while the pen was down left ghosts after taps. It's now limited to small areas, which are redrawn cleanly when the pen lifts.
- Swiping between Home pages.
- **Encryption** of all Palm data, designed on the canvas first: a passphrase only when Palm OS starts, the PIN when it wakes. The data stays unlocked only in RAM. Details in [ENCRYPTION.md](ENCRYPTION.md).

## What I took from it

- **E-ink needs its own rules.** Full flashes against ghosting, fast black-and-white modes only where they help, and inverted artwork where Palm assumed a dark LCD.
- **Photos of the device were the best bug reports.** Almost every fix after noon started with one.
- **Design first paid off.** The dock, the brightness bar, the games and the encryption flow were all drawn as variants before any code, and the chosen variant was built.
- **A simulator saves the day.** Scripted taps, typing and pen strokes against the same driver code found most bugs without touching the Kindle.
