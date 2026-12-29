# Using it

- **Write**: use Graffiti strokes in the box (letters on the left, numbers on the right). Your stroke shows in black ink as you write. You can also tap the keyboard icon in the dock for an on-screen keyboard: a number row on top, hold a letter for its variants (u: ü ù ú û), hold space to choose one of five layouts.
- **Settings**: **System ▸ Settings** (also Home menu ▸ **Settings...**) has what follows.
- **Graffiti**: the writing box stays closed and opens by itself when a text field takes the focus (a memo, an event, a contact), then closes again. Apps use the whole height meanwhile. Open or close it any time with the keyboard key at the right of the dock (a chevron in the two-row dock); if you close it while typing, it stays closed for that field.
- **Encryption** (experimental: back up first, a forgotten passphrase cannot be reset): **Settings ▸ Privacy and security ▸ Encryption** encrypts all Palm data on the Kindle. You type a passphrase when Palm OS starts; waking up only needs the PIN. See [docs/ENCRYPTION.md](ENCRYPTION.md).
- **PIN lock**: **Settings ▸ Privacy and security ▸ PIN lock** sets a PIN of 4 to 8 digits. Palm OS then asks for it when it starts and every time the Kindle wakes up; after 5 wrong tries it waits 30 seconds. The same place changes or turns off the PIN. Only a salted hash is stored (`PALM/Security/pin`). The PIN keeps someone holding the Kindle out of Palm OS; it doesn't encrypt your data, which is still readable over USB.
- **Dock**: one row by default (Home, Menu, Find, two page keys, the four apps behind one key, Settings, keyboard). **Settings ▸ Home and lock screen ▸ Dock buttons ▸ Width** brings back two rows. A full screen dock or the left hand, once chosen, stays.
- **Mouse and page turners** (new): a Bluetooth mouse or a Switch controller, paired in **System ▸ Bluetooth**, turns pages; a mouse also moves a pointer. Not yet tried with real mice or controllers.
- **Lock**: press the power button. Press it again to wake, then tap **Unlock** (or swipe up from the bottom); with a PIN set, the keypad comes next. You're back in the app you were using.
- **Today**: the weather for three days, the quote of the day, your next events and open To Dos on one page.
- **Set up**: the first start plays the intro and then shows a checklist (name, weather, PIN, encryption, Nextcloud, intro). **Settings ▸ About ▸ Set up, step by step** brings it back.
- **Weather**: **Settings ▸ Home and lock screen ▸ Weather**, type your town. The lock screen then shows today's weather from [Open-Meteo](https://open-meteo.com) (free, no account), fetched every 30 minutes over Wi-Fi. **Off** removes it.
- **Quote of the day**: from a built-in list, or your own: put `pumpkin/vfs/app_card/PALM/quotes.txt` on the Kindle with one `text|author` a line (Windows-1252).
- **Kindle programs**: Home's **Kindle** category (also under All) shows KOReader and KUAL when they're installed, and the Kindle's own home screen. Tapping one closes Palm OS and opens it; come back with KUAL ▸ Pocket Pumpkin ▸ Start Pocket Pumpkin.
- **Beam as a QR code**: the Beam items in Address, Date Book, To Do and Memo Pad (Record menu) show a QR code instead of using infrared. Your phone's camera reads it: a contact as a vCard, an event as a calendar entry, a to do or memo as text. Long memos are cut at about 2,900 characters.
- **Night stand**: the lock screen sideways, for a Kindle lying next to the bed: **Settings ▸ Battery and sleep ▸ Night stand, lying** (turned left or right), or the **Turn** button next to Unlock. New, and not yet tried over a night.
- **Bedtime mode**: plug a charger in between 20:00 and 4:00 while the Kindle is awake and it asks. Yes: Wi-Fi off until the morning (until the alarm if one is set, else 7:00), the front light off, the night stand clock and the Kindle locks. The cable out, or the morning, gives all of it back. Off: **Settings ▸ Home and lock screen ▸ Bedtime question when charging**. A computer on the cable still gets the "Mount the drive?" question, a plain charger does not.
- **Power saving**: **Settings ▸ Battery and sleep ▸ Power saving**. The Kindle then really sleeps while locked. The lock screen keeps date, weather and next events (days by name, so they stay right), says when it was locked and has no clock and no Unlock button: the power button unlocks. Waking takes a few seconds. Turns wake by swipe off. New, and not yet well tried.

  ![lock screen with power saving](lock-powersave.png)
