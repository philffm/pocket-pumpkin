# Kindle Paperwhite 2024 (12th generation): what we know, and the first test

Nothing in pocket-pumpkin has ever run on this device. This page keeps what is known (with where it comes from) apart from what is only a guess, and gives a first test that changes nothing on the device until the read-only steps are done. See [DEVICES.md](DEVICES.md) for how devices are described.

## Known (from public pages, December 2026)

| | |
|---|---|
| Name | Kindle Paperwhite, 12th generation, model number SA568B (iFixit) |
| Released | 16 October 2024 |
| Screen | 7 inch, E Ink Carta 1300, 1264 x 1680, 300 ppi, frontlight with colour temperature |
| Storage | 16 GB (32 GB in the Signature Edition, sources differ) |
| Water | IPX8 |

Sources: iFixit (Kindle Paperwhite 12th Gen), the-ebook-reader.com (12th gen specs summary), TechRadar and T3 reviews.

## Measured on the device (23 December 2026)

Read over SSH on a Kindle Paperwhite 12th generation, firmware 5.17.0 (Kids edition, jailbroken with SpiderCat). Read-only; serial number and MAC addresses left out. The KT5 column was read the same way on the basic Kindle 11th gen.

| | KT5 (basic, 2022) | Paperwhite 2024 |
|---|---|---|
| Chip (device tree) | MT8110 "Bellatrix" | MT8113 "Bellatrix" |
| Cores | 2 x Cortex-A7 (part 0xd03), 32-bit | 2 x Cortex-A7 (part 0xd03), 32-bit |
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

What this means:
- The clock and RAM are the device's own numbers (cpufreq maximum, `/proc/meminfo`). How fast Palm OS runs there is still to be measured.
- The project's own `device.sh report` ran on it (copied to RAM, removed again) and found the device as `generic`, so the KT5 values are not applied by mistake.
- Same CPU core, same glibc, same 32-bit userland: our 32-bit ARM binaries should start. Not tried yet.
- The battery chip names match the KT5's, so the battery paths may work as they are. Touch and backlight names differ.
- `fb0` has the same driver name as on the KT5, with a larger buffer. Whether FBInk and our drawing code work on it is still untested.
- SSH on this device: dropbear started by Jobman, password login only. The home folder `/mnt/us` is on a FAT-like file system that shows every file as world-writable, and dropbear refuses keys from such a folder, so `authorized_keys` does not work.

## Display test (23 December 2026)

FBInk from a KOReader build (the same single program the old Kindle has, 1.06 MB, needs only libc and libm) was copied into the new Kindle's RAM and run over SSH, then deleted again.

