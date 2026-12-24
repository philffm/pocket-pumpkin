// Clock: a big clock and a meeting timer (kindle-palmos). Variants A and C of the design canvas together.
// Tap 5, 10, 25, 30 or 45 to start the timer; +5 min adds time, Pause holds it, End stops it.
// No speaker on the Kindle: for the last 5 minutes the screen turns black (white on black), and at 0
// the front light blinks (Home's light file, PALM/light, which libkindle applies) and TIME'S UP shows
// until the screen is tapped.
#include "resource.h"
#include "../kui.h"
#include "../sunpos.h"
#define KTZ_DELTA 2082844800UL   // Palm seconds (since 1904) to unix seconds
#include "worldmap.h"

#define CREATOR 'Kclk'
typedef struct { UInt32 start, end, left; Boolean running, paused; UInt16 minutes; } Prefs;   // left: seconds, while paused
static Prefs s;
static Boolean ringing;
typedef struct { UInt8 hour, min; Boolean on, weekdays; } Alarm;
static Alarm al;                      // preference 1
static Boolean alarmView;             // setting the alarm instead of the clock and timer
static Boolean alarmRinging;          // alarm.sh rings: PALM/Alarm/ringing
static char alarmLabel[24];
static Boolean speakerView;           // choosing the alarm's speakers
#define MAXDEV 6
static char btText[1024], favText[200], devLabel[MAXDEV][40], favLabel[40];
static char *devMac[MAXDEV], *devName[MAXDEV];
static UInt16 ndev;
static Boolean worldView, mapView;    // the world time list, or its map with the night and the sun
enum { B_WORLD = 150, W_BACK = 151, W_MAP = 152, W_LIST = 153, W_ROW = 160 };
enum { B_5 = 5, B_10 = 10, B_25 = 25, B_30 = 30, B_45 = 45, B_PLUS = 100, B_PAUSE, B_END, B_ALARM,
  A_HM, A_HP, A_MM, A_MP, A_DAYS, A_ONOFF, A_TRY, A_DONE, A_SPEAKERS, A_BACK, A_DEV };

static UInt32 now(void) { return TimGetSeconds(); }
static Int32 remaining(void) {
  if (!s.running) return 0;
  if (s.paused) return (Int32)s.left;
  return (Int32)(s.end - now());
}

// ------------------------------------------------------------------ the front light (no speaker)
static Int16 readLight(void) {
  UInt16 vol; UInt32 it = vfsIteratorStart, got = 0; FileRef f; char b[8]; Int16 v = 0, i = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, "/PALM/light", vfsModeRead, &f) != errNone) return -1;
  VFSFileRead(f, sizeof(b) - 1, b, &got); VFSFileClose(f); b[got] = 0;
  while (b[i] >= '0' && b[i] <= '9') v = v * 10 + (b[i++] - '0');
  return i ? v : -1;
}
static void writeLight(Int16 v) {
  char b[8];
  StrPrintF(b, "%d\n", v);
  kWriteFile("/PALM", "/PALM/light", b, StrLen(b));
}
static void blink(void) {   // libkindle checks the file a few times a second
  Int16 level = readLight(), on, i;
  on = level > 0 ? level : 14;
  for (i = 0; i < 4; i++) {
    writeLight(level > 0 ? 0 : on); SysTaskDelay(SysTicksPerSecond() * 7 / 10);
    writeLight(level > 0 ? on : 0); SysTaskDelay(SysTicksPerSecond() * 7 / 10);
  }
  writeLight(level >= 0 ? level : 0);
}

