# Mac on the Kindle

A Mac Plus (512 x 342, black and white) with [Mini vMac](https://www.gryphel.com/c/minivmac/) 36.04, shown at twice
the size. Experimental: built and tried without a ROM only. No keyboard and no sound yet.

It is two programs, on purpose, because their licences differ:

- `pumpkin-macplus`: Mini vMac with `OSGLUKND.c`, GPL version 2 only (`COPYING.txt`). It knows nothing of the
  Kindle: changed rows go to stdout, the mouse comes in on stdin.
- `pumpkin-vmac` (`viewer.c`): GPL-3.0, links FBInk. Draws, reads the touch screen, has the Quit button.

## Build

Get `minivmac-36.04.src.tgz` from gryphel.com (it is not in this repository), then:

    sh build.sh minivmac-36.04.src.tgz pumpkin-macplus "zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -Os -static -s"
    zig cc ... -DFBINK_FOR_KINDLE -DFBINK_MINIMAL -IFBInk -c FBInk/fbink.c -o fbink.o
    zig cc ... -IFBInk -o pumpkin-vmac viewer.c fbink.o -lm

## Use

On the Kindle: both programs in `pumpkin/bin/`, and a folder `pumpkin/mac/` with

- `vMac.ROM`: the 128 KB ROM of a Mac Plus. Copy it from your own machine; it is Apple's and not part of this project.
- `disk1.dsk`: a disk image with a System (up to 7.5.5). Changes are written to it.

Then Home > Kindle > Mac. Palm OS closes while the Mac runs and comes back after Quit.
