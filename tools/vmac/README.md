# Mac on the Kindle

A Mac Plus, or a Mac 512K, (512 x 342, black and white) with [Mini vMac](https://www.gryphel.com/c/minivmac/) 36.04,
shown sideways (turn the Kindle) as large as fits. A finger or a Bluetooth mouse is the Mac's mouse. Experimental. No keyboard and no sound yet. The 512K build has started System 1.1 on a
Kindle without the screen; the viewer and the Plus build have not been tried with a ROM.

It is two programs, on purpose, because their licences differ:

- `pumpkin-macplus`: Mini vMac with `OSGLUKND.c`, GPL version 2 only (`COPYING.txt`). It knows nothing of the
  Kindle: changed rows go to stdout, the mouse comes in on stdin.
- `pumpkin-vmac` (`viewer.c`): GPL-3.0, links FBInk. Draws, reads the touch screen, has the Quit button.

## Build

Get `minivmac-36.04.src.tgz` from gryphel.com (it is not in this repository), then:

    CC="zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -O2 -static -s -fno-sanitize=undefined -fno-delete-null-pointer-checks -fno-strict-aliasing -fwrapv -fno-strict-overflow"
    sh build.sh minivmac-36.04.src.tgz "$PWD/pumpkin-macplus" "$CC"
    MODEL="-m 128K -mem 512K" sh build.sh minivmac-36.04.src.tgz "$PWD/pumpkin-mac512k" "$CC"

The `-fno-...` flags are needed: with clang's usual optimisations the emulator crashes.
    zig cc ... -DFBINK_FOR_KINDLE -DFBINK_MINIMAL -IFBInk -c FBInk/fbink.c -o fbink.o
    zig cc ... -IFBInk -o pumpkin-vmac viewer.c fbink.o -lm

## Use

On the Kindle: the programs in `pumpkin/bin/`, and a folder `pumpkin/mac/` with

- the ROM of your own machine (it is Apple's and not part of this project): `vMac.ROM`, 128 KB, for a Mac Plus, or
  `Mac128K.ROM`, 64 KB, for a Mac 512K
- `disk1.dsk`: a disk image the Mac can start from (Plus: up to System 7.5.5; 512K: an old System such as 1.1).
  Changes are written to it.

Then Home > Kindle > Mac. Palm OS closes while the Mac runs and comes back after Quit.
