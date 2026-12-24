#!/usr/bin/env python3
"""add_icon.py NAME CREATOR: adds (or replaces) one icon in apps/Home/iconsets.h in the three styles Line, Tile and Two-tone.

pack.py makes the whole file from the design page; when only one icon is new this draws it the same way (176 px sheet cell, box-reduced
to 44 px, four gray levels) and writes it into the file. Only 'search' is drawn here; add a drawing to DRAW for more.
Usage (from the repository root):  python3 tools/iconset/add_icon.py search Ksrc
Other apps are made from their Classic icon (--bmp): the drawing is cut to its content and scaled to fit; Tile is the same in white on a
black tile; Two-tone fills what the lines enclose with gray. A hand drawing (like search) is better when an icon matters; this one is
consistent and fast, and can be replaced later by adding a drawing to DRAW.
    python3 tools/iconset/add_icon.py games Kgam --bmp apps/Games/icon_large_x2.bmp
"""
import re, sys
from PIL import Image, ImageDraw

SZ, CELL, K = 44, 176, 4   # the cell is drawn four times larger and reduced

def lev(l): return 0 if l > 232 else 1 if l > 150 else 2 if l > 70 else 3
def canvas(bg): return Image.new('L', (CELL * K, CELL * K), bg)
def sc(*p): return [v * K for v in p]

def search(style):   # a magnifying glass; same weight as the other icons (stroke 17.6 of 176)
    w = int(17.6 * K)
    if style == 'line':
        im = canvas(255); ink = 0; fill = None
    elif style == 'tile':
        im = canvas(255); d = ImageDraw.Draw(im); d.rounded_rectangle(sc(8, 8, 168, 168), radius=40 * K, fill=0); ink = 255; fill = None
    else:   # two-tone: a gray lens, black frame and handle
        im = canvas(255); ink = 0; fill = 110
    d = ImageDraw.Draw(im)
    cx, cy, r = 70, 68, 50
    if fill is not None: d.ellipse(sc(cx - r, cy - r, cx + r, cy + r), fill=fill)
    d.ellipse(sc(cx - r, cy - r, cx + r, cy + r), outline=ink, width=w)
    d.line(sc(cx + 36, cy + 36, 147, 145), fill=ink, width=w)
    for x, y in ((cx + 36, cy + 36), (147, 145)): d.ellipse(sc(x - 8.8, y - 8.8, x + 8.8, y + 8.8), fill=ink)
    return im

DRAW = {'search': search}

def levels(im):
    c = im if im.size == (SZ, SZ) else im.resize((SZ, SZ), Image.BOX)
    return [lev(p) for p in c.getdata()]

def pack(lv):
    b = bytearray()
    for k in range(0, len(lv), 4):
        a = lv[k:k + 4]; b.append(a[0] << 6 | a[1] << 4 | a[2] << 2 | a[3])
    return b

def from_bmp(path, style):
    from collections import deque
    src = Image.open(path).convert('RGB'); W, H = src.size
    ink = Image.new('L', (W, H), 0)   # 255 where the Classic icon is black
    ink.putdata([255 if (r < 90 and g < 90 and b < 90) else 0 for r, g, b in src.getdata()])
    box = ink.getbbox()
    ink = ink.crop(box); w, h = ink.size
    fit = 26 if style == 'tile' else 32   # the content fits this many pixels (of 44)
    k = fit / max(w, h); nw, nh = max(1, round(w * k)), max(1, round(h * k))
    X0, Y0 = (SZ - nw) // 2, (SZ - nh) // 2
    # fill: what the lines enclose (not reachable from outside the content) for the two-tone style
    inside = None
    if style == 'two':
        g = Image.new('L', (w + 2, h + 2), 0); g.paste(ink, (1, 1)); px = g.load(); seen = {(0, 0)}; q = deque([(0, 0)])
        while q:
            x, y = q.popleft()
            for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                a, b = x + dx, y + dy
                if 0 <= a < w + 2 and 0 <= b < h + 2 and (a, b) not in seen and px[a, b] < 128: seen.add((a, b)); q.append((a, b))
        inside = Image.new('L', (w, h), 0); ip = inside.load()
        for y in range(h):
            for x in range(w):
                if px[x + 1, y + 1] < 128 and (x + 1, y + 1) not in seen: ip[x, y] = 255
        inside = inside.resize((nw, nh), Image.BOX)
    ink = ink.resize((nw, nh), Image.BOX)
    out = Image.new('L', (SZ, SZ), 255)
    if style == 'tile':
        ImageDraw.Draw(out).rounded_rectangle((2, 2, SZ - 3, SZ - 3), radius=10, fill=0)
        out.paste(Image.eval(ink, lambda v: v), (X0, Y0), ink)   # white where there is ink
        o = out.load(); ip = ink.load()
        for y in range(nh):
            for x in range(nw): o[X0 + x, Y0 + y] = round(255 * ip[x, y] / 255) if ip[x, y] else o[X0 + x, Y0 + y]
        return out
    o = out.load(); ip = ink.load(); fp = inside.load() if inside else None
    for y in range(nh):
        for x in range(nw):
            v = 255 - ip[x, y]
            if fp and fp[x, y]: v = min(v, 255 - int((255 - 110) * fp[x, y] / 255))
            o[X0 + x, Y0 + y] = v
    return out

def main(name, creator, bmp=None):
    p = 'apps/Home/iconsets.h'
    s = open(p).read()
    info = re.findall(r'  \{ "(\w+)", \{ (\'\w+\'), ([^}]*) \} \},\n', s)
    n = len(info)
    body = re.search(r'isetData\[3\]\[ISET_N\]\[\d+\] = \{(.*)\};\n#endif', s, re.S).group(1)
    rows = re.findall(r'  \{([\d,]+)\},\n', body)
    assert len(rows) == 3 * n, (len(rows), n)
    sets = [rows[i * n:(i + 1) * n] for i in range(3)]
    draw = (lambda st: from_bmp(bmp, st)) if bmp else DRAW[name]
    new = [','.join(str(x) for x in pack(levels(draw(st)))) for st in ('line', 'tile', 'two')]
    names = [i[0] for i in info]
    if name in names:
        k = names.index(name)
        info[k] = (name, "'%s'" % creator, info[k][2])
        for si in range(3): sets[si][k] = new[si]
    else:
        info.append((name, "'%s'" % creator, '0'))
        for si in range(3): sets[si].append(new[si])
    n = len(info)
    head = s[:s.index('#define ISET_N')]
    out = [head + '#define ISET_N %d' % n, '#define ISET_SIZE %d' % SZ,
           'static const struct { const char *name; unsigned long creator[2]; } isetInfo[ISET_N] = {']
    for nm, c1, c2 in info: out.append('  { "%s", { %s, %s } },' % (nm, c1, c2))
    out.append('};')
    out.append('static const unsigned char isetData[3][ISET_N][%d] = {' % (SZ * SZ // 4))
    for si in range(3):
        out.append(' {')
        for r in sets[si]: out.append('  {%s},' % r)
        out.append(' },')
    out += ['};', '#endif']
    open(p, 'w').write('\n'.join(out) + '\n')
    print(name, 'in', p, ':', n, 'icons')

if __name__ == '__main__':
    main(sys.argv[1], sys.argv[2], sys.argv[sys.argv.index('--bmp') + 1] if '--bmp' in sys.argv else None)