// ------------------------------------------------------------------ alarm (alarm.sh does the ringing)
static Boolean exists(const char *path) {
  UInt16 vol; UInt32 it = vfsIteratorStart; FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
static void saveAlarm(void) {
  char b[24];
  UInt16 vol; UInt32 it = vfsIteratorStart;
  if (al.on) {
    StrPrintF(b, "%02d:%02d %s\n", al.hour, al.min, al.weekdays ? "weekdays" : "daily");
    kWriteFile("/PALM/Alarm", "/PALM/Alarm/set", b, StrLen(b));
  } else if (VFSVolumeEnumerate(&vol, &it) == errNone) VFSFileDelete(vol, "/PALM/Alarm/set");
}

// your speakers for the alarm, first choice first: PALM/Alarm/speakers, one address a line
static UInt32 readText(const char *path, char *buf, UInt32 size) {
  UInt16 vol; UInt32 it = vfsIteratorStart, got = 0; FileRef f;
  buf[0] = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, size - 1, buf, &got); VFSFileClose(f); buf[got] = 0;
  return got;
}
static void readDevices(void) {   // the paired devices from audio.sh's PALM/Audio/bt: "p|address|name"
  char *p = btText, *q;
  ndev = 0;
  readText("/PALM/Audio/bt", btText, sizeof(btText));
  readText("/PALM/Alarm/speakers", favText, sizeof(favText));
  while (*p && ndev < MAXDEV) {
    q = StrChr(p, '\n');
    if (q) *q = 0;
    if (p[0] == 'p' && p[1] == '|') {
      char *bar = StrChr(p + 2, '|');
      if (bar) { *bar = 0; devMac[ndev] = p + 2; devName[ndev] = bar + 1; ndev++; }
    }
    if (!q) break;
    p = q + 1;
  }
}
static UInt16 favPlace(const char *mac) {   // 1, 2, ... or 0: not a favourite
  const char *p = favText;
  UInt16 place = 1, len = StrLen(mac);
  while (*p) {
    char *q = StrChr(p, '\n');
    if (StrNCompare(p, mac, len) == 0 && (p[len] == '\n' || p[len] == 0)) return place;
    if (!q) break;
    p = q + 1; place++;
  }
  return 0;
}
static void toggleSpeaker(const char *mac) {
  char out[200];
  char *p = favText;
  Boolean had = favPlace(mac) != 0;
  out[0] = 0;
  while (*p) {
    char *q = StrChr(p, '\n');
    if (q) *q = 0;
    if (*p && StrCompare(p, mac) != 0 && StrLen(out) + StrLen(p) + 2 < sizeof(out)) { StrCat(out, p); StrCat(out, "\n"); }
    if (!q) break;
    p = q + 1;
  }
  if (!had && StrLen(out) + StrLen(mac) + 2 < sizeof(out)) { StrCat(out, mac); StrCat(out, "\n"); }
  kWriteFile("/PALM/Alarm", "/PALM/Alarm/speakers", out, StrLen(out));
}

// ------------------------------------------------------------------ world time
// No time zone database on the Kindle: a short list of cities with the standard offset and the daylight saving rule.
// The home city says which zone the Kindle's own clock is in; the others are worked out from it.
typedef struct { const char *name; Int16 std; UInt8 rule; } City;   // rule: 0 none, 1 Europe, 2 USA, 3 Sydney, 4 New Zealand
static const City cities[] = {
  { "Berlin", 60, 1 }, { "Amsterdam", 60, 1 }, { "Madrid", 60, 1 }, { "London", 0, 1 }, { "Lisbon", 0, 1 },
  { "Athens", 120, 1 }, { "Istanbul", 180, 0 }, { "Moscow", 180, 0 }, { "Cairo", 120, 0 }, { "Nairobi", 180, 0 },
  { "Cape Town", 120, 0 }, { "Dubai", 240, 0 }, { "Delhi", 330, 0 }, { "Bangkok", 420, 0 }, { "Singapore", 480, 0 },
  { "Shanghai", 480, 0 }, { "Tokyo", 540, 0 }, { "Seoul", 540, 0 }, { "Sydney", 600, 3 }, { "Auckland", 720, 4 },
  { "Honolulu", -600, 0 }, { "Anchorage", -540, 2 }, { "Los Angeles", -480, 2 }, { "Denver", -420, 2 },
  { "Chicago", -360, 2 }, { "Mexico City", -360, 0 }, { "New York", -300, 2 }, { "Sao Paulo", -180, 0 }, { "Reykjavik", 0, 0 }
};
#define NCITY ((UInt16)(sizeof(cities) / sizeof(cities[0])))
typedef struct { UInt8 home, city[5]; } World;
static World wd;                       // preference 2

