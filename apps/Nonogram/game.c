// Nonogram for PumpkinOS on Kindle (design "More games"): a 10 x 10 picture a day, from pack.h (a year of
// pictures, each solvable by line logic alone; gen_pack.py). Fill squares, mark the empty ones; drag to do a row
// at once. A line whose filled squares already match its numbers shows them gray. Solving the day's picture
// keeps a streak. Progress is kept in the app's preferences.
#include <PalmOS.h>
#include "resource.h"
#include "../kui.h"
#include "pack.h"

#define CREATOR 'KngR'
#define N 10

typedef struct {
  UInt8 cell[N * N];      // 0 empty, 1 filled, 2 marked
  UInt16 pic;             // picture in the pack
  UInt32 day;             // the day it belongs to (DateToDays), 0 for an extra one
  UInt8 solved, mark;     // mark: the Mark tool is on
  UInt16 streak;
  UInt32 lastSolved;      // day of the last solved daily picture
} State;

static State s;
static Coord gx, gy, cs, cluesW;
static Int16 dragVal = -1, lastCell = -1;

static UInt32 today(void) { DateTimeType dt; DateType d; TimSecondsToDateTime(TimGetSeconds(), &dt);
  d.year = dt.year - 1904; d.month = dt.month; d.day = dt.day; return DateToDays(d); }
static Boolean sol(Int16 r, Int16 c) { Int16 i = r * N + c; return (pack[s.pic * 13 + i / 8] >> (7 - i % 8)) & 1; }

static void startDay(void) {
  DateTimeType dt;
  UInt32 t = today();
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  MemSet(s.cell, sizeof(s.cell), 0);
  s.day = t;
  s.pic = (UInt16)((t + 3) % NPICS);   // the same picture for everybody on a day
  s.solved = 0;
}
static void another(void) {
  MemSet(s.cell, sizeof(s.cell), 0);
  s.day = 0;
  s.pic = (UInt16)(SysRandom(TimGetSeconds()) % NPICS);
  s.solved = 0;
}

// the clue of a line (row r or column c) from the solution, or from what is filled now
static Int16 clue(Boolean row, Int16 i, Boolean mine, UInt8 *out) {
  Int16 k, n = 0, run = 0;
  for (k = 0; k <= N; k++) {
    Boolean on = false;
    if (k < N) on = mine ? s.cell[row ? i * N + k : k * N + i] == 1 : sol(row ? i : k, row ? k : i);
    if (on) run++;
    else if (run) { out[n++] = (UInt8)run; run = 0; }
  }
  return n;
}
static Boolean lineDone(Boolean row, Int16 i) {
  UInt8 a[6], b[6];
  Int16 n = clue(row, i, false, a), m = clue(row, i, true, b), k;
  if (n != m) return false;
  for (k = 0; k < n; k++) if (a[k] != b[k]) return false;
  return true;
}
static Boolean solvedNow(void) {
  Int16 r, c;
  for (r = 0; r < N; r++) for (c = 0; c < N; c++) if ((s.cell[r * N + c] == 1) != sol(r, c)) return false;
  return true;
}

static void grayText(const char *t, Coord x, Coord y, Boolean gray) {
  RGBColorType g = { 0, 150, 150, 150 }, old;
  if (gray) WinSetTextColorRGB(&g, &old);
  kText(t, x, y, boldFont, false);
  if (gray) WinSetTextColorRGB(&old, NULL);
}

static void drawCell(Int16 r, Int16 c) {
  Coord x = gx + c * cs, y = gy + r * cs;
  UInt8 v = s.cell[r * N + c];
  kFill(x + 1, y + 1, cs - 1, cs - 1, false);
  if (v == 1) kFill(x + 3, y + 3, cs - 5, cs - 5, true);
  else if (v == 2) { WinDrawLine(x + 8, y + 8, x + cs - 8, y + cs - 8); WinDrawLine(x + cs - 8, y + 8, x + 8, y + cs - 8);
                     WinDrawLine(x + 9, y + 8, x + cs - 7, y + cs - 8); WinDrawLine(x + cs - 7, y + 8, x + 9, y + cs - 8); }
}

static void drawClues(void) {
  Int16 i, k, n;
  UInt8 cl[6];
  char t[4];
  kFill(0, gy - 4 * 18 - 4, W, 4 * 18 + 3, false);   // top clues
  kFill(0, gy, gx - 2, N * cs, false);              // left clues
  for (i = 0; i < N; i++) {
    Boolean done = lineDone(false, i);
    n = clue(false, i, false, cl);
    for (k = 0; k < n; k++) {
      StrPrintF(t, "%u", cl[k]);
      grayText(t, gx + i * cs + (cs - kTextW(t, boldFont)) / 2, gy - (n - k) * 18 - 4, done);
    }
    done = lineDone(true, i);
    n = clue(true, i, false, cl);
    { Coord x = gx - 8;
      for (k = n - 1; k >= 0; k--) {
        StrPrintF(t, "%u", cl[k]);
        x -= kTextW(t, boldFont);
        grayText(t, x, gy + i * cs + (cs - 22) / 2, done);
        x -= 8;
      } }
  }
}

