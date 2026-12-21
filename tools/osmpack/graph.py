#!/usr/bin/env python3
"""graph: the bike routing graph of an Offgrid map pack, from the OpenStreetMap extract the pack was made from.

  python3 -I tools/osmpack/graph.py build  REGION.osm.gz  PACKDIR/graph   (the file "route" and the app read)
  python3 -I tools/osmpack/graph.py stats  PACKDIR/graph
  python3 -I tools/osmpack/graph.py verify PACKDIR/graph  ROUTE           (a route written by "route -s": only segments in the
                                                                          graph, joined end to end, none the wrong way)
Only the Python standard library; the XML is read line by line, as osmpack does. Nothing from the input is ever run.

Which ways a bike may use (bike(), below): cycleway; path, track and bridleway unless bicycle=no (bridleway only with
bicycle=yes); footway and pedestrian only with bicycle=yes/designated/permissive; living_street, residential, unclassified,
road, service; tertiary, secondary and primary (and their links) with a penalty that a cycle lane or track on them lowers.
Never: motorway, trunk, steps, construction, proposed, platforms, areas (area=yes), ferries (route=ferry is not a highway),
access=no/private/agricultural/forestry/delivery or vehicle=no unless bicycle=yes/designated/permissive, bicycle=no.
bicycle=dismount and use_sidepath stay in, at a walking cost. oneway (and junction=roundabout) is kept for bikes unless
oneway:bicycle=no, cycleway[:left|:right|:both]=opposite*, or cycleway:left/right:oneway=no or -1; oneway:bicycle=yes/-1
makes a two-way street one way for bikes; oneway=reversible/alternating is left out.
Cost of a segment: its length times a factor (100 = a quiet street): cycleway 85, cyclestreet/bicycle_road 85, path or
track with bicycle=designated 90, path 105, footway with bicycle 115, track 115, service 110, tertiary 115, secondary 140,
primary 170 (with a cycle lane or track: 105, 110, 120); bad surface (sett, cobblestone) x1.3, unpaved (gravel, dirt,
ground, compacted is fine) x1.25, grass/sand/mud x1.8, tracktype grade3-5 without a surface x1.25; pushing x4.
No elevation, no turn costs, no traffic lights.

Junctions only: a node is a graph node where two usable ways meet, or a way ends; the points between are a segment's
shape (thinned to 2 m). Where only two alike segments meet one after the other, they become one. Only the largest
connected part is kept (a closed campus road is not a place to start from). Frankfurt's pack region (46 x 47 km):
about 4 MB, 280 000 junctions (estimated from the map pack's lines; not yet built from the extract itself).

The file PACKDIR/graph (integers little-endian; varint: 7 bits a byte, low first; zigzag: (v << 1) ^ (v >> 31)):
  header, 48 bytes: "OGR1", u32 nodes N, u32 segments S, u32 shape points P, u16 kinds K, u16 0, i32 lat0 (degrees x 1e7,
                    the middle of the region), u32 bytes of the nodes, u32 bytes of the segments, u32 bytes of the shapes, 0
  kinds      K x (u8 class, u8 flags, u16 factor): class as osmpack (9 footway, 10 path, 12 track, 13 cycleway,
             14 pedestrian, 15 service, 16 residential, 17 tertiary, 18 secondary, 19 primary); flags 1: a to b allowed,
             2: b to a allowed, 4: bad surface, 8: push; the cost of a segment is length * factor / 100
  nodes      N x (zigzag lat, zigzag lon): degrees x 1e6, each from the node before (the first from 0, 0); in Z order
  segments   S x (varint a - the a before, varint b - a, varint length in decimetres, u8 kind), sorted by a; a < b
  shapes     S x (varint count, count x (zigzag lat, zigzag lon) from the point before, the first from a): the points
             between a and b, in the order of the segments
A route program reads it whole (tools/route/route.c). A catalog pack that has one lists "graph" in its files.
"""
import array, bisect, gzip, html, math, re, struct, sys, time

CLS = {"cycleway": 13, "path": 10, "bridleway": 10, "footway": 9, "track": 12, "pedestrian": 14,
       "living_street": 16, "residential": 16, "unclassified": 16, "road": 16, "service": 15,
       "tertiary": 17, "tertiary_link": 17, "secondary": 18, "secondary_link": 18, "primary": 19, "primary_link": 19}
