#!/bin/sh
# Home > Kindle > Mac (run.sh, after Palm OS has closed): a Mac Plus, until its Quit button or Shut Down.
# Your own files go in pumpkin/mac/: vMac.ROM (128 KB, from your own Mac Plus) and disk1.dsk (a boot disk).
cd "$(dirname "$0")" || exit 1
./bin/pumpkin-vmac "$PWD/bin/pumpkin-macplus" "$PWD/mac" >> mac.log 2>&1
sync
