// map.h: the offline map, shared by Offgrid (its Map view, apps/Offgrid/map.h) and Mesh (where the nodes are).
// The map comes from a pack made by tools/osmpack from an OpenStreetMap extract, in PALM/Offgrid/maps/<name>/:
//   info (text), l0/l1/l2.idx (u32 offsets per tile) and .dat (the tiles); the format is described in tools/osmpack/osmpack.py.
// Three levels: tiles of 400 m, 1600 m and 6400 m, each drawn 256 screen units wide. Tile-local coordinates are 0..4096,
// so a vertex is placed with a shift and an add; doubles only once per redraw, for the centre.
// Only the tiles on screen are read, with plain seeks; the last MCACHE tiles stay in memory.
// The look follows Ride (Velin): thin quiet streets, place labels as framed boxes with a short kind ("Wa", "WC", "Stn").
// The app includes kui.h first and has "static UInt16 vol" (the card). It sets mL, mT, mR, mB (the map on screen), mapLvl and
// the centre (mapCx, mapCy), then: mapBegin(), its own boxes no label may cover (mapAvoid), mapDrawTiles() inside a clip,
// its own marks on top (mapSX/mapSY place them), and scaleBar() with the credit.
#ifndef KMAP_H
#define KMAP_H
#define MAPS "/PALM/Offgrid/maps"
#define MCACHE 12
#define MAXPACK 8
#define MAXHIT 320   // labels, and the boxes they keep off (Offgrid's place symbols)
#define MAXRP 1500   // points of one area, for the hatching

typedef struct { UInt8 lvl; Int16 tx, ty; UInt8 *p; UInt32 len, used; } MTile;
static MTile mcache[MCACHE];
static UInt32 mclock;
static Boolean mapHave;           // a pack is loaded
static char mapPack[32], mapName[40], mapNote[80];
static double mapNorth, mapWest, mapKx;   // the pack's projection: metres = (lon - west) * kx, (north - lat) * 111195
static UInt16 mapT[3], mapNx[3], mapNy[3];
static UInt8 mapLvl = 1;
static Int32 mapCx = -1, mapCy = -1;      // the centre, decimetres east and south of the pack's corner
static UInt32 mapHide;                    // categories switched off (bit = class - 50)
static UInt32 mapOwn;                     // place classes the app draws itself (bit = class - 40): not drawn from the tiles
static FileRef mapIdx = 0, mapDat = 0;
static Int8 mapFileLvl = -1;
static UInt32 mapBytes;
static UInt16 mapTiles;
static Int32 mapBx0, mapBy0;              // where the pack's corner is on screen (mapBegin)
// the places drawn, for a tap (and the boxes no label may cover: cls 0)
typedef struct { Coord x, y, w, h; UInt8 cls; char name[41]; Int32 mx, my; } MHit;
static MHit mhit[MAXHIT];
static UInt16 nmhit;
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

