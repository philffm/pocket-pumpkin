#!/usr/bin/env python3
"""Makes map.h, the outlines the Departures map draws: coastlines of the world, and coastlines and borders
of Europe in more detail. Source: Natural Earth (public domain), github.com/nvkelso/natural-earth-vector/geojson:
ne_110m_land, ne_50m_land, ne_50m_admin_0_boundary_lines_land.
usage: gen_map.py <folder with the three .geojson files> > map.h"""
import json, sys

def lines(name):
    for f in json.load(open(sys.argv[1] + '/' + name + '.geojson', encoding='utf-8'))['features']:
        g = f['geometry']; t, c = g['type'], g['coordinates']
        if t == 'LineString': yield c
        elif t == 'MultiLineString' or t == 'Polygon': yield from c
        elif t == 'MultiPolygon':
            for p in c: yield from p

def thin(pts, tol):   # Douglas-Peucker
    if len(pts) < 3: return pts
    (ax, ay), (bx, by) = pts[0], pts[-1]
    dx, dy = bx - ax, by - ay
    n = (dx * dx + dy * dy) ** .5
    far, at = 0, 0
    for i in range(1, len(pts) - 1):
        px, py = pts[i]
        d = abs(dy * (px - ax) - dx * (py - ay)) / n if n else ((px - ax) ** 2 + (py - ay) ** 2) ** .5
        if d > far: far, at = d, i
    if far <= tol: return [pts[0], pts[-1]]
    return thin(pts[:at + 1], tol)[:-1] + thin(pts[at:], tol)

def inside(p): return -25 <= p[0] <= 45 and 30 <= p[1] <= 72
def clip(pts):        # the runs inside the Europe box
    run = []
    for p in pts:
        if inside(p): run.append(p)
        else:
            if len(run) > 1: yield run
            run = []
    if len(run) > 1: yield run

def table(name, src, tol, europe=False, least=0.0):
    out, count = [], 0
    for l in src:
        l = [tuple(p[:2]) for p in l]
        for part in (clip(l) if europe else [l]):
            xs, ys = [p[0] for p in part], [p[1] for p in part]
            if max(max(xs) - min(xs), max(ys) - min(ys)) < least: continue
            if part[0] == part[-1] and len(part) > 3:   # a ring: thin its two halves
                h = len(part) // 2
                t = thin(part[:h + 1], tol)[:-1] + thin(part[h:], tol)
            else: t = thin(part, tol)
            out.append('%d,' % len(t) + ','.join('%d,%d' % (round(x * 100), round(y * 100)) for x, y in t))
            count += len(t)
    sys.stderr.write('%s: %d lines, %d points\n' % (name, len(out), count))
    print('static const Int16 %s[] = {   // per line: points, then lon,lat in 1/100 degree' % name)
    for o in out: print(o + ',')
    print('0 };')

print('// map.h: made by gen_map.py from Natural Earth (public domain). Do not edit.')
table('mapWorld', lines('ne_110m_land'), 0.8, least=4)
table('mapCoast', lines('ne_50m_land'), 0.07, europe=True, least=0.5)
table('mapBorder', lines('ne_50m_admin_0_boundary_lines_land'), 0.1, europe=True)
