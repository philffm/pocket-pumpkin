# Phone (experimental)

Phone makes and takes calls over a SIP account: your Fritz!Box at home, sipgate, easybell, a company phone system. Get it from Shelf (Cloud). It is experimental: the calling works, but whether you can be heard depends on your hardware.

| | |
|---|---|
| **You hear** | over Bluetooth, the same way as Music. |
| **You speak** | only with a USB-C headset or USB-C audio adapter with a microphone. The Kindle has no microphone of its own, and its Bluetooth only plays to headphones: their microphone can't reach it (the Kindle's stack has hands-free parts, but nothing to switch them on). The kernel has USB host and USB audio; whether the port turns into a host with an OTG adapter, and powers the headset, still has to be tried on each Kindle. |
| **Without a microphone** | calls still connect and you listen; the screen says so, and the other side hears silence. |

## Setting up

Phone ▸ **Set up…** asks for your SIP address (`name@server`), the password and, if your provider needs one, a proxy server. The Kindle writes them to `/mnt/us/sip.conf` (mode 600) and deletes the request at once; Palm OS keeps nothing. Or write the file yourself over SSH:

```
SIP_USER=phil
SIP_DOMAIN=sipgate.de
SIP_PASS='the SIP password'
SIP_SERVER=sipconnect.sipgate.de   # optional: outbound proxy
SIP_NAME='Phil'                    # optional: the name the other side sees
```

The title shows **ready** once the server has accepted the login. **Menu ▸ Sign Out** deletes the file.

## Calls

- **Keypad**: type a number (or `name@server` with the keyboard: tap the number field) and **Call**. During a call the keys send tones (DTMF), for menus and voice mail.
- **Recent**: the last 50 calls, missed ones in bold; tap one to call it back.
- An incoming call rings over Bluetooth (the chime every three seconds) and fills the screen with **Answer** and **Decline**.
- In a call: **Mute**, **Keypad**, **Hang up**, and the time.

## Behind the scenes

`phone.sh` (started by `run.sh`) runs baresip, a SIP phone downloaded once from the store (2.3 MB, checked with SHA-256; licenses in [store/bin](../store/bin/README.md)). It writes baresip's account from `sip.conf` to a RAM-only folder, talks to it through a pipe (`/dial`, `/accept`, `/hangup`, `/mute`) and follows its messages. The call's sound comes out of baresip into a FIFO, and ffmpeg turns it into what `mixersink` plays over Bluetooth, like Music. The microphone is ALSA: a USB audio card when one shows up in `/proc/asound/cards`, otherwise silence. G.711 (PCMA/PCMU) is the codec, which every provider supports; calls without TLS for now.

`tools/usbprobe.sh` shows whether a USB-C headset was found. Logs: `pumpkin/phone.log` and `/tmp/phone-out.log` (baresip).
