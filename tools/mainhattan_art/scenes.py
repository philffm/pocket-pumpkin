from lib import *

def windows(c, x0, y0, x1, y1, sx=3, sy=3, v=1):
    for y in range(y0, y1, sy):
        for x in range(x0, x1, sx): c.px(x, y, v)

def tower(c, x0, y0, x1, base, fill='white', win=(3, 3)):
    S = rct(x0, y0, x1, base); draw(c, S, fill)
    windows(c, x0+2, y0+3, x1-1, base-1, *win)

def skyline(w=134, h=70):
    c = C(w, h); base = h-9
    # Roemer: stepped gable
    g = poly([(3, base), (3, base-14), (6, base-14), (6, base-18), (9, base-18), (9, base-23), (13, base-23), (13, base-18), (16, base-18), (16, base-14), (19, base-14), (19, base)])
    draw(c, g, 'white'); windows(c, 5, base-12, 18, base-1, 4, 4); c.line(11, base-23, 11, base-27); c.px(10, base-27); c.px(12, base-27)
    # Dom: tower with a dome
    tower(c, 24, base-26, 33, base, 'white', (3, 4))
    draw(c, ell(28, base-27, 6, 5), 'dark'); c.line(28, base-33, 28, base-38); c.line(26, base-36, 30, base-36)
    # Commerzbank Tower: triangle-ish with antenna
    cb = poly([(40, base), (43, base-48), (53, base-48), (56, base)]); draw(c, cb, 'white'); windows(c, 44, base-45, 53, base-1, 3, 3); c.line(48, base-48, 48, base-54)
    # Messeturm: pyramid roof
    draw(c, rct(62, base-34, 77, base), 'white'); windows(c, 64, base-31, 77, base-1, 3, 3)
    draw(c, poly([(62, base-34), (69, base-46), (77, base-34)]), 'check')
    c.line(69, base-46, 69, base-50)
    # Main Tower: slim with flat top and a pole
    tower(c, 83, base-44, 93, base, 'white', (2, 3)); draw(c, rct(85, base-48, 91, base-44), 'dark'); c.line(88, base-48, 88, base-54)
    # Eurotower / Opernturm
    tower(c, 99, base-34, 109, base, 'dark'); draw(c, rct(99, base-36, 109, base-34), 'black')
    tower(c, 114, base-26, 126, base, 'white', (3, 3))
    # sun
    draw(c, ell(110, 10, 5, 5), 'light')
    # river with wave lines and the Eiserner Steg (arch bridge)
    for y in range(base+1, h):
        for x in range(w):
            if (x + y*3) % 8 in (0, 1) and (y - base) % 2 == 1: c.px(x, y)
    c.line(0, base, w-1, base)
    for x in range(0, w): 
        yy = base + 1 + int(round(2*math.sin((x-30)/40*math.pi*1))) if 30 <= x <= 70 else None
    return c

def ticket():
    c = C(24, 24); S = rct(2, 6, 21, 17); draw(c, S, 'white')
    for ex in (2, 21):
        for (x, y) in ell(ex, 11, 3, 3): c.px(x, y, 0)
        for (x, y) in ring(ell(ex, 11, 3, 3)): c.px(x, y, 1) if 2 <= x <= 21 else None
    for y in range(7, 17, 2): c.px(15, y)
    for x0, y0, x1 in ((5, 9, 12), (5, 12, 10), (5, 15, 12)): c.line(x0, y0, x1, y0)
    draw(c, ell(18, 11, 2, 2), 'black') if False else None
    c.px(18, 10); c.px(18, 12); c.px(17, 11); c.px(19, 11); c.px(18, 11)
    return c
def bitcoin():
    c = C(24, 24); draw(c, ell(12, 12, 10, 10), 'white'); draw(c, ell(12, 12, 8, 8), 'white')
    text(c, 'B', 9, 8, 1)
    c.line(11, 6, 11, 8); c.line(13, 6, 13, 8); c.line(11, 16, 11, 18); c.line(13, 16, 13, 18)
    return c
def trikot():
    c = C(24, 24); S = poly([(8, 3), (16, 3), (18, 5), (23, 10), (20, 13), (18, 11), (18, 22), (6, 22), (6, 11), (4, 13), (1, 10), (6, 5)])
    draw(c, S, 'white')
    for x in (9, 12, 15):
        for y in range(7, 22): c.px(x, y)
    draw(c, ell(12, 3, 3, 2), 'white'); c.line(10, 3, 14, 3)
    return c
