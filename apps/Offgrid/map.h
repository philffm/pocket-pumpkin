// map.h: the Map view of Offgrid, included by offgrid.c (it uses its globals: the fix, the points, the target).
// The pack, its tiles and their drawing are in ../map.h, which Mesh uses too; here is what is Offgrid's own:
// the view kept in PALM/Offgrid/map, you and your points on the map, the places (symbols, list, legend), the regions,
// a tap on a place.
#include "../map.h"

enum { B_MZOUT = 500, B_MZIN, B_MME, B_MPLACES, B_MREGION, B_MSAVE, B_MCLOSE, B_MDONE, B_MGET, B_MGSTOP, B_MGREF, B_MGMORE,
       B_MROUTE, B_MRCLEAR, B_MART, B_MCAT = 520, B_MPACK = 560, B_MGROW = 580, B_MGDEL = 600 };

static Boolean mapFollow = true;          // the centre follows your position
static UInt8 mapSheet;                    // 0 the map, 1 the legend (what is shown), 2 the regions, 3 get maps, 4 the places list
static Int16 youSX = -999, youSY = -999, youSH = -1;   // where the marker was drawn
static UInt32 mapOut;                     // km you are outside the pack (0: inside)
static UInt32 mapMs;
static Int16 mapSel = -1;
static MHit mapSelHit;                    // cls: a place's kind; 0 one of your points, 1 a spot tapped on the map

// ------------------------------------------------------------------ the route (route show, stage 1: no turn by turn)
// Route here (on a place, a point or a spot tapped on the map) writes "route <pack> lat lon lat lon" to PALM/Offgrid/routereq;
// route.sh (pumpkinos-kindle) runs bin/route (tools/route) on the pack's graph (tools/osmpack/graph.py) and writes
// PALM/Offgrid/routestatus ("busy", "ok", "error: ...") and, when ok, PALM/Offgrid/route: "ok METRES MINUTES SNAP1 SNAP2 N",
// "note ..." lines, N lines "lat lon". From your position; without a fix from the target point (Points > Go), else from the
// last position known. The route stays, also when Offgrid is opened again, until Clear.
#define RTMAX 1000
static Int32 *rtX, *rtY;                  // the route, decimetres in the pack (toMap)
static UInt16 rtN;
static UInt32 rtM, rtMin, rtAsked;        // metres, minutes at 18 km/h; ticks when asked (0: not waiting)
static char rtNote[96], rtFrom[40], rtErr[160];
static Boolean dstHave;                   // the destination's marker
static Boolean rtDash;                    // rtSeg draws white dashes (the line's core) in place of a solid line
static double dstLat, dstLon;

