# A PalmOS reinterpretation on your E-Reader

Palm OS on a jailbroken Kindle, as a pocket organizer on e-ink. It runs [PumpkinOS](https://github.com/migueletto/PumpkinOS), an open-source reimplementation of Palm OS, so no Palm ROM is needed. It uses the full panel, takes touch and Graffiti input, and syncs your calendar, contacts, notes and Deck boards with Nextcloud.

![Intro, as it plays on the Kindle](docs/intro.gif)

*The Intro app: a floppy disk travels from 1996 to 2026 and finds the same system on an e-reader, with before and after and how to use it. Nine 1-bit pixel pictures, 37 KB.*

**Watch the film (3:43):** [My Kindle is now a Palm, on YouTube](https://www.youtube.com/watch?v=2U1GoJCUU5Y). A walk through the apps in one take.

## Before you try it

- **Tested on one device only:** the Kindle 11th gen (2022, the basic model, not the Paperwhite). Others may work, none has been tried ([compatibility table](docs/COMPATIBILITY.md), [porting notes](docs/PORTING.md)).
- **You need a jailbroken Kindle** with KUAL (see [kindlemodding.org](https://kindlemodding.org)), or on Véra, which has no KUAL, with the scriptlets under [Start and stop](#start-and-stop) on **firmware 5.16.3 or later**, Wi-Fi, and about 10 MB free (more for apps and music). On older firmware Palm OS does not start; `pumpkin/kual.log` says why. This is an unofficial hobby project, not connected to Amazon or Palm. Install at your own risk; see the [disclaimer](#disclaimer).
- **New releases are often not yet tried on a device**; the [changelog](CHANGELOG.md) lists what changed.
- **Experimental:** Phone (SIP calls) and everything that uses a Bluetooth headset's microphone. The two Bluetooth programs for that are not shipped (the BTstack licence allows personal, non-commercial use only), so you build them yourself.

## What came out of it

- **A Bluetooth headset microphone on a Kindle.** The Kindle has no microphone and Amazon's Bluetooth only plays to headphones. A small kernel module and our own hands-free program get the earbuds' microphone working, for voice input and phone calls ([docs/BLUETOOTH.md](docs/BLUETOOTH.md)).
- **Complete apps in a few dozen kilobytes.** Most apps in the built-in store are between 13 and 45 KB. The music player's screen, with radio, offline library and animated "now playing" pictures, is 42 KB. They stand on the Palm OS API that PumpkinOS provides, and heavy work such as decoding audio runs in separate helpers.
- **Palm OS got a lot right.** Ideas from the 1990s that fit e-ink remarkably well:
  - The most frequent task takes the fewest taps. Palm's designers counted them.
  - No save button and no file manager: what you write is kept.
  - No "quit": you switch apps and come back to where you were.
  - One screen, one job. Few menus and dialogs.
  - The device does a few things fast and syncs with the computer (here: your Nextcloud) for the rest.
  - Leaving things out is a feature: pick the few things that matter and do those well.

## In real life

![Photos: Palm OS on a Kindle in a teal case, running Claude, FreeCell, MineHunt, Phone, Shelf and a software update](docs/photos/collage.jpg)

<p><img src="docs/photos/lock.jpg" alt="The lock screen on a café table" width="640"></p>

## Watch the video

[![Watch the video (46 s, with sound)](docs/intro-video.jpg)](docs/kindle-palmos-intro.mp4)

▶ **[Watch it](docs/kindle-palmos-intro.mp4)** (46 s, with sound, 2.4 MB).

[![Watch the full walkthrough (59 s, with sound)](docs/walkthrough-video.jpg)](docs/kindle-palmos-walkthrough.mp4)

▶ **[Full walkthrough](docs/kindle-palmos-walkthrough.mp4)** (59 s, with sound, 5.3 MB, real footage of the device).

![Home launcher](docs/home-launcher.png)

Tested on the Kindle 11th gen (2022, 1072×1448). Other recent Kindles with a jailbreak and KUAL may work; they're untested. See [docs/PORTING.md](docs/PORTING.md) for other models and e-readers.

## What's in it

The package holds the core; everything marked *Shelf* is one tap away in **Shelf**, the built-in app store. Calculator, Clock, Note Pad, Emergency pass, Graffiti and Reader come with the package too, installed once: remove one in Shelf and it stays removed, also after an update.

### The organizer

- **Home**: a classic Palm launcher with the time, Bluetooth and Wi-Fi and the battery level in the title, categories (All, Apps, Games, Nextcloud), a 4-column icon grid and the Nextcloud sync status. Change pages by swiping across the icons, with the arrows next to the page number, or with the dock's up/down.
- **Other start screens** (System > Settings > Home screen): *Daily sheet* (date, weather, next events and To Dos, the book you are reading, apps by purpose and a register from A to Z), *Write* (write the first letters of an app, return opens it) and *Kiez* (a little town whose houses hold your apps; they can move, and new ones arrive with a removal van).
- **Easier to read**: System > Settings > Bold text, and "Aa" in Reader and Wiki for three text sizes.
- **Dock**: the strip under the Graffiti area. It has Home, Menu, Find, Keyboard, an adjust icon (three sliders) that opens light and sound, a chevron that hides or shows Graffiti, and four round buttons for Date Book, Address Book, To Do and Memo Pad.
- **Apps**: Date Book, Address Book, To Do List, Memo Pad, Edit, Command and Preferences (from PumpkinOS).
- **Today** (*Shelf* or core): weather for three days, the quote of the day, your next events and open To Dos on one page.
- **Lock screen**: when the Kindle sleeps, the whole screen (no dock) shows the date, a large clock, today's weather, your next events, a quote of the day, the battery level and the sync status. E-ink keeps the picture without power.
- **Start screen**: a 90s self test in a pixel font (CPU, memory, screen), then a loading bar until Home appears. The first start after an install asks you to tap three targets to check the touchscreen.
- **Intro**: "Same system. New body." A short pixel story about this port in nine pictures: an organizer from 1996 with a dead battery, a floppy disk with a time machine, before and after (sync by cable vs your own Nextcloud, stylus vs finger, 160×160 vs paper, floppy vs cloud) and how to use it.
- **Emergency pass** (*Shelf*): blood type, allergies, medication and who to call, readable from the locked Kindle; you choose what shows ([docs/EMERGENCY.md](docs/EMERGENCY.md)).
- **Travel** (*Shelf*): a country on one page, offline ([docs/TRAVEL.md](docs/TRAVEL.md)).
- **Highlights** (*Shelf*): what you marked in your Kindle books and the words you looked up ([docs/HIGHLIGHTS.md](docs/HIGHLIGHTS.md)).
- **Wiki** (*Shelf*): Wikipedia and the Wikivoyage travel guide, kept for reading without a network ([docs/WIKI.md](docs/WIKI.md)).
- **Body** (*Shelf*): first aid cards with a CPR counter, and neck and back pain sorted by how urgent; not medical advice ([docs/BODY.md](docs/BODY.md)).
- **Knowledge** (*Shelf*): notes that link to each other with `[[Title]]`, with backlinks, search and a graph of the neighbours ([docs/KNOWLEDGE.md](docs/KNOWLEDGE.md)).
- **Wi-Fi sharing** (System ▸ Wi-Fi ▸ Share): start the kindle-repeater extension from Palm OS, with a QR code to join ([docs/SHARING.md](docs/SHARING.md)).
- **Departures** (*Shelf*): trains and buses from where you are to your places or to what your calendar names, a world map and saved timetables ([docs/DEPARTURES.md](docs/DEPARTURES.md)). The next connection shows on Home and the lock screen.
- **System**: **Settings** in one place (dark mode, night stand, keyboard, PIN, encryption, weather and more), the installed version, updates over Wi-Fi ([docs/UPDATES.md](docs/UPDATES.md)), Bluetooth devices, storage and battery.
- **Your own Palm apps**: copy `.prc` files over USB and install them from Shelf ([docs/APPS.md](docs/APPS.md)).

### Sound over Bluetooth

The Kindle has no speaker, but it plays to Bluetooth headphones and speakers ([docs/AUDIO.md](docs/AUDIO.md)). Pair them in **System ▸ Bluetooth**.

- **Music** (*Shelf*): internet radio with search, your music folders and playlists from Nextcloud (also kept offline), a remote for an MPD player at home, favorites and an "Up next" list ([docs/MUSIC.md](docs/MUSIC.md)). It keeps playing while you use other apps.
- **System sounds**: short chimes, and a dial-up handshake in the Connection panel.

### Your services

- **Nextcloud** (in Shelf): two-way sync of all calendars with Date Book, all address books with Address Book and Nextcloud Notes with Memo Pad, plus your Deck boards in the Deck app. You set it up by scanning a QR code with your phone.
- **Deck**: Nextcloud Deck boards in the style of Palm's To Do list. Each stack is a heading with its cards under it: a check box for done, the title and the due date. Change boards with the picker at the top right; **New**, **Details** and **Move** do the rest. Changes go to Nextcloud with the next sync.
- **News** (*Shelf*): RSS and Atom feeds without any server, or your FreshRSS or Miniflux; articles open as pages to turn ([docs/NEWS.md](docs/NEWS.md)).
- **Mastodon** (*Shelf*): home timeline and mentions, favourite, boost, reply and write; sign in by QR code ([docs/MASTODON.md](docs/MASTODON.md)).
- **Mail** (*Shelf*): IMAP and SMTP with any provider; Inbox, People and Triage views of the same mail; read, reply, write ([docs/MAIL.md](docs/MAIL.md)).
- **Home Control** (*Shelf*): Home Assistant room by room: lights, switches, covers, sensors, scenes ([docs/HOMEASSISTANT.md](docs/HOMEASSISTANT.md)).
- **Phone** (*Shelf*, experimental): SIP calls (Fritz!Box, sipgate and others). You hear over Bluetooth and speak with your Bluetooth headset ([docs/PHONE.md](docs/PHONE.md)).

### Claude

- **Claude** (*Shelf*): chat with Claude, and follow your Claude Code sessions: what runs and what needs you, each session's steps, and, away from the desk, their permission requests to allow or deny. It talks to the Claude bridge on your computer, which uses your Claude Code sign-in ([bridge/](bridge/README.md), [docs/CLAUDE-APP.md](docs/CLAUDE-APP.md)).
- **It can look things up** in your Nextcloud (Deck, calendar, tasks) and in project folders you name, and **hand work** to a separate Claude in a project, with permission requests on the Kindle.
- **From anywhere**: through Tailscale Funnel, without Tailscale on the Kindle. From outside, nothing can be approved.

| Chat, with Mic and Call | On a call with Claude | Phone with a Bluetooth headset |
|---|---|---|
| ![Claude chat with Mic and Call](docs/claude-voice.png) | ![Call with Claude](docs/claude-call.png) | ![Phone with level meter](docs/phone-headset.png) |

*Screenshots from the simulator, with sample data.*

### Your voice (experimental)

The Kindle has no microphone and Amazon's Bluetooth only plays to headphones. A small kernel module and a hands-free program get the earbuds' microphone working anyway, without a custom kernel ([docs/BLUETOOTH.md](docs/BLUETOOTH.md)).

- **Mic** in the Claude app: speak, your computer turns it into text. Works.
- **Call** in the Claude app: a spoken conversation with Claude. Built, not yet tried end to end.
- **Phone** with the Bluetooth headset and a level meter. Used for calls on one Kindle with one headset; narrowband sound, and long calls can stutter.

Only on the Kindle 11th gen with firmware 5.17.1.0.3 so far, and you build the pieces yourself: they are not in the package or the store yet.

### Games and tools (*Shelf*)

- **Games**: Mahjong (the real four-player game, Hong Kong rules, with a coach), Mainhattan (Dope Wars in Frankfurt), Synergy (office career simulator), FreeCell, Nonogram, Sudoku (big number pad, one solution each), Crates (a push puzzle with endless levels), 2048, Four in a Row (play the Kindle, or two players), Lights Out, MineHunt, Vexed and Simon Tatham's Puzzles.
- **Mainhattan**: 30 days to pay back the Kredithai in the Bahnhofsviertel. Trade Ebbelwoi, Grie Soß, Handkäs, Bembel, Messe-Tickets and Bitcoin between six districts, or switch to the classic Dope Wars goods (menu ▸ Goods). Watch out for the Ordnungsamt and pickpockets at the Hauptwache; the Sparkasse in the Westend pays interest.
- **Synergy**: an office career from Intern to VP of Synergy. Your day runs 9:00 to 17:00 in a planner; meetings you attend become turn-based fights (Circle back, Synergize, Go on mute, "Hard stop"), mails come with three replies, and coffee refills your Energy. Promotions on Fridays.
- **Calculator**: big keys and a tape of the last steps above the result. Menu ▸ Copy result puts the number on the clipboard.
- **Note Pad**: draw and write with your finger on a full page (Pen, Thick, Eraser, Clear, pages back and forth, New). Pages stay on the Kindle and are saved as pictures in `PALM/Sketches` (SVG); with Nextcloud set up they also go to Files, folder *Palm Sketches*.
- **Expense**: the month at a glance (your total, the biggest categories, who owes whom) and quick entry with a keypad. **Split** shares a cost with the people under Menu ▸ People; **Settle up** clears the balances. `PALM/Expense/expenses.csv` is kept up to date (and goes to Files, folder *Palm Expense*, with Nextcloud).
- **Alarm** (in Clock, new): the front light blinks and a chime plays on your Bluetooth speaker, both growing slowly; pick your speakers in the order to try them. Stop it with the power button or a tap. The sound goes over our own Bluetooth stack (`btmusic`, see [docs/BLUETOOTH.md](docs/BLUETOOTH.md)); without it, over the Kindle's own. While set, the Kindle stays awake. Not in the download package yet, and not yet tried over a night.

  ![alarm](docs/clock-alarm.png)
- **Clock**: a big clock, a stopwatch and a meeting timer (5 to 45 minutes, +5 min, Pause). No speaker on the Kindle, so the timer shows itself: the screen turns black for the last 5 minutes and the front light blinks at 0.

| Dock | Lock screen | Nextcloud setup |
|---|---|---|
| ![dock](docs/dock.png) | ![lock](docs/lock.png) | ![setup](docs/nextcloud-setup.png) |

| Deck | Notes in Memo Pad | PIN lock | Home pages |
|---|---|---|---|
| ![Deck](docs/deck.png) | ![Notes](docs/notes.png) | ![PIN](docs/pin.png) | ![pages](docs/home-pages.png) |

| Mainhattan | An event | Synergy | A meeting |
|---|---|---|---|
| ![Mainhattan](docs/mainhattan.png) | ![event](docs/mainhattan-event.png) | ![Synergy](docs/synergy.png) | ![meeting](docs/synergy-meeting.png) |

| Synergy inbox | Claude: usage |
|---|---|
| ![inbox](docs/synergy-inbox.png) | ![Claude](docs/claude-usage.png) |

| Calculator | Note Pad | Expense | Clock | Beam |
|---|---|---|---|---|
| ![Calculator](docs/calculator.png) | ![Note Pad](docs/notepad.png) | ![Expense](docs/expense.png) | ![Clock](docs/clock.png) | ![Beam](docs/beam.png) |

## Install

You need what [Before you try it](#before-you-try-it) lists. SSH is optional; KOReader has a server for it (Tools ▸ Network ▸ SSH server, port 2222).

**Over SSH** (on the Kindle):

```sh
cd /mnt/us && { curl -fL -o p.tgz https://raw.githubusercontent.com/philffm/kindle-palmos/main/dist/pumpkin-kindle-armhf.tar.gz || curl -fLk -o p.tgz https://raw.githubusercontent.com/philffm/kindle-palmos/main/dist/pumpkin-kindle-armhf.tar.gz; } && sha256sum p.tgz
```

The checksum it prints has to be the one in [`dist/latest.txt`](dist/latest.txt) (the second try is for Kindles that cannot verify GitHub's certificate, so this check matters). If it is, unpack:

```sh
cd /mnt/us && tar xzf p.tgz && rm p.tgz
```

**Over USB**: download [`dist/pumpkin-kindle-armhf.tar.gz`](dist/pumpkin-kindle-armhf.tar.gz), unpack it, and copy `pumpkin` to the root of the Kindle drive and `extensions/palmos` **into** the `extensions` folder that is already there.

**Merge, never replace.** Replacing the Kindle's `extensions` folder removes your other KUAL extensions, and replacing `pumpkin` removes all your Palm data. (The Mac's Finder replaces a folder instead of merging it.) Eject the drive before unplugging.

Either way you get `/mnt/us/pumpkin` (Palm OS) and `/mnt/us/extensions/palmos` (the KUAL menu).

## Start and stop

- **Start**: open KUAL and choose **PumpkinOS ▸ Start PumpkinOS**. Over SSH, run `/mnt/us/pumpkin/run.sh` instead.
- **Start without KUAL** (Véra and other jailbreaks that do not bring it; **not tried on such a Kindle yet**): copy `PalmOS.sh` and `PalmOS-Stop.sh` from `pumpkin/scriptlets` into the `documents` folder of the Kindle. They show up in the library like books; open `PalmOS` to start Palm OS and `PalmOS-Stop` to stop it (`PalmOS-Free` also stops the Kindle UI, like the KUAL entry of the same name). If nothing happens, `pumpkin/kual.log` says why, and a report in the [issues](https://github.com/philffm/kindle-palmos/issues) helps a lot.
- **Stop**: in Home, open the menu (the ☰ icon in the dock) and choose **Exit to Kindle**. This returns you to KOReader if it was running, otherwise to the Kindle home screen. KUAL also has **Stop PumpkinOS**.

While Palm OS runs, the Kindle's own UI is paused. KOReader is closed (it holds the touchscreen for itself) and started again when you exit Palm OS; its SSH server keeps running.

## Using it

- **Write**: use Graffiti strokes in the box (letters on the left, numbers on the right). Your stroke shows in black ink as you write. You can also tap the keyboard icon in the dock for an on-screen keyboard: a number row on top, hold a letter for its variants (u: ü ù ú û), hold space to choose one of five layouts.
- **Settings**: **System ▸ Settings** (also Home menu ▸ **Settings...**) has what follows.
- **Graffiti**: the writing box stays closed and opens by itself when a text field takes the focus (a memo, an event, a contact), then closes again. Apps use the whole height meanwhile. Open or close it any time with the chevron at the right of the dock; if you close it while typing, it stays closed for that field.
- **Encryption** (experimental: back up first, a forgotten passphrase cannot be reset): **Settings ▸ Encryption** encrypts all Palm data on the Kindle. You type a passphrase when Palm OS starts; waking up only needs the PIN. See [docs/ENCRYPTION.md](docs/ENCRYPTION.md).
- **PIN lock**: **Settings ▸ PIN lock** sets a PIN of 4 to 8 digits. Palm OS then asks for it when it starts and every time the Kindle wakes up; after 5 wrong tries it waits 30 seconds. The same place changes or turns off the PIN. Only a salted hash is stored (`PALM/Security/pin`). The PIN keeps someone holding the Kindle out of Palm OS; it doesn't encrypt your data, which is still readable over USB.
- **Lock**: press the power button. Press it again to wake, then tap **Unlock** (or swipe up from the bottom); with a PIN set, the keypad comes next. You're back in the app you were using.
- **Today**: the weather for three days, the quote of the day, your next events and open To Dos on one page.
- **Set up**: the first start plays the intro and then shows a checklist (name, weather, PIN, encryption, Nextcloud, intro). **Settings ▸ Set up, step by step** brings it back.
- **Weather**: **Settings ▸ Weather**, type your town. The lock screen then shows today's weather from [Open-Meteo](https://open-meteo.com) (free, no account), fetched every 30 minutes over Wi-Fi. **Off** removes it.
- **Quote of the day**: from a built-in list, or your own: put `pumpkin/vfs/app_card/PALM/quotes.txt` on the Kindle with one `text|author` a line (Windows-1252).
- **Kindle programs**: Home's **Kindle** category (also under All) shows KOReader and KUAL when they're installed, and the Kindle's own home screen. Tapping one closes Palm OS and opens it; come back with KUAL ▸ Palm OS ▸ Start Palm OS.
- **Beam as a QR code**: the Beam items in Address, Date Book, To Do and Memo Pad (Record menu) show a QR code instead of using infrared. Your phone's camera reads it: a contact as a vCard, an event as a calendar entry, a to do or memo as text. Long memos are cut at about 2,900 characters.
- **Night stand**: the lock screen sideways, for a Kindle lying next to the bed: **Settings ▸ Night stand, lying** (turned left or right), or the **Turn** button next to Unlock. New, and not yet tried over a night.
- **Power saving**: **Settings ▸ Power saving**. The Kindle then really sleeps while locked. The lock screen keeps date, weather and next events (days by name, so they stay right), says when it was locked and has no clock and no Unlock button: the power button unlocks. Waking takes a few seconds. Turns wake by swipe off. New, and not yet well tried.

  ![lock screen with power saving](docs/lock-powersave.png)
- **Wake by swipe**: **Settings ▸ Wake by swipe**. The touchscreen then stays on while locked, so a swipe wakes the Kindle without the power button. It uses a little more battery, and doesn't work with `pumpkin/deepsleep` (a sleeping Kindle can't feel touch). The front light goes off while locked and comes back at its level. While locked, the clock still updates every minute. The Kindle stays awake so it answers at once; to let it sleep instead (better battery, a few seconds to wake), create an empty file `pumpkin/deepsleep`.
- **Quiet hour**: **Settings ▸ Quiet hour, Wi-Fi off** switches Wi-Fi off for 30, 60 or 120 minutes (tap again to change, then Off) and back on at the end, when you set it Off, or when Palm OS ends. While it is off, SSH and everything that needs the network (sync, weather, departures, Wiki) waits. `quiet.sh` does it with `lipc-set-prop com.lab126.cmd wirelessEnable`; not yet tried on a device.
- **Lock picture**: **Settings ▸ Lock picture** shows one of twelve patterns that the Kindle draws itself (Waves, Rings, Equalizer, Dots, Spiral, Ridges, Rays, Grid, and four from the office: Cascade, Sticky notes, Spreadsheet, Helper), or a different one each day. Off keeps the usual lock screen with weather and events.
- **Connections**: the icon left of the battery shows Bluetooth (with two dots when something is connected) and the Wi-Fi signal (`!` no internet, `x` Wi-Fi off). Tap it for the panel: a small modem with lights for Wi-Fi, internet and sound, then the network, the headphones, traffic and address in plain words, and a button for Bluetooth. With headphones on it plays a dial-up handshake (made here from sine waves and noise). Tap elsewhere to close it.
- **Quick settings**: tap the adjust icon (three sliders) in the dock. A full page opens over the app you are in: front light, volume, tiles for Wi-Fi, Bluetooth, dark mode, bold text, power saving and quiet hour, and where Bluetooth sound goes (our own stack or the Kindle's). **Done** or the icon again takes you back. Home also has the light: tap the battery in the title bar, or Home menu ▸ **Brightness...**.

  ![Quick settings behind the adjust icon](docs/quick-settings.png)
- **Dark mode**: **Settings ▸ Dark mode**. It applies everywhere, including the lock screen. E-ink ghosts more in dark mode, so the screen does a full refresh more often (every 10 updates instead of 30).

  ![dark mode](docs/dark-mode.png)
- **Intro**: the pictures move on by themselves. Tap the right side for the next one, the left side to go back; at the end, tap to start again.
- **Clock and time zone**: they follow the Kindle. Palm's time zone and country (Preferences ▸ Date & Time, Formats) are taken from the Kindle's zone at every start; when the country changes, its date and time formats come with it. If something is off, put a zone name such as `Europe/Madrid` in `/mnt/us/pumpkin/tz`; `pumpkin/tz.log` shows what was detected.

### Nextcloud

1. With Wi-Fi on, open **Shelf** and get **Nextcloud** (and **Deck** for boards), under Cloud. Then open Nextcloud and tap **Set up**.
2. Enter your server address, for example `cloud.example.com`, and tap **Connect**.
3. Scan the QR code with your phone, sign in, and tap **Grant access**.
4. Back on the Kindle, tap **Back** and then the two arrows. The Deck app's menu also has **Sync with Nextcloud**.

The Kindle receives an app password of its own, stored only on the Kindle in `/mnt/us/sync.conf` (an older `nextcloud.conf` is taken over by itself and left in place). To revoke it, go to Nextcloud ▸ Settings ▸ Security. The first sync of a large address book takes a while, and the screen shows each step. More details, including limits, are in [docs/NEXTCLOUD.md](docs/NEXTCLOUD.md).

## Update

On the Kindle, open **System** and install the new release there; it needs only Wi-Fi ([docs/UPDATES.md](docs/UPDATES.md)). Your data, in `pumpkin/vfs`, is kept.

By hand: choose **Exit to Kindle** first, then use the same command as for installing. Over USB, back up `pumpkin` first and copy the new files into it; do not replace the folder.

Right after a push, GitHub's `main` link may serve the old file for a few minutes. In that case, replace `main` with the commit ID.

## Uninstall

Choose **Exit to Kindle**, then delete `pumpkin/` and `extensions/palmos/` from the Kindle, and if you no longer want them `palm/` (your own apps and offline music), any `*.conf` files you or Palm OS put at the top of the drive (they hold app passwords and tokens: revoke those too) and `pumpkin-update.tgz`. To keep your data, copy `pumpkin/vfs` first (with encryption on, also `pumpkin/vault.enc`).

## Troubleshooting

- **Screen stuck after a crash**: hold the power button until the Kindle restarts; Palm OS does not start by itself. Or, over SSH, run `killall pumpkin; killall -CONT cvm awesome volumd; lipc-set-prop com.lab126.powerd preventScreenSaver 0`.
- **Logs**: `pumpkin/pumpkin.log` (Palm OS), `pumpkin/ncsync.log` (Nextcloud), `pumpkin/power.log` (sleep and wake, for the lock screen), `pumpkin/weather.log` (weather) and `pumpkin/kual.log` (started from KUAL).
- **Emoji**: Palm fonts have no emoji, so they're left out on the Kindle. Contacts and events that contain emoji are read-only there, so Nextcloud keeps them.
- **Sync shows "error"**: see `ncsync.log`. "refused the user or app password" means the app password was revoked; run Set up again.

## Architecture

Four layers talk through one narrow channel each: the Palm apps and the shell scripts only exchange small files under `PALM/`, so no app ever holds a password or opens a network connection. [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md) has the details. The diagrams are UML in Mermaid (GitHub draws them).

**Components**

```mermaid
flowchart TB
  subgraph Kindle["Kindle (not ours)"]
    FB[FBInk / e-ink panel]
    EV[evdev touch and keys]
    LIPC[lipc, powerd, KOReader, KUAL]
  end
  subgraph Shell["Shell layer (pumpkin/*.sh)"]
    RUN[run.sh: start, stop, update, hand-off]
    BOOT[bootui: boot and update screens]
    VAULT[vault: optional encryption]
    D["daemons: ncsync, weather, shelf,<br/>ha, rss, mpd, mastodon"]
  end
  subgraph Native["Native layer (C)"]
    LK[libkindle: scaling, waveforms,<br/>dark mode, dock, touch, power]
    PO[PumpkinOS + patch:<br/>Palm OS API, Graffiti, keyboard]
  end
  subgraph Apps["Palm apps (PRC)"]
    CORE[Home, Lock, System, PIM apps]
    STORE[Shelf apps: games, Deck,<br/>News, Mastodon, Mahjong ...]
  end
  CONF[("/mnt/us/*.conf<br/>tokens, mode 600")]
  NET(("Nextcloud, GitHub store,<br/>Mastodon, Home Assistant,<br/>Open-Meteo, RSS, MPD"))
  PALM[("vfs/app_card/PALM/<br/>request and status files")]

  RUN --> BOOT & VAULT & D & PO
  PO --> LK --> FB
  EV --> LK
  RUN --> LIPC
  CORE & STORE -->|Palm OS API| PO
  CORE & STORE <-->|write request, read status| PALM
  D <-->|poll| PALM
  D --> CONF
  D <-->|HTTPS| NET
```

**An app asks for something from the network** (Mastodon here; News, Home Control, Shelf and the Nextcloud sync work the same way)

```mermaid
sequenceDiagram
  actor You
  participant App as Mastodon app (Palm OS)
  participant Files as PALM/Mastodon/
  participant Daemon as mastodon.sh
  participant Conf as /mnt/us/mastodon.conf
  participant Server as Mastodon server
  You->>App: tap Refresh
  App->>Files: append "home" to request
  App->>Files: read status (busy)
  loop every 2 s
    Daemon->>Files: request there?
  end
  Daemon->>Conf: read token
  Daemon->>Server: GET /api/v1/timelines/home
  Server-->>Daemon: JSON
  Daemon->>Files: write home (one line per post), status "ok"
  App->>Files: status changed: read home
  App-->>You: draw the timeline
```

**A software update** (System app)

```mermaid
sequenceDiagram
  actor You
  participant Sys as System app
  participant Shelf as shelf.sh
  participant GH as GitHub (dist/)
  participant Run as run.sh
  participant Boot as bootui
  You->>Sys: Install 0.32
  Sys->>Shelf: PALM/Update/request "install"
  Shelf->>GH: download package, check SHA-256
  Shelf-->>Sys: state "ready"
  Sys->>Run: PALM/Kindle/launch = update, close Palm OS
  Run->>Boot: bootui -u 0.32 (floppy, progress bar)
  Run->>Run: unpack over pumpkin/, data stays
  Run->>Run: exec the new run.sh
  Run-->>You: Palm OS starts again, new version
```

**What runs on the Kindle**

```mermaid
stateDiagram-v2
  [*] --> KindleUI
  KindleUI --> PalmOS: KUAL or SSH starts run.sh
  KOReader --> PalmOS: KUAL (KOReader is closed, remembered)
  PalmOS --> PalmOS: lock screen while the Kindle sleeps
  PalmOS --> Updating: System > Install
  Updating --> PalmOS: new run.sh
  PalmOS --> KOReader: Home > Kindle > KOReader, or back where you came from
  PalmOS --> KindleUI: Exit to Kindle
  PalmOS --> KUAL: Home > Kindle > KUAL
```

**A turn in Mahjong** (the engine runs the computer players until you are needed)

```mermaid
stateDiagram-v2
  [*] --> Draw
  Draw --> YourTurn: you drew
  Draw --> AITurn: a computer player drew
  Draw --> HandOver: the wall is empty
  AITurn --> HandOver: self-drawn win (3 faan or more)
  AITurn --> Draw: kong, replacement tile
  AITurn --> Resolve: discard
  YourTurn --> Resolve: discard
  YourTurn --> Draw: kong
  YourTurn --> HandOver: Mahjong!
  Resolve --> Claim: you may win, pung, kong or chow
  Claim --> HandOver: Mahjong!
  Claim --> YourTurn: pung or chow
  Claim --> Resolve: Pass
  Resolve --> HandOver: a computer player wins
  Resolve --> AITurn: a computer player pungs or chows
  Resolve --> Draw: nobody claims, next player
  HandOver --> Draw: Next hand
  HandOver --> [*]: last round played
```

## More

- [docs/STORY.md](docs/STORY.md): how this came about, from a Palm Tungsten E2 with a dead battery to the iterations of one long day.
- [docs/ENCRYPTION.md](docs/ENCRYPTION.md): the optional data encryption.
- [docs/NEXTCLOUD.md](docs/NEXTCLOUD.md): how the sync works, what maps to what, limits.
- [docs/BUILDING.md](docs/BUILDING.md): toolchain, cross-build, simulator, packaging.
- [docs/PORTING.md](docs/PORTING.md): other Kindle models and other e-readers (untested).
- [docs/DESIGN.md](docs/DESIGN.md): the design system: background. The versioned source is [design/](design/README.md) (language, tokens, which app complies, a check script).
- [docs/NEW-APP.md](docs/NEW-APP.md): a new app, step by step.
- [docs/ARCHITECTURE.md](docs/ARCHITECTURE.md): layers, where a change belongs, rules against clutter, performance budget.
- [docs/HOMEASSISTANT.md](docs/HOMEASSISTANT.md): Home Control, Home Assistant on the Kindle.
- [docs/NEWS.md](docs/NEWS.md): News, FreshRSS and Miniflux on the Kindle.
- [docs/MASTODON.md](docs/MASTODON.md): Mastodon, signing in with a QR code.
- [docs/PHONE.md](docs/PHONE.md): Phone (experimental), SIP calls over Bluetooth.
- [docs/MAHJONG.md](docs/MAHJONG.md): Mahjong, Hong Kong rules, the coach.
- [docs/AUDIO.md](docs/AUDIO.md): sound over Bluetooth: radio, Nextcloud music offline, system sounds, pairing.
- [docs/BLUETOOTH.md](docs/BLUETOOTH.md): the Bluetooth headset microphone (experimental), how it works, which Kindles.
- [docs/MUSIC.md](docs/MUSIC.md): Music, a remote for MPD.
- [docs/EMERGENCY.md](docs/EMERGENCY.md): the emergency pass. [docs/TRAVEL.md](docs/TRAVEL.md): Travel.
- [docs/WIKI.md](docs/WIKI.md): Wiki; text licence.
- [docs/BODY.md](docs/BODY.md): Body; where its facts come from.
- [docs/DEPARTURES.md](docs/DEPARTURES.md): Departures, trains and buses; data sources.
- [docs/UPDATES.md](docs/UPDATES.md): software updates from the Kindle (System app).
- [docs/ACCOUNTS.md](docs/ACCOUNTS.md): the Accounts app, every service the Kindle signs in to.
- [docs/POWER.md](docs/POWER.md): power modes, what the Kindle does when you stop touching it.
- [docs/USAGE.md](docs/USAGE.md): usage log (screen time and reading) for a Wrapped page.
- [docs/SHELF-SOURCES.md](docs/SHELF-SOURCES.md): Shelf sources, Palm apps from more than one place.
- [docs/SCRIPTS.md](docs/SCRIPTS.md): other scripts (Cyrillic, Greek, Chinese, Japanese, Korean), first building blocks.
- Plans, nothing built yet: [docs/REAL-PALM.md](docs/REAL-PALM.md) (our apps on real Palm devices), [docs/KAIVO-PLAN.md](docs/KAIVO-PLAN.md) (a reading library with an encrypted sync place).
- [docs/APPS.md](docs/APPS.md): installing your own Palm apps (.prc) over USB.
- [docs/INTERNALS.md](docs/INTERNALS.md): Kindle display driver, dock, hard buttons, lock screen, PumpkinOS patches.
- [CHANGELOG.md](CHANGELOG.md)

## Disclaimer

This is an unofficial hobby project. You use it **at your own risk**.

- **No warranty.** The software and documentation are provided "as is", without warranty of any kind, express or implied, including fitness for a particular purpose (see sections 15 and 16 of the [GPL-3.0](LICENSE)).
- **No liability.** To the extent permitted by applicable law, the authors and contributors are not liable for any damage or loss arising from installing or using it. That includes a bricked or damaged device, data loss or leaked data, battery drain, lost warranty or account restrictions, costs from calls or online services, and missed alarms, appointments or connections.
- **Your device, your decision.** Jailbreaking and modifying an e-reader may breach the maker's terms of use and may void your warranty. Check what applies to you, and back up your data first.
- **Don't rely on it where it matters.** It is not a medical device: the Body cards and the Emergency pass are no substitute for professional help. Phone is experimental and must not be counted on for emergency calls. Alarm, timetables and travel information can be wrong or fail.
- **Third parties.** Not affiliated with, endorsed by or supported by Amazon, Palm, Kobo, PocketBook, reMarkable, Anthropic or any other company named here. Names and trademarks belong to their owners.

## Licenses

PumpkinOS is GPL-3.0, and so are the PumpkinOS changes and Kindle modules here ([LICENSE](LICENSE)). Bundled apps keep their own licenses, which are listed in `pumpkin/licenses/`:

- Vexed: GPL-2.0
- Simon Tatham's Puzzles: MIT
- qrcodegen by Nayuki: MIT
- FBInk: GPL-3.0
- DejaVu Sans (the font of the encryption screens and of the larger reading text, `apps/readfonts`): Bitstream Vera license

The Bluetooth kernel module in `tools/btmic/kmod` is GPL-2.0; `btphone` and `btmusic` are built on [BTstack](https://github.com/bluekitchen/btstack), which is free for personal, non-commercial use only and not included here; build the two yourself with `tools/btmic/build.sh`, no ready-made binaries are distributed.

The games written for this port (Mainhattan, Synergy, 2048, Four in a Row, Lights Out), Home, Nextcloud, Deck, Claude, Calculator, Note Pad, Expense, Clock, Departures, Emergency, Travel, Wiki, Body, Intro and Lock are GPL-3.0. Departures uses timetables from [Transitous](https://transitous.org/sources/) (address data © OpenStreetMap contributors) and map outlines from Natural Earth (public domain). Body's health texts contain public sector information licensed under the Open Government Licence v3.0 ([docs/BODY.md](docs/BODY.md)). Wiki shows text by the Wikipedia and Wikivoyage authors (CC BY-SA 4.0). The Claude app is a fan project, not made by Anthropic. The Intro's pictures are drawn in the project's design canvas (pixel font: Press Start 2P, SIL OFL); `apps/Intro/tools` renders and packs them.
