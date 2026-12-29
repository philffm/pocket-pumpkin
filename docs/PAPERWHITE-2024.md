# Kindle Paperwhite 2024 (12th generation): what was measured

Palm OS runs on this device ([INSTALL-PAPERWHITE-2024.md](INSTALL-PAPERWHITE-2024.md)). This page keeps the measurements it was brought up with; how devices are described is in [DEVICES.md](DEVICES.md). Public data: model SA568B, released 16 October 2024, 7 inch E Ink Carta 1300, 1264 x 1680, 300 ppi, frontlight with colour temperature (iFixit, the-ebook-reader.com).

## Measured on the device (23 December 2026)

Read over SSH on a Kindle Paperwhite 12th generation, firmware 5.17.0 (Kids edition, jailbroken with SpiderCat). Read-only; serial number and MAC addresses left out. The KT5 column was read the same way on the basic Kindle 11th gen.

| | KT5 (basic, 2022) | Paperwhite 2024 |
|---|---|---|
| Chip (device tree) | MT8110 "Bellatrix" | MT8113 "Bellatrix" |
| Cores | 2 x Cortex-A53 (part 0xd03), 32-bit userland | 2 x Cortex-A53 (part 0xd03), 32-bit userland |
| Max clock (cpufreq) | 1.0 GHz | 2.0 GHz |
| RAM | 486 MB | 980 MB |
| Kernel | 4.9.77-lab126 | 5.15.41-lab126 |
| glibc, userland | 2.20, 32-bit hard-float (`ld-linux-armhf.so.3`) | 2.20, 32-bit hard-float (`ld-linux-armhf.so.3`) |
| Framebuffer | `hwtcon_v2`, 8 bpp, 1072 x 2896 | `hwtcon_v2`, 8 bpp, 1272 x 3392, stride 1272 (panel 1264 x 1680) |
| Battery chip | `bd71827_bat`, `bd71827_ac`, `max20342_moisture` | the same three names |
| Touch | `goodix-ts` | `pt_mt` |
| Power key | `bd71828-pwrkey` | `bd71828-pwrkey` |
| Backlight | `sgm3756` | `fp9967-bl0`, `fp9967-bl1` (two channels) |
| Framebuffer mode (`fb0/modes`) | not read | `U:1272x1696p-0` |
| Device tree `compatible` | `mediatek,mt8110 mediatek,mt8512` (kt5.conf) | `mediatek,mt8110 mediatek,mt8512` (the same strings) |
| Bluetooth in sysfs | present | none under `/sys/class/bluetooth` (not started, or not the same stack) |
| `lipc` (powerd) | works | works |
| `device.sh` finds | KT5 | `generic` (no match, as it should be) |
| Root filesystem free | not read | 65 MB of 570 MB |
| Update programs | not read | `/usr/bin/otaupd.bck`, `/usr/bin/otav3.bck` (already renamed by the jailbreak), no update daemon running |

SSH on this device: dropbear started by Jobman, password login only. The home folder `/mnt/us` is on a FAT-like file system that shows every file as world-writable, and dropbear refuses keys from such a folder, so `authorized_keys` does not work. The frame buffer (1272 x 1696) is a little larger than the glass (1264 x 1680); the device file says how much is not shown (`screen_inset`).

## Display test (23 December 2026)

FBInk from a KOReader build (the same single program the old Kindle has, 1.06 MB, needs only libc and libm) was copied into the new Kindle's RAM and run over SSH, then deleted again.

- It names the device: `Kindle PaperWhite 6 (33X -> 0xC7F => Sangria on Bellatrix4)`, 300 dpi, `fb0` 1272 x 1696, 8 bpp, `hwtcon_v2`, 4,314,624 bytes of frame buffer memory, pixel format Y8.
- A line of text (`-f -W GC16`, font scaling x3) appeared on the screen. A first, smaller line without a flash was not seen; the second one was. So drawing works, and a first try needs a flashing GC16 refresh to be visible. That is one device and one try; the right refresh mode for our own drawing is still to be found.
- Touch (`pt_mt`, `/dev/input/event1`, read with `cat` over SSH, the Kindle's own UI running): one recording of 25 seconds caught 3 touches (56 events) in the standard multi-touch protocol (`ABS_MT_POSITION_X/Y`, `ABS_MT_TRACKING_ID`, `ABS_MT_TOUCH_MAJOR`, `SYN_REPORT`), x 55 to 1150 and y 27 to 1232 for those three touches only (the full range is not known). Three more recordings (30, 40 and 90 seconds, one of them written to a file on the Kindle itself) caught nothing although the screen was tapped. The device opens and reads without an error, so the likely reason is that the Kindle's UI holds the touch device while it runs; that is a guess, not checked. The real test is with the UI stopped, as `run.sh` does for the KT5.
- Backlight (`/sys/class/backlight/fp9967-bl0` and `-bl1`, 0 to 2047, both writable by root): the stock UI had `bl1` at 1447 and `bl0` at 0 (the system menu said level 18; `lipc` has `flIntensity`, but no `flCoolIntensity` or `flWarmIntensity`). Writing 400 to `bl1` for 6 seconds visibly dimmed the light and the old value was restored on the device, so `bl1` can be set directly through sysfs. Writing 700 to `bl0` for 8 seconds showed no change. Then the brightness and warmth sliders of the stock UI were set by hand while the two files were read: at brightness 18 and coolest warmth `bl0` was 0 and `bl1` 1447; at maximum brightness (level 24) and maximum warmth `bl0` was 1740 and `bl1` 1215. So `bl0` is the warm channel and `bl1` the cool one, `flIntensity` has levels 0 to 24, and the UI mixes both channels (the cool one goes down a little when the light gets warmer); setting a warm tone needs both values, not one. The system's own handle is the `powerd` property `currentAmberLevel` (read and write, 0 to 24; also `amberOneRawIntensity`, read only, and `amberSched*` for a schedule): setting it to 0, 12 and back to 24 by hand moved the channels to `bl0` 0 / `bl1` 1766, `bl0` 1573 / `bl1` 1622, and `bl0` 1740 / `bl1` 1215, so the Kindle mixes them itself and pocket-pumpkin's Warm light tile uses that property. Each test restored its own value from a script that ran on the Kindle.
- Battery and charger (read-only): `bd71827_bat` gave status, capacity (79 %), voltage (4.18 V), current (about -25 mA, discharging), temperature (22.6 C), health Good, charge_full 1864 mAh. The names and files match the KT5's, so its battery code may work as it is. `max20342_moisture` reads `online: 1` here; what that means on this device was not checked.
- Palm OS 1.4 (the package as released, plus `devices/pw12.conf`) was started over SSH: it runs, the Setup list and the About page draw, and a Bluetooth keyboard paired from System > Bluetooth types. Bluetooth sound works too (said by the person who tried it, no measurements).

## Jailbreak

See [JAILBREAK.md](JAILBREAK.md). Note the firmware version first and do not update to "try": newer firmware may close the jailbreak.