static void rtFree(void) { if (rtX) MemPtrFree(rtX); if (rtY) MemPtrFree(rtY); rtX = rtY = NULL; rtN = 0; }
static Boolean rtLoad(void) {   // PALM/Offgrid/route: false when there is none
  char *d = readMax(BASE "/route", 80000), *p;
  UInt16 n = 0;
  rtFree(); rtNote[0] = 0;
  if (!d) return false;
  if (StrNCompare(d, "ok ", 3)) { MemPtrFree(d); return false; }
  p = d + 3;
  rtM = (UInt32)StrAToI(p); while (*p && *p != ' ') p++; while (*p == ' ') p++;
  rtMin = (UInt32)StrAToI(p);
  rtX = MemPtrNew(RTMAX * sizeof(Int32)); rtY = MemPtrNew(RTMAX * sizeof(Int32));
  if (!rtX || !rtY) { rtFree(); MemPtrFree(d); return false; }
  while (*p && *p != '\n') p++;
  while (*p) {
    p++;
    if (!StrNCompare(p, "note ", 5)) {   // the first note only: one line on the screen
      if (!rtNote[0]) { UInt16 i = 0; p += 5; while (*p && *p != '\n' && *p != '\r' && i < sizeof(rtNote) - 1) rtNote[i++] = *p++; rtNote[i] = 0; }
    } else if ((*p == '-' || (*p >= '0' && *p <= '9')) && n < RTMAX) {
      double la = parseD(p), lo;
      while (*p && *p != ' ' && *p != '\n') p++;
      lo = parseD(p);
      toMap(la, lo, &rtX[n], &rtY[n]); n++;
      dstLat = la; dstLon = lo;   // the last point: the destination
    }
    while (*p && *p != '\n') p++;
  }
  MemPtrFree(d);
  rtN = n;
  if (n < 2) { rtFree(); return false; }
  dstHave = true;
  return true;
}
static Boolean rtPoll(void) {   // while waiting: true when route.sh has answered (or will not)
  char *st = readMax(BASE "/routestatus", 400), *p;
  Boolean done = false;
  if (st) {
    for (p = st; *p && *p != '\n' && *p != '\r'; p++) ;
    *p = 0;
    if (!StrCompare(st, "ok")) { if (!rtLoad()) StrCopy(rtErr, "The route came back empty."); done = true; }
    else if (!StrNCompare(st, "error: ", 7)) { StrNCopy(rtErr, st + 7, sizeof(rtErr) - 1); rtErr[sizeof(rtErr) - 1] = 0; done = true; }
    MemPtrFree(st);
  } else if (TimGetTicks() - rtAsked > 20 * SysTicksPerSecond()) {
    StrCopy(rtErr, "The route helper (route.sh) does not answer. Start Palm OS again."); done = true;
  }
  if (done) rtAsked = 0;
  return done;
}
static void rtAsk(Int32 mx, Int32 my) {   // a route to this place in the pack
  double la, lo, fla, flo;
  char a[16], b[16], c[16], d[16], line[120];
  fromMap(mx, my, &la, &lo);
  if (fix) { fla = lat; flo = lon; StrCopy(rtFrom, "from your position"); }
  else if (target >= 0 && target < npts) { fla = pts[target].lat; flo = pts[target].lon; StrPrintF(rtFrom, "from %s", pts[target].name); }
  else if (lastHave) { fla = lastLat; flo = lastLon; StrCopy(rtFrom, "from your last position"); }
  else { kCustomAlert(InfoAlert, "No position to start from: connect your Mesh node, or choose a point in Points (Go).", NULL, NULL); return; }
  fmtDegN(fla, a, true); fmtDegN(flo, b, true); fmtDegN(la, c, true); fmtDegN(lo, d, true);
  StrPrintF(line, "route %s %s %s %s %s\n", mapPack, a, b, c, d);
  rtFree(); rtErr[0] = 0; rtNote[0] = 0;
  dstHave = true; dstLat = la; dstLon = lo;
  VFSFileDelete(vol, BASE "/routestatus");   // an old "ok" is not this route's
  putAtomic("routereq", line);
  rtAsked = TimGetTicks() | 1;
}
static void rtClear(void) {
  putAtomic("routereq", "clear\n");
  VFSFileDelete(vol, BASE "/route");
  rtFree(); rtAsked = 0; rtErr[0] = 0; rtNote[0] = 0; rtFrom[0] = 0; dstHave = false;
}
static void rtInit(void) { rtLoad(); }   // the route of last time: route.sh writes the file only for an ok, and keeps it
// a line from pack decimetres to pack decimetres, cut to the map (screen numbers are 16 bits: far points would wrap)
static void rtSeg(Int32 x0, Int32 y0, Int32 x1, Int32 y1, Int16 w, Boolean black) {
  Int32 T10 = (Int32)mapT[mapLvl] * 10, ax = mapBx0 + x0 * 256 / T10, ay = mapBy0 + y0 * 256 / T10, bx = mapBx0 + x1 * 256 / T10, by = mapBy0 + y1 * 256 / T10;
  Int32 xl = mL - 20, xr = mR + 20, yt = mT - 20, yb = mB + 20, dx = bx - ax, dy = by - ay, t0 = 0, t1 = 1024, k;
  Int32 p[4], q[4];
  if ((ax < xl && bx < xl) || (ax > xr && bx > xr) || (ay < yt && by < yt) || (ay > yb && by > yb)) return;
  p[0] = -dx; q[0] = ax - xl; p[1] = dx; q[1] = xr - ax; p[2] = -dy; q[2] = ay - yt; p[3] = dy; q[3] = yb - ay;
  for (k = 0; k < 4; k++) {   // Liang-Barsky, t in 1/1024
    if (p[k] == 0) { if (q[k] < 0) return; continue; }
    { Int32 r = (Int32)((double)q[k] * 1024 / p[k]);
      if (p[k] < 0) { if (r > t1) return; if (r > t0) t0 = r; }
      else { if (r < t0) return; if (r < t1) t1 = r; } }
  }
  { Coord cx0 = (Coord)(ax + (Int32)((double)dx * t0 / 1024)), cy0 = (Coord)(ay + (Int32)((double)dy * t0 / 1024)),
          cx1 = (Coord)(ax + (Int32)((double)dx * t1 / 1024)), cy1 = (Coord)(ay + (Int32)((double)dy * t1 / 1024));
    if (rtDash) {   // w white dashes side by side, the pattern carried on along the line
      Boolean flat = (cx1 - cx0 < 0 ? cx0 - cx1 : cx1 - cx0) >= (cy1 - cy0 < 0 ? cy0 - cy1 : cy1 - cy0);
      UInt16 d = dashPos;
      Int16 o;
      dashWhite = true;
      for (o = 0; o < w; o++) { dashPos = d; dline(cx0 + (flat ? 0 : o), cy0 + (flat ? o : 0), cx1 + (flat ? 0 : o), cy1 + (flat ? o : 0), 6, 6); }
      dashWhite = false;
    } else tline(cx0, cy0, cx1, cy1, w, black); }
}
static void dstMark(Int32 x, Int32 y) {   // the destination: a ring with a dot, on white
  Coord sx = mapSX(x), sy = mapSY(y);
  if (sx < mL - 20 || sx > mR + 20 || sy < mT - 20 || sy > mB + 20) return;
  disc_(sx, sy, 14, false); disc_(sx, sy, 12, true); disc_(sx, sy, 8, false); disc_(sx, sy, 4, true);
}
static void rtDraw(void) {   // a white edge, a thick black line, white dashes in it: no street looks like that
  UInt16 i;
  for (i = 1; i < rtN; i++) rtSeg(rtX[i - 1], rtY[i - 1], rtX[i], rtY[i], 14, false);
  for (i = 1; i < rtN; i++) rtSeg(rtX[i - 1], rtY[i - 1], rtX[i], rtY[i], 8, true);
  rtDash = true; dashPos = 0;
  for (i = 1; i < rtN; i++) rtSeg(rtX[i - 1], rtY[i - 1], rtX[i], rtY[i], 2, false);
  rtDash = false;
}
static Boolean rtShown(void) { return rtN >= 2 || rtAsked || rtErr[0]; }
static Coord rtBarY(void) { return mapOut ? mT + 28 : mT; }
static void rtBar(void) {   // over the top of the map: the length and time, or that it is being found, or why not
  Coord y = rtBarY();
  char t[64], u[24];
  KButton *b;
  kFill(mL, y, mR - mL, 58, false); kFill(mL, y + 56, mR - mL, 2, true);
  if (rtAsked) kText("Finding a route by bike ...", 12, y + 4, boldFont, false);
  else if (rtErr[0]) { wrap(rtErr, 12, y + 4, W - 120, stdFont); }
  else {
    fmtDist((double)rtM, u);
    StrPrintF(t, "%s, about %lu min", u, rtMin);
    kText(t, 12, y + 4, boldFont, false);
    kText(rtNote[0] ? rtNote : rtFrom, 12, y + 30, stdFont, false);
  }
  b = kAdd(B_MRCLEAR, rtAsked ? "Stop" : "Clear", W - 98, y + 10, 86, 36); kDrawButton(b, boldFont);
}

// ------------------------------------------------------------------ places: shelter, water, food, help (the pack's "places")
// tools/osmpack/osmpack.py writes PALM/Offgrid/maps/<pack>/places: "OGP1", u32 count, records of u8 kind, zigzag varint
// dlat and dlon (1e-5 degrees, from the record before), u8 + name, u8 + tags (a short text: "1850 m, 40 beds").
// Read whole once per pack, each place turned into pack decimetres. With the file there, Offgrid draws these as symbols
// in place of the tiles' own labels for the same kinds (mapOwn); a pack without it looks as before.
#define PLMAX 40000UL
#define PLFILE 3000000UL
#define PLNEAR 60
#define PHMAX 160
enum { B_PLGRP = 620, B_PLUP = 630, B_PLDOWN, B_PLSYM, B_PLROW = 640, B_PLKIND = 720, B_PLTILE = 740 };
static UInt8 *plBuf, *plK;
static Int32 *plX, *plY;
static UInt32 *plOff;                     // where a place's name is in plBuf (its length byte)
static UInt32 plN;
static char plPack[32];                   // the pack the places are of ("" none read yet)
static UInt16 plHide;                     // kinds not drawn on the map (bit kind - 1), kept in PALM/Offgrid/map
static UInt8 plGroup;                     // the list: 0 all, 1 shelter, 2 water, 3 food and shops, 4 help
static Int16 plTop;
static UInt32 plNear[PLNEAR], plSel;      // the list, nearest first; the place in the panel
static UInt16 plNn;
static char plSelTag[49];
static const char *const plKindName[17] = { "", "Shelter", "Hut", "Alpine hut", "Camp site", "Drinking water", "Spring", "Toilets",
  "Viewpoint", "Peak", "Supermarket", "Small shop", "Bakery", "Fuel", "Bike repair", "Pharmacy", "Hospital" };
