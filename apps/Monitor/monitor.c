// Monitor: how busy the Kindle is (kindle-palmos). monitor.sh does the measuring; this draws PALM/Monitor/view and
// says in PALM/Monitor/active which page is open ("overview 24", "overview 7", "procs"). The view has lines
// "now|cpu*10|free MB|total MB|battery|charging|percent per hour", "sum|awake min|asleep min|battery at first|
// at last|highest bar", "cpu|<bars>" (z asleep, - no data), "bat|<bars>" and "p|name|cpu*10|MB".
// The Sensors pages ("sens now", "sens batt", "sens this") are answered with a view that starts "sen|<page>": "t|name|
// tenths of a degree" and "b|volt|mV", "b|cur|mA", "b|health|%", "b|cycles|n" (a line only for what the Kindle
// reports); "bat|<42 bars>", "bn|percent|charging", "bx|minutes since charge|tenths of % per day|tenths of % per
// night"; "d|part|y or n|name" for each part of "This Kindle". "sens sig" answers "w|dbm|-51" (only when the Wi-Fi
// level is plausible) and "w|t|seconds" (new with every turn); the places and their values are kept in PALM/Monitor/places.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Monitor"
#define MAXV 4000
#define MAXP 32

static UInt16 vol;
static char view[MAXV], shown[MAXV], work[MAXV];
static struct { const char *name; Int32 cpu, mb; } proc[MAXP];
static UInt16 nproc, procPage;
static Boolean onProcs, onSens, week, byMemory, noHelper;
static UInt16 sub;                   // the Sensors page
enum { S_NOW, S_BATT, S_THIS, S_SIG, S_BT };
static UInt32 asked;                 // when this page was asked for, 0 once it has answered
enum { B_24 = 1, B_7, B_PROCS, B_OVER, B_CPU, B_MEM, B_PREV, B_NEXT, B_SENS, B_SNOW, B_SBATT, B_STHIS, B_SSIG, B_SBT, B_BTSCAN, B_ADD, B_DEL, B_PLACE = 40 };

static UInt32 readFile(const char *path, char *buf, UInt32 max) {
  FileRef f;
  UInt32 got = 0;
  buf[0] = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got;
}
static char *nextField(char **p, char sep) {   // cuts the next field off *p
  char *a = *p, *e = StrChr(a, sep);
  if (e) { *e = 0; *p = e + 1; } else *p = a + StrLen(a);
  return a;
}
static Int32 toNum(const char *s) { Int32 v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }
static Int32 toInt(const char *s) { return *s == '-' ? -toNum(s + 1) : toNum(s); }
static const char *senName(void) { return sub == S_NOW ? "now" : sub == S_BATT ? "batt" : sub == S_SIG ? "sig" : sub == S_BT ? "bt" : "this"; }
// does this view answer the page that is open? A Sensors page wants "sen|<its name>"; the others must not get one.
// (A helper from before the Sensors pages answers any request with an overview.)
static Boolean answersMe(const char *v) {
  Boolean sen = v[0] == 's' && v[1] == 'e' && v[2] == 'n' && v[3] == '|';
  UInt16 n = StrLen(senName());
  if (!onSens) return !sen;
  return sen && !StrNCompare(v + 4, senName(), n) && v[4 + n] == '\n';
}

static void ask(void) {
  const char *w = onSens ? (sub == S_NOW ? "sens now\n" : sub == S_BATT ? "sens batt\n" : sub == S_SIG ? "sens sig\n" : "sens this\n")
                : onProcs ? "procs\n" : week ? "overview 7\n" : "overview 24\n";
  kWriteFile(BASE, BASE "/active", w, StrLen(w));
  asked = TimGetSeconds();
}

