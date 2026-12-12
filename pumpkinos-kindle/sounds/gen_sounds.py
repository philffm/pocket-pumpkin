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
