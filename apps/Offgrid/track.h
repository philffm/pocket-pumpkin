// track.h: recording a track, the app's side (included by offgrid.c after map.h). The recording itself is offgrid.sh's
// (pumpkinos-kindle), so it goes on with Offgrid closed and the screen off. The app writes PALM/Offgrid/record
// "START MODE STATE" (MODE normal or light, STATE rec, pause or stop), shows what PALM/Offgrid/track.csv holds, draws it on the
// map, lists the kept tracks (PALM/Offgrid/tracks/START.csv, the last ten, kept there by the helper on Stop), exports GPX 1.1
// (PALM/Offgrid/track-YYYY-MM-DD-HHMM.gpx, by the start in local time) and shows what recording costs from PALM/Offgrid/recpower.
// track.csv: "start,START", then "unix,lat,lon,alt" (alt may be empty) and "seg,unix" before a new piece. A line that does not
// read as one of these (one cut by a power cut) is skipped. The app never writes track.csv; it only copies it when the helper
// does not run.
#define TRCAP 24000UL      // points drawn of one track (the helper keeps 20000 at most)
#define TKMAX 12
enum { B_REC = 140, B_RPAUSE, B_RSTOP, B_RNORMAL, B_RLIGHT, B_RTRACKS, B_RGPX, B_RDONE, B_RUP, B_RDOWN,
       B_RMAP = 150, B_RXP = 165, B_RDEL = 180 };
enum { R_OFF, R_ON, R_PAUSE, R_STOPPING };

typedef struct {
  Int32 *la, *lo;          // millionths of a degree
  UInt8 *sg;               // 1: a new piece starts at this point
  UInt32 n, cap, pts;      // drawn, room, points in all
  UInt32 start, first, lastT, secs;
  double dist, climb;
  Int32 lastLa, lastLo, base;
  Boolean haveBase, segNext;
} Trk;
static Trk trCur, trOld;   // the recording; a kept track shown on the map
static UInt32 trOff;       // bytes of track.csv read so far
static UInt8 recState, recMode;   // recMode: 0 Normal (stay awake), 1 Light (let the Kindle sleep)
static UInt32 recStart, recAsked;
static UInt32 trShown;     // the kept track on the map (its start), 0: none
static Boolean tkSheet;    // the list of kept tracks is open
static UInt32 tkStart[TKMAX], tkPts[TKMAX], tkSecs[TKMAX];
static double tkDist[TKMAX];
static UInt16 tkN, tkTop;
static char pwText[64];

// ------------------------------------------------------------------ dates (no time zone in TimSecondsToDateTime here: see tz.h)
static void civil(Int32 z, Int32 *y, Int32 *m, Int32 *d) {   // days since 1970-01-01 to a date
  Int32 era, doe, yoe, doy, mp;
  z += 719468;
  era = (z >= 0 ? z : z - 146096) / 146097;
  doe = z - era * 146097;
  yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  mp = (5 * doy + 2) / 153;
  *d = doy - (153 * mp + 2) / 5 + 1;
  *m = mp < 10 ? mp + 3 : mp - 9;
  *y = yoe + era * 400 + (*m <= 2);
}
static void isoTime(UInt32 unix, char *out) {   // UTC, as GPX wants it
  Int32 y, m, d, s = (Int32)(unix % 86400);
  civil((Int32)(unix / 86400), &y, &m, &d);
  StrPrintF(out, "%04ld-%02ld-%02ldT%02ld:%02ld:%02ldZ", y, m, d, s / 3600, (s / 60) % 60, s % 60);
}
static void localDate(UInt32 unix, char *out, Boolean file) {   // "Fri 15 Jan 09:00", or "2027-01-15-0900" for a file name
  Int32 l = (Int32)unix + tzSecs(), days = l / 86400, s = l % 86400, y, m, d;
  if (s < 0) { s += 86400; days--; }
  civil(days, &y, &m, &d);
  if (file) StrPrintF(out, "%04ld-%02ld-%02ld-%02ld%02ld", y, m, d, s / 3600, (s / 60) % 60);
  else StrPrintF(out, "%s %ld %s %02ld:%02ld", kDay[((days % 7) + 11) % 7], d, kMon[m], s / 3600, (s / 60) % 60);
}
static void fmtHours(UInt32 s, char *out) { StrPrintF(out, "%lu:%02lu h", s / 3600, (s / 60) % 60); }
static void fmtMicro(Int32 v, char *out) { UInt32 a = (UInt32)(v < 0 ? -v : v); StrPrintF(out, "%s%lu.%06lu", v < 0 ? "-" : "", a / 1000000, a % 1000000); }

