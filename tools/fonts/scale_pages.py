#!/usr/bin/env python3
"""Scale Unscii pages (font text format) for the Kindle: unscii_8_XX_{low,high}.txt are 8x8 pixels at 144 dpi, which is
tiny next to the Kindle's text. Writes SRC's pages to DST with the 144 dpi font enlarged SCALE times (pixels doubled)
and PAD blank rows on top (so the baseline meets the Latin font's), and the 72 dpi font as the original 8x8.

usage: scale_pages.py SRC DST SCALE PAD PAGE..."""
import os, sys
src, dst, scale, pad, pages = sys.argv[1], sys.argv[2], int(sys.argv[3]), int(sys.argv[4]), sys.argv[5:]
os.makedirs(dst, exist_ok=True)
def parse(path):
    head, glyphs, cur = {}, [], None
    for line in open(path).read().split('\n'):
        if line.startswith('GLYPH'): cur = [line, []]; glyphs.append(cur)
        elif cur is None:
            if line.strip(): k, v = line.split(None, 1); head[k] = v
        elif line.strip(): cur[1].append(line.strip())
    return head, glyphs
def write(path, head, glyphs, scale, pad):
    out = [f"fontType {head['fontType']}", f"ascent {int(head['ascent']) * scale + pad}", f"descent {int(head['descent']) * scale}", '']
    for name, rows in glyphs:
        out.append(name)
        w = len(rows[0]) * scale if rows else 0
        for _ in range(pad): out.append('-' * w)
        for r in rows:
            s = ''.join(c * scale for c in r)
            for _ in range(scale): out.append(s)
        out.append('')
    open(path, 'w').write('\n'.join(out))
for p in pages:
    hi, lo = f'unscii_8_{p}_high.txt', f'unscii_8_{p}_low.txt'
    if not os.path.exists(os.path.join(src, hi)): sys.stderr.write(f'page {p}: no file\n'); continue
    head, g = parse(os.path.join(src, hi))
    write(os.path.join(dst, hi), head, g, scale, pad)
    lh = parse(os.path.join(src, lo))[0]   # the low file keeps its own fontType (the density is in it)
    write(os.path.join(dst, lo), {'fontType': lh['fontType'], 'ascent': head['ascent'], 'descent': head['descent']}, g, 1, 0)