- It names the device: `Kindle PaperWhite 6 (33X -> 0xC7F => Sangria on Bellatrix4)`, 300 dpi, `fb0` 1272 x 1696, 8 bpp, `hwtcon_v2`, 4,314,624 bytes of frame buffer memory, pixel format Y8.
- A line of text (`-f -W GC16`, font scaling x3) appeared on the screen. A first, smaller line without a flash was not seen; the second one was. So drawing works, and a first try needs a flashing GC16 refresh to be visible. That is one device and one try; the right refresh mode for our own drawing is still to be found.
- Touch (`pt_mt`, `/dev/input/event1`, read with `cat` over SSH, the Kindle's own UI running): one recording of 25 seconds caught 3 touches (56 events) in the standard multi-touch protocol (`ABS_MT_POSITION_X/Y`, `ABS_MT_TRACKING_ID`, `ABS_MT_TOUCH_MAJOR`, `SYN_REPORT`), x 55 to 1150 and y 27 to 1232 for those three touches only (the full range is not known). Three more recordings (30, 40 and 90 seconds, one of them written to a file on the Kindle itself) caught nothing although the screen was tapped. The device opens and reads without an error, so the likely reason is that the Kindle's UI holds the touch device while it runs; that is a guess, not checked. The real test is with the UI stopped, as `run.sh` does for the KT5.
- Backlight (`/sys/class/backlight/fp9967-bl0` and `-bl1`, 0 to 2047, both writable by root): the stock UI had `bl1` at 1447 and `bl0` at 0 (the system menu said level 18; `lipc` has `flIntensity`, but no `flCoolIntensity` or `flWarmIntensity`). Writing 400 to `bl1` for 6 seconds visibly dimmed the light and the old value was restored on the device, so `bl1` can be set directly through sysfs. Writing 700 to `bl0` for 8 seconds showed no change. Then the brightness and warmth sliders of the stock UI were set by hand while the two files were read: at brightness 18 and coolest warmth `bl0` was 0 and `bl1` 1447; at maximum brightness (level 24) and maximum warmth `bl0` was 1740 and `bl1` 1215. So `bl0` is the warm channel and `bl1` the cool one, `flIntensity` has levels 0 to 24, and the UI mixes both channels (the cool one goes down a little when the light gets warmer); setting a warm tone needs both values, not one. The system's own handle is the `powerd` property `currentAmberLevel` (read and write, 0 to 24; also `amberOneRawIntensity`, read only, and `amberSched*` for a schedule): setting it to 0, 12 and back to 24 by hand moved the channels to `bl0` 0 / `bl1` 1766, `bl0` 1573 / `bl1` 1622, and `bl0` 1740 / `bl1` 1215, so the Kindle mixes them itself and pocket-pumpkin's Warm light tile uses that property. Each test restored its own value from a script that ran on the Kindle.
- Battery and charger (read-only): `bd71827_bat` gave status, capacity (79 %), voltage (4.18 V), current (about -25 mA, discharging), temperature (22.6 C), health Good, charge_full 1864 mAh. The names and files match the KT5's, so its battery code may work as it is. `max20342_moisture` reads `online: 1` here; what that means on this device was not checked.
- Palm OS 1.4 (the package as released, plus `devices/pw12.conf`) was installed in `/mnt/us/pumpkin` and started over SSH: it runs, the Setup list and the About page draw, and a Bluetooth keyboard was paired and connected from System > Bluetooth and types. Seen on the screen: two lines were too long (the setup line of Sync and the device name on About; the Bluetooth device name is cut too late), fixed in the source but not yet on the device.
- Bluetooth sound works too (said by the person who tried it, no measurements). Microphone over Bluetooth: not tried.
- Not tested: the warm light bars, encryption, reading and everything not mentioned above.

## Not known (do not assume)

- **Which refresh mode our own drawing should use** (FBInk drew a flashing GC16 line; the first non-flashing line was not seen).
- **Whether our binaries and Palm OS run.** Expected, not tried.
- **How the touch chip (`pt_mt`) and the two-channel backlight are driven**, and the battery and charger sysfs files beyond their names. The names in `devices/kt5.conf` are the KT5's.
- **Codename.** The device tree says "Bellatrix" for both machines, the firmware string says `bellatrix4`; there is no separate name yet.

## Jailbreak: check before anything else

Reports on MobileRead (2025) say firmware 5.18.1 broke WinterBreak on 12th gen devices, a later report says 5.18.5.0.1 can still be jailbroken, and a new device may ship with an early firmware that works. Those reports are from 2025 and single posts: read the current MobileRead jailbreak thread for your firmware version before updating or registering anything, and do not update the firmware to "try". Without a jailbreak nothing here can run.

## First test (read-only until step 4)

1. **Write down** the firmware version (Settings, Device Options, Device Info). Do not update it.
2. **Jailbreak** only by the method the MobileRead thread gives for that exact version. This is outside this project.
3. **Install KUAL and a way to get a shell** (SSH over USB or Wi-Fi, as for the KT5). Check the shell works.
4. **Run the hardware report without installing pocket-pumpkin:** copy only `pumpkinos-kindle/device.sh` and the `devices/` folder to the Kindle, then `sh device.sh report`. It writes `PALM/System/hardware` (model, firmware, kernel, CPU, memory, framebuffer sizes, which sysfs paths exist, input device names, power supply names, glibc, whether lipc answers). It leaves out serial numbers, MAC addresses and Wi-Fi names. Send that file.
5. **Also, read only:** `uname -a`, `cat /proc/cpuinfo`, `cat /proc/meminfo`, `ls /lib/libc*`, `file` of any 32-bit binary from the KT5 package to see whether it can start (`/lib/ld-linux-armhf.so.3` present?), `ls /sys/class/graphics/fb0 /sys/class/power_supply /sys/class/thermal`, `cat /sys/class/graphics/fb0/virtual_size`.
6. **Only after reading that:** decide whether to try the 32-bit FBInk build on the screen. Start with a single FBInk test text, not Palm OS.

## What to expect in the simulator meanwhile

The panel is larger (1264 x 1680 against 1072 x 1448). `DEVICES.md` has a section on other panel sizes, with what scales and what does not, from the simulator run at that size.

## When we have the report

Add `devices/<name>.conf` from it (values found, `# unknown` for the rest), then step by step: screen and touch, light and battery, Wi-Fi, last Bluetooth, wake-up and sound. Each step gets its own test file.
