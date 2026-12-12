#!/bin/sh
# audiotest.sh: can this Kindle play sound over Bluetooth? The firmware's GStreamer has only a few elements, so
# raw sound (16-bit stereo, 44.1 kHz) goes straight into mixersink. Connect headphones in Kindle Settings first.
# The result is also in /mnt/us/audiotest.txt.
U=https://raw.githubusercontent.com/philffm/kindle-palmos/main/tools
{
  echo "== bluetooth: $(lipc-get-prop com.lab126.btfd BTconnectedDevName 2>&1) (state $(lipc-get-prop com.lab126.btfd BTstate 2>&1))"
  ls /usr/bin/ace_bt_cli 2>/dev/null
  echo "== mixersink"
  gst-inspect mixersink 2>&1 | grep -v -i "warning\|ivona\|failed to load" | sed -n '/Pad Templates/,/Element Flags/p' | head -40
  gst-inspect mixersink 2>&1 | grep -v -i "warning\|ivona\|failed to load" | sed -n '/Element Properties/,$p' | head -40
  echo "== tone 1 (1.5 s, with caps)"
  wget -q --no-check-certificate -O /tmp/tone.raw $U/tone.raw
  gst-launch fdsrc fd=0 ! "audio/x-raw-int,rate=44100,channels=2,width=16,depth=16,signed=true,endianness=1234" ! mixersink < /tmp/tone.raw 2>&1 | grep -v -i "ivona\|libgstttssrc" | tail -4
  echo "== tone 2 (no caps)"
  gst-launch filesrc location=/tmp/tone.raw ! mixersink 2>&1 | grep -v -i "ivona\|libgstttssrc" | tail -4
  echo "== tools"
  ls /usr/bin | grep -i -E "aplay|mplay|amixer|audio" | tr '\n' ' '; echo
} > /mnt/us/audiotest.txt 2>&1
cat /mnt/us/audiotest.txt