static UInt32 atUtc(Int16 year, UInt8 month, UInt8 day, Int32 minutes) {   // seconds of that date and minutes into the day
  DateTimeType d;
  MemSet(&d, sizeof(d), 0);
  d.year = year; d.month = month; d.day = day;
  return TimDateTimeToSeconds(&d) + (UInt32)(minutes * 60);
}
static UInt8 nthSunday(Int16 year, UInt8 month, Int16 n) {   // n = 1, 2, ... or -1: the last Sunday
  UInt8 dow = DayOfWeek(month, 1, year), first = 1 + (7 - dow) % 7, last = DaysInMonth(month, year);
  if (n > 0) return first + 7 * (n - 1);
  return first + 7 * ((last - first) / 7);
}
static Boolean dstOn(const City *c, UInt32 utc) {
  DateTimeType d;
  Int32 std = c->std;
  UInt32 a, b;
  TimSecondsToDateTime(utc + (UInt32)(std * 60), &d);
  switch (c->rule) {
    case 1: a = atUtc(d.year, 3, nthSunday(d.year, 3, -1), 60); b = atUtc(d.year, 10, nthSunday(d.year, 10, -1), 60); return utc >= a && utc < b;
    case 2: a = atUtc(d.year, 3, nthSunday(d.year, 3, 2), 120 - std); b = atUtc(d.year, 11, nthSunday(d.year, 11, 1), 60 - std); return utc >= a && utc < b;
    case 3: a = atUtc(d.year, 10, nthSunday(d.year, 10, 1), 120 - std); b = atUtc(d.year, 4, nthSunday(d.year, 4, 1), 120 - std); return utc >= a || utc < b;
    case 4: a = atUtc(d.year, 9, nthSunday(d.year, 9, -1), 120 - std); b = atUtc(d.year, 4, nthSunday(d.year, 4, 1), 120 - std); return utc >= a || utc < b;
  }
  return false;
}
static Int32 offsetMin(const City *c, UInt32 utc) { return c->std + (dstOn(c, utc) ? 60 : 0); }
static UInt32 utcNow(void) {   // the Kindle's clock is in the home city's zone
  const City *h = &cities[wd.home];
  UInt32 local = now(), guess = local - (UInt32)(h->std * 60);
  return local - (UInt32)(offsetMin(h, guess) * 60);
}
static void saveWorld(void) { PrefSetAppPreferences(CREATOR, 2, 1, &wd, sizeof(wd), true); }

static void drawWorld(void) {
  UInt16 i;
  Coord y = KTITLE + 6, rowH = 58;
  UInt32 utc = utcNow();
  Int32 offHome = offsetMin(&cities[wd.home], utc);
  Int32 dayHome = (Int32)((utc + (UInt32)(offHome * 60)) / 86400);
  kScreen(); kClear(); kFill(0, 0, W, H, false);
  kTitle("World time", "");
  for (i = 0; i < 6; i++) {
    const City *c = &cities[i == 0 ? wd.home : wd.city[i - 1]];
    Int32 off = offsetMin(c, utc), diff = off - offHome, dd = (Int32)((utc + (UInt32)(off * 60)) / 86400) - dayHome;
    DateTimeType d;
    char t[8], sub[40];
    TimSecondsToDateTime(utc + (UInt32)(off * 60), &d);
    StrPrintF(t, "%02d:%02d", d.hour, d.minute);
    if (i == 0) StrPrintF(sub, "Here (tap to change)");
    else {
      const char *day = dd < 0 ? "yesterday" : dd > 0 ? "tomorrow" : "today";
      Int32 a = diff < 0 ? -diff : diff;
      if (diff % 60) StrPrintF(sub, "%s%ld:%02ld h, %s", diff < 0 ? "-" : "+", (long)(a / 60), (long)(a % 60), day);
      else StrPrintF(sub, "%s%ld h, %s", diff < 0 ? "-" : "+", (long)(a / 60), day);
    }
    kText(c->name, 12, y + 4, boldFont, false);
    kText(sub, 12, y + 28, stdFont, false);
    kText(t, W - 12 - kTextW(t, largeBoldFont), y + 10, largeBoldFont, false);
    { Coord x; for (x = 8; x < W - 8; x += 4) WinDrawPixel(x, y + rowH - 2); }
    kAdd(W_ROW + i, "", 0, y, W, rowH);
    y += rowH;
  }
  kText("Tap a city to change it", 12, y + 8, stdFont, false);
  kAdd(W_BACK, "Back", 12, H - 46, 90, 38);
  kAdd(W_MAP, "Map", W - 12 - 90, H - 46, 90, 38);
  { UInt16 k; for (k = 0; k < nkb; k++) if (kb[k].id == W_BACK || kb[k].id == W_MAP) kDrawButton(&kb[k], boldFont); }
}

