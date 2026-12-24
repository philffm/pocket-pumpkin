# Builds the dock (icon row and the five buttons under it) from the pictures in icons/: dock_img.h (320x76, what
# dia.c draws) and dock_hi.h (the Kindle's own pixels, which libkindle shows where the dock is unchanged).
# Two widths: compact (853 px, centred; the default) and full (1072 px, the file PALM/dockfull). The 320 columns of
# the strip are stretched to that width, so each small picture is its big one scaled down in both directions on
# its own. Needs PIL only.  Run: python3 gen.py
import os
from PIL import Image, ImageDraw
HERE = os.path.dirname(os.path.abspath(__file__))
ICONS = os.environ.get('ICONS', HERE + '/icons')
OUT = os.environ.get('OUT', HERE)
W, H, ROW = 320, 76, 30                      # strip units: width, dock height, icon row height
HW, HH, HROW = 1072, 203, 85                 # the same in panel pixels, full width
HWC = 854                                    # compact
# Another panel: PANEL=pw (the Paperwhite 2024: 1264 px wide, one strip row is 2 panel rows) makes dock_hi2.h for it and leaves
# dock_img.h and dock_hi.h alone. The pictures in icons/ are made for the first panel: they are scaled by KS.
PANEL = os.environ.get('PANEL', '')
KS, PRE = 1.0, 'dock_hi'
if PANEL == 'pw':
    HW, HH, HROW, HWC = 1264, 152, 60, 640
    KS, PRE = HH / 203.0, 'dock_hi2'
CELLS = ['home', 'menu', 'find', 'sun', 'combo']   # the last: the input used last (keys or pad) with the chevron, one key
CENTERS = [32, 96, 160, 224, 288]            # round buttons, strip units
R = 18.8                                     # their radius, strip units vertically
BG = 0xEE                                    # the dock's gray (level 14 of 15), the same as around the icons

def icon(name): return Image.open(f'{ICONS}/{name}.png').convert('L')

