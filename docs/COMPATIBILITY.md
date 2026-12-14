# Which e-readers work?

**Only one device has been tested: the basic Kindle 11th gen (2022, 1072×1448).** Every other line below is a reading of public specifications and of this code, not a test. "Might run" is not a promise.

Researched on 2026-12-14. Jailbreaks and firmware change quickly: check [kindlemodding.org](https://kindlemodding.org) before you do anything, and read the [disclaimer](../README.md#disclaimer).

The package here is built for hard-float Kindle firmware (**5.16.3 and later**), and its dock and start screens are drawn for a panel 1072 px wide.

## Kindle

| Model | Screen | Jailbreak | Status | What to expect |
|---|---|---|---|---|
| **Basic 11th gen (2022)** | 1072×1448 | yes | ✅ **Tested** | The device this is developed on |
| Paperwhite 4 (2018) | 1072×1448 | yes | ❔ Untested, might run | Same screen size. Needs firmware 5.16.3 or later |
| Basic (2024) | 1072×1448 | yes | ❔ Untested, might run | Same screen size |
| Paperwhite 5 (2021) | 1236×1648 | yes | ❔ Untested | Dock artwork and start screens need adjusting |
| Paperwhite 12th gen (2024) | 1272×1696 | yes | ❔ Untested | Dock artwork and start screens need adjusting |
| Oasis 3 (2019) | 1264×1680 | yes | ❔ Untested | Dock artwork and start screens need adjusting; page buttons are not used |
| Basic 10th gen (2019) | 600×800 | yes | ❔ Untested, expect layout problems | Dock too wide, some first-start touch targets off screen. Needs firmware 5.16.3 or later |
| Scribe (2022, 2024) | 1860×2480 | yes | ❔ Untested | Much larger screen; the pen is not supported on purpose and was not looked into |
| Colorsoft (2024) | 1264×1680, color | yes | ❔ Untested | Color screen: the display code expects 8-bit gray |
| Touch, Paperwhite 1–3, Basic 7th and 8th gen, Voyage, Oasis 1 and 2 | 600×800 to 1264×1680 | yes | 🔧 Needs a rebuild | Their firmware ends before 5.16.3 (soft-float): the package won't run |
| Scribe 3, Scribe Colorsoft, Basic, Paperwhite and Colorsoft (2025/2026 models) | various | none found yet | ⛔ Not possible yet | No jailbreak found at the time of writing |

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

Please open an issue with the model, the firmware version, what worked and what didn't, and `pumpkin/pumpkin.log` and `pumpkin/kual.log`. Look through the logs first: they can contain names of your files and places. Keep SSH open while testing, and don't turn on encryption until the passphrase screen works on your device.