// The map: the coasts, the night as a dotted shade, the sun over the place where it is noon, and the six cities.
// The same six as the list; where they are lies in cityPos (longitude and latitude in tenths of a degree, as cities[]).
static const Int16 cityPos[][2] = {
  { 134, 525 }, { 49, 524 }, { -37, 404 }, { -1, 515 }, { -91, 387 }, { 237, 380 }, { 290, 410 }, { 376, 558 }, { 312, 300 }, { 368, -13 },
  { 184, -339 }, { 553, 253 }, { 772, 286 }, { 1005, 138 }, { 1038, 14 }, { 1215, 312 }, { 1397, 357 }, { 1270, 376 }, { 1512, -339 }, { 1748, -369 },
  { -1579, 213 }, { -1499, 612 }, { -1182, 341 }, { -1050, 397 }, { -876, 419 }, { -991, 194 }, { -740, 407 }, { -466, -235 }, { -219, 641 }
};
#define MAP_N 85
#define MAP_S -60
static void mapXY(Coord mx, Coord my, Coord mw, Coord mh, Int32 lon10, Int32 lat10, Coord *x, Coord *y) {
  *x = mx + (Coord)(((lon10 + 1800) * (Int32)mw) / 3600);
  *y = my + (Coord)(((MAP_N * 10 - lat10) * (Int32)mh) / ((MAP_N - MAP_S) * 10));
}
static void drawMap(void) {
  static double cx[800];                 // cos of the longitude distance to the sun, one per two columns
  Coord mx = 8, mw = W - 16, mh, my = KTITLE + 6, x, y, sx, sy;
  UInt32 utc = utcNow();
  double decl, slon, sd, cd;
  UInt16 i;
  Int32 offHome = offsetMin(&cities[wd.home], utc);
  Int32 dayHome = (Int32)((utc + (UInt32)(offHome * 60)) / 86400);
  Coord cellW = W / 2, cy0;
  if (mw > 1500) mw = 1500;
  mh = (Coord)((Int32)mw * (MAP_N - MAP_S) / 360);
  kScreen(); kClear(); kFill(0, 0, W, H, false);
  kTitle("World map", "");
  kspSunPoint(utc - KTZ_DELTA, &decl, &slon);
  sd = kspSin(decl); cd = kspCos(decl);
  for (x = 0; x < mw; x += 2) cx[x / 2] = kspCos((x * 360.0 / mw - 180) - slon);
  for (y = 0; y < mh; y += 2) {   // night: the sun is below the horizon there; every other pixel of every other row
    double lat = MAP_N - y * (double)(MAP_N - MAP_S) / mh, sp = kspSin(lat), cp = kspCos(lat);
    for (x = 0; x < mw; x += 2) if (sp * sd + cp * cd * cx[x / 2] < 0) WinDrawPixel(mx + x, my + y);
  }
  kFrame(mx - 1, my - 1, mw + 2, mh + 2, 1);
  {   // the coasts
    const Int16 *t = mapWorld;
    while (*t) {
      Int16 n = *t++, k;
      Int32 ax = 0, ay = 0, bx, by, pl = 0, pa = 0;
      for (k = 0; k < n; k++, t += 2, ax = bx, ay = by, pl = t[-2], pa = t[-1]) {
        bx = mx + (Int32)(t[0] + 18000) * mw / 36000;
        by = my + (Int32)(MAP_N * 100 - t[1]) * mh / ((MAP_N - MAP_S) * 100);
        if (!k || t[1] < MAP_S * 100 || t[1] > MAP_N * 100 || pa < MAP_S * 100 || pa > MAP_N * 100) continue;
        if (t[0] - pl > 18000 || pl - t[0] > 18000) continue;   // across the date line
        WinDrawLine(ax, ay, bx, by);
      }
    }
  }
  {   // the sun: its way today is the line at the declination, the sun is where it is noon now
    Coord lx;
    mapXY(mx, my, mw, mh, (Int32)(slon * 10), (Int32)(decl * 10), &sx, &sy);
    for (lx = mx; lx < mx + mw; lx += 8) WinDrawPixel(lx, sy);
    kBar(sx - 6, sy - 6, 13, 13);
    { RectangleType r; RctSetRectangle(&r, sx - 4, sy - 4, 9, 9); WinEraseRectangle(&r, 4); }
    kBar(sx - 2, sy - 2, 5, 5);
    WinDrawLine(sx - 10, sy, sx - 7, sy); WinDrawLine(sx + 7, sy, sx + 10, sy);
    WinDrawLine(sx, sy - 10, sx, sy - 7); WinDrawLine(sx, sy + 7, sx, sy + 10);
  }
  for (i = 0; i < 6; i++) {   // the cities: the home one as a ring, the others filled, numbered like the list below
    UInt8 ci = i == 0 ? wd.home : wd.city[i - 1];
    Coord px, py;
    char nb[4];
    mapXY(mx, my, mw, mh, cityPos[ci][0], cityPos[ci][1], &px, &py);
    { RectangleType r; RctSetRectangle(&r, px - 6, py - 6, 13, 13); WinEraseRectangle(&r, 0); }
    if (i == 0) kFrame(px - 5, py - 5, 11, 11, 2); else kBar(px - 4, py - 4, 9, 9);
    StrPrintF(nb, "%d", i + 1);
    kText(nb, px + 8, py - 9, stdFont, false);
  }
  cy0 = my + mh + 12;
  for (i = 0; i < 6; i++) {   // the cities and their times, two columns
    const City *c = &cities[i == 0 ? wd.home : wd.city[i - 1]];
    Int32 off = offsetMin(c, utc), dd = (Int32)((utc + (UInt32)(off * 60)) / 86400) - dayHome;
    Coord cx0 = (i % 2) * cellW + 12, cy = cy0 + (i / 2) * 46;
    DateTimeType d;
    char t[40];
    TimSecondsToDateTime(utc + (UInt32)(off * 60), &d);
    StrPrintF(t, "%d %s", i + 1, c->name);
    kText(t, cx0, cy, boldFont, false);
    StrPrintF(t, "%02d:%02d %s", d.hour, d.minute, dd < 0 ? "yesterday" : dd > 0 ? "tomorrow" : "today");
    kText(t, cx0, cy + 22, stdFont, false);
  }
  kAdd(W_BACK, "Back", 12, H - 46, 90, 38);
  kAdd(W_LIST, "List", W - 12 - 90, H - 46, 90, 38);
  { UInt16 k; for (k = 0; k < nkb; k++) if (kb[k].id == W_BACK || kb[k].id == W_LIST) kDrawButton(&kb[k], boldFont); }
}
static void drawWorldPage(void) { if (mapView) drawMap(); else drawWorld(); }