BASE = {13: 85, 10: 105, 9: 115, 12: 115, 14: 115, 16: 100, 15: 110, 17: 115, 18: 140, 19: 170}
LANE = {17: 105, 18: 110, 19: 120}   # with a cycle lane or track along
OK = ("yes", "designated", "permissive")
NOACCESS = ("no", "private", "agricultural", "forestry", "delivery")
BAD = ("sett", "cobblestone", "unhewn_cobblestone", "cobblestone:flattened", "paving_stones:rough")
UNPAVED = ("unpaved", "gravel", "fine_gravel", "dirt", "earth", "ground", "pebblestone", "woodchips", "rock")
SOFT = ("grass", "sand", "mud", "grass_paver")
LANES = ("lane", "track", "shared_lane", "share_busway", "separate")
F_AB, F_BA, F_BAD, F_PUSH = 1, 2, 4, 8

def bike(t):
    """(class, a->b ok, b->a ok, factor, flags) of a way for bikes, or None."""
    h = t.get("highway")
    if h not in CLS or t.get("area") == "yes": return None
    c = CLS[h]; b = t.get("bicycle", "")
    if b == "no": return None
    if (t.get("access") in NOACCESS or t.get("vehicle") in NOACCESS) and b not in OK: return None
    if h in ("footway", "pedestrian", "bridleway") and b not in OK: return None
    f = BASE[c]; flags = 0
    if t.get("bicycle_road") == "yes" or t.get("cyclestreet") == "yes": f = 85
    elif c in (10, 12) and b == "designated": f = 90
    elif c in LANE and any(t.get(k, "") in LANES or t.get(k, "").startswith("opposite") for k in ("cycleway", "cycleway:right", "cycleway:left", "cycleway:both")):
        f = LANE[c]
    s = t.get("surface", "")
    if s in BAD: f = f * 13 // 10; flags |= F_BAD
    elif s in UNPAVED: f = f * 5 // 4; flags |= F_BAD
    elif s in SOFT: f = f * 9 // 5; flags |= F_BAD
    elif not s and t.get("tracktype") in ("grade3", "grade4", "grade5"): f = f * 5 // 4; flags |= F_BAD
    if b in ("dismount", "use_sidepath"): f = max(f, 400); flags |= F_PUSH
    ow = t.get("oneway", "no")
    if t.get("junction") in ("roundabout", "circular") and "oneway" not in t: ow = "yes"
    ab = ba = True
    if ow in ("yes", "true", "1"): ba = False
    elif ow in ("-1", "reverse"): ab = False
    elif ow in ("reversible", "alternating"): return None
    ob = t.get("oneway:bicycle", "")
    contra = ob == "no" or any(t.get(k, "").startswith("opposite") for k in ("cycleway", "cycleway:left", "cycleway:right", "cycleway:both")) \
        or t.get("cycleway:left:oneway") in ("no", "-1") or t.get("cycleway:right:oneway") in ("no", "-1")
    if contra: ab = ba = True
    elif ob in ("yes", "true", "1"): ab, ba = True, False
    elif ob == "-1": ab, ba = False, True
    return c, ab, ba, f, flags | (F_AB if ab else 0) | (F_BA if ba else 0)

RX_ID = re.compile(r' id="(-?\d+)"')
RX_LAT = re.compile(r' lat="([-0-9.]+)"')
RX_LON = re.compile(r' lon="([-0-9.]+)"')
RX_TAG = re.compile(r'<tag k="([^"]*)" v="([^"]*)"')
RX_ND = re.compile(r'<nd ref="(-?\d+)"')

def read(src):
    """The nodes (sorted ids, lat, lon as 1e7 ints) and the usable ways [(refs, bike tuple)]."""
    op = gzip.open if src.endswith(".gz") else open
    nid, nla, nlo = array.array("q"), array.array("i"), array.array("i")
    ways = []
    cur = None; tags = {}; refs = None
    with op(src, "rt", encoding="utf-8", errors="replace") as f:
        for line in f:
            s = line.lstrip()
            if s.startswith("<node "):
                nid.append(int(RX_ID.search(s).group(1)))
                nla.append(int(round(float(RX_LAT.search(s).group(1)) * 1e7))); nlo.append(int(round(float(RX_LON.search(s).group(1)) * 1e7)))
            elif s.startswith("<way "):
                cur = "way"; tags = {}; refs = array.array("q")
                if s.rstrip().endswith("/>"): cur = None
            elif cur == "way" and s.startswith("<nd "):
                refs.append(int(RX_ND.search(s).group(1)))
            elif cur == "way" and s.startswith("<tag "):
                m = RX_TAG.search(s)
                if m: tags[html.unescape(m.group(1))] = html.unescape(m.group(2))
            elif s.startswith("</way>"):
                if cur == "way" and len(refs) >= 2:
                    bt = bike(tags)
                    if bt: ways.append((refs, bt))
                cur = None
            elif s.startswith("<relation "):
                cur = None
    if any(nid[i] > nid[i + 1] for i in range(len(nid) - 1)):
        order = sorted(range(len(nid)), key=nid.__getitem__)
        nid = array.array("q", (nid[i] for i in order)); nla = array.array("i", (nla[i] for i in order)); nlo = array.array("i", (nlo[i] for i in order))
    return nid, nla, nlo, ways

