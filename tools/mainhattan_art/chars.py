from lib import *

def hai():   # Herr Haifisch, the Kredithai: a shark in a pinstripe suit
    c = C(48, 56)
    # suit body
    body = poly([(6, 56), (8, 38), (16, 33), (32, 33), (40, 38), (42, 56)])
    draw(c, body, 'vline')
    # shirt and tie
    draw(c, poly([(19, 33), (29, 33), (24, 46)]), 'white')
    draw(c, poly([(22, 36), (26, 36), (27, 40), (24, 52), (21, 40)]), 'black')
    # lapels
    for a, b in (((16, 33), (22, 46)), ((32, 33), (26, 46))): c.line(a[0], a[1], b[0], b[1])
    # head: wide shark head
    head = ell(24, 21, 17, 13)
    draw(c, head, 'white')
    # dorsal fin on top
    fin = poly([(16, 12), (26, 0), (32, 12)])
    draw(c, fin, 'dark'); c.line(26, 0, 22, 5, 1)
    # snout belly line (white lower jaw) and mouth
    for x in range(10, 39):
        yy = 25 + int(round(3*math.sin((x-10)/28*math.pi)))
        c.px(x, yy)
    for x in range(12, 37, 4):   # teeth
        yy = 25 + int(round(3*math.sin((x-10)/28*math.pi)))
        c.line(x, yy, x+2, yy+3); c.line(x+2, yy+3, x+4, yy)
    # eyes: small angry
    for ex in (16, 31):
        c.px(ex, 17); c.px(ex+1, 17); c.px(ex, 18); c.px(ex+1, 18)
    c.line(14, 15, 18, 16); c.line(33, 16, 29, 15)
    # gills
    for g in (0, 2, 4): c.line(8, 19+g, 10, 21+g); c.line(39, 19+g, 37, 21+g)
    # monocle on the right eye
    draw(c, ell(31, 18, 3, 3) - ell(31, 18, 2, 2), 'black', out=False)
    c.line(33, 21, 36, 30)
    # hands with briefcase
    case = rct(33, 46, 46, 54); draw(c, case, 'hline')
    c.line(37, 44, 37, 46); c.line(42, 44, 42, 46); c.line(37, 44, 42, 44)
    c.px(39, 49); c.px(40, 49)
    return c

def banker():   # Nadelstreifen: slick hair, round glasses
    c = C(48, 56)
    body = poly([(6, 56), (8, 39), (16, 34), (32, 34), (40, 39), (42, 56)])
    draw(c, body, 'stripe')
    draw(c, poly([(19, 34), (29, 34), (24, 44)]), 'white')
    draw(c, poly([(22, 35), (26, 35), (25, 38), (27, 50), (24, 53), (21, 50), (23, 38)]), 'black')
    c.line(16, 34, 22, 46); c.line(32, 34, 26, 46)
    # neck, head
    draw(c, rct(21, 27, 27, 35), 'white')
    head = ell(24, 19, 11, 13); draw(c, head, 'white')
    # slick hair, parting
    hair = poly([(13, 18), (14, 9), (20, 5), (28, 5), (34, 9), (35, 18), (31, 12), (22, 10), (17, 13)])
    draw(c, hair, 'black'); c.line(21, 6, 18, 11, 0)
    # round glasses
    for ex in (19, 29): draw(c, ell(ex, 19, 4, 4) - ell(ex, 19, 3, 3), 'black', out=False); c.px(ex, 19); 
    c.line(23, 19, 25, 19)
    c.line(21, 27, 27, 27)   # mouth
    c.px(20, 26); c.px(28, 26)
    # ears
    c.px(12, 20); c.px(12, 21); c.px(36, 20); c.px(36, 21)
    # pocket square and briefcase
    c.line(33, 41, 35, 41); c.line(33, 42, 35, 42)
    draw(c, rct(2, 44, 15, 54), 'check'); c.line(5, 42, 5, 44); c.line(11, 42, 11, 44); c.line(5, 42, 11, 42)
    return c

