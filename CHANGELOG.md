# Changelog

## Next

- The dock's apps key reaches every app: All apps opens the categories to the left, and left of those their apps.
- Listen: a new tab, At home, for the radios and speakers of your smart home (SmartRadio server or Home Assistant):
  on and off, volume, mode and station keys (docs/SMARTHOME.md).
- AirPlay: Listen can play on a speaker on your network that asks for no password (Sound > Play on).
  The quick settings show where the sound plays; the sliders there open the speakers and search at once.

- Fixes from a build for the Kindle 10th generation, thank you:
  - App Shelf no longer ends Palm OS when many updates are waiting.
  - To Do List no longer crashes on New with a task selected in the middle of the list.
  - The lower part of the last key row no longer opens an app, and the cursor goes where you tap.
  - Edit Categories: New, Rename and Delete work.
  - Entries and typed text are no longer lost after a crash.
  - The dock no longer stops reacting after a dialog. Blank memos, made-up hours in Date Book and the slow Bluetooth icon on Home are fixed.

- **A bad update takes itself back.** When a new version does not start, the version before returns by itself. It protects the updates after the one that brings it.

## 1.8.1: fix, the System app in 1.8 and staying sharp after turning

- **The System app of 1.8 now arrives with the update.** The 1.8 package still installed the System app of 1.7.1, so Wi-Fi, Bluetooth and Settings on the quick settings card did not open their pages.
- **Upright stays sharp after turning back.** With Resolution on More space, a Palm OS start while the screen was on its side picked Larger, and it stayed coarse after turning upright until the next start. The grid no longer depends on how the screen is turned at start.

## 1.8: quick settings in the corner, and Tailscale (minor, a new app)

- **Quick settings in the corner.** On the roomy resolutions the dock's settings key opens a card above itself, drawn over the app like the apps list: no app is started. Wi-Fi and Bluetooth have their settings button; a tap beside the card closes it. On the left for a left-handed dock.
- **Tailscale, optional.** The new app **Tailscale** downloads the client, switches it on, signs in with a QR code and can start it with Palm OS. See [docs/TAILSCALE.md](docs/TAILSCALE.md). Unofficial, not affiliated with Tailscale Inc.

## 1.7.1: fix, a new entry could replace the newest one

- **A new entry no longer replaces the newest one** after Palm OS ended without closing its databases.
- **Date Book:** a day deleted from a repeating event stays deleted.
- **Fewer crashes:** leaving an app with a second window open, and errors an app catches itself. These four were found and fixed by someone porting to the Kindle 10th generation.
- **More headsets and speakers can tell their battery**: a Marshall MAJOR V now does (tried). Two more published ways are understood, Google Fast Pair and the `AT+XEVENT` report; neither is tried with a real device that uses it.
- **Volume changed on the headphones shows on the screen**, and Palm OS keeps the new level. Headphones that take the Kindle's volume report it; others send volume keys. Tried with a Marshall MAJOR V.
- **The one-row dock is sharp on every screen**: it is drawn for the size at hand instead of coming from pictures made for a few sizes. On a Paperwhite turned on its side it was stretched.
- **App Shelf on small screens** no longer draws its tiles over one another.
- **App Shelf search** is typed right into the field, the list following each letter; no dialog. A Bluetooth keyboard can just start typing, and X empties the field.
- **App Shelf updates show their date and size**, in the list of updates and on an app's page.

## 1.7: chess, a one-row dock, page turners, and seven new apps in App Shelf

