# Sound over Bluetooth

The Kindle has no speaker, but it can send sound to Bluetooth headphones or a speaker, the way Audible and VoiceView do. Palm OS uses the same path: music, internet radio, your music from Nextcloud (also kept offline), and short system sounds.

## Connect headphones

**System ▸ Bluetooth** shows what is connected and paired, with **Connect**, **Disconnect** and **Forget**. **Add device…** looks for headphones and speakers in pairing mode; tap **Pair**. If the device shows or says a number, the Kindle shows the same number to compare.

Pairing from Palm OS uses the Kindle's own Bluetooth service (`lipc com.lab126.btfd`: triggerBTscan, ListDiscovered, Bond, PairUserConfirmation, Connect, Disconnect, Unbond). It is new and not yet tested on every Kindle: if it doesn't find or pair a device, pair it once in the Kindle's own Settings ▸ Bluetooth; Palm OS then shows it and can connect it. `pumpkin/audio.log` records what the Kindle answered.

## Listen

Get **Listen** in App Shelf (Cloud); it replaced the app Music ([LISTEN.md](LISTEN.md)). The tabs are **Library**, **Radio**, **Podcasts** and **Speakers**; in Library the popup at the top right picks the list:

- **Radio** (tab): your stations, with a star. **Search radio-browser.info…** looks for stations by name, country, language or tag on [radio-browser.info](https://www.radio-browser.info) (about 30,000, free); tap the plus to keep one. Deutschlandfunk and SomaFM Groove Salad are there to start with.
- **Nextcloud**: your music folders in Nextcloud Files (the Nextcloud app's sign-in is used). It starts with `Music`; **Music folders…** (in the popup) shows the folders in use, **Add folder…** lets you walk through your Files and **Use this folder**, and **Remove** stops using one (nothing is deleted). With several folders, Nextcloud first lists them. Tap a folder to open it, a song to play it and the ones after it, a playlist to play its songs. **Play** in the line at the top plays everything in the folder you are in and in the folders inside it. **Save** next to a folder, song or playlist keeps it on the Kindle; a dot shows what is kept. The line over what plays says what is being saved, or how much is kept offline.
- **Playlists**: `.m3u` and `.m3u8` files in your music folders (one song a line, relative to the playlist; the Nextcloud Music app can export them). A kept playlist keeps its songs too.
- **Offline**: what is kept, in `/mnt/us/palm/Music` on the Kindle's USB drive, in the same folders as in Nextcloud. It plays without Wi-Fi. You can also copy music there over USB. **Sync offline music** (menu) fetches what is new in the folders and playlists you keep (a song added to a playlist, say); this also happens by itself a minute and a half after Palm OS starts. **Remove** deletes the copy only, and leaves songs that another kept folder or playlist still has.
- **Favorites** and **Up next**: the heart next to what plays keeps a song or a station; Up next shows what follows.
- **Speakers** (tab): the remote for an MPD player at home ([LISTEN.md](LISTEN.md#speakers)).

The line at the bottom shows what plays, with the heart and play/pause; a tap on it opens the player (previous, next, sleep timer). The volume is behind the adjust icon (three sliders) in the dock. Music plays on while you use other Palm apps. It stops when Palm OS closes.

**Tags:** songs show their title from the file's tags (ID3 in MP3, Vorbis comments in Ogg, Opus and FLAC, MP4 tags in M4A), with the artist when a folder mixes artists; the player line shows title and artist. A folder's tags are read in the background when you open it: offline songs from the file, Nextcloud songs from their first 256 KB (a song with its tags at the end, as some M4A files have, shows them once it is kept offline). They are remembered in `PALM/Audio/tags`. Songs without tags keep their file name.

MP3, AAC/M4A, Ogg Vorbis, Opus and FLAC play. The decoder is a small FFmpeg (1.3 MB, LGPL) that is downloaded once, with the first song or station, and checked with SHA-256 ([store/bin](../store/bin/README.md)).

## System sounds

The Quick settings page behind the adjust icon (three sliders) in the dock sets the volume and, under **Sound output**, chooses what plays: **Our own** (our stack from `tools/btmic`, with the headset's buttons; the Kindle's takes over when the headset does not answer) or **Kindle**.

**System ▸ Sounds** sets which events play a sound, each with **Play** to hear it:

| Event | Sound |
|---|---|
| Alarms and reminders | chime |
| Clock timer at 0 | three beeps |
| Starting Palm OS | a rising chord |
| Taps and keys | a click (off by default; not wired up yet) |
| Sync done, new posts | pop (when Nextcloud brought changes) |
| Home's Connection panel | a dial-up modem handshake |

**Quiet 22:00 to 7:00** lets only alarms through. The sounds are made for this project (`pumpkinos-kindle/sounds/gen_sounds.py`), from sine waves (and, for the modem, a little noise).

## Behind the scenes

The volume is the Kindle's own (`lipc com.lab126.audiomgrd speakerVolume`, 0 to 100), so it changes at once for everything. `audio.sh` (started by `run.sh`) does all of it; the apps only write lines to `PALM/Audio/request` and read `now`, `list`, `found`, `bt` and `status` there (the header of `audio.sh` lists them). The firmware's GStreamer is a stripped-down 0.10 with only a few elements (no `wavparse`, `audioconvert` or `audiotestsrc`), so FFmpeg turns every file or stream into raw 16-bit stereo at 48 kHz and pipes it straight into `mixersink`:

```
curl … | ffmpeg -i pipe:0 -af volume=0.6 -ac 2 -ar 48000 -f s16le pipe:1 \
  | gst-launch fdsrc fd=0 ! audio/x-raw-int,rate=48000,channels=2,width=16,depth=16,signed=true,endianness=1234 ! mixersink
```

**Keeping a web address offline.** `keep <url> <Folder/Name>` (one line in `PALM/Audio/request`; the name is Windows-1252 like the other requests, may have spaces, and may name folders with `/`) downloads an `http://` or `https://` address into `/mnt/us/palm/Music/Folder/Name.mp3`, so it is listed and played in Listen's Offline view. The download always checks the server's certificate (`tlsget.sh`). The name is made safe first: `..`, `.` and empty parts are dropped, so nothing can leave the Music folder; control characters and `\ | " * : < > ?` are replaced or removed; every part is cut at 80 bytes (at most 5 parts); a name without an audio ending gets the address' (or `.mp3`); a name that exists gets ` 2`, ` 3`. It downloads to `<name>.part` and renames when whole; the tags and length are read afterwards (the name you gave is the title). While it runs `PALM/Audio/saving` says `<name> 1/1`; a second `keep` is queued (up to 50) and runs after it, in the same background job as Nextcloud saves. A keep stops when less than 50 MB would stay free (`df -k` of the Music folder), and the download is capped at what is free beyond that. A refused or failed keep leaves one line in `PALM/Audio/keepfail` (`download failed`, `not enough room`, `no name`, `not a web address`) until the next one starts; `audio.log` gets `keep failed: <name> (<curl code>)`, never the address (it may carry a token). The file is not added to `PALM/Audio/kept`, so Sync does not look for it in Nextcloud; Remove in Offline deletes it. `tools/keep_test.sh` tests all of this.

`tools/audiotest.sh` checks a Kindle: Bluetooth state, the GStreamer elements there, and two short test tones.

Coming next: alarms in Clock (chime, a station, or a spoken briefing), and the briefing itself with Pico TTS voices (English, German, …) downloaded only when you choose one.
