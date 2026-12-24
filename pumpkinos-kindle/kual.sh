#!/bin/sh
# Started by KUAL (extensions/palmos). By default the Kindle UI is stopped while Palm OS runs (it never glitches through, and its memory is free);
# "keep" freezes it instead ("free", the old name of the default, still works). Runs Palm OS detached from KUAL, which is paused while it runs.
cd /mnt/us/pumpkin || exit 1
pgrep -x pumpkin >/dev/null && exit 0
# the launcher's messages from the run before (a crash message ends up there)
[ -s kual.log ] && cp kual.log previous-kual.log
if [ "$1" = keep ]; then export PUMPKIN_KEEPFW=1; else export PUMPKIN_STOPFW=1; fi
# own session when setsid exists: stopping the framework must not take Palm OS down with KUAL
if command -v setsid >/dev/null 2>&1; then setsid nohup sh ./run.sh > kual.log 2>&1 &
else nohup sh ./run.sh > kual.log 2>&1 &
fi
