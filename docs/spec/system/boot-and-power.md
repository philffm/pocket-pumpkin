# Start, stop and power

How Palm OS starts on the Kindle, sleeps, wakes, locks and hands the device back.

Made by `tools/spec_components.py` from the header comments of the files; change the text there.

## pkg_run.sh

`pkg_run.sh`

The Lua start script of the package: the logical Palm screen, scaled by a whole factor to fill the panel.

## alarm.sh

`pumpkinos-kindle/alarm.sh`

```text
alarm.sh: the Clock app's alarm. Started by run.sh, so it rings whichever app is open.
PALM/Alarm/set holds "HH:MM daily|weekdays" while the alarm is on; "test" rings once now, "stop" ends ringing.
Ringing: the front light blinks and a chime plays on the Bluetooth speaker, both growing, for about three
minutes, until the power button or "tap to stop" in Clock. Three minutes before, a speaker is connected.
```

## bedtime.sh

`pumpkinos-kindle/bedtime.sh`

```text
bedtime.sh on|off|check: Bedtime mode, offered by usb.sh when a charger goes in at night (docs/USING.md).
  on:    Wi-Fi off until the morning (the Quiet hour, quiet.sh: until the alarm if one is set, else 7:00), the front
         light off, the night stand clock (PALM/nightstand, the lock screen sideways), and the Kindle locks.
  off:   gives back what was changed (the cable out, or the morning came). Only what this script changed.
  check: runs "off" when the end has passed.
What it keeps is in PALM/Bedtime: end (Unix seconds), light, stand ("none" or the old value).
```

## bootui/bootui.c

`pumpkinos-kindle/bootui/bootui.c`

```text
bootui: the start screen of PumpkinOS on Kindle (kindle-palmos), drawn before Palm OS shows Home.
A 90s power-on self test in a pixel font. With -t it stops at STYLUS for a touch test: three targets
to tap (the first start after an install). Then it prints LOADING APPLICATIONS with a bar and goes
to the background, where the bar keeps moving until Palm OS takes the screen: libkindle sends
SIGTERM, bootui fills the bar, greets by the local time (GOOD MORNING. ... HELLO, NIGHT OWL.) and exits.

  bootui [-t] [-d] [-v VERSION]      -t touch test, -d dark mode (white on black)
  bootui [-d] -u VERSION [FILE]      software update: Diskette installs VERSION. The bar follows the percent
                                     in FILE until it reads 100 (run.sh's unpacking writes it); without FILE
                                     it fills by itself (the update is already unpacked). Then it exits.
  bootui [-t] [-d] -q pause|stop     after "LOADING APPLICATIONS": the start question. Three small chips at the bottom
                                     (BACK, START (QUIT KINDLE UI), START); the cross of the touch test sits in the chosen
                                     one and counts 5 seconds, then it runs. A tap on another chip moves the cross there
                                     and counts again, a tap on the chip with the cross goes now. The default (pause or
                                     stop) says which chip starts chosen. The answer is written to /tmp/bootui.choice
                                     (pause, stop or back) for run.sh; bootui exits 0 in each case.
  bootui [-d] -m                     asks "mount the drive?" over what is on screen and puts the screen back.
                                     Exit 0 = mount, 1 = not now (or no answer in 30 s). usb.sh runs it.

Built with -DSIM for the desktop: refreshes are saved as PGM in $BOOTUI_SIM, taps come from $SIM_TAPS.
```

## bootui/gen_font.py

`pumpkinos-kindle/bootui/gen_font.py`

Makes the boot screen font header.

## bootui/scrturn.h

`pumpkinos-kindle/bootui/scrturn.h`

```text
scrturn.h: the screens before Palm OS (start screen, passphrase) the way up the screen was last used. libkindle
writes the degrees to the file named in PUMPKIN_ROTLAST, outside the encrypted data. The programs draw in the
turned picture; only the pixel, the refreshed box and the touch are mapped to the panel (as libkindle/turn.h).
```

## device.sh

`pumpkinos-kindle/device.sh`

```text
device.sh: which device Palm OS runs on, and what it has. Reads only; writes nothing but the two files below.
The values come from devices/<model>.conf ("key value" lines, docs/DEVICES.md); devices/generic.conf when the
model is not known. Every helper that uses a value keeps its old one as the default, so a missing or failing
device.sh changes nothing.
  . ./device.sh         defines and exports DEV_* (DEV_MODEL, DEV_NAME, DEV_MATCH and one per key of the conf)
  sh device.sh show     prints what was found and the values
  sh device.sh env      DEV_X=value lines for run.sh, and writes PALM/System/caps
  sh device.sh caps     writes PALM/System/caps only ("name 0|1" lines; none for the generic device)
  sh device.sh report   writes PALM/System/hardware: facts a new device can be added from. No serial number,
                        no MAC address, no network or Bluetooth device names
The model, first that answers: $DEVICE (tests), PALM/device (one word, your choice), a serial_prefix of a conf,
the screen library's name for it (fbink_name) in an earlier log, the match_* fingerprint of a conf, else generic.
Tests (tools/device_test.sh): DEV_ROOT (put in front of /sys, /proc, /etc, /lib), DEV_PALM, DEV_CONFDIR, DEV_LOGDIR,
DEV_WAIT (seconds a lipc call may take).
Every name here starts with dev_ or DEV_: run.sh may source it.
```

