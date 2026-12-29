# Apps

One entry for each Palm app, then its own modules.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## apps/Accounts/accounts.c

`apps/Accounts/accounts.c`

```text
Accounts: add a service once (Nextcloud, CalDAV, WebDAV, S3, Wallabag, Kaivou) and say what it is used for.
The app draws and asks; pumpkinos-kindle/accounts.sh checks the server and writes /mnt/us/accounts/<id>.conf.
Files in /PALM/Accounts: active, request (lines: list | probe | save <id> | uses <id> | show <id> | remove <id>),
  new (KIND= NAME= URL= USER= PASS= BUCKET= REGION=), uses (words), list (id|name|kind|uses), found (use|label),
  detail (name|kind|url|user|uses|offers), status (busy | ok | error: ...).
```

## apps/AtlasQuiz/atlasquiz.c

`apps/AtlasQuiz/atlasquiz.c`

```text
Atlas Quiz: capitals, currencies, dial codes, driving sides and plugs of the countries in ../Travel/countries.h.
Rounds of ten, never the same country twice in a round. Saves in /PALM/AtlasQuiz/state:
  best=N (best full round)  streak=N (answers right in a row)  beststreak=N  plays=N  miss=n,n,... (one count per country)
```

## apps/Backspin/backspin.c

`apps/Backspin/backspin.c`

```text
Backspin: a music timeline game from live radio. listen.sh finds a station that names its song, looks up the year
and plays it over Bluetooth without showing anything, and prepares the next song while this one is guessed.
The player says where on their timeline of years it belongs.
```

## apps/Beacon/beacon.c

`apps/Beacon/beacon.c`

```text
Beacon: switch this Kindle's location signal on and off. kbt (tools/kbt/findmy.h) sends it; this app reads its
state file and writes requests, through kbt.sh.
  PALM/BtState/active   exists while this app is open: kbt.sh then copies the state
  PALM/BtState/state    "fm|key|on|sending|since"; no such line: Bluetooth is off
  PALM/BtState/request  "findmy on|off|import|forget"
  PALM/BtState/findmy.msg   why an import failed
```

## apps/Bluesky/game.c

`apps/Bluesky/game.c`

Bluesky: the app logic.

## apps/Body/body.c

`apps/Body/body.c`

```text
Body: first aid cards, and neck and lower back pain sorted by how urgent, offline (kindle-palmos).
It never names an illness to you: it asks for warning signs, most urgent first. Texts are in cards.h.
```

## apps/Calc/calc.c

`apps/Calc/calc.c`

```text
Calculator (kindle-palmos): big keys, and six views in a drop-down at the top right (design canvas, LangCalc):
Tape (variant B: a desk calculator with the tape of the last steps), Scientific, VAT and tip, Units, Date and time, Programmer.
Tape works like a desk calculator: a number, an operation, a number, =. % takes a percent of the first number (200 + 10 % = 220).
The arithmetic of the other views is in calcmath.h (plain C, tested on the Mac: tools/calc_test.sh).
```

## apps/Cards/cards.c

`apps/Cards/cards.c`

```text
Cards: flashcards with Leitner spaced repetition. Decks are text files PALM/Cards/<deck>.txt ("front|back" per line),
progress is kept in PALM/Cards/<deck>.prog. The scheduling is in cards_logic.h (tested on the Mac by cards_test.c).
```

## apps/Cards/cards_test.c

`apps/Cards/cards_test.c`

Host test of the Cards logic.

## apps/Chat/chat.c

`apps/Chat/chat.c`

```text
Chat: every message in one list: XMPP, Matrix, bitchat's places and your radio mesh (meshsvc.h; set up in Mesh), as Pidgin does with several accounts. The app only reads and writes /PALM/Chat;
chat.sh and its helpers talk to the servers (docs/CHAT.md). Each service has a folder with the same files:
  status    "ok me|show|note", "setup", "busy ..." or "error: ..."
  convs     id|name|when|unread|room|show|last|seconds        newest first
  roster    id|name|group|show|status|unread
  chat      id|name|room|show|status, then when|i or o|who|text, newest last
  request   "open ID", "close", "send ID TEXT", "add ID", "join ID", "leave ID", "status o|a|d"
"active" exists while the app is open. The screens are made of kchat.h, as Mesh's are (design/LANGUAGE.md, pattern 25).
```

## apps/Claude/game.c

`apps/Claude/game.c`

