# What is in it

The package holds the core; everything marked *App Shelf* is one tap away in **App Shelf**, the built-in app store. Calculator, Clock, Note Pad, Emergency pass, Graffiti and Reader come with the package too, installed once: remove one in App Shelf and it stays removed, also after an update.

## The organizer

- **Home**: a classic Palm launcher with the time, Bluetooth and Wi-Fi and the battery level in the title, categories (All, Apps, Games, Nextcloud), a 4-column icon grid and the Nextcloud sync status. Change pages by swiping across the icons, with the arrows next to the page number, or with the dock's up/down.
- **Other start screens** (System > Settings > Home screen): *Daily sheet* (date, weather, next events and To Dos, the book you are reading, apps by purpose and a register from A to Z), *Write* (write the first letters of an app, return opens it) and *Kiez* (a little town whose houses hold your apps; they can move, and new ones arrive with a removal van).
- **Easier to read**: System > Settings > Display > Bold text, and "Aa" in Reader and Wiki for three text sizes.
- **Resolution** (System > Settings > Display): *Larger* (the Retro pixel style) or *More space* (Sharp): every Palm pixel is exactly 2 × 2 Kindle pixels, so lines and letters are even, controls 25 % smaller and more fits on a screen. From the next start; a screen turned at start is *Larger* ([docs/SHARP.md](SHARP.md)).
- **Dock**: the strip under the Graffiti area. It has Home, Menu, Find, Keyboard, an adjust icon (three sliders) that opens light and sound, a chevron that hides or shows Graffiti, and four round buttons for Date Book, Address Book, To Do and Memo Pad.
- **Apps**: Date Book, Address Book, To Do List, Memo Pad, Edit, Command and Preferences (from PumpkinOS).
- **Today** (*App Shelf* or core): weather for three days, the quote of the day, your next events and open To Dos on one page.
- **Lock screen**: when the Kindle sleeps, the whole screen (no dock) shows the date, a large clock, today's weather, your next events, a quote of the day, the battery level and the sync status. E-ink keeps the picture without power.
- **Start screen**: a 90s self test in a pixel font (CPU, memory, screen), then a loading bar until Home appears. The first start after an install asks you to tap three targets to check the touchscreen.
- **Intro**: "Same system. New body." A short pixel story about this port in nine pictures: an organizer from 1996 with a dead battery, a floppy disk with a time machine, before and after (sync by cable vs your own Nextcloud, stylus vs finger, 160×160 vs paper, floppy vs cloud) and how to use it.
- **Emergency pass** (*App Shelf*): blood type, allergies, medication and who to call, readable from the locked Kindle; you choose what shows ([docs/EMERGENCY.md](EMERGENCY.md)).
- **Travel** (*App Shelf*): a country on one page, offline ([docs/TRAVEL.md](TRAVEL.md)).
- **Highlights** (*App Shelf*): what you marked in your Kindle books and the words you looked up ([docs/HIGHLIGHTS.md](HIGHLIGHTS.md)).
- **Wiki** (*App Shelf*): Wikipedia and the Wikivoyage travel guide, kept for reading without a network ([docs/WIKI.md](WIKI.md)).
- **Dict** (*App Shelf*): an offline dictionary, English-German from FreeDict to start; the list narrows with every letter, a word list to keep, and other apps can open a word in it ([docs/DICT.md](DICT.md)).
- **Body** (*App Shelf*): first aid cards with a CPR counter, and neck and back pain sorted by how urgent; not medical advice ([docs/BODY.md](BODY.md)).
- **Knowledge** (*App Shelf*): notes that link to each other with `[[Title]]`, with backlinks, search and a graph of the neighbours ([docs/KNOWLEDGE.md](KNOWLEDGE.md)).
- **Wi-Fi sharing** (System ▸ Wi-Fi ▸ Share): start the kindle-repeater extension from Palm OS, with a QR code to join ([docs/SHARING.md](SHARING.md)).
- **Transit** (*App Shelf*, was Departures): trains and buses from where you are to your places or to what your calendar names, a world map and saved timetables ([docs/DEPARTURES.md](DEPARTURES.md)). The next connection shows on Home and the lock screen.
- **System**: **Settings** in one place (dark mode, night stand, keyboard, PIN, encryption, weather and more), **Storage** (what takes the room: apps, maps, dictionaries, music; maps and dictionaries can be removed there), the installed version, updates over Wi-Fi ([docs/UPDATES.md](UPDATES.md)), Bluetooth devices, storage and battery.
- **Your own Palm apps**: copy `.prc` files over USB and install them from App Shelf ([docs/APPS.md](APPS.md)).

