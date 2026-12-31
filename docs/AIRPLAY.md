# AirPlay (sending)

Listen can play on an AirPlay speaker on the home network: **Sound ▸ Play on**, then **Search**. Music, radio, podcasts
go there; system sounds and the alarm stay on the Kindle. The sound arrives about 2 seconds later.

The quick settings have the same choice: the **Play on** tile. A tap on a chosen speaker goes back to the Kindle; the
sliders (or a tap while the Kindle plays) open the list, and the search starts by itself.

Only speakers that ask for **no password and no encryption** work (classic AirPlay audio): shairport-sync, for example
on a Raspberry Pi or as a Home Assistant add-on, and many older speakers. HomePod, Apple TV and Macs want a sign-in and
are not listed.

The sender is `tools/raopsend` (`bin/raopsend` on the Kindle). While it sends, the firewall lets the speaker's address
send UDP to the Kindle.

```sh
zig cc -target arm-linux-musleabihf -mcpu=cortex_a8 -Os -static -s -o raopsend tools/raopsend/raopsend.c
cc -o raopsend tools/raopsend/raopsend.c && python3 tools/raopsend/test.py ./raopsend   # against a pretend speaker
```