static void drawGrid(void) {
  Int16 r, c;
  for (r = 0; r < N; r++) for (c = 0; c < N; c++) drawCell(r, c);
  for (r = 0; r <= N; r++) {   // lines, thicker every five
    Coord t = r % 5 == 0 ? 3 : 1;
    kFill(gx, gy + r * cs - (t > 1 ? 1 : 0), N * cs + 1, t, true);
    kFill(gx + r * cs - (t > 1 ? 1 : 0), gy, t, N * cs + 1, true);
  }
}

static void drawFooter(void) {
  KButton *b;
  char t[40];
  UInt32 d = today();
  kFill(0, H - 44, W, 44, false);
  b = kAdd(1, "Fill", 6, H - 40, 76, 34); b->inv = !s.mark; kDrawButton(b, boldFont);
  b = kAdd(2, "Mark", 88, H - 40, 80, 34); b->inv = s.mark; kDrawButton(b, boldFont);
  if (s.solved && s.day) StrPrintF(t, "Solved! %u day%s in a row", s.streak, s.streak == 1 ? "" : "s");
  else if (s.solved) StrCopy(t, "Solved!");
  else if (s.lastSolved + 1 >= d && s.streak) StrPrintF(t, "%u day%s in a row", s.streak, s.streak == 1 ? "" : "s");
  else StrCopy(t, s.day ? "Today's picture" : "Another picture");
  kText(t, W - 8 - kTextW(t, stdFont), H - 32, stdFont, false);
}

static void draw(void) {
  char t[24];
  DateTimeType dt;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  if (s.day) StrPrintF(t, "%s %u.%u.", kDay[DayOfWeek(dt.month, dt.day, dt.year)], dt.day, dt.month);
  else StrPrintF(t, "No. %u", s.pic + 1);
  kTitle("Nonogram", t);
  cs = (W - 16 - 84) / N;
  if (cs > (H - KTITLE - 4 * 18 - 10 - 50) / N) cs = (H - KTITLE - 4 * 18 - 10 - 50) / N;
  cluesW = W - 8 - N * cs;
  gx = W - 8 - N * cs;
  gy = KTITLE + 4 * 18 + 10;
  drawClues();
  drawGrid();
  drawFooter();
}

static void set(Int16 i, UInt8 v) {
  Int16 r = i / N, c = i % N;
  if (s.solved || s.cell[i] == v) return;
  s.cell[i] = v;
  drawCell(r, c);
  if (solvedNow()) {
    UInt32 d = today();
    s.solved = 1;
    if (s.day == d && s.lastSolved != d) { s.streak = s.lastSolved + 1 == d ? s.streak + 1 : 1; s.lastSolved = d; }
    { Int16 k; for (k = 0; k < N * N; k++) if (s.cell[k] == 2) s.cell[k] = 0; }   // the picture, without the marks
    draw();
    return;
  }
}

static Int16 cellAt(Coord x, Coord y) {
  if (x < gx || y < gy || x >= gx + N * cs || y >= gy + N * cs) return -1;
  return (Int16)((y - gy) / cs) * N + (x - gx) / cs;
}

static void penDown(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  Int16 i;
  if (b) {
    s.mark = b->id == 2;
    drawFooter();
    return;
  }
  if ((i = cellAt(x, y)) < 0 || s.solved) return;
  // the first square decides for the whole drag: fill (or mark) empty squares, or empty filled (or marked) ones
  if (s.mark) dragVal = s.cell[i] == 2 ? 0 : 2;
  else dragVal = s.cell[i] == 1 ? 0 : 1;
  lastCell = i;
  set(i, (UInt8)dragVal);
}
static void penMove(Coord x, Coord y) {
  Int16 i = cellAt(x, y);
  if (dragVal < 0 || i < 0 || i == lastCell) return;
  lastCell = i;
  set(i, (UInt8)dragVal);
}
static void penUp(void) {
  if (dragVal >= 0 && !s.solved) drawClues();   // gray the lines that are right now
  dragVal = -1; lastCell = -1;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(State);
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, false) == noPreferenceFound || size != sizeof(State)) { MemSet(&s, sizeof(s), 0); startDay(); }
  else if (s.day != today() && (s.day || s.solved)) startDay();   // a new morning: today's picture
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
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
    if (e.eType == penDownEvent) { penDown(e.screenX, e.screenY); continue; }
    if (e.eType == penMoveEvent) { penMove(e.screenX, e.screenY); continue; }
    if (e.eType == penUpEvent) { penUp(); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case todayCmd: startDay(); break;
        case anotherCmd: another(); break;
        case clearCmd: MemSet(s.cell, sizeof(s.cell), 0); s.solved = 0; break;
        case aboutCmd: kAlert(AboutAlert); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(State), false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
