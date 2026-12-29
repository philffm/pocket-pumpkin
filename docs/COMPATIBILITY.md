# Which e-readers work?

**Two devices have been tested: the basic Kindle 11th gen, 2022 release (1072×1448), and the Kindle Paperwhite 12th gen, 2024 (1272×1696, firmware 5.17.0).** The screen library names the first `Basic 4 (Cava)`; `pumpkin/pumpkin.log` shows the name for your Kindle. One more, the Paperwhite 10th gen, is reported by a user and not checked by us. Every other line below is a reading of public specifications and of this code, not a test. "Might run" is not a promise.

Researched on 2026-12-14. Jailbreaks and firmware change quickly: check [kindlemodding.org](https://kindlemodding.org) before you do anything, and read the [disclaimer](../README.md#disclaimer).

The package here is built for hard-float Kindle firmware (**5.16.3 and later**), and its dock and start screens are drawn for a panel 1072 px wide. To try your own device, see [Getting started](#getting-started-on-another-kindle). What the scripts know about each device, and how other panel sizes look in the simulator, is in [DEVICES.md](DEVICES.md).

## Kindle

| Model | Screen | Jailbreak | Status | What to expect |
|---|---|---|---|---|
| **Basic 11th gen (2022)** | 1072×1448 | yes | ✅ **Tested** | The device this is developed on |
| Paperwhite 10th gen (PW4, 2018) | 1072×1448 | yes | 🟡 Reported by one user (December 2026) | Palm OS runs; the screen size was not recognised and a config file had to be edited. Mesh and Bluetooth not tried; our Bluetooth program is not expected to work (other Bluetooth chip). Needs firmware 5.16.3 or later |
| Basic 11th gen, 2024 release | 1072×1448 | yes | ❔ Untested, might run | Same screen size. A different device from the 2022 one, although both are called 11th gen |
| Paperwhite 5 (2021) | 1236×1648 | yes | ❔ Untested | The start screens may be misplaced |
| **Paperwhite 12th gen (2024)** | 1272×1696 | yes (SpiderCat, then Jobman) | ✅ **Tested** | Runs, with the Sharp pixel style (632×776). Without KUAL: [INSTALL-PAPERWHITE-2024.md](INSTALL-PAPERWHITE-2024.md). The warm light and Bluetooth have a device profile |
| Oasis 3 (2019) | 1264×1680 | yes | ❔ Untested | The start screens may be misplaced; page buttons are not used |
| Basic 10th gen (2019) | 600×800 | yes | 🟡 Runs in a port by a user, not checked by us | Our package is untested on it: expect layout problems and small tap targets; it needs firmware 5.16.3 or later. For older firmware see the port in [DEVICES.md](DEVICES.md#ports-by-others) |
| Scribe (2022, 2024) | 1860×2480 | yes | ❔ Untested | Much larger screen; the pen is not supported on purpose and was not looked into |
| Colorsoft (2024) | 1264×1680, color | yes | ❔ Untested | Color screen: the display code expects 8-bit gray |
| Touch, Paperwhite 1–3, Basic 7th and 8th gen, Voyage, Oasis 1 and 2 | 600×800 to 1264×1680 | yes | 🔧 Needs a rebuild | Their firmware ends before 5.16.3 (soft-float): the package won't run |
| Scribe 3, Scribe Colorsoft, Basic, Paperwhite and Colorsoft (2025/2026 models) | various | none found yet | ⛔ Not possible yet | No jailbreak found at the time of writing |

## Getting started on another Kindle

You are the first on your model: expect problems, and have a way back before you start.

1. **Jailbreak** your Kindle, following [JAILBREAK.md](JAILBREAK.md) (one way for every model: the wizard on [kindlemodding.org](https://kindlemodding.org) picks the method, and the page says what you need after it). Note your firmware version first.
2. **Set up SSH** (KOReader has a server) and check that you can log in. It is your way in if the screen freezes.
3. **Check your device.** It only reads and changes nothing:
   ```sh
   cd /mnt/us && curl -fsSLO https://raw.githubusercontent.com/philffm/pocket-pumpkin/main/tools/device-report.sh && sh device-report.sh
   ```
4. **If it says hard-float**, install the package as in the [README](../README.md) and start it from KUAL. **If it says soft-float**, the package won't run: build it yourself ([PORTING.md](PORTING.md), [BUILDING.md](BUILDING.md)).
5. **Check in this order:** the screen draws; taps land where you tap; the power button locks and unlocks; **Exit to Kindle** (in the ☰ menu) brings the Kindle screen back.
6. **Report what happened**, also if it failed: open a [device report](https://github.com/philffm/pocket-pumpkin/issues/new?template=device-report.md).

**If it hangs:** over SSH run `killall pumpkin; killall -CONT cvm awesome`, or hold the power button until the Kindle restarts.

**To remove it:** delete the folders `pumpkin` and `extensions/palmos` from the Kindle. That also deletes your Palm data.

## Memory

Amazon does not publish the RAM of its Kindles, and the specification tables found (Wikipedia's article on the Kindle, read on 2026-12-24) state it for only a few: **Voyage 512 MB, Scribe (2022) 1 GB, Colorsoft (2026) 1 GB, Scribe Colorsoft (2025) 4 GB**. For every other model in the table above it is **not published**; we do not guess it.

What Pocket Pumpkin needs was measured only in the simulator (a 64-bit build): about **80 MB** resident with Home open. The 32-bit Kindle build is smaller, and "Start (quit Kindle UI)" stops the Kindle's own interface and frees most of its memory. Expect 512 MB devices to be fine. **Under 512 MB is untried**: if you have such a Kindle, `tools/device-report.sh` prints its total memory, and a [device report](https://github.com/philffm/pocket-pumpkin/issues/new?template=device-report.md) with that line is the most useful thing you can send.

## Other e-readers

None of these has been tried, and **the Kindle package does not run on any of them**. [PORTING.md](PORTING.md) says what a port would have to replace.

| Family | Screen | How you would get in | Status | Main obstacle |
|---|---|---|---|---|
| Kobo | mostly 1072×1448 to 1404×1872 | NickelMenu or KFMon, no jailbreak | 🔧 Needs a port; probably the closest | Start, sleep, Wi-Fi and paths are Kindle-specific; screen depth and rotation |
| PocketBook | 1072×1448 to 1404×1872 | copy to the apps folder | 🔧 Needs a port | Own system interface; default toolchain is soft-float |
| reMarkable | 1404×1872 and others | SSH (Paper Pro: developer mode) | 🔧 Needs a port | reMarkable 2 needs a framebuffer shim; newer models are 64-bit |
| PineNote | 1404×1872 | open Linux | 🔧 Needs a new display driver | 64-bit, different e-ink driver |
| Onyx Boox | various | Android | ⛔ Different platform | Would be a new Android port |

## Tried it on something else?

Please open a [device report](https://github.com/philffm/pocket-pumpkin/issues/new?template=device-report.md), with the output of `tools/device-report.sh`. Look through logs before posting them: they can contain names of your files and places. Don't turn on encryption until the passphrase screen works on your device.