// the parsed view (pointers into work)
static const char *fNow[6], *fSum[5], *bars, *bats;
#define MAXT 8
#define MAXD 12
static struct { const char *name; Int32 v; } temp[MAXT];
static UInt16 ntemp, ndev;
static const char *bval[4], *fBx[3], *fBn[2];            // volt, cur, health, cycles ("" if not reported)
static struct { const char *name, *detail; Boolean yes; } dev[MAXD];
static const char *wDbm, *wT;                            // the Wi-Fi level ("" if not reported) and the helper's turn
static void parse(void) {
  char *p = work, *line, *tag;
  UInt16 i;
  for (i = 0; i < 6; i++) fNow[i] = "-";
  for (i = 0; i < 5; i++) fSum[i] = "0";
  bars = bats = ""; wDbm = wT = "";
  nproc = ntemp = ndev = 0;
  for (i = 0; i < 4; i++) bval[i] = "";
  for (i = 0; i < 3; i++) fBx[i] = "-";
  for (i = 0; i < 2; i++) fBn[i] = "-";
  StrCopy(work, shown);
  while (*p) {
    line = nextField(&p, '\n');
    tag = nextField(&line, '|');
    if (!StrCompare(tag, "now")) for (i = 0; i < 6; i++) fNow[i] = nextField(&line, '|');
    else if (!StrCompare(tag, "sum")) for (i = 0; i < 5; i++) fSum[i] = nextField(&line, '|');
    else if (!StrCompare(tag, "cpu")) bars = line;
    else if (!StrCompare(tag, "bat")) bats = line;
    else if (!StrCompare(tag, "t") && ntemp < MAXT) { temp[ntemp].name = nextField(&line, '|'); temp[ntemp++].v = toInt(line); }
    else if (!StrCompare(tag, "b")) {
      const char *k = nextField(&line, '|');
      i = !StrCompare(k, "volt") ? 0 : !StrCompare(k, "cur") ? 1 : !StrCompare(k, "health") ? 2 : !StrCompare(k, "cycles") ? 3 : 9;
      if (i < 4) bval[i] = line;
    }
    else if (!StrCompare(tag, "w")) { const char *k = nextField(&line, '|'); if (!StrCompare(k, "dbm")) wDbm = line; else if (!StrCompare(k, "t")) wT = line; }
    else if (!StrCompare(tag, "bx")) for (i = 0; i < 3; i++) fBx[i] = nextField(&line, '|');
    else if (!StrCompare(tag, "bn")) for (i = 0; i < 2; i++) fBn[i] = nextField(&line, '|');
    else if (!StrCompare(tag, "d") && ndev < MAXD) {
      dev[ndev].name = nextField(&line, '|'); dev[ndev].yes = nextField(&line, '|')[0] == 'y'; dev[ndev++].detail = line;
    }
    else if (!StrCompare(tag, "p") && nproc < MAXP) {
      proc[nproc].name = nextField(&line, '|');
      proc[nproc].cpu = toNum(nextField(&line, '|'));
      proc[nproc].mb = toNum(line);
      nproc++;
    }
  }
}

static Coord colX = 12, colW = 0;   // where the charts are drawn: the whole width, or one half when the screen is wide
static void tenths(char *s, Int32 v) { StrPrintF(s, "%ld.%ld", v / 10, v % 10); }
static void dotted(Coord y) { Coord x; for (x = 12; x < W - 12; x += 6) kFill(x, y, 2, 2, true); }
static void rightText(const char *s, Coord x, Coord y, FontID f) { kText(s, x - kTextW(s, f), y, f, false); }
static void button(UInt16 id, const char *label, Coord x, Coord w, Boolean on) {
  KButton *b = kAdd(id, label, x, H - 40, w, 34);
  b->on = on;
  kDrawButton(b, boldFont);
}

static void number(const char *s, const char *label, Coord cx) {
  kTextC(s, cx, KTITLE + 6, largeBoldFont);
  kTextC(label, cx, KTITLE + 38, stdFont);
}
// the CPU bars: scaled to the highest one (at least 10%), "asleep" over the longest sleep
static void chart(Coord y, Coord h, Int32 max) {
  const char *p = bars;
  UInt16 n = week ? 42 : 48, i, run = 0, best = 0, bestEnd = 0;
  Coord cw = colW ? colW : W - 24, x0 = colX, step = cw / n, top = max < 10 ? 10 : max;
  x0 += (cw - step * n) / 2;
  for (i = 0; i < n && *p; i++) {
    Coord x = x0 + i * step;
    if (*p == 'z') { if (++run > best) { best = run; bestEnd = i; } } else run = 0;
    if (*p >= '0' && *p <= '9') {
      Coord v = (Coord)(toNum(p) * h / top);
      kFill(x, y + h - (v < 2 ? 2 : v), step - 2, v < 2 ? 2 : v, true);
    }
    else if (*p == 'z') kFill(x + 1, y + h - 1, step - 4, 1, true);
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
  }
  kFill(colX, y + h, colW ? colW : W - 24, 2, true);
  if (best * step >= 56) kTextC("asleep", x0 + (bestEnd + 1) * step - best * step / 2, y + h - 18, stdFont);
}
// the battery as a line, 0 to 100 percent of the height between its lowest and highest
static void batteryLine(UInt16 n, Coord y, Coord h) {
  const char *p = bats;
  UInt16 i;
  Int32 lo = 100, hi = 0, v;
  Coord cw = colW ? colW : W - 24, x0 = colX, step = cw / n, px = -1, py = 0, x, yy;
  x0 += (cw - step * n) / 2;
  for (i = 0; i < n && *p; i++) {
    if (*p >= '0' && *p <= '9') { v = toNum(p); if (v < lo) lo = v; if (v > hi) hi = v; }
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
  }
  if (hi - lo < 10) { lo = hi > 10 ? hi - 10 : 0; hi = lo + 10; }
  for (p = bats, i = 0; i < n && *p; i++) {
    if (*p >= '0' && *p <= '9') {
      x = x0 + i * step + step / 2;
      yy = y + h - 4 - (Coord)((toNum(p) - lo) * (h - 8) / (hi - lo));
      if (px >= 0) { WinDrawLine(px, py, x, yy); WinDrawLine(px, py + 1, x, yy + 1); }
      kFill(x - 1, yy - 1, 3, 3, true);
      px = x; py = yy;
    }
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
  }
  kFill(colX, y + h, colW ? colW : W - 24, 2, true);
}