## Sound over Bluetooth

The Kindle has no speaker, but it plays to Bluetooth headphones and speakers ([docs/AUDIO.md](AUDIO.md)). Pair them in **System ▸ Bluetooth**.

- **Listen** (*App Shelf*): internet radio with search, your music folders and playlists from Nextcloud (also kept offline), podcasts with Nextcloud sync, a remote for an MPD player at home, favorites and an "Up next" list ([docs/LISTEN.md](LISTEN.md)). It keeps playing while you use other apps.
- **System sounds**: short chimes, and a dial-up handshake in the Connection panel.

## Your services

- **Nextcloud** (in App Shelf): two-way sync of all calendars with Date Book, all address books with Address Book and Nextcloud Notes with Memo Pad, plus your Deck boards in the Deck app. You set it up by scanning a QR code with your phone.
- **Deck**: Nextcloud Deck boards in the style of Palm's To Do list. Each stack is a heading with its cards under it: a check box for done, the title and the due date. Change boards with the picker at the top right; **New**, **Details** and **Move** do the rest. Changes go to Nextcloud with the next sync.
- **News** (*App Shelf*): RSS and Atom feeds without any server, or your FreshRSS or Miniflux; articles open as pages to turn ([docs/NEWS.md](NEWS.md)).
- **Screen in browser** (System > Connections): the screen as a web page on your network, with control, sound, visuals and Chromecast ([docs/SCREEN.md](SCREEN.md)). Experimental.
- **Chat** (*App Shelf*, new): every message in one list: XMPP and Matrix (accounts from Accounts), bitchat's public places, and your radio mesh ([docs/CHAT.md](CHAT.md)).
- **Mesh** (*App Shelf*, new): your own Meshtastic or MeshCore node over Wi-Fi or (MeshCore) Bluetooth: nodes, map, sensors; its messages are in Chat ([docs/MESH.md](MESH.md)). Experimental.
- **Mastodon** (*App Shelf*): home timeline and mentions, favourite, boost, reply and write; sign in by QR code ([docs/MASTODON.md](MASTODON.md)).
- **Mail** (*App Shelf*): IMAP and SMTP with any provider; Inbox, People and Triage views of the same mail; read, reply, write ([docs/MAIL.md](MAIL.md)).
- **Home Control** (*App Shelf*): Home Assistant room by room: lights, switches, covers, sensors, scenes ([docs/HOMEASSISTANT.md](HOMEASSISTANT.md)).
- **Phone** (*App Shelf*, experimental): SIP calls (Fritz!Box, sipgate and others). You hear over Bluetooth and speak with your Bluetooth headset ([docs/PHONE.md](PHONE.md)).

## Claude

- **Claude** (*App Shelf*): chat with Claude, and follow your Claude Code sessions: what runs and what needs you, each session's steps, and, away from the desk, their permission requests to allow or deny. It talks to the Claude bridge on your computer, which uses your Claude Code sign-in ([bridge/](../bridge/README.md), [docs/CLAUDE-APP.md](CLAUDE-APP.md)).
- **It can look things up** in your Nextcloud (Deck, calendar, tasks) and in project folders you name, and **hand work** to a separate Claude in a project, with permission requests on the Kindle.
- **From anywhere**: through Tailscale Funnel, without Tailscale on the Kindle. From outside, nothing can be approved.