```text
Claude: Claude on the Kindle, through the Claude bridge on your computer (bridge/ in this repository).
Four views: Chat (talk with Claude), Sessions (your Claude Code sessions: what runs, what needs you, and
"Away from the desk", which sends their permission requests here), Activity (one session's steps and a
pending permission to Allow or Deny) and Usage. claude.sh does the network: the app reads
/PALM/Claude/feed.txt and status, and writes request, say.txt and answers/<id>. Format: docs/CLAUDE-APP.md.
```

## apps/Clock/clock.c

`apps/Clock/clock.c`

```text
Clock: a big clock and a meeting timer (kindle-palmos). Variants A and C of the design canvas together.
Tap 5, 10, 25, 30 or 45 to start the timer; +5 min adds time, Pause holds it, End stops it.
No speaker on the Kindle: for the last 5 minutes the screen turns black (white on black), and at 0
the front light blinks (Home's light file, PALM/light, which libkindle applies) and TIME'S UP shows
until the screen is tapped.
```

## apps/Crates/crates.c

`apps/Crates/crates.c`

```text
Crates for PumpkinOS on Kindle: push every crate onto a mark. Levels are made, not stored: a finished board is
played backwards (crates pulled away from their marks), so every level can be solved, and a level number
always makes the same board. Drawn with the design language in apps/kui.h.
```

## apps/Create/create.c

`apps/Create/create.c`

```text
Create: describe an app, an AI writes it, it lands in Home. pumpkinos-kindle/create.sh talks to the AI;
this app draws, installs what came back (the kit of kit.lua plus the description, in one LuaS resource),
opens, changes and deletes. Files in /PALM/Create:
  request (make | change), say.txt (the description), old.lua (the app to change),
  made.lua (the answer), status (busy | ok | error: ...), pending (the creator being made or changed).
```

## apps/Deck/game.c

`apps/Deck/game.c`

```text
Deck: Nextcloud Deck on the Kindle (design "Deck, again" B and C). Two views, switched with the button
in the bottom row:
  Columns (B): the board's lists side by side, two at a time, cards as boxes with their whole title (three
               lines) and due date; ‹ › or the hard buttons page across. "+ n more" opens that list in
  List (C):    every list under its heading with the count; a tap on a heading folds it; cards with a check
               box (done), the title and the due date; paged.
A card: tap to pick it, tap again for its details. The board is picked in the title.
The data is NCDeckDB, which the Nextcloud app rebuilds from the server on every sync. Changes made here go
into that database at once and, as Deck API calls, into /PALM/Nextcloud/out/deck_*.api for the next sync:
  deck_a<id>_mv.api  move to another stack     deck_c<id>.api  title, description, done
  deck_d<id>.api     delete                    deck_n<n>.api   new card (POST), rewritten while not sent
```

## apps/Departures/departures.c

`apps/Departures/departures.c`

```text
Transit (the database is still called Departures): trains and buses from where you are (kindle-palmos).
Start: where to? A chip each for your calendar and your places, and Search to type it; only what you tap is
fetched; tap a connection for its changes, platforms and stops. The top right says where you are and changes it. Places keeps your stops, each with any labels you
like (Home and Work are where the automatic choices come from),
Map shows them. departures.sh does the network: it takes the lines in PALM/Departures/request and writes the
files read here. The calendar is Date Book, read with its own record code (DateDB.c).
```

## apps/Desk/desk.c

`apps/Desk/desk.c`

```text
Desk: a status board for the Mac at home. tools/desk/desk.py on the Mac writes PALM/Desk/status (one item per
line, fields split by |) and takes PALM/Desk/reply back. Nothing here changes anything on the Mac but those replies.
```

## apps/Dict/dict.c

`apps/Dict/dict.c`

```text
Dict: an offline dictionary (kindle-palmos). Packs made on the Kindle by dict.sh and tools/dictbuild from FreeDict's
dictd files live in PALM/Dict/<id>/; this app reads them itself (binary search on the index through VFS), so a
lookup needs no helper and no network. Views: Look up (the list narrows with every letter), Entry, History,
Dictionaries (installed ones and the catalog; dict.sh downloads and builds over Wi-Fi). Formats and the protocols
for other apps (PALM/Dict/lookup, words, history): docs/DICT.md.
```

## apps/Earbuds/earbuds.c

`apps/Earbuds/earbuds.c`

```text
Earbuds: the earbuds or headphones connected to this Kindle, whatever their make. Volume for all of them; their
battery when they tell it (AirPods, Redmi and Xiaomi buds); noise control for AirPods (tools/kbt/aap.h).
kbt speaks to them; this app reads its state file and writes requests, through kbt.sh.
  PALM/BtState/active   exists while this app is open: kbt.sh then copies the state
  PALM/BtState/state    "a|address|classic|name|state" per sound device (state 1: connected)
                         "ap|address|left|charging|right|charging|case|charging|mode|aware|ear|ear|autopause"
                         "xb|address|left|charging|right|charging|case|charging"      (-1: not told)
                         "bat|address|percent"                 (speakers and headphones, hands-free link)
  PALM/BtState/request  "aap anc 1|2|3", "aap aware 0|1", "aap auto 0|1"
  PALM/Audio/volume, and "volume N" in PALM/Audio/request
```