def dp(pts, kx, tol):
    """Douglas-Peucker on (lat, lon) 1e7 points, tolerance in metres; the indices kept."""
    if len(pts) < 3: return list(range(len(pts)))
    xy = [(p[1] * kx, p[0] * 0.0111195) for p in pts]
    keep = [False] * len(pts); keep[0] = keep[-1] = True
    stack = [(0, len(pts) - 1)]; t2 = tol * tol
    while stack:
        a, b = stack.pop()
        ax, ay = xy[a]; bx, by = xy[b]; dx, dy = bx - ax, by - ay; L2 = dx * dx + dy * dy
        best, bi = -1, -1
        for i in range(a + 1, b):
            px, py = xy[i]
            if L2 == 0: d = (px - ax) ** 2 + (py - ay) ** 2
            else:
                t = max(0.0, min(1.0, ((px - ax) * dx + (py - ay) * dy) / L2))
                d = (ax + t * dx - px) ** 2 + (ay + t * dy - py) ** 2
            if d > best: best, bi = d, i
        if best > t2: keep[bi] = True; stack += [(a, bi), (bi, b)]
    return [i for i, k in enumerate(keep) if k]

def contract(segs):
    inc = {}
    for k, s in enumerate(segs):
        inc.setdefault(s[0], []).append(k); inc.setdefault(s[1], []).append(k)
    alive = [True] * len(segs)
    for n, ks in inc.items():
        if len(ks) != 2 or ks[0] == ks[1]: continue
        i, j = ks
        if not (alive[i] and alive[j]): continue
        si, sj = segs[i], segs[j]
        if si[0] == si[1] or sj[0] == sj[1] or si[4] != sj[4] or si[6] != sj[6]: continue
        # orient: si ends at n, sj starts at n
        fi, fj = si[5], sj[5]
        if si[0] == n: si = [si[1], si[0], si[2][::-1], si[3], si[4], swap(fi), si[6]]
        if sj[1] == n: sj = [sj[1], sj[0], sj[2][::-1], sj[3], sj[4], swap(fj), sj[6]]
        if si[5] != sj[5] or si[0] == sj[1]: continue
        m = [si[0], sj[1], si[2] + [n] + sj[2], si[3] + sj[3], si[4], si[5], si[6]]
        segs[i] = m; alive[j] = False
        # the far end of sj now belongs to i
        lj = inc[sj[1]]
        inc[sj[1]] = [i if x == j else x for x in lj]
    return [s for k, s in enumerate(segs) if alive[k]]

def swap(fl): return (fl & ~3) | ((fl & 1) << 1) | ((fl & 2) >> 1)