// ------------------------------------------------------------------ reading track files
static Boolean trDeg(const char **pp, const char *e, Int32 *out) {   // "-12.345678" to millionths
  const char *p = *pp;
  Boolean neg = false;
  Int32 w = 0, f = 0;
  Int16 ni = 0, nd = 0;
  if (p < e && *p == '-') { neg = true; p++; }
  while (p < e && *p >= '0' && *p <= '9' && ni < 4) { w = w * 10 + (*p++ - '0'); ni++; }
  if (!ni || w > 180 || p >= e || *p != '.') return false;
  p++;
  while (p < e && *p >= '0' && *p <= '9') { if (nd < 6) { f = f * 10 + (*p - '0'); nd++; } p++; }
  if (!nd) return false;
  while (nd < 6) { f *= 10; nd++; }
  *out = neg ? -(w * 1000000 + f) : w * 1000000 + f;
  *pp = p;
  return true;
}
// one line p..e (no newline): 0 not one of ours, 1 a point, 2 "seg", 3 "start"
static UInt8 trLine(const char *p, const char *e, UInt32 *t, Int32 *la, Int32 *lo, Int32 *ele, Boolean *hasEle) {
  UInt32 v = 0;
  Int16 nd = 0;
  UInt8 kind = 1;
  if (e - p > 6 && !StrNCompare(p, "start,", 6)) { kind = 3; p += 6; }
  else if (e - p > 4 && !StrNCompare(p, "seg,", 4)) { kind = 2; p += 4; }
  while (p < e && *p >= '0' && *p <= '9' && nd < 10) { v = v * 10 + (UInt32)(*p++ - '0'); nd++; }
  if (nd < 9) return 0;
  *t = v;
  if (kind != 1) return p == e ? kind : 0;
  if (p >= e || *p++ != ',' || !trDeg(&p, e, la) || p >= e || *p++ != ',' || !trDeg(&p, e, lo) || p >= e || *p++ != ',') return 0;
  *hasEle = false;
  if (p < e) {
    Boolean neg = false;
    Int32 el = 0;
    nd = 0;
    if (*p == '-') { neg = true; p++; }
    while (p < e && *p >= '0' && *p <= '9' && nd < 6) { el = el * 10 + (*p++ - '0'); nd++; }
    if (!nd || p != e) return 0;
    *ele = neg ? -el : el; *hasEle = true;
  }
  if (*la > 90000000 || *la < -90000000 || (*la == 0 && *lo == 0)) return 0;
  return 1;
}
static UInt32 bigLen(const char *s) { const char *p = s; while (*p) p++; return (UInt32)(p - s); }   // StrLen is 16 bits
static void trFree(Trk *k) {
  if (k->la) MemPtrFree(k->la);
  if (k->lo) MemPtrFree(k->lo);
  if (k->sg) MemPtrFree(k->sg);
  MemSet(k, sizeof(Trk), 0);
}
static Boolean trGrow(Trk *k) {
  UInt32 cap = k->cap ? k->cap * 2 : 1024;
  Int32 *a, *b;
  UInt8 *s;
  if (cap > TRCAP) cap = TRCAP;
  if (cap <= k->cap) return false;
  a = MemPtrNew(cap * 4); b = MemPtrNew(cap * 4); s = MemPtrNew(cap);
  if (!a || !b || !s) { if (a) MemPtrFree(a); if (b) MemPtrFree(b); if (s) MemPtrFree(s); return false; }
  if (k->n) { MemMove(a, k->la, k->n * 4); MemMove(b, k->lo, k->n * 4); MemMove(s, k->sg, k->n); }
  if (k->la) MemPtrFree(k->la);
  if (k->lo) MemPtrFree(k->lo);
  if (k->sg) MemPtrFree(k->sg);
  k->la = a; k->lo = b; k->sg = s; k->cap = cap;
  return true;
}
static void trAdd(Trk *k, UInt32 t, Int32 la, Int32 lo, Int32 ele, Boolean hasEle) {
  Boolean cont = k->pts && !k->segNext;
  if (cont) {
    double d; Int16 br;
    leg(k->lastLa / 1000000.0, k->lastLo / 1000000.0, la / 1000000.0, lo / 1000000.0, &d, &br);
    k->dist += d;
    if (t > k->lastT) k->secs += t - k->lastT;
  }
  if (!k->pts) k->first = t;
  if (hasEle) {   // climb: rises of more than 3 m from the lowest since
    if (!k->haveBase) { k->base = ele; k->haveBase = true; }
    else if (ele > k->base + 3) { k->climb += ele - k->base; k->base = ele; }
    else if (ele < k->base) k->base = ele;
  }
  if (k->n < k->cap || trGrow(k)) { k->la[k->n] = la; k->lo[k->n] = lo; k->sg[k->n] = !cont; k->n++; }
  k->pts++; k->lastT = t; k->lastLa = la; k->lastLo = lo; k->segNext = false;
}
static UInt32 trParse(Trk *k, char *d, UInt32 len) {   // whole lines only; returns the bytes taken
  char *p = d, *end = d + len;
  UInt32 used = 0;
  while (p < end) {
    char *e = p, *le;
    UInt32 t; Int32 la, lo, el = 0; Boolean he = false; UInt8 kd;
    while (e < end && *e != '\n') e++;
    if (e >= end) break;   // no newline yet: the helper is writing it, or a power cut cut it
    le = e; if (le > p && le[-1] == '\r') le--;
    kd = trLine(p, le, &t, &la, &lo, &el, &he);
    if (kd == 1) trAdd(k, t, la, lo, el, he);
    else if (kd == 2) k->segNext = true;
    else if (kd == 3 && !k->start) k->start = t;
    p = e + 1; used = (UInt32)(p - d);
  }
  return used;
}
static Boolean trRead(Trk *k, const char *path, UInt32 *off) {   // what is new in the file since *off: true when anything changed
  FileRef f;
  UInt32 size = 0, got = 0, n;
  char *d;
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) {
    if (k->pts || k->start) { trFree(k); *off = 0; return true; }
    return false;
  }
  Boolean reset = false;
  VFSFileSize(f, &size);
  if (size < *off) { trFree(k); *off = 0; reset = true; }   // written anew (thinned when full)
  if (size == *off || size - *off > 4000000UL || (d = MemPtrNew(size - *off + 1)) == NULL) { VFSFileClose(f); return reset; }
  VFSFileSeek(f, vfsOriginBeginning, *off);
  VFSFileRead(f, size - *off, d, &got);
  VFSFileClose(f);
  n = trParse(k, d, got);
  *off += n;
  MemPtrFree(d);
  return n > 0;
}
static void trPathOf(UInt32 start, char *out) { StrPrintF(out, BASE "/tracks/%lu.csv", start); }
static Boolean trLoadKept(Trk *k, UInt32 start) { char p[64]; UInt32 off = 0; trFree(k); trPathOf(start, p); trRead(k, p, &off); return k->pts > 0; }

