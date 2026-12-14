# Music: a remote for MPD

Music controls an [MPD](https://www.musicpd.org/) (Music Player Daemon) on your network: a Raspberry Pi with
speakers, Mopidy, moOde, Volumio or any other player that speaks the MPD protocol. The Kindle plays nothing
itself; it shows what is playing and sends play, pause, skip, volume and "play this song from the queue".

## Set up

Put the address in `/mnt/us/mpd.conf` on the Kindle (over SSH or USB):

```
MPD_HOST=192.168.1.20
MPD_PORT=6600        # optional
MPD_PASS=secret      # optional, only if MPD has a password
```

`chmod 600 /mnt/us/mpd.conf`. The password stays in that file; Palm OS never sees it.
Then get **Music** in Shelf (Cloud).

## How it works

`mpd.sh` (started by `run.sh`) talks to MPD with `nc`, only while the app is open
(`PALM/Music/active`), every 3 seconds. It writes `PALM/Music/now` (MPD's status and current song), `queue`
(only when the playlist changed) and `status` (`ok`, `setup` or `error ...`). The app writes commands to
`PALM/Music/request`. The screen redraws only when the song or state changes; the progress bar updates every
15 seconds while playing. Errors go to `pumpkin/mpd.log`.

## Favorites and Up next
The heart on what plays keeps a song or a station under **Favorites** (there: **Play all**, **Remove**). Pick **Up next** in the source menu to see what follows; tap a line to jump there.

## Now playing pictures
Tap the title of what plays (the small record) for a picture, and again to get the list back. Tap the picture for the next one: **Jukebox** (the songs before and after on title strips), **Vinyl** (the tone arm moves in as the song goes on) or **Night** (a linocut drawn from the artist's name, so each artist keeps their own) or **Spin** (rings that seem to turn although nothing moves; look beside them). Vinyl and Night stay the right way round in dark mode. A new song pulses the front light; turn that off in the menu (**Backlight pulse off**).

## Lock screen and Home
While something plays or is paused, the lock screen shows it with a **Pause** or **Play** button, which works without the PIN. Home shows it on its bottom line in place of the Nextcloud status (a sync error stays); tap it for Music.

## Sound
The last line of the source menu steps through **Flat**, **Bass**, **Treble** and **Voice**; the song carries on where it was. Choosing one of the last three downloads a second player tool (1.4 MB) once. These presets need system update 0.38.9.

## Bluetooth
The last line of the source menu switches between our own Bluetooth stack and the Kindle's, the same setting as **Bluetooth sound** in System. "Kindle now" means ours is chosen but this song went through the Kindle's.
