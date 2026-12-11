# Changelog

## 0.9: Dark mode
- Brightness control for the front light: tap the battery in Home, or Home menu ▸ Brightness.
- Optimized build (`-O2`, no trap logging): everything was compiled unoptimized with debug tracing before.
- No touch when started from KOReader: KOReader grabs the touchscreen exclusively, and a paused KOReader keeps the grab. run.sh now closes KOReader (keeping its SSH server running) and starts it again on exit.
- Touch stayed off after the lock screen: the power key also starts the Kindle's own sleep, which switches the touchscreen off. Unlocking (and every start) now wakes powerd and switches touch on again.
- libkindle waited microseconds instead of milliseconds for input: a busy loop that, once optimized, starved the app thread (touch stopped working). Idle CPU use drops a lot.
- Nextcloud: progress really shows on the e-ink screen during long imports (the sync looked frozen); Address Book is re-sorted once after the update, not on every sync.
- Time zone and country in Preferences follow the Kindle (it showed the USA default although the clock was right).
- Battery level in Home's title bar and on the lock screen, with a charging sign.
- Waking from the lock screen is instant again: the Kindle stays awake while Palm OS runs (`pumpkin/deepsleep` lets it sleep).
- Home menu ▸ Dark mode on/off: the whole screen inverted, including the dock and lock screen, with more frequent full refreshes against e-ink ghosting.

## 0.8.2
- Lock screen works on the device. Its full e-ink flash waits until drawing has finished, so the previous screen no longer shows through; the footer says "Locked".
- Lock screen: the power key is read directly from its input device (powerd sends no sleep events while the Kindle UI is paused). Lock and unlock are separate keys, so a key press and a powerd event can't undo each other.

## 0.8.1
- Address Book Look Up keeps the letters you type: sorting and searching now use the same Palm OS collation.
- Umlauts and accents from Nextcloud are shown correctly (UTF-8 ↔ Windows-1252); contacts with emoji are read-only on the Kindle.
- Field labels in Address Book when the Nextcloud app created its data; scrolled lists no longer show remains of longer names.
- Lock screen: the Kindle's sleep isn't blocked any more; power events are logged to `pumpkin/power.log`.

## 0.8: Lock screen, KUAL, exit
- Lock screen on the power button: date, large clock, next events and sync status. Waking returns to the previous app.
- KUAL menu: Palm OS ▸ Start / Stop.
- Home menu ▸ Exit to Kindle; the Home icon no longer quits Palm OS by accident.
- Dock drawn as in the design canvas; hard buttons launch apps; the Graffiti show/hide chevron works.
- Nextcloud:
  - progress on screen
  - fast with 1,000+ contacts
  - large photos survive edits
  - empty fields no longer crash Address Book
  - creates Date Book and Address Book data if missing

## 0.7: Contacts sync
- Two-way CardDAV sync with Address Book.
- Edits made on the Kindle keep fields Palm can't show, for both events and contacts.
- Address Book fixes: phone labels, delete from the record view.

## 0.6: Calendar sync and setup
- Two-way CalDAV sync with Date Book.
- Setup by QR code (Nextcloud Login Flow v2): only the server address is typed.
- Text input works (Graffiti and on-screen keyboard).

## 0.5: Home launcher
- Classic launcher with time, categories, 4-column grid and sync status.
- Palm clock follows the Kindle's time zone.

## 0.4: Games
- 2048, Four in a Row (against the Kindle, or two players), Lights Out; Vexed and Simon Tatham's Puzzles bundled.

## 0.3: Palm layout on the full panel
- DIA (Graffiti + strip) centered on a 402-wide screen; e-ink-friendly inverted DIA; desktop simulator.

## 0.2: Kindle display driver
- libkindle: FBInk output, partial refreshes, touch input.

## 0.1: Toolchain
- PumpkinOS cross-built with KOReader's koxtoolchain (zig-built libraries crashed the Kindle's loader).
