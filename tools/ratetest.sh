#!/bin/sh
# ratetest.sh: plays 8 seconds of one of your songs twice, at 44.1 kHz and at 48 kHz, to hear which one sounds right.
# Stop the music in Palm OS first (Listen > Menu > Stop).
cd /mnt/us/pumpkin
S=$(find /mnt/us/palm/Music -name '*.mp3' | head -1)
[ -n "$S" ] || { echo "no mp3 in /mnt/us/palm/Music"; exit 1; }
echo "song: $S"
for r in 44100 48000; do
  echo "== $r Hz"
  ./audio/ffmpeg -v error -t 8 -i "$S" -ac 2 -ar $r -f s16le - | gst-launch fdsrc fd=0 ! "audio/x-raw-int,rate=$r,channels=2,width=16,depth=16,signed=true,endianness=1234" ! mixersink 2>/dev/null
  sleep 1
done
echo done