def build(src, dst):
    t0 = time.time()
    nid, nla, nlo, ways = read(src)
    print(f"read: {len(nid)} nodes, {len(ways)} bike ways, {time.time() - t0:.0f} s", file=sys.stderr)
    # node ids to indices; uses per node (an end counts twice: it is always a junction)
    use = {}
    wl = []
    for refs, bt in ways:
        ix = []
        for r in refs:
            i = bisect.bisect_left(nid, r)
            ix.append(i if i < len(nid) and nid[i] == r else -1)
        # a node missing from the extract (cut at its edge) splits the way
        part = []
        for i in ix + [-1]:
            if i >= 0: part.append(i)
            else:
                if len(part) >= 2: wl.append((part, bt))
                part = []
    for part, _ in wl:
        for k, i in enumerate(part):
            use[i] = use.get(i, 0) + (2 if k == 0 or k == len(part) - 1 else 1)
    lat0 = (min(nla) + max(nla)) / 2e7 if len(nla) else 0
    kx = 0.0111195 * math.cos(math.radians(lat0))   # metres per 1e-7 degree of longitude
    def dist(i, j):
        return math.hypot((nlo[i] - nlo[j]) * kx, (nla[i] - nla[j]) * 0.0111195)
    segs = []   # [a, b, inner node indices, length m, class, flags, factor]
    for part, (c, ab, ba, f, fl) in wl:
        start = 0
        for k in range(1, len(part)):
            if use.get(part[k], 0) >= 2:
                a, b = part[start], part[k]
                inner = part[start + 1:k]
                L = sum(dist(part[q], part[q + 1]) for q in range(start, k))
                if a != b or len(inner) >= 2:
                    if a == b:   # a loop on one junction: cut in two at its middle, which becomes a junction too
                        m = len(inner) // 2; mid = inner[m]
                        L1 = sum(dist(part[q], part[q + 1]) for q in range(start, start + m + 1))
                        segs.append([a, mid, inner[:m], L1, c, fl, f]); segs.append([mid, b, inner[m + 1:], L - L1, c, fl, f])
                    else: segs.append([a, b, inner, L, c, fl, f])
                start = k
    # a node where only two segments meet, alike and one after the other, is no junction: the two become one
    segs = contract(segs)
    # the largest connected part
    par = {}
    def root(x):
        while par.get(x, x) != x:
            par[x] = par.get(par[x], par[x]); x = par[x]
        return x
    for s in segs:
        ra, rb = root(s[0]), root(s[1])
        if ra != rb: par[ra] = rb
    size = {}
    for s in segs: r = root(s[0]); size[r] = size.get(r, 0) + 1
    big = max(size, key=size.get) if size else None
    dropped = len(segs)
    segs = [s for s in segs if root(s[0]) == big]
    dropped -= len(segs)
    # graph nodes in Z order (neighbours get near numbers: small deltas in the file, few pages touched in a search)
    used = set(s[0] for s in segs) | set(s[1] for s in segs)
    if not used: sys.exit("graph: no way for bikes in the extract")
    s0, w0 = min(nla[i] for i in used), min(nlo[i] for i in used)
    def z(i):
        x, y, k = (nlo[i] - w0) // 1000, (nla[i] - s0) // 1000, 0   # cells of about 10 m
        for bit in range(16): k |= ((x >> bit) & 1) << (2 * bit) | ((y >> bit) & 1) << (2 * bit + 1)
        return k
    gn = sorted(used, key=z)
    gi = {v: k for k, v in enumerate(gn)}
    for sg in segs:   # a: the lower number (the shape turned with it)
        if gi[sg[0]] > gi[sg[1]]: sg[0], sg[1], sg[2], sg[5] = sg[1], sg[0], sg[2][::-1], swap(sg[5])
    segs.sort(key=lambda sg: (gi[sg[0]], gi[sg[1]]))
    N, S = len(gn), len(segs)
    attrs = sorted(set((sg[4], sg[5], sg[6]) for sg in segs))
    if len(attrs) > 255: sys.exit("graph: more than 255 kinds of segment")
    ai = {t: k for k, t in enumerate(attrs)}
    e6 = lambda v: (v + 5) // 10 if v >= 0 else -((-v + 5) // 10)
    nodes = bytearray(); pla = plo = 0
    for v in gn:
        la, lo = e6(nla[v]), e6(nlo[v]); varint(nodes, zz(la - pla)); varint(nodes, zz(lo - plo)); pla, plo = la, lo
    sb = bytearray(); shp = bytearray(); pa = 0; P = 0
    for sg in segs:
        A, B = gi[sg[0]], gi[sg[1]]
        varint(sb, A - pa); varint(sb, B - A); varint(sb, max(1, int(round(sg[3] * 10)))); sb.append(ai[(sg[4], sg[5], sg[6])]); pa = A
        pts = [(nla[i], nlo[i]) for i in [sg[0]] + sg[2] + [sg[1]]]
        keep = dp(pts, kx, 2.0)[1:-1]
        varint(shp, len(keep)); P += len(keep)
        pla, plo = e6(pts[0][0]), e6(pts[0][1])
        for i in keep:
            la, lo = e6(pts[i][0]), e6(pts[i][1]); varint(shp, zz(la - pla)); varint(shp, zz(lo - plo)); pla, plo = la, lo
    out = bytearray(b"OGR1") + struct.pack("<3I2Hi3I", N, S, P, len(attrs), 0, int(round(lat0 * 1e7)), len(nodes), len(sb), len(shp))
    out += bytes(48 - len(out))
    for c, fl, f in attrs: out += struct.pack("<2BH", c, fl, f)
    out += nodes + sb + shp
    with open(dst + ".tmp", "wb") as f: f.write(out)
    import os; os.replace(dst + ".tmp", dst)
    print(f"graph: {N} nodes, {S} segments ({sum(1 for sg in segs if (sg[5] & 3) != 3)} one way), {P} shape points, "
          f"{dropped} segments off the main network left out; {len(out) / 1e6:.2f} MB, {time.time() - t0:.0f} s", file=sys.stderr)

