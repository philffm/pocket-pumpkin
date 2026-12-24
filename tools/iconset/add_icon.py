#!/usr/bin/env python3
"""add_icon.py NAME CREATOR: adds (or replaces) one icon in apps/Home/iconsets.h in the three styles Line, Tile and Two-tone.

pack.py makes the whole file from the design page; when only one icon is new this draws it the same way (176 px sheet cell, box-reduced
to 44 px, four gray levels) and writes it into the file. Only 'search' is drawn here; add a drawing to DRAW for more.
Usage (from the repository root):  python3 tools/iconset/add_icon.py search Ksrc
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
    c = im.resize((SZ, SZ), Image.BOX)
    return [lev(p) for p in c.getdata()]

def pack(lv):
    b = bytearray()
    for k in range(0, len(lv), 4):
        a = lv[k:k + 4]; b.append(a[0] << 6 | a[1] << 4 | a[2] << 2 | a[3])
    return b

def main(name, creator):
    p = 'apps/Home/iconsets.h'
    s = open(p).read()
    info = re.findall(r'  \{ "(\w+)", \{ (\'\w+\'), ([^}]*) \} \},\n', s)
    n = len(info)
    body = re.search(r'isetData\[3\]\[ISET_N\]\[\d+\] = \{(.*)\};\n#endif', s, re.S).group(1)
    rows = re.findall(r'  \{([\d,]+)\},\n', body)
    assert len(rows) == 3 * n, (len(rows), n)
    sets = [rows[i * n:(i + 1) * n] for i in range(3)]
    new = [','.join(str(x) for x in pack(levels(DRAW[name](st)))) for st in ('line', 'tile', 'two')]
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
    main(sys.argv[1], sys.argv[2])