// ------------------------------------------------------------------ screen
static Coord clockY = 42, ruleY = 114, labelY = 122, timerY = 150, leftY = 258, barY = 286, chipY = 342;
// On a taller screen (pixel style Sharp, 536 x 648) the blocks grow with it: kz for sizes, kh for where they sit.
// On Retro's screen (468 high, 402 wide or more) both are 1024, and every number is the one above.
static Int32 kz = 1024, kh = 1024;
#define KZ(v) ((Coord)(((Int32)(v) * kz) / 1024))
#define KY(v) ((Coord)(KTITLE + ((Int32)((v) - KTITLE) * kh) / 1024))

static void layout(void) {
  static const UInt16 mins[] = { 5, 10, 25, 30, 45 };
  static const char *ml[] = { "5", "10", "25", "30", "45" };
  UInt16 i;
  Coord cw, gap, x;
  kScreen();
  kClear();
  kz = kh = 1024;
  if (H > 544) {   // more than any Retro screen, also one without a dock
    kh = (Int32)H * 1024 / 468;
    kz = (Int32)W * 1024 / 402 < kh ? (Int32)W * 1024 / 402 : kh;
  }
  clockY = KY(42); ruleY = KY(114); labelY = KY(122); timerY = KY(150); leftY = KY(258); barY = KY(286); chipY = KY(342);
  cw = KZ(64); gap = KZ(10);
  x = (W - (5 * cw + 4 * gap)) / 2;
  for (i = 0; i < 5; i++) kAdd(mins[i], ml[i], x + i * (cw + gap), chipY, cw, KZ(36));
  {
    Coord bw = (W - 24 - 2 * 10) / 3, by = H - 46;
    if (s.running) {
      kAdd(B_PLUS, "+5 min", 12, by, bw, 38);
      kAdd(B_PAUSE, s.paused ? "Resume" : "Pause", 12 + bw + 10, by, bw, 38);
      kAdd(B_END, "End", 12 + 2 * (bw + 10), by, bw, 38);
    } else {   // no timer: the bottom row is the alarm
      if (al.on) StrPrintF(alarmLabel, "Alarm %02d:%02d", al.hour, al.min); else StrCopy(alarmLabel, "Alarm off");
      kAdd(B_ALARM, alarmLabel, 12, by, (W - 24 - 10) * 5 / 8, 38);
      kAdd(B_WORLD, "World", 12 + (W - 24 - 10) * 5 / 8 + 10, by, (W - 24 - 10) * 3 / 8, 38);
    }
  }
}