- **Wake by swipe**: **Settings ▸ Battery and sleep ▸ Wake by swipe**. The touchscreen then stays on while locked, so a swipe wakes the Kindle without the power button. It uses a little more battery, and doesn't work with `pumpkin/deepsleep` (a sleeping Kindle can't feel touch). The front light goes off while locked and comes back at its level. While locked, the clock still updates every minute. The Kindle stays awake so it answers at once; to let it sleep instead (better battery, a few seconds to wake), create an empty file `pumpkin/deepsleep`.
- **Quiet hour**: **Settings ▸ Battery and sleep ▸ Quiet hour, Wi-Fi off** switches Wi-Fi off for 30, 60 or 120 minutes (tap again to change, then Off) and back on at the end, when you set it Off, or when Palm OS ends. While it is off, SSH and everything that needs the network (sync, weather, departures, Wiki) waits. `quiet.sh` does it with `lipc-set-prop com.lab126.cmd wirelessEnable`; not yet tried on a device.
- **Flight mode**: the **Flight mode** tile in Quick settings switches Wi-Fi and Bluetooth off until you tap it again (or tap the Wi-Fi tile, which then says "Flight mode"); Bluetooth comes back only if it was on. It stays on over a restart and when you leave Palm OS. If you find the Wi-Fi tile saying "Flight mode" without having chosen it, one tap switches Wi-Fi on; Palm OS also does that by itself when it starts or ends, so the Kindle is not left in flight mode by a crash. More in [docs/POWER.md](POWER.md). Not yet tried on a device.
- **Lock picture**: **Settings ▸ Home and lock screen ▸ Lock picture** shows one of twelve patterns that the Kindle draws itself (Waves, Rings, Equalizer, Dots, Spiral, Ridges, Rays, Grid, and four from the office: Cascade, Sticky notes, Spreadsheet, Helper), or a different one each day. Off keeps the usual lock screen with weather and events.
- **Connections**: the icon left of the battery shows Bluetooth (with two dots when something is connected) and the Wi-Fi signal (`!` no internet, `x` Wi-Fi off). Tap it for the panel: a small modem with lights for Wi-Fi, internet and sound, then the network, the headphones, traffic and address in plain words, and a button for Bluetooth. With headphones on it plays a dial-up handshake (made here from sine waves and noise). Tap elsewhere to close it.
- **Quick settings**: tap the Settings key in the dock (in the two-row dock, the icon with three sliders). A full page opens over the app you are in: front light, volume, tiles for Wi-Fi, Bluetooth, flight mode, quiet hour, dark mode, bold text, power saving, and where Bluetooth sound goes (our own stack or the Kindle's). **Done** or the icon again takes you back. Home also has the light: tap the battery in the title bar, or Home menu ▸ **Brightness...**.

  ![Quick settings behind the adjust icon](quick-settings.png)
- **Resolution**: **Settings ▸ Display ▸ Resolution**. *Larger* is the Retro pixel style. *More space* (Sharp) draws every Palm pixel as exactly 2 × 2 Kindle pixels: even lines and letters, but buttons and text 25 % smaller (a 34 button is 5.8 mm), and more on each screen. It applies at the next start of Palm OS (the row says "next start" until then). A screen that is turned when Palm OS starts is *Larger*. See [docs/SHARP.md](SHARP.md).
- **Dark mode**: **Settings ▸ Display ▸ Dark mode**. It applies everywhere, including the lock screen. E-ink ghosts more in dark mode, so the screen does a full refresh more often (every 10 updates instead of 30).

  ![dark mode](dark-mode.png)
- **Intro**: the pictures move on by themselves. Tap the right side for the next one, the left side to go back; at the end, tap to start again.
- **Clock and time zone**: they follow the Kindle. Palm's time zone and country (Preferences ▸ Date & Time, Formats) are taken from the Kindle's zone at every start; when the country changes, its date and time formats come with it. If something is off, put a zone name such as `Europe/Madrid` in `/mnt/us/pumpkin/tz`; `pumpkin/tz.log` shows what was detected.

### Nextcloud

1. With Wi-Fi on, open **App Shelf** and get **Nextcloud** (and **Deck** for boards), under Cloud. Then open Nextcloud and tap **Set up**.
2. Enter your server address, for example `cloud.example.com`, and tap **Connect**.
3. Scan the QR code with your phone, sign in, and tap **Grant access**.
4. Back on the Kindle, tap **Back** and then the two arrows. The Deck app's menu also has **Sync with Nextcloud**.

The Kindle receives an app password of its own, stored only on the Kindle in `/mnt/us/sync.conf` (an older `nextcloud.conf` is taken over by itself and left in place). To revoke it, go to Nextcloud ▸ Settings ▸ Security. The first sync of a large address book takes a while, and the screen shows each step. More details, including limits, are in [docs/NEXTCLOUD.md](NEXTCLOUD.md).

## Start, stop and what pauses

- **Start**: open KUAL and choose **Pocket Pumpkin ▸ Start Pocket Pumpkin**. Over SSH, run `/mnt/us/pumpkin/run.sh` instead.
- **Without KUAL**, or to start from the library as a book: see [Start and stop](../README.md#start-and-stop).
- **Stop**: in Home, open the menu (the ☰ icon in the dock) and choose **Exit to Kindle**. This returns you to KOReader if it was running, otherwise to the Kindle home screen. KUAL also has **Stop Pocket Pumpkin**.

While Palm OS runs, the Kindle's own UI is paused. KOReader is closed (it holds the touchscreen for itself) and started again when you exit Palm OS; its SSH server keeps running.

## Troubleshooting

- **Screen stuck after a crash**: hold the power button until the Kindle restarts; Palm OS does not start by itself. Or, over SSH, run `killall pumpkin; killall -CONT cvm awesome volumd; lipc-set-prop com.lab126.powerd preventScreenSaver 0`.
- **Logs**: `pumpkin/pumpkin.log` (Palm OS), `pumpkin/ncsync.log` (Nextcloud), `pumpkin/power.log` (sleep and wake, for the lock screen), `pumpkin/weather.log` (weather), `pumpkin/radio.log` (Wi-Fi switched on again after a crash, flight mode) and `pumpkin/kual.log` (started from KUAL).
- **Emoji**: Palm fonts have no emoji. Contacts and events that contain emoji are left without them and are read-only on the Kindle, so Nextcloud keeps them. Where the Unicode plug-in (App Shelf) is on, other apps show emoji ([SCRIPTS.md](SCRIPTS.md)).
- **Sync shows "error"**: see `ncsync.log`. "refused the user or app password" means the app password was revoked; run Set up again.
