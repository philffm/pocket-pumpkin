# Bluetooth headset and microphone

Experimental. The Kindle has no microphone and Amazon's Bluetooth stack only plays to headphones. This is how a Bluetooth headset's microphone works anyway: **no custom kernel**, two loadable modules and one program.

## State (13 December 2026)

Tried on one device: **Kindle 11th generation, firmware 5.17.1.0.3, kernel 4.9.77-lab126, MediaTek MT8110 / MT8512**, with REDMI Buds 8 Lite.

| | State |
|---|---|
| Pairing key from Amazon's stack, hands-free link, voice link | works |
| Microphone: recording from the headset | works |
| Speaker: audio into the headset over the voice link | sent without errors (test beeps) |
| Claude app, **Mic** (speak, the computer turns it into text) | works end to end |
| Claude app, **Call** (conversation, Claude's answer spoken) | built, parts tested on the Mac, **not yet tried on a Kindle** |
| Phone app with the headset, level meter | built; the audio path was tested with a local test call and test tones, **not yet in a real call** |
| Music while the microphone is in use | no, see below |

## How it works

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

## Other Kindles

**Only the device above has been tried.** What is tied to it:

- **The kernel modules** are built against Amazon's source for that firmware. A module built for another kernel is refused by `insmod`; nothing else happens. Each firmware needs a check, and another version number needs a rebuild.
- **The voice path** is MediaTek's. It needs the device tree node `mtk-btcvsd-snd@18050000` (in Amazon's `mt8512.dtsi`). Without it the module loads but `/dev/btcvsd` doesn't appear, and the apps say there is no microphone. Kindles with other system chips need a different driver; on some chips voice may go over HCI, which would need no module at all. Neither has been tried.
- **The rest** assumes Amazon's stack as above (`btmanagerd`, `acsbtfd`, `/dev/stpbt`, `bt_config.conf`).

To see what another Kindle has, run `tools/scoprobe.sh` on it (read-only; the output goes to `/mnt/us/scoprobe.txt`). Reports are welcome.

## Building

Nothing of this ships in the package or the store yet.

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

## Next: one Bluetooth stack for music and microphone

**All sound goes through `audio.sh`**, over this stack when it can: music, radio and the alarm. It opens `btmusic` at the first song (your alarm speakers first), keeps it for 30 minutes after the last sound (the stream pauses after 3 s of silence), and gives the chip back for pairing, for the microphone, when the speaker leaves and when Palm OS closes. When no speaker answers, the Kindle's own stack plays, as before. A file `PALM/Audio/amazon` turns our stack off. The headset's play, pause and skip buttons reach the Music app (AVRCP). Limits: the headset's volume is its own, and system sounds are left out while music plays.

Started: `btmusic` (`tools/btmic/btmusic.c`) plays 44.1 kHz audio to the headset over A2DP; a test tone played on the Kindle. The plan: let our program play the music too (A2DP on BTstack), so Amazon's stack is stopped once and the headset never has to reconnect. That means taking over music playback (instead of `mixersink`), the headset's volume and buttons, and probably pairing. See [AUDIO.md](AUDIO.md) for how sound works today.

## Tools used to find all this

`tools/scoprobe.sh` (where voice would go), `tools/btsnoop.sh` and `tools/btsnoop_read.py` (log Amazon's Bluetooth traffic; the log holds the pairing key, never share it).

## A real keyboard

Palm OS types with a Bluetooth keyboard when [kindle-hid-passthrough](https://github.com/zampierilucas/kindle-hid-passthrough) is installed on the Kindle. That program is made by others, is not part of this package, and does the Bluetooth work; read its advice on having a way back in before installing it.

System > Bluetooth > Keyboard turns it on, searches, pairs (with the number to type on the keyboard) and forgets. `keyboard.sh` talks to the program's web interface on the Kindle itself, and libkindle reads the keyboard from `/dev/input`. While it is on, expect no sound over Bluetooth and more battery use. The program stops some of the Kindle's Bluetooth services and does not start them again, so restart the Kindle to get Bluetooth sound back. What Palm OS turned on is turned off again when Palm OS ends.

The layout follows the on-screen keyboard's setting: German, or English for every other choice. Ctrl and Cmd work the same: alone Cmd or the Windows key goes Home; with Space it opens Search, with Tab the app before, with M the menu, with L it locks, with 1 to 4 the four app buttons, with A, C, X, V select all, copy, cut and paste in a text field, and with another letter the menu command that has it (A, C, X and V only edit). There is no undo yet. A keyboard that was left on comes back with Palm OS. In an open menu the arrows (or Tab) move, Return picks and Esc closes. The passphrase at startup still has to be typed on the screen.

Tested only in the simulator, against a stand-in for the program and a virtual keyboard.
