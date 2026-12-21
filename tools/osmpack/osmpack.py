#!/usr/bin/env python3
"""osmpack: an OpenStreetMap extract (.osm or .osm.gz, XML) to an Offgrid map pack for the Kindle.

  python3 -I tools/osmpack/osmpack.py extract  REGION.osm.gz  CACHE.pickle
  python3 -I tools/osmpack/osmpack.py build    CACHE.pickle   OUTDIR  --name "Frankfurt am Main" [--date 2026-12-20] [--source "..."]
  python3 -I tools/osmpack/osmpack.py find     CACHE.pickle   "Hauptbahnhof"      (where a named feature is in the extract)
  python3 -I tools/osmpack/osmpack.py check    OUTDIR         "Hauptbahnhof"      (the same, read back from the pack)
  python3 -I tools/osmpack/osmpack.py at       OUTDIR         50.107 8.680        (what the finest level has at a place)
  python3 -I tools/osmpack/osmpack.py places   REGION.osm.gz  OUTDIR              (only the places file, for a pack made before)
  python3 -I tools/osmpack/osmpack.py places-list  OUTDIR [KIND]                  (the places file read back, one per line)
  python3 -I tools/osmpack/osmpack.py places-standin  OUTDIR  OUT                 (TESTS ONLY: a stand-in places file from the
                                                                                   pack's own tiles, see places_standin below)

Only the Python standard library. The XML is read line by line (osmium and the usual exporters write one element per line);
nothing from the input is ever run. Stage "extract" keeps only what the map shows, with coordinates, in a cache; "build"
makes the pack from that cache, so the pack can be tuned without reading the extract again.

The pack (all integers little-endian), in OUTDIR:
  info      text: name, bbox, origin, lat0, levels (tile size in metres), grids, date, source, attribution
  l0.idx l0.dat   finest level (tiles of 400 m), l1.* (1600 m), l2.* (6400 m)
  lN.idx    "OGI1", u16 nx, u16 ny, then (nx*ny + 1) u32 offsets into lN.dat; tile (tx, ty) is entry ty*nx + tx,
            its bytes are [off[i], off[i+1]). Tile (0, 0) is the north-west corner of the bbox.
  lN.dat    the tiles one after the other. A tile: varint count, then the features in drawing order:
              u8 class, then by class kind:
                line:  varint n, n points          (points: zigzag varint dx, dy from the point before; the first from 0,0)
                area:  varint rings, per ring varint n, n points   (closed: the last point is not repeated)
                point: u16 x, u16 y, u8 length, name (Windows-1252)
            Coordinates are tile-local, 0..4096 across the tile (x east, y south).
The projection is the pack's own: metres east of the bbox's west edge (lon * 111195 * cos(lat0)) and south of its north
edge (lat * 111195), the same sphere as the app's own distances. Good for a region a few hundred km across.

  places    the places for being out (shelter, water, food, help), with their symbols in the app and its Places list:
            "OGP1", u32 count, then count records sorted by latitude (then longitude):
              u8 kind, zigzag varint dlat, zigzag varint dlon (1e-5 degrees, about a metre, from the record before; the
              first from 0, 0), u8 length, name (Windows-1252, at most 40 bytes), u8 length, tags (at most 48 bytes)
            kind: KINDS below. tags: a short text made here ("1850 m, 40 beds", "Mo-Sa 07:00-20:00", "not drinkable"):
            only what is short and helps out there. Only places inside the bbox. The tiles keep their own place labels
            (classes 45 and 50 to 65, as before: older apps and Mesh draw those); Offgrid draws this file in their place.
"""
import array, bisect, gzip, html, math, pickle, re, sys, time

# ----------------------------------------------------------------------------- classes
# id: (name, kind, minimum level index it shows at: 2 = all levels, 1 = levels 0 and 1, 0 = only the finest)
# kind: L line, A area, P point. Drawing order follows the id (areas, then lines minor to major, then points).
CLASSES = {
    1: ("forest", "A", 2), 2: ("park", "A", 0), 3: ("water", "A", 2),
    10: ("path", "L", 0), 11: ("steps", "L", 0), 12: ("track", "L", 0), 13: ("cycleway", "L", 0), 14: ("pedestrian", "L", 0),
    15: ("service", "L", 0), 16: ("residential", "L", 1), 17: ("tertiary", "L", 1), 18: ("secondary", "L", 1),
    19: ("primary", "L", 2), 20: ("trunk", "L", 2), 21: ("motorway", "L", 2),
    25: ("stream", "L", 0), 26: ("river", "L", 2),
    30: ("tram", "L", 0), 31: ("rail", "L", 2),
    40: ("city", "P", 2), 41: ("town", "P", 2), 42: ("suburb", "P", 1), 43: ("village", "P", 1), 44: ("quarter", "P", 0), 45: ("peak", "P", 1),
    # places on the road, the kinds Velin uses (PlaceFetch.java) and a few more for days away from town
    50: ("water", "P", 0), 51: ("toilets", "P", 0), 52: ("shelter", "P", 0), 53: ("repair", "P", 0), 54: ("pump", "P", 0),
    55: ("bikeshop", "P", 0), 56: ("market", "P", 0), 57: ("bakery", "P", 0), 58: ("cafe", "P", 0), 59: ("station", "P", 1),
    60: ("fuel", "P", 0), 61: ("pharmacy", "P", 0), 62: ("hospital", "P", 0), 63: ("viewpoint", "P", 0), 64: ("camp", "P", 0),
    65: ("charging", "P", 0),
}
LEVELS = (400, 1600, 6400)   # tile size in metres per level
TOL = 16                     # simplification, in tile units (4096 per tile, drawn 256 wide: one screen unit)
MIN_AREA = (0, 16 * 4096, 16 * 4096)   # areas smaller than this (tile units squared) are left out of the coarser levels

