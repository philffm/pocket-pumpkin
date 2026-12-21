// map.h: the Map view of Offgrid, included by offgrid.c (it uses its globals: the fix, the points, the target).
// The map comes from a pack made by tools/osmpack from an OpenStreetMap extract, in PALM/Offgrid/maps/<name>/:
//   info (text), l0/l1/l2.idx (u32 offsets per tile) and .dat (the tiles); the format is described in tools/osmpack/osmpack.py.
// Three levels: tiles of 400 m, 1600 m and 6400 m, each drawn 256 screen units wide. Tile-local coordinates are 0..4096,
// so a vertex is placed with a shift and an add; doubles only once per redraw, for the centre.
// Only the tiles on screen are read, with plain seeks; the last MCACHE tiles stay in memory.
// The look follows Ride (Velin): thin quiet streets, place labels as framed boxes with a short kind ("Wa", "WC", "Stn").
#define MAPS BASE "/maps"
#define MCACHE 12
#define MAXPACK 8
#define MAXHIT 64
#define MAXRP 1500   // points of one area, for the hatching

enum { B_MZOUT = 500, B_MZIN, B_MME, B_MPLACES, B_MREGION, B_MSAVE, B_MCLOSE, B_MDONE, B_MCAT = 520, B_MPACK = 560 };

typedef struct { UInt8 lvl; Int16 tx, ty; UInt8 *p; UInt32 len, used; } MTile;
static MTile mcache[MCACHE];
static UInt32 mclock;
static Boolean mapHave;           // a pack is loaded
static char mapPack[32], mapName[40], mapNote[80];
static double mapNorth, mapWest, mapKx;   // the pack's projection: metres = (lon - west) * kx, (north - lat) * 111195
static UInt16 mapT[3], mapNx[3], mapNy[3];
static UInt8 mapLvl = 1;
static Int32 mapCx = -1, mapCy = -1;      // the centre, decimetres east and south of the pack's corner
static Boolean mapFollow = true;          // the centre follows your position
static UInt32 mapHide;                    // categories switched off (bit = class - 50)
static UInt8 mapSheet;                    // 0 the map, 1 the places legend and filter, 2 the regions
static FileRef mapIdx = 0, mapDat = 0;
static Int8 mapFileLvl = -1;
static Int16 youSX = -999, youSY = -999, youSH = -1;   // where the marker was drawn
static UInt32 mapOut;                     // km you are outside the pack (0: inside)
static UInt32 mapMs, mapBytes;
static UInt16 mapTiles;
// the places drawn, for a tap
typedef struct { Coord x, y, w, h; UInt8 cls; char name[41]; Int32 mx, my; } MHit;
static MHit mhit[MAXHIT];
static UInt16 nmhit;
static Int16 mapSel = -1;
static MHit mapSelHit;
static char packs[MAXPACK][32], packLab[MAXPACK][48];
static UInt16 npacks;

static const char *const catShort[16] = { "Wa", "WC", "Roof", "Rep", "Pump", "Bike", "Shop", "Bak", "Cafe", "Stn", "Fuel", "Ph", "Hosp", "View", "Camp", "Chg" };
static const char *const catName[16] = { "Drinking water", "Toilets", "Shelter", "Bike repair stand", "Air pump", "Bike shop", "Supermarket",
                                         "Bakery", "Cafe", "Station", "Fuel", "Pharmacy", "Hospital", "Viewpoint", "Camp site", "E-bike charger" };
static const char *clsName(UInt8 c) {
  static const char *pl[6] = { "City", "Town", "District", "Village", "Quarter", "Peak" };
  if (c >= 50 && c < 66) return catName[c - 50];
  if (c >= 40 && c < 46) return pl[c - 40];
  return "";
}