## apps/Elements/elements.c

`apps/Elements/elements.c`

```text
Elements: the periodic table offline. Table, detail, name list and a quiz of ten questions.
Saves the best score in /PALM/Elements/state ("best=N", "plays=N"), nothing else.
```

## apps/Emergency/emergency.c

`apps/Emergency/emergency.c`

```text
Emergency: what a helper should know, and who to call (kindle-palmos). Tap a line to type it, tick what may be
read while the Kindle is locked. PALM/Emergency/pass holds everything; PALM/Emergency/locked only the ticked
lines, and that is all the lock screen reads (../emergency.h).
```

## apps/Expense/expense.c

`apps/Expense/expense.c`

```text
Expense: what you spend, by month and category, and costs shared with others (kindle-palmos).
Variants B and C of the design canvas together, with splitting: the month at a glance on top, quick
entry below (amount, category, note, split, keypad). List shows and deletes the month's entries;
Split says who paid and who shares, and shows the balances. Everything stays on the Kindle in
ExpenseDB; PALM/Expense/expenses.csv is rewritten after every change (ncsync.sh copies it to Nextcloud
Files when Nextcloud is set up).
```

## apps/Family/family.c

`apps/Family/family.c`

```text
Family: the household on one page, with no account and no network (kindle-palmos).
Today shows each person's day; a tap opens that person (a day at a time, Add takes "15:30 Piano");
two lists for everyone (Shopping, Chores) with a tick; one pinned note. Everything is in FamilyDB on the
Kindle. Design: canvas page "Family, sleep screen, Alt-Tab". Nextcloud as an optional source comes later.
```

## apps/Family/test_famsync.c

`apps/Family/test_famsync.c`

Host test of the Family merge.

## apps/FourRow/game.c

`apps/FourRow/game.c`

Four in a row: rules and drawing.

## apps/FreeCell/game.c

`apps/FreeCell/game.c`

```text
FreeCell for PumpkinOS on Kindle (design "More games"). Eight columns, four cells, four foundations.
Tap a card (it and the cards on it are picked up if they run down in alternating colors), then where it goes:
a column, a cell, a foundation. Tap a picked card again to send it to its foundation. Safe cards go up by
themselves. The deals are the classic numbered ones (game #1 .. #32000), so a game can be played again.
The game in progress is kept in the app's preferences.
```

## apps/Games/games.c

`apps/Games/games.c`

```text
Games: the table for multiplayer games. The Kindle hosts, the phones on the same Wi-Fi play on a web page
(pumpkinos-kindle/games, docs/GAMES.md). This app switches the table on and off and shows the code to scan.
Files in /PALM/Games (vfs/app_card/PALM/Games on the Kindle), written by games.sh:
  state     "off", or "on", the page address and the Wi-Fi name, one per line; "off" + "no Wi-Fi" when there is none
  request   "on" or "off", written by this app, taken and cleared by games.sh
```

## apps/Games/qrcodegen.c

`apps/Games/qrcodegen.c`

```text
QR Code generator library (C)

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:
- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```

## apps/Graffiti/graffiti.c

`apps/Graffiti/graffiti.c`

```text
Graffiti: learn the strokes (kindle-palmos). One letter or number at a time is shown as a line; you write it in the
Graffiti box and the next one comes. The app does not recognise anything itself: it waits for the key the system's
recognizer (libpumpkin grail.c) sends, so it teaches exactly the strokes this Kindle understands. The lines in
glyphs.h are checked against that recognizer by a host test (apps/Graffiti/test_grail.c).
```

## apps/Graffiti/test/test_grail.c

`apps/Graffiti/test/test_grail.c`

Host test: feeds pen strokes into the Graffiti recogniser.

## apps/Highlights/highlights.c

`apps/Highlights/highlights.c`

```text
Highlights: what you marked in books on this Kindle, by book, and the words you looked up. highlights.sh turns
the Kindle's own files into PALM/Highlights/ (formats there); this app only reads them, and the words kept in Dict
(PALM/Dict/words).
```

## apps/Home/game.c

`apps/Home/game.c`

```text
Home: classic Palm-style launcher for PumpkinOS on Kindle.
Time in the title tab, a category picker (All / Apps / Games / Nextcloud), a 4-column icon grid with paging.
The dock is the Palm hard-button row in the Graffiti strip (Calendar, Contacts, To Do, Memos).
```