static void drawOverview(void) {
  char s[48], t[16];
  Int32 cpu = fNow[0][0] == '-' ? -1 : toNum(fNow[0]), max = toNum(fSum[4]);
  Coord y, room, ch, bh;
  kTitle("Monitor", NULL);
  if (fNow[3][0] != '-') { StrPrintF(s, "%s%%%s", fNow[3], fNow[4][0] == '1' ? " +" : ""); rightText(s, W - KMARGIN, KRULE + 5, boldFont); }
  if (cpu >= 0) StrPrintF(s, "%ld%%", (cpu + 5) / 10); else StrCopy(s, "-");
  number(s, "CPU now", W / 6);
  number(fNow[1], "MB free", W / 2);
  number(fNow[4][0] == '1' ? "+" : fNow[5], fNow[4][0] == '1' ? "charging" : "% batt./hour", W * 5 / 6);
  y = KTITLE + 60;
  dotted(y);
  room = H - 40 - 24 - y;                       // what's between the numbers and the last line
  if (W * 10 >= H * 13) {                       // wide: the CPU on the left, the battery on the right, side by side
    Coord half = (W - 36) / 2;
    ch = room - 34;
    colW = half; colX = 12;
    kText(week ? "CPU, last 7 days" : "CPU, last 24 hours", colX, y + 6, boldFont, false);
    StrPrintF(s, "max %ld%%", max);
    rightText(s, colX + half, y + 8, stdFont);
    chart(y + 30, ch, max);
    colX = 24 + half;
    kText("Battery", colX, y + 6, boldFont, false);
    if (fSum[2][0] != '-') { StrPrintF(s, "%s to %s%%", fSum[2], fSum[3]); rightText(s, colX + half, y + 8, stdFont); }
    batteryLine(week ? 42 : 48, y + 30, ch);
    colX = 12; colW = 0;
  } else {
  bh = room > 240 ? room * 2 / 5 : 0;           // no battery curve when the Graffiti area is open
  ch = room - bh - 34;
  kText(week ? "CPU, last 7 days" : "CPU, last 24 hours", 12, y + 6, boldFont, false);
  StrPrintF(s, "max %ld%%", max);
  rightText(s, W - 12, y + 8, stdFont);
  chart(y + 30, ch, max);
  y += ch + 34;
  if (bh) {
    kText("Battery", 12, y + 6, boldFont, false);
    if (fSum[2][0] != '-') { StrPrintF(s, "%s to %s%%", fSum[2], fSum[3]); rightText(s, W - 12, y + 8, stdFont); }
    batteryLine(week ? 42 : 48, y + 28, bh - 32);
  }
  }
  StrPrintF(s, "Awake %ld h", (toNum(fSum[0]) + 30) / 60);
  if (toNum(fSum[0]) < 90) StrPrintF(s, "Awake %ld min", toNum(fSum[0]));
  StrPrintF(t, "  asleep %ld h", (toNum(fSum[1]) + 30) / 60);
  if (toNum(fSum[1]) >= 30) StrCat(s, t);
  kText(s, 12, H - 60, stdFont, false);
  {
    static const UInt16 ids[4] = { B_24, B_7, B_SENS, B_PROCS };
    static const char *labels[4] = { "24 h", "7 days", "Sensors", "Processes" };
    UInt16 i;
    Coord x = 12, w, gap = 6;
    for (i = 0; i < 4; i++) {            // sized to the labels so that four fit in a row at any width
      w = kTextW(labels[i], boldFont) + 18;
      button(ids[i], labels[i], x, w, i == 0 ? !week : i == 1 ? week : false);
      x += w + gap;
    }
  }
}

