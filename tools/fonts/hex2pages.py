#!/usr/bin/env python3
"""Make page fonts of the Unicode plug-in from a GNU Unifont .hex file.

usage: hex2pages.py UNIFONT.hex DST PAGE...      (PAGE = two hex digits, the high byte of the characters: 30 = kana, 4e..9f = Han)

Writes DST/unscii_8_XX_high.txt (16 rows, 144 dpi, the Unifont pixels as they are: 8 or 16 wide) and DST/unscii_8_XX_low.txt
(8 rows, 72 dpi: every 2x2 block becomes one pixel if two of its four are set), in the font text format of pilrc, the same
names as the Unscii pages so that gen_rcp.py makes the resource file. Characters the .hex has no picture for are left out
(an app shows them as a blank). The ascent is 14 and the descent 2 for 16 rows, so the glyphs sit on the Latin baseline."""
import os, sys
hexf, dst, pages = sys.argv[1], sys.argv[2], [p.lower() for p in sys.argv[3:]]
os.makedirs(dst, exist_ok=True)
glyphs = {}
for line in open(hexf):
    line = line.strip()
    if not line or ':' not in line: continue
    cp, data = line.split(':')
    cp = int(cp, 16)
    if cp >= 0x10000 or f'{cp >> 8:02x}' not in pages: continue
    w = len(data) // 32 * 8   # 32 hex digits = 8x16, 64 = 16x16
    bits = [bin(int(data[i:i + w // 4], 16))[2:].zfill(w) for i in range(0, len(data), w // 4)]
    glyphs[cp] = bits
def low(bits):
    w = len(bits[0]); out = []
    for y in range(0, 16, 2):
        row = ''
        for x in range(0, w, 2):
            n = sum(1 for dy in (0, 1) for dx in (0, 1) if x + dx < w and bits[y + dy][x + dx] == '1')
            row += '#' if n >= 2 else '-'
        out.append(row)
    return out
for p in pages:
    hi = ['fontType 37376', 'ascent 14', 'descent 2', '']
    lo = ['fontType 36864', 'ascent 7', 'descent 1', '']
    n = 0
    for c in range(256):
        b = glyphs.get(int(p, 16) * 256 + c)
        if not b: continue
        n += 1
        hi += [f'GLYPH {c}'] + [r.replace('1', '#').replace('0', '-') for r in b] + ['']
        lo += [f'GLYPH {c}'] + low(b) + ['']
    if not n: sys.stderr.write(f'page {p}: no glyphs\n'); continue
    open(os.path.join(dst, f'unscii_8_{p}_high.txt'), 'w').write('\n'.join(hi))
    open(os.path.join(dst, f'unscii_8_{p}_low.txt'), 'w').write('\n'.join(lo))
    print(f'page {p}: {n} glyphs')
