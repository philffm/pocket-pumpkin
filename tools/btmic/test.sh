#!/bin/sh
# On the Kindle: one trial of btphone and the module from /var/tmp: 20 s of microphone to /var/tmp/mic.raw,
# /var/tmp/spk.raw played into the headset. Always unloads and restarts Bluetooth. Run detached (nohup).
T=/var/tmp
restore() {
  rmmod btcvsd_raw 2>/dev/null
  start btmanagerd >/dev/null 2>&1; sleep 2; status btmanagerd; status acsbtfd
}
trap restore EXIT INT TERM HUP
stop acsbtfd; stop btmanagerd; sleep 2
sync
insmod $T/btcvsd_raw.ko || exit 1
timeout -s KILL 45 $T/btphone /var/local/zbluetooth/bt_config.conf $T/mic.raw $T/spk.raw 20
echo "irqs $(cat /sys/module/btcvsd_raw/parameters/irqs) dropped $(cat /sys/module/btcvsd_raw/parameters/dropped)"
