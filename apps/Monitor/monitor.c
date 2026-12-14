// Monitor: how busy the Kindle is (kindle-palmos). monitor.sh does the measuring; this draws PALM/Monitor/view and
// says in PALM/Monitor/active which page is open ("overview 24", "overview 7", "procs"). The view has lines
// "now|cpu*10|free MB|total MB|battery|charging|percent per hour", "sum|awake min|asleep min|battery at first|
// at last|highest bar", "cpu|<bars>" (z asleep, - no data), "bat|<bars>" and "p|name|cpu*10|MB".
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
static Boolean onProcs, week, byMemory, noHelper;
static UInt32 asked;                 // when this page was asked for, 0 once it has answered
enum { B_24 = 1, B_7, B_PROCS, B_OVER, B_CPU, B_MEM, B_PREV, B_NEXT };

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

static void ask(void) {
  const char *w = onProcs ? "procs\n" : week ? "overview 7\n" : "overview 24\n";
  kWriteFile(BASE, BASE "/active", w, StrLen(w));
  asked = TimGetSeconds();
}

// the parsed view (pointers into work)
static const char *fNow[6], *fSum[5], *bars, *bats;
static void parse(void) {
  char *p = work, *line, *tag;
  UInt16 i;
  for (i = 0; i < 6; i++) fNow[i] = "-";
  for (i = 0; i < 5; i++) fSum[i] = "0";
  bars = bats = "";
  nproc = 0;
  StrCopy(work, shown);
  while (*p) {
    line = nextField(&p, '\n');
    tag = nextField(&line, '|');
    if (!StrCompare(tag, "now")) for (i = 0; i < 6; i++) fNow[i] = nextField(&line, '|');
    else if (!StrCompare(tag, "sum")) for (i = 0; i < 5; i++) fSum[i] = nextField(&line, '|');
    else if (!StrCompare(tag, "cpu")) bars = line;
    else if (!StrCompare(tag, "bat")) bats = line;
    else if (!StrCompare(tag, "p") && nproc < MAXP) {
      proc[nproc].name = nextField(&line, '|');
      proc[nproc].cpu = toNum(nextField(&line, '|'));
      proc[nproc].mb = toNum(line);
      nproc++;
    }
  }
}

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
  Coord x0 = 12, step = (W - 24) / n, top = max < 10 ? 10 : max;
  x0 += (W - 24 - step * n) / 2;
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
  kFill(12, y + h, W - 24, 2, true);
  if (best * step >= 56) kTextC("asleep", x0 + (bestEnd + 1) * step - best * step / 2, y + h - 18, stdFont);
}
// the battery as a line, 0 to 100 percent of the height between its lowest and highest
static void batteryLine(Coord y, Coord h) {
  const char *p = bats;
  UInt16 n = week ? 42 : 48, i;
  Int32 lo = 100, hi = 0, v;
  Coord x0 = 12, step = (W - 24) / n, px = -1, py = 0, x, yy;
  x0 += (W - 24 - step * n) / 2;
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
  kFill(12, y + h, W - 24, 2, true);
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
    batteryLine(y + 28, bh - 32);
  }
  StrPrintF(s, "Awake %ld h", (toNum(fSum[0]) + 30) / 60);
  if (toNum(fSum[0]) < 90) StrPrintF(s, "Awake %ld min", toNum(fSum[0]));
  StrPrintF(t, "  asleep %ld h", (toNum(fSum[1]) + 30) / 60);
  if (toNum(fSum[1]) >= 30) StrCat(s, t);
  kText(s, 12, H - 60, stdFont, false);
  button(B_24, "24 h", 12, 64, !week);
  button(B_7, "7 days", 84, 82, week);
  button(B_PROCS, "Processes", W - 130, 118, false);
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
  kFill(0, 0, W, H, false);
  kClear();
  parse();
  if (!shown[0]) {
    kTitle("Monitor", NULL);
    kTextC(noHelper ? "Needs the system update 0.43" : "Measuring...", W / 2, H / 2 - 10, boldFont);
    return;
  }
  if (onProcs) drawProcs(); else drawOverview();
}

static void open(Boolean procs, Boolean w) {
  onProcs = procs; week = w; procPage = 0;
  ask();
  draw();                        // what is there already; the answer for this page follows in a few seconds
}
static void poll(void) {
  if (readFile(BASE "/view", view, MAXV) && StrCompare(view, shown)) {
    // a view of the other range would be drawn with the wrong number of bars: wait for ours
    char *c = StrStr(view, "\ncpu|");
    UInt16 n = 0;
    if (c) for (c += 5; *c && *c != '\n'; c++) if (*c == ' ') n++;
    if (onProcs || n == (week ? 42 : 48)) { StrCopy(shown, view); asked = 0; noHelper = false; draw(); }
  }
  if (!shown[0] && !noHelper && asked && TimGetSeconds() - asked > 15) { noHelper = true; draw(); }
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return;
  switch (b->id) {
    case B_24: open(false, false); break;
    case B_7: open(false, true); break;
    case B_PROCS: open(true, week); break;
    case B_OVER: open(false, week); break;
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
  onProcs = week = byMemory = noHelper = false;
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
  FrmCloseAllForms();
  return 0;
}
