# Installing on a Kindle Paperwhite 12th generation (2024), without KUAL

Done once by hand on 23 December 2026, on one Kindle (firmware 5.17.0, Kids edition). It works, but it is the long way: it needs SSH. The short way (a file in the library, like a book) is not proven on this Kindle yet, see the end.

What you need: the jailbreak (the wizard on [kindlemodding.org](https://kindlemodding.org) named **SpiderCat** for this Kindle; do not let it update first), **Jobman** (installed from the Kindle with `;kpm install jobman`), and a Mac or PC on the same Wi-Fi.

1. **SSH.** Jobman starts an SSH server (dropbear, port 22) and shows its password. Log in as `root`. A key does not work here: the Kindle's storage shows every file as world-writable and dropbear refuses keys from there. Use the password (or keep one login open with `ssh -M -S <socket>`).
2. **Copy the package.** From the folder that holds `pumpkin-kindle-armhf.tar.gz` (the latest one is in [`dist/`](../dist)):
   ```sh
   cat pumpkin-kindle-armhf.tar.gz | ssh root@<kindle-ip> 'cd /mnt/us && tar xzf -'
   ```
   This makes `/mnt/us/pumpkin` (about 24 MB) and `/mnt/us/extensions/palmos`, which is only used with KUAL. Merge, never replace, as in the README.
3. **Tell it which Kindle this is.** From 1.4.1 the package ships `devices/pw12.conf`; an older release needs `pumpkinos-kindle/devices/pw12.conf` copied into `/mnt/us/pumpkin/devices/`. Without it Palm OS still starts (the Kindle is then "generic": the Warm light bar and the Bluetooth caps are not switched on).
4. **Start.** `ssh root@<kindle-ip> 'cd /mnt/us/pumpkin && nohup sh ./run.sh >/var/tmp/pp-run.out 2>&1 &'`. The Kindle's own UI is frozen, and Palm OS takes the screen.
5. **Stop.** In Home, the menu (☰ in the dock) > **Exit to Kindle**; or over SSH `killall pumpkin`. If the Kindle's screen stays frozen: `killall pumpkin; killall -CONT cvm awesome; start lab126_gui`.

**Do not overwrite `run.sh` while Palm OS runs.** The shell reads a script as it goes. Stop Palm OS first (`kill -TERM $(cat /tmp/pumpkin-run.pid); killall pumpkin`), copy, start again.

What was seen on that Kindle: the display (Palm OS draws at 632 x 776 with Resolution *More space*, the Sharp pixel style; releases before 1.4.1 drew at 636 x 784, partly under the rim), touch, a Bluetooth keyboard and Bluetooth sound, the front light and the warm light through `lipc` (`currentAmberLevel`). Not tried: the microphone over Bluetooth, encryption, a software update from System, starting without SSH.

## The start question (1.4.1)

When Palm OS starts, the start screen asks after "LOADING APPLICATIONS", with three small chips at the bottom where the thumb is: **BACK**, **START (QUIT KINDLE UI)** and **START**. The cross of the touch test sits in the chosen chip and counts 5 seconds, then that chip runs.

- **START** keeps the Kindle's own UI paused, as before. It comes back when you leave Palm OS.
- **START (QUIT KINDLE UI)** stops it (more memory for Palm OS; the Kindle UI starts again when Palm OS ends, which takes up to a minute).
- **BACK** ends the run; the Kindle comes back at once.
- A tap on another chip moves the cross there and counts again; a tap on the chip with the cross goes now.
- `pumpkin/start` (one line) says which chip is chosen at first: `stop` (default: quit the Kindle UI) or `pause` (keep it paused). Add `now` (for example `pause now`) to skip the question. KUAL's "Start Pocket Pumpkin" (and the scriptlet PocketPumpkin.sh) asks; its two other entries never do: "quit the Kindle UI (no question)" and "keep the Kindle UI paused (no question)".

It needs the new `run.sh` and `bin/bootui` together (stop Palm OS first, see above). Tried on the Paperwhite 2024 on 23 December 2026: the screen came up and Palm OS started with the default; BACK and "stop" on the real Kindle are not confirmed yet.

## Stopping and starting again over SSH (what was done to update files)

`killall pumpkin` ends Palm OS cleanly: `run.sh` notices, closes its helpers and starts the Kindle UI again (check with `ps`; it takes a short while). Then copy the files, and start with `cd /mnt/us/pumpkin && nohup sh ./kual.sh </dev/null >/dev/null 2>&1 &` (the same thing the library entry runs). Keep the old file next to the new one (`cp -p run.sh run.sh.prev`) so you can go back. `/mnt/us/pumpkin/kual.log` holds what the start printed (a line "Segmentation fault" there means a program of the package crashed).

## Without SSH, from the library

`pumpkin/scriptlets/PocketPumpkin.sh` (copy it into the `documents` folder) is meant to show up like a book and start Palm OS when opened. The scripts now start with the header Jobman's own script has (`# Name:`, `# Author:`, `# Icon:` with a small cover), so the library can show them with a title and a picture. On the Kindle used here the folder already holds Jobman as such a script (`jobman.sh`), so the mechanism is there; whether **Pocket Pumpkin** shows up and start Palm OS has not been confirmed yet (to be added here).