// ------------------------------------------------------------------ small helpers (no libm; the apps have their own names)
static double mapAbs(double x) { return x < 0 ? -x : x; }
static double mapCosd(double d) {   // degrees
  double x, x2;
  Boolean neg = false;
  d = mapAbs(d);
  while (d >= 360) d -= 360;
  if (d > 180) d = 360 - d;
  if (d > 90) { d = 180 - d; neg = true; }
  x = d * (3.14159265358979 / 180); x2 = x * x;
  x = 1 - x2 / 2 + x2 * x2 / 24 - x2 * x2 * x2 / 720 + x2 * x2 * x2 * x2 / 40320;
  return neg ? -x : x;
}
static double mapParseD(const char *s) {   // -12.3456
  double v = 0, f = 0.1;
  Boolean neg = false;
  while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
  if (*s == '+') s++;
  if (*s == '-') { neg = true; s++; }
  while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
  if (*s == '.') { s++; while (*s >= '0' && *s <= '9') { v += (*s++ - '0') * f; f /= 10; } }
  return neg ? -v : v;
}
static char *mapReadMax(const char *path, UInt32 max) {   // NULL: missing, unreadable or larger than max
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p = NULL;
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size <= max && (p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}

// ------------------------------------------------------------------ the pack
static void mapClose(void) {
  UInt16 i;
  if (mapIdx) VFSFileClose(mapIdx);
  if (mapDat) VFSFileClose(mapDat);
  mapIdx = mapDat = 0; mapFileLvl = -1;
  for (i = 0; i < MCACHE; i++) { if (mcache[i].p) MemPtrFree(mcache[i].p); mcache[i].p = NULL; }
}
static Boolean mapLoad(const char *pack) {
  char path[80], *d, *p, k[16], v[80];
  mapClose();
  mapHave = false;
  StrPrintF(path, MAPS "/%s/info", pack);
  if ((d = mapReadMax(path, 4000)) == NULL) return false;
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
        double x = mapParseD(q);
        if (n == 1) mapWest = x;
        if (n == 2) mapNorth = x;
        while (*q && *q != ' ') q++;
        while (*q == ' ') q++;
      }
    } else if (!StrCompare(k, "lat0")) mapKx = 111195.0 * mapCosd(mapParseD(v));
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
    if (StrLen(fn) > 2 && !StrCompare(fn + StrLen(fn) - 2, "-s")) {   // the first, small fetch of a place (maps.sh): not when the large one is there
      StrPrintF(path, MAPS "/%s/info", fn);
      path[StrLen(path) - 7] = 0; StrCat(path, "/info");
      if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) { VFSFileClose(f); continue; }
      StrPrintF(path, MAPS "/%s/info", fn);
    }
    StrCopy(packs[npacks], fn); StrCopy(packLab[npacks], fn);
    { char *d = mapReadMax(path, 1000), *p, nm[40] = "", dt[16] = "";   // "Frankfurt am Main, 2026-12-20"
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
  { Err e = VFSFileRead(mapDat, o1 - o0, m->p, &got);   // the last tile of a level ends at the end of the file: vfsErrFileEOF
    if ((e != errNone && e != vfsErrFileEOF) || got != o1 - o0) { MemPtrFree(m->p); m->p = NULL; return NULL; } }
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
      if (lay != layer || (c < 72 && (mapOwn & (1UL << (c - 40))))) continue;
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
// the frame of this redraw: after mL..mB, mapLvl and the centre are set. Empties the hit list.
static void mapBegin(void) {
  Int32 T = mapT[mapLvl], cgx, cgy;
  nmhit = 0; mapBytes = 0; mapTiles = 0;
  cgx = mapCx * 256 / (T * 10); cgy = mapCy * 256 / (T * 10);   // the centre in screen units of this level
  mapBx0 = (mL + mR) / 2 - cgx; mapBy0 = (mT + mB) / 2 - cgy;     // where the pack's corner is on screen
}
#define mapSX(x) ((Coord)(mapBx0 + (Int32)(x) * 256 / ((Int32)mapT[mapLvl] * 10)))   // pack decimetres to screen
#define mapSY(y) ((Coord)(mapBy0 + (Int32)(y) * 256 / ((Int32)mapT[mapLvl] * 10)))
static void mapAvoid(Coord x, Coord y, Coord w, Coord h) {   // a box no place label may cover (a mark of the app's own)
  MHit *m;
  if (nmhit >= MAXHIT) return;
  m = &mhit[nmhit++]; m->x = x; m->y = y; m->w = w; m->h = h; m->cls = 0;
}
static void mapDrawTiles(void) {   // white, then areas, lines (with their white cores) and places of the tiles on screen
  Int32 T = mapT[mapLvl], bx0 = mapBx0, by0 = mapBy0;
  Int16 tx, ty, tx0, tx1, ty0, ty1;
  UInt8 layer;
  tx0 = (Int16)((mL - bx0) >> 8); tx1 = (Int16)((mR - bx0) >> 8); ty0 = (Int16)((mT - by0) >> 8); ty1 = (Int16)((mB - by0) >> 8);
  if (mL - bx0 < 0) tx0 = (Int16)(-((bx0 - mL + 255) >> 8));
  if (mT - by0 < 0) ty0 = (Int16)(-((by0 - mT + 255) >> 8));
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
#endif