def paste(im, name, cx, cy, k=1.0):
    ic = icon(name)
    k *= KS
    if k != 1.0: ic = ic.resize((round(ic.width * k), round(ic.height * k)), Image.LANCZOS)
    im.paste(ic, (round(cx) - ic.width // 2, round(cy) - ic.height // 2))

# The "active" look (pressed, or the app is open): the round button filled to its outer edge, an icon cell a black
# box, the picture in white. Drawn here, smooth, so that the Kindle never has to scale up an inverted small picture.
def ccx(k, full):   # the middle of an icon cell, strip units. Compact: five equal cells. Full width: split, Home, Menu and Find at the left
    if not full: return W / len(CELLS) * (k + .5)   # edge, Settings and the input key at the right edge (40 units each, the same on every panel)
    return 20 + 40 * k if k < 3 else W - 20 - 40 * (len(CELLS) - 1 - k)

def cell_box(k, full=False):   # strip units: x, y, w, h (as dia.c counts them)
    if not full: return (k * W // len(CELLS) + 2, 3, W // len(CELLS) - 4, ROW - 4)
    return (round(ccx(k, True)) - 18, 3, 36, ROW - 4)

def negative(im):   # the gray background to black, the black picture to white
    return im.point(lambda v: 255 - min(255, v * 255 // BG))

# The "active" look (pressed, or the app is open) is an outline, like a pressed key of the keyboard: a ring round the icon cell,
# and a thicker ring on a round button (its plain ring is 5.5 px at KS 1). The picture inside stays as it is.
RING_CELL = 6.0      # the cell's ring, px at KS 1
RING_BTN = 11.0      # a round button's ring: from its outer edge inwards (plain: 5.5)
OUT_R = 51.0         # a round button's outer radius, px at KS 1

def activate(im, hw):
    K = 4
    mask = Image.new('L', (hw * K, HH * K), 0)
    d = ImageDraw.Draw(mask)
    for k in range(len(CELLS)):
        x, y, w, h = cell_box(k, hw == HW)
        x0, y0, x1, y1 = x * hw / W, y * HH / H, (x + w) * hw / W, (y + h) * HH / H
        d.rounded_rectangle([x0 * K, y0 * K, x1 * K - 1, y1 * K - 1], radius=10 * KS * K, outline=255, width=round(RING_CELL * KS * K))
    for x, n in zip(CENTERS, ['date', 'contacts', None, 'todo', 'memo']):
        if not n: continue
        cx = round(x * hw / W) - 53 + 52.5
        cy = round(HROW + (HH - HROW) / 2) - 53 + 52.5
        r = OUT_R * KS
        d.ellipse([(cx - r) * K, (cy - r) * K, (cx + r) * K, (cy + r) * K], fill=255)
        r2 = r - RING_BTN * KS
        d.ellipse([(cx - r2) * K, (cy - r2) * K, (cx + r2) * K, (cy + r2) * K], fill=0)
    m = mask.resize((hw, HH), Image.BOX)
    # the plain picture inside a button is left alone: the ring only covers the outer part, so paste black where the ring is
    im.paste(0, (0, 0), m)
    return im

def regions(full=False):   # x, y, w, h and a pixel that is light when plain and black when active: six cells, four buttons
    r = []
    for k in range(len(CELLS)):
        x, y, w, h = cell_box(k, full)
        r.append((x, y, w, h, x + w // 2, y + 1))   # on the top of the ring
    cy = round(HROW + (HH - HROW) / 2) - 53 + 52.5
    probe = int((cy - (OUT_R - RING_BTN * 0.75) * KS) / (HH / H))   # between the plain ring and the thick one, at the top
    for x in (CENTERS[0], CENTERS[1], CENTERS[3], CENTERS[4]):
        r.append((x - 22, ROW, 44, H - ROW, x, probe))
    return r

PK0, PK1 = 128, 192   # the page keys' columns, strip units (PK_X0, PK_X1 in dia.c); one above the other, up and down

def page_keys(im, hw):
    """Page up above Page down, each a white key with a black rim, in the gap of the split icon row and down into the button row."""
    K = 4; sx, sy = hw / W, HH / H
    big = im.resize((hw * K, HH * K), Image.LANCZOS)
    d = ImageDraw.Draw(big)
    x0, x1 = (PK0 + 4) * sx, (PK1 - 4) * sx
    for j in range(2):
        y0 = (6 + j * (H / 2 - 1)) * sy; y1 = y0 + (H / 2 - 7) * sy
        d.rounded_rectangle([x0 * K, y0 * K, x1 * K, y1 * K], radius=(y1 - y0) / 2 * K, fill=255, outline=0, width=round(5.0 * KS * K))   # a stadium, the rim as heavy as a round button's
        cx, cy, w, h = (x0 + x1) / 2 * K, (y0 + y1) / 2 * K, 17 * KS * K, 11 * KS * K
        d.polygon([(cx, cy - h), (cx - w, cy + h), (cx + w, cy + h)] if j == 0 else [(cx, cy + h), (cx - w, cy - h), (cx + w, cy - h)], fill=0)
    im.paste(big.resize((hw, HH), Image.BOX))

def strip(shown, hw, pad=False):
    im = Image.new('L', (hw, HH), BG)
    ImageDraw.Draw(im).rectangle([0, 0, hw, round(4 * KS) - 1], fill=0)
    for i, n in enumerate(CELLS):
        cx, cy = ccx(i, hw == HW) * hw / W, HROW / 2 + 2
        if n == 'combo':   # the input symbol and the chevron side by side
            paste(im, 'pad' if pad else 'kbd', cx - hw / W * 11, cy, 1.2)
            paste(im, 'chev-down' if shown else 'chev-up', cx + hw / W * 14, cy, 1.0)
        else:
            paste(im, n, cx, cy, 1.2)
    for x, n in zip(CENTERS, ['date', 'contacts', 'updown', 'todo', 'memo']):
        if n == 'updown' and hw == HW: continue   # the full width: two tall keys in the gap of the split row, below
        paste(im, n, x * hw / W, HROW + (HH - HROW) / 2)
    if hw == HW: page_keys(im, hw)
    return im

def pack(im):
    q = [(v * 15 + 127) // 255 for v in im.getdata()]
    return [q[i] << 4 | q[i + 1] for i in range(0, len(q), 2)]

def array(name, data, n, per, sep):
    return [f'static const unsigned char {name}[{n}] = {{'] + [sep.join(map(str, data[i:i + per])) + ',' for i in range(0, len(data), per)] + ['};']

small = ['// generated by dockgen/gen.py: the dock strip, 16 gray levels (0 = black); _on: active, _c: compact width',
         f'#define DOCK_W {W}', f'#define DOCK_H {H}', f'#define DOCK_ROW {ROW}', f'#define DOCK_CELLS {len(CELLS)}',
         'static const float dock_cx[5] = {' + ', '.join(map(str, CENTERS)) + '};',
         f'#define DOCK_R {R}', f'#define DOCK_RX {R * (HH / H) / (HW / W):.1f}   // the same circle, in stretched columns',
         '#define DOCK_BG ((0xE6 * 15 + 127) / 255 * 255 / 15)',
         f'#define DOCK_REGIONS {len(regions())}',
         'static const short dock_region[DOCK_REGIONS][6] = {' + ', '.join('{%d, %d, %d, %d, %d, %d}' % r for r in regions()) + '};',
         '// the same for the full width, where the icon row is split (ccx in gen.py)',
         'static const short dock_region_f[DOCK_REGIONS][6] = {' + ', '.join('{%d, %d, %d, %d, %d, %d}' % r for r in regions(True)) + '};']
U = PRE.upper()
hi = ['// generated by dockgen/gen.py: the dock strip at the Kindle\'s pixel size, 16 gray levels (0 = black, 15 = white)',
      f'#define {U}_W {HW}', f'#define {U}_CW {HWC}', f'#define {U}_H {HH}']
tab, tabhi = [], []
for suffix, hw in (('', HW), ('_c', HWC)):
    for k, shown in (('shown', True), ('hidden', False)):
        for on in ('', 'on_'):
            for pt, pad in (('', False), ('_p', True)):
                im = strip(shown, hw, pad)
                if on: im = activate(im, hw)
                small += array(f'dock_{on}{k}{pt}{suffix}', pack(im.resize((W, H), Image.LANCZOS)), W * H // 2, 32, ', ')
                hi += array(f'{PRE}_{on}{k}{pt}{suffix}', pack(im), hw * HH // 2, 48, ',')
# [full][shown][on][pad]
def table(name, pre):
    full = []
    for suffix in ('', '_c'):
        sh = []
        for k in ('shown', 'hidden'):
            on = ['{' + ', '.join(f'{pre}{o}{k}{pt}{suffix}' for pt in ('', '_p')) + '}' for o in ('', 'on_')]
            sh.append('{' + ', '.join(on) + '}')
        full.append('{' + ', '.join(sh) + '}')
    return f'static const unsigned char *const {name}[2][2][2][2] = {{' + ', '.join(full) + '};'
small.append(table('dock_tab', 'dock_'))
hi.append(table(f'{PRE}_tab', f'{PRE}_'))
if not PANEL: open(f'{OUT}/dock_img.h', 'w').write('\n'.join(small) + '\n')
open(f'{OUT}/{PRE}.h' if PANEL else f'{OUT}/dock_hi.h', 'w').write('\n'.join(hi) + '\n')
if os.environ.get('PREVIEW'): strip(True, HWC, True).save(os.environ['PREVIEW'])
if os.environ.get('PREVIEWF'): activate(strip(True, HW, True), HW).save(os.environ['PREVIEWF'])   # the full width, Home active