| Chat, with Mic and Call | On a call with Claude | Phone with a Bluetooth headset |
|---|---|---|
| ![Claude chat with Mic and Call](claude-voice.png) | ![Call with Claude](claude-call.png) | ![Phone with level meter](phone-headset.png) |

*Screenshots from the simulator, with sample data.*

## Your voice (experimental)

The Kindle has no microphone and Amazon's Bluetooth only plays to headphones. A small kernel module and a hands-free program get the earbuds' microphone working anyway, without a custom kernel ([docs/BLUETOOTH.md](BLUETOOTH.md)).

- **Mic** in the Claude app: speak, your computer turns it into text. Works.
- **Call** in the Claude app: a spoken conversation with Claude. Built, not yet tried end to end.
- **Phone** with the Bluetooth headset and a level meter. Used for calls on one Kindle with one headset; narrowband sound, and long calls can stutter.

Only on the Kindle 11th gen with firmware 5.17.1.0.3 so far, and you build the pieces yourself: they are not in the package or the store yet.

## Games and tools (*App Shelf*)

- **Games**: Mahjong (the real four-player game, Hong Kong rules, with a coach), Mainhattan (Dope Wars in Frankfurt), Synergy (office career simulator), FreeCell, Nonogram, Sudoku (big number pad, one solution each), Crates (a push puzzle with endless levels), 2048, Four in a Row (play the Kindle, or two players), Lights Out, MineHunt, Vexed and Simon Tatham's Puzzles.
- **Mainhattan**: 30 days to pay back the Kredithai in the Bahnhofsviertel. Trade Ebbelwoi, Grie Soß, Handkäs, Bembel, Messe-Tickets and Bitcoin between six districts, or switch to the classic Dope Wars goods (menu ▸ Goods). Watch out for the Ordnungsamt and pickpockets at the Hauptwache; the Sparkasse in the Westend pays interest.
- **Synergy**: an office career from Intern to VP of Synergy. Your day runs 9:00 to 17:00 in a planner; meetings you attend become turn-based fights (Circle back, Synergize, Go on mute, "Hard stop"), mails come with three replies, and coffee refills your Energy. Promotions on Fridays.
- **Calculator**: big keys, six views in a drop-down at the top right: Tape (the last steps above the result), Scientific, VAT and tip, Units, Date and time, Programmer. Menu ▸ Copy result puts the number on the clipboard.
- **Note Pad**: draw and write with your finger on a full page (Pen, Thick, Eraser, Clear, pages back and forth, New). Pages stay on the Kindle and are saved as pictures in `PALM/Sketches` (SVG); with Nextcloud set up they also go to Files, folder *Palm Sketches*.
- **Expense**: the month at a glance (your total, the biggest categories, who owes whom) and quick entry with a keypad. **Split** shares a cost with the people under Menu ▸ People; **Settle up** clears the balances. `PALM/Expense/expenses.csv` is kept up to date (and goes to Files, folder *Palm Expense*, with Nextcloud).
- **Alarm** (in Clock, new): the front light blinks and a chime plays on your Bluetooth speaker, both growing slowly; pick your speakers in the order to try them. Stop it with the power button or a tap. The sound goes over our own Bluetooth program (`kbt`, see [docs/BLUETOOTH.md](BLUETOOTH.md)); where it cannot run, over the Kindle's own. While set, the Kindle stays awake. Not in the download package yet, and not yet tried over a night.

  ![alarm](clock-alarm.png)
- **Clock**: a big clock, a stopwatch and a meeting timer (5 to 45 minutes, +5 min, Pause). No speaker on the Kindle, so the timer shows itself: the screen turns black for the last 5 minutes and the front light blinks at 0.

