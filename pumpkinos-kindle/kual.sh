#!/bin/sh
# Started by KUAL (extensions/palmos). Runs Palm OS detached from KUAL, which is paused while it runs.
cd /mnt/us/pumpkin || exit 1
pgrep -x pumpkin >/dev/null && exit 0
nohup sh ./run.sh > kual.log 2>&1 &
