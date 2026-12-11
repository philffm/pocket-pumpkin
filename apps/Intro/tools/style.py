import cv2, numpy as np, subprocess
from stills import grab, W, H
exec(open('enc.py').read().split('prev = np.zeros')[0].split('def rle')[1].join(['def rle','']) if False else '')
def rle(b):
    out = bytearray(); i = 0; n = len(b)
    while i < n:
        j = i
        while j < n and b[j] == 0 and j - i < 128: j += 1
        if j > i: out.append(j - i - 1); i = j; continue
        j = i
        while j < n and j - i < 127 and not (b[j] == 0 and j + 1 < n and b[j + 1] == 0): j += 1
        out.append(127 + (j - i)); out += bytes(b[i:j]); i = j
    return out
def atkinson(g):
    g = g.astype(np.float32).copy(); h, w = g.shape; o = np.zeros((h, w), np.uint8)
    for y in range(h):
        for x in range(w):
            v = 255 if g[y, x] > 127 else 0; e = (g[y, x] - v) / 8; o[y, x] = v > 0
            for dx, dy in ((1,0),(2,0),(-1,1),(0,1),(1,1),(0,2)):
                if 0 <= x+dx < w and y+dy < h: g[y+dy, x+dx] += e
    return o
def prep(g, gamma=1.0):
    g = cv2.resize(g, (W, H), interpolation=cv2.INTER_AREA)
    g = cv2.createCLAHE(2.0, (4, 4)).apply(g)
    return np.clip(255 * (g / 255.0) ** gamma, 0, 255)
def poster(g):
    g = cv2.resize(g, (W, H), interpolation=cv2.INTER_AREA); g = cv2.createCLAHE(2.5, (4, 4)).apply(g)
    g = cv2.GaussianBlur(g, (0, 0), 1.0)
    return (g > 110).astype(np.uint8)
srcs = [('../flow/resi.mp4', 3.0, None), ('../flow/phil_ui.mp4', 5.3, 300), ('../flow/phil_ui.mp4', 7.0, None), ('../flow/bench.mp4', 5.5, None)]
rows = []
for name, fn in [('atk', lambda g: atkinson(prep(g, 0.9))), ('poster', poster)]:
    ims = []; tot = 0
    for s in srcs:
        b = fn(grab(*s)); ims.append(b * 255); tot += len(rle(np.packbits(b ^ 0, axis=1).ravel()))
    print(name, tot // 4, 'bytes/still'); rows.append(cv2.hconcat(ims))
cv2.imwrite('/tmp/style.png', cv2.resize(cv2.vconcat(rows), None, fx=2, fy=2, interpolation=cv2.INTER_NEAREST))