// ------------------------------------------------------------------ the record file and the kept tracks
static void recLoad(void) {   // PALM/Offgrid/record "START MODE STATE"
  char *d = readMax(BASE "/record", 200), *p;
  UInt8 was = recState;
  if (!d) { recState = R_OFF; return; }
  p = d;
  recStart = (UInt32)StrAToI(p);
  while (*p && *p != ' ') p++;
  while (*p == ' ') p++;
  if (!StrNCompare(p, "light", 5)) recMode = 1; else if (!StrNCompare(p, "normal", 6)) recMode = 0;
  while (*p && *p != ' ') p++;
  while (*p == ' ') p++;
  recState = !StrNCompare(p, "rec", 3) ? R_ON : !StrNCompare(p, "pause", 5) ? R_PAUSE : !StrNCompare(p, "stop", 4) ? R_STOPPING : R_OFF;
  if (!recStart) recState = R_OFF;
  if (recState == R_STOPPING && was != R_STOPPING) recAsked = TimGetTicks() | 1;
  MemPtrFree(d);
}
static void recWrite(const char *st) {
  char t[48];
  StrPrintF(t, "%lu %s %s\n", recStart, recMode ? "light" : "normal", st);
  putAtomic("record", t);
}
static void tkList(void) {   // PALM/Offgrid/tracks/START.csv, newest first
  FileRef dir;
  FileInfoType info;
  UInt32 it = vfsIteratorStart;
  char fn[40];
  UInt16 i, j;
  tkN = 0;
  if (vol == 0xffff || VFSFileOpen(vol, BASE "/tracks", vfsModeRead, &dir) != errNone) return;
  info.nameP = fn; info.nameBufLen = sizeof(fn);
  while (it != vfsIteratorStop && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
    UInt16 l = StrLen(fn), k;
    UInt32 s = 0;
    Boolean ok = l > 4 && l < 16 && !StrCompare(fn + l - 4, ".csv");
    for (k = 0; ok && k < l - 4; k++) { if (fn[k] < '0' || fn[k] > '9') ok = false; else s = s * 10 + (UInt32)(fn[k] - '0'); }
    if (!ok || !s) continue;
    if (tkN < TKMAX) tkStart[tkN++] = s;
    else { for (j = 0, k = 0; j < tkN; j++) if (tkStart[j] < tkStart[k]) k = j; if (s > tkStart[k]) tkStart[k] = s; }
  }
  VFSFileClose(dir);
  for (i = 1; i < tkN; i++) for (j = i; j > 0 && tkStart[j] > tkStart[j - 1]; j--) { UInt32 t = tkStart[j]; tkStart[j] = tkStart[j - 1]; tkStart[j - 1] = t; }
  for (i = 0; i < tkN; i++) {   // their numbers: each file read once here
    Trk k;
    MemSet(&k, sizeof(k), 0);
    trLoadKept(&k, tkStart[i]);
    tkPts[i] = k.pts; tkDist[i] = k.dist; tkSecs[i] = k.secs;
    trFree(&k);
  }
}
static void tkDelete(UInt32 start) {
  char p[64];
  trPathOf(start, p);
  VFSFileDelete(vol, p);
  if (trShown == start) { trShown = 0; trFree(&trOld); }
}
// the helper does not run: the app keeps the track itself (a copy, then the original goes), as the helper would
static void trKeepSelf(void) {
  char *d = readMax(BASE "/track.csv", 4000000UL), p[64];
  if (d) {
    Trk k;
    UInt32 len = bigLen(d);
    MemSet(&k, sizeof(k), 0);
    trParse(&k, d, len);
    if (k.pts) {
      VFSDirCreate(vol, BASE "/tracks");
      trPathOf(recStart, p);
      kWriteFile(BASE "/tracks", p, d, len);
    }
    trFree(&k);
    MemPtrFree(d);
  }
  VFSFileDelete(vol, BASE "/track.csv");
  VFSFileDelete(vol, BASE "/record");
  tkList();
  while (tkN > 10) { tkDelete(tkStart[tkN - 1]); tkN--; }
}
static void recBegin(void) {
  trFree(&trCur); trOff = 0;
  recStart = nowS; recState = R_ON;
  recWrite("rec");   // the helper keeps a track.csv left from another recording before it starts this one
}
static void recEnd(void) {
  if (helperAlive()) { recWrite("stop"); recState = R_STOPPING; recAsked = TimGetTicks() | 1; }
  else { trKeepSelf(); recState = R_OFF; trFree(&trCur); trOff = 0; }
}