static void drawClock(void) {
  DateTimeType d;
  char t[8];
  TimSecondsToDateTime(now(), &d);
  StrPrintF(t, "%02d:%02d", d.hour, d.minute);
  kFill(0, clockY - 4, W, ruleY - clockY, false);
  kDigits(t, W / 2, clockY, KZ(38), KZ(62), KZ(10));
}

static void drawTimer(void) {
  char t[24], a[8], b[8];
  Int32 left = remaining();
  DateTimeType ds, de;
  UInt16 i;
  kFill(0, labelY, W, chipY - labelY - 4, false);
  for (i = 0; i < nkb; i++) {
    kb[i].on = (kb[i].id < 100 && s.running && s.minutes == kb[i].id) || (kb[i].id == B_ALARM && al.on);
    if (kb[i].id == B_PAUSE) kb[i].label = s.paused ? "Resume" : "Pause";
    kDrawButton(&kb[i], boldFont);
  }
  if (ringing) {
    kTextC("TIME'S UP", W / 2, labelY + 60, largeBoldFont);
    kTextC("tap to stop", W / 2, labelY + 100, stdFont);
    return;
  }
  if (!s.running) {
    kTextC("Timer", W / 2, labelY, boldFont);
    kDigits("--", W / 2, timerY, KZ(64), KZ(104), KZ(15));
    kTextC("tap a time to start", W / 2, leftY, boldFont);
    return;
  }
  TimSecondsToDateTime(s.start, &ds);
  TimSecondsToDateTime(s.paused ? now() + s.left : s.end, &de);
  if (s.paused) StrPrintF(t, "Timer \xB7 paused");
  else StrPrintF(t, "Timer \xB7 ends %02d:%02d", de.hour, de.minute);
  kTextC(t, W / 2, labelY, boldFont);
  if (left >= 60) { StrPrintF(t, "%ld", (long)((left + 59) / 60)); kDigits(t, W / 2, timerY, KZ(64), KZ(104), KZ(15)); kTextC("minutes left", W / 2, leftY, largeBoldFont); }
  else { StrPrintF(t, "%ld", (long)(left > 0 ? left : 0)); kDigits(t, W / 2, timerY, KZ(64), KZ(104), KZ(15)); kTextC("seconds left", W / 2, leftY, largeBoldFont); }
  {   // how much of the time has gone: a bar from the start to the end
    UInt32 total = (s.paused ? (now() - s.start) + s.left : s.end - s.start);
    UInt32 gone = total > (UInt32)(left > 0 ? left : 0) ? total - (UInt32)(left > 0 ? left : 0) : 0;
    Coord bw = W - 36;
    kFrame(18, barY, bw, 18, 3);
    kFill(18, barY, total ? (Coord)((Int32)bw * (Int32)gone / (Int32)total) : 0, 18, true);
    StrPrintF(a, "%02d:%02d", ds.hour, ds.minute);
    TimSecondsToDateTime(s.start + total, &de);
    StrPrintF(b, "%02d:%02d", de.hour, de.minute);
    kText(a, 18, barY + 21, stdFont, false);
    kText(b, W - 18 - kTextW(b, stdFont), barY + 21, stdFont, false);
  }
}

static Boolean dark(void) { return (s.running && !s.paused && remaining() <= 300) || ringing; }

static void drawAlarm(void) {
  char t[8];
  Coord bw = (W - 24 - 3 * 8) / 4, hw = (W - 24 - 10) / 2;
  UInt16 i;
  kClear();
  kFill(0, 0, W, H, false);
  kTitle("Alarm", al.on ? "on" : "off");
  StrPrintF(t, "%02d:%02d", al.hour, al.min);
  kDigits(t, W / 2, 58, 38, 62, 10);
  kAdd(A_HM, "-1 h", 12, 146, bw, 38);
  kAdd(A_HP, "+1 h", 12 + bw + 8, 146, bw, 38);
  kAdd(A_MM, "-5 min", 12 + 2 * (bw + 8), 146, bw, 38);
  kAdd(A_MP, "+5 min", 12 + 3 * (bw + 8), 146, bw, 38);
  kAdd(A_DAYS, al.weekdays ? "Monday to Friday" : "Every day", 12, 200, W - 24, 38);
  kAdd(A_ONOFF, al.on ? "Turn off" : "Turn on", 12, H - 92, W - 24, 38)->on = !al.on;
  kAdd(A_TRY, "Try it", 12, H - 46, hw, 38);
  kAdd(A_DONE, "Done", 12 + hw + 10, H - 46, hw, 38);
  for (i = 0; i < nkb; i++) kDrawButton(&kb[i], boldFont);
  readDevices();
  StrCopy(favLabel, "Speakers: any paired");
  for (i = 0; i < ndev; i++) if (favPlace(devMac[i]) == 1) { StrCopy(favLabel, "Speaker: "); StrNCat(favLabel, devName[i], sizeof(favLabel) - 1); }
  kAdd(A_SPEAKERS, favLabel, 12, 246, W - 24, 38);
  kDrawButton(&kb[nkb - 1], boldFont);
  kTextC("Gets louder and brighter slowly.", W / 2, 300, stdFont);
  kTextC("While on, the Kindle stays awake.", W / 2, 322, stdFont);
}

