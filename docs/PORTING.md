# Porting to other Kindles and e-readers

This port has been run on **two devices: the basic Kindle 11th gen (2022, "KT5", 1072×1448, 300 ppi) and the Paperwhite 12th gen (2024, 1272×1696)**. Everything below about other hardware comes from reading the code, not from trying it. If you get it running elsewhere, please open an issue or a pull request with the model, firmware and logs.

Read the [disclaimer](../README.md#disclaimer) first. A porting attempt is the most likely way to end up with a frozen screen, a drained battery or a device you have to restore.

## What is tied to the hardware

PumpkinOS and the Palm apps don't know about the Kindle. The device-specific parts are:

| Part | Where | Assumes |
|---|---|---|
| Display, touch, power key, front light | `pumpkinos-kindle/libkindle/libkindle.c` | FBInk, 8 bpp, evdev multitouch, `lipc` |
| Start, stop, sleep, battery, Wi-Fi | `pumpkinos-kindle/run.sh` | Kindle firmware services, KOReader, `wlan0` |
| Screen size | `pumpkinos-kindle/pumpkin_kindle.lua` | works from the panel's size |
| Dock artwork | `dockgen/gen.py` → `dock_hi.h` | 1072 px wide panel |
| Start and passphrase screens | `bootui/`, `vault/vaultui.c` | positions laid out for 1072×1448 |
| Launcher | `pumpkinos-kindle/kual.sh`, `kual/palmos` (installed as `extensions/palmos`) | KUAL |
| Paths | most `*.sh` | `/mnt/us` |
| Updates and store | `shelf.sh`, `store/`, `dist/` | armv7 hard-float builds from this repo |

## Step 0: collect the facts

Over SSH on the device:

```sh
uname -a; cat /proc/cpuinfo | head -20
ls /lib/ld-linux*                 # ld-linux-armhf.so.3 = hard-float, ld-linux.so.3 = soft-float
ls /lib/libc-*.so                 # glibc version
fbink -e                          # screen size, bpp, rotation, device name (needs an FBInk binary)
cat /proc/bus/input/devices       # which event device is touch, which has the power key
ls /sys/class/power_supply /sys/class/net
```

Then start with the screen alone, and add input, sleep and the services one at a time. Keep a second way in (SSH) open the whole time. If the screen is stuck:

```sh
killall pumpkin; killall -CONT cvm awesome
```

Watch the battery: `run.sh` keeps the device awake, so if the power key or sleep handling fails on your model, it won't go to sleep by itself.

**Don't turn on encryption on a port** (or copy an encrypted `vfs` to it) until the passphrase screen draws and takes taps correctly on that panel. Otherwise you can't unlock your data.

## Other Kindles

Check these in order.

### 1. Toolchain

Build with the [koxtoolchain](https://github.com/koreader/koxtoolchain) release that matches the device and firmware. The one in [BUILDING.md](BUILDING.md) (`kindlehf`) is for hard-float firmware (5.16.3 and later). Older firmware is soft-float and needs a soft-float target (`kindlepw2` for Paperwhite 2 and later models, `kindle5` for the Kindle Touch and Paperwhite 1), with matching `MACHINE`, `CC` and FBInk `CROSS_TC`. The same model can be either, depending on firmware: block over-the-air updates while testing, since one that crosses 5.16.3 breaks a soft-float build. Kindles without a touchscreen can't run this, as there is no D-pad input. Don't build the shared libraries with zig: they crash the Kindle's glibc loader.

Rebuild **everything**, including the store apps in `store/apps/`. The `.prc` files hold native code for the ABI they were built for.

### 2. Screen size

By default (Sharp, [SHARP.md](SHARP.md)) the logical screen is half the panel. With *Larger* (Retro), `pumpkin_kindle.lua` computes the logical width as `544 * screen_width / screen_height`, and libkindle scales that to the panel. A different resolution therefore mostly fits by itself:

| Panel | Logical width |
|---|---|
| 600×800 | 408 |
| 758×1024 | 402 |
| 1072×1448 | 402 |
| 1236×1648 | 408 |
| 1264×1680 | 409 |
| 1860×2480 | 408 |

What doesn't scale by itself:

- **Dock:** the one-row dock is drawn for the size at hand (from the release after 1.7). The two-row dock's `dock_hi.h` is 1072×203, drawn for a 1072 px panel. On other widths libkindle stretches the small picture instead (a little softer). For a sharp one, change `HW`, `HH` and `HROW` in `dockgen/gen.py` to your panel's pixels and regenerate.
- **Start and passphrase screens:** `bootui.c` and `vaultui.c` read the panel size but place text and touch targets with fixed pixel values. Expect clipping or overlap on smaller panels; on panels 1024 px tall or less, two of the three first-start touch targets are off screen (each gives up after 20 s).
- **Apps:** they were only looked at with a 402 px wide screen. Check the edges on 408 or 409.
- **Small panels (167–212 ppi):** tap targets get physically small.

### 3. Bit depth and color

libkindle is written for 8 bpp. On other depths the picture may appear, but:

- **16 bpp:** the Graffiti and dock strip come out dark (not inverted), and dark mode does nothing.
- **32 bpp:** the strip doesn't reach the screen edges, and dark mode does nothing.
- **24 bpp:** not supported.
- **Any depth but 8:** the keyboard is drawn centered while taps are still mapped as if it were stretched, and every update refreshes the whole changed rectangle instead of only the rows that differ.

The easiest fix is to switch the framebuffer to 8 bpp before starting (FBInk ships `fbdepth` for this), and to restore the original depth and rotation before handing the screen back to the vendor UI. Color output would need more work: the screen is converted to gray.

### 4. Touch

`open_touch` takes the first of `/dev/input/event0`–`9` that reports multitouch positions. `map_touch` scales the raw values to the screen with **no rotation, axis swap or mirroring**. If taps land in the wrong place, add that transform in `map_touch`, and the same in `bootui/bootui.c` and `vault/vaultui.c`. FBInk's state has `touch_swap_axes`, `touch_mirror_x` and `touch_mirror_y` to base it on. Single-touch screens, without the multitouch axes, are not found at all. The log line `touch down phys x,y logical x,y` in `pumpkin.log` shows what arrives.

### 5. Refresh

FBInk hides most differences between the older i.MX and newer MediaTek display controllers. The waveform choices (`DU`, `GL16`, `GC16`, `A2`) and the 600 ms overlap guard in `flush` and `refresh` were tuned by eye on one panel. Expect to adjust them for ghosting or speed.

### 6. Firmware services

`run.sh` pauses the Kindle UI with `killall -STOP cvm awesome` and talks to `powerd`, `wifid`, `deviced` and `appmgrd` through `lipc`. Verify on your firmware:

- which processes draw the UI,
- that the power key is found (`power key on …` in `pumpkin.log`) and that touch comes back after waking,
- the front light range (the code assumes 0–24; some models differ), and for a model with a warm light whether powerd has `currentAmberLevel` (`lipc-get-prop com.lab126.powerd currentAmberLevel`; the Paperwhite 12th gen has, 0–24),
- page-turn buttons (Oasis, Voyage) are not read at all.

### 7. Bluetooth audio and microphone

The kernel module in `tools/btmic/kmod` must be built against Amazon's source for your exact firmware, and was written for the MediaTek chip in the test device ([BLUETOOTH.md](BLUETOOTH.md)). Leave it out of a port until everything else works. The static helpers are built for hard-float Cortex-A9 and may need other flags.

## Kobo, PocketBook, reMarkable and others

None of these has been tried. FBInk says it is tested on Kobo, Kindle, Cervantes, reMarkable and PocketBook, so the drawing layer has a starting point. Everything around it is Kindle-specific.

What every non-Kindle port needs:

1. A toolchain for that device (koxtoolchain covers several), and FBInk built for that platform: without the `KINDLE=1` used in BUILDING.md for Kobo, or with `POCKETBOOK=1`, `REMARKABLE=1` or `CERVANTES=1`.
2. A new `run.sh`: stop or pause the vendor UI and bring it back, handle sleep, battery, Wi-Fi and front light the device's own way. The `lipc` calls in `libkindle.c` (power, touch, light) need replacements too.
3. A launcher instead of KUAL.
4. Another base folder instead of `/mnt/us`.
5. Its own update and store URLs (see below).

| Device family | Notes and likely obstacles |
|---|---|
| **Kobo** | Probably the closest. Usually base folder `/mnt/onboard`, launch with NickelMenu or KFMon, the Nickel UI has to be stopped and restarted. Expect 16 or 32 bpp and, on some models, a rotated framebuffer: libkindle writes straight into it, so switch to 8 bpp portrait with `fbdepth` first. Touch axes differ between models, and old single-touch models need new input code. |
| **PocketBook** | The stock UI runs through the InkView framework, which may draw over you or need to be told you took the screen. Different paths and launcher. |
| **reMarkable** | Larger panel, pen as well as finger. reMarkable 2 needs a framebuffer shim, and the 64-bit and color models need a 64-bit build and more display work. |
| **Linux e-readers such as PineNote** | No vendor services to work around, but FBInk doesn't cover the PineNote's display driver, and it is 64-bit. This needs a new window provider. |
| **Android e-readers (Boox and others)** | libkindle doesn't apply. This would be a new Android port of PumpkinOS with its own window provider, not an adaptation. |

A cleaner way to port is to copy `libkindle` to a new module (say `libkobo`), load it from a copy of `pumpkin_kindle.lua`, and keep the device's quirks there.

## Updates and the store

`shelf.sh` downloads updates from this repository's `dist/` and apps from `store/`. Those are Kindle armv7 hard-float builds. **On a port, installing an update would overwrite your build with the Kindle one.** Before first start, point both somewhere else in `pumpkin/shelf.conf`:

```sh
SHELF_URL=https://example.com/your-fork/store
UPDATE_URL=https://example.com/your-fork/dist
```

## Test without risking the device

The [simulator](BUILDING.md#simulator) runs the same code on a Linux computer with a fake FBInk. To try another screen size, start it with `SIM_PANEL=600x800` (or build `libkindlesim` with the size added to the compiler, for example `CC="gcc -DSIM_W=600 -DSIM_H=800"`; `bootui.c` and `vaultui.c` have their own size for `make sim`). What is known per device, and what the simulator showed at other sizes, is in [DEVICES.md](DEVICES.md). It won't show waveform, touch-axis or sleep problems.

## Adding a model

1. Collect the facts with `tools/device-report.sh`.
2. Try its screen size in the simulator.
3. Make the change where the model differs (table at the top). Decide from what the device reports (panel size, bit depth, which input device), not from its model name, so that similar models benefit too.
4. Check that nothing changes on the tested device: `scale 2048/1024` in `pumpkin.log` (2725/1024 with *Larger*) and a sharp dock.
5. Add or update its row in [COMPATIBILITY.md](COMPATIBILITY.md). Mark it **Tested** only after someone has run it on that device, and say who reported it and which firmware.