| Dock | Lock screen | Nextcloud setup |
|---|---|---|
| ![dock](dock.png) | ![lock](lock.png) | ![setup](nextcloud-setup.png) |

| Deck | Notes in Memo Pad | PIN lock | Home pages |
|---|---|---|---|
| ![Deck](deck.png) | ![Notes](notes.png) | ![PIN](pin.png) | ![pages](home-pages.png) |

| Mainhattan | An event | Synergy | A meeting |
|---|---|---|---|
| ![Mainhattan](mainhattan.png) | ![event](mainhattan-event.png) | ![Synergy](synergy.png) | ![meeting](synergy-meeting.png) |

| Synergy inbox | Claude: usage |
|---|---|
| ![inbox](synergy-inbox.png) | ![Claude](claude-usage.png) |

| Calculator | Note Pad | Expense | Clock | Beam |
|---|---|---|---|---|
| ![Calculator](calculator.png) | ![Note Pad](notepad.png) | ![Expense](expense.png) | ![Clock](clock.png) | ![Beam](beam.png) |

## Videotext

*Videotext* shows teletext from Austria, Germany, Switzerland, the Netherlands, Sweden, Czechia and Spain, and news pages in the same look for the UK, Australia, New Zealand and Japan, in its 40-column block characters: tap a page number or type three digits. The pages it points to are also buttons under the page. The menu has Contents and Sources; the screen may be turned. More in [VIDEOTEXT.md](VIDEOTEXT.md). ORF's four channels are read live from text.orf.at, HR, ARD, NOS (Netherlands) and SVT (Sweden) live too; the station list filters by country. BBC, which has no teletext any more, is pages made from its news feeds. ARD, WDR, NDR, SWR and SR come from the community scraper [teletext-archive](https://github.com/defgsus/teletext-archive-2026), which updates a few times a day; the header shows the time of the data. *My pages* are made on the Kindle: an index, the weather and the departures Transit last fetched. The teletext pages belong to their broadcasters.

## Web

*Web* is a small browser for reading. Type an address or words to search (DuckDuckGo) and the page comes as its article: headings, text, lists, quotes and links, turned page by page. Links open in the app, **Back** goes back, **Keep** puts a page on the start page. It runs no JavaScript and shows no pictures, sends no cookies, and checks certificates. Pages that only build themselves with scripts show little or nothing; forms and sign-ins do not work.

## Create and Community apps

- **Create** (*App Shelf*): describe an app and an AI writes it, with its icon; it runs sandboxed and keeps what you put into it. You can type the description or, with a headset microphone and the Claude bridge, speak it. It asks your AI account (**Accounts > AI server**: OpenRouter or any OpenAI-compatible server) or else the Claude bridge on your computer ([apps/Create](../apps/Create/README.md)).
- **Community** (tab in App Shelf): apps people sent in as pull requests, read by a maintainer before they appear ([community/](../community/README.md)).

## Screenshots

| Dock | Lock screen | Nextcloud setup |
|---|---|---|
| ![dock](dock.png) | ![lock](lock.png) | ![setup](nextcloud-setup.png) |

| Deck | Notes in Memo Pad | PIN lock | Home pages |
|---|---|---|---|
| ![Deck](deck.png) | ![Notes](notes.png) | ![PIN](pin.png) | ![pages](home-pages.png) |

| Mainhattan | An event | Synergy | A meeting |
|---|---|---|---|
| ![Mainhattan](mainhattan.png) | ![event](mainhattan-event.png) | ![Synergy](synergy.png) | ![meeting](synergy-meeting.png) |

| Synergy inbox | Claude: usage |
|---|---|
| ![inbox](synergy-inbox.png) | ![Claude](claude-usage.png) |

| Calculator | Note Pad | Expense | Clock | Beam |
|---|---|---|---|---|
| ![Calculator](calculator.png) | ![Note Pad](notepad.png) | ![Expense](expense.png) | ![Clock](clock.png) | ![Beam](beam.png) |