## kual.sh

`pumpkinos-kindle/kual.sh`

```text
Started by KUAL (extensions/palmos). The start screen asks whether to quit the Kindle UI while Palm OS runs (quitting is chosen first: it never glitches through,
and its memory is free); "stop" quits it without asking, "keep" freezes it instead without asking ("free" is the old name of "stop"). Runs Palm OS detached from KUAL, which is paused while it runs.
```

## monitor.sh

`pumpkinos-kindle/monitor.sh`

```text
monitor.sh: once a minute, writes down how busy the Kindle is (CPU, memory, battery, the Palm app in front, the
largest consumer) and, while the Monitor app is open, lays out what it draws. Started by run.sh.
  PALM/Monitor/active   written by the app: "overview 24", "overview 7", "procs", "sens now", "sens batt" or
                        "sens this"; gone when it closes
  PALM/Monitor/view     what to draw
The history stays in /tmp and is added to pumpkin/monitor.log every 10 minutes; a week is kept. A line is
"time cpu*10 used-MB battery charging app largest its-cpu*10", or "time S seconds" for a sleep.
```

## pause.sh

`pumpkinos-kindle/pause.sh`

```text
pause.sh: "pause N" waits N whole seconds without starting a program. A "sleep" started every second or two by
twenty helpers is most of what they cost while nothing happens; a timed read from a pipe nobody writes to costs
next to nothing. Where the shell has no "read -t" (a test showed it) pause falls back to sleep.
Use:  . ./pause.sh   once near the top, then  pause 2   in place of  sleep 2   (file descriptor 8 is taken).
```

## power.sh

`pumpkinos-kindle/power.sh`

```text
power.sh: the radio's owner. On the Kindle "lipc-set-prop com.lab126.cmd wirelessEnable 0" is flight mode (the Kindle
shows its plane icon), so whatever switches Wi-Fi off must also switch it on again.
- Power mode (Settings > Power mode): PALM/powermode holds normal, balanced, saver or max. While the Kindle is locked
  (Lock writes PALM/asleep) Wi-Fi goes off: Balanced after 2 minutes, Saver and Maximum at once; it comes back at the
  unlock. Not while music plays, not in a quiet hour (quiet.sh has Wi-Fi then). Normal, or no file: nothing is switched.
- Flight mode (Quick settings): PALM/flightmode is there while you want it. Wi-Fi goes off and Bluetooth too (through
  audio.sh, as System's Bluetooth tile does); when the file goes, Wi-Fi comes back, and Bluetooth if it was on before.
  Flight mode wins over the power mode and the quiet hour: they switch nothing while it is on.
- "power.sh heal" (run.sh, when Palm OS starts and ends): the radio is off but you did not choose flight mode, for
  instance because Palm OS crashed or the Kindle restarted while the power mode or a quiet hour had it off. Then it is
  switched on, with one line in radio.log. With flight mode chosen nothing is touched.
Markers say who switched it off: /tmp/power-wifi-off as before, and PALM/Radio/power, quiet, flight ("who unix-time",
flight also "bt 0|1"), which survive a restart. A Wi-Fi that you turned off yourself is not turned on by the loop.
(Dimming the light and locking after a pause are libkindle's and the "Lock after" setting's.)
```

## quiet.sh

`pumpkinos-kindle/quiet.sh`

```text
quiet.sh: the Quiet hour (Settings > Quiet hour). PALM/quiet holds the end as Unix seconds while it is on:
Wi-Fi is switched off until then and back on when the time is up, when the file is deleted (Settings: Off),
or when Palm OS ends (run.sh puts it back). A marker in /tmp remembers that this script switched it off, so a
Wi-Fi that you turned off yourself is not turned on; PALM/Radio/quiet says the same across a restart (power.sh
heal). While flight mode is on (PALM/flightmode, power.sh) the radio is flight mode's: nothing is switched here.
While it is off, SSH and the helpers that need the network (sync, weather, departures, Wiki) wait.
```

## reset.sh

`pumpkinos-kindle/reset.sh`

