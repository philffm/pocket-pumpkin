# kindle-palmos
Palm OS on a Kindle (11th gen, 3:4, 1072x1448) via the Mu emulator (m515 = OS 4).

- `./fetch-sources.sh` downloads Mu, FBInk and PumpkinOS into `src/` (untracked)
- `./setup.sh` installs zig as the cross compiler; `make` builds `build/libmu.a` (armv7 hf, static musl)
- ROM: bring your own Palm m515 dump (palmos41-en-m515.rom + bootloader). Not included.

## Next
1. frontend/main.c: load ROM, emulatorInit, loop emulatorRunFrame, blit framebuffer with FBInk, map touch to pen
2. fetch FBInk submodules, cross-compile it
3. KUAL launcher entry, test on device

## Kindle 11th gen facts (from SSH)
armv7l hf + NEON, kernel 4.9.77, glibc 2.20 -> zig target `arm-linux-gnueabihf.2.20 -mcpu=cortex_a53`.
/dev/fb0 1072x2896 8bpp (2 pages of 1448), input event0/event1, 474MB RAM (~67MB free with stock UI).

## Status
- Mu core cross-compiles to ARM (`make`); not run yet. PumpkinOS builds natively (libfb ok); Kindle cross-build pending.
- `dist/hello_kindle`: test binary (glibc 2.20 armhf). Run it on the Kindle to verify the toolchain.