// ------------------------------------------------------------------ the battery: PALM/Offgrid/recpower
// "start START unix cap cur" (the first sample of the recording), then "unix cap cur" every 5 min; cap in %, cur raw sysfs.
static void pwRate(void) {
  char *d = readMax(BASE "/recpower", 8000), *p, *last = NULL;
  UInt32 s0, t0, t1;
  Int32 c0, c1;
  pwText[0] = 0;
  if (!d) return;
  if (StrNCompare(d, "start ", 6)) { MemPtrFree(d); return; }
  p = d + 6;
  s0 = (UInt32)StrAToI(p); while (*p && *p != ' ') p++; while (*p == ' ') p++;
  t0 = (UInt32)StrAToI(p); while (*p && *p != ' ') p++; while (*p == ' ') p++;
  c0 = *p == '-' ? -1 : StrAToI(p);
  for (p = d; *p; p++) if (*p == '\n' && p[1] >= '0' && p[1] <= '9') last = p + 1;
  if (last && *last >= '0' && *last <= '9') {
    p = last; t1 = (UInt32)StrAToI(p); while (*p && *p != ' ') p++; while (*p == ' ') p++;
    c1 = *p == '-' ? -1 : StrAToI(p);
  } else { t1 = t0; c1 = c0; }
  if (s0 != recStart && recState != R_OFF) { MemPtrFree(d); return; }   // another recording's
  if (c0 < 0 || c1 < 0) StrCopy(pwText, "battery level not readable");
  else if (t1 < t0 + 1800) StrCopy(pwText, "measuring, shown after 30 min");
  else if (c1 > c0) StrCopy(pwText, "charging meanwhile");
  else {
    char h[16];
    UInt32 r10 = (UInt32)(c0 - c1) * 36000UL / (t1 - t0);
    fmtHours(t1 - t0, h);
    if (c1 == c0) StrPrintF(pwText, "no drop yet in %s", h);
    else StrPrintF(pwText, "about %lu.%lu%%/h, %ld%% in %s", r10 / 10, r10 % 10, c0 - c1, h);
  }
  MemPtrFree(d);
}

