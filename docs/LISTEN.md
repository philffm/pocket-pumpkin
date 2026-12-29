# Listen

One app for what you hear. It replaced the app Music (which is no longer in the store; see *Coming from Music* below). **New; tried only in the simulator and with test data.** From 1.4.1 it comes with the package (in `bundled/`, installed once at the first start; delete it like any app if you do not want it, it stays gone). Older installs get it from Shelf. The four views are tabs: **Library**, **Radio**, **Podcasts**, **Speakers**. In Library the list at the top right chooses the part of the library (Nextcloud, Offline, Favorites, Up next) and has **Music folders…**; in every view it has **Sound…** (the sound window) and the **TV pictures** line.

- **Library:** your music (Nextcloud, kept offline, favorites, up next). The line at the top is the way you came (for example *Music › Rock › Blue Room*): tap a folder in it to go back up there; a long one keeps the last folders and shows *…* at the left. **Play** at its right plays the open folder with the folders in it (in Favorites: all favorites). Each folder row has its own play button; tapping the row opens the folder, Save next to it keeps it offline (Nextcloud), Remove takes the copy off the Kindle (Offline; the original stays where it came from, in Nextcloud for music from there). Tapping a song plays it and the rest of the folder after it and opens the player (*Previous*, *Pause*, *Next*, sleep timer, Stop, Sound…, Picture); the line of what plays at the bottom opens it too, and *Playing*'s folder in the top line goes back to the list. Playlists (`.m3u`, `.m3u8`) show without their ending. There is no bar at the bottom unless the list has more pages (then it holds *‹ 1 / 3 ›*).
- **Radio:** your stations and a search on radio-browser.info by name, country, language or tag. Tap + to keep a station, the star to remove one. Tapping a station plays it and opens the same player (*Your stations › Playing*).
- **Podcasts:** subscribe by RSS address, list episodes, play, skip 30 seconds, sleep timer. Where you stopped is saved.
- **Audiobooks:** Podcasts > Add podcast > **Find audiobooks (LibriVox)**: type a title (or else an author), tap the + of a book. LibriVox's free recordings of public domain texts (listen.sh `books`, the LibriVox API: no account, no key) are podcast feeds whose chapters are the episodes, in reading order; Listen keeps your place, marks chapters played and syncs them like any podcast. They are streamed from archive.org; not kept offline yet.
- **Sync:** with a Nextcloud that has GPodderSync. In Accounts, open your Nextcloud account, tap Sign in again, then Check, tick Podcasts and Save.
- **Speakers:** a remote for an MPD player at home (below).
- **Party…** (in Library) shows a code. Guests on the same Wi-Fi scan it, search your music and add songs, which play after what is waiting. They see titles and artists only, up to three of their songs wait at a time, and **End party** closes it.

In Radio and Podcasts the same top line replaces Back (*Your stations › "jazz"*, *Subscriptions › Add podcast › Found*, *Subscriptions › Playing*); the bar stays where it has buttons (Refresh, Sync…, All played, Stop, Sync now).

## Favorites

The **heart** keeps what plays, a song or a station, in **Favorites**; tap it again to take it out. It sits at the right of the title in the player and before Pause in the line of what plays. A filled heart: it is a favorite. Episodes have none. In Favorites, **Play** plays them all, **Remove** takes one out. (`fav` to `audio.sh`, which writes `fav: 1` in `PALM/Audio/now`; the list is `PALM/Audio/favorites`.)

## Music folders and keeping music offline

**Music folders…** (list at the top right, or the menu) shows the Nextcloud folders Library uses (at first `Music`). **Add folder…** walks through your Nextcloud Files (*Nextcloud › Music folders › Files › …*: tap a folder to go in, a place in the top line to go back up) to **Use this folder**; **Remove** stops using one (nothing is deleted); **Done**, **Cancel** or *Nextcloud* in the top line go back. With several folders, Nextcloud first lists them. (`folders`, `pick`, `pick <i>`, `up`, `use`, `rmfolder <i>` to `audio.sh`, kept in `PALM/Audio/folders`.)

**Save** keeps a folder, song or playlist on the Kindle (`/mnt/us/palm/Music`). In Nextcloud and Offline the line over what plays says what is being saved (*Saving Blue Room 3/12…*, from `PALM/Audio/saving`) and otherwise how much is kept (*Offline: 840 MB, 3 kept • 10212 MB free*, from `PALM/Audio/space`). The line updates on its own; the page is not drawn again for it. **Sync offline music** (menu) fetches what is new in what you keep; this also happens by itself a minute and a half after Palm OS starts.

**Web addresses kept offline.** An app can keep a file from a web address (`keep <url> <Folder/Name>` in `PALM/Audio/request`, see docs/AUDIO.md). It is saved as `/mnt/us/palm/Music/Folder/Name.mp3`, so it appears in **Offline** like any other kept music, in its folders, and plays from there without Wi-Fi. The *Saving …* line shows it while it downloads. **Remove** on it (or on its folder) deletes the file and the folders it leaves empty. It is not in the list Nextcloud's Sync fetches, so Sync never touches it, and it needs no Nextcloud account. Music kept this way stays until you remove it; nothing deletes it by age.

## Formats and tags

