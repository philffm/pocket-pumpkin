#!/usr/bin/env python3
"""Decode raw Bluetooth CVSD (64 kbit/s, as /dev/btcvsd delivers it) to an 8 kHz 16-bit WAV.
usage: cvsd_decode.py in.raw out.wav"""
import math, struct, sys, wave

def cvsd(data, lsb_first=True):
    x, step, last = 0.0, 10.0, []
    order = range(8) if lsb_first else range(7, -1, -1)
    for byte in data:
        for i in order:
            bit = (byte >> i) & 1
            last = (last + [bit])[-4:]
            if len(last) == 4 and len(set(last)) == 1:     # slope overload: grow the step
                step = min(step + 10, 1280)
            else:
                step = max(step * (1 - 1 / 1024), 10)
            y = x + (-step if bit else step)
            y = max(-32768, min(32767, y))
            x = y * (1 - 1 / 32)
            yield y

def down8(s, taps=96, cut=3600 / 64000):
    h = []
    for n in range(taps):
        m = n - (taps - 1) / 2
        h.append((math.sin(2 * math.pi * cut * m) / (math.pi * m) if m else 2 * cut)
                 * (0.54 - 0.46 * math.cos(2 * math.pi * n / (taps - 1))))
    g = sum(h)
    h = [v / g for v in h]
    for i in range(0, len(s) - taps, 8):
        yield max(-32768, min(32767, int(sum(a * b for a, b in zip(h, s[i:i + taps])))))

data = open(sys.argv[1], 'rb').read()
pcm = list(down8(list(cvsd(data))))
with wave.open(sys.argv[2], 'wb') as w:
    w.setnchannels(1); w.setsampwidth(2); w.setframerate(8000)
    w.writeframes(struct.pack('<%dh' % len(pcm), *pcm))
rms = [int(math.sqrt(sum(v * v for v in pcm[i:i + 4000]) / 4000)) for i in range(0, len(pcm) - 4000, 4000)]
idle = sum(1 for b in data if b in (0x55, 0xaa)) / len(data)
print(f'{len(pcm) / 8000:.1f} s, peak {max(map(abs, pcm))}, idle bytes {idle:.0%}')
print('loudness per half second:', rms)
# how much of the energy sits below 1 kHz: speech does, noise from a wrong bit order doesn't
lp, a, b = 0.0, 0.0, 0.0
for v in pcm:
    lp += 0.45 * (v - lp); a += lp * lp; b += v * v
print(f'low-band share {a / (b or 1):.2f}')