// ------------------------------------------------------------------ the pack
static void mapClose(void) {
  UInt16 i;
  if (mapIdx) VFSFileClose(mapIdx);
  if (mapDat) VFSFileClose(mapDat);
  mapIdx = mapDat = 0; mapFileLvl = -1;
  for (i = 0; i < MCACHE; i++) { if (mcache[i].p) MemPtrFree(mcache[i].p); mcache[i].p = NULL; }
}
static void mapState(void) {   // PALM/Offgrid/map: the pack, level, centre, follow, hidden kinds
  char t[96];
  StrPrintF(t, "%s\n%d %ld %ld %d %lu\n", mapPack, mapLvl, mapCx, mapCy, mapFollow ? 1 : 0, mapHide);
  putAtomic("map", t);
}
static Boolean mapLoad(const char *pack) {
  char path[80], *d, *p, k[16], v[80];
  mapClose();
  mapHave = false;
  StrPrintF(path, MAPS "/%s/info", pack);
  if ((d = readMax(path, 4000)) == NULL) return false;
  StrCopy(mapPack, pack); StrCopy(mapName, pack); mapNote[0] = 0;
  mapT[0] = 400; mapT[1] = 1600; mapT[2] = 6400;
  for (p = d; *p; ) {
    UInt16 i = 0;
    while (*p && *p != ' ' && *p != '\n' && i < sizeof(k) - 1) k[i++] = *p++;
    k[i] = 0; i = 0;
    while (*p == ' ') p++;
    while (*p && *p != '\n' && *p != '\r' && i < sizeof(v) - 1) v[i++] = *p++;
    v[i] = 0;
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (!StrCompare(k, "name")) StrNCopy(mapName, v, sizeof(mapName) - 1), mapName[sizeof(mapName) - 1] = 0;
    else if (!StrCompare(k, "date")) StrCopy(mapNote, v);
    else if (!StrCompare(k, "bbox")) {   // minlat minlon maxlat maxlon
      char *q = v;
      Int16 n;
      for (n = 0; n < 4; n++) {
        double x = parseD(q);
        if (n == 1) mapWest = x;
        if (n == 2) mapNorth = x;
        while (*q && *q != ' ') q++;
        while (*q == ' ') q++;
      }
    } else if (!StrCompare(k, "lat0")) mapKx = 111195.0 * cosd(parseD(v));
    else if (!StrCompare(k, "levels")) { char *q = v; Int16 n; for (n = 0; n < 3 && *q; n++) { mapT[n] = (UInt16)StrAToI(q); while (*q && *q != ' ') q++; while (*q == ' ') q++; } }
    else if (!StrNCompare(k, "grid", 4) && k[4] >= '0' && k[4] <= '2') {
      Int16 n = k[4] - '0';
      mapNx[n] = (UInt16)StrAToI(v); { char *q = v; while (*q && *q != ' ') q++; mapNy[n] = (UInt16)StrAToI(q); }
    }
  }
  MemPtrFree(d);
  mapHave = mapKx > 0 && mapNx[0] && mapT[0];
  return mapHave;
}
static void mapFind(void) {   // the packs in PALM/Offgrid/maps
  FileRef dir;
  FileInfoType info;
  UInt32 it = vfsIteratorStart;
  char fn[40];
  npacks = 0;
  if (vol == 0xffff || VFSFileOpen(vol, MAPS, vfsModeRead, &dir) != errNone) return;
  info.nameP = fn; info.nameBufLen = sizeof(fn);
  while (it != vfsIteratorStop && npacks < MAXPACK && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
    char path[80];
    FileRef f;
    if (fn[0] == '.' || StrLen(fn) >= sizeof(packs[0])) continue;
    StrPrintF(path, MAPS "/%s/info", fn);
    if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) continue;
    VFSFileClose(f);
    StrCopy(packs[npacks], fn); StrCopy(packLab[npacks], fn);
    { char *d = readMax(path, 1000), *p, nm[40] = "", dt[16] = "";   // "Frankfurt am Main, 2026-12-20"
      for (p = d; p && *p; ) {
        char *e = p; UInt16 n;
        while (*e && *e != '\n') e++;
        n = (UInt16)(e - p);
        if (n > 5 && !StrNCompare(p, "name ", 5)) { n -= 5; if (n > 39) n = 39; MemMove(nm, p + 5, n); nm[n] = 0; }
        if (n > 5 && !StrNCompare(p, "date ", 5)) { n -= 5; if (n > 15) n = 15; MemMove(dt, p + 5, n); dt[n] = 0; }
        p = *e ? e + 1 : e;
      }
      if (d) MemPtrFree(d);
      if (nm[0]) StrPrintF(packLab[npacks], dt[0] ? "%s, %s" : "%s", nm, dt);
    }
    npacks++;
  }
  VFSFileClose(dir);
}
static void mapInit(void) {   // the pack and the view from last time, else the first pack found
  char *d = readAll(BASE "/map"), want[32] = "";
  if (d) {
    char *p = d;
    UInt16 i = 0;
    while (*p && *p != '\n' && i < sizeof(want) - 1) want[i++] = *p++;
    want[i] = 0;
    if (*p) p++;
    mapLvl = (UInt8)StrAToI(p); while (*p && *p != ' ') p++; if (*p) p++;
    mapCx = StrAToI(p); while (*p && *p != ' ') p++; if (*p) p++;
    mapCy = StrAToI(p); while (*p && *p != ' ') p++; if (*p) p++;
    mapFollow = StrAToI(p) != 0; while (*p && *p != ' ') p++; if (*p) p++;
    mapHide = (UInt32)StrAToI(p);
    if (mapLvl > 2) mapLvl = 1;
    MemPtrFree(d);
  }
  mapFind();
  if (!(want[0] && mapLoad(want)) && npacks) mapLoad(packs[0]);
}
static void toMap(double la, double lo, Int32 *x, Int32 *y) {   // decimetres in the pack
  *x = (Int32)((lo - mapWest) * mapKx * 10); *y = (Int32)((mapNorth - la) * 111195.0 * 10);
}
static void fromMap(Int32 x, Int32 y, double *la, double *lo) { *lo = mapWest + x / 10.0 / mapKx; *la = mapNorth - y / 10.0 / 111195.0; }