def bembel():
    c = C(24, 24)
    body = poly([(8, 7), (16, 7), (19, 12), (19, 19), (17, 22), (7, 22), (5, 19), (5, 12)]); draw(c, body, 'white')
    draw(c, rct(9, 3, 15, 7), 'white'); draw(c, rct(8, 2, 16, 3), 'black')
    for (x, y) in body:
        if 11 <= y <= 17 and (x + y) % 2 == 0 and 6 <= x <= 18: c.px(x, y)
    draw(c, ell(20, 12, 3, 4) - ell(20, 12, 1, 2), 'black', out=False)
    c.px(12, 14, 0); c.px(11, 13, 0); c.px(13, 13, 0); c.px(12, 12, 0)
    return c
def bethmann():
    c = C(24, 24)
    for (cx, cy) in ((8, 15), (16, 15), (12, 8)):
        draw(c, ell(cx, cy, 5, 5), 'white')
        for (ax, ay) in ((cx-2, cy-1), (cx+2, cy-1), (cx, cy+2)): c.line(ax, ay, ax+1, ay+1)
    return c
def griesoss():
    c = C(24, 24)
    bowl = poly([(3, 13), (21, 13), (19, 21), (5, 21)]); draw(c, bowl, 'white'); c.line(4, 15, 20, 15)
    fillS(c, rct(5, 16, 19, 20), 'light')
    for i, a in enumerate(range(-3, 4)):   # seven herbs
        x1 = 12 + a*3; y1 = 4 + abs(a)*1
        c.line(12, 13, x1, y1); draw(c, ell(x1, y1, 1, 2), 'black', out=False)
    return c
def wurst():
    c = C(24, 24)
    for off in (0, 6):
        S = {(x, y) for x in range(3, 21) for y in range(4+off, 10+off) if True}
        for k in range(0): pass
        draw(c, rct(2, 5+off, 21, 10+off) | ell(2, 7.5+off, 2, 2.5) | ell(21, 7.5+off, 2, 2.5), 'white')
        for x in range(5, 20, 3): c.px(x, 6+off); c.px(x+1, 7+off)
    c.line(3, 20, 5, 18); c.line(5, 18, 7, 20); c.line(7, 20, 9, 18); c.line(9, 18, 11, 20); c.line(11, 20, 13, 18); c.line(13, 18, 15, 20); c.line(15, 20, 17, 18); c.line(17, 20, 19, 18)
    return c
def handkaes():
    c = C(24, 24)
    draw(c, ell(12, 14, 10, 5), 'white'); draw(c, rct(2, 10, 21, 14) | ell(12, 10, 10, 4), 'white')
    draw(c, ell(12, 10, 10, 4), 'white'); 
    for (rx, ry) in ((8, 3), (5, 2), (2, 1)): draw(c, ell(12, 10, rx, ry) - ell(12, 10, rx-1, ry-1), 'black', out=False) if False else None
    for r in (6, 4, 2): fillS(c, ring(ell(12, 10, r*1.4, r*0.7)), 'black')
    for x in range(4, 21, 3): c.px(x, 15); c.px(x+1, 17)
    return c
def ebbelwoi():
    c = C(24, 24)
    g = poly([(7, 3), (17, 3), (16, 21), (8, 21)]); draw(c, g, 'white')
    for y in range(8, 20, 3):
        for x in range(9, 16, 3): c.px(x, y); c.px(x+1, y+1)
    fillS(c, rct(8, 4, 16, 6), 'black')
    draw(c, ell(20, 16, 4, 4), 'dark'); c.line(20, 11, 22, 9); c.line(21, 10, 24, 10)
    return c
GOODS = [('Bitcoin', bitcoin, '15.000 to 29.000'), ('Messe-Ticket', ticket, '5.000 to 13.000'), ('Eintracht-Trikot', trikot, '1.000 to 4.400'),
         ('Bembel', bembel, '480 to 1.280'), ('Bethmännchen', bethmann, '220 to 700'), ('Grie Soß', griesoss, '90 to 250'),
         ('Frankfurter Würstchen', wurst, '40 to 120'), ('Handkäs', handkaes, '10 to 60'), ('Ebbelwoi', ebbelwoi, '1 to 6')]

def hbf():
    c = C(32, 32)
    draw(c, rct(2, 14, 29, 29), 'white')
    arch = ell(16, 14, 14, 11); draw(c, arch, 'white'); draw(c, rct(2, 14, 29, 29), 'white')
    c.line(2, 14, 29, 14); c.line(2, 14, 2, 29); c.line(29, 14, 29, 29)
    draw(c, ell(16, 9, 4, 4), 'white'); c.line(16, 9, 16, 6); c.line(16, 9, 18, 10)
    for x in (6, 12, 19, 25): c.line(x, 18, x, 29)
    draw(c, rct(11, 21, 20, 29), 'black'); c.line(1, 30, 30, 30); c.line(0, 31, 31, 31)
    for x in range(4, 29, 6): c.px(x, 16); c.px(x+1, 16)
    return c
