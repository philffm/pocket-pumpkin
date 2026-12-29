# Mac on the Kindle

A Mac Plus, or a Mac 512K, (512 x 342, black and white) with [Mini vMac](https://www.gryphel.com/c/minivmac/) 36.04,
as a Palm OS app (`apps/Mac`). The app shows the picture sideways; a finger or a Bluetooth mouse is the Mac's mouse. The
Mac waits while you are in another app. A Bluetooth keyboard types on the Mac (a US Mac keyboard). No sound yet. Experimental: the 512K build boots System 1.1 in
the simulator (the Kindle's own program, emulated); not yet tried on a Kindle, and the Plus build not with a ROM.

Three parts, the emulator a program of its own because its licence differs:

- `pumpkin-macplus` / `pumpkin-mac512k`: Mini vMac with `OSGLUKND.c`, GPL version 2 only (`COPYING.txt`). It knows
  nothing of the Kindle: changed rows go to stdout, the mouse comes in on stdin.
- `pumpkinos-kindle/mac.sh`: runs it on two pipes (`/tmp/mac.out`, `/tmp/mac.in`), stops it while the app is away and
  shuts it down before Palm OS ends.
- `apps/Mac` (GPL-3.0): draws the picture and sends the pen.

## Build

Get `minivmac-36.04.src.tgz` from gryphel.com (it is not in this repository), then:

    CC="zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O2 -static -s -fno-sanitize=undefined -fno-delete-null-pointer-checks -fno-strict-aliasing -fwrapv -fno-strict-overflow"
    sh build.sh minivmac-36.04.src.tgz "$PWD/pumpkin-macplus" "$CC"
    MODEL="-m 128K -mem 512K" sh build.sh minivmac-36.04.src.tgz "$PWD/pumpkin-mac512k" "$CC"

The `-fno-...` flags are needed: with clang's usual optimisations the emulator crashes.

## Use

On the Kindle: the programs in `pumpkin/bin/`, and a folder `pumpkin/mac/` with

- the ROM of your own machine (it is Apple's and not part of this project): `vMac.ROM`, 128 KB, for a Mac Plus, or
  `Mac128K.ROM`, 64 KB, for a Mac 512K
- `disk1.dsk`: a disk image the Mac can start from (Plus: up to System 7.5.5; 512K: an old System such as 1.1).
  Changes are written to it.

Then open **Mac** on Home. Menu > **Shut down the Mac** ends it properly; closing Palm OS does that too.

## Full screen

`viewer.c` is the Mac app's full screen, which is how the app opens. `mac.sh` freezes Palm OS (SIGSTOP), runs it on the emulator that is already
running, and lets Palm OS go on when it ends: Back below the picture, a right click or the power button. The Bluetooth
program keeps running, so keyboard and mouse stay connected and both work on the Mac. It links FBInk (GPL-3.0):

    zig cc -target arm-linux-musleabihf -mcpu=cortex_a9 -O2 -static -s -I FBInk viewer.c fbink.o -o pumpkin-vmac