ROADS = {"motorway": 21, "motorway_link": 21, "trunk": 20, "trunk_link": 20, "primary": 19, "primary_link": 19,
         "secondary": 18, "secondary_link": 18, "tertiary": 17, "tertiary_link": 17, "residential": 16, "unclassified": 16,
         "living_street": 16, "road": 16, "service": 15, "pedestrian": 14, "cycleway": 13, "track": 12, "steps": 11,
         "path": 10, "footway": 10, "bridleway": 10}

def poi_class(t):
    a, s = t.get("amenity", ""), t.get("shop", "")
    if a == "toilets" and t.get("access", "") in ("private", "no", "customers"): return None   # as Velin
    if a == "charging_station" and t.get("bicycle") != "yes": return None
    return {"drinking_water": 50, "water_point": 50, "toilets": 51, "shelter": 52, "bicycle_repair_station": 53,
            "compressed_air": 54, "cafe": 58, "fuel": 60, "pharmacy": 61, "hospital": 62, "charging_station": 65}.get(a) \
        or {"bicycle": 55, "supermarket": 56, "convenience": 56, "bakery": 57}.get(s) \
        or (52 if t.get("tourism") == "wilderness_hut" or t.get("amenity") == "shelter" else None) \
        or {"viewpoint": 63, "camp_site": 64}.get(t.get("tourism", "")) \
        or (59 if t.get("railway") in ("station", "halt") else None) \
        or (45 if t.get("natural") == "peak" else None)

# ----------------------------------------------------------------------------- the places file
# kind: name (the app has the same list, apps/Offgrid/map.h: plKind). Groups in the app: Shelter 1-4, Water 5-7,
# Food and shops 10-13, Help 14-16; viewpoint and peak only under All.
KINDS = {1: "shelter", 2: "hut", 3: "alpine_hut", 4: "camp_site", 5: "drinking_water", 6: "spring", 7: "toilets",
         8: "viewpoint", 9: "peak", 10: "supermarket", 11: "convenience", 12: "bakery", 13: "fuel", 14: "bike_repair",
         15: "pharmacy", 16: "hospital"}
NO_SHELTER = ("public_transport", "field_shelter", "parking")   # a bus stop's roof, a roof for cattle, for cars

def places_kind(t):
    """The kind of a place for the places file, or None. The first that fits, in this order."""
    a, s, tr, n = t.get("amenity", ""), t.get("shop", ""), t.get("tourism", ""), t.get("natural", "")
    if tr == "alpine_hut": return 3
    if tr in ("wilderness_hut", "basic_hut") or (a == "shelter" and t.get("shelter_type") == "basic_hut"): return 2
    if a == "shelter": return None if t.get("shelter_type") in NO_SHELTER or t.get("access") in ("private", "no") else 1
    if tr == "camp_site": return None if t.get("access") in ("private", "no") else 4
    if a in ("drinking_water", "water_point") or (t.get("man_made") == "water_tap" and t.get("drinking_water") == "yes"): return 5
    if n == "spring": return 6
    if a == "toilets": return None if t.get("access") in ("private", "no", "customers") else 7   # as the tiles (Velin)
    if tr == "viewpoint": return 8
    if n in ("peak", "volcano"): return 9 if t.get("name") or t.get("ele") else None   # a nameless bump without height: no
    k = {"supermarket": 10, "convenience": 11, "bakery": 12, "bicycle": 14}.get(s)
    if k: return k
    return {"fuel": 13, "bicycle_repair_station": 14, "pharmacy": 15, "hospital": 16}.get(a)

