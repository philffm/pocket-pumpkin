# mkicon.py OUTDIR KIND: Palm launcher icons in the style of the other Kindle apps (black on transparent green)
import sys
from PIL import Image, ImageDraw
out, kind = sys.argv[1], sys.argv[2]
def draw(d, s):   # s = scale: 1 for 25x22, 2 for 50x44 (drawn at 4x and reduced)
    k = 4 * s; L = lambda *p: [v * k for v in p]; w = max(1, int(1.6 * k))
    if kind == 'tailnet':   # a computer and a handheld, joined
        d.rounded_rectangle(L(2, 3, 14, 12), radius=1 * k, outline=0, width=w)
        d.line(L(1, 15, 15, 15), fill=0, width=w)
        d.rounded_rectangle(L(17, 8, 23, 20), radius=1 * k, outline=0, width=w)
        d.line(L(8, 15, 8, 19, 17, 19), fill=0, width=w, joint='curve')
    elif kind == 'notepad':
        d.rounded_rectangle(L(5, 2, 20, 20), radius=2 * k, outline=0, width=w)
        d.line(L(8, 8, 10, 6, 12, 9, 14, 6, 16, 8), fill=0, width=w, joint='curve')
        d.line(L(8, 13, 17, 13), fill=0, width=w); d.line(L(8, 16, 14, 16), fill=0, width=w)
    elif kind == 'mesh':   # three radios, each hearing the others
        d.line(L(5, 16, 12.5, 5, 20, 16, 5, 16), fill=0, width=w, joint='curve')
        for x, y in ((5, 16), (12.5, 5), (20, 16)): d.ellipse(L(x - 3, y - 3, x + 3, y + 3), fill=0)
    elif kind == 'calc':
        d.rounded_rectangle(L(6, 1, 19, 21), radius=2 * k, outline=0, width=w)
        d.rectangle(L(8.5, 3.5, 16.5, 7.5), outline=0, width=w)
        for y in (11, 14.5, 18):
            for x in (9.5, 12.5, 15.5): d.rectangle(L(x - 0.8, y - 0.8, x + 0.8, y + 0.8), fill=0)
    elif kind == 'expense':
        d.rounded_rectangle(L(3, 5, 22, 18), radius=2 * k, outline=0, width=w)
        d.line(L(3, 9, 22, 9), fill=0, width=w)
        d.text((12 * k - 2 * k, 10 * k), '€', fill=0)
        d.ellipse(L(10, 10.5, 15, 15.5), outline=0, width=w)
    elif kind == 'today':   # a sun over a calendar page
        d.rounded_rectangle(L(4, 7, 21, 20), radius=2 * k, outline=0, width=w)
        d.line(L(4, 11, 21, 11), fill=0, width=w)
        d.ellipse(L(10.5, 13, 14.5, 17), outline=0, width=w)
        for x in (8, 17): d.line(L(x, 5, x, 8), fill=0, width=w)
    elif kind == 'homectl':   # a house with a light bulb inside
        d.line(L(3, 11, 12.5, 3, 22, 11), fill=0, width=w, joint='curve')
        d.line(L(5.5, 9.5, 5.5, 20, 19.5, 20, 19.5, 9.5), fill=0, width=w)
        d.ellipse(L(10, 9, 15, 14), outline=0, width=w)
        d.line(L(11, 15.5, 14, 15.5), fill=0, width=w)
    elif kind == 'news':   # the RSS sign: a dot and two arcs
        d.ellipse(L(5, 16, 8, 19), fill=0)
        d.arc(L(-3, 4, 15, 22), 270, 360, fill=0, width=w)
        d.arc(L(-9, -2, 21, 28), 270, 360, fill=0, width=w)
    elif kind == 'highlights':   # an open book with one line marked
        d.line(L(12.5, 6, 12.5, 19), fill=0, width=w)
        d.line(L(12.5, 6, 8, 4, 3, 5, 3, 18, 8, 17, 12.5, 19, 17, 17, 22, 18, 22, 5, 17, 4, 12.5, 6), fill=0, width=w, joint='curve')
        d.rectangle(L(5, 8.5, 10.5, 11), fill=0)
        for y in (13.5,): d.line(L(5, y, 10, y), fill=0, width=w)
        for y in (9, 12, 15): d.line(L(15, y, 20, y), fill=0, width=w)
    elif kind == 'music':   # two eighth notes
        d.ellipse(L(4, 15, 9, 19), fill=0); d.ellipse(L(15, 13, 20, 17), fill=0)
        d.line(L(8.5, 17, 8.5, 5), fill=0, width=w); d.line(L(19.5, 15, 19.5, 3), fill=0, width=w)
        d.line(L(8.5, 5, 19.5, 3), fill=0, width=int(w * 1.6))
    elif kind == 'freecell':   # two cards, the front one with a spade
        d.rounded_rectangle(L(3, 4, 14, 19), radius=1.5 * k, outline=0, width=w)
        d.rounded_rectangle(L(10, 2, 22, 18), radius=1.5 * k, outline=0, width=w, fill=255)
        d.polygon(L(16, 6, 19.5, 11, 16, 13, 12.5, 11), fill=0)
        d.line(L(16, 12, 16, 15), fill=0, width=w)
    elif kind == 'nonogram':   # a grid with some squares filled
        for i in range(4):
            d.line(L(4 + i * 5.5, 3, 4 + i * 5.5, 19.5), fill=0, width=max(1, w // 2))
            d.line(L(4, 3 + i * 5.5, 20.5, 3 + i * 5.5), fill=0, width=max(1, w // 2))
        for (cx, cy) in ((0, 0), (1, 0), (1, 1), (2, 1), (0, 2), (2, 2)):
            d.rectangle(L(4 + cx * 5.5, 3 + cy * 5.5, 9.5 + cx * 5.5, 8.5 + cy * 5.5), fill=0)
    elif kind == 'sudoku':   # a 3x3 block grid with a few digits as dots
        for i in range(4):
            d.line(L(4 + i * 5.5, 3, 4 + i * 5.5, 19.5), fill=0, width=w)
            d.line(L(4, 3 + i * 5.5, 20.5, 3 + i * 5.5), fill=0, width=w)
        for (cx, cy) in ((0, 0), (2, 1), (1, 2)):
            d.ellipse(L(5.8 + cx * 5.5, 4.8 + cy * 5.5, 8.2 + cx * 5.5, 7.2 + cy * 5.5), fill=0)
    elif kind == 'crates':   # a crate with a cross, and the player behind it
        d.rectangle(L(8, 5, 21, 18), outline=0, width=w)
        d.line(L(8, 5, 21, 18), fill=0, width=w); d.line(L(21, 5, 8, 18), fill=0, width=w)
        d.ellipse(L(2, 9, 7, 14), fill=0)
    elif kind == 'body':   # a standing person
        d.ellipse(L(10, 1, 15, 6), outline=0, width=w)
        d.line(L(6, 10, 12.5, 8.5, 19, 10), fill=0, width=w, joint='curve')
        d.line(L(12.5, 8.5, 12.5, 14), fill=0, width=int(w * 1.6))
        d.line(L(8.5, 21, 12.5, 14, 16.5, 21), fill=0, width=w, joint='curve')
    elif kind == 'phone':   # a handset
        d.line(L(6, 4, 9, 4, 11, 8.5, 9, 10, 10.5, 13, 14, 16.5, 16, 15, 20.5, 17, 20.5, 20, 17, 20.5, 11, 18, 6, 12, 4.5, 7, 6, 4), fill=0, width=w, joint='curve')
    elif kind == 'mahjong':   # two tiles, the front one with a dot circle
        d.rounded_rectangle(L(3, 3, 13, 17), radius=2 * k, outline=0, width=w)
        d.rounded_rectangle(L(10, 6, 21, 21), radius=2 * k, fill=255, outline=0, width=w)
        d.ellipse(L(12.5, 10, 18.5, 16), outline=0, width=w)
        d.ellipse(L(14.7, 12.2, 16.3, 13.8), fill=0)
    elif kind == 'mastodon':   # a speech bubble with an M
        d.rounded_rectangle(L(3, 3, 22, 17), radius=4 * k, outline=0, width=w)
        d.line(L(7, 17, 6, 21, 11, 17), fill=0, width=w)
        d.line(L(8, 14, 8, 7, 12.5, 11, 17, 7, 17, 14), fill=0, width=w, joint='curve')
    elif kind == 'system':   # a gear: a ring with eight teeth
        import math
        for i in range(8):
            a = i * math.pi / 4
            d.line(L(12.5 + 6 * math.cos(a), 10.5 + 6 * math.sin(a), 12.5 + 9 * math.cos(a), 10.5 + 9 * math.sin(a)), fill=0, width=int(w * 1.7))
        d.ellipse(L(6, 4, 19, 17), outline=0, width=w)
        d.ellipse(L(10, 8, 15, 13), outline=0, width=w)
    elif kind == 'shelf':   # a shelf with three boxes standing on it
        d.line(L(3, 19, 22, 19), fill=0, width=w)
        d.rectangle(L(5, 10, 9, 18), outline=0, width=w)
        d.rectangle(L(11, 6, 15, 18), outline=0, width=w)
        d.rectangle(L(17, 12, 20, 18), outline=0, width=w)
    elif kind == 'emergency':   # a cross in a rounded square
        d.rounded_rectangle(L(4, 2, 21, 20), radius=3 * k, outline=0, width=w)
        d.rectangle(L(10.8, 5.5, 14.2, 16.5), fill=0); d.rectangle(L(7, 9.3, 18, 12.7), fill=0)
    elif kind == 'reader':   # a closed book with a bookmark hanging out
        d.rounded_rectangle(L(5, 1, 20, 18), radius=2 * k, outline=0, width=w)
        d.line(L(8.5, 1, 8.5, 18), fill=0, width=w)
        d.polygon(L(12.5, 2, 16.5, 2, 16.5, 11, 14.5, 9, 12.5, 11), fill=0)
        d.line(L(6, 20.5, 20, 20.5), fill=0, width=w)
    elif kind == 'ride':   # a turn arrow to the right
        d.line(L(7, 20, 7, 9, 16, 9), fill=0, width=int(w * 1.8), joint='curve')
        d.polygon(L(15, 3.5, 22, 9, 15, 14.5), fill=0)
    elif kind == 'travel':   # a suitcase
        d.rounded_rectangle(L(3, 7, 22, 20), radius=2 * k, outline=0, width=w)
        d.line(L(9, 7, 9, 3.5, 16, 3.5, 16, 7), fill=0, width=w, joint='curve')
        for x in (8, 17): d.line(L(x, 7, x, 20), fill=0, width=w)
    elif kind == 'wiki':   # an open book
        d.line(L(12.5, 5, 9, 3.5, 3, 3.5, 3, 18, 9, 18, 12.5, 20, 16, 18, 22, 18, 22, 3.5, 16, 3.5, 12.5, 5, 12.5, 20), fill=0, width=w, joint='curve')
        for y in (7.5, 11, 14.5): d.line(L(5.5, y, 10, y), fill=0, width=max(1, w // 2)); d.line(L(15, y, 19.5, y), fill=0, width=max(1, w // 2))
    elif kind == 'departures':   # the front of a tram
        d.rounded_rectangle(L(5, 3, 20, 17), radius=3 * k, outline=0, width=w)
        d.rectangle(L(8, 6, 17, 10.5), outline=0, width=w)
        d.ellipse(L(7.5, 12.5, 10, 15), fill=0); d.ellipse(L(15, 12.5, 17.5, 15), fill=0)
        d.line(L(8, 17, 6, 21), fill=0, width=w); d.line(L(17, 17, 19, 21), fill=0, width=w)
        d.line(L(12.5, 1, 12.5, 3), fill=0, width=w)
    elif kind == 'monitor':   # a screen with a pulse across it
        d.rounded_rectangle(L(3, 2, 22, 17), radius=3 * k, outline=0, width=w)
        d.line(L(5.5, 10, 8.5, 10, 10.5, 5.5, 13.5, 14, 15.5, 10, 19.5, 10), fill=0, width=w, joint='curve')
        d.line(L(9, 20.5, 16, 20.5), fill=0, width=w); d.line(L(12.5, 17, 12.5, 20), fill=0, width=w)
    elif kind == 'clock':
        d.ellipse(L(4, 2, 21, 19), outline=0, width=w)
        d.line(L(12.5, 10.5, 12.5, 5.5), fill=0, width=w); d.line(L(12.5, 10.5, 16, 12.5), fill=0, width=w)
    elif kind == 'graffiti':   # the Graffiti box with a pen stroke: up to the point, down again
        d.rounded_rectangle(L(2.5, 3, 22.5, 20), radius=2 * k, outline=0, width=w)
        d.line(L(12.5, 3, 12.5, 6), fill=0, width=max(1, w // 2))
        d.line(L(6.5, 17, 11, 7.5, 15.5, 17), fill=0, width=int(w * 1.4), joint='curve')
        d.ellipse(L(5, 15.5, 8, 18.5), fill=0)
        d.polygon(L(13.7, 14.2, 18, 18.5, 12.5, 18.2), fill=0)
    elif kind == 'knowledge':   # three notes joined by lines: a small graph
        d.line(L(6, 15, 12.5, 6, 19.5, 14), fill=0, width=w); d.line(L(6, 15, 19.5, 14), fill=0, width=w)
        d.ellipse(L(3.5, 12.5, 8.5, 17.5), fill=0); d.ellipse(L(10, 3.5, 15, 8.5), fill=0); d.ellipse(L(17, 11.5, 22, 16.5), fill=0)
        d.line(L(12.5, 8.5, 12.5, 19.5), fill=0, width=max(1, w // 2)); d.ellipse(L(11, 18, 14, 21), outline=0, width=max(1, w // 2))
    elif kind == 'games':   # two players side by side, a dice (pips) between their heads: play together
        for cx in (7, 18):
            d.ellipse(L(cx - 3, 10, cx + 3, 16), outline=0, width=w)
            d.pieslice(L(cx - 5.5, 17, cx + 5.5, 29), 180, 360, outline=0, fill=None, width=w)
        d.rounded_rectangle(L(8.5, 0.8, 16.5, 8.8), radius=1.2 * k, outline=0, width=w)
        for x, y in ((11.3, 3.6), (13.7, 6.0)): d.ellipse(L(x - 1.0, y - 1.0, x + 1.0, y + 1.0), fill=0)
    elif kind == 'dict':   # a dictionary: a book with its spine and an A on the cover
        d.rounded_rectangle(L(5, 2, 20.5, 20.5), radius=1.5 * k, outline=0, width=w)
        d.line(L(8.5, 2, 8.5, 20.5), fill=0, width=w)
        d.line(L(11, 16, 14.5, 5.5, 18, 16), fill=0, width=w, joint='curve')
        d.line(L(12.2, 12.5, 16.8, 12.5), fill=0, width=w)
for s, name in ((1, 'icon_large.bmp'), (2, 'icon_large_x2.bmp')):
    big = Image.new('L', (25 * 4 * s, 22 * 4 * s), 255)
    draw(ImageDraw.Draw(big), s)
    small = big.resize((25 * s, 22 * s), Image.LANCZOS)
    im = Image.new('P', small.size)
    im.putpalette([0, 0, 0, 0, 255, 0] + [0] * 762)
    im.putdata([0 if v < 140 else 1 for v in small.getdata()])
    im.save(f'{out}/{name}')
