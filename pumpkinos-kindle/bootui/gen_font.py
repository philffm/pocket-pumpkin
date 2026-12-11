# 8x16 pixel font from GNU Unifont (OFL / GPL with font exception) for bootui: ASCII 32..126, 16 bytes per glyph
from PIL import Image, ImageDraw, ImageFont
f = ImageFont.truetype('/usr/share/fonts/opentype/unifont/unifont.otf', 16)
asc, desc = f.getmetrics()
out = []
for c in range(32, 127):
    im = Image.new('1', (8, 16), 0)
    ImageDraw.Draw(im).text((0, 16 - asc - desc + 0), chr(c), font=f, fill=1)
    rows = []
    for y in range(16):
        b = 0
        for x in range(8):
            if im.getpixel((x, y)): b |= 0x80 >> x
        b |= b >> 1   # bold, chunkier on e-ink
        rows.append(b)
    out.append(rows)
with open('font8x16.h', 'w') as h:
    h.write('// 8x16 glyphs, ASCII 32..126, from GNU Unifont (SIL OFL 1.1 / GPLv2+ with font embedding exception)\n')
    h.write('static const unsigned char font8x16[95][16] = {\n')
    for r in out: h.write('  {' + ','.join('0x%02x' % b for b in r) + '},\n')
    h.write('};\n')
for c in 'A#.g':
    r = out[ord(c) - 32]; print('\n'.join(''.join('#' if b & (0x80 >> x) else '.' for x in range(8)) for b in r)); print()
print(asc, desc)