## apps/HomeCtl/homectl.c

`apps/HomeCtl/homectl.c`

```text
Home Control: Home Assistant room by room (design "Home Assistant A"). Lights, switches, fans and covers
with an On/Off button, temperature, humidity and power sensors with their value, scenes and scripts to run.
The network side is ha.sh (started by run.sh); the token stays in /mnt/us/homeassistant.conf.
Files in /PALM/HomeAssistant:
  active    exists while this app is open: ha.sh then refreshes every 30 s
  states    area|entity_id|name|state|unit lines (written by ha.sh)
  status    "ok HH:MM", "setup" or "error ..."
  request   "toggle <entity>" / "on <entity>" lines, appended here
```

## apps/Intro/intro.c

`apps/Intro/intro.c`

```text
Intro: a short story about this port, shown on the Kindle (kindle-palmos).
"Same system. New body.": a floppy disk finds an organizer from 1996 with a dead battery, builds a time
machine and finds the same system on an e-reader in 2026, with before and after (sync, writing, screen
and battery, backup) and how to use it. Nine 1-bit pictures from the design canvas (video/introD),
each a full screen with Graffiti hidden. They move on by themselves; tap the right side for the next
picture, the left side for the one before. Before the pictures: the message, when message.sh made one (a message.pdf in the
Kindle's documents folder): its text and pictures on one or more pages (PALM/Intro/message/text, i<id>).
```

## apps/Knowledge/knowledge.c

`apps/Knowledge/knowledge.c`

```text
Knowledge: notes that link to each other (kindle-palmos). One text file a note in PALM/Knowledge/<title>.txt.
[[Title]] in a note links to another note. A note shows its links and the notes that link to it (backlinks);
the graph draws a note with its neighbours in one or two steps. ELSEWHERE lists where the same title is in Wiki,
Highlights, Travel and the memos (squares in the graph). The items of those apps are nodes too: a memo that names
three notes joins them, so the graph reaches from a note through a memo to the notes next to it. Design: the "Knowledge" board.
```

## apps/LightsOut/game.c

`apps/LightsOut/game.c`

Lights Out: rules and drawing.

## apps/Listen/listen.c

`apps/Listen/listen.c`

```text
Listen: one app for what you hear (design "listen", boards Ls1-Ls9). The view in the popup at the top right:
  Library   your music: Nextcloud, kept offline, favorites, up next (audio.sh's lists in PALM/Audio)
  Radio     your stations (PALM/Audio/stations) and a search on radio-browser.info (listen.sh)
  Podcasts  subscriptions by feed address, episodes, where you stopped, a player, Nextcloud sync (listen.sh, PALM/Listen)
  Speakers  the remote for MPD at home (mpdview.h and mpd.sh; its files are in PALM/Music, the folder of the old app)
Sound goes through audio.sh over Bluetooth; what plays sits in a line at the bottom, a tap on it opens the player.
The player has the sound window (PALM/Audio/eq) and the now playing pictures (visuals.h); the heart keeps what plays
in the favorites ("fav" to audio.sh, "fav: 1" in its now). The popup also has the music folders of Nextcloud
(audio.sh's folders, pick, use, rmfolder) and the pictures on the TV (PALM/Audio/visuals, read by the screen page).
Listen took over from the app Music (creator 'Kmpd'), which used the same files.
Files are Windows-1252.
PALM/Listen: request (lines for listen.sh), status, found, found.q, podcasts, episodes, podfound, playing, acct,
synced, sync ("on"/"off", written here), sleep, canresume, cansearch. Times in files are unix seconds, UTC (tz.h).
```

## apps/Lock/lock.c

`apps/Lock/lock.c`

```text
Lock: the sleep screen of PumpkinOS on Kindle. Shown when the power button puts the Kindle to sleep
(libkindle -> hard key 7 -> SysHandleEvent), left on the next press (hard key 8). E-ink keeps the picture
without power: time, date, today's weather, the next Date Book events, a quote of the day and the Nextcloud
sync status.
```

## apps/Mac/mac.c

`apps/Mac/mac.c`

```text
Mac: a Mac Plus or 512K in a window. The emulator (Mini vMac, its own program) is run by mac.sh and talks through
two pipes: it sends the rows of its screen that changed ('F', top, bottom, then 64 bytes a row, 1 = black) and takes
"m x y" (the pointer), "d" and "u" (its button). This app draws the 512 x 342 picture, turns the pen (a finger, or a
Bluetooth mouse) into those lines and turns the screen sideways while it is in front. Elsewhere the Mac waits.
```

