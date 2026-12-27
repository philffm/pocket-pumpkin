// Offgrid: what you need on the road without internet. Stage 1: compass to a point, the points you marked, a trip counter.
// The position comes from your own node (Mesh app: PALM/Mesh/sensors, written by meshd while PALM/Mesh/use exists).
// Files in /PALM/Offgrid: points (name|lat|lon|alt per line), target (index of the point you go to), track.csv and tracks/
// (track recording, see track.h), the Library (the Wiki app's kept articles and the survival pack, see library.h),
// points.gpx (export, GPX 1.1 waypoints), *.gpx (import), last (last good fix "lat lon alt unix"),
// timer (safety timer: "end len state sent tries" then the alarm text), sos (the alarm that went out: "at UNIX", "to c0", text).
// Messages go out through Mesh: "send c0 TEXT" appended to PALM/Mesh/request (c0: the node's first channel).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../tz.h"

#define BASE "/PALM/Offgrid"
#define MESH "/PALM/Mesh"
#define MAXP 24

enum { V_COMPASS, V_MAP, V_POINTS, V_TRIP, V_WEATHER, V_SAFETY, V_LIBRARY, V_N };
static const char *viewName[V_N] = { "Compass", "Map", "Points", "Trip", "Weather", "Safety", "Library" };
enum { B_TRIGGER = 50, B_ITEM = 70, B_MARK = 100, B_NEXT, B_GPS, B_PUP = 105, B_PDOWN, B_BARO,
       B_T1 = 110, B_TOK = 120, B_TSTOP, B_PGO = 200, B_PDEL = 300, B_PSEND = 400 };

typedef struct { char name[24]; double lat, lon, alt; } Point;
static Point pts[MAXP];
static Int16 npts, target = -1, ptop;   // ptop: the first point shown in Points
static UInt8 view;
// the last good fix, kept in PALM/Offgrid/last so an alarm has a position even when the node has lost it
static Boolean lastHave;
static double lastLat, lastLon, lastAlt;
static UInt32 lastAt;
// safety timer
enum { T_OFF, T_RUN, T_OUT };
static const UInt8 tHours[4] = { 1, 2, 4, 8 };
static UInt8 tState, tTries;
static UInt32 tEnd, tLen, tSent;   // unix UTC, seconds, unix UTC (0: not sent yet)
static char tMsg[160], tSeen[12];
static Int32 tShown = -1;
static Boolean popup;
static UInt16 vol = 0xffff;
// the node's last report
static Boolean fix, haveFile, gpsKnown, gpsOn;
static double lat, lon, alt;
static UInt32 fixAt, nowS;
static UInt32 sumSeen;
// own heading from movement
static double hlat, hlon;
static Int16 heading = -1;
// pressure from the node, one sample every ten minutes while this app is open
#define MAXS 48
typedef struct { UInt32 t; Int16 p; } Sample;   // unix time, hPa x 10
static Sample smp[MAXS];
static Int16 ns;
static Int16 pressNow = -1;   // hPa x 10, -1: the node reports none
static Boolean helperAlive(void);
static Boolean baroBg;   // PALM/Offgrid/barolog: offgrid.sh samples, also with the app closed; the app does not

// ------------------------------------------------------------------ small maths (no libm here)
#define PI 3.14159265358979
static double fabs_(double x) { return x < 0 ? -x : x; }
static double sqrt_(double x) { double r = x > 1 ? x : 1; Int16 i; if (x <= 0) return 0; for (i = 0; i < 30; i++) r = (r + x / r) / 2; return r; }
static double cosd(double d) {   // degrees
  double x, x2;
  Boolean neg = false;
  d = fabs_(d);
  while (d >= 360) d -= 360;
  if (d > 180) d = 360 - d;
  if (d > 90) { d = 180 - d; neg = true; }
  x = d * (PI / 180); x2 = x * x;
  x = 1 - x2 / 2 + x2 * x2 / 24 - x2 * x2 * x2 / 720 + x2 * x2 * x2 * x2 / 40320;
  return neg ? -x : x;
}
static double sind(double d) { return cosd(d - 90); }
static double atan_(double z) { double a = fabs_(z), r = a <= 1 ? a * (PI / 4) - a * (a - 1) * (0.2447 + 0.0663 * a) : PI / 2 - (1 / a * (PI / 4) - (1 / a) * (1 / a - 1) * (0.2447 + 0.0663 / a)); return z < 0 ? -r : r; }
static double atan2_(double y, double x) {
  if (x == 0) return y > 0 ? PI / 2 : y < 0 ? -PI / 2 : 0;
  if (fabs_(x) >= fabs_(y)) { double a = atan_(y / x); return x > 0 ? a : (y >= 0 ? a + PI : a - PI); }
  { double a = atan_(x / y); return y > 0 ? PI / 2 - a : -PI / 2 - a; }
}
// metres and bearing (degrees from north) from a to b: flat-earth, good for what you walk or ride
static void leg(double la, double lo, double lb, double lob, double *dist, Int16 *bear) {
  double dy = (lb - la) * 111195.0, dx = (lob - lo) * 111195.0 * cosd((la + lb) / 2), b;
  *dist = sqrt_(dx * dx + dy * dy);
  b = atan2_(dx, dy) * (180 / PI);
  if (b < 0) b += 360;
  *bear = (Int16)(b + 0.5);
  if (*bear >= 360) *bear -= 360;
}

// TimGetSeconds() is UTC here; the zone is the one the Palm clock shows (apps/tz.h), not prefTimeZone, which can be another
static Int32 tzSecs(void) { return ktzOffset(); }
static UInt32 utcNow(void) { return ktzUtc(); }
static void zoneName(char *out) {   // "UTC+1", "UTC+5:30", "UTC-3", "UTC"
  Int32 m = tzSecs() / 60, a = m < 0 ? -m : m;
  if (!m) StrCopy(out, "UTC");
  else if (a % 60) StrPrintF(out, "UTC%s%ld:%02ld", m < 0 ? "-" : "+", a / 60, a % 60);
  else StrPrintF(out, "UTC%s%ld", m < 0 ? "-" : "+", a / 60);
}

