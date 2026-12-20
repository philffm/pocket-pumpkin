#!/bin/sh
# Started by KUAL (extensions/palmos); "free" also stops the Kindle framework instead of freezing it. Runs Palm OS detached from KUAL, which is paused while it runs.
cd /mnt/us/pumpkin || exit 1
pgrep -x pumpkin >/dev/null && exit 0
# the launcher's messages from the run before (a crash message ends up there)
[ -s kual.log ] && cp kual.log previous-kual.log
[ "$1" = free ] && export PUMPKIN_STOPFW=1
# own session when setsid exists: stopping the framework must not take Palm OS down with KUAL
if command -v setsid >/dev/null 2>&1; then setsid nohup sh ./run.sh > kual.log 2>&1 &
else nohup sh ./run.sh > kual.log 2>&1 &
fi
