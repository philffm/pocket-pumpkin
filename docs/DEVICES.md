# Devices: one list of what each Kindle has

Palm OS has run on **two devices: the basic Kindle 11th gen, 2022 release ("KT5"), and the Kindle Paperwhite 12th gen, 2024 ("pw12", firmware 5.17.0)**. The basic Kindle of 2024 is the next candidate. To make room for more, the values the helper scripts need about the hardware live in one place, `pumpkinos-kindle/devices/`, and `pumpkinos-kindle/device.sh` picks the right file. The profiles `kt5.conf` and `pw12.conf` have run on those two; `generic.conf` is for any other Kindle. What is not verified is listed [below](#what-is-not-verified).

## Ports by others

| Device | By | State |
|---|---|---|
| Basic Kindle 10th gen (2019, "KT4"), firmware before 5.16.3 ("soft float") | [u/VVr3nch](https://www.reddit.com/user/VVr3nch) | Their own build, installed and in use; not part of our package and not tried by us. It needs programs built for the older "soft float" firmware. Four of their fixes are in our code since 1.7.1. Bluetooth tried only for music. |

## The files

- `devices/<model>.conf`: one file per known device, `key value` per line. `#` starts a comment, also after a value (a space before it). A key without a value, or only in a comment, is not known.
- `devices/generic.conf`: a device nobody has described. It sets nothing but a name.
- `device.sh`: finds the model, reads its file, and gives the values out as `DEV_<KEY>` (the key in capitals: `battery_dir` is `DEV_BATTERY_DIR`), plus `DEV_MODEL` (the file's name), `DEV_NAME` and `DEV_MATCH` (how it was found). The keys `model`, `match`, `root`, `palm`, `confdir`, `logdir` and `wait` are kept for device.sh itself and ignored in a file.

| Key | Meaning | KT5 |
|---|---|---|
| `name` | shown in System > About | Kindle 11th gen basic (2022) |
| `serial_prefix` | start of the serial number in `/proc/usid`; may come more than once | not known |
| `fbink_name` | what the screen library (FBInk) calls the device in its log | `Basic 4 (Cava)` |
| `match_battery`, `match_panel` | the fingerprint: this power supply exists and the panel has this size | `bd71827_bat`, `1072x1448` |
| `panel_width`, `panel_height`, `panel_dpi`, `panel_bpp` | the screen | 1072, 1448, 300, 8 |
| `screen_inset` | `right bottom`: pixels of the frame buffer that the glass does not show (written to `PALM/System/inset`; libkindle draws only into the rest, so bottom bars and the keyboard are not on the edge); left out: all of it | 8 16 (Paperwhite 2024: frame buffer 1272 x 1696, glass 1264 x 1680) |
| `soc`, `firmware_tested`, `kernel_tested`, `glibc`, `abi` | facts, for people (no script reads them) | |
| `power_supply_dir`, `battery_dir`, `udc_dir` | sysfs paths, read only | |
| `wifi_if` | Wi-Fi interface | `wlan0` |
| `has_bluetooth`, `has_frontlight`, `has_touch`, `has_warm_light`, `has_color`, `has_accel`, `has_uwb`, `has_battery_current`, `has_usb_wet`, `has_adc` | 1 yes, 0 no; left out when not known | see the file |

## How the model is found

First that answers:

1. `DEVICE=<model>` in the environment (for tests).
2. `PALM/device` (on the drive: `pumpkin/vfs/app_card/PALM/device`), one word: your own choice, for a device the steps below get wrong.
3. A `serial_prefix` of a file matches the start of `/proc/usid`. The serial number is compared and kept nowhere. No file has a prefix yet: none of a model is written down in this repository, and guessed ones are not wanted.
4. The `fbink_name` of a file in the first 300 lines of `pumpkin.log`, `kual.log` or `previous-kual.log` (the screen library names the device there once Palm OS has started once). If you move a whole `pumpkin` folder to another Kindle, the old log can name the old one for one start: use `PALM/device` then.
5. The fingerprint: every `match_` key of a file holds. **A guess**: another Kindle with the same panel and the same battery chip (the basic Kindle of 2024 may be one) is taken for that model. Since the KT5's values are what every script used before, that changes nothing for such a device, but caps may then be wrong for it.
6. Else `generic`.

`sh device.sh show` prints what it found and how.

## Who uses the values

`run.sh` asks `device.sh env` once per start, before the helpers start, and exports the `DEV_` lines (read line by line, never run as code). Each helper keeps its old value as the default (`${DEV_BATTERY_DIR:-/sys/class/power_supply/bd71827_bat}`), so a missing `device.sh`, a missing key or the generic device behave exactly as before:

| Script | Value |
|---|---|
| `offgrid.sh` | `DEV_BATTERY_DIR` (after its test hook `OGSYS`) |
| `usb.sh` | `DEV_POWER_SUPPLY_DIR`, `DEV_UDC_DIR` (after `USBSYS`, `USBUDC`) |
| `usbwatch.sh`, `run.sh` (battery) | `DEV_POWER_SUPPLY_DIR` |
| `shelf.sh` | `DEV_NAME` for `model` in `PALM/System/info` |
| `run.sh` (network line), `shelf.sh` (SSH address), `wifi.sh`, `dict.sh`, `maps.sh`, `wiki.sh`, `screen.sh`, `mastodon.sh`, `phone.sh`, `cast.sh` | `DEV_WIFI_IF` (`${DEV_WIFI_IF:-wlan0}`) |

`monitor.sh` reads every thermal zone, power supply and input under `/sys` and needs no value (it names `wlan0` only in a comment). `libkindle` (C) still has its own list of battery paths.

## Capabilities: PALM/System/caps

`device.sh env` (and `caps`, `report`) writes `PALM/System/caps`, one `name 0|1` per line: `bluetooth`, `frontlight`, `warmlight`, `color`, `touch`, `battery_current`, `usb_wet`, `adc`, `accel`, `uwb`. A capability the device file doesn't know gets no line. For the generic device no file is written (an old one is taken away).

`shelf.sh` adds two lines to `PALM/System/info`: `model <name>` and `caps bluetooth=1 frontlight=1 ...`, only when they are known.

The System app hides a part only when the file is there **and** says 0: `bluetooth 0` takes Bluetooth out of Connections, its summary and Quick settings (with Sound output); `frontlight 0` takes Light out of Quick settings. No file, or no line, shows everything as before. About this device shows `Device` with the name.

## Hardware report: PALM/System/hardware

At the first start (when the file isn't there) `run.sh` runs `sh device.sh report` in the background; run it again any time over SSH with `cd /mnt/us/pumpkin && sh device.sh report`. It writes `pumpkin/vfs/app_card/PALM/System/hardware`: the model found and how, firmware, kernel, CPU line and count, memory, the frame buffer (`/sys/class/graphics/fb0`: size, depth, rotation), the device tree's model, which paths of the device file exist, the names of the built-in input devices (I2C and board buses: touch, buttons), power supplies, thermal zone types, glibc, whether `lipc-get-prop com.lab126.powerd status` answers (yes or no, never what), whether Bluetooth is there.

It leaves out the serial number (taken out wherever it shows up, such as in the firmware line), MAC addresses (any `xx:xx:xx:xx:xx:xx` is replaced), Wi-Fi names, accounts, and the names of every other input device (a keyboard or headset, also one a Bluetooth program passes on as a USB or virtual device, may carry a person's name): those show only their bus number. Read it before you send it all the same.

**Have a Kindle this doesn't know?** Send that file with an issue ([device report](https://github.com/philffm/kindle-palmos/issues/new?template=device-report.md)), together with the output of `tools/device-report.sh`. It is what a new `devices/<model>.conf` is made from.

## Adding a device

1. Run `sh device.sh report` on it and read `PALM/System/hardware`.
2. Copy `devices/kt5.conf` to `devices/<model>.conf` (lower case letters, digits, `-` and `_`). Put in only what you have seen on that device: a value you don't know stays a comment `# unknown`. A wrong path is worse than none, as each script then reads the wrong file instead of its old default.
3. Give it a way to be found: an `fbink_name` from its log, a `serial_prefix` you have seen, or `match_` keys that no other file has. Until then, `echo <model> > PALM/device`.
4. `sh device.sh show` on the device; then `sh tools/device_test.sh` on a computer (it makes up the sysfs and proc files: add a case for the new file).
5. New `.conf` files and `device.sh` have to be in the package: `release.py` takes the staging folder as it is, so add them when staging.

## What is not verified

- Nothing in this file has run on a Kindle. `tools/device_test.sh` runs it against made-up `/sys`, `/proc` and `/etc` trees, under sh, dash and busybox sh.
- That the KT5's fingerprint holds on the KT5: that `bd71827_bat` exists, and how `/sys/class/graphics/fb0/virtual_size` or `modes` look (the check accepts the panel either way up and a taller virtual size).
- The exact text FBInk writes to the log, and whether it reaches `pumpkin.log` or only `kual.log`.
- No serial prefix of any model.
- Whether the KT5 has `current_now` (offgrid.sh reads it when it is there), a wet-detection chip (`tools/otgprobe.sh` looks for a max20342), an ADC on iio, which thermal zones and LEDs, the touch chip's name, a sysfs path for the front light (the scripts use `lipc` only). They are comments in `kt5.conf`.
- `has_warm_light 0`, `has_color 0`, `has_accel 0`, `has_uwb 0` for the KT5 are from what the basic Kindle is sold as, not read from the device.
- Whether `lipc-get-prop` can hang; the report gives it 10 seconds.
- Anything about the Paperwhite or the basic Kindle of 2024.
- That any Kindle other than the KT5 calls its Wi-Fi interface `wlan0`, or anything else: `wifi_if` is only in `kt5.conf`.

## Other panel sizes

Only the KT5's 1072 × 1448 panel has been seen by this code. The simulator can now take any size without a rebuild: `SIM_PANEL=WIDTHxHEIGHT` in the environment (default 1072x1448; 160 to 4096 each way; a value it can't read is reported on stderr and the default kept). Everything below comes from the simulator (December 2026); nothing about e-ink waveforms, real touch panels or speed.

### How the picture is fitted

- **The logical screen comes from the start script, not from libkindle.** `pumpkin_kindle.lua` and `pumpkin_sim.lua` ask PumpkinOS for `width = 544 * panel_width // panel_height`, `height = 480` (+ 64 for the input area: 544 in all). The height is the same on every panel; a wider panel gets a few more columns.
- **libkindle scales by the largest uniform factor that fits**, in 1/1024 steps (not an integer), and centres what is left over. With the width taken from the aspect, almost nothing is left over: no letterbox, one pixel column at the left.
- **The apps draw in that grid** (`W` and `H` from `WinGetDisplayExtent`, design/LANGUAGE.md's u). No app outside Ride writes a screen width into its code (`grep` for 402, 468, 338, 544, 1072, 1448 in `apps/`; Ride centres its 402 u map box in `W`).
- Taps are mapped back by the same factor and offset; turning the screen (Quick settings > Turn, `PALM/rotate`) works the same on every size (a tap on Quick in turned Settings at 1264 × 1680 opened Quick settings).
- The simulator's `libkindlesim.c` is an older copy of `libkindle.c`, but the parts this depends on are the same in both: the scale in `window_create`, `window_draw_texture_rect` (with both dock-art checks), `map_touch` and `turn.h`'s fitting (compared with `diff`, December 2026).

| Panel | Example | Logical grid | Scale (px per u) | Turned 90° | What works | What is off |
|---|---|---|---|---|---|---|
| 1072 × 1448, 300 ppi | KT5 (the reference) | 402 × 544 | 2725/1024 = 2.66 | 736 × 544 at 1.97 | everything below | — |
| 1264 × 1680, 300 ppi | Paperwhite 2024 (12th gen) | **409** × 544 | 3162/1024 = 3.09 | 722 × 544 at 2.32 | Home, Settings, Quick settings, Look (checkboxes, drop-downs), Wiki (list and an article), Dict start, Offgrid Compass, menu, Map, Library, Mail, Listen, Reader's list: the same layout, nothing cut or overlapping that isn't so at 1072; taps land on the same targets; the dock | Everything is 16 % larger on the glass (0.26 mm per u against 0.23): the same content, not more. The dock is the scaled 16-level strip, visibly stair-stepped at the circles: the sharp dock art (`dock_hi.h`) is drawn for 1072 px only. The width 409 is odd (see below) |
| 1072 × 1448, turned | KT5 on its side | 736 × 544 | 2014/1024 = 1.97 | — | Home and Settings, at both 1072 and 1264 | as on the KT5 |
| 758 × 1024 (if 212 ppi) | an older 6" panel; no model in COMPATIBILITY.md's table has this size | 402 × 544 | 1927/1024 = 1.88 | 736 × 544 at 1.39 | Home, Quick settings, Offgrid Map: the KT5's layout, same size on the glass (0.23 mm per u) | Strokes thinner than a pixel and a half: single-pixel lines and the bitmap fonts look rougher; dock as at 1264 |

Seen as the same at every size, so not caused by the size: Look's last row runs under the Back button; Reader's "Needs the system update 0.42" label lies over a row and books stay at "opening…" in the simulator; Date Book, Address Book and Launcher show "External ARM emulator not found" and, after OK, a half-drawn screen (cause not looked into). Calc is not in the simulator's app list. Dict's Look up and Entry need a dictionary, which the simulator has none of; Reader's marked word could not be reached for that reason.

### E-ink refresh

The refresh logic works in panel pixels and fractions of the panel (a flash over 40 % changed, GL16 under 1/8, periodic flash by area), so it scales by itself. Only the gap that splits changed rows into bands (`BANDGAP`, 24 px) is fixed: on a larger panel a change splits into separate refreshes a little more often (Quick settings at 1264 sent its button row as a sixth refresh, at 1072 inside the fifth). Harmless in the simulator; unknown on a real panel. The Kindle's `libkindle.c` also holds a big change back until drawing settles (`SETTLE_PERCENT`, `SETTLE_MS`), which the simulator's copy lacks; that is in percent and milliseconds, so it doesn't depend on the size either, but it is not what the simulator shows.

### Open questions

- **Bigger, or more?** Today a 1264 × 1680 panel shows the KT5's screen 16 % larger. Showing more instead (rows, list lines) would need a taller logical screen, which PumpkinOS's fixed 480 + 64 and every app's layout in `H` would have to follow. Until someone holds a Paperwhite, keeping the same layout is the safe choice.
- **Odd width.** At 1264 × 1680 the start script gives 409. Nothing drawn looked wrong, and turned the width is made even anyway (722). Rounding down to even in the two start scripts (`(544 * w // h) // 2 * 2`) would keep 402 on the KT5; not done, as no fault was seen.
- **Dock art.** Sharp dock pixels exist only for 1072 px. `dockgen/gen.py` could make a table per panel width (1264, 758), at the cost of a larger libkindle; or the scaled strip stays (as now).

### Reproduce

In the simulator (see [BUILDING.md](BUILDING.md#simulator)); taps are in panel pixels, so a list made for 1072 × 1448 has to be moved (x × W / 1072, y × H / 1448):

```sh
P=1264x1680; W=${P%x*}; H=${P#*x}
printf '5000 375 1179\n' | awk -v W=$W -v H=$H '{ printf "%d %d %d\n", $1, $2 * W / 1072 + .5, $3 * H / 1448 + .5 }' > /tmp/taps.txt   # Settings > Quick
rm -rf /tmp/sim; mkdir -p /tmp/sim
SIM_PANEL=$P SIM_TAPS=/tmp/taps.txt LD_LIBRARY_PATH=$PWD/bin TZ=Europe/Berlin \
  ./pumpkin -d 1 -f /tmp/sim.log -s libscriptlua ./script/pumpkin_sim.lua   # with launcher = "System" in the script
grep 'KINDLE: screen' /tmp/sim.log   # screen 1264x1680 ..., logical 409x544 scale 3162/1024 at 1,0
```

Turned: `echo 90 > vfs/app_card/PALM/rotate` before the start (and `echo 0` after); the log then has `KINDLE: turned 90: 1680x1264 logical 722x544 scale 2379/1024`. Frames are `/tmp/sim/frame_*.pgm` at the panel's size, `/tmp/sim/refresh.log` the refreshes.

Without `SIM_PANEL` the simulator is byte for byte what it was: the same frames (and `refresh.log`) for Home, Settings, Date Book and Home with taps, before and after this change.