// one tile's bytes: from the cache, or read (NULL: no data there)
static MTile *mapTile(UInt8 lvl, Int16 tx, Int16 ty) {
  UInt16 i, old = 0;
  UInt8 off[8];
  UInt32 o0, o1, got = 0;
  char path[80];
  MTile *m;
  if (tx < 0 || ty < 0 || tx >= mapNx[lvl] || ty >= mapNy[lvl]) return NULL;
  for (i = 0; i < MCACHE; i++) if (mcache[i].p && mcache[i].lvl == lvl && mcache[i].tx == tx && mcache[i].ty == ty) { mcache[i].used = ++mclock; return &mcache[i]; }
  if (mapFileLvl != (Int8)lvl) {
    if (mapIdx) VFSFileClose(mapIdx);
    if (mapDat) VFSFileClose(mapDat);
    mapIdx = mapDat = 0;
    StrPrintF(path, MAPS "/%s/l%d.idx", mapPack, lvl);
    if (VFSFileOpen(vol, path, vfsModeRead, &mapIdx) != errNone) { mapIdx = 0; return NULL; }
    StrPrintF(path, MAPS "/%s/l%d.dat", mapPack, lvl);
    if (VFSFileOpen(vol, path, vfsModeRead, &mapDat) != errNone) { VFSFileClose(mapIdx); mapIdx = mapDat = 0; return NULL; }
    mapFileLvl = (Int8)lvl;
  }
  if (VFSFileSeek(mapIdx, vfsOriginBeginning, 8 + 4 * ((Int32)ty * mapNx[lvl] + tx)) != errNone) return NULL;
  if (VFSFileRead(mapIdx, 8, off, &got) != errNone || got != 8) return NULL;
  o0 = off[0] | ((UInt32)off[1] << 8) | ((UInt32)off[2] << 16) | ((UInt32)off[3] << 24);
  o1 = off[4] | ((UInt32)off[5] << 8) | ((UInt32)off[6] << 16) | ((UInt32)off[7] << 24);
  if (o1 <= o0 || o1 - o0 > 400000UL) return NULL;
  for (i = 1; i < MCACHE; i++) if (!mcache[i].p || (mcache[old].p && mcache[i].used < mcache[old].used)) old = i;
  m = &mcache[old];
  if (m->p) MemPtrFree(m->p);
  m->p = MemPtrNew(o1 - o0);
  if (!m->p) return NULL;
  VFSFileSeek(mapDat, vfsOriginBeginning, o0);
  if (VFSFileRead(mapDat, o1 - o0, m->p, &got) != errNone || got != o1 - o0) { MemPtrFree(m->p); m->p = NULL; return NULL; }
  m->lvl = lvl; m->tx = tx; m->ty = ty; m->len = o1 - o0; m->used = ++mclock;
  mapBytes += m->len;
  return m;
}

// ------------------------------------------------------------------ drawing
static Coord mL, mT, mR, mB;   // the map on screen
static UInt32 rd(UInt8 **p) { UInt32 v = 0; UInt16 s = 0; UInt8 b; do { b = *(*p)++; v |= (UInt32)(b & 0x7F) << s; s += 7; } while (b & 0x80 && s < 32); return v; }
static Int32 rdz(UInt8 **p) { UInt32 v = rd(p); return (Int32)(v >> 1) ^ -(Int32)(v & 1); }