MP3, AAC/M4A, Ogg Vorbis, Opus and FLAC play. The decoder is a small FFmpeg (1.3 MB, LGPL) downloaded once, with the first song or station, and checked with SHA-256 ([store/bin](../store/bin/README.md)). Playlists are `.m3u`/`.m3u8` files in your music folders, one song a line, relative to the playlist.

Songs show their title from the file's tags (ID3 in MP3, Vorbis comments in Ogg, Opus and FLAC, MP4 tags in M4A), with the artist when a folder mixes artists. A folder's tags are read in the background when you open it: offline songs from the file, Nextcloud songs from their first 256 KB (a song with its tags at the end shows them once it is kept offline). They are remembered in `PALM/Audio/tags`; songs without tags keep their file name.

## The player

Title, artist, the heart, the time bar, Previous / Pause / Next (for an episode: 30 seconds back and on), the sleep timer, and where the sound goes (*Sound to: …*, change it in System > Bluetooth). That line is laid out from the bar up, so it never runs into the bar's rule; when the sleep timer's *Stops in* line leaves no room, only its first line stays. The bar holds **Stop**, **Sound…** and, for songs and stations, **Picture**.

## Sound

**Sound…** (in the player's bar, a tap on the *Sound to* line, the list at the top right, or the menu) opens the sound window: where the sound goes, the presets **Flat**, **Bass**, **Treble**, **Voice**, and three bands (bass, mid, treble, −6 to +6; a tap in a column sets it and makes your own setting). Done or a tap outside closes it. It writes `PALM/Audio/eq` (a preset's name or `custom B M T`) and asks `audio.sh` to apply it; what plays carries on where it was. Choosing anything but Flat downloads a second player tool (1.4 MB) once, from the project's store; without it the sound stays flat. These presets need system update 0.38.9. Volume stays behind the adjust icon (three sliders) in the dock.

## Now playing pictures

In the player of a song or a station, tap the title (the small record next to it) or **Picture**: the picture takes the screen, with the line of what plays under it. Tap the picture for the next one: **Jukebox** (the songs before and after on title strips), **Vinyl** (the tone arm moves in as the song goes on), **Night** (a linocut drawn from the artist's name, so each artist keeps their own) or **Spin** (`apps/Listen/visuals.h`). **Controls**, or the line of what plays, goes back to the player. Vinyl and Night stay the right way round in dark mode. While a song plays only the moving part (the record's glint and arm, the water) is repainted every few seconds, and the time under it every 15 seconds; a new song draws the picture again and pulses the front light (menu: **Backlight pulse off**). The style and the pulse are saved. Episodes have no picture: a podcast has no artist or album for one, and the player keeps its controls.

## TV pictures

The last line of the list at the top right steps through **TV pictures: off**, **TV: bars**, **TV: scope** and **TV: waterfall**; the list stays open, so tap again for the next. It is the picture that the screen page ([SCREEN.md](SCREEN.md)) or a television showing Palm OS starts with. It writes `PALM/Audio/visuals` (`1`, `2` or `3`; no file: off).

## Speakers

A remote for an [MPD](https://www.musicpd.org/) (Music Player Daemon) on your network: a Raspberry Pi with speakers, Mopidy, moOde, Volumio or any other player that speaks the MPD protocol. The Kindle plays nothing itself; it shows what is playing and sends play, pause, skip, volume and "play this song from the queue" (`apps/Listen/mpdview.h`).

Add the player in Accounts (*Music player*), or put the address in `/mnt/us/mpd.conf` on the Kindle (over SSH or USB; Accounts takes it over the first time):

```
MPD_HOST=192.168.1.20
MPD_PORT=6600        # optional
MPD_PASS=secret      # optional, only if MPD has a password
```

`chmod 600 /mnt/us/mpd.conf`. The password stays in that file; Palm OS never sees it.

`mpd.sh` (started by `run.sh`) talks to MPD with `nc`, only while Speakers is open (`PALM/Music/active`), every 3 seconds. It writes `PALM/Music/now` (MPD's status and current song), `queue` (only when the playlist changed) and `status` (`ok`, `setup` or `error ...`). The app writes commands to `PALM/Music/request`. The folder keeps the name of the old app Music, so nothing moves on an update. The screen redraws only when the song or state changes; the progress bar updates every 15 seconds while playing. Errors go to `pumpkin/mpd.log`.

## Home and the lock screen

Both show what `audio.sh` plays (`PALM/Audio/now`). The line on Home opens Listen. While something plays or is paused, the lock screen shows it with a **Pause** or **Play** button, which works without the PIN: it sends `toggle` to `audio.sh` and works for songs, stations and episodes alike.

## Coming from Music

Listen uses the same files as Music did (`PALM/Audio` for stations, favorites, music folders, what is kept offline, the sound preset and the TV pictures; `PALM/Music` for Speakers), so all of that is there in Listen. The picture style and the light pulse are taken from Music the first time. Music stays on a Kindle that has it until you remove it in App Shelf; it keeps working, but Home's line of what plays opens only Listen, and the icon styles draw the music icon for Listen.

The screen is redrawn only when something on it changed: a new volume, the song counter of a Play, the saving line or the time going on do not redraw the page; the time of what plays, the heart, the saving line, the player's bar and the moving part of a picture update on their own.

Sound goes over Bluetooth through `audio.sh`. Directory search is off; subscribe by address. The helper is `listen.sh`. Volume and the choice between our own Bluetooth stack and the Kindle's are behind the adjust icon (three sliders) in the dock.
