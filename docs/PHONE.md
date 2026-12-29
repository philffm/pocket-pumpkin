# Phone (experimental)

Phone makes and takes calls over a SIP account: your Fritz!Box at home, sipgate, easybell, a company phone system. Get it from App Shelf (Cloud). It is experimental: the calling works, but whether you can be heard depends on your hardware.

| | |
|---|---|
| **You hear** | over Bluetooth, the same way as Listen. |
| **You speak** | (experimental) with your Bluetooth headset: see below. A USB-C headset or audio adapter is untested: the 11th gen did not switch its port to host mode for one. |
| **Without a microphone** | calls still connect and you listen; the screen says so, and the other side hears silence. |

![The Phone app in a call, with the headset level meter](phone-headset.png)

## Setting up

Phone opens on the **account** screen until there is an account; later it is under **Menu ▸ Account**. All fields are on one page: **Address** (`name@server`), **Password** (hidden; **Show** reveals what you type), **Proxy** and **Name** (both optional). Tap a field to type, then **Save**. The fields come back filled the next time; leave the password empty to keep the saved one.

The Kindle keeps the account in `/mnt/us/sip.conf` (mode 600), also across restarts and updates, and deletes the request at once. The saved password never goes back to Palm OS, so **Show** can't reveal it. Or write the file yourself over SSH:

```
SIP_USER=phil
SIP_DOMAIN=sipgate.de
SIP_PASS='the SIP password'
SIP_SERVER=sipconnect.sipgate.de   # optional: outbound proxy
SIP_NAME='Phil'                    # optional: the name the other side sees
```

### Encryption (TLS)

Without extra settings the login and the call go **unencrypted**. If your provider offers TLS, fill in **Proxy**:

| Proxy | Connects to |
|---|---|
| `tls` | the server in your address, on the usual TLS port |
| `tls:sip.example.com:5096` | this server and port |

With TLS the server's certificate is checked against the Kindle's own list, and the audio is encrypted too (SRTP). A provider with TLS but without SRTP rejects these calls; end the Proxy with `;srtp` for it (`tls:sip.example.com:5096;srtp`, or `tls;srtp`), and the audio may then go unencrypted. Calls over TLS have worked from a Kindle to an Asterisk server without SRTP (`;srtp`); encrypted audio is so far **only tried against a test server**.

The title shows **ready** once the server has accepted the login. **Menu ▸ Sign Out** deletes the file.

## Calls

- **Keypad**: type a number (or `name@server` with the keyboard: tap the number field) and **Call**. During a call the keys send tones (DTMF), for menus and voice mail.
- **Recent**: the last 50 calls, missed ones in bold; tap one to call it back.
- An incoming call rings over Bluetooth (the chime every three seconds) and fills the screen with **Answer** and **Decline**.
- In a call: **Mute**, **Keypad**, **Hang up**, and the time.

A call that doesn't get through says why on the main screen for a minute (the title reads **offline** meanwhile). `pumpkin/phone.log` keeps the server's own words.

While a call lasts, Phone switches Wi-Fi power saving off and holds 100 to 400 ms of incoming audio, against stuttering. `SIP_JITTER=200-600` in `sip.conf` holds more.

## Behind the scenes

**Bluetooth headset microphone** (experimental: narrowband sound. Calls were made on one 11th gen Kindle with 5.17.1.0.3 and one headset using the older `btphone`, where long calls could stutter; `kbt`'s microphone and calls have been used with a real headset (the owner's report), with no measurement of how it sounds to the other side): needs `btcvsd_raw.ko` and `snd-aloop.ko` from `tools/btmic` in `pumpkin/audio/`. `run.sh` loads the modules (`btvoice.sh load`). When you dial or answer, `btvoice.sh` has `kbt` open the hands-free link over the connection the music already uses and offers it as the ALSA card `Loopback`, which any app can use ([BLUETOOTH.md](BLUETOOTH.md)). Only where `kbt` does not run, the older `btphone` is used instead: Amazon's Bluetooth is stopped for the call and started again after it. If the link doesn't come up, the call goes on as before. The screen then says "Speak: Bluetooth headset", with a level meter during the call that moves about once a second (needs the Phone app built from this source; the store still has the older one).

`phone.sh` (started by `run.sh`) runs baresip, a SIP phone downloaded once from the store (1.9 MB, checked with SHA-256; licenses in [store/bin](../store/bin/README.md)). It writes baresip's account from `sip.conf` to a RAM-only folder, talks to it through a pipe (`/dial`, `/accept`, `/hangup`, `/mute`) and follows its messages. The call's sound comes out of baresip into a FIFO, and ffmpeg turns it into what `mixersink` plays over Bluetooth, like Listen. The microphone is ALSA: a USB audio card when one shows up in `/proc/asound/cards`, otherwise silence. Calls are offered in G.722 (HD voice) first, then G.711 (PCMA/PCMU), which every provider supports. HD needs the server and the other phone to allow G.722 as well (Asterisk: `allow=g722` before `ulaw`/`alaw`), and the Bluetooth headset microphone stays telephone quality either way (its link is 8 kHz). Calls use TLS and SRTP only when the Proxy field asks for it (above).

`tools/usbprobe.sh` shows whether a USB-C headset was found. Logs: `pumpkin/phone.log` and `/tmp/phone-out.log` (baresip).
