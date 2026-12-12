#!/bin/sh
# audiotest.sh: can this Kindle play sound over Bluetooth? Prints what it finds and plays a 3-second tone.
# Pair and connect headphones in the Kindle's own Settings > Bluetooth first. Result also in /mnt/us/audiotest.txt.
{
  echo "== model"; cat /proc/usid 2>/dev/null | head -c 6; echo; uname -r
  echo "== bluetooth"
  echo "state: $(lipc-get-prop com.lab126.btfd BTstate 2>&1)"
  echo "connected: $(lipc-get-prop com.lab126.btfd BTconnectedDevName 2>&1)"
  ls /usr/bin/ace_bt_cli 2>/dev/null
  echo "== gstreamer"
  ls /usr/bin | grep -i gst
  ls /usr/lib/gstreamer-0.10 2>&1 | tr '\n' ' '; echo
  GST=$(command -v gst-launch || command -v gst-launch-0.10)
  echo "gst-launch: ${GST:-none}"
  echo "== tone (you should hear 3 seconds)"
  [ -n "$GST" ] && $GST audiotestsrc num-buffers=130 ! audioconvert ! audioresample ! mixersink 2>&1 | tail -3
  echo "== audio services"
  lipc-probe -l 2>/dev/null | grep -i -E "audio|player|bt" | head
} > /mnt/us/audiotest.txt 2>&1
cat /mnt/us/audiotest.txt