// ------------------------------------------------------------------ GPX 1.1: <trk><trkseg><trkpt> with <ele> and <time>
static FileRef gxF;
static char gxBuf[4096];
static UInt16 gxN;
static Boolean gxOk;
static void gxFlush(void) { UInt32 w = 0; if (gxN && gxOk) { VFSFileWrite(gxF, gxN, gxBuf, &w); if (w != gxN) gxOk = false; } gxN = 0; }
static void gxPut(const char *s) { UInt16 l = StrLen(s); if (gxN + l >= sizeof(gxBuf)) gxFlush(); MemMove(gxBuf + gxN, s, l); gxN += l; }
// src: the track's file; out: the file name written (in PALM/Offgrid); returns the points written, 0 when nothing was
static UInt32 trGpx(const char *src, UInt32 start, char *out) {
  char *d = readMax(src, 4000000UL), *p, *end, path[64], tmp[68], line[200], a[24], b[24], tm[24];
  UInt32 n = 0;
  Boolean inSeg = false, segNext = false;
  out[0] = 0;
  if (!d) return 0;
  StrCopy(out, "track-"); localDate(start, out + 6, true); StrCat(out, ".gpx");
  StrPrintF(path, BASE "/%s", out); StrPrintF(tmp, BASE "/%s.tmp", out);
  VFSFileDelete(vol, tmp);
  if (VFSFileCreate(vol, tmp) != errNone || VFSFileOpen(vol, tmp, vfsModeWrite, &gxF) != errNone) { MemPtrFree(d); out[0] = 0; return 0; }
  gxN = 0; gxOk = true;
  isoTime(start, tm);
  localDate(start, a, false);
  gxPut("<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<gpx version=\"1.1\" creator=\"Offgrid\" xmlns=\"http://www.topografix.com/GPX/1/1\">\n");
  StrPrintF(line, "  <metadata><time>%s</time></metadata>\n  <trk>\n    <name>Offgrid %s</name>\n", tm, a); gxPut(line);
  end = d + bigLen(d);
  for (p = d; p < end; ) {
    char *e = p, *le;
    UInt32 t; Int32 la, lo, el = 0; Boolean he = false; UInt8 kd;
    while (e < end && *e != '\n') e++;
    if (e >= end) break;
    le = e; if (le > p && le[-1] == '\r') le--;
    kd = trLine(p, le, &t, &la, &lo, &el, &he);
    if (kd == 2) segNext = true;
    else if (kd == 1) {
      if (!inSeg || segNext) { if (inSeg) gxPut("    </trkseg>\n"); gxPut("    <trkseg>\n"); inSeg = true; segNext = false; }
      fmtMicro(la, a); fmtMicro(lo, b); isoTime(t, tm);
      if (he) StrPrintF(line, "      <trkpt lat=\"%s\" lon=\"%s\"><ele>%ld</ele><time>%s</time></trkpt>\n", a, b, el, tm);
      else StrPrintF(line, "      <trkpt lat=\"%s\" lon=\"%s\"><time>%s</time></trkpt>\n", a, b, tm);
      gxPut(line); n++;
    }
    p = e + 1;
  }
  if (inSeg) gxPut("    </trkseg>\n");
  gxPut("  </trk>\n</gpx>\n");
  gxFlush();
  VFSFileClose(gxF);
  MemPtrFree(d);
  if (!gxOk || !n) { VFSFileDelete(vol, tmp); out[0] = 0; return 0; }
  if (VFSFileRename(vol, tmp, path) != errNone) { VFSFileDelete(vol, path); VFSFileRename(vol, tmp, path); }   // PumpkinOS: a full path
  return n;
}
static void trExport(Boolean current, UInt32 start) {   // the recording (current), else the kept track of that start
  static char msg[160];
  char src[64], name[40];
  UInt32 n;
  if (current) StrCopy(src, BASE "/track.csv"); else trPathOf(start, src);
  n = trGpx(src, current ? recStart : start, name);
  if (n) StrPrintF(msg, "Saved PALM/Offgrid/%s (%lu point%s).", name, n, n == 1 ? "" : "s");
  else StrCopy(msg, "No track to save: no point recorded yet.");
  kCustomAlert(InfoAlert, msg, NULL, NULL);
}
static void trExportMenu(void) {   // menu: the recording, else the newest kept track
  if (trCur.pts && recState != R_OFF) { trExport(true, 0); return; }
  tkList();
  if (tkN) trExport(false, tkStart[0]);
  else kCustomAlert(InfoAlert, "No track yet. Record one in Trip.", NULL, NULL);
}

