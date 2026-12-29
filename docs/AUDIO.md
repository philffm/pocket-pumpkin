# Sound over Bluetooth

The Kindle has no speaker, but it can send sound to Bluetooth headphones or a speaker, through our own Bluetooth program `kbt` or, where it does not run, the Kindle's own path, the way Audible and VoiceView do. It carries music, internet radio, your music from Nextcloud (also kept offline), and short system sounds.

## Connect headphones

**System ▸ Bluetooth** shows what is connected and paired, with **Connect**, **Disconnect** and **Forget**. **Add device…** looks for headphones and speakers in pairing mode; tap **Pair**. If the device shows or says a number, the Kindle shows the same number to compare.

Where our own Bluetooth program `kbt` runs, it does the pairing and the sound ([BLUETOOTH.md](BLUETOOTH.md); `bluetooth/kbt.log`). Elsewhere the Kindle's own service is used (`lipc com.lab126.btfd`): if it doesn't find or pair a device, pair it once in the Kindle's own Settings ▸ Bluetooth; `pumpkin/audio.log` records what the Kindle answered.

## Listen

Music, radio, podcasts and offline music are in **Listen** ([LISTEN.md](LISTEN.md)).

## System sounds

The Quick settings page behind the adjust icon (three sliders) in the dock sets the volume and, under **Sound output**, chooses what plays: **Our own** (`kbt`, with the headset's buttons; the Kindle's takes over when the headset does not answer) or **Kindle**.

**System ▸ Settings ▸ Typing and sound ▸ Sounds** sets which events play a sound, each with **Play** to hear it:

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

With `kbt`, `audio.sh` feeds it the sound through a pipe ([BLUETOOTH.md](BLUETOOTH.md)). The volume and pipeline below are the Kindle's own path, used where `kbt` does not run.

The volume is the Kindle's own (`lipc com.lab126.audiomgrd speakerVolume`, 0 to 100), so it changes at once for everything. `audio.sh` (started by `run.sh`) does all of it; the apps only write lines to `PALM/Audio/request` and read `now`, `list`, `found`, `bt` and `status` there (the header of `audio.sh` lists them). The firmware's GStreamer is a stripped-down 0.10 with only a few elements (no `wavparse`, `audioconvert` or `audiotestsrc`), so FFmpeg turns every file or stream into raw 16-bit stereo at 48 kHz and pipes it straight into `mixersink`:

```
curl … | ffmpeg -i pipe:0 -af volume=0.6 -ac 2 -ar 48000 -f s16le pipe:1 \
  | gst-launch fdsrc fd=0 ! audio/x-raw-int,rate=48000,channels=2,width=16,depth=16,signed=true,endianness=1234 ! mixersink
```

**Keeping a web address offline.** `keep <url> <Folder/Name>` (one line in `PALM/Audio/request`; the name is Windows-1252 like the other requests, may have spaces, and may name folders with `/`) downloads an `http://` or `https://` address into `/mnt/us/palm/Music/Folder/Name.mp3`, so it is listed and played in Listen's Offline view. The download always checks the server's certificate (`tlsget.sh`). The name is made safe first: `..`, `.` and empty parts are dropped, so nothing can leave the Music folder; control characters and `\ | " * : < > ?` are replaced or removed; every part is cut at 80 bytes (at most 5 parts); a name without an audio ending gets the address' (or `.mp3`); a name that exists gets ` 2`, ` 3`. It downloads to `<name>.part` and renames when whole; the tags and length are read afterwards (the name you gave is the title). While it runs `PALM/Audio/saving` says `<name> 1/1`; a second `keep` is queued (up to 50) and runs after it, in the same background job as Nextcloud saves. A keep stops when less than 50 MB would stay free (`df -k` of the Music folder), and the download is capped at what is free beyond that. A refused or failed keep leaves one line in `PALM/Audio/keepfail` (`download failed`, `not enough room`, `no name`, `not a web address`) until the next one starts; `audio.log` gets `keep failed: <name> (<curl code>)`, never the address (it may carry a token). The file is not added to `PALM/Audio/kept`, so Sync does not look for it in Nextcloud; Remove in Offline deletes it. `tools/keep_test.sh` tests all of this.

`tools/audiotest.sh` checks a Kindle: Bluetooth state, the GStreamer elements there, and two short test tones.

Clock's alarm blinks the front light and plays a chime. Not built: a station or a spoken briefing as the alarm.