## apps/Mahjong/game.c

`apps/Mahjong/game.c`

```text
Mahjong for PumpkinOS on Kindle (design "Mahjong C"): the real four-player game, Hong Kong rules, against three
computer players, with a coach that says what to discard, what you wait on and how many faan a win would bring.
Tiles 0-8 characters, 9-17 dots, 18-26 bamboo, 27-30 winds E S W N, 31 red, 32 green, 33 white dragon,
34-37 flowers 1-4, 38-41 seasons 1-4. Player 0 is you; play goes 0 1 2 3 (Ana, Mei, Kenji).
```

## apps/Mail/mail.c

`apps/Mail/mail.c`

```text
Mail for PumpkinOS on Kindle: one app, three views of the same messages (Inbox, People, Triage), plus Sent and Drafts.
mail.sh (started by run.sh) does the network side through PALM/Mail (see its header): IMAP and SMTP through curl.
The password goes to /mnt/us/mail.netrc and is not kept in Palm OS. Settings and sign-out are in the menu.
```

## apps/Mainhattan/game.c

`apps/Mainhattan/game.c`

```text
Mainhattan: Dope Wars in Frankfurt am Main, for PumpkinOS on Kindle.
30 days to pay back the Kredithai and get rich, trading between six districts. Two sets of goods:
Frankfurt (Ebbelwoi, Grie Soss, Handkaes, Bembel, Messe tickets, Bitcoin ...) or the classic list.
Text is Windows-1252 (Palm): umlauts are written as octal escapes.
Beyond trading (design "More games"): jobs with a deadline (deliver goods to a district by a day, for a
premium; take, haggle or turn them down), a reputation of 0 to 5 stars that grows with jobs done and shrinks
with jobs missed (a good name means fewer checks), and tips that may or may not be true.
```

## apps/Mastodon/game.c

`apps/Mastodon/game.c`

```text
Mastodon for PumpkinOS on Kindle (design "Mastodon A"): the home timeline and the mentions, a post in full,
favourite, boost, reply and new posts. mastodon.sh (started by run.sh) does the network side through
PALM/Mastodon (see its header); the token stays in /mnt/us/mastodon.conf.
Signing in: the server's address, then a QR code of its sign-in page for a phone; the code the server shows
after "Authorize" is typed in here.
```

## apps/Mastodon/qrcodegen.c

`apps/Mastodon/qrcodegen.c`

```text
QR Code generator library (C)

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:
- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```

## apps/MentalMath/mentalmath.c

`apps/MentalMath/mentalmath.c`

```text
Mental Math: ten tasks a day, no clock stress (kindle-palmos). A round is 10 tasks; the level goes up after a perfect,
fairly fast round and down after two or more wrong ones. Practice is endless and keeps no score.
Falling sums is a game beside the round: sums come down, typing an answer shoots that sum before it lands on a house.
The pure parts (tasks, answer check, level and streak rules, state text) are in mathcore.h, tested by mathtest.c.
State in /PALM/MentalMath/state (text): level, streak, last day, tasks today, a 14-day history.
A Bluetooth keyboard works too: digits, minus, Backspace, Enter, Esc for Home.
```

## apps/MentalMath/mathtest.c

`apps/MentalMath/mathtest.c`

Host test of the Mental Math logic.

## apps/Mesh/mesh.c

`apps/Mesh/mesh.c`

```text
Mesh: messages over a LoRa mesh, through your own node: Meshtastic or MeshCore. The Kindle has no LoRa radio and
meshd (tools/mesh) talks to the node over the network. This app only reads and writes /PALM/Mesh:
account and request are written; status, channels, nodes, positions and msgs are read (formats: tools/mesh/meshd.c).
Messages are read and written here, or in Chat (apps/Chat/meshsvc.h): the menu's "Messages in Chat" (the file
PALM/Mesh/inchat) leaves this app to the radio itself, its nodes, map, sensors and setup.
The Map view shows the nodes that told their position on Offgrid's map packs (../map.h, PALM/Offgrid/maps).
"active" exists while the app is open; "seen" keeps what was read in each chat.
```

## apps/Monitor/monitor.c

`apps/Monitor/monitor.c`