def varint(out, v):
    while True:
        b = v & 0x7F; v >>= 7
        if v: out.append(b | 0x80)
        else: out.append(b); return
def zz(v): return (v << 1) ^ (v >> 63)

class Graph:
    """The file read back: nodes [(lat, lon)] in degrees x 1e6, segs [(a, b, length dm, class, flags, factor, [shape])]."""
    def __init__(self, path):
        d = open(path, "rb").read()
        if d[:4] != b"OGR1": sys.exit("not a graph")
        self.N, self.S, self.P, na, _, self.lat0, bn, bs, bp = struct.unpack("<3I2Hi3I", d[4:36])
        self.size = len(d)
        o = 48
        attrs = [struct.unpack_from("<2BH", d, o + 4 * k) for k in range(na)]; o += 4 * na
        self.parts = {"nodes": bn, "segments": bs, "shape": bp}
        pos = [o]
        def rd():
            v = s = 0
            while True:
                c = d[pos[0]]; pos[0] += 1; v |= (c & 0x7F) << s; s += 7
                if not c & 0x80: return v
        def rz(): v = rd(); return (v >> 1) ^ -(v & 1)
        self.nodes = []; la = lo = 0
        for _ in range(self.N): la += rz(); lo += rz(); self.nodes.append((la, lo))
        segs = []; a = 0
        for _ in range(self.S):
            a += rd(); b = a + rd(); L = rd(); t = attrs[d[pos[0]]]; pos[0] += 1
            segs.append([a, b, L, t[0], t[1], t[2]])
        for sg in segs:
            n = rd(); la, lo = self.nodes[sg[0]]; sh = []
            for _ in range(n): la += rz(); lo += rz(); sh.append((la, lo))
            sg.append(sh)
        self.segs = segs

def stats(path):
    g = Graph(path)
    print(f"{path}: {g.size / 1e6:.2f} MB; {g.N} nodes, {g.S} segments, {g.P} shape points")
    print("  " + ", ".join(f"{k} {v / 1e6:.2f} MB" for k, v in g.parts.items()))
    cl = {}
    for s in g.segs: cl[s[3]] = cl.get(s[3], 0) + s[2]
    names = {9: "footway", 10: "path", 12: "track", 13: "cycleway", 14: "pedestrian", 15: "service", 16: "residential",
             17: "tertiary", 18: "secondary", 19: "primary"}
    print("  km per class: " + ", ".join(f"{names.get(c, c)} {L / 1e4:.0f}" for c, L in sorted(cl.items())))
    print(f"  one way: {sum(1 for s in g.segs if (s[4] & 3) != 3)}, bad surface: {sum(1 for s in g.segs if s[4] & F_BAD)}, push: {sum(1 for s in g.segs if s[4] & F_PUSH)}")

def verify(path, route):
    """A route from "route -s": lines "s SEG DIR" (DIR 0: a->b, 1: b->a), in order. Prints problems, exit 1 if any."""
    g = Graph(path)
    bad = 0; prev_end = None; n = 0
    for line in open(route):
        f = line.split()
        if len(f) != 3 or f[0] != "s": continue
        k, d = int(f[1]), int(f[2]); n += 1
        if k >= g.S: print(f"segment {k} is not in the graph"); bad += 1; continue
        a, b, L, c, fl, fac, _ = g.segs[k]
        if c not in BASE: print(f"segment {k}: class {c} is not for bikes"); bad += 1
        if not fl & (F_AB if d == 0 else F_BA): print(f"segment {k}: one way, used the wrong way"); bad += 1
        s, e = (a, b) if d == 0 else (b, a)
        if prev_end is not None and s != prev_end: print(f"segment {k}: does not start where the last one ended"); bad += 1
        prev_end = e
    print(f"{n} segments checked, {bad} problems")
    return bad == 0

if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) == 3 and a[0] == "build": build(a[1], a[2])
    elif len(a) == 2 and a[0] == "stats": stats(a[1])
    elif len(a) == 3 and a[0] == "verify": sys.exit(0 if verify(a[1], a[2]) else 1)
    else: print(__doc__); sys.exit(2)