def cut_cp(s, n):
    """s in Windows-1252, without control characters, at most n bytes (cut at a space when it can)."""
    b = "".join(c if c >= " " else " " for c in s).strip().encode("cp1252", "replace")
    if len(b) <= n: return b
    b = b[:n]; sp = b.rfind(b" ")
    return (b[:sp] if sp > n // 2 else b).rstrip(b" ,;")

def places_tags(k, t):
    """The short text of a place: height, beds, water, fee, hours; at most 48 bytes."""
    out = []
    ele = t.get("ele", "").replace(",", ".").split(" ")[0].rstrip("m")
    if k in (2, 3, 6, 8, 9) and re.match(r"^-?\d{1,4}(\.\d+)?$", ele): out.append(f"{int(round(float(ele)))} m")
    dw = t.get("drinking_water", "")
    if k in (5, 6) and dw == "no": out.append("not drinkable")
    elif k == 6 and dw == "yes": out.append("drinkable")
    elif k in (1, 2, 3, 4) and dw == "yes": out.append("water")
    cap = t.get("capacity", "")
    if k in (1, 2, 3, 4) and cap.isdigit() and 0 < int(cap) < 10000: out.append(f"{int(cap)} beds" if k in (2, 3) else f"room for {int(cap)}")
    if k == 1 and t.get("shelter_type") in ("lean_to", "picnic_shelter", "weather_shelter", "rock_shelter"):
        out.append(t["shelter_type"].replace("_", " "))
    if k == 14: out.append("shop" if t.get("shop") == "bicycle" else "stand" + (", pump" if t.get("service:bicycle:pump") == "yes" else ""))
    if k == 16 and t.get("emergency") == "yes": out.append("emergency")
    if t.get("fee") == "yes" and k in (2, 3, 4, 7): out.append("fee")
    elif t.get("fee") == "no" and k in (2, 4, 7): out.append("free")
    oh = t.get("opening_hours", "").strip()
    if oh and len(oh) <= 32 and k not in (6, 8, 9): out.append(oh)   # longer hours are left out, not cut
    b = b""
    for part in out:   # whole parts only
        p = cut_cp(part, 48)
        if len(b) + len(p) + (2 if b else 0) > 48: break
        b = b + b", " + p if b else p
    return b

def places_entry(t, la7, lo7):
    """(kind, lat7, lon7, name bytes, tags bytes) or None."""
    k = places_kind(t)
    if not k: return None
    return (k, la7, lo7, cut_cp(t.get("name", ""), 40), places_tags(k, t))

PLACES_MAX, PLACES_BYTES = 40000, 3000000   # what the app reads at most (apps/Offgrid/map.h: PLMAX, PLFILE)

def write_places(path, places, bounds=None):
    """The places file (format at the top); only those inside bounds (minlat, minlon, maxlat, maxlon). Returns the count."""
    rec = []
    for k, la7, lo7, nm, tg in places:
        la, lo = int(round(la7 / 100)), int(round(lo7 / 100))   # 1e-5 degrees
        if bounds and not (bounds[0] <= la7 / 1e7 <= bounds[2] and bounds[1] <= lo7 / 1e7 <= bounds[3]): continue
        rec.append((la, lo, k, nm, tg))
    rec = sorted(set(rec))   # exactly the same record twice: once
    size = 8 + sum(5 + len(nm) + len(tg) for _, _, _, nm, tg in rec)
    if len(rec) > PLACES_MAX or size > PLACES_BYTES:   # the app would not read it: better none, and say so
        print(f"places: {len(rec)} places, about {size // 1000} KB: more than the app reads ({PLACES_MAX} places, "
              f"{PLACES_BYTES // 1000000} MB). No places file written; make the region smaller.", file=sys.stderr)
        return -1
    out = bytearray(b"OGP1") + len(rec).to_bytes(4, "little")
    pla = plo = 0
    for la, lo, k, nm, tg in rec:
        out.append(k); varint(out, zz(la - pla)); varint(out, zz(lo - plo)); pla, plo = la, lo
        out.append(len(nm)); out += nm; out.append(len(tg)); out += tg
    with open(path, "wb") as f: f.write(out)
    return len(rec)

def read_places(path):
    d = open(path, "rb").read()
    if d[:4] != b"OGP1": raise SystemExit(f"{path}: not a places file")
    n = int.from_bytes(d[4:8], "little"); pos = [8]; la = lo = 0; out = []
    def rd():
        v = s = 0
        while True:
            c = d[pos[0]]; pos[0] += 1; v |= (c & 0x7F) << s; s += 7
            if not c & 0x80: return v
    for _ in range(n):
        k = d[pos[0]]; pos[0] += 1
        a = rd(); la += (a >> 1) ^ -(a & 1); a = rd(); lo += (a >> 1) ^ -(a & 1)
        ln = d[pos[0]]; nm = d[pos[0] + 1:pos[0] + 1 + ln].decode("cp1252"); pos[0] += 1 + ln
        lt = d[pos[0]]; tg = d[pos[0] + 1:pos[0] + 1 + lt].decode("cp1252"); pos[0] += 1 + lt
        out.append((k, la / 1e5, lo / 1e5, nm, tg))
    if pos[0] != len(d): raise SystemExit(f"{path}: {len(d) - pos[0]} bytes too many")
    return out

def place_class(t):
    return {"city": 40, "town": 41, "suburb": 42, "borough": 42, "village": 43, "quarter": 44, "neighbourhood": 44,
            "hamlet": 44}.get(t.get("place", ""))

def way_class(t):
    """(class, is_area) of a way, or None."""
    if "building" in t: return None
    h = t.get("highway")
    if h in ROADS and t.get("area") != "yes": return ROADS[h], False
    r = t.get("railway")
    if r in ("rail", "narrow_gauge", "light_rail") and t.get("service") not in ("yard", "siding", "spur") and "tunnel" not in t: return 31, False
    if r == "tram": return 30, False
    w = t.get("waterway")
    if w == "river": return 26, False
    if w in ("stream", "canal"): return 25, False
    if area_class(t): return area_class(t), True
    return None

def area_class(t):
    if t.get("natural") == "water" or t.get("waterway") == "riverbank" or t.get("landuse") in ("reservoir", "basin"): return 3
    if t.get("natural") == "wood" or t.get("landuse") == "forest": return 1
    if t.get("leisure") in ("park", "garden", "nature_reserve") or t.get("landuse") in ("recreation_ground", "village_green", "cemetery"): return 2
    return None

# ----------------------------------------------------------------------------- stage A: extract
RX_ID = re.compile(r' id="(\d+)"')
RX_LAT = re.compile(r' lat="([-0-9.]+)"')
RX_LON = re.compile(r' lon="([-0-9.]+)"')
RX_TAG = re.compile(r'<tag k="([^"]*)" v="([^"]*)"')
RX_ND = re.compile(r'<nd ref="(\d+)"')
RX_MEM = re.compile(r'<member type="(\w+)" ref="(\d+)" role="([^"]*)"')
RX_BOUNDS = re.compile(r'<bounds minlat="([-0-9.]+)" minlon="([-0-9.]+)" maxlat="([-0-9.]+)" maxlon="([-0-9.]+)"')

def extract(src, dst):
    t0 = time.time()
    op = gzip.open if src.endswith(".gz") else open
    nid, nla, nlo = array.array("q"), array.array("i"), array.array("i")
    sorted_ok = True
    wid, wstart, refs = array.array("q"), array.array("q"), array.array("q")   # every way, for relations
    feats = []      # (class, kind, [rings or one line as [(lat7, lon7), ...]], name)
    places = []     # the places file's: (kind, lat7, lon7, name, tags), see places_entry
    bounds = None
    cur = None      # the element being read: [kind, id, tags, nds/members, lat, lon]
    def node_at(r):
        i = bisect.bisect_left(nid, r)
        return (nla[i], nlo[i]) if i < len(nid) and nid[i] == r else None
    def finish(e):
        kind, eid, tags, lst, la, lo = e
        if kind == "node":
            c = place_class(tags) or poi_class(tags)
            if c and (c < 50 and c != 45) and not tags.get("name"): return
            if c: feats.append((c, "P", [[(la, lo)]], tags.get("name", "")))
            if c == 53 and tags.get("service:bicycle:pump") == "yes": feats.append((54, "P", [[(la, lo)]], tags.get("name", "")))   # as Velin
            pe = places_entry(tags, la, lo) if tags else None
            if pe: places.append(pe)
        elif kind == "way":
            wid.append(eid); wstart.append(len(refs)); refs.extend(lst)   # buildings too: a river's bank can be a weir's outline
            wc = way_class(tags)
            pts = None
            pk = places_kind(tags) if tags else None
            if wc or poi_class(tags) or pk:
                pts = [p for p in (node_at(r) for r in lst) if p]
                if len(pts) < 2: return
            if wc:
                c, area = wc
                if area:
                    if lst[0] != lst[-1] or len(pts) < 4: return
                    feats.append((c, "A", [pts[:-1]], ""))
                else: feats.append((c, "L", [pts], tags.get("name", "")))
            pc = poi_class(tags)
            if pc:   # a shop or camp site drawn as an area: its middle
                la = sum(p[0] for p in pts) // len(pts); lo = sum(p[1] for p in pts) // len(pts)
                feats.append((pc, "P", [[(la, lo)]], tags.get("name", "")))
            if pk:   # a hut, camp site or shop drawn as an outline: its middle, as for the tiles
                ring = pts[:-1] if lst[0] == lst[-1] and len(pts) > 2 else pts
                places.append(places_entry(tags, sum(p[0] for p in ring) // len(ring), sum(p[1] for p in ring) // len(ring)))
        elif kind == "relation":
            if tags.get("type") != "multipolygon": return
            c = area_class(tags)
            if not c: return
            rings = assemble([m for m in lst if m[0] == "way"], wid, wstart, refs, node_at)
            if rings: feats.append((c, "A", rings, ""))
    n = 0
    with op(src, "rt", encoding="utf-8", errors="replace") as f:
        for line in f:
            s = line.lstrip()
            if s.startswith("<node "):
                eid = int(RX_ID.search(s).group(1))
                la = int(round(float(RX_LAT.search(s).group(1)) * 1e7)); lo = int(round(float(RX_LON.search(s).group(1)) * 1e7))
                if nid and eid < nid[-1]: sorted_ok = False
                nid.append(eid); nla.append(la); nlo.append(lo)
                if not s.rstrip().endswith("/>"): cur = ["node", eid, {}, None, la, lo]
            elif s.startswith("<tag ") and cur is not None:
                m = RX_TAG.search(s)
                if m: cur[2][html.unescape(m.group(1))] = html.unescape(m.group(2))
            elif s.startswith("<nd ") and cur is not None:
                cur[3].append(int(RX_ND.search(s).group(1)))
            elif s.startswith("<member ") and cur is not None:
                m = RX_MEM.search(s); cur[3].append((m.group(1), int(m.group(2)), m.group(3)))
            elif s.startswith("<way "):
                if not sorted_ok:   # once, before the first way
                    order = sorted(range(len(nid)), key=nid.__getitem__)
                    nid = array.array("q", (nid[i] for i in order)); nla = array.array("i", (nla[i] for i in order)); nlo = array.array("i", (nlo[i] for i in order))
                    sorted_ok = True
                cur = ["way", int(RX_ID.search(s).group(1)), {}, [], 0, 0]
                if s.rstrip().endswith("/>"): cur = None
            elif s.startswith("<relation "):
                cur = ["relation", int(RX_ID.search(s).group(1)), {}, [], 0, 0]
                if s.rstrip().endswith("/>"): cur = None
            elif s.startswith("</node>") or s.startswith("</way>") or s.startswith("</relation>"):
                if cur is not None: finish(cur)
                cur = None
            elif s.startswith("<bounds "):
                m = RX_BOUNDS.search(s)
                if m: bounds = tuple(float(v) for v in m.groups())
            n += 1
            if n % 20000000 == 0: print(f"  {n // 1000000} M lines, {len(nid)} nodes, {len(feats)} features, {time.time() - t0:.0f} s", file=sys.stderr)
    if not bounds:
        bounds = (min(nla) / 1e7, min(nlo) / 1e7, max(nla) / 1e7, max(nlo) / 1e7)
    with open(dst, "wb") as f: pickle.dump({"bounds": bounds, "feats": feats, "places": places}, f, protocol=pickle.HIGHEST_PROTOCOL)
    print(f"extract: {len(nid)} nodes, {len(wid)} ways, {len(feats)} features, {len(places)} places, {time.time() - t0:.0f} s", file=sys.stderr)

def assemble(members, wid, wstart, refs, node_at):
    """Closed rings from a multipolygon's ways (outer and inner alike: drawn even-odd)."""
    segs = []
    for _, r, _ in members:
        i = bisect.bisect_left(wid, r)
        if i >= len(wid) or wid[i] != r: continue
        end = wstart[i + 1] if i + 1 < len(wid) else len(refs)
        segs.append(list(refs[wstart[i]:end]))
    rings, open_ = [], []
    while segs:
        ring = segs.pop()
        while ring[0] != ring[-1]:
            for k, sg in enumerate(segs):
                if sg[0] == ring[-1]: ring += sg[1:]; break
                if sg[-1] == ring[-1]: ring += sg[-2::-1]; break
                if sg[-1] == ring[0]: ring = sg[:-1] + ring; break
                if sg[0] == ring[0]: ring = sg[:0:-1] + ring; break
            else: break
            segs.pop(k)
        closed = ring[0] == ring[-1]
        pts = [p for p in (node_at(r) for r in (ring[:-1] if closed else ring)) if p]
        if closed and len(pts) >= 3: rings.append(pts)
        elif not closed and len(pts) >= 2: open_.append(pts)
    # A relation cut by the extract's edge (a river through the region) leaves open chains, one per bank.
    # Join them end to nearest end and close what is left: the gaps are where the edge cut them.
    while open_:
        ring = open_.pop()
        while open_:
            best = None
            for k, c in enumerate(open_):
                for rev in (False, True):
                    a = c[-1] if rev else c[0]
                    d = (a[0] - ring[-1][0]) ** 2 + (a[1] - ring[-1][1]) ** 2
                    if best is None or d < best[0]: best = (d, k, rev)
            dclose = (ring[0][0] - ring[-1][0]) ** 2 + (ring[0][1] - ring[-1][1]) ** 2
            if dclose <= best[0]: break
            c = open_.pop(best[1]); ring += c[::-1] if best[2] else c
        if len(ring) >= 3: rings.append(ring)
    return rings

# ----------------------------------------------------------------------------- stage B: build
def varint(out, v):
    while True:
        b = v & 0x7F; v >>= 7
        if v: out.append(b | 0x80)
        else: out.append(b); return
def zz(v): return (v << 1) ^ (v >> 63)

def dp(pts, tol):
    """Douglas-Peucker on integer points."""
    if len(pts) < 3: return pts
    keep = [False] * len(pts); keep[0] = keep[-1] = True
    stack = [(0, len(pts) - 1)]
    t2 = tol * tol
    while stack:
        a, b = stack.pop()
        ax, ay = pts[a]; bx, by = pts[b]; dx, dy = bx - ax, by - ay; L2 = dx * dx + dy * dy
        best, bi = -1, -1
        for i in range(a + 1, b):
            px, py = pts[i]
            if L2 == 0: d = (px - ax) ** 2 + (py - ay) ** 2
            else:
                cr = dx * (py - ay) - dy * (px - ax); d = cr * cr / L2
            if d > best: best, bi = d, i
        if best > t2: keep[bi] = True; stack += [(a, bi), (bi, b)]
    return [p for p, k in zip(pts, keep) if k]

def clip_seg(x0, y0, x1, y1, xmin, ymin, xmax, ymax):
    """Liang-Barsky; None or the clipped segment."""
    t0, t1, dx, dy = 0.0, 1.0, x1 - x0, y1 - y0
    for p, q in ((-dx, x0 - xmin), (dx, xmax - x0), (-dy, y0 - ymin), (dy, ymax - y0)):
        if p == 0:
            if q < 0: return None
        else:
            r = q / p
            if p < 0:
                if r > t1: return None
                if r > t0: t0 = r
            else:
                if r < t0: return None
                if r < t1: t1 = r
    return (round(x0 + t0 * dx), round(y0 + t0 * dy), round(x0 + t1 * dx), round(y0 + t1 * dy))

def clip_poly(ring, xmin, ymin, xmax, ymax):
    """Sutherland-Hodgman against the tile."""
    out = ring
    for edge in range(4):
        if not out: break
        inp, out = out, []
        def inside(p):
            return (p[0] >= xmin, p[0] <= xmax, p[1] >= ymin, p[1] <= ymax)[edge]
        def cut(p, q):
            (x0, y0), (x1, y1) = p, q
            if edge < 2:
                xe = xmin if edge == 0 else xmax; t = (xe - x0) / (x1 - x0); return (xe, round(y0 + t * (y1 - y0)))
            ye = ymin if edge == 2 else ymax; t = (ye - y0) / (y1 - y0); return (round(x0 + t * (x1 - x0)), ye)
        prev = inp[-1]
        for p in inp:
            if inside(p):
                if not inside(prev): out.append(cut(prev, p))
                out.append(p)
            elif inside(prev): out.append(cut(prev, p))
            prev = p
    return out

def ring_area(r):
    return abs(sum(r[i - 1][0] * r[i][1] - r[i][0] * r[i - 1][1] for i in range(len(r)))) / 2

def build(cache, outdir, name, date, source):
    import os
    t0 = time.time()
    with open(cache, "rb") as f: data = pickle.load(f)
    minlat, minlon, maxlat, maxlon = data["bounds"]
    lat0 = (minlat + maxlat) / 2
    kx = 111195.0 * math.cos(math.radians(lat0)) / 1e7; ky = 111195.0 / 1e7
    W = (maxlon - minlon) * 1e7 * kx; H = (maxlat - minlat) * 1e7 * ky
    west, north = minlon * 1e7, maxlat * 1e7
    def metres(p): return ((p[1] - west) * kx, (north - p[0]) * ky)
    feats = [(c, k, [[metres(p) for p in part] for part in parts], nm) for c, k, parts, nm in data["feats"]]
    os.makedirs(outdir, exist_ok=True)
    info = []
    total = 0
    for li, T in enumerate(LEVELS):
        u = 4096.0 / T   # tile units per metre
        nx, ny = int(math.ceil(W / T)), int(math.ceil(H / T))
        tiles = {}
        def put(tx, ty, rec, cls):
            if 0 <= tx < nx and 0 <= ty < ny: tiles.setdefault((tx, ty), []).append((cls, rec))
        for c, k, parts, nm in feats:
            if CLASSES[c][2] < li: continue
            g = [[(round(x * u), round(y * u)) for x, y in part] for part in parts]
            if k == "P":
                x, y = g[0][0]; tx, ty = x // 4096, y // 4096
                b = bytearray([c]); lx, ly = x - tx * 4096, y - ty * 4096
                b += bytes([lx & 255, lx >> 8, ly & 255, ly >> 8])
                nb = nm.encode("cp1252", "replace")[:40]
                b.append(len(nb)); b += nb
                put(tx, ty, bytes(b), c)
            elif k == "L":
                pts = dp(g[0], TOL)
                if len(pts) < 2: continue
                pieces = {}   # tile -> list of point lists
                for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
                    for tx in range(min(x0, x1) // 4096, max(x0, x1) // 4096 + 1):
                        for ty in range(min(y0, y1) // 4096, max(y0, y1) // 4096 + 1):
                            s = clip_seg(x0, y0, x1, y1, tx * 4096, ty * 4096, tx * 4096 + 4096, ty * 4096 + 4096)
                            if not s or (s[0] == s[2] and s[1] == s[3]): continue
                            lst = pieces.setdefault((tx, ty), [])
                            a, b2 = (s[0] - tx * 4096, s[1] - ty * 4096), (s[2] - tx * 4096, s[3] - ty * 4096)
                            if lst and lst[-1][-1] == a: lst[-1].append(b2)
                            else: lst.append([a, b2])
                for (tx, ty), lst in pieces.items():
                    for line in lst:
                        b = bytearray([c]); varint(b, len(line)); px = py = 0
                        for x, y in line: varint(b, zz(x - px)); varint(b, zz(y - py)); px, py = x, y
                        put(tx, ty, bytes(b), c)
            else:
                rings = [dp(r + [r[0]], TOL)[:-1] for r in g]
                rings = [r for r in rings if len(r) >= 3]
                if not rings or sum(ring_area(r) for r in rings) < MIN_AREA[li]: continue
                xs = [p[0] for r in rings for p in r]; ys = [p[1] for r in rings for p in r]
                for tx in range(max(0, min(xs) // 4096), min(nx - 1, max(xs) // 4096) + 1):
                    for ty in range(max(0, min(ys) // 4096), min(ny - 1, max(ys) // 4096) + 1):
                        out = []
                        for r in rings:
                            cr = clip_poly(r, tx * 4096, ty * 4096, tx * 4096 + 4096, ty * 4096 + 4096)
                            cr = [(x - tx * 4096, y - ty * 4096) for x, y in cr]
                            cr = [p for i, p in enumerate(cr) if p != cr[i - 1]]
                            if len(cr) >= 3 and ring_area(cr) > 0: out.append(cr)
                        if not out: continue
                        b = bytearray([c]); varint(b, len(out))
                        for r in out:
                            varint(b, len(r)); px = py = 0
                            for x, y in r: varint(b, zz(x - px)); varint(b, zz(y - py)); px, py = x, y
                        put(tx, ty, bytes(b), c)
        idx = bytearray(b"OGI1") + nx.to_bytes(2, "little") + ny.to_bytes(2, "little")
        dat = bytearray(); biggest = 0
        for ty in range(ny):
            for tx in range(nx):
                idx += len(dat).to_bytes(4, "little")
                recs = sorted(tiles.get((tx, ty), []), key=lambda r: r[0])
                if not recs: continue
                start = len(dat)
                varint(dat, len(recs))
                for _, rec in recs: dat += rec
                biggest = max(biggest, len(dat) - start)
        idx += len(dat).to_bytes(4, "little")
        with open(f"{outdir}/l{li}.idx", "wb") as f: f.write(idx)
        with open(f"{outdir}/l{li}.dat", "wb") as f: f.write(dat)
        total += len(idx) + len(dat)
        info.append(f"grid{li} {nx} {ny}")
        print(f"level {li} ({T} m tiles): {nx}x{ny}, {len(tiles)} tiles with data, {len(dat) / 1e6:.1f} MB, largest tile {biggest} bytes, {time.time() - t0:.0f} s", file=sys.stderr)
    lines = [f"name {name}", f"bbox {minlat:.5f} {minlon:.5f} {maxlat:.5f} {maxlon:.5f}", f"lat0 {lat0:.5f}",
             f"levels {' '.join(str(t) for t in LEVELS)}"] + info + [f"date {date}", f"source {source}",
             "attribution \u00a9 OpenStreetMap contributors (ODbL)", "licence Open Database License 1.0, openstreetmap.org/copyright"]
    with open(f"{outdir}/info", "wb") as f: f.write(("\n".join(lines) + "\n").encode("cp1252"))
    if data.get("places") is not None:   # a cache made before the places file has none: the pack is made without
        n = write_places(f"{outdir}/places", data["places"], data["bounds"])
        if n >= 0:
            sz = os.path.getsize(f"{outdir}/places"); total += sz
            print(f"places: {n} in {sz / 1e3:.1f} KB", file=sys.stderr)
        elif os.path.exists(f"{outdir}/places"): os.unlink(f"{outdir}/places")   # an older one would not match the pack
    else: print("places: none in this cache (made before places): run extract again to have them", file=sys.stderr)
    print(f"pack: {total / 1e6:.1f} MB in {outdir}, {time.time() - t0:.0f} s", file=sys.stderr)

def check(packdir, word):
    """Places in the pack whose name holds word, back in degrees: is the pack where the world is?"""
    info = dict(l.split(" ", 1) for l in open(f"{packdir}/info", encoding="cp1252").read().splitlines() if " " in l)
    minlat, minlon, maxlat, maxlon = map(float, info["bbox"].split()); lat0 = float(info["lat0"])
    kx = 111195.0 * math.cos(math.radians(lat0))
    for li, T in enumerate(int(v) for v in info["levels"].split()):
        idx = open(f"{packdir}/l{li}.idx", "rb").read(); dat = open(f"{packdir}/l{li}.dat", "rb").read()
        nx, ny = int.from_bytes(idx[4:6], "little"), int.from_bytes(idx[6:8], "little")
        off = [int.from_bytes(idx[8 + 4 * i:12 + 4 * i], "little") for i in range(nx * ny + 1)]
        for t in range(nx * ny):
            b = dat[off[t]:off[t + 1]]
            if not b: continue
            pos = [0]
            def rd():
                v = s = 0
                while True:
                    c = b[pos[0]]; pos[0] += 1; v |= (c & 0x7F) << s; s += 7
                    if not c & 0x80: return v
            for _ in range(rd()):
                c = b[pos[0]]; pos[0] += 1; k = CLASSES[c][1]
                if k == "L":
                    for _ in range(2 * rd()): rd()
                elif k == "A":
                    for _ in range(rd()):
                        for _ in range(2 * rd()): rd()
                else:
                    x = b[pos[0]] | b[pos[0] + 1] << 8; y = b[pos[0] + 2] | b[pos[0] + 3] << 8; n = b[pos[0] + 4]
                    nm = b[pos[0] + 5:pos[0] + 5 + n].decode("cp1252"); pos[0] += 5 + n
                    if word.lower() in nm.lower():
                        mx = ((t % nx) * 4096 + x) * T / 4096; my = ((t // nx) * 4096 + y) * T / 4096
                        print(f"level {li}: {CLASSES[c][0]} {nm} {maxlat - my / 111195.0:.5f} {minlon + mx / kx:.5f}")

def at(packdir, la, lo):
    """What the finest level has at a place: the areas around it and the lines within 30 m."""
    info = dict(l.split(" ", 1) for l in open(f"{packdir}/info", encoding="cp1252").read().splitlines() if " " in l)
    minlat, minlon, maxlat, maxlon = map(float, info["bbox"].split()); lat0 = float(info["lat0"])
    T = int(info["levels"].split()[0]); kx = 111195.0 * math.cos(math.radians(lat0))
    mx, my = (lo - minlon) * kx * 4096 / T, (maxlat - la) * 111195.0 * 4096 / T
    tx, ty = int(mx // 4096), int(my // 4096); px, py = mx - tx * 4096, my - ty * 4096
    idx = open(f"{packdir}/l0.idx", "rb").read(); nx = int.from_bytes(idx[4:6], "little")
    o = lambda i: int.from_bytes(idx[8 + 4 * i:12 + 4 * i], "little")
    i = ty * nx + tx; b = open(f"{packdir}/l0.dat", "rb").read()[o(i):o(i + 1)]
    pos = [0]
    def rd():
        v = s = 0
        while True:
            c = b[pos[0]]; pos[0] += 1; v |= (c & 0x7F) << s; s += 7
            if not c & 0x80: return v
    def pts(n):
        out, x, y = [], 0, 0
        for _ in range(n):
            a, c = rd(), rd(); x += (a >> 1) ^ -(a & 1); y += (c >> 1) ^ -(c & 1); out.append((x, y))
        return out
    found = set()
    for _ in range(rd() if b else 0):
        c = b[pos[0]]; pos[0] += 1; k = CLASSES[c][1]
        if k == "L":
            p = pts(rd())
            for (x0, y0), (x1, y1) in zip(p, p[1:]):
                dx, dy = x1 - x0, y1 - y0; L2 = dx * dx + dy * dy or 1
                t = max(0, min(1, ((px - x0) * dx + (py - y0) * dy) / L2))
                if math.hypot(x0 + t * dx - px, y0 + t * dy - py) * T / 4096 < 30: found.add("line " + CLASSES[c][0])
        elif k == "A":
            inside = False
            for _ in range(rd()):
                r = pts(rd())
                for (x0, y0), (x1, y1) in zip(r, r[1:] + r[:1]):
                    if (y0 <= py) != (y1 <= py) and px < x0 + (x1 - x0) * (py - y0) / (y1 - y0): inside = not inside
            if inside: found.add("area " + CLASSES[c][0])
        else: pos[0] += 4; pos[0] += 1 + b[pos[0]]
    print(f"{la} {lo}: " + (", ".join(sorted(found)) or "nothing"))

def places_only(src, packdir):
    """The places file for a pack made before: the extract read again (all of it), only the places written."""
    import os, tempfile
    info = dict(l.split(" ", 1) for l in open(f"{packdir}/info", encoding="cp1252").read().splitlines() if " " in l)
    bounds = tuple(map(float, info["bbox"].split()))
    fd, tmp = tempfile.mkstemp(suffix=".pickle"); os.close(fd)
    try:
        extract(src, tmp)
        with open(tmp, "rb") as f: data = pickle.load(f)
    finally: os.unlink(tmp)
    n = write_places(f"{packdir}/places", data["places"], bounds)
    if n < 0: sys.exit(1)
    print(f"places: {n} in {os.path.getsize(f'{packdir}/places') / 1e3:.1f} KB", file=sys.stderr)

def places_list(packdir, kind=None):
    for k, la, lo, nm, tg in read_places(f"{packdir}/places"):
        if kind is None or KINDS[k] == kind: print(f"{KINDS[k]}|{la:.5f}|{lo:.5f}|{nm}|{tg}")

STANDIN = {45: 9, 50: 5, 51: 7, 52: 1, 53: 14, 55: 14, 56: 10, 57: 12, 60: 13, 61: 15, 62: 16, 63: 8, 64: 4}
def places_standin(packdir, out):
    """FOR TESTS ONLY, when the extract is not at hand: a stand-in places file from the place labels in the pack's finest
    tiles. It is not what "places" makes: no tags, no huts or springs, every amenity=shelter (bus stops too), supermarket
    and convenience both as supermarket, positions rounded to the tile grid. Do not ship it."""
    info = dict(l.split(" ", 1) for l in open(f"{packdir}/info", encoding="cp1252").read().splitlines() if " " in l)
    minlat, minlon, maxlat, maxlon = map(float, info["bbox"].split()); lat0 = float(info["lat0"])
    kx = 111195.0 * math.cos(math.radians(lat0)); T = int(info["levels"].split()[0])
    idx = open(f"{packdir}/l0.idx", "rb").read(); dat = open(f"{packdir}/l0.dat", "rb").read()
    nx, ny = int.from_bytes(idx[4:6], "little"), int.from_bytes(idx[6:8], "little")
    off = [int.from_bytes(idx[8 + 4 * i:12 + 4 * i], "little") for i in range(nx * ny + 1)]
    places = []
    for t in range(nx * ny):
        b = dat[off[t]:off[t + 1]]
        if not b: continue
        pos = [0]
        def rd():
            v = s = 0
            while True:
                c = b[pos[0]]; pos[0] += 1; v |= (c & 0x7F) << s; s += 7
                if not c & 0x80: return v
        for _ in range(rd()):
            c = b[pos[0]]; pos[0] += 1; k = CLASSES[c][1]
            if k == "L":
                for _ in range(2 * rd()): rd()
            elif k == "A":
                for _ in range(rd()):
                    for _ in range(2 * rd()): rd()
            else:
                x = b[pos[0]] | b[pos[0] + 1] << 8; y = b[pos[0] + 2] | b[pos[0] + 3] << 8; n = b[pos[0] + 4]
                nm = b[pos[0] + 5:pos[0] + 5 + n]; pos[0] += 5 + n
                if c in STANDIN:
                    mx = ((t % nx) * 4096 + x) * T / 4096; my = ((t // nx) * 4096 + y) * T / 4096
                    places.append((STANDIN[c], int((maxlat - my / 111195.0) * 1e7), int((minlon + mx / kx) * 1e7), nm, b""))
    n = write_places(out, places)
    print(f"places-standin: {n} (a STAND-IN from the tiles, for tests only) in {out}", file=sys.stderr)

def find(cache, word):
    with open(cache, "rb") as f: data = pickle.load(f)
    for c, k, parts, nm in data["feats"]:
        if word.lower() in nm.lower():
            p = parts[0][0]; print(CLASSES[c][0], nm, f"{p[0] / 1e7:.5f} {p[1] / 1e7:.5f}")

if __name__ == "__main__":
    a = sys.argv[1:]
    if len(a) >= 3 and a[0] == "extract": extract(a[1], a[2])
    elif len(a) >= 3 and a[0] == "build":
        opt = dict(zip(a[3::2], a[4::2]))
        build(a[1], a[2], opt.get("--name", "Map"), opt.get("--date", time.strftime("%Y-%m-%d")), opt.get("--source", "OpenStreetMap"))
    elif len(a) >= 3 and a[0] == "find": find(a[1], a[2])
    elif len(a) >= 3 and a[0] == "check": check(a[1], a[2])
    elif len(a) >= 4 and a[0] == "at": at(a[1], float(a[2]), float(a[3]))
    elif len(a) >= 3 and a[0] == "places": places_only(a[1], a[2])
    elif len(a) >= 2 and a[0] == "places-list": places_list(a[1], a[2] if len(a) > 2 else None)
    elif len(a) >= 3 and a[0] == "places-standin": places_standin(a[1], a[2])
    else: print(__doc__); sys.exit(2)