// ---------------------------------------------------------------- Sensors: Now, Battery, This Kindle
static void sensHead(void) {
  static const UInt16 ids[4] = { B_SNOW, B_SBATT, B_STHIS, B_SSIG };
  static const char *labels[4] = { "Now", "Battery", "Kindle", "Signal" };
  UInt16 i;
  Coord ow = kTextW("Overview", boldFont) + KBTNPAD;
  kTitle("Sensors", NULL);
  kRow(12, KTITLE + 8, 34, boldFont, ids, labels, 4);
  for (i = 0; i < 4; i++) { KButton *b = kFind(ids[i]); b->on = (i == sub); kDrawButton(b, boldFont); }
  button(B_OVER, "Overview", 12, ow, false);
  button(B_SBT, "Bluetooth", 12 + ow + 8, kTextW("Bluetooth", boldFont) + KBTNPAD, sub == S_BT);
}
static void tile(const char *val, const char *label, UInt16 i) {
  Coord cx = (i & 1) ? W * 3 / 4 : W / 4, y = KTITLE + 54 + (i / 2) * 76;
  kTextC(val, cx, y, largeBoldFont);
  kTextC(label, cx, y + 32, stdFont);
}
static void deg(char *s, Int32 t) {        // tenths of a degree: "-3.5", "47.3"
  Int32 a = t < 0 ? -t : t;
  StrPrintF(s, "%s%ld.%ld", t < 0 ? "-" : "", a / 10, a % 10);
}
static UInt16 tn, tcap;                     // tiles drawn, and how many rows have room
static void addTile(const char *val, const char *label) { if (tn < tcap) tile(val, label, tn++); }
static void tempTiles(Boolean primaryOnes) {
  char v[24], l[40];
  UInt16 i;
  for (i = 0; i < ntemp; i++) {
    Boolean primary = !StrCompare(temp[i].name, "Processor") || !StrCompare(temp[i].name, "Battery");
    if (primary != primaryOnes) continue;
    deg(v, temp[i].v);
    StrPrintF(l, "%s \260C", temp[i].name);
    addTile(v, l);
  }
}
static void drawSensNow(void) {
  char v[24];
  Coord rows = (H - 66 - 52 - (KTITLE + 54)) / 76 + 1;
  tn = 0; tcap = (rows < 1 ? 1 : rows) * 2;
  tempTiles(true);                          // processor and battery, then the battery's values, then other sensors
  if (bval[0][0]) { Int32 mv = toNum(bval[0]); StrPrintF(v, "%ld.%02ld", mv / 1000, (mv % 1000) / 10); addTile(v, "Voltage V"); }
  if (bval[1][0]) addTile(bval[1], "Current mA");
  if (bval[2][0]) addTile(bval[2], "Health %");
  if (bval[3][0]) addTile(bval[3], "Charge cycles");
  tempTiles(false);
  if (!tn) {
    kTextC("This Kindle reports no", W / 2, KTITLE + 80, boldFont);
    kTextC("sensor values.", W / 2, KTITLE + 104, boldFont);
  }
  kText("Read while this page is open.", 12, H - 62, stdFont, false);
}
static void numberAt(const char *s, const char *label, Coord cx, Coord y) {
  kTextC(s, cx, y, largeBoldFont);
  kTextC(label, cx, y + 32, stdFont);
}
static void drawSensBatt(void) {
  char s[40];
  Int32 m = toNum(fBx[0]);
  Coord y, room;
  if (fBx[0][0] == '-') StrCopy(s, "-");
  else if (fBn[1][0] == '1') StrCopy(s, "now");
  else if (m < 90) StrPrintF(s, "%ld min", m);
  else if (m < 2880) StrPrintF(s, "%ld h", (m + 30) / 60);
  else StrPrintF(s, "%ld d", (m + 720) / 1440);
  numberAt(s, "since charge", W / 6, KTITLE + 52);
  if (fBx[1][0] == '-') StrCopy(s, "-"); else StrPrintF(s, "%ld.%ld%%", toNum(fBx[1]) / 10, toNum(fBx[1]) % 10);
  numberAt(s, "used/day", W / 2, KTITLE + 52);
  if (fBx[2][0] == '-') StrCopy(s, "-"); else StrPrintF(s, "%ld.%ld%%", toNum(fBx[2]) / 10, toNum(fBx[2]) % 10);
  numberAt(s, "asleep/night", W * 5 / 6, KTITLE + 52);
  y = KTITLE + 112;
  dotted(y);
  room = H - 40 - 28 - y;
  kText("Battery, last 7 days", 12, y + 6, boldFont, false);
  if (fBn[0][0] != '-') { StrPrintF(s, "%s%%", fBn[0]); rightText(s, W - 12, y + 8, stdFont); }
  if (room > 80) batteryLine(42, y + 30, room - 34);
  kText("Counted from the minute-by-minute record.", 12, H - 62, stdFont, false);
}
static void drawSensThis(void) {
  UInt16 i;
  Coord y = KTITLE + 52, lw, room;
  char s[40];
  for (i = 0; i < ndev; i++, y += 28) {
    kText(dev[i].name, 12, y, dev[i].yes ? boldFont : stdFont, false);
    lw = kTextW(dev[i].name, dev[i].yes ? boldFont : stdFont);
    room = W - 24 - lw - 14;
    if (dev[i].yes && dev[i].detail[0]) {
      StrNCopy(s, dev[i].detail, 30); s[30] = 0;
      while (s[0] && kTextW(s, stdFont) > room) s[StrLen(s) - 1] = 0;
      rightText(s, W - 12, y, stdFont);
    } else rightText(dev[i].yes ? "found" : "not reported", W - 12, y, stdFont);
    dotted(y + 24);
  }
  if (!ndev) kTextC("Nothing reported.", W / 2, KTITLE + 80, boldFont);
  kText("What the Kindle itself lists. Nothing is changed.", 12, H - 62, stdFont, false);
}
// ---------------------------------------------------------------- Sensors: Signal (the Wi-Fi level, and a list of places)
#define MAXPL 7
#define NSAMP 3
static struct { char name[28]; Int32 dbm; } place[MAXPL];     // dbm 0: not measured yet
static UInt16 nplace;
static Int16 measuring = -1;                                  // the place being measured
static Int32 samp[NSAMP];
static UInt16 nsamp;
static char lastT[16], typed[28];
static Boolean removing;
static void dbmText(char *s, Int32 d, const char *tail) { StrPrintF(s, "%s%ld%s", d < 0 ? "-" : "", d < 0 ? -d : d, tail); }   // StrPrintF leaves the sign out of %ld
static Int32 curDbm(void) { return wDbm[0] ? toInt(wDbm) : 0; }
static void savePlaces(void) {
  char buf[MAXPL * 40], *p = buf;
  UInt16 i;
  for (i = 0; i < nplace; i++) { dbmText(p, place[i].dbm, "\t"); p += StrLen(p); p += StrPrintF(p, "%s\n", place[i].name); }
  kWriteFile(BASE, BASE "/places", buf, (UInt32)(p - buf));
}
static void loadPlaces(void) {
  static char buf[MAXPL * 40];
  char *p = buf, *line, *name;
  nplace = 0;
  if (!readFile(BASE "/places", buf, sizeof(buf))) return;
  while (*p && nplace < MAXPL) {
    line = nextField(&p, '\n');
    name = StrChr(line, '\t');
    if (!name) continue;
    *name++ = 0;
    if (!*name) continue;
    place[nplace].dbm = toInt(line);
    StrNCopy(place[nplace].name, name, sizeof(place[0].name) - 1);
    place[nplace].name[sizeof(place[0].name) - 1] = 0;
    nplace++;
  }
}
static void sample(void) {   // a new answer from the helper while a place is being measured: keep its level; the middle of three is the value
  Int32 i, j, v;
  if (measuring < 0 || !onSens || sub != S_SIG) return;
  parse();
  if (!wT[0] || !StrCompare(wT, lastT)) return;
  StrNCopy(lastT, wT, sizeof(lastT) - 1);
  lastT[sizeof(lastT) - 1] = 0;
  if (!wDbm[0]) return;
  samp[nsamp++] = curDbm();
  if (nsamp < NSAMP) return;
  for (i = 1; i < NSAMP; i++) { v = samp[i]; for (j = i; j > 0 && samp[j - 1] > v; j--) samp[j] = samp[j - 1]; samp[j] = v; }
  place[measuring].dbm = samp[NSAMP / 2];
  measuring = -1;
  savePlaces();
}
static const char *quality(Int32 d) { return d >= -55 ? "excellent" : d >= -65 ? "good" : d >= -75 ? "fair" : d >= -85 ? "weak" : "very weak"; }
static void drawSensSig(void) {
  char v[40];
  Int32 d = curDbm(), best = -200, pct;
  UInt16 i, bi = 99;
  Coord y;
  if (d) {
    dbmText(v, d, " dBm");
    kTextC(v, W / 2, KTITLE + 54, largeBoldFont);
    kTextC(quality(d), W / 2, KTITLE + 86, boldFont);
    pct = (d + 95) * 100 / 50; if (pct < 3) pct = 3; if (pct > 100) pct = 100;
    kFrame(12, KTITLE + 116, W - 24, 16, 2);
    kFill(16, KTITLE + 120, (W - 32) * pct / 100, 8, true);
  } else {
    kTextC("No Wi-Fi level reported.", W / 2, KTITLE + 70, boldFont);
    kTextC("Connect to a network first.", W / 2, KTITLE + 96, stdFont);
  }
  for (i = 0; i < nplace; i++) if (place[i].dbm && place[i].dbm > best) { best = place[i].dbm; bi = i; }
  kText("PLACES", 12, KTITLE + 144, boldFont, false);
  for (i = 0, y = KTITLE + 170; i < nplace; i++, y += 36) {
    kAdd(B_PLACE + i, "", 0, y - 4, W, 36);
    if (i == bi) kText("*", 12, y, boldFont, false);
    kText(place[i].name, 30, y, i == bi || removing ? boldFont : stdFont, false);
    if ((Int16)i == measuring) StrPrintF(v, "measuring %u/%u", nsamp + 1, NSAMP);
    else if (removing) StrCopy(v, "remove");
    else if (place[i].dbm) dbmText(v, place[i].dbm, " dBm");
    else StrCopy(v, "tap to measure");
    kText(v, W - 12 - kTextW(v, stdFont), y, stdFont, false);
    dotted(y + 28);
  }
  if (!nplace) kText("Add the places you sit, then measure each.", 12, KTITLE + 176, stdFont, false);
  kText(nplace >= MAXPL ? "7 places at most: remove one to add more." : "Tap a place where you are. About 10 seconds.", 12, H - 62, stdFont, false);
  { Coord aw = kTextW("Add place", boldFont) + KBTNPAD, rw = kTextW("Remove", boldFont) + KBTNPAD;
    KButton *b = kAdd(B_ADD, "Add place", W - 12 - aw, H - 40, aw, 34); b->off = nplace >= MAXPL; kDrawButton(b, boldFont);
    b = kAdd(B_DEL, "Remove", W - 12 - aw - 8 - rw, H - 40, rw, 34); b->on = removing; kDrawButton(b, boldFont); }
}
static Boolean askName(void) {     // a name for a place, into typed
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  UInt16 button, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  Boolean ok = false;
  frm = FrmInitForm(TextForm);
  FrmSetActiveForm(frm);
  FrmCopyLabel(frm, TextLabel, "Name of the place");
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(sizeof(typed));
  ((char *)MemHandleLock(h))[0] = 0;
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  button = FrmDoDialog(frm);
  if (button == TextOK) {
    const char *s = FldGetTextPtr(fld);
    UInt16 n = 0;
    for (; s && *s && n < sizeof(typed) - 1; s++) typed[n++] = *s == '\t' || *s == '\n' ? ' ' : *s;
    typed[n] = 0;
    ok = n > 0;
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  return ok;
}

// ---------------------------------------------------------------- BT: what is on the air (Bluetooth LE), listened to by kbt
#define MAXL 24
static struct { char mac[18], name[32]; Int32 rssi, company, nus, age, conn; } le[MAXL];
static UInt16 nle;
static Boolean leTool, leOn;
static UInt32 leSum;
static UInt32 btRequested;
static void btRequest(const char *s) { kWriteFile("/PALM/Keyboard", "/PALM/Keyboard/request", s, StrLen(s)); btRequested = TimGetSeconds(); }
static void leaveBt(void) { btRequest("lestop\n"); VFSFileDelete(vol, "/PALM/Keyboard/active"); leOn = false; }
static Boolean btLoad(void) {   // PALM/Keyboard/state, written by kbt.sh while "active" is there; true when it changed
  static char buf[MAXV];
  char *p = buf, *line, *tag;
  UInt32 sum = 0, i;
  readFile("/PALM/Keyboard/state", buf, MAXV);
  for (i = 0; buf[i]; i++) sum = sum * 31 + (UInt8)buf[i];
  if (sum == leSum && leSum) return false;
  leSum = sum; nle = 0; leOn = false; leTool = false;
  while (*p) {
    line = nextField(&p, '\n');
    tag = nextField(&line, '|');
    if (!StrCompare(tag, "stack")) leTool = !StrCompare(line, "kbt");
    else if (!StrCompare(tag, "le")) leOn = line[0] == '1';
    else if (!StrCompare(tag, "l") && nle < MAXL) {
      StrNCopy(le[nle].mac, nextField(&line, '|'), 17); le[nle].mac[17] = 0;
      le[nle].rssi = toInt(nextField(&line, '|'));
      StrNCopy(le[nle].name, nextField(&line, '|'), 31); le[nle].name[31] = 0;
      le[nle].company = toNum(nextField(&line, '|'));
      le[nle].nus = toNum(nextField(&line, '|'));
      le[nle].age = toNum(nextField(&line, '|'));
      le[nle].conn = toNum(nextField(&line, '|'));
      nle++;
    }
  }
  return true;
}
static const char *maker(Int32 c) {   // the company numbers that are common nearby
  switch (c) {
    case 6: return "Microsoft"; case 76: return "Apple"; case 117: return "Samsung"; case 224: return "Google";
    case 301: return "Huawei"; case 343: return "Xiaomi"; case 89: return "Nordic"; case 135: return "Garmin";
    case 0x0499: return "Ruuvi"; case 0x02e5: return "Espressif"; default: return NULL;
  }
}
static void drawBt(void) {
  UInt16 order[MAXL], i, j, rows, k;
  Coord y;
  char s[64];
  sensHead();
  kText("Bluetooth LE nearby", 12, KTITLE + 52, boldFont, false);
  { KButton *b = kAdd(B_BTSCAN, leOn ? "Listening" : "Listen", W - 124, KTITLE + 46, 112, 34); b->on = leOn; kDrawButton(b, boldFont); }
  if (!leTool) {
    kText("This needs our own Bluetooth program,", 12, KTITLE + 100, stdFont, false);
    kText("running: turn Bluetooth on in System.", 12, KTITLE + 122, stdFont, false);
    return;
  }
  for (i = 0; i < nle; i++) {   // the strongest first
    for (j = i; j > 0 && le[order[j - 1]].rssi < le[i].rssi; j--) order[j] = order[j - 1];
    order[j] = i;
  }
  rows = (H - 40 - 12 - (KTITLE + 92)) / 50;
  if (!nle) kText(leOn ? "Listening\x85" : "Tap Listen: 30 seconds.", 12, KTITLE + 100, stdFont, false);
  for (i = 0, y = KTITLE + 90; i < rows && i < nle; i++, y += 50) {
    k = order[i];
    if (le[k].name[0]) StrCopy(s, le[k].name); else StrPrintF(s, "(no name) %s", le[k].mac + 9);
    s[26] = 0;
    kText(s, 12, y, le[k].nus ? boldFont : stdFont, false);
    StrPrintF(s, "%s%ld dBm", le[k].rssi < 0 ? "-" : "", le[k].rssi < 0 ? -le[k].rssi : le[k].rssi);
    rightText(s, W - 12, y, stdFont);
    { Int32 q = le[k].rssi + 100; Coord bw = q < 0 ? 2 : q > 60 ? 60 : (Coord)q; kFill(W - 12 - 60, y + 22, bw, 6, true); }
    s[0] = 0;
    if (le[k].nus) StrCat(s, "UART service \x95 ");
    if (maker(le[k].company)) { StrCat(s, maker(le[k].company)); StrCat(s, " \x95 "); }
    StrCat(s, le[k].conn ? "connectable" : "broadcast only");
    { char t[16]; StrPrintF(t, " \x95 %lds", le[k].age); StrCat(s, t); }
    FntSetFont(stdFont);
    WinDrawTruncChars(s, StrLen(s), 12, y + 22, W - 12 - 76);
    dotted(y + 46);
  }
}
static void drawSens(void) {
  if (sub == S_BT) { drawBt(); return; }
  sensHead();
  if (sub == S_NOW) drawSensNow(); else if (sub == S_BATT) drawSensBatt(); else if (sub == S_SIG) drawSensSig(); else drawSensThis();
}

static void drawProcs(void) {
  UInt16 order[MAXP], i, j, rows, pages, k;
  char s[48], t[16];
  Int32 cpu = fNow[0][0] == '-' ? -1 : toNum(fNow[0]), top = 1;
  Coord y;
  kTitle("Monitor", NULL);
  if (cpu >= 0) { StrPrintF(s, "CPU %ld%%", (cpu + 5) / 10); rightText(s, W - KMARGIN, KRULE + 5, boldFont); }
  { KButton *b = kAdd(B_CPU, "By CPU", 12, KTITLE + 8, 100, 34); b->on = !byMemory; kDrawButton(b, boldFont);
    b = kAdd(B_MEM, "By memory", 120, KTITLE + 8, 118, 34); b->on = byMemory; kDrawButton(b, boldFont); }
  for (i = 0; i < nproc; i++) {                 // sorted: insertion, the list is short
    for (j = i; j > 0 && (byMemory ? proc[order[j - 1]].mb < proc[i].mb : proc[order[j - 1]].cpu < proc[i].cpu); j--) order[j] = order[j - 1];
    order[j] = i;
  }
  for (i = 0; i < nproc; i++) { Int32 v = byMemory ? proc[i].mb : proc[i].cpu; if (v > top) top = v; }
  if (!byMemory && top < 100) top = 100;        // a full bar is at least 10% CPU
  rightText("CPU %", W - 90, KTITLE + 50, stdFont);
  rightText("MB", W - 12, KTITLE + 50, stdFont);
  rows = (H - 40 - 26 - (KTITLE + 70)) / 30;
  if (rows < 1) rows = 1;
  pages = nproc ? (nproc + rows - 1) / rows : 1;
  if (procPage >= pages) procPage = pages - 1;
  for (i = 0, y = KTITLE + 70; i < rows && (k = procPage * rows + i) < nproc; i++, y += 30) {
    Int32 v = byMemory ? proc[order[k]].mb : proc[order[k]].cpu;
    Coord bw = (Coord)(v * 76 / top);
    StrNCopy(s, proc[order[k]].name, 22); s[22] = 0;
    kText(s, 12, y, k == 0 && !procPage ? boldFont : stdFont, false);
    if (v) kFill(190, y + 4, bw < 2 ? 2 : bw, 12, true);
    tenths(t, proc[order[k]].cpu);
    rightText(t, W - 90, y, stdFont);
    StrPrintF(t, "%ld", proc[order[k]].mb);
    rightText(t, W - 12, y, stdFont);
    dotted(y + 24);
  }
  StrPrintF(s, "%ld of %s MB in use", toNum(fNow[2]) - toNum(fNow[1]), fNow[2]);
  if (nproc) kText(s, 12, H - 62, stdFont, false);
  button(B_OVER, "Overview", 12, kTextW("Overview", boldFont) + KBTNPAD, false);
  if (pages > 1) {
    button(B_PREV, "<", W - 140, 36, false);
    StrPrintF(s, "%u/%u", procPage + 1, pages);
    kTextC(s, W - 74, H - 32, boldFont);
    button(B_NEXT, ">", W - 48, 36, false);
  }
}

static void draw(void) {
  kScreen();
  {   // for finding why a turned screen is cut off: what size the app was given (no private data)
    static Coord lw, lh;
    if (W != lw || H != lh) { char t[32]; StrPrintF(t, "%d x %d\n", (int)W, (int)H); kWriteFile(BASE, BASE "/size", t, StrLen(t)); lw = W; lh = H; }
  }
  kFill(0, 0, W, H, false);
  kClear();
  parse();
  if (onSens && sub == S_BT) { drawBt(); return; }
  if (!shown[0] || !answersMe(shown)) {
    if (onSens) sensHead(); else kTitle("Monitor", NULL);
    kTextC(noHelper ? "The Kindle helper did not answer." : "Measuring...", W / 2, H / 2 - 10, boldFont);
    if (noHelper) kTextC("System > About this device > Reboot OS", W / 2, H / 2 + 16, stdFont);
    return;
  }
  if (onSens) drawSens(); else if (onProcs) drawProcs(); else drawOverview();
}

static void open(Boolean procs, Boolean w) {
  if (onSens && sub == S_BT) leaveBt();
  onProcs = procs; onSens = false; week = w; procPage = 0;
  ask();
  draw();                        // what is there already; the answer for this page follows in a few seconds
}
static void openSens(UInt16 page) {
  if (onSens && sub == S_BT && page != S_BT) leaveBt();
  onSens = true; onProcs = false; sub = page; noHelper = false; measuring = -1; removing = false; lastT[0] = 0;
  if (page == S_BT) {   // no helper here: kbt listens, kbt.sh copies its state while "active" is there
    kWriteFile("/PALM/Keyboard", "/PALM/Keyboard/active", "1", 1);
    leSum = 0; btLoad(); btRequest("lescan\n");
    draw(); return;
  }
  ask();
  draw();                        // what is there already; the answer for this page follows in a few seconds
}
static void poll(void) {
  if (onSens && sub == S_BT) { if (btLoad()) draw(); return; }
  if (readFile(BASE "/view", view, MAXV) && StrCompare(view, shown)) {
    // a view of the other range would be drawn with the wrong number of bars: wait for ours
    char *c = StrStr(view, "\ncpu|");
    UInt16 n = 0;
    if (c) for (c += 5; *c && *c != '\n'; c++) if (*c == ' ') n++;
    if (answersMe(view) && (onProcs || onSens || n == (week ? 42 : 48))) {
      Int32 before = 0;
      Int16 was = measuring;
      if (onSens && sub == S_SIG && shown[0]) { parse(); before = curDbm(); }
      StrCopy(shown, view); asked = 0; noHelper = false;
      sample();
      parse();
      // the level changes every few seconds: draw again only when it did, or a place is being measured
      if (onSens && sub == S_SIG && was < 0 && measuring < 0 && before && before == curDbm()) return;
      draw();
    }
  }
  if ((!shown[0] || !answersMe(shown)) && !noHelper && asked && TimGetSeconds() - asked > 15) { noHelper = true; draw(); }
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return;
  switch (b->id) {
    case B_24: open(false, false); break;
    case B_7: open(false, true); break;
    case B_PROCS: open(true, week); break;
    case B_SENS: openSens(S_NOW); break;
    case B_SNOW: openSens(S_NOW); break;
    case B_SBATT: openSens(S_BATT); break;
    case B_STHIS: openSens(S_THIS); break;
    case B_SSIG: openSens(S_SIG); break;
    case B_SBT: openSens(S_BT); break;
    case B_BTSCAN: btRequest("lescan\n"); break;
    case B_ADD:
      if (nplace >= MAXPL) break;
      if (askName()) { StrCopy(place[nplace].name, typed); place[nplace++].dbm = 0; savePlaces(); }
      removing = false; draw(); break;
    case B_DEL: removing = !removing; draw(); break;
    case B_OVER: open(false, week); break;
    default:
      if (b->id >= B_PLACE && b->id < B_PLACE + MAXPL && b->id - B_PLACE < nplace) {
        UInt16 i = b->id - B_PLACE, k;
        if (removing) { for (k = i; k + 1 < nplace; k++) place[k] = place[k + 1]; nplace--; removing = false; measuring = -1; savePlaces(); }
        else if (curDbm()) { measuring = i; nsamp = 0; lastT[0] = 0; place[i].dbm = 0; }
        draw();
      }
      break;
    case B_CPU: byMemory = false; procPage = 0; draw(); break;
    case B_MEM: byMemory = true; procPage = 0; draw(); break;
    case B_PREV: if (procPage) { procPage--; draw(); } break;
    case B_NEXT: procPage++; draw(); break;
  }
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent: tap(e->screenX, e->screenY); return false;
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/view");    // an old one would pass for now
  onProcs = onSens = week = byMemory = noHelper = false;
  sub = S_NOW;
  { char w[8];   // Home's battery asks for the Battery page: PALM/Monitor/start says "batt"
    if (readFile(BASE "/start", w, sizeof(w)) >= 4 && !StrNCompare(w, "batt", 4)) { onSens = true; sub = S_BATT; }
    VFSFileDelete(vol, BASE "/start"); }
  loadPlaces();
  view[0] = shown[0] = 0;
  ask();
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, SysTicksPerSecond() * 2);
    if (e.eType == nilEvent) { if (!kMenuOpen()) poll(); continue; }
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      if (SysHandleEvent(&e)) continue;
      if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) { kAlert(AboutAlert); draw(); } continue; }
      if (MenuHandleEvent(NULL, &e, &err)) continue;
    }
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetActiveForm(frm);
      FrmSetEventHandler(frm, handler);
      continue;
    }
    FrmDispatchEvent(&e);
  } while (e.eType != appStopEvent);
  VFSFileDelete(vol, BASE "/active");
  if (onSens && sub == S_BT) leaveBt();
  FrmCloseAllForms();
  return 0;
}
