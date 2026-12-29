#!/bin/sh
# Home > Kindle > Mac (run.sh, after Palm OS has closed): a Mac Plus, until its Quit button or Shut Down.
# Your own files go in pumpkin/mac/: vMac.ROM (128 KB, from your own Mac Plus) and disk1.dsk (a boot disk).
cd "$(dirname "$0")" || exit 1
# your files stay on the drive, also when Palm OS runs from RAM (encryption)
M=${PUMPKIN_HOME:-$PWD}/mac
if [ -f "$M/vMac.ROM" ] && [ -f "$M/disk1.dsk" ]; then
  ./bin/pumpkin-vmac "$PWD/bin/pumpkin-macplus" "$M" >> mac.log 2>&1
else   # say what is missing, instead of going back without a word
  eips -c >/dev/null 2>&1
  eips 2 10 "Mac: copy two files over USB into pumpkin/mac/" >/dev/null 2>&1
  eips 2 12 "  vMac.ROM   (128 KB, from your own Mac Plus)" >/dev/null 2>&1
  eips 2 13 "  disk1.dsk  (a disk the Mac can start from)" >/dev/null 2>&1
  eips 2 16 "Back to Palm OS in a moment." >/dev/null 2>&1
  sleep 8
fi
sync
