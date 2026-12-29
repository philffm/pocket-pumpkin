#!/bin/sh
# Home > Kindle > Mac (run.sh, after Palm OS has closed): a Mac, until its Quit button or Shut Down.
# Your own files go in pumpkin/mac/: disk1.dsk (a disk it can start from) and the ROM of your own machine,
# vMac.ROM (128 KB: a Mac Plus) or Mac128K.ROM (64 KB: a Mac 512K).
cd "$(dirname "$0")" || exit 1
# your files stay on the drive, also when Palm OS runs from RAM (encryption)
M=${PUMPKIN_HOME:-$PWD}/mac
E=
if [ -f "$M/vMac.ROM" ]; then E=pumpkin-macplus; elif [ -f "$M/Mac128K.ROM" ]; then E=pumpkin-mac512k; fi
if [ -n "$E" ] && [ -f "$M/disk1.dsk" ]; then
  # our Bluetooth program, for the mouse: Palm OS had stopped it on closing
  BT=
  if [ -x ./bluetooth/kbt ] && sh ./kbt.sh can; then KBD_DIR=/tmp/mac-keyboard sh ./kbt.sh >/dev/null 2>&1 & BT=$!; fi
  R=$(cat "${PUMPKIN_ROTLAST:-rotate.last}" 2>/dev/null)
  ./bin/pumpkin-vmac "$PWD/bin/$E" "$M" "${R:-90}" >> mac.log 2>&1
  [ -n "$BT" ] && { kill $BT 2>/dev/null; wait $BT 2>/dev/null; }
else   # say what is missing, instead of going back without a word
  eips -c >/dev/null 2>&1
  eips 2 10 "Mac: copy two files over USB into pumpkin/mac/" >/dev/null 2>&1
  eips 2 12 "  disk1.dsk  (a disk the Mac can start from)" >/dev/null 2>&1
  eips 2 13 "  and your own ROM: vMac.ROM (Plus, 128 KB)" >/dev/null 2>&1
  eips 2 14 "  or Mac128K.ROM (512K, 64 KB)" >/dev/null 2>&1
  eips 2 16 "Back to Palm OS in a moment." >/dev/null 2>&1
  sleep 8
fi
sync