```text
Monitor: how busy the Kindle is (kindle-palmos). monitor.sh does the measuring; this draws PALM/Monitor/view and
says in PALM/Monitor/active which page is open ("overview 24", "overview 7", "procs"). The view has lines
"now|cpu*10|free MB|total MB|battery|charging|percent per hour", "sum|awake min|asleep min|battery at first|
at last|highest bar", "cpu|<bars>" (z asleep, - no data), "bat|<bars>" and "p|name|cpu*10|MB".
The Sensors pages ("sens now", "sens batt", "sens this") are answered with a view that starts "sen|<page>": "t|name|
tenths of a degree" and "b|volt|mV", "b|cur|mA", "b|health|%", "b|cycles|n" (a line only for what the Kindle
reports); "bat|<42 bars>", "bn|percent|charging", "bx|minutes since charge|tenths of % per day|tenths of % per
night"; "d|part|y or n|name" for each part of "This Kindle". "sens sig" answers "w|dbm|-51" (only when the Wi-Fi
level is plausible) and "w|t|seconds" (new with every turn); the places and their values are kept in PALM/Monitor/places.
```

## apps/NCSync/ncsync.c

`apps/NCSync/ncsync.c`

```text
Nextcloud: two-way sync of Nextcloud Calendar (CalDAV) with Date Book and Nextcloud Contacts (CardDAV) with
Address Book, for PumpkinOS on Kindle.

The network side runs on the Kindle as ncsync.sh (curl). The two exchange files in /PALM/Nextcloud on the
card volume (vfs/app_card on the Kindle):
  out/<calendar>__<uid>.ics  .del     events to upload / delete
  out/<book>__<uid>.vcf      .vdel    contacts to upload / delete
  in/<calendar>.xml                   CalDAV REPORT answers (repeating events expanded, times in UTC)
  in/ab_<book>.vcf                    address book exports
  orig/<k><hash>.txt                  last version of each item seen from Nextcloud, so edits made here only
                                      replace the fields Palm knows and keep everything else (photos, alarms...)
  request / done / status / account / server / defaultcal / defaultab

Mapping between Palm records and Nextcloud items is kept in NextcloudMapDB (creator 'NCsy').
```

## apps/NCSync/qrcodegen.c

`apps/NCSync/qrcodegen.c`

```text
QR Code generator library (C)

Copyright (c) Project Nayuki. (MIT License)
https://www.nayuki.io/page/qr-code-generator-library

Permission is hereby granted, free of charge, to any person obtaining a copy of
this software and associated documentation files (the "Software"), to deal in
the Software without restriction, including without limitation the rights to
use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of
the Software, and to permit persons to whom the Software is furnished to do so,
subject to the following conditions:
- The above copyright notice and this permission notice shall be included in
  all copies or substantial portions of the Software.
- The Software is provided "as is", without warranty of any kind, express or
  implied, including but not limited to the warranties of merchantability,
  fitness for a particular purpose and noninfringement. In no event shall the
  authors or copyright holders be liable for any claim, damages or other
  liability, whether in an action of contract, tort or otherwise, arising from,
  out of or in connection with the Software or the use or other dealings in the
  Software.
```

## apps/News/news.c

`apps/News/news.c`

```text
News: headlines and articles from FreshRSS, Miniflux or another Fever API server (design "RSS A").
The network side is rss.sh (started by run.sh); the password stays in /mnt/us/rss.conf.
Files in /PALM/News: request (commands, written here), done, status, feeds.json, unread.json, saved.json.
The JSON is read here with a small scanner: Fever answers are flat lists of objects.
```

## apps/Nonogram/game.c

`apps/Nonogram/game.c`

```text
Nonogram for PumpkinOS on Kindle (design "More games"): a 10 x 10 picture a day, from pack.h (a year of
pictures, each solvable by line logic alone; gen_pack.py). Fill squares, mark the empty ones; drag to do a row
at once. A line whose filled squares already match its numbers shows them gray. Solving the day's picture
keeps a streak. Progress is kept in the app's preferences.
```

## apps/NotePad/notepad.c

`apps/NotePad/notepad.c`

```text
Note Pad: draw and write with your finger (kindle-palmos). Variant A of the design canvas: one page
with the whole screen for drawing, tools below (Pen, Thick, Eraser, Clear, page back/forward, New).
Pages live in the database NotePadDB on the Kindle. Each page is also written as a picture,
PALM/Sketches/sketch-<date>.svg; when Nextcloud is set up, ncsync.sh copies those to Files.
Graffiti is hidden while Note Pad is open (strokes in the box would otherwise be read as letters).
```

## apps/Offgrid/offgrid.c

`apps/Offgrid/offgrid.c`

```text
Offgrid: what you need on the road without internet. Stage 1: compass to a point, the points you marked, a trip counter.
The position comes from your own node (Mesh app: PALM/Mesh/sensors, written by meshd while PALM/Mesh/use exists).
Files in /PALM/Offgrid: points (name|lat|lon|alt per line), target (index of the point you go to), track.csv and tracks/
(track recording, see track.h), the Library (the Wiki app's kept articles and the survival pack, see library.h),
points.gpx (export, GPX 1.1 waypoints), *.gpx (import), last (last good fix "lat lon alt unix"),
timer (safety timer: "end len state sent tries" then the alarm text), sos (the alarm that went out: "at UNIX", "to c0", text).
Messages go out through Mesh: "send c0 TEXT" appended to PALM/Mesh/request (c0: the node's first channel).
```

