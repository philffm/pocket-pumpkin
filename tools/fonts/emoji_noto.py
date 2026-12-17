#!/usr/bin/env python3
"""The emoji page of the Unicode plug-in, drawn from Noto Emoji (monochrome, SIL OFL; not in the repo).

usage: emoji_noto.py NotoEmoji.woff2 EMOJI.LUA DST WORKDIR [CHROME]

Takes every code point that emoji.lua knows (its set(...) lines), draws each with Chrome at a large size, shrinks it to
16x16 (and 8x8) and keeps it if it comes out dark enough. Writes DST/unscii_8_E0_{high,low}.txt (and E1... if more than 256),
the U+E000.. order into DST/emoji_pic.lua (code point -> index) for emoji.lua, and WORKDIR/preview.png."""
import os, re, subprocess, sys
from PIL import Image
font, lua, dst, work = sys.argv[1:5]
chrome = sys.argv[5] if len(sys.argv) > 5 else '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome'
os.makedirs(dst, exist_ok=True); os.makedirs(work, exist_ok=True)
cps = []
for line in open(lua):
    m = re.match(r'set\("([^"]*)", "([0-9A-F ]*)"\)', line)
    if not m or not m.group(1): continue   # the last set("") is the joiners
    for c in m.group(2).split():
        v = int(c, 16)
        if v not in cps and v >= 0x2000: cps.append(v)
CELL, N, COLS = 160, len(cps), 16
rows = (N + COLS - 1) // COLS
cells = ''.join(f'<div class="c">&#x{v:X};&#xFE0E;</div>' for v in cps)
open(os.path.join(work, 'sheet.html'), 'w').write(f'''<!doctype html><meta charset="utf-8"><style>
@font-face{{font-family:E;src:url("file://{os.path.abspath(font)}");font-weight:100 900}}
body{{margin:0;background:#fff}} .c{{float:left;width:{CELL}px;height:{CELL}px;font:700 {CELL - 30}px/{CELL}px E;text-align:center;color:#000;overflow:hidden}}
</style><div style="width:{CELL * COLS}px">{cells}</div>''')
png = os.path.join(work, 'sheet.png')
subprocess.run([chrome, '--headless=new', '--disable-gpu', '--hide-scrollbars', '--force-device-scale-factor=1',
                f'--window-size={CELL * COLS},{CELL * rows}', f'--screenshot={png}', 'file://' + os.path.abspath(os.path.join(work, 'sheet.html'))],
               check=True, capture_output=True)
im = Image.open(png).convert('L')
def bits(img, n, thr):
    img = img.resize((n, n), Image.BOX)
    return [''.join('#' if img.getpixel((x, y)) < thr else '-' for x in range(n)) for y in range(n)]
pages, kept, prev = {}, [], Image.new('L', (COLS * 18, rows * 18), 255)
for i, v in enumerate(cps):
    cx, cy = (i % COLS) * CELL, (i // COLS) * CELL
    cell = im.crop((cx, cy, cx + CELL, cy + CELL))
    hi = bits(cell, 16, 170)
    if sum(r.count('#') for r in hi) < 6: sys.stderr.write(f'U+{v:X}: blank, skipped\n'); continue
    lo = bits(cell, 8, 150)
    idx = len(kept); kept.append(v)
    pages.setdefault(idx >> 8, []).append((idx & 255, hi, lo))
    for y in range(16):
        for x in range(16):
            if hi[y][x] == '#': prev.putpixel(((i % COLS) * 18 + x, (i // COLS) * 18 + y), 0)
prev.resize((prev.width * 3, prev.height * 3), Image.NEAREST).save(os.path.join(work, 'preview.png'))
for p, gl in pages.items():
    name = f'E{p}'
    for dens, ft, asc, des, k in (('high', 37376, 14, 2, 1), ('low', 36864, 7, 1, 2)):
        t = [f'fontType {ft}', f'ascent {asc}', f'descent {des}', '']
        for c, hi, lo in gl: t += [f'GLYPH {c}'] + (hi if k == 1 else lo) + ['']
        open(os.path.join(dst, f'unscii_8_{name}_{dens}.txt'), 'w').write('\n'.join(t))
open(os.path.join(dst, 'emoji_pic.lua'), 'w').write(
    '-- made by tools/fonts/emoji_noto.py: emoji code point -> index of its picture on the Unicode plug-in\'s emoji pages (U+E000 + index)\nreturn {\n' +
    ''.join(f'  [0x{v:X}] = {i},\n' for i, v in enumerate(kept)) + '}\n')
print(len(kept), 'emoji,', len(pages), 'page(s)')