static const char *const plGroupName[5] = { "All", "Shelter", "Water", "Food", "Help" };
static const UInt8 plGrp[17] = { 0, 1, 1, 1, 1, 2, 2, 2, 0, 0, 3, 3, 3, 3, 4, 4, 4 };
static const UInt8 plLvl[17] = { 0, 1, 2, 2, 2, 1, 1, 0, 1, 2, 1, 0, 0, 1, 0, 0, 2 };   // shown up to this level (2: all)
static const UInt8 plPrio[16] = { 3, 2, 1, 4, 5, 6, 16, 9, 10, 13, 15, 14, 8, 7, 12, 11 };   // who wins where it is crowded
// the symbols: 13 x 13 in a white box of 17 (one unit is about three pixels on the Kindle)
static const char *const plArt[17][13] = {
  { "" },
  { "......#......", ".....###.....", "....##.##....", "...##...##...", "..##.....##..", ".##.......##.", "#############",   // shelter
    "#############", ".##.......##.", ".##.......##.", ".##.......##.", ".##.......##.", ".##.......##." },
  { "......#......", ".....###.....", "....#####....", "...#######...", "..#########..", ".###########.", "#############",   // hut
    ".###########.", ".###########.", ".####...####.", ".####...####.", ".####...####.", ".####...####." },
  { "......#......", ".....###.....", "....#####....", "....#####....", "...###.###...", "...##...##...", "..##.....##..",   // alpine hut
    "..#.......#..", ".###.....###.", ".###.....###.", "####.....####", "####.....####", "#############" },
  { "......#......", ".....###.....", ".....#.#.....", "....##.##....", "....#...#....", "...##...##...", "...#..#..#...",   // camp site
    "..##.###.##..", "..#..###..#..", ".##.#####.##.", ".#..#####..#.", "#############", "#############" },
  { "......#......", "......#......", ".....###.....", ".....###.....", "....#####....", "....#####....", "...#######...",   // water
    "..#########..", "..##.######..", "..##.######..", "..###.#####..", "...#######...", ".....###....." },
  { "......#......", ".....###.....", "....#####....", "...##.####...", "...##.####...", "....#####....", ".....###.....",   // spring
    ".............", ".##...##...##", "#..#.#..#.#..", "..#.#....#...", ".............", "............." },
  { ".............", ".............", "#.....#..###.", "#.....#.#...#", "#.....#.#....", "#..#..#.#....", "#..#..#.#....",   // toilets
    "#.#.#.#.#....", "##...##.#...#", "#.....#..###.", ".............", ".............", "............." },
  { ".............", ".............", "....#####....", "..##.....##..", ".#...###...#.", "#...#####...#", "#..##.####..#",   // viewpoint
    "#...#####...#", ".#...###...#.", "..##.....##..", "....#####....", ".............", "............." },
  { "......#......", "......#......", ".....###.....", ".....###.....", "....#####....", "....#####....", "...#######...",   // peak
    "...#######...", "..#########..", "..#########..", ".###########.", ".###########.", "#############" },
  { ".............", "##...........", ".#...........", ".#.#########.", ".#.#########.", ".#..#######..", ".#..#######..",   // supermarket
    ".#...#####...", ".##########..", ".............", "...##...##...", "...##...##...", "............." },
  { ".............", "....#####....", "...##...##...", "...#.....#...", ".###########.", ".###########.", ".###########.",   // small shop
    ".###########.", ".###########.", ".###########.", ".###########.", ".###########.", "............." },
  { ".............", ".............", ".............", "....#####....", "..#########..", ".####.##.###.", ".###.##.####.",   // bakery
    "#############", "#############", "#############", ".###########.", ".............", "............." },
  { "..#######....", "..#.....#....", "..#.....#.#..", "..#.....#..#.", "..#######..#.", "..#######..#.", "..#######..#.",   // fuel
    "..#######.##.", "..#######.#..", "..#######.#..", "..#######....", ".###########.", ".###########." },
  { "........##...", ".......##...#", ".......##..##", ".......######", "......######.", ".....###.....", "....###......",   // bike repair
    "...###.......", "..###........", ".###.........", "###..........", "##...........", "............." },
  { ".............", "....#####....", "....#####....", "....#####....", ".###########.", ".###########.", ".###########.",   // pharmacy
    ".###########.", ".###########.", "....#####....", "....#####....", "....#####....", "............." },
  { ".............", ".###.....###.", ".###.....###.", ".###.....###.", ".###.....###.", ".###########.", ".###########.",   // hospital
    ".###########.", ".###.....###.", ".###.....###.", ".###.....###.", ".###.....###.", "............." },
};
static void plGlyph(Coord cx, Coord cy, UInt8 k, Boolean inv) {   // the symbol of kind k centred at cx, cy; inv: white on black
  Coord x = cx - 8, y = cy - 8;
  UInt16 r;
  kFill(x, y, 17, 17, inv); if (!inv) kFrame(x, y, 17, 17, 1);
  if (k < 1 || k > 16) return;
  for (r = 0; r < 13; r++) {
    const char *s = plArt[k][r];
    Int16 i = 0, a;
    while (s[i]) {
      while (s[i] == '.') i++;
      a = i;
      while (s[i] == '#') i++;
      if (i > a) kFill(x + 2 + a, y + 2 + r, i - a, 1, !inv);
    }
  }
}
static void plFree(void) {
  if (plBuf) MemPtrFree(plBuf);
  if (plK) MemPtrFree(plK);
  if (plX) MemPtrFree(plX);
  if (plY) MemPtrFree(plY);
  if (plOff) MemPtrFree(plOff);
  plBuf = plK = NULL; plX = plY = NULL; plOff = NULL; plN = 0; plNn = 0; mapOwn = 0;
}
static UInt32 plRd(UInt8 **p, UInt8 *end) { UInt32 v = 0; UInt16 s = 0; UInt8 b; do { if (*p >= end) return 0; b = *(*p)++; v |= (UInt32)(b & 0x7F) << s; s += 7; } while (b & 0x80 && s < 32); return v; }
static void plSync(void) {   // the places of the pack shown: read when the pack changed
  char path[80];
  FileRef f;
  UInt32 size = 0, got = 0, n, i;
  UInt8 *p, *end;
  Int32 la = 0, lo = 0;
  if (!mapHave) { if (plPack[0]) { plFree(); plPack[0] = 0; } return; }
  if (!StrCompare(plPack, mapPack)) return;
  plFree();
  if (mapSelHit.cls > 100) mapSel = -1;   // a place of the pack before
  StrCopy(plPack, mapPack);
  StrPrintF(path, MAPS "/%s/places", mapPack);
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if (size >= 8 && size <= PLFILE && (plBuf = MemPtrNew(size)) != NULL) {
    Err e = VFSFileRead(f, size, plBuf, &got);   // vfsErrFileEOF: read to the end, as it should
    if ((e != errNone && e != vfsErrFileEOF) || got != size) { MemPtrFree(plBuf); plBuf = NULL; }
  }
  VFSFileClose(f);
  if (!plBuf) return;
  n = plBuf[4] | ((UInt32)plBuf[5] << 8) | ((UInt32)plBuf[6] << 16) | ((UInt32)plBuf[7] << 24);
  if (StrNCompare((char *)plBuf, "OGP1", 4) || n > PLMAX || n > size / 5) { plFree(); return; }
  if (n) {
    plK = MemPtrNew(n); plX = MemPtrNew(n * sizeof(Int32)); plY = MemPtrNew(n * sizeof(Int32)); plOff = MemPtrNew(n * sizeof(UInt32));
    if (!plK || !plX || !plY || !plOff) { plFree(); return; }
  }
  p = plBuf + 8; end = plBuf + size;
  for (i = 0; i < n && p + 5 <= end; i++) {   // a damaged file: the places before the damage
    UInt32 a;
    UInt8 k = *p++;
    a = plRd(&p, end); la += (Int32)(a >> 1) ^ -(Int32)(a & 1);
    a = plRd(&p, end); lo += (Int32)(a >> 1) ^ -(Int32)(a & 1);
    if (p + 2 > end || p + 1 + p[0] >= end || p + 2 + p[0] + p[1 + p[0]] > end) break;
    plOff[i] = (UInt32)(p - plBuf);
    p += 1 + p[0]; p += 1 + p[0];
    if (k < 1 || k > 16) { i--; n--; continue; }   // a kind of a later osmpack: left out
    plK[i] = k; toMap(la / 100000.0, lo / 100000.0, &plX[i], &plY[i]);
  }
  plN = i;
  // the tiles' labels of the same kinds are not drawn (bit = class - 40): peak 45; water, toilets, shelter, repair stand,
  // bike shop, supermarket, bakery, fuel, pharmacy, hospital, viewpoint, camp site (50-53, 55-57, 60-64)
  mapOwn = (1UL << 5) | (0xFUL << 10) | (0x7UL << 15) | (0x1FUL << 20);
}
static void plName(UInt32 i, char *out, UInt16 max) {   // the name, or the kind when it has none
  UInt8 *q = plBuf + plOff[i];
  UInt16 l = q[0] < max - 1 ? q[0] : max - 1;
  if (!l) { StrNCopy(out, plKindName[plK[i]], max - 1); out[max - 1] = 0; return; }
  MemMove(out, q + 1, l); out[l] = 0;
}
static void plTags(UInt32 i, char *out, UInt16 max) {
  UInt8 *q = plBuf + plOff[i];
  UInt16 l;
  q += 1 + q[0];
  l = q[0] < max - 1 ? q[0] : max - 1;
  MemMove(out, q + 1, l); out[l] = 0;
}
static Boolean plBad(UInt32 i) {   // water marked not drinkable: its symbol is struck through
  char tg[16];
  if (plK[i] != 5 && plK[i] != 6) return false;
  plTags(i, tg, sizeof(tg));
  return !StrNCompare(tg, "not drinkable", 13);
}
static void plStrike(Coord cx, Coord cy) { tline(cx - 8, cy - 8, cx + 8, cy + 8, 7, false); tline(cx - 8, cy - 8, cx + 8, cy + 8, 3, true); }
static void plSelect(UInt32 i) {   // the place in the panel (Save as point, Route here)
  MemSet(&mapSelHit, sizeof(mapSelHit), 0);
  plName(i, mapSelHit.name, sizeof(mapSelHit.name));
  mapSelHit.cls = (UInt8)(100 + plK[i]); mapSelHit.mx = plX[i]; mapSelHit.my = plY[i];
  plTags(i, plSelTag, sizeof(plSelTag));
  plSel = i; mapSel = 0;
  lbStale();   // the Wiki app may have kept the place's article since
}
// on the map: the symbols, the most needed first; one that would cover another, a label or a mark of yours is left out.
// plPlace runs before the tiles are drawn: each symbol (and a hut's or peak's name) is a box the tiles' labels keep off
// (mapAvoid); plDraw draws them after the lines and the route.
typedef struct { Coord x, y, w, h; UInt32 i; UInt8 what; } PHit;   // what: 0 a symbol, 1 its name, 2 the place in the panel
static PHit phit[PHMAX];
static UInt16 nphit;
static void plPut(Coord x, Coord y, Coord w, Coord h, UInt32 i, UInt8 what) {
  PHit *q = &phit[nphit++];
  q->x = x; q->y = y; q->w = w; q->h = h; q->i = i; q->what = what;
  mapAvoid(x, y, w, h);
}
static void plPlace(void) {
  static UInt32 cand[2000];
  UInt32 i, nc = 0, c;
  UInt16 pr;
  Boolean sel = mapSel >= 0 && mapSelHit.cls > 100 && plSel < plN;
  Coord sp = mapLvl == 0 ? 1 : mapLvl == 1 ? 6 : 12;   // room around a symbol: zoomed out, fewer and further apart
  nphit = 0;
  if (!plN) return;
  for (i = 0; i < plN && nc < 2000; i++) {
    Coord sx, sy;
    if (plLvl[plK[i]] < mapLvl || (plHide & (1U << (plK[i] - 1))) || (sel && i == plSel)) continue;
    sx = mapSX(plX[i]); sy = mapSY(plY[i]);
    if (sx < mL - 8 || sx > mR + 8 || sy < mT - 8 || sy > mB + 8) continue;
    cand[nc++] = i;
  }
  if (sel) plPut(mapSX(plX[plSel]) - 10, mapSY(plY[plSel]) - 10, 21, 21, plSel, 2);   // the place in the panel: always
  for (pr = 0; pr < 16; pr++) {
    UInt8 k = plPrio[pr];
    Boolean named = (k >= 2 && k <= 4) || k == 9 || (k == 8 && mapLvl == 0);   // huts, camp sites, peaks: their name too
    for (c = 0; c < nc && nphit < PHMAX - 1 && nmhit < MAXHIT - 2; c++) {
      Coord sx, sy;
      i = cand[c];
      if (plK[i] != k) continue;
      sx = mapSX(plX[i]); sy = mapSY(plY[i]);
      if (!boxFree(sx - 10 - sp, sy - 10 - sp, 21 + 2 * sp, 21 + 2 * sp)) continue;
      plPut(sx - 10, sy - 10, 21, 21, i, 0);
      if (named && mapLvl < 2 && plBuf[plOff[i]]) {
        char nm[41];
        Coord w;
        plName(i, nm, sizeof(nm));
        w = kTextW(nm, stdFont) + 6;
        if (sx + 12 + w < mR && boxFree(sx + 12, sy - 10, w, 21)) plPut(sx + 12, sy - 10, w, 21, i, 1);
      }
    }
  }
}
static void plDraw(void) {
  UInt16 j;
  for (j = 0; j < nphit; j++) {
    PHit *q = &phit[j];
    if (q->what == 1) {
      char nm[41];
      plName(q->i, nm, sizeof(nm));
      kFill(q->x, q->y, q->w, q->h, false); kText(nm, q->x + 3, q->y + 1, stdFont, false);
    } else { plGlyph(q->x + 10, q->y + 10, plK[q->i], q->what == 2); if (plBad(q->i)) plStrike(q->x + 10, q->y + 10); }
  }
}
static Boolean plHitAt(Coord x, Coord y) {   // a tap on a symbol or its name: the panel
  UInt16 j;
  for (j = 0; j < nphit; j++) if (x >= phit[j].x - 3 && x < phit[j].x + phit[j].w + 3 && y >= phit[j].y - 3 && y < phit[j].y + phit[j].h + 3) { plSelect(phit[j].i); return true; }
  return false;
}
// the list: nearest first from your position (else the last one known, else the middle of the map)
static const char *plFrom(Int32 *fx, Int32 *fy) {
  if (fix || lastHave) { toMap(fix ? lat : lastLat, fix ? lon : lastLon, fx, fy); return fix ? "Nearest to you" : "Nearest to your last position"; }
  *fx = mapCx; *fy = mapCy;
  return "Nearest to the middle of the map";
}
static void plNearest(Int32 fx, Int32 fy) {
  static double nd[PLNEAR];
  UInt32 i;
  plNn = 0;
  for (i = 0; i < plN; i++) {
    double dx, dy, d;
    Int16 j;
    if (plGroup && plGrp[plK[i]] != plGroup) continue;
    dx = (double)(plX[i] - fx); dy = (double)(plY[i] - fy); d = dx * dx + dy * dy;
    if (plNn == PLNEAR && d >= nd[PLNEAR - 1]) continue;
    j = plNn < PLNEAR ? (Int16)plNn++ : PLNEAR - 1;
    while (j > 0 && nd[j - 1] > d) { nd[j] = nd[j - 1]; plNear[j] = plNear[j - 1]; j--; }
    nd[j] = d; plNear[j] = i;
  }
}
static Int16 plRows(void) { return (H - 72 - (KTITLE + 74)) / 44; }
static void plDistText(UInt32 i, Boolean fromPos, char *out) {   // "1.2 km NE"
  double la, lo, fla, flo, d;
  Int16 br;
  Int32 fx, fy;
  char u[16];
  fromMap(plX[i], plY[i], &la, &lo);
  if (fromPos) { fla = fix ? lat : lastLat; flo = fix ? lon : lastLon; }
  else { plFrom(&fx, &fy); fromMap(fx, fy, &fla, &flo); }
  leg(fla, flo, la, lo, &d, &br); fmtDist(d, u);
  StrPrintF(out, "%s %s", u, compassWord(br));
}
static void drawPlaces(void) {
  KButton *b;
  Coord y = KTITLE + 6, bw = (W - 24 - 4 * 6) / 5;
  Int16 r, rows = plRows();
  Int32 fx, fy;
  const char *from = plFrom(&fx, &fy);
  UInt16 g;
  for (g = 0; g < 5; g++) { b = kAdd((UInt16)(B_PLGRP + g), plGroupName[g], 12 + g * (bw + 6), y, bw, 34); b->inv = plGroup == g; kDrawButton(b, stdFont); }
  y += 42;
  plNearest(fx, fy);
  if (plTop >= plNn) plTop = 0;
  kText(from, 12, y, boldFont, false);
  y += 26;
  if (!plNn) wrap(plGroup ? "None of these on this map." : "This map has no places.", 12, y + 6, W - 24, stdFont);
  for (r = 0; r < rows && plTop + r < plNn; r++, y += 44) {
    UInt32 i = plNear[plTop + r];
    char nm[41], t[64], d[24];
    Coord dw;
    UInt16 l;
    kFill(12, y, W - 24, 1, true);
    plGlyph(22, y + 21, plK[i], false); if (plBad(i)) plStrike(22, y + 21);
    plDistText(i, fix || lastHave, d);
    dw = kTextW(d, boldFont);
    kText(d, W - 12 - dw, y + 4, boldFont, false);
    plName(i, nm, sizeof(nm)); l = StrLen(nm);
    while (l > 1 && kTextW(nm, boldFont) > W - 12 - dw - 8 - 38) nm[--l] = 0;
    kText(nm, 38, y + 4, boldFont, false);
    { char tg[49];   // the kind (unless it is the name already) and the tags
      plTags(i, tg, sizeof(tg));
      StrCopy(t, plBuf[plOff[i]] ? plKindName[plK[i]] : "");
      if (tg[0]) { if (t[0]) StrCat(t, ", "); StrCat(t, tg); } }
    l = StrLen(t);
    while (l > 1 && kTextW(t, stdFont) > W - 12 - 38) t[--l] = 0;
    kText(t, 38, y + 23, stdFont, false);
    kAdd((UInt16)(B_PLROW + plTop + r), "", 12, y + 1, W - 24, 42);
  }
  kText("\xA9 OpenStreetMap contributors", 12, H - 68, stdFont, false);
  b = kAdd(B_MDONE, "Done", 12, H - 42, 90, 34); kDrawButton(b, boldFont);
  b = kAdd(B_PLSYM, "On the map", 110, H - 42, 118, 34); kDrawButton(b, boldFont);
  if (plNn > rows) {
    b = kAdd(B_PLUP, "Up", W - 152, H - 42, 66, 34); b->off = plTop == 0; kDrawButton(b, boldFont);
    b = kAdd(B_PLDOWN, "Down", W - 80, H - 42, 68, 34); b->off = plTop + rows >= plNn; kDrawButton(b, boldFont);
  }
}
// the legend of a pack with places: tap to show or hide a kind on the map; the four the tiles still label below
static void drawPlaceKinds(Coord y) {
  static const UInt8 tile[4] = { 54, 58, 59, 65 };   // air pump, cafe, station, e-bike charger
  Coord bw = (W - 24 - 6) / 2;
  UInt16 i;
  for (i = 0; i < 20; i++) {   // two columns of ten: the names whole
    Coord x = 12 + (i % 2) * (bw + 6), yy = y + (i / 2) * 34;
    Boolean on = i < 16 ? !(plHide & (1U << i)) : !(mapHide & (1UL << (tile[i - 16] - 50)));
    const char *nm = i < 16 ? plKindName[i + 1] : catName[tile[i - 16] - 50];
    kAdd((UInt16)(i < 16 ? B_PLKIND + i : B_PLTILE + i - 16), "", x, yy, bw, 30);
    kFill(x, yy, bw, 30, on); if (!on) kFrame(x, yy, bw, 30, 1);
    if (i < 16) plGlyph(x + 13, yy + 15, (UInt8)(i + 1), false);
    else { Coord w = kTextW(catShort[tile[i - 16] - 50], stdFont) + 4; kFill(x + 4, yy + 5, w, 20, false); kFrame(x + 4, yy + 5, w, 20, 1); kText(catShort[tile[i - 16] - 50], x + 6, yy + 5, stdFont, false); }
    { char t[24]; UInt16 l; Coord tx = i < 16 ? x + 26 : x + 10 + kTextW(catShort[tile[i - 16] - 50], stdFont);
      StrCopy(t, nm); l = StrLen(t);
      while (l > 1 && kTextW(t, stdFont) > x + bw - 3 - tx) t[--l] = 0;
      kText(t, tx, yy + 5, stdFont, on); }
  }
}
static Coord infoH(void);
static Boolean plButton(UInt16 id) {   // the list's and the legend's buttons; true when handled
  if (id >= B_PLGRP && id < B_PLGRP + 5) { plGroup = (UInt8)(id - B_PLGRP); plTop = 0; }
  else if (id == B_PLUP) { plTop -= plRows(); if (plTop < 0) plTop = 0; }
  else if (id == B_PLDOWN) plTop += plRows();
  else if (id == B_PLSYM) mapSheet = 1;
  else if (id >= B_PLROW && id < B_PLROW + PLNEAR) {   // the place on the map, with its panel
    UInt16 r = id - B_PLROW;
    if (r >= plNn) return true;
    plSelect(plNear[r]);
    if (mapLvl == 2) mapLvl = 1;
    mapCx = plX[plNear[r]]; mapFollow = false; mapSheet = 0;
    mapCy = plY[plNear[r]] + (Int32)infoH() / 2 * mapT[mapLvl] * 10 / 256;   // in the middle of what the panel leaves
  }
  else if (id >= B_PLKIND && id < B_PLKIND + 16) plHide ^= (UInt16)(1U << (id - B_PLKIND));
  else if (id >= B_PLTILE && id < B_PLTILE + 4) { static const UInt8 tile[4] = { 54, 58, 59, 65 }; mapHide ^= 1UL << (tile[id - B_PLTILE] - 50); }
  else return false;
  return true;
}