## apps/Phone/phone.c

`apps/Phone/phone.c`

```text
Phone (experimental, design "Phone A"): SIP calls. phone.sh (started by run.sh) runs baresip; this app writes
PALM/Phone/request and reads status, call and recent there. You hear the call over Bluetooth; you speak with a
USB-C headset or (experimental, "mic bt") with the Bluetooth headset, then with a level meter during the call.
```

## apps/Reader/reader.c

`apps/Reader/reader.c`

```text
Reader: the TXT, HTML and EPUB books on this Kindle, read where they are (kindle-palmos). books.sh finds them and
turns the open one into pieces: requests in PALM/Reader/request; it writes books, book, marks, cache/c<n>.txt and
status. Your place is kept in PALM/Reader/pos/<key>; the books and KOReader's notes are never changed.
The list comes as rows or as tiles with the books' covers (PALM/Reader/covers/<key>.kim, made by books.sh in the background).
```

## apps/Ride/ride.c

`apps/Ride/ride.c`

```text
Ride: a bike display for Velin, the phone app of velin-nav (kindle-palmos). ride.sh asks the phone and
runs velin-nav's own logic; this app draws the lines of PALM/Ride/model and writes what was tapped to
PALM/Ride/request. While PALM/Ride/active exists the helper is at work.
```

## apps/Search/search.c

`apps/Search/search.c`

```text
Search: one place to find apps, settings, memos, contacts, appointments and notes. Tap a result to open its app.
Typed on the screen itself. The results fill in source by source after a short pause, so that a big calendar never
looks like a freeze. No helper script: everything is read in place (the databases with the Dm calls, notes from /PALM/Knowledge).
Private records are skipped. Settings and apps are listed by name only.
```

## apps/Shelf/shelf.c

`apps/Shelf/shelf.c`

```text
Shelf: more apps for Palm OS on Kindle, from the kindle-palmos repository (store/ on GitHub).
The network side is shelf.sh (started by run.sh). They talk through files in /PALM/Shelf:
  request   written here: "index" (fetch the list) or "get <id>" (download an app's files)
  done      written by shelf.sh when a request is finished; status: "ok ..." or "error ..."
  index.txt the list: id|Name|Category|KB|files|sha256s|creator|description|changed|needs|news
            (files and sums: comma lists; news: "0.41: text" entries with ~ between them)
  dl/       downloaded and checked files; imported here with VFSImportDatabaseFromFile, then deleted
  installed "id sha" lines: what Shelf installed, to offer updates when the repository has a newer file
The start page is a board of tiles: highlights, the categories, and what is installed with its updates. A category
or Installed opens its list; there, apps with an update stand in a box above it. Tapping an app opens its page.
```

## apps/Sudoku/sudoku.c

`apps/Sudoku/sudoku.c`

```text
Sudoku for PumpkinOS on Kindle: a big grid and a number pad, one tap per number. Every puzzle has one solution.
Drawn with the design language in apps/kui.h (see design/LANGUAGE.md).
```

## apps/Synergy/game.c

`apps/Synergy/game.c`

```text
Synergy: an office career in meetings, mails and coffee, for PumpkinOS on Kindle.
The day planner (9:00 to 17:00) is the main screen. Meetings you attend become turn-based fights against
the meeting's host; declining costs Karma. Mails pile up in the inbox, each with three replies.
Energy at 0 sends you home early. On Fridays, enough Impact gets you promoted: Intern to VP of Synergy.
```

## apps/System/system.c

`apps/System/system.c`

```text
System: settings for Palm OS on the Kindle (design "System B"): the version and software updates, how often
to look for them, storage, battery and Wi-Fi, and Exit to Kindle.
shelf.sh does the network side (see its header): this app writes PALM/Update/request ("check", "install",
"info") and reads PALM/Update/state, PALM/Update/latest and PALM/System/info. To install, Palm OS closes with
launch "update" and run.sh unpacks the package; Home ends Palm OS when it finds PALM/Update/go.
```

## apps/T2048/game.c

`apps/T2048/game.c`

2048: rules and drawing.

## apps/Template/template.c

`apps/Template/template.c`

