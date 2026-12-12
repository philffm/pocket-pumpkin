# gen_tiles.py: the 34 tile faces + flowers + back as 1-bit pictures at two sizes, for tiles.h
# Characters and honours are drawn with Noto Sans CJK (SIL OFL 1.1).
from PIL import Image, ImageDraw, ImageFont
import sys
CJK = '/usr/share/fonts/opentype/noto/NotoSansCJK-Black.ttc'
CJKR = '/usr/share/fonts/opentype/noto/NotoSansCJK-Regular.ttc'
NUM = '一二三四五六七八九'
HON = '東南西北中發'
PIN = {1: [(15, 20)], 2: [(15, 11), (15, 29)], 3: [(8, 9), (15, 20), (22, 31)], 4: [(9, 11), (21, 11), (9, 29), (21, 29)],
       5: [(9, 10), (21, 10), (15, 20), (9, 30), (21, 30)], 6: [(9, 9), (21, 9), (9, 20), (21, 20), (9, 31), (21, 31)],
       7: [(7, 7), (15, 11), (23, 15), (9, 24), (21, 24), (9, 33), (21, 33)], 8: [(9, y) for y in (7, 15, 23, 31)] + [(21, y) for y in (7, 15, 23, 31)],
       9: [(x, y) for y in (9, 20, 31) for x in (7, 15, 23)]}
PR = {1: 9.5, 2: 6, 3: 4.8, 4: 4.8, 5: 4.4, 6: 3.9, 7: 3.6, 8: 3.4, 9: 3.4}
SOU = {2: [(15, 11), (15, 29)], 3: [(15, 11), (9, 29), (21, 29)], 4: [(10, 11), (20, 11), (10, 29), (20, 29)],
       5: [(9, 11), (21, 11), (15, 20), (9, 29), (21, 29)], 6: [(x, y) for y in (11, 29) for x in (7, 15, 23)],
       7: [(15, 7)] + [(x, y) for y in (20, 32) for x in (7, 15, 23)], 8: [(x, y) for y in (11, 29) for x in (6, 12, 18, 24)],
       9: [(x, y) for y in (8, 20, 32) for x in (7, 15, 23)]}
S = 8   # drawn 8x larger, then shrunk

def face(k, w, h):
    im = Image.new('L', (w * S, h * S), 255)
    d = ImageDraw.Draw(im)
    sx, sy = w * S / 30, h * S / 40     # the design grid is 30 x 40
    P = lambda x, y: (x * sx, y * sy)
    def text(t, cy, size, font=CJK):
        f = ImageFont.truetype(font, int(size * sy))
        bb = d.textbbox((0, 0), t, font=f)
        d.text((w * S / 2 - (bb[0] + bb[2]) / 2, cy * sy - (bb[1] + bb[3]) / 2), t, font=f, fill=0)
    if k < 9:
        text(NUM[k], 11.5, 15); text('萬', 29, 17, CJKR if w > 18 else CJKR)
        if w <= 24: pass
    elif k < 18:
        n = k - 8; r = PR[n]
        for x, y in PIN[n]:
            d.ellipse([*P(x - r, y - r), *P(x + r, y + r)], outline=0, width=int(S * 1.15))
            if r * sx > S * 2.6: d.ellipse([*P(x - r * .3, y - r * .3), *P(x + r * .3, y + r * .3)], fill=0)
        if n == 1: d.ellipse([*P(10, 15), *P(20, 25)], outline=0, width=int(S * 1.1))
    elif k < 27:
        n = k - 17
        if n == 1:
            d.line([P(8, 26), P(9, 18), P(13, 14), P(20, 13), P(25, 9), P(23, 15), P(22, 22), P(17, 27), P(8, 26)], fill=0, width=int(2.6 * sx), joint='curve')
            d.ellipse([*P(17.5, 14.5), *P(20, 17)], fill=0)
            d.line([P(12, 27), P(10, 35)], fill=0, width=int(2.4 * sx)); d.line([P(16, 27), P(16, 35)], fill=0, width=int(2.4 * sx))
        else:
            hh = 9.5 if n in (7, 9) else 13
            ww = 4.2 if n != 8 else 3.6
            for x, y in SOU[n]:
                bw = max(2.2 * S, ww * sx * .7)
                d.rectangle([x * sx - bw / 2, (y - hh / 2) * sy, x * sx + bw / 2, (y + hh / 2) * sy], fill=0)
                d.rectangle([x * sx - bw / 2, y * sy - S * .5, x * sx + bw / 2, y * sy + S * .5], fill=255)
    elif k < 33:
        text(HON[k - 27], 20, 24)
    elif k == 33:   # white dragon
        d.rectangle([*P(6.5, 7.5), *P(23.5, 32.5)], outline=0, width=int(2.6 * sx))
    elif k < 42:   # flowers 1-4 and seasons 1-4
        n = (k - 34) % 4 + 1
        if k < 38:
            for a in range(5):
                import math
                cx, cy = 15 + 5 * math.cos(a * 1.2566), 14 + 5 * math.sin(a * 1.2566)
                d.ellipse([*P(cx - 3.6, cy - 3.6), *P(cx + 3.6, cy + 3.6)], outline=0, width=int(1.8 * sx))
        else:
            d.ellipse([*P(9, 8), *P(21, 20)], outline=0, width=int(2 * sx))
            for a in range(8):
                import math
                d.line([P(15 + 7.5 * math.cos(a * .785), 14 + 7.5 * math.sin(a * .785)), P(15 + 10 * math.cos(a * .785), 14 + 10 * math.sin(a * .785))], fill=0, width=int(1.8 * sx))
        f = ImageFont.truetype('/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf', int(11 * sy))
        bb = d.textbbox((0, 0), str(n), font=f)
        d.text((w * S / 2 - (bb[0] + bb[2]) / 2, 31 * sy - (bb[1] + bb[3]) / 2), str(n), font=f, fill=0)
    small = im.resize((w, h), Image.LANCZOS)
    return small.point(lambda v: 0 if v < 150 else 255)

SIZES = [('L', 27, 36), ('M', 20, 27)]
def inner(k, w, h):   # the face inside the frame: frame 2 px (L) / 1 px (M) is drawn by the app
    return face(k, w, h)
if __name__ == '__main__':
    out = ['// tiles.h: tile faces from gen_tiles.py (1 bit, rows of bytes, MSB left). Noto Sans CJK: SIL OFL 1.1.']
    sheet = Image.new('L', (42 * 30, 90), 255)
    for name, w, h in SIZES:
        fw, fh = w - 4, h - 4    # the face area inside the tile's frame
        bpr = (fw + 7) // 8
        out.append(f'#define T{name}W {w}\n#define T{name}H {h}\n#define F{name}W {fw}\n#define F{name}H {fh}\n#define F{name}B {bpr}')
        out.append(f'static const unsigned char face{name}[42][{fh * bpr}] = {{')
        for k in range(42):
            im = face(k, fw, fh)
            sheet.paste(im, (k * 30, 0 if name == 'L' else 45))
            px = im.load(); b = []
            for y in range(fh):
                for xb in range(bpr):
                    v = 0
                    for i in range(8):
                        x = xb * 8 + i
                        if x < fw and px[x, y] == 0: v |= 0x80 >> i
                    b.append(v)
            out.append('  {' + ','.join(map(str, b)) + '},')
        out.append('};')
    open('tiles.h', 'w').write('\n'.join(out) + '\n')
    sheet.resize((sheet.width * 2, sheet.height * 2), Image.NEAREST).save('/tmp/tiles.png')
