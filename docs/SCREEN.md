# Screen in browser, sound on the page, Chromecast

The Kindle's screen as a web page on your own network, so you can look at it on a computer, a phone or a TV, and (if you want) click and type there. **System > Connections > Screen in browser.** Off unless you switch it on. Experimental, tried on one Kindle; the sound on a Chromecast is untested.

## Using it

1. Switch **Screen in browser** on. The Kindle shows an address (`192.168.x.x:8088`) and a six-digit code, new each time.
2. Open the address in a browser on a device on the same Wi-Fi and type the code. The page shows the screen and updates when it changes.
3. **Control from the browser** (a switch on the same page): clicks and typing on the page then work on the Kindle, including the keyboard. Switching it changes only that; the code stays.
4. **Sound** (button on the page): while you listen, the Kindle's sound (music, radio, the alarm) is played on the page instead of the Kindle's speaker, 44.1 kHz stereo. A browser only starts sound after a click, so press the button. **Visuals** cycles Scope, Waterfall and Screen over the page (the song title above); Listen's **TV pictures** line (in the list at its top right) picks the style (bars, scope, waterfall) that the page starts with.
5. **Chromecast…** (button, shown while it is on) looks for Chromecasts on your network and shows the page there: the TV displays the Kindle's screen, with the sound button as above if you have a browser to press it.

## Chromecast

The Chromecast does not know Kindles, so the page is shown by **DashCast**, a free receiver app made by others that shows any web address. The Kindle asks every address of your network for the name a Chromecast gives on port 8008, opens a Cast connection (TLS, with the Kindle's own `openssl`; `cast.lua` speaks the Cast protocol) and tells DashCast the page's address, code included. **Stop** closes it again. Switching the page off, locking the Kindle or closing Palm OS ends the cast.

- The Chromecast and the Kindle must be on the same network, and the router must let them talk (no "client isolation", common on guest networks).
- Finding takes a few seconds: it asks 254 addresses.
- Not part of Google; "Chromecast" is theirs. DashCast is not ours and we do not ship it: the Chromecast loads it itself.

## Safety, plainly

- The page is plain HTTP, **not encrypted**, and the code is in the address. Whoever watches your network can take the code and, with *Control* on, use your Kindle. That is why it is off by default, ends after **30 minutes with nobody looking**, ends when Palm OS ends, and ends when the Kindle is locked.
- After 30 wrong codes nothing is served any more until you switch it off and on.
- The Kindle's firewall is opened for that one port only while it is on (`iptables`, closed again afterwards).
- Use it at home, not on a network you share with strangers.

## How it works

| Part | What |
|---|---|
| `pumpkinos-kindle/screen/screen.c` | `bin/pumpkin-screen`: a small static web server that reads the picture from the frame buffer (`/dev/fb0`), sends a new one only when it changed, serves the sound and the visuals, and passes clicks and keys on |
| `pumpkinos-kindle/screen.sh` | switches it on and off, opens the firewall port, writes `PALM/Screen/state` and runs the Chromecast part; reads `PALM/Screen/request` |
| `pumpkinos-kindle/libkindle/remote.h` | libkindle reads what the page sends (clicks, keys) from a pipe |
| `pumpkinos-kindle/cast.sh`, `cast.lua` | finding Chromecasts and the Cast protocol, enough to start DashCast |
| `audio.sh` | while someone listens on the page, plays into a pipe that goes to the page instead of the speaker (the alarm stays on the Kindle) |

Files in `PALM/Screen`: `request` (`on`, `off`, `control on`, `control off`, `cast find`, `cast show ADDRESS`), `state` (`off`, or `on`, the address, the code, `control` or `view`), `casts` (what the search found: `s|looking`, `s|ready`, `s|sending`, `s|sent`, `s|failed`, and `c|address|name`).

## Building

`bin/pumpkin-screen` is static (musl), built with zig; see [BUILDING.md](BUILDING.md). `pumpkin-screen port [picture.pgm]` runs on a computer too, with a picture file standing in for the screen, for tests.