// ------------------------------------------------------------------ on the map
// the track: a row of black dots on white (a route is a solid line with white dashes); a kept track: white dots in black rings.
// A flag where it starts.
static void trDots(const Trk *k, Boolean hollow) {
  Int32 T10 = (Int32)mapT[mapLvl] * 10, px = 0, py = 0;
  double carry = 0;
  UInt32 i;
  Boolean have = false;
  for (i = 0; i < k->n; i++) {
    Int32 x, y, ax, ay;
    double len, pos, dx, dy;
    toMap(k->la[i] / 1000000.0, k->lo[i] / 1000000.0, &x, &y);
    ax = mapBx0 + x * 256 / T10; ay = mapBy0 + y * 256 / T10;
    if (!have || k->sg[i]) { px = ax; py = ay; have = true; carry = 0; continue; }
    dx = ax - px; dy = ay - py;
    if (dx * dx + dy * dy < 4) continue;   // the same pixel: on to the next point from here
    len = sqrt_(dx * dx + dy * dy);
    if (!((px < mL - 10 && ax < mL - 10) || (px > mR + 10 && ax > mR + 10) || (py < mT - 10 && ay < mT - 10) || (py > mB + 10 && ay > mB + 10))) {
      for (pos = 12 - carry; pos <= len; pos += 12) {
        Coord cx = (Coord)(px + dx * pos / len), cy = (Coord)(py + dy * pos / len);
        if (cx < mL - 6 || cx > mR + 6 || cy < mT - 6 || cy > mB + 6) continue;
        if (hollow) { disc_(cx, cy, 6, true); disc_(cx, cy, 3, false); }
        else { disc_(cx, cy, 6, false); disc_(cx, cy, 4, true); }
      }
    }
    { Int32 k12 = (Int32)((len + carry) / 12); carry = len + carry - k12 * 12; }
    px = ax; py = ay;
  }
}
static Boolean trFlagAt(const Trk *k, Coord *sx, Coord *sy) {
  Int32 x, y, T10 = (Int32)mapT[mapLvl] * 10, ax, ay;
  if (!k->n) return false;
  toMap(k->la[0] / 1000000.0, k->lo[0] / 1000000.0, &x, &y);
  ax = mapBx0 + x * 256 / T10; ay = mapBy0 + y * 256 / T10;
  if (ax < mL - 30 || ax > mR + 30 || ay < mT - 30 || ay > mB + 30) return false;
  *sx = (Coord)ax; *sy = (Coord)ay;
  return true;
}
static void trFlag(const Trk *k) {   // a pole and a black pennant, on white
  Coord x, y, r;
  if (!trFlagAt(k, &x, &y)) return;
  kFill(x - 4, y - 30, 26, 34, false);
  kFill(x - 1, y - 28, 3, 30, true);
  for (r = 0; r < 17; r++) kFill(x + 2, y - 28 + r, 18 - (r < 8 ? 8 - r : r - 8) * 2, 1, true);
  disc_(x, y, 3, true);
}
static void trAvoid(void) {   // the flags: no label over them
  Coord x, y;
  if (trFlagAt(&trCur, &x, &y)) mapAvoid(x - 4, y - 30, 26, 34);
  if (trShown && trFlagAt(&trOld, &x, &y)) mapAvoid(x - 4, y - 30, 26, 34);
}
static void trDrawMap(void) {
  if (trShown && trOld.n) { trDots(&trOld, true); trFlag(&trOld); }
  if (trCur.n) { trDots(&trCur, false); trFlag(&trCur); }
}