static void mapState(void) {   // PALM/Offgrid/map: the pack, level, centre, follow, hidden kinds (tiles, places)
  char t[96];
  StrPrintF(t, "%s\n%d %ld %ld %d %lu %u\n", mapPack, mapLvl, mapCx, mapCy, mapFollow ? 1 : 0, mapHide, plHide);
  putAtomic("map", t);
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
    mapHide = (UInt32)StrAToI(p); while (*p && *p != ' ' && *p != '\n') p++;
    if (*p == ' ') plHide = (UInt16)StrAToI(p + 1);   // written since the places
    if (mapLvl > 2) mapLvl = 1;
    MemPtrFree(d);
  }
  mapFind();
  if (!(want[0] && mapLoad(want)) && npacks) mapLoad(packs[0]);
  if (mapHave) rtInit();
}
static void youMarkAt(Coord x, Coord y, Int16 hd) {   // you: a black disc with a white edge, the heading as a wedge
  disc_(x, y, 13, false); disc_(x, y, 10, true); disc_(x, y, 3, false);
  if (hd >= 0) { double s = sind(hd), c = cosd(hd); Coord tx = x + (Coord)(s * 24), ty = y - (Coord)(c * 24); tline(x + (Coord)(s * 10), y - (Coord)(c * 10), tx, ty, 3, true); }
}
static void drawMapArea(void) {
  RectangleType clip, old;
  Int32 T = mapT[mapLvl], bx0, by0;
  UInt32 t0 = TimGetTicks();
  mL = 0; mT = KTITLE; mR = W; mB = H - 66;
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
  mapBegin();
  bx0 = mapBx0; by0 = mapBy0;   // where the pack's corner is on screen
  { Int32 x, y; Int16 i;   // keep the labels off you, your points and the scale bar: boxes no label may cover
    if (fix || lastHave) { toMap(fix ? lat : lastLat, fix ? lon : lastLon, &x, &y); mapAvoid((Coord)(bx0 + x * 256 / (T * 10)) - 16, (Coord)(by0 + y * 256 / (T * 10)) - 16, 32, 32); }
    for (i = 0; i < npts && nmhit < MAXHIT - 2; i++) { toMap(pts[i].lat, pts[i].lon, &x, &y); mapAvoid((Coord)(bx0 + x * 256 / (T * 10)) - 12, (Coord)(by0 + y * 256 / (T * 10)) - 12, 24, 24); }
    mapAvoid(W - 150, mB - 28, 150, 28);
    if (mapOut) mapAvoid(0, mT, W, 28);
    if (rtShown()) mapAvoid(0, rtBarY(), W, 58);
    if (dstHave) { toMap(dstLat, dstLon, &x, &y); mapAvoid(mapSX(x) - 16, mapSY(y) - 16, 32, 32); }
    trAvoid();   // the track's start flags (track.h)
  }
  plPlace();   // where the places' symbols go: the tiles' labels keep off them
  WinGetClip(&old);
  RctSetRectangle(&clip, mL, mT, mR - mL, mB - mT);
  WinSetClip(&clip);
  mapDrawTiles();
  rtDraw();
  trDrawMap();   // the recorded track, dotted (track.h)
  { Int32 x, y;   // where the route goes, or the spot tapped
    if (mapSel >= 0 && mapSelHit.cls == 1) dstMark(mapSelHit.mx, mapSelHit.my);
    else if (dstHave) { toMap(dstLat, dstLon, &x, &y); dstMark(x, y); } }
  plDraw();   // the places' symbols, over the route, not over your marks (mapAvoid above)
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
static void drawMapSheet(void) {
  KButton *b;
  Coord y = KTITLE + 10;
  UInt16 i;
  if (mapSheet == 1 && plN) {   // the legend of a pack with places
    kText("Show on the map (tap to switch)", 12, y, boldFont, false);
    drawPlaceKinds(y + 30);
  } else if (mapSheet == 1) {   // the legend: tap to show or hide a kind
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
    b = kAdd(B_MGET, "Get maps", W - 152, H - 42, 140, 34); kDrawButton(b, boldFont);
  }
  b = kAdd(B_MDONE, "Done", 12, H - 42, 120, 34); kDrawButton(b, boldFont);
}
// ------------------------------------------------------------------ get maps (Region > Get maps)
// The catalog and the downloads are maps.sh's (pumpkinos-kindle): the app appends "list", "get <id>", "remove <id>" or
// "stop" to PALM/Offgrid/mapreq and shows PALM/Offgrid/mapstatus (one line) and maplist ("id|Name|bytes|state").
#define MAXCAT 8
static char mgId[MAXCAT][32], mgName[MAXCAT][40], mgState[MAXCAT][8], mgStatus[160];
static UInt32 mgBytes[MAXCAT], mgSum;
static UInt16 ncat, mgTop;
static void mgAsk(const char *verb, const char *id) {   // appended: maps.sh takes the file whole
  FileRef f;
  UInt32 size = 0;
  char line[48];
  StrPrintF(line, id ? "%s %s\n" : "%s\n", verb, id);
  if (vol == 0xffff) return;
  if (VFSFileOpen(vol, BASE "/mapreq", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/mapreq") != errNone || VFSFileOpen(vol, BASE "/mapreq", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
static Boolean mgPoll(void) {   // reads the two files; true when they changed
  char *st = readMax(BASE "/mapstatus", 400), *l = readMax(BASE "/maplist", 4000), *p;
  UInt32 sum = 5381;
  mgStatus[0] = 0;
  if (st) { for (p = st; *p && *p != '\n' && *p != '\r' && p - st < (Int32)sizeof(mgStatus) - 1; p++) mgStatus[p - st] = *p; mgStatus[p - st] = 0; MemPtrFree(st); }
  ncat = 0;
  for (p = l; p && *p && ncat < MAXCAT; ) {
    char b[16];
    p = nextField(p, mgId[ncat], sizeof(mgId[0])); p = nextField(p, mgName[ncat], sizeof(mgName[0]));
    p = nextField(p, b, sizeof(b)); p = nextField(p, mgState[ncat], sizeof(mgState[0]));
    mgBytes[ncat] = (UInt32)StrAToI(b);
    if (mgId[ncat][0] && mgName[ncat][0]) ncat++;
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  if (l) { for (p = l; *p; p++) sum = sum * 33 + (UInt8)*p; MemPtrFree(l); }
  for (p = mgStatus; *p; p++) sum = sum * 33 + (UInt8)*p;
  if (mgTop >= ncat) mgTop = 0;
  if (sum == mgSum) return false;
  mgSum = sum;
  return true;
}
static UInt16 mgRows(void) { return (UInt16)((H - 100 - (KTITLE + 88)) / 50); }   // rows from KTITLE + 88, above the credit
static const char *mgNameOf(const char *id) { UInt16 i; for (i = 0; i < ncat; i++) if (!StrCompare(mgId[i], id)) return mgName[i]; return id; }
static void drawMapGet(void) {
  KButton *b;
  Coord y = KTITLE + 10, ey = 0;
  UInt16 i, rows = mgRows();
  Boolean busy = !StrNCompare(mgStatus, "busy", 4), getting = !StrNCompare(mgStatus, "busy get ", 9);
  char t[96];
  kText("Get maps", 12, y, boldFont, false);
  kText("over Wi-Fi only", W - 12 - kTextW("over Wi-Fi only", stdFont), y, stdFont, false);
  y += 30;
  if (getting) {   // "busy get <id> <percent>"
    char id[32], *p = mgStatus + 9;
    UInt16 k = 0, pc;
    while (*p && *p != ' ' && k < sizeof(id) - 1) id[k++] = *p++;
    id[k] = 0;
    pc = (UInt16)StrAToI(p); if (pc > 100) pc = 100;
    {   // "busy get <id> <percent> build": the helper makes the map on the Kindle from the downloaded extract
      Boolean build = false; const char *q = p; UInt16 n = StrLen(q);
      if (n >= 6 && !StrCompare(q + n - 6, " build")) build = true;
      StrPrintF(t, build ? "Building %s (a few minutes, keep on): %u%%" : "Getting %s: %u%%", mgNameOf(id), pc);
    }
    kText(t, 12, y, stdFont, false);
    kFrame(12, y + 24, W - 24, 14, 2); kFill(14, y + 26, (Coord)((Int32)(W - 28) * pc / 100), 10, true);
  } else {
    const char *m = mgStatus;
    if (!m[0]) m = "Waiting for the map helper (maps.sh). If this stays, start Palm OS again.";
    else if (!StrCompare(m, "idle")) m = "";
    else if (!StrCompare(m, "busy list")) m = "Fetching the list of maps ...";
    else if (!StrNCompare(m, "busy check ", 11)) { StrPrintF(t, "Checking and unpacking %s ...", mgNameOf(m + 11)); m = t; }
    else if (!StrNCompare(m, "ok ", 3)) m += 3;
    else if (!StrNCompare(m, "error: ", 7)) m += 7;
    ey = wrap(m, 12, y, W - 24, stdFont);
  }
  y = ey > y + 48 ? ey + 8 : y + 48;
  if (!ncat) wrap("No list yet. Connect to Wi-Fi, then tap Refresh.", 12, y, W - 24, stdFont);
  for (i = mgTop; i < ncat && i < mgTop + rows; i++, y += 50) {
    Boolean have = mgState[i][0] == 'h' || mgState[i][0] == 'u' || mgState[i][0] == 'l';
    UInt32 by = mgBytes[i];
    kFill(12, y - 4, W - 24, 1, true);
    kText(mgName[i], 12, y, boldFont, false);
    if (!by) StrCopy(t, "size unknown"); else if (by >= 1048576) StrPrintF(t, "%lu.%lu MB", by / 1048576, by % 1048576 * 10 / 1048576); else StrPrintF(t, "%lu KB", (by + 1023) / 1024);
    StrCat(t, mgState[i][0] == 'u' ? "   Installed, newer in the list" : mgState[i][0] == 'l' ? "   On the Kindle, not in the list" : have ? "   Installed" : "");
    kText(t, 12, y + 22, stdFont, false);
    if (have) { b = kAdd((UInt16)(B_MGDEL + i), "Remove", W - 112, y + 2, 100, 36); b->off = busy; kDrawButton(b, boldFont); }
    if (!have || mgState[i][0] == 'u') {
      b = kAdd((UInt16)(B_MGROW + i), have ? "Update" : "Get", have ? W - 220 : W - 112, y + 2, 100, 36); b->off = busy; kDrawButton(b, boldFont);
    }
  }
  kText("Map data \xA9 OpenStreetMap contributors,", 12, H - 94, stdFont, false);
  kText("Open Database License (ODbL)", 12, H - 72, stdFont, false);
  b = kAdd(B_MDONE, "Done", 12, H - 42, 110, 34); kDrawButton(b, boldFont);
  if (ncat > rows) { b = kAdd(B_MGMORE, "More", (W - 90) / 2, H - 42, 90, 34); kDrawButton(b, boldFont); }
  if (getting) b = kAdd(B_MGSTOP, "Stop", W - 122, H - 42, 110, 34);
  else { b = kAdd(B_MGREF, "Refresh", W - 122, H - 42, 110, 34); b->off = busy; }
  kDrawButton(b, boldFont);
}
static Int16 mapArt(void) { return mapSelHit.cls > 100 ? lbFor((UInt8)(mapSelHit.cls - 100)) : -1; }   // the kept article for the place
static Coord infoH(void) { return (mapSelHit.cls > 100 && plSelTag[0] ? 130 : 108) + (mapArt() >= 0 ? 46 : 0); }   // the panel, with a line for a place's tags and one for its article
static void drawMapInfo(void) {   // the place you tapped, over the bottom of the map
  char t[96];
  Coord y = mB - infoH() + 4;
  KButton *b;
  Boolean place = mapSelHit.cls > 100;
  kFill(0, y - 4, W, infoH(), true); kFill(0, y - 2, W, infoH() - 2, false);
  if (place) { plGlyph(20, y + 12, (UInt8)(mapSelHit.cls - 100), false); if (plSel < plN && plBad(plSel)) plStrike(20, y + 12); }
  kText(mapSelHit.name, place ? 36 : 12, y + 2, boldFont, false);
  StrCopy(t, mapSelHit.cls == 0 ? "Your point" : mapSelHit.cls == 1 ? "On the map" : place ? plKindName[mapSelHit.cls - 100] : clsName(mapSelHit.cls));
  if (place && !StrCompare(t, mapSelHit.name)) t[0] = 0;   // a place without a name: its kind is the name already
  if (fix || lastHave) {   // from where you are: how far, which way (and the degrees, for the compass)
    double d; Int16 br; double la, lo; char u[16];
    fromMap(mapSelHit.mx, mapSelHit.my, &la, &lo);
    leg(fix ? lat : lastLat, fix ? lon : lastLon, la, lo, &d, &br); fmtDist(d, u);
    StrPrintF(t + StrLen(t), "%s%s %s (%d\xB0)%s", t[0] ? ", " : "", u, compassWord(br), br, fix ? "" : " from your last position");
  }
  kText(t, 12, y + 28, stdFont, false);
  if (place && plSelTag[0]) { kText(plSelTag, 12, y + 50, stdFont, false); y += 22; }
  { Int16 a = mapArt();   // the survival pack's article about this kind of place, when it is kept: the Wiki app shows it
    if (a >= 0) { static char at[72]; StrPrintF(at, "Article: %s", lbTitleOf(a)); b = kAdd(B_MART, at, 12, y + 56, W - 24, 40); kDrawButton(b, boldFont); y += 46; } }
  if (mapSelHit.cls != 0) { b = kAdd(B_MSAVE, "Save as point", 12, y + 56, 150, 40); kDrawButton(b, boldFont); }
  b = kAdd(B_MROUTE, "Route here", mapSelHit.cls != 0 ? 170 : 12, y + 56, 130, 40); b->off = rtAsked != 0; kDrawButton(b, boldFont);
  b = kAdd(B_MCLOSE, "Close", W - 98, y + 56, 86, 40); kDrawButton(b, boldFont);
}
static void drawMap(void) {
  KButton *b;
  Coord bw = (W - 24 - 4 * 6) / 5, x = 12;
  static const char *lab[5] = { "-", "+", "Me", "Places", "Region" };
  UInt16 i;
  plSync();
  if (mapSheet == 4) { drawPlaces(); return; }
  if (mapSheet == 3) { drawMapGet(); return; }
  if (mapSheet) { drawMapSheet(); return; }
  if (!mapHave) {
    Coord y = wrap("No map yet. Put a map pack into PALM/Offgrid/maps/<name>/. tools/osmpack makes one from an OpenStreetMap extract.", 12, KTITLE + 14, W - 24, stdFont);
    (void)y;
  } else {
    drawMapArea();
    scaleBar(H - 64);
    if (rtShown()) rtBar();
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
  if (mapSel >= 0 && y >= mB - infoH()) return false;   // the info panel's buttons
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
  if (rtShown() && y >= rtBarY() && y < rtBarY() + 58) return true;   // the route's bar (its button is hit before this)
  if (plHitAt(x, y)) { draw(); return true; }   // a place's symbol
  for (i = 0; i < nmhit; i++) {
    MHit *m = &mhit[i];
    if (x >= m->x - 6 && x < m->x + m->w + 6 && y >= m->y - 6 && y < m->y + m->h + 6 && m->cls >= 45) { mapSelHit = *m; mapSel = (Int16)i; draw(); return true; }
  }
  for (i = 0; i < (UInt16)npts; i++) {   // one of your points
    Int32 px2, py2;
    Coord sx, sy;
    toMap(pts[i].lat, pts[i].lon, &px2, &py2);
    sx = mapSX(px2); sy = mapSY(py2);
    if (x >= sx - 14 && x <= sx + 14 && y >= sy - 14 && y <= sy + 14) {
      MemSet(&mapSelHit, sizeof(mapSelHit), 0);
      StrNCopy(mapSelHit.name, pts[i].name, 40); mapSelHit.cls = 0; mapSelHit.mx = px2; mapSelHit.my = py2;
      mapSel = 0; draw(); return true;
    }
  }
  if (mapSel >= 0) { mapSel = -1; draw(); return true; }
  {   // a spot with nothing on it: a place to go to (Route here)
    Int32 T10 = (Int32)mapT[mapLvl] * 10;
    MemSet(&mapSelHit, sizeof(mapSelHit), 0);
    StrCopy(mapSelHit.name, "Marked place"); mapSelHit.cls = 1;
    mapSelHit.mx = (Int32)(x - mapBx0) * T10 / 256; mapSelHit.my = (Int32)(y - mapBy0) * T10 / 256;
    mapSel = 0; draw();
  }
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
  else if (id == B_MPLACES) { plSync(); mapSheet = plN ? 4 : 1; plTop = 0; }
  else if (id == B_MREGION) mapSheet = 2;
  else if (id == B_MDONE) {
    mapSheet = mapSheet == 3 ? 2 : mapSheet == 1 && plN ? 4 : 0;   // back to Region, to the places list, to the map
    if (!mapHave) { mapFind(); if (npacks && mapLoad(packs[0])) mapCx = mapCy = -1; }   // the first map got: shown at once
  }
  else if (id == B_MGET) { mapSheet = 3; mgTop = 0; mgPoll(); if (StrNCompare(mgStatus, "busy", 4)) mgAsk("list", NULL); }
  else if (id == B_MGREF) mgAsk("list", NULL);
  else if (id == B_MGSTOP) mgAsk("stop", NULL);
  else if (id == B_MGMORE) mgTop = mgTop + mgRows() < ncat ? mgTop + mgRows() : 0;
  else if (id >= B_MGROW && id < B_MGROW + MAXCAT) mgAsk("get", mgId[id - B_MGROW]);
  else if (id >= B_MGDEL && id < B_MGDEL + MAXCAT) {
    UInt16 k = id - B_MGDEL;
    if (kCustomAlert(AskAlert, mgName[k], NULL, NULL) == 0) {
      if (mapHave && !StrCompare(mgId[k], mapPack)) { mapClose(); mapHave = false; mapPack[0] = 0; mapSel = -1; }   // its files go
      mgAsk("remove", mgId[k]);
    }
  }
  else if (id == B_MSAVE) mapSavePoint();
  else if (id == B_MCLOSE) mapSel = -1;
  else if (id == B_MROUTE) { if (!rtAsked) rtAsk(mapSelHit.mx, mapSelHit.my); mapSel = -1; }
  else if (id == B_MRCLEAR) rtClear();
  else if (id == B_MART) { lbOpenRow(mapArt()); return true; }
  else if (id >= B_MCAT && id < B_MCAT + 16) mapHide ^= 1UL << (id - B_MCAT);
  else if (plButton(id)) { }
  else if (id >= B_MPACK && id < B_MPACK + MAXPACK) { if (mapLoad(packs[id - B_MPACK])) { mapCx = mapCy = -1; mapSheet = 0; if (rtN) rtLoad(); } }   // the route in this pack's numbers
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