def sachsen():
    c = C(32, 32)
    draw(c, rct(4, 14, 27, 30), 'white')
    draw(c, poly([(2, 14), (16, 3), (30, 14)]), 'dark')
    for x in range(4, 28, 8): c.line(x, 14, x, 30)
    c.line(4, 22, 27, 22); c.line(4, 14, 12, 22); c.line(27, 14, 19, 22); c.line(4, 30, 12, 22); c.line(27, 30, 19, 22)
    draw(c, rct(13, 24, 18, 30), 'black'); draw(c, rct(6, 16, 10, 20), 'white'); draw(c, rct(21, 16, 25, 20), 'white')
    draw(c, ell(16, 10, 2, 2), 'white'); c.line(16, 8, 17, 6)   # the apple sign
    return c
def bornheim():
    c = C(32, 32)
    draw(c, rct(11, 10, 21, 30), 'white'); draw(c, poly([(10, 10), (16, 0), (22, 10)]), 'dark')
    draw(c, ell(16, 16, 4, 4), 'white'); c.line(16, 16, 16, 13); c.line(16, 16, 18, 17)
    windows(c, 13, 22, 20, 29, 3, 3); draw(c, rct(14, 26, 18, 30), 'black')
    c.line(2, 30, 29, 30); c.line(0, 31, 31, 31)
    draw(c, rct(2, 22, 8, 30), 'white'); draw(c, rct(24, 20, 30, 30), 'white')
    windows(c, 4, 24, 8, 29, 2, 3); windows(c, 26, 22, 30, 29, 2, 3)
    return c
def westend():
    c = C(32, 32)
    draw(c, rct(3, 14, 22, 30), 'white'); draw(c, poly([(1, 14), (12, 5), (24, 14)]), 'white')
    for x in range(5, 21, 4): c.line(x, 17, x, 30)
    draw(c, rct(10, 22, 15, 30), 'black')
    # palm tree (Palmengarten)
    c.line(27, 30, 27, 15)
    for dx, dy in ((-5, -2), (-3, -5), (0, -6), (3, -5), (5, -2)):
        c.line(27, 14, 27+dx, 14+dy); c.line(27+dx, 14+dy, 27+dx+(1 if dx >= 0 else -1), 15+dy)
    c.line(0, 30, 31, 30); c.line(0, 31, 31, 31)
    return c
def hoechst():
    c = C(32, 32)
    draw(c, rct(9, 12, 22, 30), 'white'); draw(c, poly([(7, 12), (16, 1), (24, 12)]), 'dark')
    for x in range(9, 23, 4): draw(c, rct(x, 9, x+2, 12), 'white')
    windows(c, 12, 16, 21, 28, 4, 4); draw(c, rct(14, 25, 18, 30), 'black')
    draw(c, rct(0, 20, 8, 30), 'white'); draw(c, rct(23, 20, 31, 30), 'white')
    for x in range(0, 8, 3): c.px(x, 19)
    for x in range(23, 32, 3): c.px(x, 19)
    c.line(0, 31, 31, 31)
    return c
def flughafen():
    c = C(32, 32)
    # a plane in flight over the runway
    body = ell(15, 13, 13, 3); draw(c, body, 'white')
    draw(c, poly([(14, 12), (20, 12), (12, 3), (9, 3)]), 'white'); draw(c, poly([(14, 15), (20, 15), (12, 24), (9, 24)]), 'white')
    draw(c, poly([(3, 12), (6, 12), (3, 6), (1, 6)]), 'white')
    for x in range(22, 28, 2): c.px(x, 12)
    c.line(0, 28, 31, 28)
    for x in range(1, 31, 6): c.line(x, 30, x+2, 30)
    return c
DIST = [('Bahnhofsviertel', hbf), ('Sachsenhausen', sachsen), ('Bornheim', bornheim), ('Westend', westend), ('Höchst', hoechst), ('Flughafen', flughafen)]
if __name__ == '__main__':
    skyline().png('sky.png', 6)
    g = C(24*9+8*3, 24)
    for i, (n, f, p) in enumerate(GOODS): g.paste(f(), i*27, 0)
    g.png('goods.png', 6)
    d = C(32*6+5*3, 32)
    for i, (n, f) in enumerate(DIST): d.paste(f(), i*35, 0)
    d.png('dist.png', 6)
