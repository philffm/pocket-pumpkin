# Atkinson dithering to 1 bit (1 = white), as the Mac did it
import numpy as np
def atkinson(g):
    g = g.astype(np.float32).copy(); h, w = g.shape; o = np.zeros((h, w), np.uint8)
    for y in range(h):
        for x in range(w):
            v = 255 if g[y, x] > 127 else 0; e = (g[y, x] - v) / 8; o[y, x] = v > 0
            for dx, dy in ((1,0),(2,0),(-1,1),(0,1),(1,1),(0,2)):
                if 0 <= x+dx < w and y+dy < h: g[y+dy, x+dx] += e
    return o