```text
reset.sh: "Reset OS" (System > Privacy and security > Reset OS, design boards Reset 1 to 3). Sourced by run.sh
after Palm OS closed with PALM/Kindle/launch = reset or reset-all. Needs $P, and vault.sh when encryption is on.

do_reset MODE (MODE: reset, or reset-all which also empties /mnt/us/palm, your own apps and offline music)
  0  done: everything you made is gone, Palm OS starts again like new
  1  nothing changed (not a pumpkin folder, a refused call)
  2  the passphrase was cancelled: nothing changed, run.sh leaves Palm OS (the next start asks the passphrase as always)
Goes: vfs (databases, settings, favorites, history, mail, notes, contacts, calendar), vault.enc (passphrase and vault),
the account files at the top of the drive (*.conf and accounts/), bundled.done (so the bundled apps and books come
back), the logs. Comes back: the base apps of the package, from base/. Stays: Palm OS and its apps, books and files outside Palm OS, the Kindle's own Wi-Fi and Amazon
account, the dictionary and map packs (public data, pumpkin/packs).
```

## run.sh

`pumpkinos-kindle/run.sh`

```text
Launch PumpkinOS on a Kindle (over SSH, or from KUAL via kual.sh). Pauses the Kindle UI and closes KOReader while
running, and brings them back on exit (Home menu > Exit to Kindle).
If it ever hangs, over SSH:  killall pumpkin; killall -CONT cvm awesome; start lab126_gui; then start KOReader from KUAL
```

## scriptlets/PocketPumpkin-Free.sh

`pumpkinos-kindle/scriptlets/PocketPumpkin-Free.sh`

```text
Name: Pocket Pumpkin (more memory)
Author: pocket-pumpkin
DontUseFBInk
Icon: data:image/png;base64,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
Starts and quits the Kindle UI without asking (PocketPumpkin.sh asks); kept so a copy you already made keeps working.
The launcher would pipe our output into FBInk and ends the script with the Kindle UI; so start kual.sh on its own (own session, no pipe) and return at once.
```

## scriptlets/PocketPumpkin-KeepUI.sh

`pumpkinos-kindle/scriptlets/PocketPumpkin-KeepUI.sh`

```text
Name: Pocket Pumpkin (keep Kindle UI)
Author: pocket-pumpkin
DontUseFBInk
Icon: data:image/png;base64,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
Start Pocket Pumpkin with the Kindle UI only paused, not quit (copy into the "documents" folder). Same as KUAL > Pocket Pumpkin > Start Pocket Pumpkin, keep the Kindle UI paused. If it does not start, /mnt/us/pumpkin/kual.log says why.
The launcher would pipe our output into FBInk and ends the script with the Kindle UI; so start kual.sh on its own (own session, no pipe) and return at once.
```

## scriptlets/PocketPumpkin.sh

`pumpkinos-kindle/scriptlets/PocketPumpkin.sh`

```text
Name: Pocket Pumpkin
Author: pocket-pumpkin
DontUseFBInk
Icon: data:image/png;base64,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
Start Pocket Pumpkin (Palm OS) from the Kindle library, for jailbreaks that do not bring KUAL (SpiderCat with Jobman, Véra with KPM): the lines
above give it a title and a cover, and the library shows it like a book (the same header Jobman's own script has). Copy this file into the
"documents" folder. Same as KUAL > Pocket Pumpkin > Start Pocket Pumpkin: the Kindle UI quits while it runs and comes back when you leave (about half a minute). If it does not start, /mnt/us/pumpkin/kual.log says why.
The launcher would pipe our output into FBInk and ends the script with the Kindle UI; so start kual.sh on its own (own session, no pipe) and return at once.
```

## usb.sh

`pumpkinos-kindle/usb.sh`

```text
usb.sh: when a cable goes in, asks on top of whatever is open whether to mount the drive. Palm OS runs from that
drive, so "Mount" closes it (launch "usb"); run.sh then hands over to usbwatch.sh, which starts Palm OS again
once the drive is back. Started by run.sh. What it sees is logged to usb.log.
```

## usbwatch.sh

`pumpkinos-kindle/usbwatch.sh`

```text
usbwatch.sh <pumpkin folder>: after "Mount the drive", waits (from RAM, holding nothing on the drive) until the
drive has gone to the computer and come back, then starts Palm OS again. Or, when it never went, until the cable
has been out for a minute. run.sh copies it to /tmp and starts it there.
```

## watch.sh

`pumpkinos-kindle/watch.sh`

```text
watch.sh: run_pumpkin, sourced by run.sh. Starts Palm OS and waits for it. When Palm OS has logged "pit stopping" (it is
closing) and the process is still there WATCH_SECS later (default 20), it is killed: a hang at the very end used to leave the
Kindle frozen for good, with the update not installed (0.84.1: the process kept running at 45 % CPU).
  run_pumpkin <log file> <arguments of ./pumpkin>      returns the exit status of Palm OS
A log that does not end with "pit stopping" is from a Palm OS that died. The next start would erase it, so it is kept as
died-pumpkin.log beside it, and died.log gets a line with the time and the exit status (139: segmentation fault).
```
