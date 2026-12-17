import zlib, struct, math
class C:
    def __init__(s, w, h): s.w, s.h = w, h; s.d = [bytearray(w) for _ in range(h)]
    def px(s, x, y, v=1):
        if 0 <= x < s.w and 0 <= y < s.h: s.d[y][x] = v
    def get(s, x, y): return s.d[y][x] if 0 <= x < s.w and 0 <= y < s.h else 0
    def clear(s, v=0):
        for r in s.d:
            for i in range(s.w): r[i] = v
    def line(s, x0, y0, x1, y1, v=1):
        dx, dy = abs(x1-x0), -abs(y1-y0); sx = 1 if x0 < x1 else -1; sy = 1 if y0 < y1 else -1; e = dx+dy
        while True:
            s.px(x0, y0, v)
            if x0 == x1 and y0 == y1: break
            e2 = 2*e
            if e2 >= dy: e += dy; x0 += sx
            if e2 <= dx: e += dx; y0 += sy
    def paste(s, o, x, y, key=None):   # key: None = copy all, 0 = white transparent
        for j in range(o.h):
            for i in range(o.w):
                v = o.d[j][i]
                if key is None or v != key: s.px(x+i, y+j, v)
    def paste_mask(s, o, x, y, m):   # m: mask canvas; where mask=1 take o
        for j in range(o.h):
            for i in range(o.w):
                if m.d[j][i]: s.px(x+i, y+j, o.d[j][i])
    def flip(s):
        n = C(s.w, s.h)
        for j in range(s.h):
            for i in range(s.w): n.d[j][s.w-1-i] = s.d[j][i]
        return n
    def scaled(s, k):
        n = C(s.w*k, s.h*k)
        for j in range(n.h):
            for i in range(n.w): n.d[j][i] = s.d[j//k][i//k]
        return n
    def png(s, path, k=6):
        w, h = s.w*k, s.h*k; raw = b''
        for j in range(h):
            raw += b'\0' + bytes(0 if s.d[j//k][i//k] else 255 for i in range(w))
        def ch(t, d): c = struct.pack('>I', len(d))+t+d; return c+struct.pack('>I', zlib.crc32(t+d) & 0xffffffff)
        open(path, 'wb').write(b'\x89PNG\r\n\x1a\n'+ch(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 0, 0, 0, 0))+ch(b'IDAT', zlib.compress(raw, 9))+ch(b'IEND', b''))
    def svg(s, k=4, extra=''):   # runs of black pixels as rects, one path
        p = []
        for j in range(s.h):
            i = 0
            while i < s.w:
                if s.d[j][i]:
                    a = i
                    while i < s.w and s.d[j][i]: i += 1
                    p.append(f'M{a} {j}h{i-a}v1h-{i-a}z')
                else: i += 1
        return f'<svg xmlns="http://www.w3.org/2000/svg" width="{s.w*k}" height="{s.h*k}" viewBox="0 0 {s.w} {s.h}" shape-rendering="crispEdges" {extra}><path d="{"".join(p)}" fill="#000"/></svg>'

# shapes are sets of points
def ell(cx, cy, rx, ry):
    S = set()
    for y in range(int(cy-ry)-1, int(cy+ry)+2):
        for x in range(int(cx-rx)-1, int(cx+rx)+2):
            if ((x-cx)/(rx+.0001))**2 + ((y-cy)/(ry+.0001))**2 <= 1.0: S.add((x, y))
    return S
def rct(x0, y0, x1, y1): return {(x, y) for y in range(y0, y1+1) for x in range(x0, x1+1)}
def poly(pts):
    S = set(); ys = [p[1] for p in pts]; n = len(pts)
    for y in range(min(ys), max(ys)+1):
        xs = []
        for i in range(n):
            (x0, y0), (x1, y1) = pts[i], pts[(i+1) % n]
            if y0 == y1: continue
            if min(y0, y1) <= y < max(y0, y1) or y == max(y0, y1) == y:
                if min(y0, y1) <= y <= max(y0, y1):
                    xs.append(x0 + (y-y0)*(x1-x0)/(y1-y0))
        xs.sort()
        for a, b in zip(xs[0::2], xs[1::2]):
            for x in range(int(math.floor(a+.5)), int(math.floor(b+.5))+1): S.add((x, y))
    return S
def ring(S):   # the outline pixels: in S with a 4-neighbour outside
    return {(x, y) for (x, y) in S if any((x+dx, y+dy) not in S for dx, dy in ((1,0),(-1,0),(0,1),(0,-1)))}
PAT = {
  'white': lambda x, y: 0, 'black': lambda x, y: 1,
  'check': lambda x, y: (x+y) & 1, 'light': lambda x, y: 1 if (x % 2 == 0 and y % 2 == 0) else 0,
  'dark': lambda x, y: 0 if (x % 2 == 1 and y % 2 == 1) else 1, 'hline': lambda x, y: y & 1, 'vline': lambda x, y: x & 1,
  'diag': lambda x, y: 1 if (x+y) % 3 == 0 else 0, 'diag2': lambda x, y: 1 if (x-y) % 3 == 0 else 0,
  'stripe': lambda x, y: 1 if x % 4 == 0 else 0, 'hstripe': lambda x, y: 1 if y % 4 < 2 else 0,
}
def draw(c, S, fill='white', out=True, outv=1):
    f = PAT[fill]
    for (x, y) in S: c.px(x, y, f(x, y))
    if out:
        for (x, y) in ring(S): c.px(x, y, outv)
def fillS(c, S, fill):
    f = PAT[fill]
    for (x, y) in S: c.px(x, y, f(x, y))
# 5x7 pixel font (caps and a few more), for the big logo
F5 = {
'M': ['10001','11011','10101','10101','10001','10001','10001'], 'A': ['01110','10001','10001','11111','10001','10001','10001'],
'I': ['111','010','010','010','010','010','111'], 'N': ['10001','11001','10101','10011','10001','10001','10001'],
'B': ['1111','10001','10001','1111','10001','10001','1111'], 'H': ['10001','10001','10001','11111','10001','10001','10001'], 'T': ['11111','00100','00100','00100','00100','00100','00100'],
}
def text(c, s, x, y, k=1, v=1, gap=1):
    for ch in s:
        g = F5[ch]; w = len(g[0])
        for j, r in enumerate(g):
            for i, b in enumerate(r):
                if b == '1':
                    for a in range(k):
                        for b2 in range(k): c.px(x+i*k+a, y+j*k+b2, v)
        x += (w+gap)*k
    return x