static UInt16 dashPos;
static Boolean dashWhite;   // the dashes in white (the rail's core)
static void dline(Coord x0, Coord y0, Coord x1, Coord y1, UInt8 on, UInt8 off) {   // a dashed line, the pattern carried on
  Int32 dx = x1 - x0, dy = y1 - y0, n = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy), i, s = -1;
  if (!n) return;
  for (i = 0; i <= n; i++) {
    Boolean ink = (dashPos++ % (on + off)) < on;
    if (ink && s < 0) s = i;
    if ((!ink || i == n) && s >= 0) {
      Int32 e = ink ? i : i - 1;
      if (dashWhite) WinEraseLine(x0 + (Coord)(dx * s / n), y0 + (Coord)(dy * s / n), x0 + (Coord)(dx * e / n), y0 + (Coord)(dy * e / n));
      else WinDrawLine(x0 + (Coord)(dx * s / n), y0 + (Coord)(dy * s / n), x0 + (Coord)(dx * e / n), y0 + (Coord)(dy * e / n));
      s = -1;
    }
  }
}
static void tline(Coord x0, Coord y0, Coord x1, Coord y1, Int16 w, Boolean black) {   // w wide: lines side by side
  Int16 k, a = -(w - 1) / 2;
  Boolean flat = (x1 - x0 < 0 ? x0 - x1 : x1 - x0) >= (y1 - y0 < 0 ? y0 - y1 : y1 - y0);
  for (k = 0; k < w; k++) {
    Int16 o = a + k;
    if (black) { if (flat) WinDrawLine(x0, y0 + o, x1, y1 + o); else WinDrawLine(x0 + o, y0, x1 + o, y1); }
    else { if (flat) WinEraseLine(x0, y0 + o, x1, y1 + o); else WinEraseLine(x0 + o, y0, x1 + o, y1); }
  }
  if (w >= 3) { kFill(x1 - w / 2, y1 - w / 2, w, w, black); }
}
// line style per class at a level: width, white core, dash on/off (0: solid)
static void lstyle(UInt8 c, UInt8 lvl, Int16 *w, Int16 *core, UInt8 *on, UInt8 *off) {
  *core = 0; *on = 0; *off = 0;
  switch (c) {
  case 21: *w = lvl ? 5 : 8; *core = lvl ? 1 : 4; break;       // motorway: a double line
  case 20: *w = lvl ? 4 : 7; *core = lvl ? 0 : 3; break;
  case 19: *w = lvl ? 3 : 6; *core = lvl ? 0 : 2; break;
  case 18: *w = lvl == 2 ? 1 : lvl ? 2 : 5; break;
  case 17: *w = lvl ? 2 : 4; break;
  case 16: *w = lvl ? 1 : 2; break;
  case 15: case 14: *w = 1; break;
  case 13: *w = 2; *on = 6; *off = 3; break;        // cycleway
  case 12: *w = 1; *on = 5; *off = 4; break;        // track
  case 11: *w = 2; *on = 1; *off = 2; break;        // steps
  case 10: *w = 1; *on = 2; *off = 3; break;        // path
  case 25: *w = 1; break;                           // stream
  case 26: *w = lvl == 2 ? 2 : lvl ? 3 : 5; break;  // river: its line, where the extract has no water area
  case 30: *w = 1; *on = 3; *off = 3; break;        // tram
  case 31: *w = lvl == 2 ? 2 : 3; *core = lvl == 2 ? 0 : 1; break;   // rail: white dashes in a black line
  default: *w = 1;
  }
}
static Int16 rx[MAXRP], ry[MAXRP];
static UInt16 rstart[33];
static void hatch(UInt16 n, UInt16 nr, UInt8 c) {   // water: lines every 4 rows; forest: dots
  Int16 y0 = 32000, y1 = -32000, y, step = c == 3 ? 4 : 8;
  UInt16 i;
  for (i = 0; i < n; i++) { if (ry[i] < y0) y0 = ry[i]; if (ry[i] > y1) y1 = ry[i]; }
  if (y0 < mT) y0 = mT;
  if (y1 > mB) y1 = mB;
  y0 = (Int16)((y0 + step - 1) / step * step);
  for (y = y0; y <= y1; y += step) {
    Int16 xs[48];
    UInt16 nx = 0, r, j, k;
    for (r = 0; r < nr; r++) {
      UInt16 s = rstart[r], e = rstart[r + 1], a, b;
      for (a = e - 1, b = s; b < e; a = b++) {
        Int32 ay = ry[a], by = ry[b];
        if ((ay <= y) != (by <= y) && nx < 48) xs[nx++] = (Int16)(rx[a] + (Int32)(rx[b] - rx[a]) * (y - ay) / (by - ay));
      }
    }
    for (j = 1; j < nx; j++) { Int16 v = xs[j]; for (k = j; k && xs[k - 1] > v; k--) xs[k] = xs[k - 1]; xs[k] = v; }
    for (j = 0; j + 1 < nx; j += 2) {
      Int16 a = xs[j] < mL ? mL : xs[j], b = xs[j + 1] > mR ? mR : xs[j + 1];
      if (b <= a) continue;
      if (c == 3) WinDrawLine(a, y, b, y);
      else { Int16 x = (Int16)((a + 7) / 8 * 8) + ((y / 8) % 2 ? 4 : 0); for (; x < b; x += 8) WinDrawPixel(x, y); }
    }
  }
}
static Boolean boxFree(Coord x, Coord y, Coord w, Coord h) {
  UInt16 i;
  for (i = 0; i < nmhit; i++) if (x < mhit[i].x + mhit[i].w && mhit[i].x < x + w && y < mhit[i].y + mhit[i].h && mhit[i].y < y + h) return false;
  return true;
}
static void label(const char *s, Coord cx, Coord cy, FontID f, UInt8 cls, Int32 mx, Int32 my) {   // centred, on a white box
  Coord w = kTextW(s, f) + 8, h = f == boldFont ? 24 : 22, x = cx - w / 2, y = cy - h / 2;
  if (!boxFree(x, y, w, h) || x < mL || x + w > mR || y < mT || y + h > mB) return;
  kFill(x, y, w, h, false);
  if (cls >= 50) kFrame(x, y, w, h, 2);
  kText(s, x + 4, y + (h - 20) / 2 + 1, f, false);
  if (nmhit < MAXHIT) { MHit *m = &mhit[nmhit++]; m->x = x; m->y = y; m->w = w; m->h = h; m->cls = cls; StrNCopy(m->name, s, 40); m->name[40] = 0; m->mx = mx; m->my = my; }
}
// one tile, one layer: 0 areas, 1 lines, 2 places
static void drawTile(MTile *m, Int32 bx, Int32 by, UInt8 layer, Int32 mx0, Int32 my0) {
  UInt8 *p = m->p, *end = m->p + m->len;
  UInt32 n = rd(&p), k;
  UInt8 lvl = m->lvl;
  for (k = 0; k < n && p < end; k++) {
    UInt8 c = *p++;
    UInt8 lay = c < 10 ? 0 : c < 40 ? 1 : 2;
    if (c < 10) {   // area
      UInt32 nr = rd(&p), r, i, np = 0;
      Boolean keep = lay == layer;
      for (r = 0; r < nr; r++) {
        UInt32 cnt = rd(&p);
        Int32 x = 0, y = 0, fx = 0, fy = 0, px = 0, py = 0;
        if (keep && r < 32) rstart[r] = (UInt16)np;
        for (i = 0; i < cnt; i++) {
          x += rdz(&p); y += rdz(&p);
          if (!keep) continue;
          if (np < MAXRP) { rx[np] = (Int16)(bx + (x >> 4)); ry[np] = (Int16)(by + (y >> 4)); np++; }
          if (i == 0) { fx = x; fy = y; }
          else if (!((x == px && (x == 0 || x == 4096)) || (y == py && (y == 0 || y == 4096)))) {   // not along the tile's edge
            if (c == 2) dline((Coord)(bx + (px >> 4)), (Coord)(by + (py >> 4)), (Coord)(bx + (x >> 4)), (Coord)(by + (y >> 4)), 2, 3);
            else WinDrawLine((Coord)(bx + (px >> 4)), (Coord)(by + (py >> 4)), (Coord)(bx + (x >> 4)), (Coord)(by + (y >> 4)));
          }
          px = x; py = y;
        }
        if (keep && cnt > 2 && !((fx == px && (fx == 0 || fx == 4096)) || (fy == py && (fy == 0 || fy == 4096)))) {
          if (c == 2) dline((Coord)(bx + (px >> 4)), (Coord)(by + (py >> 4)), (Coord)(bx + (fx >> 4)), (Coord)(by + (fy >> 4)), 2, 3);
          else WinDrawLine((Coord)(bx + (px >> 4)), (Coord)(by + (py >> 4)), (Coord)(bx + (fx >> 4)), (Coord)(by + (fy >> 4)));
        }
      }
      if (keep && c != 2 && np < MAXRP && nr <= 32) { rstart[nr > 32 ? 32 : nr] = (UInt16)np; hatch((UInt16)np, (UInt16)(nr > 32 ? 32 : nr), c); }
    } else if (c < 40) {   // line
      UInt32 cnt = rd(&p), i;
      Int32 x = 0, y = 0, px = 0, py = 0;
      Int16 w, core;
      UInt8 on, off;
      lstyle(c, lvl, &w, &core, &on, &off);
      dashPos = 0;
      for (i = 0; i < cnt; i++) {
        x += rdz(&p); y += rdz(&p);
        if (lay == layer && i) {
          Coord ax = (Coord)(bx + (px >> 4)), ay = (Coord)(by + (py >> 4)), cx2 = (Coord)(bx + (x >> 4)), cy2 = (Coord)(by + (y >> 4));
          if (on) {   // dashed, w wide: the same dashes side by side
            Boolean flat = (cx2 - ax < 0 ? ax - cx2 : cx2 - ax) >= (cy2 - ay < 0 ? ay - cy2 : cy2 - ay);
            UInt16 d = dashPos;
            Int16 o;
            for (o = 0; o < w; o++) { dashPos = d; dline(ax + (flat ? 0 : o), ay + (flat ? o : 0), cx2 + (flat ? 0 : o), cy2 + (flat ? o : 0), on, off); }
          }
          else tline(ax, ay, cx2, cy2, w, true);
        }
        px = x; py = y;
      }
    } else {   // place
      Int32 x = p[0] | (p[1] << 8), y = p[2] | (p[3] << 8);
      UInt8 nl = p[4];
      char nm[41];
      p += 5;
      StrNCopy(nm, (const char *)p, nl > 40 ? 40 : nl); nm[nl > 40 ? 40 : nl] = 0;
      p += nl;
      if (lay != layer) continue;
      {
        Coord sx = (Coord)(bx + (x >> 4)), sy = (Coord)(by + (y >> 4));
        Int32 gx = mx0 + x * mapT[lvl] * 10 / 4096, gy = my0 + y * mapT[lvl] * 10 / 4096;
        if (c >= 50) { if (!(mapHide & (1UL << (c - 50)))) label(catShort[c - 50], sx, sy, stdFont, c, gx, gy); if (nmhit && mhit[nmhit - 1].cls == c && mhit[nmhit - 1].mx == gx) StrCopy(mhit[nmhit - 1].name, nm[0] ? nm : catName[c - 50]); }
        else if (c == 45) { if (nm[0]) { kFill(sx - 5, sy - 2, 10, 4, true); label(nm, sx, sy - 16, stdFont, c, gx, gy); } }
        else if (nm[0]) label(nm, sx, sy, c <= 41 ? boldFont : stdFont, c, gx, gy);
      }
    }
  }
}
// the white cores of double lines and rail, over the lines of the tile
static void drawCores(MTile *m, Int32 bx, Int32 by) {
  UInt8 *p = m->p, *end = m->p + m->len;
  UInt32 n = rd(&p), k;
  for (k = 0; k < n && p < end; k++) {
    UInt8 c = *p++;
    if (c < 10) { UInt32 nr = rd(&p), r, i; for (r = 0; r < nr; r++) { UInt32 cnt = rd(&p); for (i = 0; i < cnt; i++) { rd(&p); rd(&p); } } }
    else if (c < 40) {
      UInt32 cnt = rd(&p), i;
      Int32 x = 0, y = 0, px = 0, py = 0;
      Int16 w, core;
      UInt8 on, off;
      lstyle(c, m->lvl, &w, &core, &on, &off);
      dashPos = 0;
      for (i = 0; i < cnt; i++) {
        x += rdz(&p); y += rdz(&p);
        if (core && i) {
          Coord ax = (Coord)(bx + (px >> 4)), ay = (Coord)(by + (py >> 4)), cx2 = (Coord)(bx + (x >> 4)), cy2 = (Coord)(by + (y >> 4));
          if (c == 31) { dashWhite = true; dline(ax, ay, cx2, cy2, 5, 5); dashWhite = false; }
          else tline(ax, ay, cx2, cy2, core, false);
        }
        px = x; py = y;
      }
    } else p += 5 + p[4];
  }
}
static void disc_(Coord cx, Coord cy, Coord r, Boolean black) {   // a filled disc, row by row (as Ride)
  Coord dy;
  for (dy = -r; dy <= r; dy++) { Coord hw = 0; while ((hw + 1) * (hw + 1) + dy * dy <= r * r) hw++; kFill(cx - hw, cy + dy, 2 * hw + 1, 1, black); }
}
static void youMarkAt(Coord x, Coord y, Int16 hd) {   // you: a black disc with a white edge, the heading as a wedge
  disc_(x, y, 13, false); disc_(x, y, 10, true); disc_(x, y, 3, false);
  if (hd >= 0) { double s = sind(hd), c = cosd(hd); Coord tx = x + (Coord)(s * 24), ty = y - (Coord)(c * 24); tline(x + (Coord)(s * 10), y - (Coord)(c * 10), tx, ty, 3, true); }
}
static void drawMapArea(void) {
  RectangleType clip, old;
  Int32 T = mapT[mapLvl], cgx, cgy, bx0, by0;
  Int16 tx, ty, tx0, tx1, ty0, ty1;
  UInt8 layer;
  UInt32 t0 = TimGetTicks();
  mL = 0; mT = KTITLE; mR = W; mB = H - 66;
  nmhit = 0; mapBytes = 0; mapTiles = 0;
  mapOut = 0;
  if (fix || lastHave) {   // you, outside the pack: the pack's middle, and how far away you are
    Int32 x, y, wx = (Int32)mapNx[0] * mapT[0] * 10, wy = (Int32)mapNy[0] * mapT[0] * 10;
    toMap(fix ? lat : lastLat, fix ? lon : lastLon, &x, &y);
    if (x < 0 || y < 0 || x > wx || y > wy) {
      Int32 dx = x < 0 ? -x : x > wx ? x - wx : 0, dy = y < 0 ? -y : y > wy ? y - wy : 0;
      mapOut = (UInt32)(dx > dy ? dx + dy / 2 : dy + dx / 2) / 10000 + 1;   // km, roughly
    }
    else if (mapFollow) { mapCx = x; mapCy = y; }
  }
  if ((mapCx < 0 && mapCy < 0) || (mapOut && mapFollow)) { mapCx = (Int32)mapNx[0] * mapT[0] * 5; mapCy = (Int32)mapNy[0] * mapT[0] * 5; }
  cgx = mapCx * 256 / (T * 10); cgy = mapCy * 256 / (T * 10);   // the centre in screen units of this level
  bx0 = (mL + mR) / 2 - cgx; by0 = (mT + mB) / 2 - cgy;           // where the pack's corner is on screen
  tx0 = (Int16)((mL - bx0) >> 8); tx1 = (Int16)((mR - bx0) >> 8); ty0 = (Int16)((mT - by0) >> 8); ty1 = (Int16)((mB - by0) >> 8);
  if (mL - bx0 < 0) tx0 = (Int16)(-((bx0 - mL + 255) >> 8));
  if (mT - by0 < 0) ty0 = (Int16)(-((by0 - mT + 255) >> 8));
  { Int32 x, y; Int16 i;   // keep the labels off you, your points and the scale bar: boxes no label may cover
    MHit *m;
    if (fix || lastHave) { toMap(fix ? lat : lastLat, fix ? lon : lastLon, &x, &y); m = &mhit[nmhit++]; m->x = (Coord)(bx0 + x * 256 / (T * 10)) - 16; m->y = (Coord)(by0 + y * 256 / (T * 10)) - 16; m->w = m->h = 32; m->cls = 0; }
    for (i = 0; i < npts && nmhit < MAXHIT - 2; i++) { toMap(pts[i].lat, pts[i].lon, &x, &y); m = &mhit[nmhit++]; m->x = (Coord)(bx0 + x * 256 / (T * 10)) - 12; m->y = (Coord)(by0 + y * 256 / (T * 10)) - 12; m->w = m->h = 24; m->cls = 0; }
    m = &mhit[nmhit++]; m->x = W - 150; m->y = mB - 28; m->w = 150; m->h = 28; m->cls = 0;
    if (mapOut) { m = &mhit[nmhit++]; m->x = 0; m->y = mT; m->w = W; m->h = 28; m->cls = 0; }
  }
  WinGetClip(&old);
  RctSetRectangle(&clip, mL, mT, mR - mL, mB - mT);
  WinSetClip(&clip);
  kFill(mL, mT, mR - mL, mB - mT, false);
  for (layer = 0; layer < 3; layer++) {
    for (ty = ty0; ty <= ty1; ty++) for (tx = tx0; tx <= tx1; tx++) {
      MTile *m = mapTile(mapLvl, tx, ty);
      if (!m) continue;
      if (layer == 0) mapTiles++;
      drawTile(m, bx0 + (Int32)tx * 256, by0 + (Int32)ty * 256, layer, (Int32)tx * T * 10, (Int32)ty * T * 10);
      if (layer == 1) drawCores(m, bx0 + (Int32)tx * 256, by0 + (Int32)ty * 256);
    }
  }
  { Int16 i;   // your points, the target with a ring
    for (i = 0; i < npts; i++) {
      Int32 x, y;
      Coord sx, sy;
      toMap(pts[i].lat, pts[i].lon, &x, &y);
      sx = (Coord)(bx0 + x * 256 / (T * 10)); sy = (Coord)(by0 + y * 256 / (T * 10));
      if (sx < mL - 20 || sx > mR + 20 || sy < mT - 20 || sy > mB + 20) continue;
      kFill(sx - 7, sy - 7, 14, 14, false); kFill(sx - 5, sy - 5, 10, 10, true);
      if (i == target) kFrame(sx - 11, sy - 11, 22, 22, 3);
      if (mapLvl == 0 || i == target) { Coord w = kTextW(pts[i].name, boldFont); if (boxFree(sx + 13, sy - 11, w, 22)) { kFill(sx + 12, sy - 11, w + 4, 22, false); kText(pts[i].name, sx + 14, sy - 10, boldFont, false); } }
    }
  }
  youSX = youSY = -999;
  if (fix || lastHave) {
    Int32 x, y;
    toMap(fix ? lat : lastLat, fix ? lon : lastLon, &x, &y);
    youSX = (Coord)(bx0 + x * 256 / (T * 10)); youSY = (Coord)(by0 + y * 256 / (T * 10)); youSH = heading;
    if (youSX > mL - 20 && youSX < mR + 20 && youSY > mT - 20 && youSY < mB + 20) youMarkAt(youSX, youSY, fix ? heading : -1);
  }
  if (mapOut) {
    char t[64];
    StrPrintF(t, "You are about %lu km outside this map.", mapOut);
    kFill(mL, mT, mR - mL, 26, false); kFill(mL, mT + 26, mR - mL, 2, true);
    kText(t, 8, mT + 3, stdFont, false);
  }
  WinSetClip(&old);
  mapMs = (TimGetTicks() - t0) * 1000 / SysTicksPerSecond();
  { FileRef f; if (VFSFileOpen(vol, BASE "/mapdebug", vfsModeRead, &f) == errNone) {   // a test: how long the redraw took
      char t[64]; VFSFileClose(f); StrPrintF(t, "level %d: %lu ms, %u tiles, %lu bytes read\n", mapLvl, mapMs, mapTiles, mapBytes); putAtomic("mapstat", t); } }
}
static void scaleBar(Coord y) {   // a bar of a round distance, and the credit
  static const UInt16 nice[] = { 20, 50, 100, 200, 500, 1000, 2000, 5000, 10000 };
  Int32 T = mapT[mapLvl];
  UInt16 i, m = nice[0];
  Coord w, tw, by = mB - 26, bx;
  char t[16];
  for (i = 0; i < 9; i++) if ((Int32)nice[i] * 256 / T <= 120) m = nice[i];
  w = (Coord)((Int32)m * 256 / T);
  if (m >= 1000) StrPrintF(t, "%u km", m / 1000); else StrPrintF(t, "%u m", m);
  tw = kTextW(t, stdFont); bx = W - 12 - w;   // the bar in the map's corner, on white
  kText("\xA9 OpenStreetMap contributors", 8, y, stdFont, false);
  kFill(bx - tw - 10, by - 2, w + tw + 18, 26, false);
  kFill(bx, by + 14, w, 3, true); kFill(bx, by + 8, 2, 9, true); kFill(W - 14, by + 8, 2, 9, true);
  kText(t, bx - tw - 4, by, stdFont, false);
}
static void drawMapSheet(void) {
  KButton *b;
  Coord y = KTITLE + 10;
  UInt16 i;
  if (mapSheet == 1) {   // the legend: tap to show or hide a kind
    Coord bw = (W - 24 - KGAP) / 2;
    kText("Show on the map (tap to switch)", 12, y, boldFont, false); y += 30;
    for (i = 0; i < 16; i++) {
      static char lab[16][24];
      StrPrintF(lab[i], "%s  %s", catShort[i], catName[i]);
      b = kAdd((UInt16)(B_MCAT + i), lab[i], 12 + (i % 2) * (bw + KGAP), y + (i / 2) * 40, bw, 36);
      b->inv = !(mapHide & (1UL << i));
      kDrawButton(b, stdFont);
    }
    y += 8 * 40 + 6;
  } else {   // the regions
    kText("Map region", 12, y, boldFont, false); y += 30;
    mapFind();
    if (!npacks) { y = wrap("No map yet. Put a map pack into PALM/Offgrid/maps/<name>/ (made with tools/osmpack from an OpenStreetMap extract).", 12, y, W - 24, stdFont) + 10; }
    for (i = 0; i < npacks; i++) {
      b = kAdd((UInt16)(B_MPACK + i), packLab[i], 12, y, W - 24, 40); b->inv = mapHave && !StrCompare(packs[i], mapPack); kDrawButton(b, boldFont); y += 46;
    }
  }
  b = kAdd(B_MDONE, "Done", 12, H - 42, 120, 34); kDrawButton(b, boldFont);
}
static void drawMapInfo(void) {   // the place you tapped, over the bottom of the map
  char t[80];
  Coord y = mB - 104;
  KButton *b;
  Int32 x0, y0;
  kFill(0, y - 4, W, 108, true); kFill(0, y - 2, W, 106, false);
  kText(mapSelHit.name, 12, y + 2, boldFont, false);
  StrCopy(t, clsName(mapSelHit.cls));
  if (fix || lastHave) {
    double d; Int16 br; double la, lo; char u[16];
    fromMap(mapSelHit.mx, mapSelHit.my, &la, &lo);
    leg(fix ? lat : lastLat, fix ? lon : lastLon, la, lo, &d, &br); fmtDist(d, u);
    StrPrintF(t + StrLen(t), ", %s %s", u, compassWord(br));
  }
  (void)x0; (void)y0;
  kText(t, 12, y + 28, stdFont, false);
  b = kAdd(B_MSAVE, "Save as point", 12, y + 56, 170, 40); kDrawButton(b, boldFont);
  b = kAdd(B_MCLOSE, "Close", W - 132, y + 56, 120, 40); kDrawButton(b, boldFont);
}
static void drawMap(void) {
  KButton *b;
  Coord bw = (W - 24 - 4 * 6) / 5, x = 12;
  static const char *lab[5] = { "-", "+", "Me", "Places", "Region" };
  UInt16 i;
  if (mapSheet) { drawMapSheet(); return; }
  if (!mapHave) {
    Coord y = wrap("No map yet. Put a map pack into PALM/Offgrid/maps/<name>/. tools/osmpack makes one from an OpenStreetMap extract.", 12, KTITLE + 14, W - 24, stdFont);
    (void)y;
  } else {
    drawMapArea();
    scaleBar(H - 64);
  }
  for (i = 0; i < 5; i++, x += bw + 6) {
    b = kAdd((UInt16)(B_MZOUT + i), lab[i], x, H - 42, bw, 36);
    b->off = !mapHave && i < 4;
    if (i == 0) b->off = !mapHave || mapLvl == 2;
    if (i == 1) b->off = !mapHave || mapLvl == 0;
    if (i == 2) b->inv = mapFollow && mapHave;
    kDrawButton(b, boldFont);
  }
  if (mapHave && mapSel >= 0) drawMapInfo();
}
// a tap on the map: a place (its name), else a drag moves the map
static Boolean mapPen(Coord x, Coord y) {
  EventType e;
  Coord px = x, py = y;
  Boolean down = true;
  UInt16 i;
  if (!mapHave || mapSheet || x < mL || x >= mR || y < mT || y >= mB) return false;
  if (mapSel >= 0 && y >= mB - 108) return false;   // the info panel's buttons
  while (down) {
    EvtGetEvent(&e, 20);
    if (e.eType == penUpEvent) { px = e.screenX; py = e.screenY; down = false; }
    else if (e.eType == penMoveEvent) { px = e.screenX; py = e.screenY; }
    else if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); return true; }
  }
  if ((px - x) * (px - x) + (py - y) * (py - y) > 64) {   // dragged: the map follows the pen
    Int32 T = mapT[mapLvl];
    mapCx -= (Int32)(px - x) * T * 10 / 256; mapCy -= (Int32)(py - y) * T * 10 / 256;
    mapFollow = false; mapSel = -1;
    mapState(); draw();
    return true;
  }
  for (i = 0; i < nmhit; i++) {
    MHit *m = &mhit[i];
    if (x >= m->x - 6 && x < m->x + m->w + 6 && y >= m->y - 6 && y < m->y + m->h + 6 && m->cls >= 45) { mapSelHit = *m; mapSel = (Int16)i; draw(); return true; }
  }
  if (mapSel >= 0) { mapSel = -1; draw(); }
  return true;
}
static void mapSavePoint(void) {
  Point *p;
  double la, lo;
  if (npts >= MAXP) { kCustomAlert(InfoAlert, "24 points at most: delete one in Points first.", NULL, NULL); return; }
  fromMap(mapSelHit.mx, mapSelHit.my, &la, &lo);
  p = &pts[npts];
  StrNCopy(p->name, mapSelHit.name, sizeof(p->name) - 1); p->name[sizeof(p->name) - 1] = 0;
  { UInt16 i; for (i = 0; p->name[i]; i++) if (p->name[i] == '|') p->name[i] = ' '; }
  p->lat = la; p->lon = lo; p->alt = 0;
  npts++;
  savePoints();
  mapSel = -1;
}
static Boolean mapButton(UInt16 id) {
  if (id == B_MZOUT && mapLvl < 2) { mapLvl++; mapSel = -1; }
  else if (id == B_MZIN && mapLvl > 0) { mapLvl--; mapSel = -1; }
  else if (id == B_MME) { mapFollow = true; mapSel = -1; }
  else if (id == B_MPLACES) mapSheet = 1;
  else if (id == B_MREGION) mapSheet = 2;
  else if (id == B_MDONE) mapSheet = 0;
  else if (id == B_MSAVE) mapSavePoint();
  else if (id == B_MCLOSE) mapSel = -1;
  else if (id >= B_MCAT && id < B_MCAT + 16) mapHide ^= 1UL << (id - B_MCAT);
  else if (id >= B_MPACK && id < B_MPACK + MAXPACK) { if (mapLoad(packs[id - B_MPACK])) { mapCx = mapCy = -1; mapSheet = 0; } }
  else return false;
  mapState();
  draw();
  return true;
}
// with the map open: redraw for a new position only when the marker moved enough to see
static Boolean mapMoved(void) {
  Int32 x, y, T = mapT[mapLvl];
  Coord sx, sy;
  if (!mapHave || mapSheet || !(fix || lastHave)) return false;
  toMap(fix ? lat : lastLat, fix ? lon : lastLon, &x, &y);
  { Int16 dh = heading - youSH;   // the heading: only a turn of 20 degrees or more is worth an e-ink redraw
    if (dh < 0) dh = -dh;
    if (dh > 180) dh = 360 - dh;
    if ((heading < 0) != (youSH < 0) || dh >= 20) return true; }
  if (mapFollow && !mapOut) { Int32 dx = (x - mapCx) * 256 / (T * 10), dy = (y - mapCy) * 256 / (T * 10); return dx * dx + dy * dy > 30 * 30; }
  sx = (Coord)((mL + mR) / 2 + (x - mapCx) * 256 / (T * 10)); sy = (Coord)((mT + mB) / 2 + (y - mapCy) * 256 / (T * 10));
  return (sx - youSX) * (sx - youSX) + (sy - youSY) * (sy - youSY) > 100;
}