```text
Template: the smallest app that follows the helper pattern of Mail, Home Control and Ride (docs/NEW-APP.md).
The app draws and asks; a helper script (pumpkinos-kindle/<name>.sh, started by run.sh) talks to the network.
Files in /PALM/Template (in the VFS: vfs/app_card/PALM/Template on the Kindle):
  active    exists while this app is open: the helper then works (it sleeps when the file is gone)
  model     one line per row: id|title|value  (Windows-1252; written by the helper, replaced as a whole)
  status    "ok HH:MM", "setup" or "error ..." (written by the helper)
  request   lines "open <id>", appended by the app, taken and cleared by the helper
Copy this folder, rename Template (folder, PROGRAM, APPNAME, BASE, the strings), pick a new APPID (4 letters).
```

## apps/Today/today.c

`apps/Today/today.c`

```text
Today: the day on one page. Weather for three days (weather.sh, Open-Meteo), the quote of the day, the
next Date Book events and the open To Do items. Tap the events or the To Dos to open their app.
Shares its parts with the lock screen: ../wxquote.h (weather, quote) and ../agenda.h (events, To Dos).
```

## apps/Travel/travel.c

`apps/Travel/travel.c`

```text
Travel: a country on one page, offline (kindle-palmos). Tap the name at the top right for another one.
"Yours" are three lines you type, kept per country in PALM/Travel/<name>; the last country in PALM/Travel/country.
```

## apps/Type/type.c

`apps/Type/type.c`

```text
Type: a typing tutor for a Bluetooth keyboard (kindle-palmos). Keys come in as keyDownEvents. A lesson is about six short
lines: a wrong key does not advance (it is counted, and the expected character is shown inverted); the typed line is
echoed below the text; per key only a few pixels are redrawn. After the lesson: words a minute, accuracy, the keys missed most.
The pure parts (speed, accuracy, weak keys, state text, word wrap) are in typecore.h, tested by typetest.c.
State in /PALM/Type/state (text): best speed per lesson, weak-key counts, "keyed 1" once a key was ever received.
```

## apps/Type/typetest.c

`apps/Type/typetest.c`

Host test of the Type logic.

## apps/Unicode/unicode.c

`apps/Unicode/unicode.c`

```text
Unicode for PumpkinOS on Kindle: a language plug-in. An app that asks for it (LanguageInit(5), then LanguageSelect)
has its text read as UTF-8. Characters up to U+00FF are drawn with the app's own font, the rest from the page
fonts in this file: one font per block of 256 characters (resource 0x3000 + high byte of the character), made from
Unscii (Cyrillic, Greek, ...) or, for Chinese, Japanese and Korean, from GNU Unifont. See docs/SCRIPTS.md.
```

## apps/Videotext/videotext.c

`apps/Videotext/videotext.c`

```text
Videotext: teletext on e-ink, 40 x 24 block characters. Pages from ORF, ARD, HR, NOS, SVT, SRF, CT and RTVE (live), from other
German stations (a community scraper, a few times a day), from news feeds (BBC, ABC, RNZ, Japan Times), and pages of your own made from the weather and departures the Kindle already has.
The helper videotext.sh writes each page to PALM/Videotext/page; tap a page number, or type three digits.
```

## apps/Weather/weather.c

`apps/Weather/weather.c`

```text
Weather: the weather for your town, on two views. "Week" is the page Today shows too (../weather.h): warnings, now,
what to wear, sun, moon, air, pollen and seven days. "48 h" draws the next two days hour by hour. weather.sh fetches
both (Open-Meteo); the app only reads PALM/Weather and writes the town.
```

## apps/Web/web.c

`apps/Web/web.c`

```text
Web: a small browser for reading. Type an address or words to search, and the page comes as its article: headings,
text, lists, quotes and links, black on white, turned page by page. No JavaScript, pictures or cookies. The helper
web.sh fetches and cuts down the page (PALM/Web/page); apps/khtml.h draws it. Kept pages are in PALM/Web/bookmarks.
```

## apps/Wiki/wiki.c

`apps/Wiki/wiki.c`

```text
Wiki: Wikipedia and the Wikivoyage travel guide (kindle-palmos). Search, read as pages, and everything read is
kept for later without a network. wiki.sh does the fetching: requests in PALM/Wiki/request; it writes found,
art/<n>.txt, list, latest and status. PALM/Wiki/open ("site<TAB>title") is what another app wants shown
(Travel), or "art<TAB>n": the kept article n (Offgrid's Library). With encryption on, only the last few opened are in
RAM (the rest is encrypted on the drive): a kept one that is not there is asked for with "load<TAB>n" (PALM/Wiki/ondemand
tells wiki.sh that this app asks so). Text: the Wikipedia and Wikivoyage authors, CC BY-SA 4.0.
```
