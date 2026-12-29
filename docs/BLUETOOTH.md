# Bluetooth: sound, keyboard, calls and nodes

Experimental. The Kindle has no microphone and Amazon's Bluetooth stack only plays to headphones. Our own program, **`kbt`**, speaks to the Bluetooth chip itself (HCI, with no Bluetooth library) and does what Amazon's stack does not: sound, a keyboard, calls with a headset's microphone, and a link to a mesh node, all at once.

## How it sounds

The owner's impression from daily use (December 2026): sound through `kbt` is surprisingly enjoyable to listen to, better than with Amazon's own Bluetooth driver on the same Kindle and, to their ears, better than on their Android phone. The headset's microphone and calls have been used with it too. This is a listener's judgement, not a measurement.

## State (29 December 2026)

Tried on: **Kindle 11th generation basic, firmware 5.17.1.0.3, kernel 4.9.77-lab126, MediaTek MT8110 / MT8512**, with REDMI Buds 8 Lite, a Marshall MAJOR V (sound, battery, volume changed on the headphones), a classic Bluetooth keyboard and a LilyGo T-Echo running MeshCore.

| | State |
|---|---|
| Sound to a speaker (A2DP, SBC), speaker volume keys, play/pause/skip from the speaker | works |
| A classic keyboard at the same time as the speaker | works; a keyboard that went away is looked for again every 30 seconds for ten minutes |
| Calls and voice input through a headset (`hfp.h`) | used with a real headset (the owner's report); no measurements of what the other side hears |
| Low Energy scan (Monitor app, Sensors, Bluetooth) | works |
| A MeshCore node over Bluetooth Low Energy (Mesh app, [MESH.md](MESH.md)) | works with a T-Echo: pairing with the number on its screen, then messages |
| A mouse: a pointer (left button taps, right button menu, wheel pages); a page turner while a book is open in Reader | classic Bluetooth and Low Energy mice; `libkindle/pointer.h` draws it from what `kbt` sends to `/tmp/pumpkin-mouse`. A classic (not Low Energy) mouse still counts as a keyboard, so the on-screen keys stay away with it. Tested in the simulator and against fake devices only |
| A Nintendo Switch controller as a page turner: A/B, shoulder buttons and d-pad right/down turn on, X/Y and d-pad left/up go back | built from the [public notes](https://github.com/dekuNukem/Nintendo_Switch_Reverse_Engineering), tested only against a fake peer |
| Low Energy keyboards and remotes, other Low Energy devices | not spoken |
| Music while the old, BTstack microphone is in use | no: that is why `kbt` does both |

## kbt

`tools/kbt/kbt.c` is one program, started by `pumpkinos-kindle/kbt.sh` from `keyboard.sh` and kept running while Palm OS runs. It is the default where it can run (`sh kbt.sh can` decides: the chip device must be there, `bluetooth/kbt.off` must not exist, and it must not have failed since the last start). Everywhere else Palm OS keeps Amazon's way, and the reason is in `bluetooth/kbt.log`.

What it does, on one radio, at the same time:

- **Sound**: A2DP (SBC) to a speaker or headphones, fed by `audio.sh` through a pipe; the speaker's own volume (absolute volume), and its play, pause and skip keys reach Listen (AVRCP). Apple-style media keys F7 to F12 on a keyboard do the same.
- **Keyboard**: a classic (HID) keyboard, turned into a Linux input device (`/dev/uhid`) that libkindle reads. It is paired with the number to type on the keyboard; the keys are imported from kindle-hid-passthrough's pairing store when that is installed. The layout follows the on-screen keyboard (German, or English for every other choice).
- **Calls and voice input** (`tools/kbt/hfp.h`): the headset that plays the music stays connected; kbt is the hands-free audio gateway itself (its own RFCOMM, service discovery and AT answers; the voice goes through `btcvsd_raw` as described below). Tones are mixed into the call and the music pauses.
- **Low Energy**: an active scan (`lescan`, 30 seconds a time) whose list the Monitor app shows with name, signal, maker, whether a serial service (Nordic UART) is offered and whether the device can be connected. **One** Low Energy link: connect, pair with a typed number (legacy pairing, key kept in `/var/local/kbt/lekeys`, readable by root only, never logged), find the serial service and carry one frame per write or notification through the local socket `/var/local/kbt/mesh.sock`. Only the Mesh app uses it. See [MESH.md](MESH.md).
- **A Low Energy mouse** (`hog.h`): the search lists it, pairing needs no number ("just works"), and its buttons, movement and wheel are read. A sleeping mouse does not call, so a connect is left waiting at a low duty. It has its own Low Energy session, so it stays connected beside a mesh node or a bitchat phone (one of those two at a time). The chip allows only one connect in the making: a waiting mouse makes way and waits again afterwards. A second connection at once is tested against the fake chip only, and what it costs the battery is not measured.

Settings: Quick settings has a tile for Bluetooth with its own settings icon, and System > Bluetooth is one list for speakers and keyboards (connect, disconnect, forget, "Add device"). `kbt.sh` takes requests from the System app in `PALM/Keyboard/request` and writes what kbt knows to `PALM/Keyboard/state`; the commands of kbt itself are in the head of `kbt.c` (`/var/local/kbt/ctl`).

Files: `bluetooth/kbt` (the program, with a [README](../pumpkinos-kindle/bluetooth/README.md)), `bluetooth/kbt.log` (states, counts, and once every 30 seconds while keys come how long kbt held a key report; never key codes, pairing numbers or message text), `bluetooth/kbt.off` (create it to go back to Amazon's stack). Its state, the pairing keys and the Low Energy key are in `/var/local/kbt`. Build with `tools/kbt/build.sh` (static, musl, armv7); `tools/kbt/test_peer.py` stands in for the chip, a speaker, keyboards, a headset and a Low Energy node (65 checks, also under qemu).

**Things that were learnt the hard way** (they are comments in the code too): on this chip an ACL packet for a Low Energy link must go out with the packet-boundary flag "not flushable" (BTstack does the same), otherwise the chip keeps it and never reports it sent; the chip reports a new Low Energy connection twice (plain and enhanced); the LE scan is active, so devices see the Kindle asking; one Low Energy node takes one client, so close the phone's app first.

**Keyboard shortcuts** (Palm OS with a keyboard, from `libkindle`): alone Cmd or the Windows key goes Home; with Space it opens Search, with Tab the app before, with M the menu, with L it locks, with 1 to 4 the four app buttons, with A, C, X, V select all, copy, cut and paste in a text field, and with another letter the menu command that has it. Menus show the key for each command while a keyboard is connected, and holding Cmd for a moment shows a sheet with all of them. Tab moves between the buttons of an app. In an open menu the arrows (or Tab) move, Return picks and Esc closes. The passphrase at startup still has to be typed on the screen.

### If kbt does not start

`bluetooth/kbt.log` says why. Then Palm OS uses the old way (Amazon's stack for sound, kindle-hid-passthrough for a keyboard, `btphone` where installed) until it is started again. A keyboard that was left on comes back with Palm OS.

### Another Kindle or e-reader

What is specific to the test device, all near the top or bottom of `kbt.c` and `kbt.sh`:

| What | Here | On another device |
|---|---|---|
| Way to the chip | `/dev/stpbt`, plain H4 (`hci_open`) | a UART or an HCI user-channel socket (BlueZ), with its own open call |
| Chip settings | MediaTek commands `0xfc1a` (address), `0xfc79`, `0xfc93`, `0xfc7a` (`setup_chip`) | leave out, or that maker's firmware upload and settings |
| Stopping the maker's stack | `stop btmanagerd`, `stop acsbtfd` (`kbt.sh`) | the services of that system |
| Old pairings | `/var/local/zbluetooth/bt_config.conf`, kindle-hid-passthrough's files | that system's store, or pair again |
| Keyboard into the system | `/dev/uhid` | the same, if the kernel has it |
| Low Energy buffers | the chip's own (`0x2002`), packet flag as above | read them the same way; some chips share the classic ones |

kbt is built with its own SBC encoder, CVSD, HFP and AES (for the Low Energy pairing); nothing of BTstack is in it, which is why it can ship in the package. The static build links musl (`pumpkin/licenses/THIRD_PARTY.txt` in the package).

## The microphone path in detail

Voice does not go over HCI on this chip. It goes through a small kernel module that reads the chip's voice buffer, and an ALSA loopback card for the apps. This is the same for `kbt` and for the older `btphone`.

### How the older way works (btphone)

Only one program can own the Bluetooth chip (`/dev/stpbt`). Amazon's `btmanagerd` owns it normally and plays the music. While the microphone is needed, `btvoice.sh` stops `acsbtfd` and `btmanagerd`, runs `btphone`, and starts them again however it ends. The headset disconnects and reconnects each time.

```
headset ⇄ chip ──ACL (pairing, hands-free control)──→ /dev/stpbt ──→ btphone (BTstack)
              └─voice (CVSD)──→ shared memory ──→ btcvsd_raw.ko → /dev/btcvsd ──→ btphone
                                              btphone ⇄ snd-aloop (ALSA card "Loopback") ⇄ baresip, any app
```

- **btphone** (`tools/btmic/btphone.c`) is a hands-free "phone" (audio gateway) on [BTstack](https://github.com/bluekitchen/btstack). It takes the address and pairing key from `/var/local/zbluetooth/bt_config.conf` (the key is stored byte-reversed there) and never prints the key. The chip needs Amazon's address and vendor commands (`0xfc1a`, `0xfc79`, `0xfc93`, `0xfc7a`) after a reset. It decodes and encodes CVSD (`cvsd.h`), and can cut what you say into utterances for the call mode.
- **btcvsd_raw.ko** (`tools/btmic/kmod/`, GPL-2.0) moves the voice bytes. Voice does **not** go over HCI on this chip: tried three ways (legacy and enhanced synchronous connection with the HCI data path, and steady transmit), with no packet ever completed or received. MediaTek puts it into shared memory and an interrupt, which mainline drives with `mtk-btcvsd`; Amazon's kernel has ALSA SoC off, so this small module reads and writes that memory directly.
- **snd-aloop.ko** is the kernel's own loopback sound card. While `btvoice.sh call` runs, any app records the headset from `plughw:Loopback,1,0` and plays into it on `plughw:Loopback,0,1`.
- **btvoice.sh** (`pumpkinos-kindle/`): `load`, `can`, `record`, `talk`, `call`.
- **Apps:** the Claude app ([CLAUDE-APP.md](CLAUDE-APP.md)) and the Phone app ([PHONE.md](PHONE.md)). Recorded speech goes to your own computer and is turned into text there with [whisper.cpp](https://github.com/ggml-org/whisper.cpp).

### Other Kindles

**Only the device above has been tried.** What is tied to it:

- **The kernel modules** are built against Amazon's source for that firmware. A module built for another kernel is refused by `insmod`; nothing else happens. Each firmware needs a check, and another version number needs a rebuild.
- **The voice path** is MediaTek's. It needs the device tree node `mtk-btcvsd-snd@18050000` (in Amazon's `mt8512.dtsi`). Without it the module loads but `/dev/btcvsd` doesn't appear, and the apps say there is no microphone. Kindles with other system chips need a different driver; on some chips voice may go over HCI, which would need no module at all. Neither has been tried.
- **The rest** assumes Amazon's stack as above (`btmanagerd`, `acsbtfd`, `/dev/stpbt`, `bt_config.conf`).

To see what another Kindle has, run `tools/scoprobe.sh` on it (read-only; the output goes to `/mnt/us/scoprobe.txt`). Reports are welcome.

### Building the modules and btphone

The kernel modules (`btcvsd_raw.ko`, `snd-aloop.ko`) and `btphone` are **not** in the package: they depend on the exact firmware and on a licence that rules out redistribution (BTstack). `kbt` and `kbt.sh` are in the package.

**btphone** (zig from `./setup.sh`):

```sh
git clone https://github.com/bluekitchen/btstack
tools/btmic/build.sh btstack
```

BTstack's licence allows **personal, non-commercial use** without a commercial licence from BlueKitchen. BTstack is not part of this repository.

**Kernel modules** (Linux; an arm-linux-gnueabihf GCC 9):

1. Get Amazon's source for your firmware from their [source code notice](https://www.amazon.com/gp/help/customer/display.html?nodeId=200203720) page (for 5.17.1.0.3: `Kindle_src_5.17.1.0.3_4351890007.tar.gz`) and unpack `linux-4.9.tar.gz` from it.
2. Take the running kernel's config: `zcat /proc/config.gz > .config` (on the Kindle), then `make olddefconfig`.
3. Build the kernel once, for `Module.symvers`:
   ```sh
   export ARCH=arm CROSS_COMPILE=arm-linux-gnueabihf- LOCALVERSION=
   make CC=arm-linux-gnueabihf-gcc-9 HOSTCC=gcc-9 olddefconfig
   make CC=arm-linux-gnueabihf-gcc-9 HOSTCC=gcc-9 KCFLAGS="-w -I$PWD/drivers/devfreq" vmlinux
   ```
4. `make ... M=/path/to/tools/btmic/kmod modules`. For `snd-aloop.ko`, copy `sound/drivers/aloop.c` as `snd-aloop.c` next to a Makefile with `obj-m += snd-aloop.o` and build it the same way.
5. Before loading, compare: `modprobe --dump-modversions x.ko` against `Module.symvers`, and the vermagic with a module from the Kindle (`4.9.77-lab126 SMP preempt mod_unload modversions ARMv7 p2v8` here).

**Install:** copy `btphone`, `btcvsd_raw.ko` and `snd-aloop.ko` to `pumpkin/audio/`, and the scripts from `pumpkinos-kindle/`. `run.sh` loads the modules at each start of Palm OS.

### Tools used to find all this

`tools/scoprobe.sh` (where voice would go), `tools/btsnoop.sh` and `tools/btsnoop_read.py` (log Amazon's Bluetooth traffic; the log holds the pairing key, never share it).

## bitchat over Bluetooth

While Chat shows "Around you", the channel helper writes `bc on` to `/var/local/kbt/ctl` (and `bc off` on leaving;
kbt also stops three minutes after the last `bc on`). kbt scans ten seconds out of every thirty, with a random address
of its own, and connects to the first bitchat phone it hears (no pairing). It subscribes to bitchat's characteristic and
appends every notification, in hex, to `/var/local/kbt/bc.rx`; `bc` holds how many devices it heard in the last 90 s.

The helper reads `bc.rx`: announcements whose signature verifies give names (bitchat signs the packet with ttl 0 and no
signature, filled up to a block size; the released app pads, the current source does not say so), public messages give
their text; compressed and fragmented packets are put together. Message signatures are not checked yet.

Writing ("Around you" > Write): the helper makes keys of its own (`ble-key` in the cache), and only when a first message
is written sends a signed announcement with the nickname, then the signed public message, through kbt
(`bcsend HEX` on the control pipe, a write without response). Everyone in range can read it. The Kindle still does not
advertise, so it only reaches phones it is connected to and those they pass it on to. 
Private messages: tap a name. The two exchange keys (Noise XX, `pumpkinos-kindle/chat/noise.h`, checked against the
published test vector) and then send each other encrypted messages; the other side may start as well. While a
Bluetooth chat is open the Kindle announces itself with its nickname, so that others can write to it; "Around you"
alone stays silent. Not there: pictures and files, read receipts, verifying a person's key.

Pictures (received only): a picture sent in a public or private bitchat chat shows as "Picture. Tap to see it." Only the tap converts it, with `bin/imgdither` as an unprivileged user with time and memory limits, to 16 grays with error diffusion (at most 304 x 330). Eight are kept; older ones are overwritten. Not yet tried with a real phone.

## AirPods (reading tried on AirPods Pro 2; setting and auto-pause not yet)

For a paired device whose name contains "AirPods", `kbt` opens Apple's accessory channel (L2CAP PSM 0x1001) once the link is encrypted. It reads the battery of each bud and the case, the ear detection, the listening mode and conversational awareness, and writes them to the state file as an `ap|` line. Commands: `aap anc 1|2|3` (off, noise cancelling, transparency), `aap aware 0|1`, `aap auto 0|1` (pause what Listen plays when a bud comes out, and go on when it is back; on by default). The AirPods keep mode and awareness themselves, so other devices see the change.

The protocol is as described by [LibrePods](https://github.com/librepods-org/librepods) (GPL-3.0), mostly from AirPods Pro 2; the code is our own. The Earbuds app (`apps/Earbuds`) shows all this; the Bluetooth page of System has a Settings button beside connected AirPods.

## Battery of headsets and speakers

`kbt` asks a few seconds after connecting. Which way answers depends on the device; all but the last two are published.

| Way | Where it is described | Notes |
|---|---|---|
| Hands-free indicator `AT+BIEV=2,n` | Hands-Free Profile 1.7, HF indicators (Bluetooth SIG) | 0 to 100. Optional for the device. |
| `AT+IPHONEACCEV` | Apple's Accessory Design Guidelines | 0 to 9, after `AT+XAPL`. |
| `AT+XEVENT=BATTERY,level,levels` | As Android reads it (Plantronics and others) | The level counts from 0. Tested against our fake only. |
| Google Fast Pair Message Stream | [messagestream](https://developers.google.com/nearby/fast-pair/specifications/extensions/messagestream), [deviceinformation](https://developers.google.com/nearby/fast-pair/specifications/extensions/deviceinformation) | RFCOMM service `df21fe2c-...`; group 3 code 3, sent by the device on its own. Asked only when hands-free told nothing. Tested against our fake only. |
| Low Energy Battery Service (0x180F) | Bluetooth SIG | Mice. |
| AirPods, Xiaomi/Redmi buds | Reverse engineered, see the sections here | Their own channels. |

The log says which way was tried for which device, and what a device asks us for (`sdp: asked for ...`).

A headset may read our own record as the phone's side of hands-free (`sdp: asked for 111f`, the Audio Gateway), so `kbt` answers with one. A Marshall MAJOR V says nothing on the link until it has read it; with the record it reports its battery (read on the device, 29 December 2026).

## Xiaomi and Redmi buds (battery of each bud read on REDMI Buds 8 Lite; the case value is unchecked)

For an audio device named "REDMI Buds", "Redmi Buds" or "Xiaomi Buds", `kbt` opens the buds' own channel (RFCOMM, service 0xFD2D) a few seconds after connecting and every five minutes, signs in, asks for the battery and closes it. A call closes it first. The result is the `xb|` line in the state: address, then level and charging for left, right and case. Nothing is written to the buds' settings. The frame layout and the sign-in (`tools/kbt/xiaomi_auth.h`, a port, licence kept in the file) come from [redmi-buds-linux](https://github.com/creeperkafasi/redmi-buds-linux) (MIT), the battery question from [Komimi](https://github.com/muirbil/Komimi) (MIT).

## Beacon (Find My network)

`kbt` can tell passing Apple devices where the Kindle is (`tools/kbt/findmy.h`, app **Beacon**, `apps/Beacon`). Key scheme and advertisement follow [findmykindle](https://github.com/DroidThug/findmykindle) (MIT), so its computer program makes the key and reads the locations; the code is our own.

- **Set up:** make a Custom Key in findmykindle, copy `findmy_seed.txt` to the Kindle's drive, open **Beacon**, tap **Import**, switch it on. The file is moved to `/var/local/kbt/findmy.seed` (root only). Keep `accessory.json` on the computer.
- **When it sends:** once a second while Palm OS runs and Bluetooth is on, pausing while kbt scans or connects. It does not wake a sleeping Kindle, so with power saving on it stops while the Kindle sleeps. A new address every 15 minutes, from the clock.
- **Only Apple.** Google's Find Hub is not supported.
- **Use it for your own devices only.** It has no anti-tracking features beyond the changing address: who has the key file can follow the Kindle.
- **Where is it:** `tools/findmy_where.py` (needs [FindMy.py](https://github.com/malmeloo/FindMy.py), Python 3.10 to 3.14) reads `accessory.json`, signs in to your Apple Account on your computer and prints the last place seen.
- **Tested:** against a stand-in chip; the keys agree with FindMy.py and the curve maths with OpenSSL. Not yet against Apple's network. A first sign-in with FindMy.py 0.10.2 failed on 28 December 2026 ([its issue 286](https://github.com/malmeloo/FindMy.py/issues/286)), so reading locations does not work for now.

Xiaomi and Redmi are trademarks of Xiaomi. AirPods and Find My are trademarks of Apple Inc. This project is not made or endorsed by Apple.
