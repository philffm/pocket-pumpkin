#!/bin/sh
# Started by KUAL (extensions/palmos). The start screen asks whether to quit the Kindle UI while Palm OS runs (quitting is chosen first: it never glitches through,
# and its memory is free); "stop" quits it without asking, "keep" freezes it instead without asking ("free" is the old name of "stop"). Runs Palm OS detached from KUAL, which is paused while it runs.
cd /mnt/us/pumpkin || exit 1
pgrep -x pumpkin >/dev/null && exit 0
# the launcher's messages from the run before (a crash message ends up there)
[ -s kual.log ] && cp kual.log previous-kual.log
# no argument: run.sh asks on the start screen (START (QUIT KINDLE UI) is chosen first, 5 seconds); "stop": quit the Kindle UI, no
# question; "keep": keep it paused, no question
case "$1" in keep) export PUMPKIN_KEEPFW=1 ;; stop|free) export PUMPKIN_STOPFW=1 ;; esac
# own session when setsid exists: stopping the framework must not take Palm OS down with KUAL
if command -v setsid >/dev/null 2>&1; then setsid nohup sh ./run.sh > kual.log 2>&1 &
else nohup sh ./run.sh > kual.log 2>&1 &
fi
