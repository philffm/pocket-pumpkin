#!/bin/sh
# btsnoop.sh on|off: log the Kindle's Bluetooth traffic (HCI) to /mnt/us/bt_snoop_log, to see what the
# chip supports and how the stock stack starts it. Restarts Bluetooth, so headphones drop for a moment.
# The log contains the headphones' pairing key: don't share or commit it.
CONF=/var/local/zbluetooth/bt_stack.conf
BAK=$CONF.before-snoop
restart() { stop acsbtfd; stop btmanagerd; start btmanagerd; sleep 3; status btmanagerd; status acsbtfd; }
case "$1" in
  on)
    [ -f "$BAK" ] || cp -p "$CONF" "$BAK" || exit 1
    sed -i 's/^BtSnoopLogOutput=.*/BtSnoopLogOutput=true/' "$CONF"
    grep ^BtSnoop "$CONF"; restart ;;
  off)
    [ -f "$BAK" ] && mv "$BAK" "$CONF"
    grep ^BtSnoop "$CONF"; restart ;;
  *) echo "usage: $0 on|off"; exit 2 ;;
esac