def wirtin():   # Frau Bembel: the Ebbelwoi landlady
    c = C(48, 56)
    # dress and apron
    dress = poly([(5, 56), (8, 38), (16, 33), (32, 33), (40, 38), (43, 56)])
    draw(c, dress, 'light')
    apron = poly([(14, 38), (34, 38), (37, 56), (11, 56)]); draw(c, apron, 'white')
    for y in range(40, 56, 4):
        for x in range(13, 36, 4):
            if (x, y) in apron and (x+3, y) in apron: c.px(x, y); c.px(x+1, y)
    c.line(20, 33, 18, 38); c.line(28, 33, 30, 38)   # straps
    draw(c, rct(21, 28, 27, 34), 'white')
    # head
    draw(c, ell(24, 19, 11, 12), 'white')
    # hair bun and scarf
    draw(c, ell(24, 4, 6, 4), 'dark')
    hair = poly([(13, 17), (14, 9), (19, 6), (29, 6), (34, 9), (35, 17), (33, 13), (24, 9), (15, 13)]); draw(c, hair, 'dark')
    c.line(13, 12, 35, 12); c.line(13, 13, 35, 13)
    # eyes: happy arcs, cheeks, big smile
    for ex in (19, 29): c.line(ex-2, 19, ex, 17); c.line(ex, 17, ex+2, 19)
    for cx in (16, 32): fillS(c, ell(cx, 23, 2, 1), 'check')
    c.line(19, 24, 21, 27); c.line(21, 27, 27, 27); c.line(27, 27, 29, 24)
    # arm with a Gerippte (ribbed glass)
    draw(c, poly([(38, 40), (44, 30), (47, 33), (42, 44)]), 'white')
    glass = poly([(37, 14), (47, 14), (45, 27), (39, 27)]); draw(c, glass, 'white')
    for y in range(16, 26, 3):
        for x in range(39, 46, 3): c.px(x, y); c.px(x+1, y+1)
    c.line(38, 16, 46, 16); fillS(c, rct(39, 15, 45, 16), 'black')   # froth edge
    return c

def sittich():   # the wild parakeet of Frankfurt (Halsbandsittich), who knows tips
    c = C(48, 56)
    # branch / lamp arm
    c.line(0, 50, 47, 50); c.line(0, 51, 47, 51)
    # tail
    tail = poly([(8, 30), (14, 32), (18, 50), (10, 54), (4, 54)]); draw(c, tail, 'diag')
    body = ell(24, 34, 12, 14); draw(c, body, 'white')
    # wing
    wing = poly([(14, 28), (28, 26), (31, 40), (24, 48), (15, 40)]); draw(c, wing, 'diag2')
    head = ell(31, 15, 9, 9); draw(c, head, 'white')
    # eye ring
    draw(c, ell(33, 13, 3, 3), 'white'); c.px(33, 13); c.px(34, 13); c.px(33, 14)
    # beak (hooked)
    beak = poly([(39, 12), (46, 15), (45, 21), (41, 20), (43, 17), (39, 16)]); draw(c, beak, 'black')
    # the ring (collar) on the neck
    for y in range(20, 24): c.px(24+ (y-20), y); 
    c.line(23, 22, 38, 25); c.line(23, 23, 38, 26)
    # head crest dots
    c.px(27, 7); c.px(29, 6); c.px(31, 6)
    # feet
    for fx in (22, 28): c.line(fx, 47, fx, 50); c.line(fx-2, 50, fx+2, 50)
    return c