// ------------------------------------------------------------------ files
static char *readMax(const char *path, UInt32 max) {   // NULL: missing, unreadable or larger than max
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p = NULL;
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size <= max && (p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static char *readAll(const char *path) { return readMax(path, 0x7fffffffUL); }
static void writeAll(const char *path, const char *data) { kWriteFile(BASE, path, data, StrLen(data)); }
static void meshAsk(const char *line) {   // appended: meshd takes the file whole
  FileRef f;
  UInt32 size = 0;
  if (vol == 0xffff) return;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, MESH);
  if (VFSFileOpen(vol, MESH "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, MESH "/request") != errNone || VFSFileOpen(vol, MESH "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static void useMesh(Boolean on) {
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, MESH);
  if (on) { VFSFileCreate(vol, MESH "/use"); meshAsk("sense on"); }
  else { VFSFileDelete(vol, MESH "/use"); meshAsk("sense off"); }
}
static void meshSend(const char *text) {   // to the node's first channel, through meshd
  static char line[200];
  StrCopy(line, "send c0 ");
  StrNCat(line, text, sizeof(line) - 1);
  meshAsk(line);
}
static Int16 meshState(void) {   // 0: Mesh not set up, 1: not connected now, 2: connected
  char *d = readAll(MESH "/status"), *p;
  Int16 r = 0;
  if (!d) return 0;
  r = 1;
  for (p = d; *p; ) {
    if (!StrNCompare(p, "state on", 8) && (p[8] == '\n' || p[8] == '\r' || !p[8])) r = 2;
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  MemPtrFree(d);
  return r;
}
static double parseD(const char *s) {   // -12.3456
  double v = 0, f = 0.1;
  Boolean neg = false;
  while (*s == ' ' || *s == '\t' || *s == '\n' || *s == '\r') s++;
  if (*s == '+') s++;
  if (*s == '-') { neg = true; s++; }
  while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
  if (*s == '.') { s++; while (*s >= '0' && *s <= '9') { v += (*s++ - '0') * f; f /= 10; } }
  return neg ? -v : v;
}
static char *nextField(char *p, char *out, UInt16 max) {
  UInt16 i = 0;
  while (*p && *p != '|' && *p != '\n') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '|') p++;
  return p;
}
static void fmtDegN(double d, char *out, Boolean fine) {   // 50.1109, or 50.11093 (about a metre) for files and messages
  Int32 w, fr, scale = fine ? 100000 : 10000;
  Boolean neg = d < 0;
  if (neg) d = -d;
  if (!(d < 1000.0)) d = 999.0;   // out holds 16: a bad fix from a file or the radio (also NaN, inf) stays "999.00000"
  w = (Int32)d; fr = (Int32)((d - w) * scale + 0.5);
  if (fr >= scale) { w++; fr -= scale; }
  if (neg && w == 0 && fr == 0) neg = false;
  StrPrintF(out, fine ? "%s%ld.%05ld" : "%s%ld.%04ld", neg ? "-" : "", w, fr);
}
static void fmtDeg(double d, char *out) { fmtDegN(d, out, false); }
static void clockAt(UInt32 unix, char *out) {   // local hh:mm of a unix time
  Int32 m = (Int32)(((UInt32)((Int32)unix + tzSecs()) / 60) % 1440);
  StrPrintF(out, "%02ld:%02ld", m / 60, m % 60);
}
static void fmtDist(double m, char *out) {
  if (m < 1000) StrPrintF(out, "%ld m", (Int32)(m + 0.5));
  else if (m < 10000) StrPrintF(out, "%ld.%ld km", (Int32)(m / 1000), (Int32)((m - (Int32)(m / 1000) * 1000) / 100));
  else StrPrintF(out, "%ld km", (Int32)(m / 1000 + 0.5));
}
static const char *compassWord(Int16 b) { static const char *w[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" }; return w[((b + 22) / 45) % 8]; }

static void loadPoints(void) {
  char *d = readAll(BASE "/points"), *p, nm[24], a[24], b[24], c[24], *t;
  npts = 0;
  if (d) {
    for (p = d; *p && npts < MAXP; ) {
      p = nextField(p, nm, sizeof(nm)); p = nextField(p, a, sizeof(a)); p = nextField(p, b, sizeof(b)); p = nextField(p, c, sizeof(c));
      while (*p && *p != '\n') p++;
      if (*p) p++;
      if (nm[0]) { StrCopy(pts[npts].name, nm); pts[npts].lat = parseD(a); pts[npts].lon = parseD(b); pts[npts].alt = parseD(c); npts++; }
    }
    MemPtrFree(d);
  }
  target = -1;
  if ((t = readAll(BASE "/target")) != NULL) { target = (Int16)StrAToI(t); MemPtrFree(t); }
  if (target >= npts) target = -1;
}
static void savePoints(void) {
  static char out[MAXP * 80];
  Int16 i;
  char la[16], lo[16];
  out[0] = 0;
  for (i = 0; i < npts; i++) {
    char line[80];
    fmtDegN(pts[i].lat, la, true); fmtDegN(pts[i].lon, lo, true);
    StrPrintF(line, "%s|%s|%s|%ld\n", pts[i].name, la, lo, (Int32)pts[i].alt);
    StrCat(out, line);
  }
  writeAll(BASE "/points", out);
  { char t[8]; StrPrintF(t, "%d", target); writeAll(BASE "/target", t); }
}

// ------------------------------------------------------------------ GPX
// Palm text is Windows-1252; GPX is UTF-8. Out: Latin-1 and the euro sign as UTF-8, the rest as '?', XML-escaped.
static void toXml(const char *s, char *out, UInt16 max) {
  UInt16 n = 0;
  for (; *s && n + 7 < max; s++) {
    UInt8 c = (UInt8)*s;
    const char *e = c == '&' ? "&amp;" : c == '<' ? "&lt;" : c == '>' ? "&gt;" : c == '"' ? "&quot;" : NULL;
    if (e) { StrCopy(out + n, e); n += StrLen(e); }
    else if (c < 0x80) out[n++] = (char)(c < 0x20 ? ' ' : c);
    else if (c == 0x80) { out[n++] = (char)0xE2; out[n++] = (char)0x82; out[n++] = (char)0xAC; }
    else if (c < 0xA0) out[n++] = '?';
    else { out[n++] = (char)(0xC0 | (c >> 6)); out[n++] = (char)(0x80 | (c & 0x3F)); }
  }
  out[n] = 0;
}
// in: XML text (entities, UTF-8, CDATA) between a and b to a point name: Windows-1252, no '|', trimmed, cut to fit
static void fromXml(const char *a, const char *b, char *out, UInt16 max) {
  UInt16 n = 0;
  if (b - a >= 12 && !StrNCompare(a, "<![CDATA[", 9)) { a += 9; if (b - a >= 3 && !StrNCompare(b - 3, "]]>", 3)) b -= 3; }
  while (a < b && *a && n < max - 1) {
    UInt8 c = (UInt8)*a;
    UInt32 cp;
    if (c == '&') {
      const char *e = a + 1;
      while (e < b && e - a < 10 && *e != ';') e++;
      if (e < b && *e == ';') {
        UInt16 l = (UInt16)(e - a - 1);
        cp = '?';
        if (l == 3 && !StrNCompare(a + 1, "amp", 3)) cp = '&';
        else if (l == 2 && !StrNCompare(a + 1, "lt", 2)) cp = '<';
        else if (l == 2 && !StrNCompare(a + 1, "gt", 2)) cp = '>';
        else if (l == 4 && !StrNCompare(a + 1, "quot", 4)) cp = '"';
        else if (l == 4 && !StrNCompare(a + 1, "apos", 4)) cp = '\'';
        else if (l > 1 && a[1] == '#') {
          const char *d = a + 2;
          cp = 0;
          if (*d == 'x' || *d == 'X') { for (d++; d < e; d++) cp = cp * 16 + (*d >= 'a' ? *d - 'a' + 10 : *d >= 'A' ? *d - 'A' + 10 : *d - '0'); }
          else for (; d < e; d++) cp = cp * 10 + (*d - '0');
        }
        a = e + 1;
      } else { cp = '&'; a++; }
    } else if (c < 0x80) { cp = c; a++; }
    else {   // UTF-8
      UInt16 len = c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : c >= 0xC0 ? 2 : 1, i;
      cp = len == 4 ? c & 0x07 : len == 3 ? c & 0x0F : c & 0x1F;
      for (i = 1; i < len && a + i < b; i++) cp = (cp << 6) | ((UInt8)a[i] & 0x3F);
      if (len == 1) cp = '?';
      a += len;
    }
    if (cp == 0x20AC) cp = 0x80;
    else if (cp < 0x20 || cp == '|') cp = ' ';
    else if ((cp >= 0x80 && cp < 0xA0) || cp > 0xFF) cp = '?';
    if (cp == ' ' && (n == 0 || out[n - 1] == ' ')) continue;   // no leading or double spaces
    out[n++] = (char)cp;
  }
  while (n && out[n - 1] == ' ') n--;
  out[n] = 0;
}
static UInt16 exportGpx(Boolean *ok) {
  static char out[MAXP * 240 + 400];
  Int16 i;
  out[0] = 0;
  StrCat(out, "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
              "<gpx version=\"1.1\" creator=\"Offgrid\" xmlns=\"http://www.topografix.com/GPX/1/1\">\n");
  for (i = 0; i < npts; i++) {
    char la[16], lo[16], nm[24 * 6 + 1], line[240];
    fmtDegN(pts[i].lat, la, true); fmtDegN(pts[i].lon, lo, true);
    toXml(pts[i].name, nm, sizeof(nm));
    StrPrintF(line, "  <wpt lat=\"%s\" lon=\"%s\"><ele>%ld</ele><name>%s</name></wpt>\n", la, lo, (Int32)pts[i].alt, nm);
    StrCat(out, line);
  }
  StrCat(out, "</gpx>\n");
  *ok = kWriteFile(BASE, BASE "/points.gpx", out, StrLen(out));
  return (UInt16)npts;
}
// the value of attribute name inside the tag p..q (lat="50.1" or lon='8.6')
static Boolean attr(const char *p, const char *q, const char *name, char *out, UInt16 max) {
  UInt16 l = StrLen(name);
  for (p++; p + l < q; p++) {
    const char *v;
    if ((p[-1] != ' ' && p[-1] != '\t' && p[-1] != '\n' && p[-1] != '\r') || StrNCompare(p, name, l)) continue;
    v = p + l;
    while (*v == ' ') v++;
    if (*v != '=') continue;
    v++;
    while (*v == ' ') v++;
    if (*v == '"' || *v == '\'') {
      char qt = *v++;
      UInt16 i = 0;
      while (v < q && *v != qt) { if (i < max - 1) out[i++] = *v; v++; }
      out[i] = 0;
      return true;
    }
  }
  return false;
}
// the text of <tag>...</tag> in the zero-ended body; the raw range in *a..*b
static Boolean element(const char *body, const char *tag, const char **a, const char **b) {
  char open[16], close[16];
  const char *s = body, *e;
  StrPrintF(open, "<%s", tag); StrPrintF(close, "</%s>", tag);
  while ((s = StrStr(s, open)) != NULL) {
    char c = s[StrLen(open)];
    if (c == '>' || c == ' ' || c == '\t' || c == '\n' || c == '\r') break;
    s++;
  }
  if (!s || (s = StrChr(s, '>')) == NULL || s[-1] == '/' || (e = StrStr(s, close)) == NULL) return false;
  *a = s + 1; *b = e;
  return true;
}
static Boolean nearPoint(double la, double lo) {   // a point within about ten metres is the same one
  Int16 i;
  for (i = 0; i < npts; i++) {
    double d; Int16 br;
    leg(pts[i].lat, pts[i].lon, la, lo, &d, &br);
    if (d < 10) return true;
  }
  return false;
}
// adds the <wpt> of one GPX text; counts what was added, already there, and did not fit
static void importText(char *d, UInt16 *added, UInt16 *dupe, UInt16 *full) {
  char *p = d;
  while ((p = StrStr(p, "<wpt")) != NULL) {
    char *q, *end = NULL, save = 0, la[24], lo[24];
    const char *a, *b;
    double vla, vlo;
    if (p[4] != ' ' && p[4] != '\t' && p[4] != '\n' && p[4] != '\r') { p += 4; continue; }
    if ((q = StrChr(p, '>')) == NULL) break;
    if (q[-1] != '/' && (end = StrStr(q, "</wpt>")) != NULL) { save = *end; *end = 0; }
    if (attr(p, q, "lat", la, sizeof(la)) && attr(p, q, "lon", lo, sizeof(lo))) {
      vla = parseD(la); vlo = parseD(lo);
      if (vla < -90 || vla > 90 || vlo < -180 || vlo > 180 || (vla == 0 && vlo == 0)) { /* not a place */ }
      else if (nearPoint(vla, vlo)) (*dupe)++;
      else if (npts >= MAXP) (*full)++;
      else {
        Point *pt = &pts[npts];
        pt->name[0] = 0;
        if (end && element(q, "name", &a, &b)) fromXml(a, b, pt->name, sizeof(pt->name));
        if (!pt->name[0]) StrPrintF(pt->name, "Point %d", npts + 1);
        pt->lat = vla; pt->lon = vlo; pt->alt = end && element(q, "ele", &a, &b) ? parseD(a) : 0;
        npts++; (*added)++;
      }
    }
    if (end) { *end = save; p = end + 6; } else p = q + 1;
  }
}
static void importGpx(void) {
  static char names[8][48], msg[200];
  FileRef dir;
  FileInfoType info;
  UInt32 it = vfsIteratorStart;
  char fn[64];
  UInt16 nf = 0, i, added = 0, dupe = 0, full = 0, bad = 0;
  if (vol == 0xffff) return;
  if (VFSFileOpen(vol, BASE, vfsModeRead, &dir) == errNone) {
    info.nameP = fn; info.nameBufLen = sizeof(fn);
    while (it != vfsIteratorStop && nf < 8 && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
      UInt16 l = StrLen(fn);
      if (l < 5 || l >= 48 || StrCaselessCompare(fn + l - 4, ".gpx") || !StrCaselessCompare(fn, "points.gpx")) continue;   // not our own export
      if (l > 6 && (fn[0] == 't' || fn[0] == 'T') && !StrNCaselessCompare(fn, "track-", 6)) continue;   // nor our tracks
      StrCopy(names[nf++], fn);
    }
    VFSFileClose(dir);
  }
  for (i = 0; i < nf; i++) {
    char path[80], *d;
    StrPrintF(path, BASE "/%s", names[i]);
    if ((d = readMax(path, 2000000UL)) == NULL) { bad++; continue; }
    importText(d, &added, &dupe, &full);
    MemPtrFree(d);
  }
  if (added) { if (target < 0) target = (Int16)(npts - added); savePoints(); }
  if (!nf) StrCopy(msg, "No GPX file found. Put one into PALM/Offgrid (for example import.gpx) and try again.");
  else {
    StrPrintF(msg, "%u new point%s from %u file%s.", added, added == 1 ? "" : "s", nf - bad, nf - bad == 1 ? "" : "s");
    if (dupe) { char t[48]; StrPrintF(t, " %u already there.", dupe); StrCat(msg, t); }
    if (full) { char t[64]; StrPrintF(t, " %u did not fit (%d at most).", full, MAXP); StrCat(msg, t); }
    if (bad) { char t[48]; StrPrintF(t, " %u file%s too large.", bad, bad == 1 ? "" : "s"); StrCat(msg, t); }
  }
  kCustomAlert(InfoAlert, msg, NULL, NULL);
}

// ------------------------------------------------------------------ last good fix
static void loadLast(void) {
  char *d = readAll(BASE "/last"), *p;
  lastHave = false;
  if (!d) return;
  p = d;
  lastLat = parseD(p); while (*p && *p != ' ') p++; if (*p) p++;
  lastLon = parseD(p); while (*p && *p != ' ') p++; if (*p) p++;
  lastAlt = parseD(p); while (*p && *p != ' ') p++; if (*p) p++;
  lastAt = (UInt32)StrAToI(p);
  lastHave = lastAt != 0 && !(lastLat == 0 && lastLon == 0);
  MemPtrFree(d);
}
static void keepLast(void) {   // written when moved ten metres or every ten minutes
  double d = 1000; Int16 br;
  UInt32 at = fixAt ? fixAt : nowS;
  char t[64], a[16], b[16];
  if (lastHave) leg(lastLat, lastLon, lat, lon, &d, &br);
  if (lastHave && d < 10 && at < lastAt + 600 && at >= lastAt) return;
  lastLat = lat; lastLon = lon; lastAlt = alt; lastAt = at; lastHave = true;
  fmtDegN(lat, a, true); fmtDegN(lon, b, true);
  StrPrintF(t, "%s %s %ld %lu\n", a, b, (Int32)alt, lastAt);
  writeAll(BASE "/last", t);
}

static void saveBaro(void) {
  static char out[MAXS * 20];
  Int16 i;
  out[0] = 0;
  for (i = 0; i < ns; i++) { char l[24]; StrPrintF(l, "%lu %d\n", smp[i].t, smp[i].p); StrCat(out, l); }
  writeAll(BASE "/baro", out);
}
static void loadBaro(void) {
  char *d = readAll(BASE "/baro"), *p;
  ns = 0;
  if (!d) return;
  for (p = d; *p && ns < MAXS; ) {
    smp[ns].t = (UInt32)StrAToI(p); while (*p && *p != ' ') p++; if (*p) p++;
    smp[ns].p = (Int16)StrAToI(p); while (*p && *p != '\n') p++; if (*p) p++;
    if (smp[ns].t) ns++;
  }
  MemPtrFree(d);
}
static void sample(void) {   // one every ten minutes, the last twelve hours kept
  Int16 i, k = 0;
  if (ns && nowS < smp[ns - 1].t + 600 && nowS >= smp[ns - 1].t) return;
  for (i = 0; i < ns; i++) if (smp[i].t + 12 * 3600 > nowS) smp[k++] = smp[i];
  ns = k;
  if (ns == MAXS) { for (i = 1; i < ns; i++) smp[i - 1] = smp[i]; ns--; }
  smp[ns].t = nowS; smp[ns].p = pressNow; ns++;
  saveBaro();
}

// the node's report: "t|unix", "g|lat|lon|alt", "v|gps|on", "m|..." lines
static Boolean readFix(void) {
  char *d = readAll(MESH "/sensors"), *p, k[8], a[24], b[24], c[24];
  UInt32 sum = 5381;
  Boolean was = fix;
  Int16 pr = -1;
  double ola = lat, olo = lon;
  nowS = utcNow();
  haveFile = d != NULL;
  fix = false;
  if (d) {
    for (p = d; *p; p++) {   // what changes what is shown: not the time line
      if (p == d && p[0] == 't' && p[1] == '|') { while (p[1] && p[1] != '\n') p++; continue; }
      sum = sum * 33 + (UInt8)*p;
    }
    for (p = d; *p; ) {
      p = nextField(p, k, sizeof(k)); p = nextField(p, a, sizeof(a)); p = nextField(p, b, sizeof(b)); p = nextField(p, c, sizeof(c));
      while (*p && *p != '\n') p++;
      if (*p) p++;
      if (!StrCompare(k, "t")) fixAt = (UInt32)StrAToI(a);
      else if (!StrCompare(k, "g")) { lat = parseD(a); lon = parseD(b); alt = parseD(c); fix = true; }
      else if (!StrCompare(k, "v") && !StrCompare(a, "gps")) { gpsKnown = true; gpsOn = !StrCompare(b, "on"); }
      else if (!StrCompare(k, "m") && !StrCompare(b, "pressure")) pr = (Int16)(parseD(c) * 10 + 0.5);
    }
    MemPtrFree(d);
  }
  if (fix && (lat == 0 && lon == 0)) fix = false;   // a node without a fix reports 0,0
  if (!fix && (d = readMax(MESH "/fix", 200)) != NULL) {   // Meshtastic: no sensors report; meshd's DIR/fix "WHEN GOT LAT LON ALT"
    char *q = d;
    UInt32 w = (UInt32)StrAToI(q);
    Int16 i;
    for (i = 0; i < 2; i++) { while (*q && *q != ' ') q++; while (*q == ' ') q++; }   // past WHEN and GOT
    lat = parseD(q);
    for (i = 0; i < 1; i++) { while (*q && *q != ' ') q++; while (*q == ' ') q++; }
    lon = parseD(q);
    for (i = 0; i < 1; i++) { while (*q && *q != ' ') q++; while (*q == ' ') q++; }
    alt = *q == '-' && (q[1] < '0' || q[1] > '9') ? 0 : parseD(q);
    if (w && !(lat == 0 && lon == 0)) { fix = true; fixAt = w; haveFile = true; sum = sum * 33 + w; }
    MemPtrFree(d);
  }
  if (fix) {   // heading from movement
    double dist; Int16 b2;
    keepLast();
    if (hlat == 0 && hlon == 0) { hlat = lat; hlon = lon; }
    leg(hlat, hlon, lat, lon, &dist, &b2);
    if (dist > 12) { heading = b2; hlat = lat; hlon = lon; }
  }
  (void)ola; (void)olo;
  pressNow = pr > 3000 && pr < 12000 ? pr : -1;   // 300 to 1200 hPa
  if (pressNow > 0 && !(baroBg && helperAlive())) sample();   // offgrid.sh samples while it logs
  if (sum != sumSeen || was != fix) { sumSeen = sum; return true; }
  return false;
}
static Boolean stale(void) { return nowS > fixAt + 90; }

// ------------------------------------------------------------------ safety timer
// Tap I'm OK before it runs out; if you do not, your last position goes to the node's first channel.
// PALM/Offgrid/timer "END LEN" (unix UTC, seconds) is the app's alone. Once it has run out, the alarm is offgrid.sh's
// (pumpkinos-kindle): it keeps PALM/Offgrid/alarm "END SENT TRIES" + text and sends it, also with the app closed and the
// screen locked. The app only shows it, unless the helper does not run (PALM/Offgrid/helper not touched for 90 s): then the
// app does the same itself while it is open. Files are written whole: a temporary file, then renamed over the old one.
static void putAtomic(const char *name, const char *data) {   // name: "timer" -> PALM/Offgrid/timer
  char path[48], tmp[52];
  StrPrintF(path, BASE "/%s", name); StrPrintF(tmp, BASE "/%s.tmp", name);
  if (!kWriteFile(BASE, tmp, data, StrLen(data))) return;
  if (VFSFileRename(vol, tmp, path) != errNone) { VFSFileDelete(vol, path); VFSFileRename(vol, tmp, path); }   // PumpkinOS: rename(2), which replaces
}
static Boolean helperAlive(void) {   // offgrid.sh touches PALM/Offgrid/helper every 30 s while there is a timer or logging
  FileRef f;
  UInt32 m = 0, now = TimGetSeconds();
  if (vol == 0xffff || VFSFileOpen(vol, BASE "/helper", vfsModeRead, &f) != errNone) return false;
  VFSFileGetDate(f, vfsFileDateModified, &m);
  VFSFileClose(f);
  return m <= now + 60 && now - m < 90;
}
static Boolean helperKnown(void) {   // offgrid.sh runs: it writes the file when it starts and removes it when it ends
  FileRef f; if (vol == 0xffff || VFSFileOpen(vol, BASE "/helper", vfsModeRead, &f) != errNone) return false; VFSFileClose(f); return true; }
static void saveAlarm(void) {
  char t[220];
  StrPrintF(t, "%lu %lu %d\n%s", tEnd, tSent, tTries, tMsg);
  putAtomic("alarm", t);
}
static Boolean loadAlarm(void) {   // the alarm of this timer: false when there is none yet
  char *d = readAll(BASE "/alarm"), *p;
  UInt16 i = 0;
  UInt32 end;
  tSent = 0; tTries = 0; tMsg[0] = 0;
  if (!d) return false;
  p = d;
  end = (UInt32)StrAToI(p); while (*p && *p != ' ') p++; if (*p) p++;
  if (end == tEnd) {
    tSent = (UInt32)StrAToI(p); while (*p && *p != ' ') p++; if (*p) p++;
    tTries = (UInt8)StrAToI(p); while (*p && *p != '\n') p++; if (*p) p++;
    while (*p && *p != '\n' && *p != '\r' && i < sizeof(tMsg) - 1) tMsg[i++] = *p++;
    tMsg[i] = 0;
  }
  MemPtrFree(d);
  if (!tMsg[0]) { tSent = 0; tTries = 0; }
  return tMsg[0] != 0;
}
static void loadTimer(void) {   // "END LEN"; the first Offgrid wrote "END LEN STATE SENT TRIES" + text in one file
  char *d = readAll(BASE "/timer"), *p;
  Int32 st = 0;
  tState = T_OFF; tMsg[0] = 0; tEnd = tLen = 0;
  if (!d) return;
  p = d;
  tEnd = (UInt32)StrAToI(p); while (*p && *p != ' ' && *p != '\n') p++; if (*p == ' ') p++;
  tLen = (UInt32)StrAToI(p); while (*p && *p != ' ' && *p != '\n') p++;
  if (*p == ' ') {
    UInt16 i = 0;
    p++; st = StrAToI(p); while (*p && *p != ' ' && *p != '\n') p++; if (*p == ' ') p++;
    tSent = (UInt32)StrAToI(p); while (*p && *p != ' ' && *p != '\n') p++; if (*p == ' ') p++;
    tTries = (UInt8)StrAToI(p); while (*p && *p != '\n') p++; if (*p) p++;
    while (*p && *p != '\n' && *p != '\r' && i < sizeof(tMsg) - 1) tMsg[i++] = *p++;
    tMsg[i] = 0;
  }
  MemPtrFree(d);
  if (!tEnd || !tLen || tLen > 48UL * 3600) { tState = T_OFF; return; }
  if (st) {   // the first Offgrid's file: its END was UTC minus prefTimeZone (wrongly). Made right and written the new way
    char t[32];
    UInt32 sent = tSent; UInt8 tries = tTries;
    tEnd = (UInt32)((Int32)tEnd + ((Int32)PrefGetPreference(prefTimeZone) + (Int32)PrefGetPreference(prefDaylightSavingAdjustment)) * 60);
    StrPrintF(t, "%lu %lu\n", tEnd, tLen);
    putAtomic("timer", t);
    if (st == 2 && tMsg[0]) { tSent = sent; tTries = tries; saveAlarm(); }   // its alarm, as it was (sent or not)
    else VFSFileDelete(vol, BASE "/alarm");
  }
  tState = nowS >= tEnd ? T_OUT : T_RUN;
  if (tState == T_OUT) loadAlarm();
}
static void timerStart(UInt32 len) {
  char t[32];
  tLen = len; tEnd = nowS + len; tState = T_RUN; tSent = 0; tTries = 0; tMsg[0] = 0; tShown = -1;
  StrPrintF(t, "%lu %lu\n", tEnd, tLen);
  putAtomic("timer", t);
  VFSFileDelete(vol, BASE "/alarm");
}
static void timerEnd(void) {
  tState = T_OFF;
  VFSFileDelete(vol, BASE "/timer"); VFSFileDelete(vol, BASE "/alarm");
}
static void timerFire(void) {   // the alarm text (as offgrid.sh makes it), kept in PALM/Offgrid/alarm and sos
  char since[8], at[8], a[16], b[16], t[220];
  Boolean have = fix || lastHave;
  clockAt(tEnd - tLen, since);
  if (have) {
    fmtDegN(fix ? lat : lastLat, a, true); fmtDegN(fix ? lon : lastLon, b, true);
    clockAt(fix ? (fixAt ? fixAt : nowS) : lastAt, at);
    StrPrintF(tMsg, "Offgrid alarm: no I'm OK since %s (%lu h timer). Last position geo:%s,%s %ld m at %s.",
              since, tLen / 3600, a, b, (Int32)(fix ? alt : lastAlt), at);
  } else StrPrintF(tMsg, "Offgrid alarm: no I'm OK since %s (%lu h timer). Position unknown.", since, tLen / 3600);
  tSent = 0; tTries = 0; tSeen[0] = 0;
  saveAlarm();
  StrPrintF(t, "at %lu\nto c0\n%s\n", tEnd, tMsg);
  putAtomic("sos", t);
}
// the state meshd gives our message in PALM/Mesh/msgs ("id|chat|from|state|time|text"): wait, sent, heard, delivered, failed
static void sentState(const char *text, char *out) {
  char *d, *p;
  UInt16 tl = StrLen(text);
  out[0] = 0;
  if ((d = readMax(MESH "/msgs", 500000UL)) == NULL) return;
  for (p = d; *p; ) {
    char id[12], chat[16], from[40], st[12], tm[16];
    p = nextField(p, id, sizeof(id)); p = nextField(p, chat, sizeof(chat)); p = nextField(p, from, sizeof(from));
    p = nextField(p, st, sizeof(st)); p = nextField(p, tm, sizeof(tm));
    if (!StrCompare(chat, "c0") && !from[0] && !StrNCompare(p, text, tl) && (p[tl] == '\n' || p[tl] == '\r' || !p[tl])) StrCopy(out, st);
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  MemPtrFree(d);
}
static Int32 minutesLeft(void) { return tEnd > nowS ? (Int32)((tEnd - nowS + 59) / 60) : 0; }
static Boolean timerTick(void) {   // after readFix: true when the screen should change
  Boolean redraw = false;
  if (tState == T_OFF) return false;
  if (tState == T_RUN && nowS >= tEnd) { tState = T_OUT; view = V_SAFETY; popup = false; redraw = true; }
  if (tState == T_OUT) {
    char st[12] = "";
    UInt32 was = tSent;
    Boolean have = loadAlarm();
    if (tSent) sentState(tMsg, st);
    if (!helperAlive()) {   // no helper: the app sends, with the helper's rules
      Boolean again = tSent && tTries < 5 && ((!StrCompare(st, "failed") && nowS >= tSent + 60) || (!st[0] && nowS >= tSent + 300));
      if (!have) { timerFire(); redraw = true; }
      if ((!tSent || again) && meshState() == 2) { meshSend(tMsg); tSent = nowS; tTries++; saveAlarm(); StrCopy(st, "wait"); }
    }
    if (tSent != was) redraw = true;
    if (StrCompare(st, tSeen)) { StrCopy(tSeen, st); redraw = true; }
    if (redraw && view != V_SAFETY) redraw = false;
  }
  if (tState == T_RUN && view == V_SAFETY && minutesLeft() != tShown) redraw = true;
  return redraw;
}
static void imOk(void) {
  if (tState == T_RUN) { timerStart(tLen); return; }
  if (tState == T_OUT) {   // the alarm is over: say so on the same channel if it went out
    loadAlarm();
    if (tSent && meshState() == 2) {
      char since[8], t[120];
      clockAt(tEnd, since);
      StrPrintF(t, "Offgrid: I'm OK. Please ignore my alarm from %s.", since);
      meshSend(t);
    }
    timerEnd();
  }
}

// ------------------------------------------------------------------ screen
static void arrow(Coord cx, Coord cy, Coord len, Int16 deg) {   // pointing to deg (0 = up), drawn as a filled head and a thick shaft
  Int16 i;
  double s = sind(deg), c = cosd(deg), px = c, py = s;   // perpendicular (c, s)
  Coord tipx = cx + (Coord)(s * len), tipy = cy - (Coord)(c * len);
  Coord bx = cx - (Coord)(s * len * 0.6), by = cy + (Coord)(c * len * 0.6);
  Coord hx = cx + (Coord)(s * len * 0.15), hy = cy - (Coord)(c * len * 0.15), hw = len * 45 / 100;
  for (i = -3; i <= 3; i++) WinDrawLine(bx + (Coord)(px * i), by + (Coord)(py * i), hx + (Coord)(px * i), hy + (Coord)(py * i));
  for (i = -hw; i <= hw; i++) WinDrawLine(hx + (Coord)(px * i), hy + (Coord)(py * i), tipx, tipy);
}
static void drawPopup(void) {
  UInt8 i;
  Coord x = W - 170, y = KTITLE, w = 164, h = 40, tall = V_N * h;
  kFill(x - 2, y - 2, w + 4, tall + 4, true);
  kFill(x, y, w, tall, false);
  for (i = 0; i < V_N; i++) {
    kAdd((UInt16)(B_ITEM + i), viewName[i], x, y + i * h, w, h);
    if (i == view) kFill(x + 2, y + i * h + 2, w - 4, h - 4, true);
    kText(viewName[i], x + 14, y + i * h + 10, boldFont, i == view);
  }
}
static void statusText(Coord y) {
  const char *s = NULL;
  if (!haveFile) s = "Open Mesh and connect your node first.";
  else if (!fix) s = gpsKnown && !gpsOn ? "GPS is off in the node. Menu: GPS on." : "Waiting for a GPS fix. Go outside.";
  else if (stale()) s = "The last fix is old.";
  if (s) kText(s, 12, y, stdFont, false);
}
static void drawCompass(void) {
  char t[48], u[24];
  // the box is 224 across on Retro's 468 high screen; a taller one (pixel style Sharp, 648; more than Retro's 544 without a dock) gives it the extra height,
  // as far as the width allows, and the lines under it move down by as much
  Coord grow = H > 544 ? (H - 468) / 2 : 0, half, cx = W / 2, cy, y;
  double dist = 0;
  Int16 bear = 0, rel = 0;
  Boolean tgt = target >= 0 && target < npts;
  if (fix && tgt) { leg(lat, lon, pts[target].lat, pts[target].lon, &dist, &bear); rel = bear - (heading >= 0 ? heading : 0); if (rel < 0) rel += 360; }
  else rel = heading >= 0 ? (Int16)((360 - heading) % 360) : 0;   // no target: north
  if (grow > W / 2 - 16 - 112) grow = W / 2 - 16 - 112;
  if (grow < 0) grow = 0;
  half = 112 + grow; cy = KTITLE + 130 + grow;
  kFrame(cx - half, cy - half, 2 * half, 2 * half, 2);
  arrow(cx, cy, 90 * half / 112, rel);
  kText("N", cx - 6, cy - half + 2 + 2, boldFont, false);
  y = KTITLE + 256 + 2 * grow;
  if (tgt) {
    { char nm[24]; UInt16 l = StrLen(pts[target].name);   // cut to leave room for the distance
      Coord room = W - 24 - 16;
      StrCopy(nm, pts[target].name);
      if (fix) { fmtDist(dist, u); kText(u, W - 12 - kTextW(u, largeBoldFont), y - 4, largeBoldFont, false); room -= kTextW(u, largeBoldFont); }
      while (l > 1 && kTextW(nm, boldFont) > room) nm[--l] = 0;
      kText(nm, 12, y, boldFont, false); }
    y += 30;
    if (fix) {   // StrPrintF has no '+' flag: the sign by hand
      Int32 up = (Int32)(pts[target].alt - alt);
      StrPrintF(t, "%s %d\xB0   height %s%ld m", compassWord(bear), bear, up < 0 ? "-" : "+", up < 0 ? -up : up); kText(t, 12, y, stdFont, false); y += 24;
    }
  } else {
    kText("No target. Mark here, then pick it in Points.", 12, y, stdFont, false); y += 28;
  }
  if (fix) {
    char a[16], b[16];
    fmtDeg(lat, a); fmtDeg(lon, b);
    StrPrintF(t, "%s, %s  %ld m", a, b, (Int32)alt); kText(t, 12, y, stdFont, false); y += 24;
    if (heading < 0) kText(rel == 0 && !tgt ? "Arrow: north up. Move to get a heading." : "Move to get a heading.", 12, y, stdFont, false);
    else { StrPrintF(t, "Heading %d\xB0 (from your movement)", heading); kText(t, 12, y, stdFont, false); }
  }
  statusText(H - 78);
}
static Int16 perPage(void) { return (H - KTITLE - 60) / 46; }
static void drawPoints(void) {
  Int16 i, per = perPage();
  Coord y = KTITLE + 6;
  char t[40];
  KButton *b;
  if (ptop > npts - per) ptop = npts - per;
  if (ptop < 0) ptop = 0;
  if (!npts) kText("No points yet. Tap Mark here, or import a GPX file (menu).", 12, y + 12, stdFont, false);
  for (i = ptop; i < npts && i < ptop + per; i++, y += 46) {
    if (i == target) kFill(0, y, 6, 40, true);
    { char nm[24]; UInt16 l = StrLen(pts[i].name);   // cut to the space before Send
      StrCopy(nm, pts[i].name);
      while (l > 1 && kTextW(nm, boldFont) > W - 206 - 20) nm[--l] = 0;
      kText(nm, 14, y + 2, boldFont, false); }
    if (fix) {
      double d; Int16 br;
      char u[24];
      leg(lat, lon, pts[i].lat, pts[i].lon, &d, &br); fmtDist(d, u);
      StrPrintF(t, "%s  %s", u, compassWord(br)); kText(t, 14, y + 22, stdFont, false);
    }
    b = kAdd(B_PSEND + i, "Send", W - 206, y + 2, 70, 36); kDrawButton(b, boldFont);
    b = kAdd(B_PGO + i, "Go", W - 130, y + 2, 60, 36); b->inv = i == target; kDrawButton(b, boldFont);
    b = kAdd(B_PDEL + i, "Del", W - 64, y + 2, 56, 36); kDrawButton(b, boldFont);
  }
  if (npts > per) {   // more than fit: page up and down
    b = kAdd(B_PUP, "Up", W - 162, H - 42, 72, 34); b->off = ptop == 0; kDrawButton(b, boldFont);
    b = kAdd(B_PDOWN, "Down", W - 84, H - 42, 72, 34); b->off = ptop + per >= npts; kDrawButton(b, boldFont);
  }
}
static Coord wrap(const char *s, Coord x, Coord y, Coord w, FontID f) {   // returns the y under the text
  FontID old = FntSetFont(f);
  Coord lh = FntLineHeight() + 2;
  while (*s) {
    UInt16 n, k;
    while (*s == ' ' || *s == '\n') s++;
    if (!*s) break;
    n = FntWordWrap(s, w); k = n;
    if (!n) break;
    while (k && (s[k - 1] == ' ' || s[k - 1] == '\n')) k--;
    WinDrawChars(s, k, x, y);
    s += n; y += lh;
  }
  FntSetFont(old);
  return y;
}
static void meshLine(Coord y) {
  Int16 m = meshState();
  kText(m == 2 ? "Mesh: your node is connected." : m == 1 ? "Mesh: your node is not connected now." : "Mesh is not set up: the alarm cannot go out.",
        12, y, m == 2 ? stdFont : boldFont, false);
}
static void drawSafety(void) {
  char t[96], e[8];
  Coord y = KTITLE + 12;
  KButton *b;
  if (tState == T_OFF) {
    kText("Safety timer", 12, y, boldFont, false); y += 28;
    y = wrap("Tap I'm OK before the time runs out. If you do not, Offgrid sends your last position to the first channel of your mesh.", 12, y, W - 24, stdFont) + 10;
    { UInt16 i; Coord bw = (W - 24 - 3 * KGAP) / 4;
      for (i = 0; i < 4; i++) {
        static char lab[4][8];
        StrPrintF(lab[i], "%d h", tHours[i]);
        b = kAdd((UInt16)(B_T1 + i), lab[i], 12 + i * (bw + KGAP), y, bw, 56); kDrawButton(b, largeBoldFont);
      } }
    y += 72;
    meshLine(y); y += 30;
    wrap(helperKnown() ? "While it runs, your node stays connected and the Kindle stays awake, also with Offgrid closed. That uses more battery."
                       : "Keep Offgrid open: the background helper is not running.", 12, y, W - 24, stdFont);
    tShown = -1;
    return;
  }
  if (tState == T_RUN) {
    Int32 m = minutesLeft();
    tShown = m;
    kText("Time left", 12, y, boldFont, false); y += 30;
    StrPrintF(t, "%ld:%02ld", m / 60, m % 60);
    kDigits(t, W / 2, y, 44, 80, 10); y += 96;
    clockAt(tEnd, e);
    StrPrintF(t, "Runs out at %s (%lu h timer)", e, tLen / 3600); kText(t, 12, y, stdFont, false); y += 32;
    b = kAdd(B_TOK, "I'm OK", 12, y, W - 24, 70); kDrawButton(b, largeBoldFont); y += 82;
    b = kAdd(B_TSTOP, "Stop", 12, y, 120, 40); kDrawButton(b, boldFont); y += 54;
    meshLine(y); y += 30;
    wrap(helperKnown() ? "Keeps your node connected and the Kindle awake until you stop the timer."
                       : "Keep Offgrid open: the background helper is not running.", 12, y, W - 24, stdFont);
    return;
  }
  clockAt(tEnd, e);
  StrPrintF(t, "Time ran out at %s", e); kText(t, 12, y, largeBoldFont, false); y += 34;
  if (!tSent) {
    Int16 m = meshState();
    kText(m == 2 ? "Sending to the mesh..." : m == 1 ? "Waiting for your node to connect." : "Mesh is not set up: the alarm cannot go out.", 12, y, boldFont, false);
  } else {
    const char *s = !StrCompare(tSeen, "delivered") || !StrCompare(tSeen, "heard") ? "heard by the mesh" : !StrCompare(tSeen, "sent") ? "sent" :
                    !StrCompare(tSeen, "failed") ? (tTries < 5 ? "failed, trying again" : "failed") : "on its way";
    clockAt(tSent, e);
    StrPrintF(t, "Alarm %s (%s)", s, e); kText(t, 12, y, boldFont, false);
  }
  y += 30;
  y = wrap(tMsg, 12, y, W - 24, stdFont) + 12;
  b = kAdd(B_TOK, "I'm OK", 12, y, W - 24, 70); kDrawButton(b, largeBoldFont); y += 82;
  wrap(tSent ? "I'm OK ends the alarm and tells the channel you are fine." : "I'm OK ends the alarm.", 12, y, W - 24, stdFont);
}
// sun and moon from the date and the position, nothing from the net (good to about a minute for the sun)
static double jdNow(void) { return utcNow() / 86400.0 + 2440587.5; }
static void hm(double hours, char *out) {   // UTC hours to local hh:mm
  Int32 m = (Int32)((hours * 60) + 0.5) + tzSecs() / 60;
  m = ((m % 1440) + 1440) % 1440;
  StrPrintF(out, "%02ld:%02ld", m / 60, m % 60);
}
static Boolean sunTimes(char *rise, char *set, Int32 *dayMin) {
  double d = jdNow() - 2451545.0, L, g, lam, s1, decl, ra, eot, cosH, H, noon;
  L = 280.46 + 0.9856474 * d; L -= 360 * (Int32)(L / 360); if (L < 0) L += 360;
  g = 357.528 + 0.9856003 * d;
  lam = L + 1.915 * sind(g) + 0.020 * sind(2 * g);
  s1 = sind(23.439) * sind(lam);
  decl = atan2_(s1, sqrt_(1 - s1 * s1)) * (180 / PI);
  ra = atan2_(cosd(23.439) * sind(lam), cosd(lam)) * (180 / PI); if (ra < 0) ra += 360;
  eot = L - ra; while (eot > 180) eot -= 360; while (eot < -180) eot += 360;
  cosH = (sind(-0.833) - sind(lat) * sind(decl)) / (cosd(lat) * cosd(decl));
  if (cosH > 1 || cosH < -1) return false;   // polar day or night
  H = atan2_(sqrt_(1 - cosH * cosH), cosH) * (180 / PI);
  noon = 12 - lon / 15 - eot * 4 / 60;
  hm(noon - H / 15, rise); hm(noon + H / 15, set);
  *dayMin = (Int32)(2 * H / 15 * 60 + 0.5);
  return true;
}
static const char *moonPhase(Int16 *lit) {
  double age = (jdNow() - 2451550.1) / 29.530588853, c;
  Int16 q;
  age -= (Int32)age; if (age < 0) age += 1;
  c = cosd(age * 360);
  *lit = (Int16)((1 - c) / 2 * 100 + 0.5);
  q = (Int16)(age * 8 + 0.5) % 8;
  { static const char *n[8] = { "New moon", "Waxing crescent", "First quarter", "Waxing gibbous", "Full moon", "Waning gibbous", "Last quarter", "Waning crescent" }; return n[q]; }
}
static const char *trendText(Int16 *per3h) {   // from the oldest sample of the last three hours (at least one hour back)
  Int16 i, from = -1;
  Int32 span, d;
  *per3h = 0;
  if (pressNow < 0) return NULL;
  for (i = 0; i < ns; i++) if (smp[i].t + 3 * 3600 >= nowS) { from = i; break; }
  if (from < 0) return "Collecting data";
  span = (Int32)(nowS - smp[from].t);
  if (span < 3600) return "Collecting data (needs one hour)";
  d = (Int32)(pressNow - smp[from].p) * 10800 / span;   // hPa x 10 per three hours
  *per3h = (Int16)d;
  if (d <= -60) return "Falling very fast: storm likely";
  if (d <= -30) return "Falling fast: weather turning bad";
  if (d <= -10) return "Falling slowly";
  if (d < 10) return "Steady";
  if (d < 30) return "Rising slowly";
  return "Rising fast: clearing up";
}
static void drawWeather(void) {
  char t[64], r[8], st[8];
  Coord y = KTITLE + 10, gx = 12, gw = W - 24, gh = 70, gy;
  Int16 i, lo = 32000, hi = 0, per, lit;
  Int32 dm;
  const char *tr = trendText(&per);
  if (pressNow < 0) {
    kText(haveFile ? "Your node reports no air pressure." : "Open Mesh and connect your node first.", 12, y, stdFont, false); y += 24;
    kText("A node with a BME280 sensor does (T-Echo).", 12, y, stdFont, false); y += 36;
  } else {
    StrPrintF(t, "%d.%d hPa", pressNow / 10, pressNow % 10);
    kText(t, 12, y - 4, largeBoldFont, false);
    if (tr) kText(tr, 12, y + 30, boldFont, false);
    y += 58;
    if (per) { Int16 a = per < 0 ? -per : per; StrPrintF(t, "%s%d.%d hPa in 3 h", per < 0 ? "-" : "+", a / 10, a % 10); kText(t, 12, y, stdFont, false); y += 24; }
    gy = y + 4;
    for (i = 0; i < ns; i++) { if (smp[i].p < lo) lo = smp[i].p; if (smp[i].p > hi) hi = smp[i].p; }
    if (ns > 1 && nowS > smp[0].t) {
      Coord px = 0, py = 0;
      UInt32 t0 = nowS > 6 * 3600 ? nowS - 6 * 3600 : 0;
      Int16 span = hi - lo < 20 ? 20 : hi - lo;
      kFrame(gx, gy, gw, gh, 1);
      for (i = 0; i < ns; i++) {
        Coord x, yy;
        if (smp[i].t < t0) continue;
        x = gx + (Coord)((Int32)(smp[i].t - t0) * (gw - 4) / (nowS - t0)) + 2;
        yy = gy + gh - 4 - (Coord)((Int32)(smp[i].p - lo) * (gh - 8) / span);
        if (px) { WinDrawLine(px, py, x, yy); WinDrawLine(px, py + 1, x, yy + 1); }
        px = x; py = yy;
      }
      kText("6 h", gx + 4, gy + gh + 2, stdFont, false);
      y = gy + gh + 22;
    } else { kText("The line appears once samples are in (every 10 min).", 12, y, stdFont, false); y += 28; }
  }
  {   // the time that radio, Mesh and the maps use: UTC next to the clock on the wall
    char z[16];
    UInt32 u = utcNow() % 86400UL, l = (u + (UInt32)(tzSecs() + 86400L)) % 86400UL;
    zoneName(z);
    StrPrintF(t, "Time  %02ld:%02ld (%s)   UTC %02ld:%02ld", (long)(l / 3600), (long)(l / 60 % 60), z, (long)(u / 3600), (long)(u / 60 % 60));
    kText(t, 12, y, stdFont, false); y += 24;
  }
  if (fix) {
    char z[16];
    zoneName(z);
    if (sunTimes(r, st, &dm)) {
      StrPrintF(t, "Sun  rise %s   set %s   (%s)", r, st, z); kText(t, 12, y, stdFont, false); y += 24;
      StrPrintF(t, "Daylight %ld h %02ld", dm / 60, dm % 60); kText(t, 12, y, stdFont, false);
    }
    else kText("Sun: polar day or night here.", 12, y, stdFont, false);
    y += 24;
    StrPrintF(t, "Moon  %s, %d%% lit", moonPhase(&lit), lit); kText(t, 12, y, stdFont, false);
  } else kText("Sun and moon need a position.", 12, y, stdFont, false);
  kToggleRow(B_BARO, "Log with Offgrid closed", NULL, H - 104, baroBg);
}
static void draw(void);
static void trDrawMap(void);   // track.h: the track on the map, and the flags kept free of labels
static void trAvoid(void);
static Int16 lbFor(UInt8 kind);   // library.h: the kept article for a place's kind (its row, -1: none), its title, open it
static const char *lbTitleOf(Int16 i);
static void lbOpenRow(Int16 i);
static void lbStale(void);
#include "map.h"
#include "track.h"
#include "library.h"
static void draw(void) {
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Offgrid", NULL);
  { Coord tw = kTextW(viewName[view], boldFont) + 34, x = W - tw - 6;
    kFill(x, 3, tw, 26, true); kFill(x + 2, 5, tw - 4, 22, false);
    kFill(x + 8, 12, 11, 2, true); kFill(x + 10, 14, 7, 2, true); kFill(x + 12, 16, 3, 2, true);
    kText(viewName[view], x + 24, 7, boldFont, false);
    kAdd(B_TRIGGER, "", x, 0, tw, KTITLE); }
  if (view == V_COMPASS) drawCompass();
  else if (view == V_POINTS) drawPoints();
  else if (view == V_WEATHER) drawWeather();
  else if (view == V_SAFETY) drawSafety();
  else if (view == V_MAP) drawMap();
  else if (view == V_LIBRARY) drawLib();
  else drawTrip();
  if (view != V_SAFETY && view != V_MAP && view != V_LIBRARY && !(view == V_TRIP && tkSheet)) { b = kAdd(B_MARK, "Mark here", 12, H - 42, 150, 34); kDrawButton(b, boldFont); }
  if (view == V_COMPASS && npts > 1) { b = kAdd(B_NEXT, "Next target", W - 162, H - 42, 150, 34); kDrawButton(b, boldFont); }
  if (popup) { kClear(); drawPopup(); }   // only the list can be hit while it is open
}

static void mark(void) {
  Point *p;
  DateTimeType dt;
  if (!fix) { kCustomAlert(InfoAlert, "No position yet, so nothing to mark.", NULL, NULL); return; }
  if (npts >= MAXP) { kCustomAlert(InfoAlert, "24 points at most: delete one in Points first.", NULL, NULL); return; }
  p = &pts[npts];
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  StrPrintF(p->name, "Point %d %02d:%02d", npts + 1, dt.hour, dt.minute);
  p->lat = lat; p->lon = lon; p->alt = alt;
  if (target < 0) target = npts;
  npts++;
  savePoints();
}
static void sendPoint(Int16 i) {   // to everyone on the node's first channel, after asking
  char a[16], b[16], t[96];
  Int16 m = meshState();
  if (i < 0 || i >= npts) return;
  if (m != 2) { kCustomAlert(InfoAlert, m == 1 ? "Your node is not connected now. Open Mesh, then try again." : "Set up Mesh with your node first.", NULL, NULL); draw(); return; }
  fmtDegN(pts[i].lat, a, true); fmtDegN(pts[i].lon, b, true);
  StrPrintF(t, "Point %s: geo:%s,%s %ld m", pts[i].name, a, b, (Int32)pts[i].alt);
  if (kCustomAlert(SendAlert, pts[i].name, t, NULL) == 0) meshSend(t);
  draw();
}
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (popup) {
    popup = false;
    if (b && b->id >= B_ITEM && b->id < B_ITEM + V_N) view = (UInt8)(b->id - B_ITEM);
    if (view == V_LIBRARY) { lbLoaded = false; lbPoll(); }   // what Wiki kept since
    draw();
    return;
  }
  if (!b) { if (view == V_MAP) mapPen(x, y); return; }
  if (b->id == B_TRIGGER) { popup = true; draw(); }
  else if (view == V_MAP && mapButton(b->id)) return;
  else if (view == V_TRIP && trButton(b->id)) return;
  else if (view == V_LIBRARY && lbButton(b->id)) return;
  else if (b->id == B_MARK) { mark(); draw(); }
  else if (b->id == B_NEXT) { target = (Int16)((target + 1) % npts); savePoints(); draw(); }
  else if (b->id >= B_PGO && b->id < B_PGO + MAXP) { target = (Int16)(b->id - B_PGO); savePoints(); view = V_COMPASS; draw(); }
  else if (b->id >= B_PDEL && b->id < B_PDEL + MAXP) {
    Int16 i, at = (Int16)(b->id - B_PDEL);
    for (i = at; i + 1 < npts; i++) pts[i] = pts[i + 1];
    npts--;
    if (target == at) target = -1; else if (target > at) target--;
    savePoints(); draw();
  }
  else if (b->id == B_PUP) { ptop -= perPage(); draw(); }
  else if (b->id == B_PDOWN) { ptop += perPage(); draw(); }
  else if (b->id >= B_PSEND && b->id < B_PSEND + MAXP) sendPoint((Int16)(b->id - B_PSEND));
  else if (b->id >= B_T1 && b->id < B_T1 + 4) { timerStart((UInt32)tHours[b->id - B_T1] * 3600); draw(); }
  else if (b->id == B_TOK) { imOk(); draw(); }
  else if (b->id == B_TSTOP) { timerEnd(); draw(); }
  else if (b->id == B_BARO) {
    baroBg = !baroBg;
    if (baroBg) kWriteFile(BASE, BASE "/barolog", "1\n", 2); else VFSFileDelete(vol, BASE "/barolog");
    kToggleSet(b, baroBg);   // only the box
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart, lastAsk = 0;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  loadPoints(); loadBaro(); loadLast();
  { FileRef f; if (VFSFileOpen(vol, BASE "/barolog", vfsModeRead, &f) == errNone) { baroBg = true; VFSFileClose(f); } }
  useMesh(true); lastAsk = TimGetTicks();
  nowS = utcNow(); readFix(); loadTimer();
  mapInit();
  trInit();
  { char *bk = readMax(BASE "/back", 8);   // left for the Wiki app (Library, a place's article): back on that view
    if (bk) { if (StrAToI(bk) < V_N) view = (UInt8)StrAToI(bk); MemPtrFree(bk); VFSFileDelete(vol, BASE "/back"); } }
  if (tState != T_OFF) view = V_SAFETY;   // a timer runs, or ran out while the app was closed
  timerTick();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, rtAsked ? SysTicksPerSecond() / 2 : 3 * SysTicksPerSecond());   // a route asked for: look often
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == nilEvent) {
      if (TimGetTicks() - lastAsk > 30 * SysTicksPerSecond()) {   // Mesh may have switched it off; offgrid.sh may have let use go
        VFSFileCreate(vol, MESH "/use"); meshAsk("sense on"); lastAsk = TimGetTicks();
        if (baroBg) loadBaro();   // offgrid.sh adds the samples
      }
      { Boolean ch = readFix(), tc = timerTick();
        if (view == V_MAP && ch) ch = mapMoved();   // e-ink: the map only when the marker moved enough to see
        if (view == V_MAP && mapSheet == 3 && mgPoll()) ch = true;   // Get maps: maps.sh's status and list
        if (rtAsked && rtPoll() && view == V_MAP && !mapSheet) ch = true;   // route.sh has answered
        if (trPoll() && view == V_TRIP) ch = true;   // the recording: new points, or its state
        if (view == V_LIBRARY && lbPoll()) ch = true;   // wiki.sh: how far the survival pack is
        if ((ch || tc) && !popup && !kMenuOpen()) draw(); }
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == gpsCmd) meshAsk("gps on");
      if (e.data.menu.itemID == exportCmd) {
        static char msg[120];
        Boolean ok;
        UInt16 n = exportGpx(&ok);
        if (ok) StrPrintF(msg, "Saved PALM/Offgrid/points.gpx (%u point%s).", n, n == 1 ? "" : "s");
        else StrCopy(msg, "Could not write PALM/Offgrid/points.gpx.");
        kCustomAlert(InfoAlert, msg, NULL, NULL);
      }
      if (e.data.menu.itemID == importCmd) importGpx();
      if (e.data.menu.itemID == trackCmd) trExportMenu();
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  // with a timer, background logging or a recording the helper keeps the node (it lets go itself); without the helper, as before
  if (!((tState != T_OFF || baroBg || recState == R_ON) && helperKnown())) useMesh(false);
  trFree(&trCur); trFree(&trOld);
  if (mapHave) mapState();
  rtFree(); plFree();
  mapClose();
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