- **The one-row dock is now the default** (not where the full screen dock or the left hand was chosen). Dock buttons > Width brings back the two rows.
- **New in App Shelf:** Videotext, Web, Weather, Chat, Backspin, Desk and Mac. Apps you have are updated there once this system is on.
- **Page turners:** pair a Bluetooth mouse or a Switch controller under System > Bluetooth; the controller’s buttons act as the page keys in every app that pages. In Reader, a keyboard's space and left/right arrows turn pages too. Low Energy mice work too and can be used beside a keyboard; a Low Energy mouse also stays connected while the Mesh app is (tested against a fake chip only). Not yet tried with real mice or controllers.
- **App Shelf** opens on a board of tiles: highlights, the categories, and what is installed with its updates. A category tile opens its list, Back returns.
- **Games:** Chess for two, on their own phones: castling, en passant, promotion, check, mate and stalemate (repetition is not counted; no computer opponent), legal moves marked, the board on the Kindle. The list of games on the Kindle is paged when it does not fit, and the player labels on the phones are flatter.
- **Transit:** live vehicles keep moving between answers. One answer is enough to work out where each will be for the next minute and a half, so the server is asked once a minute instead of every 15 seconds (every 75 s on the line plan).
- **SSH sign-in and port** (System > Privacy and security): key only, password, or none, chosen here instead of in KOReader. With "No password" anyone on your Wi-Fi can get in.
- **Turning encryption off works again.** A folder of the Bluetooth bridge and the keyboard layout setting had names that differ only in capital letters, which the drive cannot hold. Without encryption this also kept the Bluetooth pages from working once a layout was chosen.
- **Mac** opens in full screen, which is much quicker than the window. Back leads to the window; Full screen there returns. A start screen shows while it gets going.
- **Dock in one row, screen on its side:** drawn sharp and true to shape; it was the low-resolution picture stretched.
- **Mac:** a Bluetooth keyboard types on the Mac, in the window and in full screen.
- **Dock in one row** (Dock buttons > Width: One row): Home, Menu, Find, two wide page keys, the four apps behind one key, Settings and the keyboard. About a third lower, so apps get more room. The left-hand option does not apply to it.
- **Mental Math:** the next task appears at once, no tap to go on. New: Falling sums, where you shoot each sum with its answer before it lands on a house.
- System: Settings regrouped into Display, Home and lock screen, Typing and sound, Battery and sleep, Privacy and security, Connections, Storage and offline, and About. A few rows are also shortcuts from a second group.
- **Mesh:** the page no longer repaints every second on a busy network; it repaints when something you can see changes (signal and battery at most every half minute).
- **Mac:** a new app (get it in App Shelf) runs a Mac Plus or 512K (Mini vMac) inside Palm OS, sideways, with a finger or a Bluetooth mouse; over its picture the mouse moves the Mac’s own arrow. It waits while you are in another app. Needs your own ROM and a disk in `pumpkin/mac/`.
- **Mac, full screen:** a button (and a menu item) shows the running Mac across the whole screen, faster than in the window. Palm OS waits underneath; Back, a right click or the power button return to it.
- **Turning the screen:** the dock and the title could stay blank after a turn; they are drawn again.
- **Desk:** up to four Macs. Each has its own SSH key and name; with two or more, Desk starts with a list (name, server or terminal, how it is, what waits). Simulator only so far.
- **Resolution:** the setting "Pixel style" in System > Settings > Look is now called "Resolution", with the choices **More space** (was Sharp) and **Larger** (was Retro).
- Today: a desk sign. "Desk sign" shows FREE or BUSY in large letters from today's appointments (repeating ones too), until when, and the next one. Titles stay hidden unless asked for, "Busy now" sets it by hand, and the idle lock pauses while the sign is shown.
- **Party jukebox:** **Party…** in Listen’s library shows a code. Guests on the same Wi-Fi scan it, search your music and add songs, which play on the Kindle after what is waiting. They see titles and artists only, up to three of their songs wait at a time, and **End party** closes it.
- **Transit:** the Map button opens two tabs, Lines (first) and Map, with one Live switch in the same place on both.
- **Backspin on the phones:** the song starts by itself after the first tap anywhere (switching it off is remembered); a speaker button and the record itself play it.
- **Mouse as a pointer:** a Bluetooth mouse moves a crosshair. The left button taps (and drags), the right button opens the menu, the wheel pages; the pointer goes away after three seconds. While a book is open in Reader it turns pages instead (the book list has the pointer). Simulator only so far.
- **Icons:** the apps of this repository and of the store now have their icon in all of Home's styles (Line, Tile, Two-tone). Atlas Quiz, Cards, Elements, Mental Math, Type and Accounts get their own picture instead of the mail envelope.
- **Battery of more devices:** speakers and headphones that tell it over the hands-free link show it under **My devices** (one that stays silent right after connecting is asked twice more); a Low Energy mouse with the battery service shows it too; AirPods show theirs there too.
- **Bluetooth search shows names while it searches** instead of only afterwards.
- **NoBoredGames:** the Games app has its new name, a pixel logo and icon, a face that is bored while the table is empty and wakes up when somebody joins, and a picture for every game.
- **Backspin** (new, in App Shelf): a music timeline game played with live radio. Pick the music and the players, then start; one tap places your card.
- **Earbud battery** of Redmi and Xiaomi buds shows under **My devices** on the Bluetooth page: left, right and case.
- **Listen starts sooner.** A Nextcloud song plays first and its title and artist follow. A folder you have opened before shows at once from an index on the Kindle, which is checked against Nextcloud behind it; large folders also load faster the first time.
- **Volume follows at once** with our own Bluetooth program: it takes a new volume as soon as a screen asks for it.
- **Stutter on a speaker:** the link is kept awake while sound plays, and `kbt.log` notes when sound is sent too slowly.
- **Wi-Fi that dies comes back.** When the connection is lost while the radio is on, Palm OS switches the radio off and on again (after a minute and a half, then less and less often, never while locked) and keeps the log lines from then in `wifi-lost.log`. The Wi-Fi page has a **Restart Wi-Fi** button for doing it at once.
- **Add a device shows the search.** The page now updates while searching, with a progress bar, the seconds and how many other devices are nearby. Before, what was found could stay hidden behind "Nothing new found".
- **Xiaomi and Redmi buds (experimental):** kbt reads the battery of both buds and the case. Tried on REDMI Buds 8 Lite; the value for the case is not checked yet.
- **Bluetooth page:** each device says what is going on: Connecting, Disconnecting, Not reachable, Refused (pair again), Could not connect.
- **About this device:** the heading "This Kindle" is now "This device".
- **Bluetooth:** AirPods are no longer filed as a keyboard when paired without a fresh search.
- **Transit maps:** trains and trams are drawn as carriages with the nose in the direction of travel, turned with their number to run along the line; on the Lines plan a tap says where one is going.
- **Reader: your own catalogues.** Free books can browse, search and download from Calibre, Calibre-Web or any OPDS server, with a user name and password.
- **Reader tiles:** 3 or 4 across upright, 5 when the screen is turned.
- **Mesh shows its messages again.** Chat still lists them too; the Mesh menu's "Messages in Chat on/off" leaves them to Chat alone.
- **One drop-down everywhere:** the list at the top right now looks and works like the Calculator's in App Shelf, Listen, Offgrid, Mail, Travel, Transit, Dictionary and System's value lists.
- Backspin at the table: a song that has to be recorded first starts after about six seconds, while the rest is still being recorded.
- Chat: bitchat conversations say whether they go over Bluetooth or the internet.
- Button frames no longer appear a second time at half size in the middle of the screen (seen on the Kindle in Videotext and Web).
- **Backspin with live radio:** no Spotify and no phone. The Kindle waits for a station to start a new song, plays it over your Bluetooth speaker without showing what it is, and records the next one while you guess. It is also a game in Games: phones join with the code, play the songs themselves and place them on their own timelines.
- **Games: hearts show at once.** The count on "What shall we play?" now updates on every phone at the table.
- **Fixed: News no longer deletes feeds.** Adding or removing one rewrote `feeds.txt` from the first 24 addresses; now only that line changes.
- **Long lists turn pages** in Family (lists and a person's day) and Expense, instead of running under the bar. Home Control wraps scenes and scripts onto more rows.
- **Limits say so:** Monitor's 7 places, Offgrid's 24 points (and Mark here without a position).
- **News and App Shelf no longer freeze while they wait:** the dock and Home work.
- **A helper that does not answer is named as that,** with what to do (Reboot OS), not as a system update; News says why a refresh failed.
- Maps (Transit, Mesh, Offgrid): arrow buttons at the map's bottom left move it (+ and - stay at the bottom right), as does a drag; a tap on an empty spot no longer moves it. Transit's live map can now be moved at all, and its middle button goes back.
- **The Unicode plug-in takes less memory.** It loads a block of characters only when one of them is first shown, not all of them when an app starts.
- **Transit shows station names in other scripts** (Japanese, Chinese, Korean, Cyrillic, Greek) with the Unicode plug-in from App Shelf; without it nothing changes. Home and the lock screen keep showing the next train in Latin letters.
- **Travel: large phrases to show for Japan, Russia and South Korea** too, in their own script, as for China. Russia is new in the list of countries.
- **Home shows every app again.** It stopped at 64, so with more installed some were missing from the list.
- **Weather** (new app): the week with warnings, what to wear, sun, moon, air and pollen (the page Today shows too), and the next 48 hours as a curve of temperature and chance of rain with the pressure trend. **Town** changes the place.
- **Transit: Lines has Live.** The suburban and underground trains and trams on the plan where they are now, asked again every 30 seconds while you look (about 300 KB each time in a big city).
- **Maps: getting a map works again on the Kindle.** Since the map step was added, the request carried a wrong value for one edge of the area, and the server refused it; the app called that "busy".
- **Transit: Lines.** On the map, **Lines** draws the suburban, underground and tram network around the place, made from the timetable data; stations where you are and their neighbours are named, **-** shows all of it. It is fetched once per place (about 600 KB) and kept (about 10 KB); **Reload** fetches it again. It is a geographic plan with a spread centre, not a designed network map, and a line can be missing around holidays or building work.
- **Transit: the live map shows suburban trains as such** where the data calls them "metro" (seen in Germany), not as underground.
- **Today: a weather page.** Tap the weather: warnings (Germany, from the German Weather Service), feels-like and wind, what to wear, sunrise, sunset and day length, moon phase, air quality, pollen, seven days with rain chance, and when it was fetched.
- **Chat: Bluetooth chats are in the chat list** and are kept; reactions (bitchat's six) show under a message, and a tap on a message sends one (not yet tried with a phone).
- **Emoji show wherever the Unicode plug-in is on**, sent by others as real emoji; emoji typed in Chat leave as real ones.
- **Chat: pictures from bitchat** over Bluetooth are received and shown in 16 grays on a tap (not yet tried with a real phone).
- **Widgets: the lock screen clock is under Clock and date > Style**; the separate Lock clock button is gone. The lowest rows of that page respond again.
- **Chat** (new): XMPP, Matrix and [bitchat](https://bitchat.free/) location channels in one list. A channel is a place (`#u33d`): no account, public, over the internet. bitchat's Bluetooth mesh and private messages are not included. Tested against stand-in servers; not yet on a device ([docs/CHAT.md](docs/CHAT.md)).
- **One inbox.** Chat also holds the messages of your radio mesh, with quick lines and emoji; Mesh keeps the nodes, map, sensors and setup, and its "Write" opens Chat. Chat has to be installed for messaging.
- **Chat: Around you starts with Bluetooth.** The names and public messages of bitchat users in range, without a place or internet, **Write** to all of them, or tap a name for a private, end-to-end encrypted chat (on Kindles running our Bluetooth program). The internet rooms of a saved place follow under their own heading.
- **Dict: All text.** A word is looked for inside every entry, so a dictionary also works backwards (the translation finds the headword), and examples and synonyms are found.
- **Reboot OS** under System > About this device (tap twice). No passphrase is asked; a downloaded update is installed on the way.
- **Transit: Add is back under Places.** It disappeared once ten places were saved. Now up to 40 places, and the list turns pages (buttons or the dock arrows).
- **One map control everywhere.** Mesh and Offgrid have Transit's zoom buttons at the bottom right of the map; Mesh also gets Get map where no map is stored yet.
- **More countries in Videotext.** SRF (Switzerland), CT (Czechia) and RTVE (Spain) live; ABC (Australia), RNZ (New Zealand) and the Japan Times as pages made from news feeds. Accented headlines on feed pages are no longer garbled.
- **Less data for maps.** A new map first fetches only about what is on the screen (2 km: streets, rail, rivers, place names; a few hundred KB), then everything in 4 km (before: 4 km, then 8 km).
- **Transit board.** Up to 100 departures with paging, the last ten minutes in gray, long-distance trains by their name (ICE 314), and a tap on a departure opens the map where it is now and follows it.
- **Videotext loads ahead for offline use.** Opening a page of ORF, ARD, HR, NOS or SVT now loads the rest of that station in the background, so it can be read without a connection.
- **Small fixes and hardening.** Updates and the store are fetched from the repository under its new name (pocket-pumpkin). System asks before the SSH server is switched on, and closes its port again when it is switched off. Own apps: a text pattern that would run for minutes is refused. News keeps long feed addresses, and Today, Dict and News are sturdier with unusual data. Games: removing a player in the middle of a party game starts the open round again. "Apps on the drive" knows the new apps.
- Fixed: a badly formed message could crash the HTML reader in Mail.
- New app Web: a small reading browser, pages cut down to their article, with search, Back and kept pages; no JavaScript.
- Fixed: Palm OS could be killed by the Kindle after some hours. The keyboard check reopened every input device every two seconds.
- New app Videotext: teletext on e-ink, with ORF, ARD, HR, NOS and SVT live, WDR, NDR, SWR and SR from a community scraper, a country filter, BBC pages made from its news feeds, and own pages for weather and departures. Buttons under a page jump to the pages it names. Pages seen are kept for reading offline.
- Mail shows HTML messages with the shared reader for e-ink: headings, bold, lists, quotes and underlined links (tap one to see its address), page by page; no pictures, colours or hidden text.
- News and Mail skip what a page hides (preview text, the copy for phones).
- **Departures is now called Transit.** Only the name changes; your places and settings stay.
- **Accounts by category.** The list and Add account are grouped into AI, Cloud and Communication; Mastodon and Bluesky are picked there directly (the extra Social media screen is gone).
- **Transit fixes.** Get map works (it opened a favourite instead) and so does zooming out; + and - sit at the bottom right of the live map, one above the other. The vehicle card stays with its vehicle across refreshes, long vehicle lists are no longer cut off, places you remove from Visited stay removed, and a full list drops old "Last position" rows first.
- **Fixes.** Audiobook search finds authors. Cards makes its starter decks also when you already have words in Dict. Storage is sturdier with long file names and offers Remove only for real dictionaries. A full disk no longer empties the files of Cards, the learning apps or Visited. Audiobook chapters without a number (Preface, Epilogue) stay where they belong.
- **Safer downloads.** Podcasts, radio, feeds and Wallabag accept web addresses and sign-in tokens only in the expected form.
- **System: Storage.** Settings > About this device > Storage shows what takes the room: each app's data, every map pack and dictionary on its own, and the music kept offline, biggest first, with the free space on top. Maps and dictionaries (they are fetched from the net) have a Remove button (asks twice) and are fetched again when needed; your own data is listed, not deleted here.
- **Listen: audiobooks from LibriVox.** Podcasts > Add podcast > Find audiobooks: search by title or author, subscribe, and the chapters are the episodes (in reading order; your place is kept). Free public domain recordings through LibriVox's own API, no account. Streamed from archive.org, not kept offline yet. A feed without dates is now listed by its chapter numbers.
- **Cards: a "My words" deck from Dict.** The words you keep in Dict become cards with their translations from the dictionary in use (new words are added at the end, the progress stays). `apps/dictlook.h` is a small reader of Dict packs for other apps.
- **Transit: Visited places.** Besides the favourites (Places), a second list of every place you have been to or looked at (Places > Visited, up to 300): searches you tap, Offgrid's marked points and last position, your Mesh node, an `import.txt` (`lat,lon,name`), and lines other apps append to `visited.in`. The big map shows them as small dots; the new small map on the main screen shows the favourites only.
- **Maps in System, and fetched when needed.** Settings > Storage and offline > **Maps** lists the map packs on the Kindle and the ones to get, with Get and Remove (tap twice), and **Around me** makes a pack of the map around your last position. Every app's map uses the same packs. A pack is built on the Kindle from OpenStreetMap data (Overpass API, about 8 km around the place, a few MB), so a place without a map no longer shows an empty sheet: **Transit's live view has a Get map button** that asks for it, shows the progress and draws the map when it is there. Map data © OpenStreetMap contributors, ODbL (shown on the Maps page). New helper verb `area LAT LON [KM]` in maps.sh.
- **Transit, the live view**: refreshes every 15 s (while you look at it), and a tap on a vehicle opens its card: line and kind, the average speed of the stretch ("about 32 km/h": from the stretch's length and time, not a GPS speed), how many minutes late or early, the next stop with its time and where it came from.
- **Three more table games** (Games app and the phone page, English and German): **Most likely to** (everyone secretly points at a player, the Kindle shows who got the most; 39 prompts), **Would you rather** (pick a side and guess how many pick the first; closest guess scores; 40 pairs) and **Imposter** (one player has a word that is only almost the same, everybody says one word, then the table votes; 30 word pairs; 3 to 4 players). The first player moves a round on from the phone; the Kindle shows the question, how many answered, the result and the scores. They are in the lobby with their own hearts and Start buttons. Tried on a Mac server and in the simulator only.
- **Five learning apps**, all offline and black and white, tried in the simulator only: **Cards** (flashcards with five Leitner boxes; decks are text files "front|back" in PALM/Cards, four starter decks), **Atlas Quiz** (capitals, currency, dial codes, driving side, plugs, from the Travel table), **Mental Math** (a daily ten that finds its level, with a streak), **Elements** (the periodic table, a list and a quiz) and **Type** (a typing tutor for the Bluetooth keyboard). They still have the template icon.

- **khtml.h, a lean HTML reader for the apps**: headings, paragraphs, lists (nested, numbered), quotes with a bar, rules, bold, tables as lines, "[image: alt]", entities, tappable underlined links; no CSS or scripts, black on white with roomy lines, text only changes by the page. News reads its articles with it (a tapped link shows its address); Mail, Read later and Wiki can follow. Tried in the simulator only.
- **Tilewords: a word the list does not know is put to the table.** Instead of being turned down, the other players see "WORD is not in the word list. Let it pass?" and answer yes or no (most of them decide; a tie says no); the player can take it back. Needs a word list (a Dict pack, or words.txt); without one every word passes, as before. Tried with the table server on the Mac, not on phones.
- **Games: the Kindle runs the lobby.** The Games app shows the join code on the left (on top on an upright screen), who is at the table, and the games with the most phone votes first, each with Start; Start asks for the language on the Kindle (Tilewords, Tell me more), and an End game / Back to the games button brings the lobby back. The phones only join, vote and play, with no language buttons. Under it: the table server takes `game NAME LANG` from games.sh on 127.0.0.1 only. Tried in the simulator only.
- **Games: remove a player** from the phone (a × next to each name, asks once more); also yourself or a name on a shared phone you want to move to its own. The seats close up, the game goes on with who is left, or ends with fewer than two.
- **Mesh nodes**: a star keeps a node at the top of the list, Hide takes it out of the list, and the node's page (the dots) lets you give it a name of your own. Tried in the simulator only.
- **Tell me more**, a third table game: a card with a question that starts a conversation. Four decks (Funny, Family, Friends, Save the world) of 50 questions each, in English and in German, 400 in all. The Kindle shows the card and whose turn it is; the one who is up has Next person and Swap card on the phone. Needs the new Games app and `pumpkin-games`.

- **Menu rows you can hit.** The rows of the pull-down menus (Date Book and every other classic app) were as tall as the letters. They are now about 7 mm, and about 9 mm with System > Accessibility > Touch size = Large. The text sits in the middle of the row; a menu that would not fit shrinks its rows to fit. Needs the new `libpumpkin.so` (restart Palm OS).

- **Games on the phone in black and white.** The game pages use the Palm look: ink on paper, grays and hatching, dotted rules, and one accent (the pumpkin colour) for what is yours to do (your turn, the letter you are placing, errors). Players are told apart by shape (filled, outline, hatched) instead of colour. Also fixed: the Tilewords page itself was styled like the board.

- **Departures: Live from the Map.** The Map view has a **Live** button in the middle of the bottom row: it opens the live map for the place you are at (else the last place looked at, else the first with a position), and Back returns to the Map.

- **Games: who has joined.** The table screen on the Kindle lists the players at the table (names as far as they fit, then "+N") and says that the first one to join picks the game on the phone.
- **Tilewords on a phone: dragging letters back.** The page no longer redraws while a letter is in the hand (the squares under the finger were replaced and the drag was lost) and a touch the phone cancels leaves the letter where it was. The coloured top edge of the cards is gone.

- Start from the library: `PocketPumpkin.sh` in the `documents` folder shows up as a book and starts Palm OS (same as Start in KUAL, with the question about the Kindle UI); tried on a WinterBreak Kindle. The scriptlets carry `# DontUseFBInk` and start kual.sh detached: without that the library pipes their output into FBInk and ends them with the Kindle UI, so Palm OS never started.

- **Buttons show when they are pressed.** An outline ring (the one the keyboard focus uses) appears round the button while the pen is down and goes when it lifts; a fill would leave a ghost on e-ink. In every app that uses kui.h (not Home, which has its own icons).
- **Bluetooth: Add device is a screen of its own.** With our own Bluetooth program, **Add device** opens "Add a device": only new devices, with Pair, a hint for pairing mode (AirPods: open the case, hold the button until the light blinks white) and Search again; the Bluetooth page lists just your devices. **Listen** links straight to System > Bluetooth (the line under "Sound to" and in the Sound window), and Done there goes back to Listen.
- **Music: Play all starts sooner.** For a Nextcloud folder it used to list every folder inside first (one request each, up to 200) and only then played; now the first folder with songs starts playing at once and the rest is collected while it plays.
- **Mesh: page buttons in the corner of your hand.** They sit on a row of their own above the buttons, at the right, or at the left when Left-handed dock is on (System > Accessibility), like the other apps.
- **Departures: live map.** On a live board, **Live map** shows the vehicles moving around that place right now (Transitous, real-time where the operator sends it), each as its line in a box: black when its position is live, framed when it is the timetable. It sits on your offline map pack when one covers the place, else on a plain sheet; **-** and **+** zoom, and it refreshes every 30 seconds while it is open. New in departures.sh and departures.lua (`live`).
- **Search: the first result is chosen.** It has a frame, the keyboard stays in the field, the arrow keys move the choice and Return opens it (waiting for the search to finish if it is still under way).
- **The keyboard starts closed.** "Keyboard closed at start" (System > Accessibility) is now on unless you turn it off: Palm OS no longer paints the open keyboard first and closes it a moment later. The file is `PALM/kbopen` now (present = keyboard open at the start); a Kindle that had the old `kbclosed` file needs nothing.
- **Calculator has six views.** The view name at the top right is a drop-down: **Tape** (as before), **Scientific** (an expression line: brackets, sin cos tan and their inverses on 2nd, ln, log, e^x, square root, x^y, 1/x, n!, pi, e, EXP; degrees or radians), **VAT and tip** (net to gross and back at 7 %, 19 % or your own rate, tip, split by people), **Units** (length, weight, temperature, speed with min/km, pressure with hPa and inHg), **Date and time** (days between two dates, add or subtract days, sum of h:mm) and **Programmer** (Dec, Hex, Bin, Oct, AND OR XOR NOT, shifts). The arithmetic is plain C without libm (`apps/Calc/calcmath.h`) and is tested against the C library on the Mac: `tools/calc_test.sh`. The view and its settings are remembered.
- **Departures: tap a departure to see all its stops.** The route view lists every stop of that trip with time, platform, delay (+N) and cancelled stops (X); the stop you board at is framed, stops already passed are lighter. Needs a live board (the offline copy has no trip ids); data from Transitous `/v5/trip`.
- **The dock on a screen on its side keeps its shape.** With System > Dock > Width: Full screen and the screen turned, the dock is no longer stretched over the long side (round buttons became ovals): its pictures keep their size and are spread - Home, Menu and Find at the left edge, Settings and the input key at the right edge, the page keys in the middle, the five round buttons in five equal parts. Taps follow the same layout (`landdock.patch`).
- **The passphrase screen says Pocket Pumpkin** (its header and title) instead of "Palm OS".

- **Reader writes your place back to KOReader** (EPUB with a KOReader notes file): when you leave a book, `last_xpointer` (the start of your chapter) and `percent_finished` in `<book>.sdr/metadata.epub.lua` are set to where you read to, if your place is newer; nothing else in the file changes, the first version is kept in `PALM/Reader/kobak/`. Highlights are not written back (KOReader places them with its own page layout). Tried on a copy of a real notes file with Lua 5.1 on a Kindle.
- Backspin's live radio: pick Any, a decade from the 70s to the 10s, Rock, Pop, Hip-Hop, Schlager or German, English, French or Spanish stations. Stations without advertising are asked first where there are some, and a button skips a song. On phones the clip can be saved once the song is revealed; recordings are thrown away again after a while. At the table the genre is chosen on the Kindle.
- Backspin: change the edition or genre in the middle of a game; everybody keeps their cards. Two songs are kept ready, so the next one comes at once.
- Backspin at the table: all phones with sound on start the song together.
- Backspin at the table: new screens during a round and at the end, on the phones and the Kindle, with everybody's cards, the night's songs and Play again. Each phone keeps the clips it has heard, to save them.

## 1.6: free books in Reader

- **The start question is back.** KUAL > Pocket Pumpkin > Start Pocket Pumpkin (and the scriptlet) asks again on the start screen, with START (QUIT KINDLE UI) chosen first; it ran without asking in 1.5. The two other KUAL entries start without a question: "quit the Kindle UI" and "keep the Kindle UI paused".
- **Free books from Project Gutenberg.** Reader > Free books: Search by title or author (or look at the most read), tap a book, and its EPUB comes to `/mnt/us/books`, where Reader lists it. Over Wi-Fi, with the certificate check; about 70,000 public-domain books in many languages. `books.sh` does the work (`find`, `get`), tested with a fake server (`tools/books_get_test.sh`); not yet tried on a Kindle.

## 1.5.1: the message comes first

- **The message plays first.** A `message.pdf` in the Kindle's documents folder is now the first thing the intro shows (its pages, a tap turns them), then the intro pictures; before, it came at the end.

## 1.5: Pocket Pumpkin quits the Kindle UI when it starts

- **Bedtime mode.** A charger plugged in between 20:00 and 4:00 while the Kindle is awake asks "Bedtime mode?": Wi-Fi off until the morning (until the alarm if one is set, else 7:00), the front light off, the night stand clock, and the Kindle locks. The cable out, or the morning, gives it all back. Off: System > Settings > Bedtime question when charging. Tried on a computer with fake folders, not yet on a Kindle.
- **The mount question only for a computer.** The "Mount the Kindle drive?" question comes when a computer is on the cable (the USB controller is configured, or the port says data), after waiting up to six seconds; a plain charger no longer asks. A Kindle that reports neither is asked as before.
- **A message in the intro.** A `message.pdf` in the Kindle's documents folder is shown after the intro pictures (text and pictures, tap to turn the page); `message.sh` makes it at every start.
- **Reset OS brings the base apps back.** The package keeps a copy of its base apps in `base/` and the Reset puts them in `app_install` again; before, Palm OS did not start after a Reset because its apps were gone.
- **Rounded page keys, a sharp reading bar.** The two tall page keys in the dock are pills now, and the reading bar of Reader is drawn at the panel's own pixels like the keyboard bar (Paperwhite 2024).
- **Start quits the Kindle UI.** KUAL > Pocket Pumpkin > Start Pocket Pumpkin now stops the Kindle UI while Palm OS runs, so it can no longer glitch through, and its memory is free. The old way (the UI only paused) is the second entry, "keep the Kindle UI paused". The start question on the boot screen has START (QUIT KINDLE UI) chosen first; `pumpkin/start` with `pause` brings the old default back. The Kindle UI comes back when you leave Palm OS (about half a minute).
- **Shelf is called App Shelf** on Home and in the messages that point to it (the app's title already said so). Under the hood it keeps the database name Shelf, so nothing is installed twice.
- **Sharp keyboard** (System > Accessibility > Sharp keyboard, off by default, tried on the Paperwhite 2024). The keys are drawn at the panel's own resolution instead of a 320 column strip stretched across the screen: round corners stay round, letters keep their width, the keys are nearly square. Touch, key press and the variants are those of the strip.
- **World map in Clock** is the upper third of the World time page (no page of its own), cities numbered like on the map.
- **Search has its icon in all four styles** (Classic had it; Line, Tile and Two-tone are new).
- **Left-handed dock.** System > Settings > Dock buttons > Hand: Left mirrors the icon row (Keys and Settings left, Find, Menu and Home right); taps, the open-app marks and the sharp dock follow.
- **Reader opens PDF files.** PDFs in the Kindle's folders show up in Reader's list next to the EPUBs. The text is read out of the file (`pdftext.lua`, no library: it follows the page order, inflates the pages, turns fonts into Unicode, joins the lines of a paragraph and words broken at a line end). The pictures of the pages come along (JPEG, and gray or RGB bitmaps; made small and dithered like an EPUB's); a heading starts a new paragraph. No layout, no columns; scanned PDFs have no text ("no text in this PDF") and protected ones are refused. Tested with PDFs from Chrome, CUPS and Ghostscript and with object streams (`tools/pdftext_test.sh`).
- **The dock marks with an outline, not a fill.** A pressed or open icon cell has a ring round it and a round button a thicker ring, like a pressed key of the keyboard; the picture inside keeps its colours. (dockgen/gen.py `activate`; the state probes sit on the rings.)
- **Tall page keys at the full width.** In the gap of the split icon row Page up stands above Page down, 18.7 mm wide and each about 6.4 mm tall (the old pill: 9.5 × 3.9 mm); the keys reach up into the icon row. The compact dock keeps the pill.
- **Split dock at the full width.** With the dock at the full screen width the icon row is split: Home, Menu and Find at the left edge, Settings and the keyboard key at the right edge; the round buttons below stay spread over the whole width. The compact dock is as before.
- **Sharp dock and slim bar on the Paperwhite 2024.** The dock and the slim bar under the open keyboard are drawn at the panel's own resolution (1264 px), like the keyboard.
- **A touched key shows only its outline** (no fill) by default; System > Accessibility > Key press: Nothing, Outline, Filled.
- **Umlaut menu on the sharp keyboard.** Holding a key shows its variants on the sharp keyboard too; the plain one no longer shows through, and no ring stays on the held key.
- **App Shelf lists every app on the Installed tab** (also those not from the store: created, USB, Palm's own) so each can be removed; the apps the Kindle needs are left out.

## 1.4.3: Games for the evening, world map

- **Games: a jukebox for the evening.** Everybody can heart the games they would like on the phone page; the most liked is Next up, and its hearts are used up when it starts. Games has its own icon (two players and a dice).
- **Tilewords is playable.** The phone page shows the whole board on one screen without scrolling, and the letters are dragged from the rack onto the squares. The board has the usual premium squares (double and triple letter and word, 2L 3L 2W 3W). Two blank tiles are in the bag: place one and the page asks which letter it shall be (it is worth nothing). The Kindle's screen shows the letters a player has laid down but not played yet.
- **Two players on one phone.** Add a player on this phone in the game list; the page then hands over to whoever is to move, and Tilewords hides the letters behind "Pass the phone to ..." between turns.
- **Starting the table is quick.** The Games screen says "Starting the table ..." at once, and the code follows within a moment (it took 5 seconds).
- **Clock: a world map.** World time has a Map page: the coasts, the night as a dotted shade, the sun and its way across today, and the six cities with their times.
- **Family: weekly events.** Type the days first: "Tue Thu 15:30 Piano", "Mon-Fri 8:00 School", "daily", "weekdays" or "weekends". They show on those days from today on.
- **Family calendars in Nextcloud Files.** Family writes one calendar file per person (`Anna.ics`, with the weekly events as repeating ones) and the Nextcloud sync copies them to the folder "Palm Family" in your Nextcloud Files, where any calendar app can import them. Several Kindles can share one family: each writes its changes (add, tick, delete) to its own log in the same Nextcloud folder, the sync fetches the others' logs, and Family merges them, the newest change winning. Everything is in plain files, no extra server. The Nextcloud sync does the transfer, so a change arrives within one sync round (the next sync after the 30-second upload).
- **Dark mode follows design tokens.** The dark look is no longer a plain inversion: `design/tokens.json` has a `color_dark` block (ink, paper, surface, dimmed gray, and plateaus that make every near-white one flat dark paper, #101010 and not a true black, because leftovers of the old picture show less against it), and `python3 design/check.py --write` turns it into the tone curve libkindle uses. Change a value there to tune the dark look.
- **Key press: outline.** System > Accessibility > Key press: Nothing, Outline or Filled. Outline inverts only a ring just inside the touched key, as on the Kindle itself, so fewer pixels change and it flashes less than the filled key. (This replaces the "Less flashing" switch; the old setting carries over as Filled or Nothing.)
- **Set up has a second page** (the line "More"): Keyboard (opens System), Look (light or dark with one tap), Family and Games, and the Intro.
- **Keyboard closed at start** (System > Accessibility): Palm OS starts with the keyboard closed instead of drawing it open and closing it a moment later, one refresh less. Takes effect at the next start.
- **Shelf** marks Games as Multiplayer on its detail page.
- **Offgrid** shows the time with UTC next to it, above the sun and moon.
- The Games server: tests with the address sanitizer found nine faults (a silent connection held up the others, a name could break the page for everybody, taps beyond the seventh tile were ignored, and more); all are fixed.

## 1.4.2: Games, Family on the charger, widget styles

- **Games for several players (new app Games).** The Kindle is the table: switch it on, everybody on the same Wi-Fi scans the QR code and plays on a web page on the phone, no app needed. **Four in a Row** and **Tilewords** (English and German, 2 to 4 players). A second QR code joins the Wi-Fi: the Kindle does not keep that password where it can be read, so the app asks for it once and keeps it on this Kindle only (menu: Forget the Wi-Fi password). The helper is `bin/pumpkin-games` with `games.sh`; see docs/GAMES.md. Simulator and computer only so far, not tried on a Kindle; Tilewords checks words against the installed Dict pack (English `eng-deu`, German `deu-eng`), else every word counts; the Kindle's own screen shows the board; no hub with likes yet.
- **Family on the charger.** While the Kindle charges, the lock screen shows the household's day instead of the next events: each person's events, what is open on the lists and the pinned note, with the time it was made (design: Family 3). The Family app writes `PALM/Family/today` at every change; Lock ignores it when it is from another day. The lock screen quote is left out then. Simulator only so far.
- **Typing.** Hold the delete key and it goes on deleting (about one character every 110 ms, faster after two seconds). The Umlaut row now stands above the key you hold, the most used one nearest to it. A crash when a letter with variants was held, and the key rectangle that ran past the picture, are fixed.
- **Reader and Guide.** The Guide's app buttons read "Settings" with an arrow, not "Open Settings"; a tap that meant the answer dialog no longer hits the page behind it.
- **The keyboard is no longer squeezed** (Sharp, most on the Paperwhite 2024): it is as much taller as the screen is wider than Retro, so its keys keep their shape. Simulator only so far.
- **Accessibility and typing** (System > Settings, the old Sound and typing): Bold text moved here from Look, **Touch size** (Normal rows of 48, Large 56; System and the shared rows of kui.h follow, other apps as they are converted), **Less flashing** (the old Key highlight, turned round: On means no highlight and no refresh for the key) and **Long press** (0.3, 0.5, 0.8 or 1.2 s before a key shows its variants; needs the new libpumpkin, kbdhold.patch). Text size and Handedness from the drawings are not built yet. Simulator only so far.
- **Reset Palm OS** (System > About this device): for before the Kindle is given away. One page says what goes (accounts and passwords, mail, notes, contacts, calendar, logins, settings, favorites, history, the passphrase and the vault, logs) and what stays (Palm OS and its apps, books, the Kindle's Wi-Fi and Amazon account), and asks whether your own apps and offline music in palm/ go too. The next page asks you to type RESET on the keyboard; with encryption on, Palm OS asks the passphrase again before anything is erased (a cancelled passphrase changes nothing). Then Palm OS starts again like new. While it clears, the screen counts the steps (Clearing 5 of 9) and says not to turn the Kindle off. At the first start after it, System shows once what is still to do outside Palm OS (revoke tokens, remove Wi-Fi networks, deregister at Amazon), then the setup wizard follows. The pages and the erasing (new reset.sh, run by run.sh) are tested in the simulator and in a fake folder, not on a Kindle.
- **Widgets have Style.** System > Look > Widgets has a Style button on Clock, Weather, Transit and Agents. The clock can say "about a quarter past seven" or only the part of the day, so it need not be right to the minute; weather and transit can stay quiet until there is rain, frost, a delay. Simulator-tested only, and only the session screen uses it so far ([docs/WIDGETS.md](docs/WIDGETS.md)).
- **A lock screen clock that need not be right.** Look > Widgets > Lock clock: words ("about a quarter past seven"), a sun arc, one hand with quarter dots, a day bar of 24 blocks, the part of the day, or no clock. Apart from the digits the screen is drawn again only when the picture changes, every 15 or 30 minutes. Simulator-tested only.
- **Agents.** The Claude widget is called Agents; its id and its data file stay as they were.

## 1.4.1: keep a web address offline

- **Touches were off at the bottom of the Paperwhite 2024.** Since the screen inset the touch position was scaled to the shorter drawing area, not to the whole panel: up to 16 pixels too high at the bottom, so the keyboard typed the key above or beside the one you touched. Touches now count over the whole panel.
- **A family book in Reader.** `___` alone on a line in a Markdown book is an answer line: three dotted rows with a Write chip; a tap opens a form, the answer shows on the rows and is kept in `PALM/Reader/answers/` (the book is not changed). `docs/familybook/` has Tell me more and Erzähl mir mehr, 100 questions in 10 chapters each, one to a page (`tools/familybook.py` writes them). Tried in the simulator only. Who answered, Pass the Kindle and a yearly edition are not built yet. Reader also got the Aa sheet (size, line spacing, margins, bold) and air between the blocks of Markdown books; the cached conversion has a new version, so each book is made again once.
- **Back to Kindle, a book in Reader.** `docs/manual/Back_to_Kindle.md` is one page: a big STOP with the pumpkin asleep and a TAP TO QUIT button that ends Palm OS (`[label](app:@kindle)` in a Markdown book does that). It replaces the Stop entry in the Kindle's library, which could never be seen while Palm OS ran. Tried in the simulator; the Kindle part (Home ends Palm OS on `PALM/Update/go`) is the same as System's Exit to Kindle.
- **A crash leaves a trace.** When Palm OS ends with a segmentation fault, `crash.log` in the run folder now gets the call chain, the registers and the memory map, so the place can be found (libkindle puts its handler in front of PumpkinOS's and lets the old one run after). Built, not yet tried on a Kindle.
- **The name is App Shelf.** The app store says so in its title, About page, menu and in the hints of other apps ("Get the app Wiki in App Shelf"); the program is still called Shelf inside, so updates keep working.
- **Reader shows Markdown, with links and notes.** A `.md` file is a book now. Lines that are only a link to a heading (`[text](#heading)`) are tappable, and **Back** returns to where you jumped from; `> [!TIP]`, `[!NOTE]` and `[!CAUTION]` are notes with a bar at the left edge. The first user's guide, `docs/manual/Pocket_Pumpkin_Guide.md`, comes with the package (`bundled/`) and lands in the Kindle's `books` folder on the first start. See docs/READER.md.
- **Pocket Pumpkin, not Palm OS, wherever the Kindle shows a name.** The library scripts are now `PocketPumpkin.sh`, `PocketPumpkin-Stop.sh` and `PocketPumpkin-Free.sh` (they were `PalmOS*.sh`; copy the new ones into `documents` and delete the old), the KUAL menu says Pocket Pumpkin, and the line shown when it closes says so too.
- **The start screen asks, with small chips at the bottom.** After LOADING APPLICATIONS three chips sit where the thumb is: BACK, START (QUIT KINDLE UI) and START. The cross of the touch test, with a count of 5 seconds, sits in the chosen one; with no tap it runs (START keeps the Kindle UI paused, as before; the second one stops it for more memory; BACK ends the run and the Kindle comes back). A tap on another chip moves the cross there and counts again; a tap on the chip with the cross goes now. `pumpkin/start` holds the chip that starts chosen (`pause` or `stop`; add `now` to skip the question), and KUAL's "stop the Kindle UI" entry never asks.
- **Family (new app, in Shelf).** The household on one page, with no account and no network: each person's day (a line like `15:30 Piano` is a time and a title; a tap on a person shows a day at a time), a Shopping and a Chores list everyone ticks, and one pinned note. Names go in with a comma or a line between them. Everything stays in `FamilyDB` on the Kindle. Nextcloud as an optional source (a calendar per person, Deck for the lists) and a card on the lock screen are planned, not built. Tried only in the simulator.
- Listen comes with the package: it is put in `bundled/` and installed once at the first start, so music, radio and podcasts are there without a visit to Shelf. Like every bundled app it can be deleted and stays gone. Not tried on a device.
- **Keep a web address offline.** Palm OS can now download a file from a web address into the Music folder (`keep <url> <Folder/Name>` in `PALM/Audio/request`), so it shows in Listen's Offline view with the rest of your kept music and plays without Wi-Fi; Remove there deletes it. It is the base for keeping news and podcast items.
- **Warm light.** System > Quick settings shows Light and Warmth side by side, with a line between and 6 steps each (4 levels a step; the - and + keys move 2), and a Warm light tile that turns it off or back to the level it had (12 the first time), on a Kindle that has a warm light (so far only the Paperwhite 12th gen is known to; both are left out where `PALM/System/caps` does not say `warmlight 1`, and Light stays one full-width bar). Palm OS writes the level (0 to 24) to `PALM/warm`, libkindle sets it through `lipc-set-prop com.lab126.powerd currentAmberLevel`, and the Kindle mixes the warm and cool channel itself. Setting that property was tried by hand on one Paperwhite 12th gen (0, 12 and back to 24), the bars and the tile were built and compiled but not run on a device. New device file `pumpkinos-kindle/devices/pw12.conf`, with a test that tells it from the KT5 by the panel.
- **Sharp is the default pixel style.** It is easier on the eyes: every Palm pixel is exactly 2 x 2 panel pixels, with no blur from scaling by a fraction. System > Settings > Look > Pixel style still has Retro, the older look; a Kindle that chose it keeps it. Panels too small for Sharp, and a screen turned at start, still use Retro. Sharp had been tried on a Paperwhite 12th gen and in the simulator, not yet on a Kindle Basic.
- **Quick settings: the controls at the bottom.** Light, Warmth and Volume sit at the bottom of the page, in reach of the thumb; the tiles are above them.
- **Mail: EPUB attachments.** An EPUB in a message shows as a card with Add to Reader; one tap puts the book into the Reader's folder (`/mnt/us/documents`), where the Reader finds it. Up to three books a message.
- **Mail: answer an invitation.** An invitation (iCalendar) that asks for an answer has Yes, Maybe and No under Add to Date Book. The answer goes to the organizer as a mail with an iCalendar reply that Gmail, Outlook and Apple Calendar read as the answer.
- **Paperwhite 2024: the bottom bar and the keyboard were on the very edge.** The glass is 1264 x 1680 of the 1272 x 1696 frame buffer, so the Reader's bar and the keyboard sat half under the rim in the Sharp style. The device file says how much is not shown (`screen_inset`) and libkindle draws only into the rest. The 16 pixels at the bottom are a guess from a photo; if the bar now floats too high, lower the number.
- **Library entries for Kindles without KUAL.** The scripts in `pumpkin/scriptlets` have a title and a cover (Pocket Pumpkin, Stop Pocket Pumpkin), so a library that lists scripts like books shows them with a picture. Not yet confirmed on a Kindle.
- **Listen:** Remove in Offline no longer says the copy "stays in Nextcloud" for files that did not come from there.
- **Reader: tiles.** The books list has a second view with the books' covers, set in a menu at the top right: Show, List or Tiles, 4, 6 or 9 tiles a page, and Sort (last read, title, author). A Continue card with the cover and a button comes first; a book with no cover shows its title in the frame. The helper makes the covers in the background, one at a time at low priority, after the list is shown. The list stays the default. Update Reader in Shelf and the helper scripts (docs/READER.md).

## 1.4: Listen replaces Music, the Sharp pixel style, packs and Wiki on the drive, checked updates (not yet tried on a device)

- **Listen replaces Music.** Listen does what Music did and more: a heart keeps what plays in Favorites, Music folders… chooses the Nextcloud folders, a "Saving" line shows what is being kept offline, the line at the top is the way you came (tap a folder in it to go back), and every folder has its own play button. The player has Sound… (presets and three bands), the now playing pictures and the TV pictures line. Music is no longer in Shelf: an installed Music keeps working until you remove it, and a tap on the playing line on Home now opens Listen.
- **Pixel style Sharp (optional).** System > Settings > Look > Pixel style: Sharp draws every Palm pixel as exactly 2 × 2 panel pixels, so lines and letters are even and every app shows more (everything is 25 % smaller). It applies after the next start of Palm OS; a screen turned at start uses Retro. Retro, the default, is unchanged. Tried only in the simulator (docs/SHARP.md).
- **Puzzles fixes.** The board fits the screen, and leaving Puzzles and tapping the bottom bar no longer crashes Palm OS. These are fixes in Palm OS itself (`puzzles.patch`), so the update brings them; Puzzles stays as it is.
- **Shelf** says on every app's page that the app is unofficial (made independently, not endorsed by any company or service it works with). Installing or removing an app moves old folders of that app aside (into `stale/`, nothing is deleted), so a stale copy no longer hides the new one.
- **Encryption: dictionaries and maps stay on the drive.** With encryption on, Dict's dictionaries and Offgrid's map packs live plain in `pumpkin/packs` (public data) and are only linked into the unlocked copy, so they no longer fill the RAM disk: the "not enough room" when getting a dictionary or a map with encryption on is fixed. Packs got earlier with encryption on keep working from RAM (docs/ENCRYPTION.md).
- **Encryption: Wiki articles are encrypted on the drive** and only the last four opened are kept in RAM; another one is decrypted when you open it ("opening..."). This needs the new Wiki and Offgrid apps from Shelf; with older ones the texts stay in RAM as before. An optional switch keeps the apps' code on the drive too (`pumpkin/appsout`, off unless you create that file).
- **Updates and downloads of code need a verified certificate.** The update, Shelf's lists and apps, and the tools Listen and Phone fetch are downloaded only with the server's certificate checked; there is no second try without the check any more. A Kindle that cannot verify GitHub's certificate will not update: install by SSH as the README shows. An update package is also checked before it is unpacked, and moved into place only when tar reports success.
- **Encryption, safer saving:** saving checks tar's exit status and keeps `vault.enc.prev`; a damaged vault says so instead of "Wrong passphrase"; a failed passphrase change rolls back; turning encryption on is verified before anything is wiped; turning it off cleans up after a failure; `pumpkin.log` on the drive is a cleaned copy; the survival pack works with encryption on.
- **Books list cache.** Reader's list of Kindle books is kept in a cache, so it comes in well under a second from the second time on; the log says how long opening a book took.
- **System** shows the address to type for the SSH server, and the device it runs on (About this Kindle).
- **A device layer** for other Kindles: what the helper scripts need about the hardware is in `devices/` (`device.sh` picks the file). Only this Kindle (11th gen basic, 2022) is described; support for the Kindle Paperwhite 2024 is not built or tested, docs/PAPERWHITE-2024.md lists what is known.
- **Memory-safety fixes** (texts or lists longer than a buffer) in Mail, Listen, Dict, Reader, Mesh, Offgrid and Screen in browser. A Nextcloud user name or password with a " or \ in it is escaped when Listen's helper hands it to curl.
- Update Listen, Dict, Mail, Mesh, Offgrid, Reader, Wiki and Clock in Shelf, and remove Music when you like; the base package brings System, Home, Shelf, the Palm OS libraries, `pumpkin-screen` and the helper scripts.

## 1.3.1: A menu at the marked text, Look up (patch, not yet tried on a device)

- **A menu at the marked text** in Reader and Wiki, as in KOReader: it opens above the marking (below when there is no room), with Look up first for a word, Highlight first for a sentence and Remove first on a kept highlight, then Copy and a close cross. The bottom bar keeps only Start, End and Cancel.
- **Hold marks one word; hold again on the marking marks its sentence.** Before, a hold marked the sentence at once. A hold on a kept highlight still marks it whole, and a hold-and-drag still marks exactly the words passed.
- **Look up** opens Dict on the word and hands it the sentence and the book or article title; ticking Keep in Dict adds them to your word list. Without Dict the menu says "Install Dict in Shelf". When you open Reader or Wiki again it shows the same page.
- **Highlights > Words** lists the words kept in Dict first (source "Palm OS"), then the ones from the Kindle's own look-ups.
- Update Reader, Wiki and Highlights in Shelf.

## 1.3: Dict, the Offgrid library, flight mode, state words on checkboxes (not yet tried on a device)

- **Dict, a new app.** An offline dictionary. English to German from FreeDict comes over Wi-Fi: the Kindle downloads the files itself and builds the dictionary (about 52 MB, an estimate of 30 seconds to 2 minutes after the download), nothing is hosted by us. Type and the list narrows; an entry shows translations, gender, examples and synonyms; a form like "emailing" shows "email". Keep a word in your word list, see the history. Other dictionaries are listed in the catalog and not yet tried. The data is GPL v3 and AGPL v3 (shown in the app). Another app can open a word in Dict by writing `PALM/Dict/lookup` (docs/DICT.md); Reader and Highlights do not do that yet.
- **Library in Offgrid.** A new view lists the articles kept in Wiki, with search, size and language, and opens them in Wiki. "Get survival pack" fetches about 45 articles (first aid, water, fire, shelter, knots, orientation, weather, signals, plants, animals, avalanche, bike repair) in English, German or both over Wi-Fi, one at a time, skipping what is there. The texts are Wikipedia's (CC BY-SA 4.0). A place on the map shows "Article: Drinking water" and the like when that article is kept. Wiki keeps up to 160 articles now. The titles were not checked against Wikipedia: one that does not exist is skipped and named.
- **Flight mode and Wi-Fi that comes back.** Quick settings has a Flight mode tile (Wi-Fi and Bluetooth off, kept across a restart; Bluetooth returns only if it was on). The Wi-Fi tile and Home say "Flight mode" when the radio is off. If Palm OS crashed or the Kindle restarted while the power mode or the quiet hour had Wi-Fi off, it is switched on again at the next start, with a line in `pumpkin/radio.log`. Wi-Fi turned off by the Wi-Fi tile is switched on at the next start too; for Wi-Fi that stays off, use flight mode.
- **Checkboxes name their state.** A setting with a checkbox shows "On" or "Off" in bold left of the box, and the drop-down sign sits in the same column, so "On", "Off" and "Normal" end at the same place (design language 1.2.0). Quick settings is four rows of two tiles.
- Update Dict (new), Offgrid, Wiki, Listen and Mail in Shelf; the base package brings System, Home, `dict.sh`, `bin/dictbuild`, the survival lists and the power scripts.

## 1.2.2: On/off settings are Palm checkboxes (patch, not yet tried on a device)

- **Checkboxes.** Every plain on/off setting shows a Palm checkbox at the right of its row (a square with a tick when on, empty when off) instead of the word On or Off: Dark mode, Bold text, Next train on Home, Power saving, Wake by swipe, SSH server and Key highlight in System > Settings, Quiet hours in Sounds, Buttons on the TV, and one setting each in Listen (Sync with Nextcloud), Offgrid (Log with Offgrid closed) and Mail (Done archives the mail). The whole row is the target; a tap redraws only the box. The Widgets list and the five sounds use the same box. Rows with three or more choices stay drop-downs. The design language is 1.2.0 (`design/`).
- Update Listen, Mail, Highlights and Offgrid in Shelf; the base package brings System.

## 1.2.1: Maps are built without saving the download (patch, not yet tried on a device)

- **Maps are built without saving the download.** Get maps now streams the OpenStreetMap extract straight into the map builder, so the card needs room only for the builder's work files and the map: it asks for about 88 MB free for Frankfurt and 112 MB for Hamburg (1.2 asked 304 MB for Hamburg and refused). If the download breaks off, nothing is kept and nothing changes: try again.

## 1.2: Offgrid records tracks, shows places and routes, builds its maps on the Kindle (all tried only in the simulator and with test data)

- **Record a track (Offgrid > Trip).** Record keeps going with the app closed and the screen off: a point after 25 m or 60 s, from your Mesh node's position, kept in `PALM/Offgrid/track.csv` (never a stale or jumping fix). Stop saves the track; the last ten are kept, shown on the map and exported as GPX with times and heights. Two modes: stay awake (the node stays connected) or Light (the Kindle sleeps as set, which may cut the link). It logs the battery every five minutes and shows about how many percent an hour it costs, so you can see what it really costs. Not tried with a real node.
- **Places.** Huts, shelters, camp sites, drinking water, springs, toilets, viewpoints, peaks, shops, fuel, bike repair, pharmacies and hospitals as small symbols on the offline map, and a list of the nearest with filters (Map > Places). Tap one for distance, direction and Route here. Needs a pack made with this release.
- **Bike route.** Tap the map or a place, then Route here: a line with length and time, by bike rules (one-way streets, no stairs or motorways). Not tried on a real graph on a Kindle.
- **Maps are built on the Kindle.** Map > Region > Get maps lists regions; Get downloads the OpenStreetMap extract (BBBike, about 170 MB for Frankfurt) over Wi-Fi and makes the map, the route graph and the places itself, a few minutes (an estimate). Nothing is uploaded by us.
- **Mesh shows a map** of the nodes that told their position, with your own node.
- **Bluetooth:** a connected keyboard or device can be disconnected in System > Bluetooth; one keyboard no longer fights with another.
- **Fixes:** the last data tile of every map level was never drawn. The Weather page needs a node with a pressure sensor (the Kindle has none).
- Update Offgrid and Mesh in Shelf; the base package brings System and the helper scripts.

## 1.1: Offgrid, Listen, read later in Reader, widgets, keep sharing the screen (new apps tried only in the simulator)

- **Offgrid (new, in Shelf).** For being on the road without a network: compass, points you save (GPX export and import), a trip log, weather from the barometer, and an offline map. It reads map packs made from OpenStreetMap data (© OpenStreetMap contributors); one for Frankfurt is included to try. Send a point over Mesh. A safety timer sends an alarm over your node if you don't stop it (the Kindle stays awake for it, which costs battery)
- **Listen (new, in Shelf).** One app for what you hear: Library, Radio (search on radio-browser.info), Podcasts by feed address with where you stopped, and Speakers for MPD at home. The four views are tabs. Podcasts sync with a Nextcloud account that has GPodderSync (set Podcasts in Accounts and tap Check once)
- **Read later in Reader.** Refresh in Reader fetches your saved articles from Wallabag or Kaivou (the Kaivou passphrase is asked in Accounts and kept only in the encrypted area). Not tried against a real Wallabag or Kaivou
- **Widgets.** System > Look > Widgets chooses what the session screen shows (clock, battery, weather, transit, agenda, mesh, music, Claude, node, timer) and how often it is updated
- **Screen in browser.** It starts sharing again by itself after Palm OS restarts ("Keep sharing after restart" in System), and System > Chromecast can hide the button bar on the TV. The settings buttons on the page are gone; only Sound stays
- **Time zones.** Sunrise and sunset in Offgrid, "ago" in Mesh and the connected check in System used the wrong zone; they use the host's zone now
- **Accounts.** Check works with the stored password; Wallabag and Kaivou accounts are checked for real; Nextcloud gets a Podcasts use
- **Synergy** has LinkedIn-style meetings, mails and posts to write. **Home** shows new Mesh messages
- Update the apps in Shelf: Accounts, Mesh, Music, Reader and Synergy; the base package brings Home, System and the helper scripts

## 1.0.1: Bluetooth works again with encryption on (patch, not yet tried on a device)

- **Fix:** with encryption on, the new `bluetooth` folder was not linked into the running copy, so `kbt` never started and Bluetooth stayed on the old way (no speaker or keyboard connected, the Bluetooth list empty). It is linked now.
- Documentation: Bluetooth (`kbt`) rewritten without the old plans, and a new page for Screen in browser, sound on the page and Chromecast.

## 1.0: Mesh, Bluesky, one Bluetooth program for sound, keyboard, calls and nodes (not all of it tried on a device)

- **Mesh app (new, in Shelf).** Messages over LoRa through your own Meshtastic or MeshCore node: channels, direct chats, the nodes your node knows, delivery marks. It talks to the node over Wi-Fi, and MeshCore also over Bluetooth: pick the node, type the number it shows, done. Emoji come through, and "Clear this chat" and "Clear all chats" are in the menu. The Kindle keeps your last 200 messages.
- **One Bluetooth program.** `bluetooth/kbt` does sound to a speaker, a keyboard, volume and media keys, calls and voice input through a headset, and Low Energy, all at once and with no Bluetooth library. A keyboard that went away is looked for again by itself. Where it cannot run, Palm OS keeps Amazon's way.
- **One Bluetooth page.** Quick settings has a small settings icon on the Wi-Fi and Bluetooth tiles, and Settings has one list for speakers and keyboards, with "Add device".
- **Monitor shows what is around.** Sensors has a Bluetooth page that lists nearby Low Energy devices (name, signal, maker). In landscape the overview puts CPU and battery side by side.
- **Bluesky (new, in Shelf).** The Mastodon screens for your Bluesky timeline and mentions; sign in with an app password in Accounts.
- **Keyboard.** Menus show the key for each command while a keyboard is connected; hold Cmd for a sheet with all of them. Search and the other apps can be used with Tab.
- **Turn the screen** from Quick settings while Palm OS runs; the on-screen keys split to the two edges.
- **Sound on the screen page.** A Sound button in "Screen in browser" plays the Kindle's sound on the computer or TV, with optional visuals. Music has a Sound window (bass, mid, treble).
- **Reader shows reading status** (All, New, Reading, Done), as Mail does. Deck shows three lists side by side when the screen is turned.
- **Update the apps in Shelf**: Accounts, Deck, Mastodon, Monitor, Music, Reader and Search; the base package brings Home, System and Lock.

## 0.114: private books; appointments found by Search open on their day (not yet tried on a device)

- Private books: with encryption on, books copied into private-books are encrypted, with their text and search index. Reader and Search show them; the Kindle's library and KOReader don't.
- Tapping an appointment in Search opens Date Book on its day, with it selected. A repeating one opens at its next date and is marked "repeats".

## 0.113: search inside your books (not yet tried on a device)
- Search finds words inside your books; tap a hit to open the book. Update Search and Reader in Shelf
- Books are read in while the Kindle is locked or charging; the lock screen shows how far it is
- The Kindle goes to sleep again while locked, and the light goes off
- Reader lists EPUBs before saved web pages, so they no longer drop off the list
- Shelf: the category is picked at the top right

## 0.112.3: Search no longer crashes (not yet tried on a device)
- Search (update it in Shelf): fixed the crash while reading memos, contacts and dates. A record's details were written into too small a variable, which damaged the search's memory on the Kindle.

## 0.112.2: add a connection to the calendar (not yet tried on a device)
- Departures (update it in Shelf): "Add to calendar" under a connection puts it into Date Book, with the legs in the note
- Departures: "Where to?" shows at most five places; the others are under Places
- Departures: online meetings (Teams, Zoom, ...) and sentences in an appointment's note are no longer taken for places
- Search (update it in Shelf): notes each step while reading, to find out why it crashes. The crash is not fixed yet.

## 0.112.1: Departures understands more event titles (not yet tried on a device)
- Departures (update it in Shelf): "Flight to Berlin", "Zug nach Mainz", "Meet at Mainhattan" and "travel Barcelona" name a place, not only "in" and "@"

## 0.112: sign in to a Kaivou library (not yet tried on a device)
- Accounts > Kaivou library: choose where it lies, WebDAV, S3 or byPhil Cloud. For the cloud, "Send code" mails you a one-time code to type in
- Only the account is connected so far: saved articles are not read on the Kindle yet
- Update Accounts in Shelf after the system update

## 0.111.2: the Phone app has call tones (not yet tried on a device)
- Calling: dialling, short pips while it connects, then the European ringing tone
- A call coming in plays a short ringtone instead of the chime
- With a Bluetooth headset as microphone the tones are probably not heard

## 0.111.1: one Bluetooth list; Bluetooth comes back after the keyboard (not yet tried on a device)
- System > Bluetooth lists headphones, speakers and keyboards together, each with its own icon, connected ones first
- The keyboard tool leaves the Kindle's Bluetooth manager stopped, so a search never ended. Palm OS now starts it again itself. Sound and the keyboard still don't work at the same time
- Your own helper scripts: every local-*.sh next to Palm OS starts and ends with it

## 0.111: typing on a real keyboard, light keys, Tab on Home (not yet tried on a device)
- With a keyboard connected, a field opens only the slim bar instead of the on-screen keys, with a Bluetooth keyboard tab; tap it again to choose the layout (the real keyboard types German or English). The dock stays as before
- F1 and F2, or a keyboard's brightness keys, set the front light
- On Home, Tab and the arrows walk the icons, Return opens. Other screens have no frame yet
- A headset's remote buttons no longer count as a keyboard. The log notes keys pressed with Ctrl or Cmd and F keys, never typed text
- Search (comes with Shelf): stops reading a database that went bad and notes which one in PALM/Search/trace. Its crash is not fixed by this

## 0.110.2: a memory error ends Palm OS instead of freezing it (not yet tried on a device)
- When the C library finds its memory damaged, Palm OS now stops at once; before, it could hang while printing the error and needed to be stopped by hand. What damaged the memory is not fixed by this

## 0.110.1: icons in the reading bar, Connect for keyboards (not yet tried on a device)
- Books, Chapters and text size in the reading bar are icons now
- System > Bluetooth > Keyboard: a paired keyboard that is not connected has a Connect button

## 0.110: Reader has one bar (not yet tried on a device)
- With a book open the dock bar holds Home, Books, Chapters, Aa, light and fold away; Reader's own row of buttons is gone, so there is more page
- The rule under the title shows how far you are (Reader comes with Shelf)

## 0.109: The screen on a Chromecast (not yet tried on a device)
- System > Connections > Screen in browser > Chromecast finds the devices on your network and shows this screen on the one you tap. It uses DashCast, a receiver app made by others, which is told this Kindle's address and the code

## 0.108: The keyboard stays on across restarts (not yet tried on a device)
- A keyboard that was left on comes back by itself with Palm OS; "Turn off" ends that. No pairing again
- The paired keyboard stays listed while it is off

## 0.107: The screen in a browser; the menu in Reader (not yet tried on a device)
- System > Connections > Screen in browser shows this screen on a computer, phone or TV on your network, with a 6-digit code. Off until you switch it on, not encrypted, and it ends when you lock
- Control from the browser has its own switch: clicks and typing on the page work on the Kindle
- The menu in Reader and System opens full size instead of in pieces (Reader comes with Shelf)

## 0.106: A slim bar while you read (not yet tried on a device)
- With a book open in Reader the dock makes room for one line: Home, Menu, light, page back, page forward, fold away. Folded, a small grip brings it back

## 0.105: Walk the menus with a real keyboard (not yet tried on a device)
- In an open menu the arrows move between menus and entries (Tab too), Return picks, Esc closes. Cmd or Ctrl + M opens the menu

## 0.104: Shortcuts on a real keyboard; copy and paste work (not yet tried on a device)
- **Ctrl or Cmd** work the same. Cmd or the Windows key alone goes Home. With Space: Search. With Tab: the app before. With M: the menu. With L: lock. With 1 to 4: the four app buttons
- With A, C, X, V: select all, copy, cut and paste in a text field. With another letter: the menu command that has it. There is no undo yet
- **Copy and paste work at all:** the screen driver had no clipboard, so they did nothing, by touch too
- A held key repeats only for typing and moving, so a held Esc no longer sends Home over and over
- To get Bluetooth sound back after using the keyboard, restart the Kindle; the keyboard page now says so

## 0.103: A real keyboard over Bluetooth; Palm OS no longer quits after several Home presses (not yet tried on a device)
- **Keyboard:** type on a Bluetooth keyboard, paired under System > Bluetooth > Keyboard, with the PIN shown on screen where one is needed. It needs [kindle-hid-passthrough](https://github.com/zampierilucas/kindle-hid-passthrough) installed separately (see docs/BLUETOOTH.md, have a way back before you install it). Tried in the simulator only, with no real keyboard yet
- Pressing Home several times while an app was busy could shut Palm OS down. Home now stays
- After Palm OS closes, a line on the screen says the Kindle is starting. Wait for it instead of holding the power button
- Crashes leave more behind: the launcher's messages are added to `died-pumpkin.log`, the crash before is kept as `died-pumpkin-before.log`, and the last run's `kual.log` as `previous-kual.log`

## 0.102.3: Search: type on the screen itself, results fill in as they are found (not yet tried on a device)
- No more dialog: the box on the screen takes the text, and searching starts when you pause. Apps and settings show first, memos, contacts, calendar and notes follow, with "Searching..." until done, so a big calendar no longer looks like a freeze. Update Search in Shelf

## 0.102.2: Ride with the street map off unless you choose it (not yet tried on a device)
- Velin Ride 0.2.2: Ride no longer asks the phone for streets until you tap the map. Update Ride in Shelf, and on the phone uninstall the old app before installing velin-0.2.2.apk

## 0.102.1: Palm OS no longer closes by itself after System was opened from the dock (not yet tried on a device)
- **Install** and **Exit to Kindle** tapped in System from the dock did nothing then, and closed Palm OS later, when you went Home from another app. They now act at once on Home, and a request left over is cleared at every start

## 0.102: Speak your app idea; a crash leaves its log (not yet tried on a device)
- Create has a **Speak** button where a Bluetooth headset microphone works: 9 seconds, turned into text by your Claude bridge, to check before you tap Make. Update Create in Shelf and restart the bridge on your computer
- When Palm OS dies, its log is kept as `pumpkin/died-pumpkin.log` with a line in `died.log`; the run before is always in `previous-pumpkin.log`
- The check against starting Palm OS twice now also works on the Kindle when only Palm OS itself is still running

## 0.101.2: Palm OS starts only once (not yet tried on a device)
- A second start while Palm OS is running does nothing, and a start after a crash first stops the helpers left behind. Two copies side by side made things behave oddly

## 0.101.1: Drawn icons for created apps, in all four styles (not yet tried on a device)
- Created and community apps now carry their icon as a small line drawing, which Home shows in every icon style (Classic shows the line version). Update Create in Shelf; apps made before get one when you change them

## 0.101: Created apps remember, and draw their own icon (not yet tried on a device)
- Create: an app keeps what you put into it, for example a counter, after you leave it; deleting the app deletes that too
- Create: the AI draws a small icon with each app, shown in Home. Apps made before this keep the old behaviour until you change them

## 0.100.2: Bigger book cover on the lock screen (not yet tried on a device)
- While a book is open the lock screen shows date and time on one line and lower buttons, so the cover is about a quarter taller. Each book is converted once more when you next open it, to make the bigger cover

## 0.100.1: Community apps in Shelf, tappable bars in Quick settings (not yet tried on a device)
- Quick settings: tap a step of the light or volume bar to set it at once; - and + still work
- Shelf has a Community tab: small apps that people sent in as pull requests, read by a maintainer before they appear. They run sandboxed like your own Create apps. The first one is Coffee Tally

## 0.100: Create, apps you describe and an AI writes (not yet tried on a device)
- Create (in Shelf): say what an app should do and it lands in Home. Open it, change it by saying what should be different, or delete it
- Made apps run sandboxed: no files, no network, a limit on time and memory. They look like Palm OS and forget their data when you leave them
- The AI is your Claude bridge (restart it once after updating the repository), or an account of the new kind "AI server" in Accounts: OpenRouter or any OpenAI-compatible server. Only your description, and the app you change, are sent there
- Scripts are limited to 32 MB of memory and only run when you open them

## 0.99: The magnifier opens Search, Mastodon signs in without typing a code (not yet tried on a device)
- The magnifier in the dock opens Search, from any app but the lock screen. It did nothing before. Search now comes with the package (removable, like the other bundled apps)
- Mastodon: scan the QR code, sign in on your phone, tap Authorize, done. The phone sends the sign-in back to the Kindle over your Wi-Fi; no long code to type. The Kindle listens for this one answer for up to 10 minutes. "Type a code instead" keeps the old way, for a phone on another network
- Mastodon has no password sign-in: the server software removed it in version 4.4, so your password is only ever typed on your phone
- The app's heading is just "Mastodon"

## 0.98: Quick settings behind the adjust icon (not yet tried on a device)

- **A full control panel.** The adjust icon in the dock opens Quick settings over the app you are in: front light, volume, Wi-Fi, Bluetooth, dark mode, bold text, power saving and quiet hour. Done or the icon again takes you back to the app.
- **Sound output moved there.** Where Bluetooth sound goes (Kindle or our own) is a line on the same page; the small strip in the keyboard's place is gone.

## 0.97: The sun in the dock is an adjust icon (not yet tried on a device)

- **Adjust icon.** The sun in the dock is now three small sliders: it opens the same panel for front light, volume and sound output, and the name fits what is in it. Nothing else changed; this release is the new dock picture in the system.

## 0.96: Shelf with search, tabs and groups (not yet tried on a device)

- **Search and tabs.** Shelf has a search box on top (type a word, the list shows what matches in names and descriptions) and five tabs in a row, each one touch: All, Games, Tools, Cloud, Installed. The menu under the title is gone.
- **Groups.** What you have comes first under "Installed", the rest under "More to get". Each group has a head with its count; the Installed tab is one list.
- **One bar for updates.** A single bar "3 updates" with the app names and Update all; a touch on it opens the page with every update. It shows on All and Installed, not while you search.

## 0.95: Two new puzzles, Sudoku and Crates (not yet tried on a device)

- **Sudoku (new, in Shelf under Games).** A grid of nine squares across and a number pad with big buttons: tap a square, then a number, Erase clears it. A number that already stands in its row, column or 3x3 block turns black. Easy, medium and hard from the menu; every puzzle is made on the Kindle and has exactly one solution. The state stays when you leave.
- **Crates (new, in Shelf under Games).** A push puzzle: move every crate onto a mark, pushing one at a time, never pulling. Tap beside yourself to step, tap farther along a line to walk it; Undo, Restart and Skip below. Levels are made, not stored: each is built by playing a finished board backwards, so it can always be solved, and a level number is always the same board. Level and place are kept.

## 0.94: Search, and one design language for every app (not yet tried on a device)

- **Search (new, in Shelf under Tools).** One search for apps, settings, Memo Pad, Address Book, Date Book and the notes in Knowledge. It opens with the text box; the results come in groups of up to six with "+N more", 48 units a row, and a page switch at the bottom. A tap on a result opens its app. Private records are left out. Another app can hand it a word: write it to `/PALM/Search/query` and Search takes it, runs it and deletes the file. Not yet in the dock's magnifier, and it opens the app, not the single entry.
- **The design language lives in the repository.** The folder `design/` is the one place for how apps look: `LANGUAGE.md` (seven principles with a test each, tokens in code units, 22 patterns), `tokens.json`, `apps.json` (where each app stands and what still deviates), a changelog for the language, and `check.py`, which fails when `apps/kui.h` and the tokens disagree. `apps/ktokens.h` is generated from the tokens. `docs/DESIGN.md` keeps the background and points there.
- **Project page and footprint.** `docs/site` is a static project page (an interactive size chart: our apps against the Palm era and today's apps, with sources) and `docs/shots` holds new screenshots with example data.

## 0.93: System and Settings in one screen, a quick center, lists that follow the design (not yet tried on a device)

- **One screen.** System opens on Settings; the System/Settings switch at the top right is gone. An Update card sits on top only when there is an update (Details opens What's new, Restart when it is ready). What the System page showed (OS version, update, storage, battery, set up) is now **About this device**, the last group.
- **Quick settings.** A page of its own (button "Quick" in the bar of Settings): Light and Volume as rows with minus, a bar of 12 steps and plus, and six switches: Wi-Fi, Bluetooth, Dark mode, Bold text, Power saving, Quiet hour. It is not yet opened by the sun icon in the dock; that needs the dock itself to change.
- **Lists.** An open list (Lock picture, Keyboard, ...) is as wide as the page inside the margins, rows 48 units high with the text at the left, the chosen one filled. Beyond seven entries it shows six at a time with < n / m > under them.
- **Names.** "About this device" instead of "About this Kindle"; "OS" instead of "Palm OS for Kindle" in the lines.

## 0.92: Settings in six groups (not yet tried on a device)

- **Settings, grouped.** The top page has six rows 48 units high, each with a line of what is set: Look, Battery and sleep, Privacy, Connections, Sound and typing, About this Kindle. A group opens its own short page; Wi-Fi, Bluetooth and Sounds go back to the group they were opened from.
- **Rows 48 units high** with the whole row as the touch target, a drawn chevron instead of a typed ">", dotted rule in 2 x 2 dots every 6 units. Done and Exit to Kindle sit in a bar at the bottom, so Exit no longer lies over the last row.
- **Moved.** Dock buttons, Weather and Lock picture are under Look; Night stand under Battery and sleep; Keyboard and Key highlight under Sound and typing; Sounds there too. The System view is as before (software, storage, Wi-Fi, Bluetooth).
- Not done yet: the search field and the "last used" list.

## 0.91: Updates open a page of what is new while they load; space check before a download (not yet tried on a device)

- **Keyboard without key highlight.** The key under the pen is no longer inverted by default: a touch makes one e-ink refresh less, so the letter comes sooner (as in the passphrase screen of the encryption). System > Settings > Keyboard > Key highlight turns the old look back on. This is in libpumpkin (`pumpkinos-kindle/keyfx.patch`, on top of the main patch), so it comes with the package.
- **Shelf.** Get or Update on an app opens its page (description, what is new) and loads the app in the background; the button shows how far it is, and turns to Install when everything has arrived and matched its checksum. The list stays usable; Update all still does it in one go.
- **Home.** The update card has a Details button: it opens System on the page of what is new, and for an update that is only available the load starts there.
- **Room first.** Before a download shelf.sh checks the free space: the package needs about four times its size (loading and unpacking), an app twice its size. Short of it, the message says how many MB are needed and free.
- **Release tool.** `release.py` refuses a version that is not higher than the one in `dist/latest.txt` (`--force` overrides).
- **System.** Install on a software update opens the What's new page while the package loads, with a bar; when it is ready the page offers Install, and only that tap restarts Palm OS (the question to restart no longer pops up on this page). The page shows up to 8 notes, each with up to two sentences.

## 0.90: Wiki facts and one item per thing in Knowledge, plus the seven fixes of 0.89.2 (not yet tried on a device)

- **Facts in Wiki.** A newly loaded article starts with a Facts block from its infobox, as Wikipedia shows it: Type, Place of origin, Main ingredients, and so on (up to 8 lines). Articles kept before need to be loaded again.
- **The same thing, once.** Wiki keeps the Wikidata item of an article (`q` line in `art/<n>.meta`, which now also holds the facts, at the top). Knowledge draws two kept articles with the same item (two languages, Wikipedia and the city guide) as one square, and the facts count as words of that item.
- Includes everything of 0.89.2 below.

## 0.89.2: Seven bug fixes from a code review (patch; not yet tried on a device)

- **Buffers:** Mastodon's and Music's change signature no longer overflow on long status lines; Mail's line list has room for the last entry and cuts bodies at 64000 bytes; Wiki's note buffer counts the title.
- **Wiki:** opening an article that cannot be read no longer leaves the open one pointing at freed memory.
- **Marking text:** `ksAt` works with 32 bits, so the second half of a long Wiki article (beyond 32 KB) can be marked.
- **Status lines:** one `kStatusText` in `kui.h` skips "error: " safely; used by Music, HomeCtl, Phone, Claude, Accounts and Template. Music no longer hangs on an unbreakable word in a status.
- **HomeCtl:** a changed value with the same file size is redrawn; a short status is no longer read past its end.
- **News:** read and star marks queued before a refresh are kept (the request file is appended to, not replaced).
- The store has new builds of Mail, Mastodon, Music, HomeCtl, Wiki, Reader, News, Phone, Claude and Accounts.

## 0.89.1: Reader, Wiki and News show Asian scripts, Cyrillic and emoji (patch; needs the Unicode plug-in from the store, not yet tried on a device)

- **UTF-8 in three more apps.** With the Unicode plug-in installed, Reader, Wiki and News keep the text as UTF-8 like Mail does: Chinese, Japanese, Korean, Greek, Cyrillic, and emoji as pictures (News: emoji show as ?). Without the plug-in nothing changes. Reader and Wiki follow the file `PALM/<app>/utf8` that the app writes; when it changes, Wiki converts its kept articles, Reader converts books again when opened.
- Pieces of a book are cut between characters, never inside one.
- Music, Wiki, Reader and News in the store are built smaller (stripped).

## 0.89: Asian scripts and 181 one-colour emoji (needs the new Unicode plug-in from the store; not yet tried on a device), Music folders

- **Unicode plug-in with Chinese, Japanese and Korean.** Han, kana and Hangul come from GNU Unifont (16 pixel glyphs, 33000 characters); the plug-in grows to 1.5 MB. Update it in Shelf. Mail shows the characters at once; Reader, Wiki and News follow.
- **Emoji as small pictures.** 181 one-colour emoji from Noto Emoji replace the 13 hand-drawn ones; the rest still turns into a word. `emoji.lua` reads the list from the new `emoji_pic.lua`. Install the plug-in update together with this release: the old plug-in has other pictures on those places. Flags still show as letters.
- **Music: folders.** Tap a folder to open it, Back goes up one level, the triangle at a folder plays all of it (`playdir` in `audio.sh`).

## 0.88.1: Encryption works in chunks, so big data fits (patch, encryption stays off until you turn it on; vault tested on the device with test data only)

- **Chunked vault (KPV2).** `vault seal` and `vault open` work in 1 MiB pieces with a tag each, and every tag is checked before the first byte is output. Memory use stays at a few MB whatever the size (it was two to three times the data). Reordered, cut-off or changed data is refused. Vaults of the old format still open; the next save writes the new one.
- **Room check.** The unlocked RAM disk needs the data once plus 40 MB for the system (it was twice the data); the message says how much is needed and free.
- **Built static,** so it runs on the Kindle's old glibc. libkindle's source in the repository now matches the shipped settling code.

## 0.88: Icon styles, Sync, covers, books stay converted, the keyboard stays open (not yet fully tried on a device)

- **Icon styles.** System > Settings > Display > Icon style: Classic (the apps' own icons), Line, Tile or Two-tone. 43 icons on one grid, drawn from the design page; apps without one (and Kindle programs) keep their own. Home reads the choice when it comes back to the front.
- **Sync.** The Nextcloud app is called Sync in the launcher, in its title, in Home's category and on the welcome tile. The database keeps the name Nextcloud (other apps look it up by it).
- **Mail has its icon.** The envelope of 0.82 was never built into the app.
- **Nextcloud check later.** Home no longer checks Date Book and Address Book for changes in the first 40 seconds after the start, nor while someone is using the device (nothing touched for 4 seconds). The check opened three databases and held the file system for about 13 seconds at every start, so Palm OS did not answer at first.
- **Calmer fold in and out.** libkindle sends a big change that includes the keyboard or dock strip once, after nothing was drawn for 220 ms (at most 700 ms), instead of every step.
- **The keyboard stays open.** Home no longer closes it (the Home key, a swipe, the end of a search), and an app that opened it by itself no longer has the next app close it. Only the dock's last key closes it.
- **Reader keeps two books.** The last two converted books stay (as cache.<key>, about 4 MB each) and open at once; the wait says "part N of M"; books.log records the time. EPUB covers are made (cache/cover) and Reader notes that a book is open (PALM/Reader/reading) for a lock screen with the cover: Lock draws it, but it was not seen working yet.
- **Lock, Reader, Home, System, Mail, Sync** are in this package; libpumpkin and libkindle as in 0.87.1 plus the keyboard change and the settling.

## 0.87.1: keyboard and pad 10 percent flatter; the light and sound panel fits (patch, not yet tried on a device)

- The keyboard and the pad are 94 units tall instead of 104, and the bar under them 28 instead of 34: about 3.6 mm more room for the app. The keys keep roughly 4.2 mm.
- The light and sound panel has the same height now, so its three rows are closer together (all still fully shown, the output row was cut off at first).
- libkindle knows the panel's strip height. It only shows a strip inverted (as the dock needs it) when it knows the height, and the panel's strip had a new one: it came out dark and garbled.

## 0.87: One bar under keys and pad, one input key in the dock; libpumpkin and libkindle back on the 0.83.2 base (stable base, not yet fully tried on a device)

- **Stable base.** The black dock band that showed up with 0.84 (dock rows turning black under the open keyboard, only Home's full redraw cleared it) could not be found in the newer dock code, and tests on the Kindle showed 0.83.2's libpumpkin and libkindle never had it. So libpumpkin.so and libkindle.so are built from the 0.83.2 sources again (pumpkinos-kindle.patch is the 0.83.2 patch plus what follows). The apps stay as they were in 0.86.2: the two libraries export the same functions. Left out with that: the faster dock drawing and the keyboard cell of 0.84, the full height for apps when the dock starts closed (0.84.2), the typing text drawn in a fast waveform and the refresh tunables (0.84 to 0.86), and the usage log. They can come back one at a time on this base.
- **One bar under the keys and under the pad.** With the keyboard or the pad open, the dock is replaced by a slim bar built from the dock's own pictures (dockgen/bargen.py): Home, Keys, Pad and a chevron to fold the input away; what is open is a black cell with a white picture. Keys and Pad have the same height, so nothing jumps when you switch; the pad's frame is drawn over the whole height, and the app gets the rows the dock used.
- **One input key in the dock.** The keyboard cell and the chevron cell are one key at the far right: the input used last (keys or pad) next to the chevron. It opens that input and folds it away. What was used last is kept in PALM/lastinput; an app that opens the input area by itself gets it too. The dock has five cells now (dockgen/gen.py).
- **Power modes kept.** Dimming the front light after a pause (Settings > Power, 0.85) is carried into the libkindle of this base; it was not tried here.

## 0.86.2: the dock check of 0.86.1 is taken out again (patch, not yet tried on a device)

- 0.86.1 looked for a dock that was white where it should have ink; the real fault (the dock rows under an open keyboard come out as the exact inverse in other apps, seen in the framebuffer) is a different one, so the check never did anything. libkindle is back to the 0.86 code. The black bar under an open keyboard is not fixed yet.

## 0.86.1: a black dock under the open keyboard is drawn from its picture (patch, not yet tried on a device)

- On a Kindle the dock under an open keyboard stayed black (with a few light patches) across other apps, until Home redrew everything. The picture in the framebuffer was black itself (read over SSH while it showed), so it is not the e-ink panel. Where the strip's dock rows are not a dock (the probe pixel is white where a dock has ink), libkindle now draws the plain dock from its picture and writes one line to the log ("dock rows of the strip are not a dock"). The cause in the strip is not found; the marks of the open app are missing until the strip is right again.

## 0.86: Pictures in EPUB books, dithered (not yet tried on a device)

- Reader: the pictures of an EPUB show in the text, on a line of their own, centred. On opening a book the Kindle takes each picture out of the EPUB and makes it small and dithered (`bin/imgdither`, a small C tool): fitted into the page (370 x 330), never enlarged, contrast stretched, then black and white by error diffusion. A 480 x 300 picture is about 18 KB. Covers made as an SVG with one image work too; bullets and rules under 24 pixels are left out; a picture it can't read shows its description in brackets.
- `PALM/Reader/pictures` holds 1 (black and white, the default), 4 (16 grays) or 0 (no pictures; the book is then converted again). There is no setting in the Reader for it yet.
- Opening a book takes longer the more pictures it has (the first time only: the small pictures stay in the book's cache).
- Tested: the converter on a test EPUB (Lua 5.1, busybox unzip, in the VM) and the page in the simulator. The ARM build of imgdither is not run yet (it needs only glibc 2.4).
- `tools/imgdither` holds the source (with PumpkinOS's copy of stb_image, public domain), `tools/build-imgdither.sh` builds it for the Kindle.

## 0.85: Power modes: dim, lock and Wi-Fi off while locked (not yet tried on a device)

- Settings ▸ Lock and power ▸ Power mode: Normal, Balanced, Saver, Maximum. A mode sets when the light dims, when the Kindle locks and whether Wi-Fi goes off while it is locked (docs/POWER.md). With no choice made nothing changes (Normal).
- The light dims after a pause (only when it is bright) and comes back at the first touch; locking while dimmed keeps the real level.
- Wi-Fi goes off while locked and back on at the unlock (`power.sh`); not while music plays or in a quiet hour.
- Measured: Wi-Fi costs 40 to 50 mA, the light 5 to 8 mA at level 12 and 35 mA at level 24, the rest about 16 mA.
- Needs the new libkindle, System and run.sh; dimming and Wi-Fi are tested only with stand-ins and in a measurement, Settings not yet seen in the simulator.

## 0.84.4: Wi-Fi on and off in the connection panel (patch, not yet tried on a device)

- Tap the signal in the title bar: next to "Bluetooth off" there is now a "Wi-Fi off" / "Wi-Fi on" button. Switching Wi-Fi off ends SSH too; the same button brings it back.
- Measured on the Kindle (screen on, 15 s each): Wi-Fi costs about 40 to 50 mA, the front light about 5 to 8 mA at level 12 and 35 mA at level 24, the rest about 16 mA. Wi-Fi is the biggest item; power modes (dim, lock, Wi-Fi off while locked) come next.

## 0.84.3: Mainhattan with pictures; Shelf knows that Unicode is installed (patch, not yet tried on a device)

- Mainhattan: the people of Frankfurt are drawn in 1 bit (a shark in a suit, a banker, the Ebbelwoi landlady, the wild parakeet, a football fan, a fair visitor). Each district has its host on the main screen with a line, the nine goods have icons, and tips, jobs and some price news come with a face. Made by `tools/mainhattan_art/gen_art.py` into `apps/Mainhattan/art.h`. The card dialog is bigger for it.
- Shelf: Unicode (a language plug-in, not an app) showed "Get" although it was installed. Shelf now also finds plug-ins; their button says "Active" because there is nothing to open.

## 0.84.2: Home and the apps use the full height when the dock starts closed; a Palm OS that hangs while closing is ended (patch, not yet tried on a device)

- Since 0.84 the dock starts closed, but Home and the other apps still started at the height they had with the keyboard area open, so only about half of the screen was used until the dock was opened and closed once. They now start at the full height the closed dock leaves.

- Installing 0.84.1 hung: Palm OS logged that it was stopping, but the process kept running at about 45 % CPU, so the update was never unpacked and the Kindle's own screen stayed paused. `run.sh` now starts Palm OS through `watch.sh`: when the log says "pit stopping" and the process is still there 20 seconds later, it is ended (a note goes to `kual.log`), and the update or the restart goes on. The cause of the hang itself is not found yet.

## 0.84.1: turning encryption on first saves the old settings files, encrypted (patch, not yet tried on a device)

- Encryption: before the old settings files (Mail, Phone, Mastodon, Claude, Home Assistant, the music player, News, the accounts folder) are overwritten, they are put into `pumpkin/before-encryption.enc`, encrypted with the same passphrase. It is an extra copy for the case that something does not work afterwards; delete it when you don't need it. See docs/ENCRYPTION.md.

## 0.84: Accounts hold all services and are encrypted with the device; the keyboard key opens and swaps; a faster dock; usage log (not yet tried on a device)

- Accounts: Mail, Phone, Mastodon, Claude, Home Assistant, the music player (MPD) and News are accounts of the Accounts app now (`accounts/`, mode 600), not separate files in `/mnt/us`. The helpers take over the old files the first time they run. A Mail setup that was never finished (no password) is taken over too, without a password; Mail asks for it again.
- Encryption: turning it on first takes over those old files as accounts, seals the vault, checks it, and only then overwrites and deletes the old files. Everything the services need is inside the encrypted data. Not covered: Wi-Fi and Bluetooth keys of the Kindle itself, books and music on the drive, the helper logs.
- Dock keyboard key: one tap opens the keyboard when it is closed (no need for the arrow). While a keyboard is open the key shows the touchpad, a tap goes back to Graffiti. The last choice is kept (`PALM/inputpref`). The dock starts closed at boot and no longer flashes up first.
- Dock drawing: the strip is drawn in runs of one gray level, about five times faster in the simulator (full strip 21.6 ms to 4.0 ms), the same picture.
- E-ink refresh: the thresholds are named settings in `libkindle.c` (`REFRESH_OVERLAP_MS`, `DU_MAX_DIVISOR` and more). While you type, the text above the keyboard is drawn fast and cleaned once after a pause (the empty file `PALM/typeslow` switches that off). Judged only on the panel, not seen yet.
- Usage log: which app was in front (`PALM/Usage/apps.log`) and where you read (`reading.log`), only on the device; the empty file `PALM/Usage/off` stops it. See docs/USAGE.md.
- KUAL: the entry is called "PumpkinOS" (it was "Palm OS").

## 0.83.2: Date Book redraws the whole day when you switch by hand; the News helper knows podcast episodes (patch, not yet tried on a device)

- Date Book, day view: when you change the day (the arrows, a weekday letter, a date picked), the table of events is now cleared and drawn again as a whole, so nothing of the last day's items can stay on the screen. Before, only the rows marked as changed were redrawn. The midnight change of 0.83.1 loads the whole view again anyway. Checked in the simulator (switching days works; the simulator has no events to show, so the redraw of items itself is not seen there)
- News helper (`rss.sh`): for plain feeds it now recognizes episodes with an audio file (`has_audio`), and a request `audio <id>` downloads one into `Music/Podcasts/<feed>/` on the Kindle, where the Music app finds it. The News app has no button for it yet, so nothing changes on the screen. Tested with a local test feed

## 0.83.1: Date Book shows the new day after midnight (patch, not yet tried on a device)

- Date Book kept showing yesterday when the Kindle stayed on past midnight, in the day view and in the agenda. It now wakes once a minute and, when the day has changed, loads the open view again for the new day (day, week, month and agenda). If you were looking at today, the date moves on with it; another day you had opened stays. A dialog on top is left alone until it is closed
- Checked in the simulator with the start day set to the day before: the day view changed from 15 to 16 Dec after about a minute. The wake-up each minute only compares two dates, so the screen is not refreshed otherwise. Not tried on a device, and not at a real midnight

## 0.83: Accounts: several services, and you choose what each is used for (not yet tried on a device)

- New app **Accounts** (Shelf, Cloud): add Nextcloud, a CalDAV server (Fastmail, iCloud, Radicale and others), WebDAV, S3 storage, Wallabag or a Kaivou library. One sign-in form for all of them; the Kindle then asks the server what it offers (calendar, contacts, files, notes, Deck) and you tick what the account is used for
- Accounts are files in `/mnt/us/accounts/<name>.conf`, mode 600, outside the `pumpkin` folder. A use (calendar, files and so on) belongs to one account at a time, so adding a second account moves the uses you give it. Your existing `sync.conf` or `nextcloud.conf` becomes the first account, named Nextcloud, with all its uses on; the old file stays where it is
- The calendar sync (Date Book) now also works with a CalDAV server that is not Nextcloud: the address of the calendars is found when the account is added (from the server's `.well-known` address or what the server says about the user). Address Book still needs Nextcloud; other servers' contacts are not offered yet. The sync and the Music helper look up the account used for their purpose at every sync
- With encrypted data the accounts folder goes into the encrypted archive too, and the plain folder is removed when encryption is turned on
- S3 uses curl's own request signing (`--aws-sigv4`), nothing is added to the package. The Wallabag and Kaivou entries are stored for the parts that will use them; nothing reads them yet
- Tested against a fake server with a made-up user (`tools/accounts_fake_server.py`, `tools/accounts_helper_test.sh`: Nextcloud, CalDAV discovery, WebDAV, S3 signed and unsigned, wrong password, no answer, a password with quotes, uses moving between accounts, no password in the log) and `tools/accounts_test.sh` for the files, with the shell of the Mac and the Kindle's BusyBox. The app was run in the simulator (list, service choice, sign-in, detail, an error message). Not tried on a device, and no real server was used. Typing in the fields is not covered by the simulator test

## 0.82.4: The account file is called sync.conf; an older nextcloud.conf is taken over (patch, not yet tried on a device)

- The sync helpers keep the account in `/mnt/us/sync.conf` (`SYNC_KIND`, `SYNC_URL`, `SYNC_USER`, `SYNC_PASS`) instead of `nextcloud.conf`, so the same file can later serve other servers (any CalDAV/CardDAV server, WebDAV, S3). Nothing changes for you
- At the first start without a `sync.conf`, an existing `nextcloud.conf` is copied to it. The copy is checked (same server, user and password) before it is put in place, has mode 600, and the old file is left as it is. If `sync.conf` is missing the old file is still read, so going back to an older version keeps working
- With encrypted data the account file still has its old name inside the encrypted archive, so older versions can open it; the plain copies of both names are removed when encryption is turned on
- Tested with made-up accounts in a script (`tools/syncconf_test.sh`: no file, old file only, both, a file from the vault, a broken file, running twice), with the shell of the Mac and the Kindle's BusyBox. The migration has not run on the Kindle yet and your own `nextcloud.conf` was not touched

## 0.82.3: Ride redraws the map less often (patch, not yet tried on a device)

- Ride, map view: the map slides with every position and is the biggest part of the screen, so each slide was a large refresh, in dark mode one that soon turned into a flash. The map is now redrawn at most every 12 seconds; between, the numbers (distance, progress, the cells) are redrawn over the map as it was, at most every 5 seconds and only when they moved a step. A new turn, a message or a tap still shows at once. In the simulator, with a route that slides every 2 seconds, the map was redrawn twice in 30 seconds instead of every time
- Why 0.82.1 was not enough: it only throttled the numbers; the sliding map came on top of them. The values 12 and 5 seconds are my guess; if the map feels too slow tell me

## 0.82.2: News: short names for Hacker News, Lobsters and Reddit; groundwork for new apps (patch, not yet tried on a device)

- News > Add a feed: type `hn`, `hn/best`, `hn/newest`, `lobsters` or `r/<subreddit>` instead of an address. The helper turns the short name into the real feed address and now sends a browser-like name to the server, since Reddit turns plain curl away. Hacker News and Lobsters answered and read correctly in a test on the Mac; Reddit answered "too many requests" and was not read yet
- Groundwork for new apps (nothing visible): `pumpkin/lib/json.lua`, a small JSON reader and writer for helper scripts (tested on Lua 5.1); `apps/Template`, a starting app; `docs/NEW-APP.md`, the steps from copy to release

## 0.82.1: Ride refreshes the screen less often (patch, not yet tried on a device)

- Ride: the numbers that tick along while you ride (the distance, the progress, the kilometres left, the dot and lines of the map) are redrawn when they have moved a step (the distance by 50, 20 or 10 m, the progress by 5 %) and at most every 3 seconds; a new turn, a message or another screen still shows at once. In the simulator with a ride of ten updates, the panel was refreshed 8 times instead of 17
- Only the changed numbers were ever refreshed before, not the top or the bottom; the cause was how often they changed, not how much

## 0.82: Ride: the new Velin Ride, with SOS, places, bike docks and night mode (not yet tried on a device)

- Ride is now the Palm OS side of Velin Ride as velin-nav has it (copied in with its sync script; the code there is the master): a bar over the display with SOS, Voice and Setup, the emergency screens (countdown, sent, not sent, no contact), the street name next to the turn, places and questions about places, a Ready screen like the reader's, bike docks and place badges on the map and under the arrow with "Go" for the best dock, a climb strip, night mode, a music list and a settings page
- The street map has three levels (all streets, main streets, none): tap the map
- Ride needs this version: its helper (`ride.sh`, `ride.lua`, `ride/navstate.lua`) is newer; the emoji table of 0.80 is kept in `ride.lua`
- Only the simulator with example data has been tried; SOS was not triggered, nothing was sent
- Mail has its own icon, an envelope; it used the Mastodon speech bubble before

## 0.81.4: Start without KUAL, for Véra (patch, not tried on a Véra Kindle)

- Jailbreaks such as Véra do not bring KUAL. `pumpkin/scriptlets` has `PalmOS.sh`, `PalmOS-Stop.sh` and `PalmOS-Free.sh`: copy them into the Kindle's `documents` folder and they show up in the library like books, to start and stop Palm OS. The KUAL menu is unchanged; nobody has tried this on a Véra Kindle yet, `kual.log` says what went wrong
- README: how to start Palm OS without KUAL, and a link to the film on YouTube

## 0.81.3: Unicode: readable size, emoji as small pictures; Mail: long lines no longer eat the rest (patch, not yet tried on a device)

- Unicode: the Cyrillic, Greek and other Unscii letters were 8 pixels high next to the Kindle's text and sat above the line (Š, Ł, İ looked broken); they are now drawn twice as large and on the same line
- Unicode: an emoji page with 13 small pictures (smile, grin, wink, sad, heart, thumbs up and down, fire, star, sun, check, cross, mail); Mail shows them for the matching emoji, other emoji still become short text such as (plane) or are left out
- Mail: a line with no place to break (Chinese without spaces, a long address) used to stop the message there, so everything after it was missing; it is now cut where the line is full, and never inside a UTF-8 character; lines of up to 70 CJK characters are drawn whole
- Mail: emoji in the subject and the header lines are mapped like those in the text (they showed "?")
- Chinese, Japanese and Korean still show "?": they need the Unifont pages (see docs/SCRIPTS.md)

## 0.81.2: Mail: Archive all in the Done list, and a choice of archive folder (patch, not yet tried on a device)

- Mail: the Done list in Triage has "Archive all": every done mail goes to the archive folder in one request. Menu > Archive... turns on "Done archives the mail" (off at first) and lets you pick the folder from the server's own list; "automatic" uses the folder the server marks as archive (Gmail: All Mail)
- Mail: delete uses the server's own Trash folder (Gmail: [Gmail]/Trash)

## 0.81.1: Mail: Later is the follow-up flag on the server (patch, not yet tried on a device)

- Mail: Later in Triage sets the flag (the star in Thunderbird and Gmail, the follow-up flag in Outlook and Apple Mail) on the mail server, so it shows on your other devices too, and the Later list also shows what you flagged elsewhere; Done removes the flag and marks the mail read (Done itself stays on the Kindle)

## 0.81: Mail: invitations go into Date Book, HTML mail with headings, lists and quotes (not yet tried on a device)

- Mail: a mail with an invitation (.ics) shows a card with the title, time, place and what Date Book already has then; "Add to Date Book" puts it in (with a simple repeat), and the Nextcloud sync sends it on. UTC times are shown in your time zone
- Mail: long names and subjects are cut with "..." instead of running under the buttons
- Mail: HTML mail keeps some structure: headings and table headers in bold, lists with bullets or numbers, quotes with ">", table cells separated by "|", a picture shows its description in brackets

## 0.80: Emoji as letters and symbols in Mail, Wiki, Mastodon, Reader, Departures and Ride (not yet tried on a device)

- An emoji used to turn into "?" or vanish. The usual ones now show as short text: :) :D ;) :( <3 +1 (fire) (check) (sun) and so on, flags as the two letters of the country; the rest is left out. Same table for all (emoji.lua, emoji.awk); see docs/SCRIPTS.md

## 0.79: Mail picks recipients from Address Book; the Unicode plug-in, first step to other scripts (not yet tried on a device)

- Mail: the "To:" button opens your Address Book contacts that have an e-mail address; a tap adds it
- New: Unicode, a language plug-in (Shelf, Tools). Apps that ask for it read their text as UTF-8; Cyrillic, Greek and some more blocks are drawn. Mail uses it when it is installed. Chinese, Japanese and Korean are not in it yet; see docs/SCRIPTS.md

## 0.78: Mail: a new app for Shelf, with Inbox, People and Triage (not yet tried on a device)

- Mail: IMAP and SMTP mail with any provider (Fastmail, iCloud, Gmail, GMX, Yahoo or your own server); Inbox, People and Triage are three views of the same mail, chosen at the top right; read, reply, write, Sent and Drafts, search, Later and Done. Install it from Shelf; see docs/MAIL.md
- The system starts mail.sh, the helper behind Mail: it keeps the password in /mnt/us/mail.netrc (mode 600), never in Palm OS and never on a command line

## 0.77: Settings in groups, World time in Clock (not yet tried on a device)

- Settings: the long list is now three groups, Display, Home and dock, and Lock and power, each with a line of what is set; a group opens its own short page and Done goes back
- Clock: World time next to the alarm: your city and five more with the time, the difference in hours and today or tomorrow; tap a row to pick another of 29 cities, summer time is built in for Europe, the USA, Sydney and New Zealand

## 0.76: Knowledge: memos, books, kept articles and the country are nodes of the graph (not yet tried on a device)

- Knowledge: the items of other apps are nodes of the graph now: each memo, each book or article with passages you marked, each kept Wiki article (with what Wiki says is related to it) and the Travel country. They are the squares; a note and an item are joined when one names the other's title, so a memo that names three notes ties them together.
- Knowledge: tap any node to bring it to the middle, one or two steps around it; Open shows the note, or opens the app of the item. ELSEWHERE on a note lists every item that is joined to it. Update it in Shelf.

## 0.75: Knowledge: ELSEWHERE shows where a note's title is in other apps (not yet tried on a device)

- Knowledge: a note page has a new ELSEWHERE list: the kept Wiki article with the same title, the Highlights book with that title (and how many passages are marked), the Travel country, and every memo that mentions it. A tap opens that app. The graph draws them as squares next to the round notes, labelled with the app; a tap on a square opens the app. This is an update of the Knowledge app on the Shelf (Shelf shows Update).

## 0.74: Address Book: a web address in a note travels as the contact's website (not yet tried on a device)

- Address Book, Beam: words in a contact's note that start with http:// or https:// are written into the vCard QR code as URL lines, so a phone offers them as the person's website; the rest of the note stays a note. Before, the address was only note text inside the code.

## 0.73: System, Update: "What's new" has a page of its own (not yet tried on a device)

- System, Update: when an update is on offer, "What's new" is a row that opens a page with every note of the new version, word-wrapped. Since System and Settings were merged (0.70) the notes no longer fitted between the rows, so only the heading was shown; the notes may now be up to 420 characters long.

## 0.72: four new lock pictures about bikes, plants and the planet (not yet tried on a device)

- Lock picture: four more patterns, drawn by the Kindle itself like the others: Critical Mass (rows of bikes from the side), Plant-based (a sprout with a fork on top), One planet (a half-dark disc with an orbit and a "you are here" ring) and Crossing (cars on one side of an intersection, bikes on the other)
- System, Settings: the Lock picture list now has 16 patterns plus Off and Daily; Daily goes through all 16; the list rows are a little narrower to fit

## 0.71: Wi-Fi: switching networks tries to join the one you tap, forgetting is left to Kindle OS (not yet tried on a device)

- System, Wi-Fi: tapping a saved network used `ensureConnection`, which does nothing while the Kindle is connected to any network, so switching only worked from the Kindle's own screen; it now asks the Wi-Fi service to connect to that network by name (`cmConnect`) and falls back to the old call (to be tried on a device)
- System, Wi-Fi: the x button no longer forgets a network. The Kindle's Wi-Fi service numbers its saved networks differently from `wpa_cli`, and the number sent was never accepted; one test removed a different network than the one chosen. The button now says how to forget a network in Kindle OS (Settings, Wi-Fi, tap the network, Forget)

## 0.70: System and Settings in one place, values you choose from a list (not yet tried on a device)

- System: a switch at the top right ("System" or "Settings", with a small triangle) opens a list of the two; Exit to Kindle moved to the bottom, where the thumb is
- Settings: the values with a choice (Home screen, Night stand, Lock after, Quiet hour, Lock picture, Keyboard) open a list of all their entries instead of going to the next one with every tap; the rows are a little tighter, so Done no longer covers the last one
- Reader and Wiki: while words are marked, a text line that would run into the Start and End row is left out, so no line is cut in half (seen on the Kindle)

## 0.69: turning a page of Home icons costs a fraction (not yet tried on a device)

- Home drew each icon by opening its application's database again, on every draw; the icons are now read once and kept in memory (`scanApps` forgets them when the list of apps is read again). Measured on the Kindle before the change: ten page turns of icons took 2,193 CPU ticks (the CPU was close to full for 24 seconds), against about 520 for ten text pages in Wiki
- In the simulator the last draw of Home took 3 instead of 6 timer ticks; the device, where opening a database reads the flash, should gain more

## 0.68: quieter in the background (not yet tried on a device)

- Reader, Wiki, Travel: a quick, long, flat swipe (within 0.4 s, about a third of the width) turns the page, in Travel it goes to the next or previous phrase; holding or a slower drag still marks words, so swiping and highlighting no longer collide (the timing was only tried in the simulator)
- Claude, Phone, Audio, Alarm, Quiet hour and the MPD remote helpers, and the battery, network and power-saving loops in `run.sh`, wait with `pause` (no program started every second or two), like the other helpers since 0.61
- `PALM/net` is written only when something it shows changed (the byte counters count only while the connection panel is open), not every 20 seconds
- Closing a database that was only read no longer rewrites its index file (the Lock app reads the Date Book each minute; PumpkinOS patch in `storage.c`)
- When Palm OS ends, `run.sh` now also stops the MPD remote and Claude helpers (they were left running); playing music is not touched

## 0.67: highlighting reaches the thumb, the book list survives an empty scan, libpumpkin uses NEON (not yet tried on a device)

- Reader and Wiki: the Start and End arrows for a highlight are now a row above the Highlight, Copy and Cancel buttons, in reach of the thumb, not in the title
- Highlighting by dragging: a pen-down anywhere in the text block starts it (the nearest line counts), and the moves that piled up during a slow e-ink redraw are taken in one go, so the pen-up is not lost
- Reader: a book scan that finds no files at all keeps the old list and says so in `books.log`, instead of emptying it and answering "the book is gone"
- `libpumpkin.so` is built for this Kindle's Cortex-A53 (NEON, VFPv4) on top of the faster text drawing; one hand-run of the Wiki test took 520 CPU ticks (12 busy seconds) against 718 (23) without NEON

## 0.66: text is drawn about six times cheaper (not yet tried on other Kindles)

- A glyph (1 bit, text, paint mode) is now drawn into the 16 bit window in one pass, with one dirty rectangle, instead of pixel by pixel through the whole bitmap API (`BmpBlitText1to16` in the PumpkinOS patch); other drawing is unchanged
- Measured on the Kindle: opening a Wiki article and turning 10 pages forward and back took 726 CPU ticks (24 busy seconds) instead of about 4,500 (77 busy seconds), one run each, done by hand
- Six simulator screens (Knowledge, Wiki, Travel) are pixel-identical to before

## 0.65: Wi-Fi sharing, and forgetting a network uses the Kindle's own call (not yet tried on a device)

- System > Wi-Fi > Share: start and stop the kindle-repeater KUAL extension (if installed) from Palm OS, pick the band, see the hotspot name, password, router, devices, and scan a QR code to join (docs/SHARING.md)
- Forgetting a Wi-Fi network now calls the Kindle's own `deleteProfile` first, then `wpa_cli remove_network` as a backstop; only tested with fakes so far

## 0.64: forget saved Wi-Fi networks (not yet tried on a device)

- System > Wi-Fi: an "x" beside each saved network takes it out of the Kindle's list, after asking (every entry with that name, its password with it); useful when the Kindle keeps joining a network you don't want instead of your hotspot
- It uses `wpa_cli remove_network` and `save_config`. Whether the Kindle's own Wi-Fi service keeps the network off its list afterwards is not checked: tested with a fake `wpa_cli` only. If a forgotten network comes back, tell me

## 0.63: Wiki and Highlights keep notes in Knowledge (not yet tried on a device)

- Wiki: a "Note" button on an article saves a note in Knowledge with its title, where it is from and its first paragraph; an existing note with that title is left alone ("Remove" is now "Del" to make room)
- Highlights: a "Note" button on a book saves its highlights, and on a word the sentences it was looked up in, as a note in Knowledge
- Any app can do the same: a note is a text file in PALM/Knowledge, and [[Title]] in a note links to another

## 0.62: a locked Kindle is quieter (not yet tried on a device)

- While the screen is locked, the helpers that only answer the apps (Reader, Wiki, Mastodon, News, Highlights, Shelf, Wi-Fi) hold after their wait and carry on within 3 seconds of unlocking; USB, alarm, power, weather, Departures, Home Control and Ride keep running
- The connection check (ping) is skipped while locked, unless the Wi-Fi page is open or the link changes; the last answer stands
- Tested with a locked and unlocked flag file in busybox and dash; the battery gain on the Kindle is not measured

## 0.61: helpers wait without starting programs (not yet tried on a device)

- The USB watcher no longer starts 15 to 20 programs a second: it reads the power files with the shell's own `read`, asks powerd every fifth look only and writes its status when the cable changes or every half minute
- Eleven helpers (Reader, Wiki, Home Control, Mastodon, News, Highlights, Departures, Ride, Shelf, Wi-Fi, USB) wait with a timed read (`pause.sh`) instead of starting `sleep` every second or two; a shell without `read -t` falls back to `sleep`
- Measured in a VM only: about three program starts in eight seconds while the USB watcher idles; the battery gain on the Kindle is not measured

## 0.60: Knowledge, notes that link to each other

- New in Shelf: Knowledge keeps notes as text files, follows [[Title]] links in both directions and draws a note with its neighbours as a graph (not yet tried on a device)

## 0.59: Travel picks the trip days in a calendar

- Travel: Leave and Back open the system calendar instead of asking for typed text; the x beside a date clears it (not yet tried on a device)

## 0.58: Four office lock pictures

- Settings: Lock picture has four more patterns from the office, Cascade (windows on top of each other), Sticky notes, Spreadsheet and Helper (a paperclip with eyes and a speech bubble), so twelve in all (not yet tried on a device)

## 0.57: Travel plans a trip

- Travel: Trip keeps the day you leave and come back, counts down to it and holds a packing list you tick off, with the plug adapter for the country already on it (not yet tried on a device)

## 0.56: Calculator, Clock, Note Pad, Emergency, Graffiti and Reader come with the package, KUAL can stop the Kindle UI

- Calculator, Clock, Note Pad, Emergency pass, Graffiti and Reader are installed once with the package and can be removed in Shelf like any other app; a removed app stays removed after updates, and Shelf still has it to install again (not yet tried on a device)
- KUAL: a second entry, Start Palm OS, stop Kindle UI (frees memory), stops the Kindle framework instead of freezing it and starts it again when Palm OS ends, which takes about half a minute; if it can't be stopped it is frozen as before (not yet tried on a device)

## 0.55: Quiet hour switches Wi-Fi off for a while

- Settings: Quiet hour, Wi-Fi off (30, 60 or 120 minutes) switches Wi-Fi off and back on when the time is up; while it is off, SSH and the sync, weather, departures and Wiki helpers wait (not yet tried on a device)

## 0.54: Lock pictures, eight patterns the Kindle draws itself

- Settings: Lock picture picks Waves, Rings, Equalizer, Dots, Spiral, Ridges, Rays or Grid for the lock screen, or a different one each day (Off keeps the usual lock screen with weather and events); a white strip at the bottom keeps the date, time, Unlock, SOS and Turn

## 0.53: Monitor measures the Wi-Fi level in the places where you sit

- Monitor: Sensors has a Signal page: the Wi-Fi level in dBm with a bar, and a list of your places; tap one where you are and the Kindle measures about 10 seconds, the best place gets a star (update Monitor in Shelf; the middle tab "This Kindle" is now called "Kindle")

## 0.52: Wiki shows which kept articles belong together

- Wiki: Links lists the kept articles that share a category with the one you read or link to it (update Wiki in Shelf; read an article again to give it links)

## 0.51: Graffiti opens the Graffiti pad, strokes that slip out of the pad still count

- Graffiti (Shelf) opens the Graffiti pad and not the keyboard you used last (update it in Shelf)
- A Graffiti stroke that starts in the pad and slips out of it keeps going from the pad's edge, and lifting the pen outside the pad ends it

## 0.50: Sensors in Monitor, a Settings button in the connections panel

- Monitor: Sensors, with temperatures and battery values, the battery over a week, and which parts this Kindle reports (update Monitor in Shelf)
- The connections panel has a Settings button that opens System

## 0.49: Three more start screens, a calmer dock, bigger text

- Home can look different: System > Settings > Home screen (daily sheet, write line, Kiez; the classic grid stays)
- The dock key of what is open stays filled black
- The dock has its old width again (System > Settings > Dock buttons > Width for the full screen)
- System > Settings > Bold text makes the system fonts bold
- Reader and Wiki: "Aa" switches between three text sizes (update them in Shelf)

## 0.48: Light and sound behind the sun, a dock across the whole screen

- The dock spans the screen, with six large icons
- Tap the sun: front light, volume and Kindle or own Bluetooth, in one place
- Music and System no longer have their own volume controls (update Music in Shelf)

## 0.47: Highlight by dragging, categories at the top right, greyed arrows

- Reader and Wiki: drag to highlight exactly what you want, stretch or shorten it with Start and End (update them in Shelf)
- Shelf: the category is picked at the top right; arrows with nothing further are grey
- Velin: the streets show on the way (update Ride in Shelf)

## 0.46: Shelf reads several sources, Velin from its own repository

- Shelf can read more than one source; yours go in pumpkin/shelf.conf (docs/SHELF-SOURCES.md)
- Velin, the bike display (the Ride app), comes from its own repository: a street map on the way and My bike
- After this update, update Ride in Shelf (Shelf itself comes with the update)

## 0.45: no way home while travelling, Nextcloud with a sync button like the old Palms

- Departures: while you travel, neither the way to work nor home is suggested (update it in Shelf too)
- Nextcloud: a new screen with one big button with two arrows, a Sync / Set up switch, What to sync, Log and Help (update it in Shelf)

## 0.44: updates on top in Shelf

- Shelf shows app updates in a box on top, with Update all; an updated app leaves the box
- Tap an app in Shelf to see what is new in it
- An app that needs a newer system says so and leads to System

## 0.43: Monitor

- Monitor: how busy your Kindle is, now and over the last week, and which processes cause it (get it in Shelf)
- Palm OS notes CPU, memory, battery and the app in front once a minute, on the Kindle only

## 0.42: Reader

- Reader: read the TXT, HTML and EPUB books on your Kindle where they are (get it in Shelf)
- It picks up where you or KOReader left off and changes neither the books nor KOReader's notes
- Fixes Departures, Wiki and Ride when encryption is on

## 0.41: mount the drive from Palm OS, addresses in Departures

- Plug in a cable and Palm OS asks whether to mount the drive; it starts again by itself afterwards
- If Palm OS does not come back, start it from KUAL
- Departures: keeping an address now saves its nearest stop (update it in Shelf)
- Departures: each address is listed once

## 0.40: Ride, highlighting, connection details

- Ride: a bike display for RideLink on your phone (get it in Shelf)
- Hold a sentence in Wiki to highlight it (update Wiki and Highlights in Shelf)
- Departures: tap a connection for changes, platforms and stops; Search button (update it in Shelf)
- Departures: no way to work suggested while you travel

## 0.39: Wi-Fi in System, Lock after, typing on touch

- System > Wi-Fi: see the network and address, switch saved networks
- Lock after 1 to 30 minutes (System > Settings)
- Keys type as you touch them; writing draws no line
- Other screen widths: the dock is scaled, not cut

## 0.38.13: fixes Palm OS not starting after 0.38.12

- The screen driver from 0.38.11 is back (0.38.12's crashed at start)

## 0.38.12: writing and typing keep up better

- Graffiti: the ink follows your finger; keyboard: a key is redrawn once. New screen driver: if Palm OS does not start, put the old bin/libkindle.so back over USB

## 0.38.11: the current song on the lock screen and Home

- Lock screen: what plays, with Pause or Play (no PIN needed); Home: tap the song line to open Music

## 0.38.10: choose what the dock buttons open

- System > Settings > Dock buttons: any app on each of the four buttons; they keep their pictures for now

## 0.38.9: sound presets for Music

- Music: Sound: Flat, Bass, Treble or Voice in the source menu (update Music from Shelf too)

## 0.38.8: Highlights, and Home is quicker

- New in Shelf: Highlights, what you marked in books on this Kindle and the words you looked up (only read)
- Home appears right away; your changes go to Nextcloud a moment later

## 0.38.7: Phone can do HD voice

- Phone: G.722 (HD voice), when the server and the other phone allow it too. Phone downloads its new program once (1.9 MB)
- Phone: with the Bluetooth headset's microphone, calls stay telephone quality

## 0.38.6: Phone says why a call failed

- Phone: a call that doesn't get through shows the reason on the main screen for a minute, such as "number not found (404)"
- Phone: "connecting" says what's wrong after 45 seconds at the latest
- Phone: for a provider with TLS but no encrypted audio, end the Proxy with `;srtp`
- Phone: less stuttering in longer calls (Wi-Fi stays awake during a call, more incoming audio is held)
- Phone: "Calling" no longer goes on for ever: it gives up after 40 seconds without ringing, 90 when nobody answers

## 0.38.5: Phone can use TLS

- Phone: put `tls` or `tls:server:port` in the Proxy field for an encrypted login and encrypted audio (SRTP). New and not yet tried with a real provider.
- Phone: if the server can't be reached or its certificate is refused, the screen says so instead of staying on "registering".

## 0.38.4: Phone gets past a stuck old process
- **Phone** no longer says "the phone stopped" when an older, frozen phone process still holds the port: it is closed first
- If the phone does stop, the screen says why

## 0.38.3: Phone, Music and Nextcloud can update again
- Leftover test copies of Phone, Music and Nextcloud are removed, which kept bringing the old versions back. To get the new Phone: Shelf, tap its row, Remove, then Get

## 0.38.2: Music stops with Palm OS, Phone account on one screen
- **Music** no longer keeps playing when Palm OS restarts or ends
- **Phone**: the account is one screen, filled in again next time; the password is hidden, with Show (update Phone in Shelf)

## 0.38.1: Phone hangs up
- **Phone**: hanging up works. The sound is read from the start, so the phone no longer stands still when a call is answered
- Departures and Wiki name the project's address in their requests, as the services ask

## 0.38: Departures, emergency pass, travel card and Wiki
- **Emergency pass** (Shelf): opened from the lock screen or the PIN pad, with QR codes to call; you tick what shows
- **Travel** (Shelf): emergency number, plug, voltage, money, phrases and your own notes for 37 countries, offline
- **Wiki** (Shelf): Wikipedia and the Wikivoyage travel guide, kept for reading offline
- **Departures** (Shelf): trains and buses from where you are, places with labels, calendar, map, offline
- **System > Settings** collects what was in Home's menu, with the choice of the Bluetooth the sound goes over
- **Music**: favorites, "Up next", and sound over our own Bluetooth stack when built (tools/btmic)
- Keyboard: a number row on top; hold a letter for its variants (u: ü ù ú û), hold space to change the layout
- Night stand: the lock screen sideways (Settings, or the Turn button next to Unlock)
- Home: the title bar icon shows Bluetooth and Wi-Fi together; its panel says in plain words what is connected and turns Bluetooth on and off. The Wi-Fi signal no longer reads as zero on drivers that report it unsigned
- Own Bluetooth stack: the headset's play, pause and skip buttons work, and the stream pauses when nothing plays
- Nextcloud: the app lists what the last sync could not fetch; the address book folder is no longer asked for as an address book (HTTP 404)
- Sound: music, radio and the alarm go over our own Bluetooth stack, the Kindle's own as the fallback
- Nextcloud: a single failed step no longer shows "sync error"
- Clock: an alarm (daily or Monday to Friday): front light and Bluetooth speaker, gently; your speakers in order
- Lock screen: **Power saving** (Home menu): the Kindle sleeps while locked; no clock and no Unlock button, the power button unlocks
- Bluetooth headset microphone (experimental) and a first music player on our own stack (`tools/btmic`), Claude looks things up and hands work over

## 0.37.1: Play all goes deep
- Music: Play all plays every song in this folder and in all the folders inside it, folder by folder (Nextcloud and Offline, up to 1000 songs)

## 0.37: Claude, for real
- Claude (Shelf) talks to the Claude bridge on your computer (bridge/ in the project: python3 install.py on the Mac)
- Chat: write to Claude and read the answer as it grows, from Claude Code on your computer, with your sign-in
- Sessions: your Claude Code sessions live, through Claude Code's hooks; Away from the desk sends permission requests to the Kindle to Allow or Deny
- The app has the new look (title tab, round buttons, tabs at the bottom)

## 0.36: the connection in the title bar
- Home shows the Wi-Fi signal left of the battery: bars, with a little wave when the internet answers, ! without internet, x with Wi-Fi off
- Tap it for the Connection panel: an old desktop modem whose lights follow the Kindle (HS AA CD OH RD SD TR MR), with network, signal, address, answer time, traffic and what listens (SSH, Phone)
- With headphones on, opening it plays a dial-up handshake. Tap anywhere to hang up

## 0.35.4: Music reads tags
- Songs show their title and artist from their tags (ID3, Vorbis comments, MP4) instead of the file name, in the lists and in the player line
- Tags are read in the background when you open a folder, and remembered; Nextcloud songs need only their first 256 KB for it
- Offline songs show their length

## 0.35.3: Phone sees the sign-in
- Phone shows "ready" once the SIP server accepted the sign-in (it stayed at "connecting..." although linphone.org had said yes, over TLS)

## 0.35.2: no more smudged fields while typing
- While a key is held down, only the keyboard and Graffiti area use the fast black-and-white refresh; the text you type appears in clean quality, without bars or smudges
- The cursor no longer blinks: it hides while you type and comes back, steady, after a short pause (less refreshing, less ghosting, less battery)

## 0.35.1: Shelf shows the download on the button
- Deck (update in Shelf): a card's description is drawn as Markdown: headings, bold, lists, numbered lists, quotes, links, code; check boxes tick with a tap and are saved at once. Edit shows the text to type
- Get and Update turn into a circle that fills up while the app downloads, right where you tapped
- Shelf looks at the repository every time it opens (the list from last time shows first), with "checking..." in the title

## 0.35: Phone (experimental)
- New in Shelf (Cloud): Phone, SIP calls with your Fritz!Box or provider. You hear over Bluetooth; you speak with a USB-C headset, if your Kindle's port works as host. See docs/PHONE.md

## 0.34.2: natural sound
- Music and sounds play at 48 kHz, the rate the Kindle's Bluetooth audio uses: before, everything came out a little too fast and too high

## 0.34.1: volume that works
- Music and System > Sounds set the Kindle's own volume now: it changes at once, without restarting the song, for everything that plays over Bluetooth

## 0.34: music folders and playlists
- Music: choose your music folders in Nextcloud (Folders…), play and keep playlists (.m3u) offline, Sync now fetches what is new in what you keep. Update Music in Shelf
- Nextcloud is a Shelf app now (Cloud): the package is smaller, and Home's setup list gets it for you. Kindles that have it keep it

## 0.33: sound over Bluetooth
- Music plays internet radio, your music from Nextcloud and copies kept on the Kindle, over Bluetooth headphones or a speaker (get the new Music in Shelf). See docs/AUDIO.md
- System: Bluetooth (connect, add and pair, forget), Sounds (volume, which events, quiet hours) and KOReader's SSH server on and off
- System sounds: a chime, the Clock timer, the start of Palm OS, a pop after a Nextcloud sync that brought changes

## 0.32: Mastodon
- New in Shelf (Cloud): Mastodon. Home timeline and mentions, a post in full, fav, boost, reply and short posts. Sign in with a QR code on your phone; the token stays in mastodon.conf, outside Palm OS. See docs/MASTODON.md

## 0.31.1: less flicker on a changing line
- A small change (a status line, a counter, a sync message) is refreshed in the text waveform, without flashing the line each time
- A refresh over one that is still running waits for it, so the old text no longer shows through the new one

## 0.31: your own Palm apps
- Put .prc and .pdb files in the new palm folder on the Kindle's USB drive and tap USB in Shelf: they are installed at once, no restart. See docs/APPS.md

## 0.30.4: updates from Shelf work at once
- An app updated in Shelf keeps its icon in Home and starts right away, the new version, without restarting Palm OS (Home looks at the apps again when you come back; each version of an app's library is loaded under its own name)

## 0.30.3: Shelf finds updates for every app
- Shelf offers Update also for apps that came with an earlier base package (Deck, for one): it compares when the store's file changed with when the app was put on the Kindle

## Deck: columns and a list
- Deck shows the lists as columns, two at a time, cards as boxes with their whole title and due date; ‹ › pages across. "+ n more" or a column heading opens that list in the list view
- The list view (button List / Columns) shows every list under its heading with the count; tap a heading to fold it
- The card form uses the whole width and height

## Games in Shelf
- FreeCell: the classic numbered deals, tap a card and then where it goes, safe cards go up by themselves, undo
- Mainhattan: jobs on the way (deliver goods to a district by a day; take, haggle or turn down), a reputation of five stars that makes checks rarer and pays better, and tips that are right two times in three. A game started before starts again
- Nonogram: a new 10 x 10 picture every morning (a year of them, each solvable without guessing), fill and mark, drag across a row, a streak

## 0.30.2: Deck with tabs
- Deck (in Shelf) shows a board's lists as tabs with their card counts, one list at a time with every card, paged with the arrows or the hard buttons; New adds to the list shown

## 0.30.1: calmer sync status
- Home and the lock screen say "synced" when at least nine in ten sync steps worked; the few that failed are retried next time and named in the Nextcloud app and ncsync.log

## 0.30: the keyboard as designed
- The keyboard is taller and spans the full width, as in the design: bigger keys, Inter, a black Return key
- Forms make room for it: Memo keeps its Done and Details buttons above the keyboard

## 0.29: calmer e-ink, update animation
- Typing and syncing no longer flash the whole screen: only the parts that really changed are refreshed
- Software updates show Diskette installing, with a progress bar

## 0.28.1: test update
- A test release for the new updater: System should say 0.28.1 after the restart
- Nothing else changed

## 0.28: updates from the Kindle
- Software updates without SSH. The new System app shows your version, looks for updates daily (or weekly, or never) and installs one with a tap: Palm OS closes, unpacks the package and starts again. Home shows a card when one is out.
- System also shows free storage, battery and Wi-Fi, and has Exit to Kindle.
- With encryption on, Weather, Shelf, Home Control, News and Music now run too (their helper scripts were missing from the RAM copy).

## 0.27.2: Notes download
- Notes get 5 minutes instead of 1 to download (all notes come in one answer) and are fetched gzip-compressed when the Kindle's curl can unpack it. When a download fails, curl's own reason is now in `ncsync.log`.

## 0.27.1: Expense note fix
- Expense no longer crashes when you tap Note: its note dialog had the same id as a Palm OS system resource. Get the new version in Shelf.
- Dialogs with a text field keep the keyboard open until they close, so tapping OK doesn't make the dialog jump away under your finger, and the screen behind a dialog no longer shows black leftovers when the keyboard opens.

## 0.27: faster Nextcloud sync
- Sync downloads only what changed in Nextcloud: calendars and address books by CTag, Notes and Deck boards by ETag. An unchanged collection costs one small request and no import. Local changes still go up first. Once a day everything is fetched in full.

## 0.26: Music
- **Music** (Shelf ▸ Cloud) is a remote for MPD: what's playing, play/pause, skip, volume and the queue (tap a song to play it). Set up with `/mnt/us/mpd.conf`, see [docs/LISTEN.md](docs/LISTEN.md).

## 0.25: News without a server
- News reads RSS and Atom feeds on its own; no server needed. It starts with BBC News World, The Guardian World, NPR News, tagesschau.de and Phil Wornath's blog (English), and **Menu ▸ Feeds...** adds or removes feeds. FreshRSS and Miniflux still work through `/mnt/us/rss.conf` (Menu ▸ Own server...).

## 0.24: full width, keyboard layouts, a design system
- Palm's own apps use the whole width: Date Book, Memo Pad, To Do, Address Book and the others stretch their lists, tables and fields to 201 points instead of 160; scroll bars and right-hand controls (Date Book's day buttons, the category picker) move along, the button row at the bottom stays left. No more leftover picture on the right.
- Keyboard layouts: Home ▸ Menu ▸ **Keyboard layout...**: QWERTZ Deutsch, QWERTY English, AZERTY Français, QWERTY Español, QWERTY Nordic, each with its accent row on top. The key font now has every Latin-1 letter.
- A pressed dock button is a filled circle, no longer a square around it.
- docs/DESIGN.md: the design system (principles, tokens, layout rules).

## 0.23: News
- **News** (in Shelf, Cloud): headlines and articles from your FreshRSS or Miniflux (any server with the Fever API). Unread, Starred and All; an article opens on paper-like pages, tap the right or left half to turn; opening marks it read, the star keeps it. Set up in `/mnt/us/rss.conf` (docs/NEWS.md).
- Charging shows when the Kindle is plugged in even if powerd doesn't say so (Kindle UI paused, or the battery full): any external power supply online counts. The battery file is updated every 20 seconds instead of every minute.
- Weather: a town that Open-Meteo doesn't find is tried again later instead of never, the log shows Open-Meteo's answer, and coordinates work as the place ("49.99, 8.27").

## 0.22: Home Control
- **Home Control** (in Shelf, Cloud): your Home Assistant room by room. Lights, switches, fans and covers switch with a tap, temperature, humidity and power sensors show their value, scenes are buttons. Set up with a long-lived token in `/mnt/us/homeassistant.conf` (docs/HOMEASSISTANT.md); `ha.sh` only talks to Home Assistant while the app is open.

## 0.21: Today
- **Today**: the day on one page. The weather now and for three days, the quote of the day, the next events and the open To Dos; tap the events or the To Dos to open Date Book or To Do List. It redraws only when something changed.
- Weather: a new town is fetched within seconds again (the check no longer relies on file times), and while there is no weather yet (Wi-Fi still off) it tries every 2 minutes instead of every 30. Every fetch is noted in `weather.log`.
- "rain from …" is left out while it already rains.

## 0.20: Shelf, apps on demand
- **Shelf**, a small app store: the package now ships only the core (Home, lock screen, Date Book, Address Book, To Do, Memo Pad, Nextcloud, Preferences, Command, Intro, Shelf). Games and tools are on the shelf, in categories (Games, Tools, Cloud, and Mine for what you installed): tap **Get** and Shelf downloads the app from this repository, checks its SHA-256 and installs it without a restart. Updates show as **Update**; tap a line to open or remove an app.
- Apps you already have stay installed after the update.

## 0.19: set up on the first start
- The first start plays the intro, then shows **Set up**: one checklist, in any order, all optional: your name (shown on the lock screen as "Phil's Palm"), the weather town, PIN lock, encryption (marked experimental), Nextcloud, the intro again. Home ▸ Menu ▸ **Set up...** brings it back.
- Encryption's dialog says it is experimental and suggests a copy of the data first.
- Fixed: after an app opened from Home closed, Home could keep the screen size from before Graffiti opened or closed.

## 0.18: weather and a quote on the lock screen
- Lock screen: today's weather under the clock (icon, temperature, high and low, when rain starts) and a quote of the day above the footer. Set the place in Home ▸ Menu ▸ Weather...; the data comes from Open-Meteo (free, no account) every 30 minutes.
- The lock screen uses the whole screen: no dock. Unlock with the **Unlock** button (or a swipe up from the bottom).
- The next events line up in columns as wide as their entries ("Tomorrow" no longer runs into the time).
- Fixed: a dialog with a text field covered its own message; a tap on a dialog's button could miss while Graffiti closed under it.

## 0.17.1: changes reach Nextcloud on their own
- A new, changed or deleted event or contact goes to Nextcloud as soon as you're back on Home: only that item is sent, without a full sync.
- Fixed: events and contacts edited on the Kindle were never sent to Nextcloud (only new ones were). PumpkinOS clears a record's dirty flag when it writes it to disk, so the Nextcloud app now compares each record with its hash from the last sync. Applies to notes too.
- PumpkinOS now counts database changes (`modNum`) as Palm OS does.

## 0.17: a bigger keyboard, a flatter dock
- New on-screen keyboard: five rows of large keys over the whole Graffiti area, QWERTZ with a row for ä ö ü ß € @ - ! ? on top, sharp anti-aliased letters. Shift once for one capital, twice for caps lock, a third time to release; 123 switches to digits and symbols, ABC back. Every key's touch area is its whole cell, so there are no dead gaps.
- The dock is flatter: 76 instead of 94 rows (round buttons 37 instead of 41 px across), so apps get 18 rows more (338 with Graffiti open, 468 closed). Home shows five rows of icons.
- Apps start at the height the DIA leaves free instead of a fixed 320.
- The boot screen greets by the time of day: GOOD MORNING. (4 to 12), GOOD AFTERNOON. (12 to 18), GOOD EVENING. (18 to 23), HELLO, NIGHT OWL. (23 to 4), in the Kindle's time zone.
- docs/ARCHITECTURE.md: layers, where a change belongs, rules and the performance budget.

## 0.16.1
- Less ghosting: a big change (new screen, list page, other app: over 40 % of the panel) is drawn with a flash, as the Kindle does on page turns; other updates use GC16 instead of AUTO; the regular cleaning flash comes every 20 updates (8 in dark mode) instead of 30 (10). DU stays for ink and pressed keys.
- Nextcloud: **What to sync** (button and menu) turns Calendar, Contacts, Notes, Deck and Files on or off; ncsync.sh follows `PALM/Nextcloud/settings`. The Done button made way for it (the dock's Home does the same).
- Note Pad sketches (and the expense CSV) reach Nextcloud Files on their own within about 30 seconds, without waiting for a sync.
- Faster drawing: solid lines and rectangles (erasing, filled areas, frames) are written straight into the screen bitmap with one dirty region per line, instead of a full pixel routine and a dirty region for every pixel. In the simulator a Home page turn took about 60 % fewer instructions.

## 0.16: Graffiti when needed, a sharp dock
- Graffiti is closed by default and opens by itself while an editable field has the focus, then closes again (the chevron still works; closing it while typing keeps it closed for that field). Apps with their own layout (frmDIAPolicyCustom) are left alone.
- The dock is sharp: libkindle draws it from a version rendered at the Kindle's pixel size (dockgen/gen_hi.py, dock_hi.h) wherever the screen shows the plain dock; light bar and pressed buttons stay as before.
- Calculator, Note Pad, Expense and Clock draw their buttons the way Palm draws its own (round frame, black when selected). Expense switches months with Palm-style arrows.

## 0.15: Beam as a QR code
- Fix: the start screen's loading bar could stay and keep drawing over Home. bootui now writes its pid file before Palm OS starts (libkindle looks for it as soon as Palm OS opens the screen), and stops by itself once that file is gone.
- Beam without infrared: Beam Address / Event / Item / Memo shows the record as a QR code in a dialog, for a phone camera. Contacts go as vCard, events as a calendar entry (SUMMARY, DTSTART, DTEND, DESCRIPTION), to dos and memos as text; text is converted to UTF-8.
- Underneath: the PDI library's writer (vCard / vCalendar) and the exchange writer of the UDA manager, both missing in PumpkinOS until now; ExgMgr collects what is sent and draws the QR code (Nayuki's QR Code generator, MIT).

## 0.14.1
- Date Book no longer stops with "Fatal Alert DateDay.c, Line 5832: Error saving appointment" when you tap an empty time slot and then another row (a known PumpkinOS bug: the empty slot has no record to save).

## 0.14: Calculator, Note Pad, Expense, Clock
- Four new apps, all working without Nextcloud (designs from the canvas: Calculator B, Note Pad A, Expense B+C with split, Clock A+C):
  - Calculator: big keys, segment-digit result, a tape of the last steps.
  - Note Pad: finger drawing on full pages, saved as SVG in PALM/Sketches.
  - Expense: month summary, quick entry, split costs with people, balances and settle up; PALM/Expense/expenses.csv.
  - Clock: big clock and a meeting timer that turns the screen black for the last 5 minutes and blinks the front light at 0.
- Nextcloud: sketches and the expense CSV are copied to Nextcloud Files (folders Palm Sketches, Palm Expense) with each sync; NC_FILES=0 turns it off.
- Shared `apps/kui.h` for these apps: menus and alerts switch to standard coordinates by themselves.

## 0.13: Full height without Graffiti
- Hiding Graffiti (chevron in the dock) now gives apps the freed space: full-screen forms grow to the new height, buttons and popups at the bottom move down, and tall fields, tables, gadgets and scroll bars stretch. Showing Graffiti again puts everything back. Apps that set their own DIA policy (frmDIAPolicyCustom) are left alone.
- Alerts and dialogs are centered on the screen, horizontally and vertically, with Graffiti shown or hidden (they used to sit at the left edge and the bottom, as on a 160×160 Palm).
- Lock screen: after waking with the power button, swipe the bar at the bottom up to unlock (then the PIN, if set). A press in the pocket no longer opens the last app straight away.
- Intro, new: "Same system. New body." Nine 1-bit pixel pictures: a floppy disk finds a dead organizer from 1996, builds a time machine and finds the same system on an e-reader, with before and after (sync, writing, screen and battery, backup) and how to use it. Auto-advance; tap right for next, left for back. Replaces the film.
- Start screen: a 90s power-on self test in a pixel font (real CPU, memory and screen values), a touch test with three targets on the first start after an install, then a loading bar until Palm OS draws Home. New `bin/bootui`; libkindle tells it to finish.
- Home: a **Kindle** category with KOReader, KUAL (when installed) and the Kindle home screen. Tap one to close Palm OS and open it (run.sh finds them at start and opens the choice on exit).
- Lock screen: swipe up from a round app button in the dock to unlock straight into Date Book, Address Book, To Do or Memo Pad.
- Wake by swipe (Home menu): the touchscreen stays on while locked, so swiping up wakes the Kindle without the power button. Off by default.
- Fixes: no Graffiti strokes are read while the area is hidden (they swallowed pen moves in the lower part of the screen), a dock button let go outside the dock is released, and EvtGetPen reports where the pen was lifted.
- Graffiti stays hidden when you switch apps or forms (before, every new form opened it again).
- Fixes underneath: the display bitmap is allocated for the tall screen so it can grow, and a display change is delivered right away instead of waiting for the next tap.

## 0.12.1
- Encryption: the unlocked data gets a RAM disk of its own (tmpfs, up to half of the free memory). /tmp on the Kindle is too small, so turning encryption on stopped with "Not enough memory". The message now says how much is needed and free.

## 0.12: Encryption
- Optional encryption of all Palm data (Home menu ▸ Encryption...): ChaCha20-Poly1305 with a key from your passphrase (PBKDF2-HMAC-SHA256). The passphrase is asked on an on-screen keyboard when Palm OS starts; the data then lives unlocked only in RAM and is saved encrypted every 5 minutes, on sleep and on exit. Change the passphrase or turn it off from the same menu. docs/ENCRYPTION.md.
- New: `bin/vault`, `bin/vaultui`, `vault.sh`; run.sh starts Palm OS again after encryption changes.
- ncsync.sh reads its settings from `NC_CONF` (the RAM copy when encrypted).
- Docs: docs/STORY.md (how we got here); fresh screenshots of Home, the dock, the lock screen and dark mode.

## 0.11.1
- No more ghosting after taps: the fast DU waveform is used only for small updates while the pen is down (Graffiti ink, pressed keys), and that area is redrawn once in full quality when the pen lifts. 0.10.1 used DU for everything drawn while touching, so a new screen opened by a tap kept gray traces of the old one.
- Home: swipe across the icons (left/up for the next page, right/down to go back), or tap the arrows next to the page number; the dock's up/down still works.
- Home's Nextcloud line is short on errors ("sync error 18:02") and never runs into the page number.

## 0.11: PIN lock
- PIN lock: set a PIN in Home (menu ▸ PIN lock...). Palm OS asks for it at start and after every wake-up, with a keypad on the lock screen; 5 wrong tries wait 30 seconds. Stored as salt and SHA-256 (20,000 rounds) in `PALM/Security/pin`.
- Intro plays at 3 frames a second by default (the 2022 Kindle's display doesn't do more); 5, 10 and 15 are a tap away.

## 0.10.2: Synergy, Claude
- Synergy: an office career simulator. Day planner with Energy, Coffee and Karma; meetings as turn-based fights; an inbox of absurd mails with three replies each; promotions on Fridays.
- Claude app: Sessions, Usage and Activity views fed by a text file (docs/CLAUDE-APP.md), with Allow / Deny for permission requests. Demo data until a feed exists.

## 0.10.1: Graffiti, Mainhattan
- Graffiti works: pen moves never reached Graffiti in the single-app mode PumpkinOS runs in on the Kindle, so every stroke counted as a tap (the punctuation dot). Dragging in apps (scroll bars) works now too.
- Graffiti ink is black and as thick for steep strokes as for flat ones (it was red, which came out a faint gray on e-ink); while the pen is down the screen uses the fast DU waveform.
- The front light goes off on the lock screen and comes back at its level on unlock.
- Mainhattan: Dope Wars in Frankfurt, with Frankfurt or classic goods.
- Simulator: scripted pen strokes (`delay S x1 y1 x2 y2 ...` in `SIM_TAPS`).

## 0.10: Deck, Notes, Intro
- Nextcloud Deck: a new Deck app shows your boards, stacks and cards like Palm's To Do list. Tick cards done, move them to another stack, edit title and description, add and delete cards; the changes go to Nextcloud with the next sync.
- Nextcloud Notes ↔ Memo Pad, both ways. Note categories become Memo Pad categories (as long as there is room); notes over 4,000 characters come shortened and read-only. An empty memo never overwrites a note.
- Front light in the dock: a 10-step bar with a darker and a brighter sun, next to the Graffiti chevron.
- Intro: a 30-second film for e-ink (25 KB of 1-bit pictures, subtitles in Palm fonts), at 5 to 30 frames a second, with the measured screen updates per second shown.
- libkindle: fast mode for animation. While `PALM/fast` exists, the screen uses the A2 waveform (black and white, about 120 ms) without periodic flashes, and reports updates per second in `PALM/fps_now`; afterwards it flashes once to clear the ghosting.
- ncsync.sh sends Notes and Deck changes as plain API calls (`out/*.api`) and downloads Notes and Deck (`NC_NOTES=0` / `NC_DECK=0` leave them out).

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