def fan():   # Eintracht fan with a striped scarf (black and white, no club logo)
    c = C(48, 56)
    body = poly([(6, 56), (8, 40), (16, 35), (32, 35), (40, 40), (42, 56)]); draw(c, body, 'white')
    # jersey stripes
    for x in range(10, 40, 6):
        for y in range(41, 56): c.px(x, y); c.px(x+1, y)
    # scarf
    scarf = poly([(12, 33), (36, 33), (37, 38), (11, 38)]); draw(c, scarf, 'hstripe')
    draw(c, rct(30, 36, 36, 52), 'hstripe')
    draw(c, rct(21, 29, 27, 34), 'white')
    head = ell(24, 20, 11, 12); draw(c, head, 'white')
    # cap
    cap = poly([(12, 17), (13, 8), (20, 4), (28, 4), (35, 8), (36, 17), (48, 19), (48, 21), (12, 21)])
    cap = poly([(13, 17), (14, 8), (20, 4), (28, 4), (34, 8), (35, 17), (46, 17), (46, 19), (13, 19)])
    draw(c, cap, 'white')
    for x in range(14, 35, 4): c.line(x, 5 + abs(24-x)//4, x, 16)
    # face: shouting
    for ex in (19, 29): c.px(ex, 22); c.px(ex+1, 22); c.line(ex-2, 20, ex+2, 21)
    draw(c, ell(24, 28, 4, 3), 'black'); c.px(23, 27, 0); c.px(24, 27, 0); c.px(25, 27, 0)
    # raised fist
    draw(c, poly([(37, 46), (39, 31), (45, 31), (43, 46)]), 'white'); draw(c, ell(42, 26, 5, 5), 'white')
    c.line(39, 27, 45, 27); c.line(40, 24, 40, 27); c.line(42, 22, 42, 27); c.line(44, 24, 44, 27)
    return c

def messegast():   # visitor of the Messe: lanyard badge, big square glasses, suitcase
    c = C(48, 56)
    body = poly([(8, 56), (9, 40), (16, 35), (32, 35), (39, 40), (40, 56)]); draw(c, body, 'dark')
    draw(c, poly([(19, 35), (29, 35), (24, 42)]), 'white')
    # lanyard and badge
    c.line(18, 35, 22, 48); c.line(30, 35, 26, 48); c.line(19, 35, 23, 48); c.line(29, 35, 25, 48)
    badge = rct(18, 46, 30, 55); draw(c, badge, 'white'); c.line(20, 49, 28, 49); c.line(20, 51, 26, 51); c.line(20, 53, 27, 53)
    draw(c, rct(21, 29, 27, 36), 'white')
    head = ell(24, 20, 10, 12); draw(c, head, 'white')
    hair = poly([(14, 17), (16, 9), (24, 6), (32, 9), (34, 17), (31, 12), (24, 11), (18, 13)]); draw(c, hair, 'check')
    draw(c, rct(14, 17, 22, 23), 'white'); draw(c, rct(26, 17, 34, 23), 'white')
    for x0 in (14, 26): c.line(x0, 17, x0+8, 17); c.line(x0, 23, x0+8, 23); c.line(x0, 17, x0, 23); c.line(x0+8, 17, x0+8, 23)
    c.line(22, 19, 26, 19); c.px(18, 20); c.px(30, 20)
    c.line(20, 28, 24, 29); c.line(24, 29, 28, 28)
    # rolling suitcase
    case = rct(33, 40, 46, 55); draw(c, case, 'diag'); c.line(40, 33, 40, 40); c.line(38, 33, 42, 33)
    c.px(35, 56); c.px(44, 56)
    return c

CAST = [('hai', hai, 'Herr Haifisch', 'the Kredithai', 'Bahnhofsviertel: lends and wants it back'),
        ('banker', banker, 'Nadelstreifen', 'the banker', 'Westend: keeps your money, pays a little'),
        ('wirtin', wirtin, 'Frau Bembel', 'the landlady', 'Sachsenhausen: buys Ebbelwoi, gives jobs'),
        ('sittich', sittich, 'Sittich', 'the parakeet', 'tips, right two times in three'),
        ('fan', fan, 'Der Fan', 'Eintracht', 'Bornheim: buys shirts, shouts a price'),
        ('messe', messegast, 'Messegast', 'the fair visitor', 'pays a lot, for a ticket')]
if __name__ == '__main__':
    sheet = C(48*6+5*4, 56)
    for i, (k, f, *_) in enumerate(CAST): sheet.paste(f(), i*52, 0)
    sheet.png('cast.png', 5)
    for k, f, *_ in CAST: f().png(f'c_{k}.png', 8)
