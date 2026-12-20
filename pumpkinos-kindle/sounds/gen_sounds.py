# gen_sounds.py: the system sounds, made here from sine waves (our own, no one else's), 22050 Hz mono 16-bit WAV
import wave, struct, math
R = 22050
def tone(f, d, vol=.5, decay=6.0, harm=(1, .3, .1)):
    n = int(R * d)
    return [vol * math.exp(-decay * i / R) * sum(a * math.sin(2 * math.pi * f * (k + 1) * i / R) for k, a in enumerate(harm)) * min(1, i / (R * .004)) for i in range(n)]
def mix(*parts):   # (start seconds, samples)
    n = max(int(s * R) + len(p) for s, p in parts); out = [0.0] * n
    for s, p in parts:
        o = int(s * R)
        for i, v in enumerate(p): out[o + i] += v
    return out
def save(name, s):
    peak = max(1e-9, max(abs(v) for v in s)); g = min(1.0, .9 / peak)
    w = wave.open(name + '.wav', 'w'); w.setnchannels(1); w.setsampwidth(2); w.setframerate(R)
    w.writeframes(b''.join(struct.pack('<h', int(v * g * 32767)) for v in s)); w.close()
save('chime', mix((0, tone(880, 1.2, decay=3)), (.35, tone(659.3, 1.6, decay=2.5))))                 # alarms, reminders
save('beep', mix(*[(i * .28, tone(1046.5, .16, decay=12, harm=(1, .15))) for i in range(3)]))          # the timer at 0
save('startup', mix((0, tone(523.3, .9, .4, 4)), (.12, tone(784, .9, .4, 4)), (.24, tone(1046.5, 1.2, .45, 3))))   # a rising chord
save('click', tone(2000, .025, .6, 120, (1,)))                                                       # taps and keys
save('pop', mix((0, tone(740, .12, .5, 25)), (.07, tone(1108.7, .18, .5, 18))))                       # sync done, new posts
# the modem handshake for Home's connection panel: dial tone, dialling, the answer tone, then the training
# warble and the hiss of the line (all synthesized here)
import random
def sines(fs, d, vol=.3):
    n = int(R * d)
    return [vol * sum(math.sin(2 * math.pi * f * i / R) for f in fs) / len(fs) * min(1, i / (R * .005), (n - i) / (R * .005)) for i in range(n)]
def fsk(f0, f1, d, baud, vol=.3, seed=1):
    rnd = random.Random(seed); n = int(R * d); ph = 0.0; out = []; f = f0
    for i in range(n):
        if i % int(R / baud) == 0: f = f1 if rnd.random() < .5 else f0
        ph += 2 * math.pi * f / R; out.append(vol * math.sin(ph) * min(1, i / (R * .005), (n - i) / (R * .005)))
    return out
def hiss(d, vol=.25, seed=2):
    rnd = random.Random(seed); n = int(R * d); out = []; a = b = 0.0
    for i in range(n):
        x = rnd.uniform(-1, 1); a += .35 * (x - a); b += .5 * (a - b)   # a soft band of noise
        env = min(1, i / (R * .02)) * (1 - i / n) ** 1.5
        out.append(vol * 3 * (a - b) * env * (.6 + .4 * math.sin(2 * math.pi * 1800 * i / R)))
    return out
answer = [v * (1 if int(i / (R * .15)) % 2 == 0 else -1) for i, v in enumerate(sines((2100,), .5, .28))]
keys = [(697, 1209), (770, 1336), (852, 1477), (941, 1336)]
save('modem', mix((0, sines((350, 440), .35, .25)),
                  *[(.42 + k * .1, sines(keys[k], .07, .3)) for k in range(4)],
                  (.95, answer), (1.5, fsk(1650, 1850, .3, 300)), (1.82, fsk(1200, 2400, .22, 600, .25, 3)),
                  (2.05, hiss(.6))))

# the Phone app, in the manner of phones around 2000 (our own tunes):
def square(f, d, vol=.22):   # the thin voice of a one-note ringer
    n = int(R * d)
    return [vol * (math.sin(2 * math.pi * f * i / R) + math.sin(6 * math.pi * f * i / R) / 3 + math.sin(10 * math.pi * f * i / R) / 5)
            * min(1, i / (R * .004), (n - i) / (R * .004)) for i in range(n)]
# dialling: the line opens, then seven keys
dialled = [(697, 1336), (852, 1209), (770, 1477), (941, 1336), (697, 1209), (852, 1477), (770, 1336)]
save('call-dial', [v * .6 for v in mix((0, sines((425,), .5, .3)), *[(.62 + k * .15, sines(dialled[k], .09, .5)) for k in range(7)])])
# connecting: two short pips, while nothing is heard from the other side yet
save('call-wait', [v * .35 for v in mix((0, sines((1400,), .07, .4)), (.16, sines((1400,), .07, .4)))])
# it rings at the other end: the European tone, one second
save('call-ring', [v * .4 for v in sines((425,), 1.0, .5)])
# somebody calls: a short monophonic tune, twice
tune = [(988, .09), (1319, .09), (1568, .09), (1976, .18), (1568, .09), (1760, .09), (1319, .27)]
notes, at = [], 0.0
for again in (0.0, 1.25):
    at = again
    for f, d in tune:
        notes.append((at, square(f, d * .92))); at += d
save('call-incoming', [v * .7 for v in mix(*notes)])
