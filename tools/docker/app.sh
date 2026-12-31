#!/bin/sh
# Inside the build container, after setup.sh: one app for the Kindle, to /work/out/NAME.prc.
# /work/kindle holds libpumpkin.so, libpit.so and libc-2.20.so copied from a Kindle (pumpkin/bin/ and /lib).
#   sh /repo/tools/docker/app.sh System
set -eu
A=$1; S=/work/PumpkinOS/src; K=/work/kindle; T=arm-linux-gnueabihf
[ -f $K/libpumpkin.so ] && [ -f $K/libpit.so ] && [ -f $K/libc-2.20.so ] || { echo "no libraries in $K" >&2; exit 1; }
ln -sf libc-2.20.so $K/libc.so
[ -x /work/PumpkinOS/tools/pilrc ] || { mkdir -p /work/PumpkinOS/tools /work/PumpkinOS/bin; make -s -C $S/pilrc HOSTCC=gcc; make -s -C $S/prcbuild HOSTCC=gcc; } > /work/tools.log 2>&1
make -s -C $S/libpumpkin launch_serde.c notif_serde.c >> /work/tools.log 2>&1
cp /repo/apps/*.h $S/; rm -rf $S/$A; cp -r /repo/apps/$A $S/$A
case $A in Home) cp $S/DateBook/*.h $S/DateBook/DateDB.c $S/$A/; cp /repo/apps/*.h $S/$A/;; Listen) mkdir -p $S/Mastodon; cp /repo/apps/Mastodon/qrcodegen.[ch] $S/Mastodon/;; Games) cp /repo/pumpkinos-kindle/games/party.h /repo/pumpkinos-kindle/games/talk.h $S/$A/;; Tailscale) cp /repo/apps/NCSync/qrcodegen.[ch] $S/$A/;; System|Lock|Emergency) cp /repo/apps/NCSync/qrcodegen.[ch] /repo/apps/emergency.h $S/$A/; cp /repo/apps/emergency.h $S/;; esac
mkdir -p /work/PumpkinOS/vfs/app_install
cd $S/$A
make MACHINE=armv7l BITS=32 CC=$T-gcc-9 AR=$T-ar STRIP=$T-strip ERROR= \
  OSNAME=GNU/Linux LIBS="-Wl,--no-as-needed -L$K -lpumpkin -lpit -lc" > /work/$A.log 2>&1 || { grep -E "error|\*\*\*|cannot" /work/$A.log | head -10; exit 1; }
mkdir -p /work/out; cp $A.prc /work/out/$A.prc
ls -l /work/out/$A.prc