static void drawSpeakers(void) {
  UInt16 i, place;
  readDevices();
  kClear();
  kFill(0, 0, W, H, false);
  kTitle("Speakers", "for the alarm");
  for (i = 0; i < ndev; i++) {
    place = favPlace(devMac[i]);
    if (place) StrPrintF(devLabel[i], "%u. ", place); else devLabel[i][0] = 0;
    StrNCat(devLabel[i], devName[i], sizeof(devLabel[i]) - 1);
    kAdd(A_DEV + i, devLabel[i], 12, 48 + i * 46, W - 24, 38)->on = place != 0;
  }
  if (!ndev) kTextC("Pair one in System > Bluetooth.", W / 2, 120, stdFont);
  kAdd(A_BACK, "Done", 12, H - 46, W - 24, 38);
  for (i = 0; i < nkb; i++) kDrawButton(&kb[i], boldFont);
  if (ndev) kTextC("Tap in the order to try them.", W / 2, H - 72, stdFont);
}

static void drawAll(void) {
  RectangleType r;
  kScreen();
  if (alarmRinging) {
    kClear();
    kFill(0, 0, W, H, false);
    kTitle("Alarm", "");
    kTextC("ALARM", W / 2, 150, largeBoldFont);
    kTextC("tap to stop", W / 2, 200, stdFont);
    return;
  }
  if (worldView) { drawWorldPage(); return; }
  if (speakerView) { drawSpeakers(); return; }
  if (alarmView) { drawAlarm(); return; }
  layout();
  kFill(0, 0, W, H, false);
  {
    DateTimeType d; char right[24];
    TimSecondsToDateTime(now(), &d);
    StrPrintF(right, "%s %d %s", kDay[DayOfWeek(d.month, d.day, d.year)], d.day, kMon[d.month]);
    kTitle("Clock", right);
  }
  drawClock();
  kFill(14, ruleY - 4, W - 28, 4, true);
  drawTimer();
  if (dark()) { RctSetRectangle(&r, 0, KTITLE, W, H - KTITLE); WinInvertRectangle(&r, 0); }   // the last 5 minutes: black
}

// ------------------------------------------------------------------ timer
static void startTimer(UInt16 min) {
  s.minutes = min; s.start = now(); s.end = s.start + (UInt32)min * 60; s.running = true; s.paused = false; ringing = false;
}
static void tap(Coord x, Coord y) {
  KButton *b;
  if (alarmRinging) { kWriteFile("/PALM/Alarm", "/PALM/Alarm/stop", "1\n", 2); alarmRinging = false; drawAll(); return; }
  if (ringing) { ringing = false; s.running = false; drawAll(); return; }
  if ((b = kHit(x, y)) == NULL) return;
  if (worldView) {
    if (b->id == W_BACK) worldView = false;
    else if (b->id == W_MAP) mapView = true;
    else if (b->id == W_LIST) mapView = false;
    else if (b->id == W_ROW) wd.home = (wd.home + 1) % NCITY;
    else if (b->id > W_ROW && b->id < W_ROW + 6) { UInt8 *c = &wd.city[b->id - W_ROW - 1]; *c = (*c + 1) % NCITY; }
    saveWorld(); drawAll(); return;
  }
  if (b->id == B_ALARM) alarmView = true;
  else if (b->id == B_WORLD) worldView = true;
  else if (b->id > B_ALARM) {
    if (b->id == A_HM) al.hour = (al.hour + 23) % 24;
    else if (b->id == A_HP) al.hour = (al.hour + 1) % 24;
    else if (b->id == A_MM) al.min = (al.min + 55) % 60;
    else if (b->id == A_MP) al.min = (al.min + 5) % 60;
    else if (b->id == A_DAYS) al.weekdays = !al.weekdays;
    else if (b->id == A_ONOFF) al.on = !al.on;
    else if (b->id == A_TRY) kWriteFile("/PALM/Alarm", "/PALM/Alarm/test", "1\n", 2);
    else if (b->id == A_DONE) alarmView = false;
    else if (b->id == A_SPEAKERS) { speakerView = true; kAudio("bt refresh"); }
    else if (b->id == A_BACK) speakerView = false;
    else if (b->id >= A_DEV && b->id - A_DEV < ndev) toggleSpeaker(devMac[b->id - A_DEV]);
    if (b->id == A_HM || b->id == A_HP || b->id == A_MM || b->id == A_MP) al.on = true;   // setting a time turns it on
    if (b->id < A_TRY) saveAlarm();
  }
  else if (b->id < 100) startTimer(b->id);
  else if (!s.running) return;
  else if (b->id == B_PLUS) { if (s.paused) s.left += 300; else s.end += 300; }
  else if (b->id == B_PAUSE) {
    if (s.paused) { s.end = now() + s.left; s.paused = false; }
    else { s.left = (UInt32)(remaining() > 0 ? remaining() : 0); s.paused = true; }
  } else if (b->id == B_END) s.running = false;
  drawAll();
}