// ------------------------------------------------------------------ the Trip view
// what the helper gets from the node: PALM/Mesh/fix "WHEN GOT ..." (meshd); bold when nothing can be recorded from it
static Boolean posText(char *out) {
  char *d = readMax(MESH "/fix", 200), *p;
  UInt32 w, g;
  Int32 age;
  if (!d) {
    if (!haveFile) StrCopy(out, "Node: not connected. Open Mesh first.");
    else if (gpsKnown && !gpsOn) StrCopy(out, "Node: GPS is off. Menu: GPS on.");
    else StrCopy(out, "Node: no position yet.");
    return true;
  }
  p = d; w = (UInt32)StrAToI(p);
  while (*p && *p != ' ') p++;
  while (*p == ' ') p++;
  g = (UInt32)StrAToI(p);
  MemPtrFree(d);
  age = (Int32)(nowS - g);
  if (age < 0) age = 0;
  if (age > 120) { if (age < 5400) StrPrintF(out, "Node: last position %ld min ago, too old.", (age + 30) / 60); else StrCopy(out, "Node: no new position for long."); return true; }
  if ((Int32)(g - w) > 120 || (Int32)(w - g) > 120) { StrCopy(out, "Node: its fix time is off (check the clock)."); return true; }
  StrPrintF(out, "Node: position %ld s ago.", age);
  return false;
}
static void trNum(const char *label, const char *val, Coord x, Coord y) { kText(label, x, y, stdFont, false); kText(val, x, y + 20, largeBoldFont, false); }
static void tkDraw(void) {
  Coord y = KTITLE + 10;
  UInt16 i, rows = (UInt16)((H - 52 - (KTITLE + 44)) / 52);
  KButton *b;
  kText("Kept tracks (the last ten)", 12, y, boldFont, false); y += 34;
  if (tkTop >= tkN) tkTop = 0;
  if (!tkN) wrap("None yet. Stop a recording and it is kept here.", 12, y, W - 24, stdFont);
  for (i = tkTop; i < tkN && i < tkTop + rows; i++, y += 52) {
    char t[40], u[56], dist[16], h[16];
    localDate(tkStart[i], t, false);
    kText(t, 12, y + 2, boldFont, false);
    fmtDist(tkDist[i], dist); fmtHours(tkSecs[i], h);
    StrPrintF(u, "%s, %s, %lu pts", dist, h, tkPts[i]);
    if (kTextW(u, stdFont) > W - 196 - 18) StrPrintF(u, "%s, %s", dist, h);   // no room for the points
    kText(u, 12, y + 24, stdFont, false);
    b = kAdd((UInt16)(B_RMAP + i), "Map", W - 196, y + 4, 60, 36); b->inv = trShown == tkStart[i]; kDrawButton(b, boldFont);
    b = kAdd((UInt16)(B_RXP + i), "GPX", W - 130, y + 4, 60, 36); kDrawButton(b, boldFont);
    b = kAdd((UInt16)(B_RDEL + i), "Del", W - 64, y + 4, 52, 36); kDrawButton(b, boldFont);
    kFill(12, y + 48, W - 24, 1, true);
  }
  b = kAdd(B_RDONE, "Done", 12, H - 42, 120, 34); kDrawButton(b, boldFont);
  if (tkN > rows) {
    b = kAdd(B_RUP, "Up", W - 162, H - 42, 72, 34); b->off = tkTop == 0; kDrawButton(b, boldFont);
    b = kAdd(B_RDOWN, "Down", W - 84, H - 42, 72, 34); b->off = tkTop + rows >= tkN; kDrawButton(b, boldFont);
  }
}
static void drawTrip(void) {
  char t[48], u[24];
  Coord y = KTITLE + 8, cw = (W - 24) / 2;
  KButton *b;
  const char *st = recState == R_ON ? "Recording" : recState == R_PAUSE ? "Paused" : recState == R_STOPPING ? "Saving ..." : "Not recording";
  if (tkSheet) { tkDraw(); return; }
  kText("Track", 12, y, largeBoldFont, false);
  { Coord w = kTextW(st, boldFont) + 16, x = W - 12 - w;
    if (recState == R_ON) { kFill(x, y + 2, w, 26, true); kText(st, x + 8, y + 5, boldFont, true); }
    else { kFrame(x, y + 2, w, 26, 2); kText(st, x + 8, y + 5, boldFont, false); } }
  y += 36;
  if (recState != R_OFF) {
    fmtDist(trCur.dist, u); trNum("Distance", u, 12, y);
    fmtHours(trCur.secs, t); trNum("Time", t, 12 + cw, y); y += 54;
    StrPrintF(t, "%lu", trCur.pts); trNum("Points", t, 12, y);
    StrPrintF(t, "%ld m", (Int32)trCur.climb); trNum("Climb", t, 12 + cw, y); y += 56;
    localDate(recStart, u, false);
    if (trCur.secs > 60 && trCur.dist > 50) { Int32 kmh10 = (Int32)(trCur.dist / trCur.secs * 36); StrPrintF(t, "Since %s, %ld.%ld km/h", u + 4, kmh10 / 10, kmh10 % 10); }
    else StrPrintF(t, "Since %s", u + 4);
    kText(t, 12, y, stdFont, false); y += 22;
    if (!helperKnown()) kText("The background helper is not running!", 12, y, boldFont, false);
    else { char q[64]; Boolean bad = posText(q); kText(q, 12, y, bad ? boldFont : stdFont, false); }
    y += 22;
  } else {
    y = wrap("Records where you go, also with Offgrid closed and the screen off, from your Mesh node's GPS.", 12, y, W - 24, stdFont) + 6;
  }
  pwRate();
  if (pwText[0] && recState == R_OFF) { kText("Battery, the last recording:", 12, y, stdFont, false); kText(pwText, 12, y + 22, boldFont, false); y += 22; }
  else if (pwText[0]) { kText("Battery: ", 12, y, stdFont, false); kText(pwText, 12 + kTextW("Battery: ", stdFont), y, boldFont, false); }
  y += 30;
  if (recState == R_OFF) { b = kAdd(B_REC, "Record", 12, y, W - 24, 52); kDrawButton(b, largeBoldFont); }
  else if (recState != R_STOPPING) {
    b = kAdd(B_RPAUSE, recState == R_PAUSE ? "Go on" : "Pause", 12, y, cw - 4, 52); b->inv = recState == R_PAUSE; kDrawButton(b, largeBoldFont);
    b = kAdd(B_RSTOP, "Stop", 20 + cw, y, cw - 8, 52); kDrawButton(b, largeBoldFont);
  }
  y += recState == R_OFF ? 62 : 58;
  kText("Kindle:", 12, y + 8, boldFont, false);
  { Coord x = 12 + kTextW("Kindle:", boldFont) + 10, bw = (W - 12 - x - KGAP) / 2;
    b = kAdd(B_RNORMAL, "Stay awake", x, y, bw, 36); b->inv = recMode == 0; kDrawButton(b, boldFont);
    b = kAdd(B_RLIGHT, "Light", x + bw + KGAP, y, bw, 36); b->inv = recMode == 1; kDrawButton(b, boldFont); }
  y += 42;
  if (!helperKnown() && recState == R_OFF) wrap("The background helper is not running: nothing is recorded.", 12, y, W - 24, boldFont);
  else if (!helperKnown()) wrap("Nothing is recorded: start Palm OS again.", 12, y, W - 24, boldFont);
  else if (recMode == 0) wrap("Node connected, Kindle awake, also with Offgrid closed: uses more battery.", 12, y, W - 24, stdFont);
  else wrap("The Kindle sleeps as set: nothing is recorded then, and sleep may cut the link to your node.", 12, y, W - 24, stdFont);
  b = kAdd(B_RTRACKS, "Tracks", W - 190, H - 42, 96, 34); kDrawButton(b, boldFont);
  b = kAdd(B_RGPX, "GPX", W - 86, H - 42, 74, 34); b->off = !trCur.pts || recState == R_OFF; kDrawButton(b, boldFont);
}
static Boolean trButton(UInt16 id) {   // true when handled
  if (id == B_REC) { recBegin(); }
  else if (id == B_RPAUSE) { if (recState == R_ON) { recState = R_PAUSE; recWrite("pause"); } else if (recState == R_PAUSE) { recState = R_ON; recWrite("rec"); } }
  else if (id == B_RSTOP) recEnd();
  else if (id == B_RNORMAL || id == B_RLIGHT) {
    recMode = id == B_RLIGHT;
    writeAll(BASE "/recmode", recMode ? "light\n" : "normal\n");
    if (recState == R_ON) recWrite("rec"); else if (recState == R_PAUSE) recWrite("pause");
  }
  else if (id == B_RTRACKS) { tkSheet = true; tkTop = 0; tkList(); }
  else if (id == B_RDONE) tkSheet = false;
  else if (id == B_RUP) { UInt16 r = (UInt16)((H - 52 - (KTITLE + 44)) / 52); tkTop = tkTop > r ? tkTop - r : 0; }
  else if (id == B_RDOWN) tkTop += (UInt16)((H - 52 - (KTITLE + 44)) / 52);
  else if (id == B_RGPX) { trExport(true, 0); }
  else if (id >= B_RMAP && id < B_RMAP + TKMAX && id - B_RMAP < tkN) {
    UInt32 s = tkStart[id - B_RMAP];
    if (trShown == s) { trShown = 0; trFree(&trOld); }
    else if (trLoadKept(&trOld, s)) { trShown = s; tkSheet = false; view = V_MAP; mapSel = -1; mapFollow = false;   // the map goes to it
      { Int32 x, y; toMap(trOld.la[0] / 1000000.0, trOld.lo[0] / 1000000.0, &x, &y); mapCx = x; mapCy = y; } }
  }
  else if (id >= B_RXP && id < B_RXP + TKMAX && id - B_RXP < tkN) trExport(false, tkStart[id - B_RXP]);
  else if (id >= B_RDEL && id < B_RDEL + TKMAX && id - B_RDEL < tkN) {
    char t[40];
    localDate(tkStart[id - B_RDEL], t, false);
    if (kCustomAlert(DelTrackAlert, t, NULL, NULL) == 0) { tkDelete(tkStart[id - B_RDEL]); tkList(); }
  }
  else return false;
  draw();
  return true;
}
// every few seconds: the record file and what is new in track.csv; true when the Trip view should be drawn again
static Boolean trPoll(void) {
  UInt8 was = recState;
  UInt32 pts = trCur.pts;
  Boolean ch;
  recLoad();
  if (recState == R_OFF && was == R_STOPPING) { trFree(&trCur); trOff = 0; recAsked = 0; if (tkSheet) tkList(); return true; }
  if (recState == R_STOPPING && recAsked && TimGetTicks() - recAsked > 30 * SysTicksPerSecond() && !helperAlive()) {   // the helper went away
    trKeepSelf(); recState = R_OFF; trFree(&trCur); trOff = 0; recAsked = 0; return true;
  }
  if (recState == R_OFF && trCur.pts) { trFree(&trCur); trOff = 0; return true; }   // the record file went
  if (recState != R_OFF && trCur.start && trCur.start != recStart) { trFree(&trCur); trOff = 0; }   // another recording's file
  ch = recState != R_OFF ? trRead(&trCur, BASE "/track.csv", &trOff) : false;
  if (trCur.start && trCur.start != recStart) { trFree(&trCur); trOff = 0; ch = true; }   // left from before: the helper keeps it first
  return was != recState || (ch && trCur.pts != pts);
}
static void trInit(void) {
  char *d = readMax(BASE "/recmode", 40);
  if (d) { recMode = !StrNCompare(d, "light", 5); MemPtrFree(d); }
  recLoad();
  if (recState != R_OFF) trRead(&trCur, BASE "/track.csv", &trOff);
}