static Int32 nextWait(void) {   // ticks until the next redraw: the next minute, or every second at the end
  DateTimeType d;
  Int32 left = remaining();
  TimSecondsToDateTime(now(), &d);
  if (!(s.running && !s.paused && left <= 61) && (al.on || alarmView || alarmRinging)) return 3 * SysTicksPerSecond();   // watch for ringing
  if (s.running && !s.paused && left <= 61) return SysTicksPerSecond();
  if (s.running && !s.paused && left % 60 < 60 - d.second) return (left % 60 + 1) * SysTicksPerSecond();
  return (60 - d.second) * SysTicksPerSecond();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, prev, size = sizeof(s), er;
  Boolean wasDark = false;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  MemSet(&s, sizeof(s), 0);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s)) MemSet(&s, sizeof(s), 0);
  if (s.running && !s.paused && remaining() <= 0) s.running = false;   // it ran out while Clock was closed
  size = sizeof(al);
  if (PrefGetAppPreferences(CREATOR, 1, &al, &size, true) == noPreferenceFound || size != sizeof(al)) { MemSet(&al, sizeof(al), 0); al.hour = 7; al.weekdays = true; }
  size = sizeof(wd);
  if (PrefGetAppPreferences(CREATOR, 2, &wd, &size, true) == noPreferenceFound || size != sizeof(wd) || wd.home >= NCITY) {
    wd.home = 0; wd.city[0] = 2; wd.city[1] = 3; wd.city[2] = 26; wd.city[3] = 16; wd.city[4] = 18;   // Madrid, London, New York, Tokyo, Sydney
  }
  worldView = false;
  speakerView = false; alarmView = false; alarmRinging = exists("/PALM/Alarm/ringing");
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, nextWait());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { drawAll(); wasDark = dark(); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); wasDark = dark(); continue; }
    if (e.eType == nilEvent) {
      Boolean r = exists("/PALM/Alarm/ringing");
      if (r != alarmRinging) { alarmRinging = r; drawAll(); continue; }
      if (alarmRinging || (alarmView && !(s.running && !s.paused && remaining() <= 0))) continue;
      if (s.running && !s.paused && remaining() <= 0) { ringing = true; s.running = false; drawAll(); kAudio("sound beep timer"); blink(); wasDark = true; continue; }
      if (dark() != wasDark) { drawAll(); wasDark = dark(); continue; }
      if (dark()) drawAll();
      else {
        static Int32 shown = -1;   // redraw only when the minute or the minutes left change: the alarm makes us look often
        DateTimeType d;
        Int32 key;
        TimSecondsToDateTime(now(), &d);
        key = d.minute + 100 * ((remaining() + 59) / 60);
        if (worldView) { if (key != shown) { shown = key; drawWorldPage(); } continue; }
        if (key != shown || (s.running && !s.paused && remaining() <= 61)) { shown = key; drawClock(); drawTimer(); }
      }
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert); drawAll(); continue; }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(s), true);
  PrefSetAppPreferences(CREATOR, 1, 1, &al, sizeof(al), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return 0;
}
