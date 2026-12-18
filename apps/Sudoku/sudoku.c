// Sudoku for PumpkinOS on Kindle: a big grid and a number pad, one tap per number. Every puzzle has one solution.
// Drawn with the design language in apps/kui.h (see design/LANGUAGE.md).
#include <PalmOS.h>
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Ksdk'
#define CELL 32            // a square, in units
#define PADH 46

typedef struct { UInt8 given[81], cur[81]; UInt8 level, solved; Int16 sel; UInt16 magic; } State;
static State s;
static const char *levelName[3] = { "Easy", "Medium", "Hard" };
static const UInt8 clues[3] = { 40, 33, 28 };

static Coord gx, gy;       // the grid's top left
static Coord fontH(FontID f) { FontID o = FntSetFont(f); Coord h = FntCharHeight(); FntSetFont(o); return h; }

// ------------------------------------------------------------------ making a puzzle
static Boolean okAt(const UInt8 *g, Int16 i, UInt8 v) {
  Int16 r = i / 9, c = i % 9, k, br = r / 3 * 3, bc = c / 3 * 3;
  for (k = 0; k < 9; k++) {
    if (g[r * 9 + k] == v && r * 9 + k != i) return false;
    if (g[k * 9 + c] == v && k * 9 + c != i) return false;
    if (g[(br + k / 3) * 9 + bc + k % 3] == v && (br + k / 3) * 9 + bc + k % 3 != i) return false;
  }
  return true;
}

// the empty square with the fewest candidates; -1 when the grid is full, -2 when some square has none
static Int16 pick(const UInt8 *g, UInt8 *cand) {
  Int16 i, bi = -1, bn = 10;
  UInt8 v, n;
  for (i = 0; i < 81; i++) if (!g[i]) {
    n = 0;
    for (v = 1; v <= 9; v++) if (okAt(g, i, v)) n++;
    if (n == 0) return -2;
    if (n < bn) { bn = n; bi = i; }
  }
  if (bi >= 0) { n = 0; for (v = 1; v <= 9; v++) if (okAt(g, bi, v)) cand[n++] = v; cand[n] = 0; }
  return bi;
}

// fills g with a random complete grid
static Boolean fill(UInt8 *g, UInt16 *budget) {
  UInt8 cand[10];
  Int16 i = pick(g, cand);
  UInt8 k, n = 0;
  if (i == -1) return true;
  if (i == -2 || *budget == 0) return false;
  (*budget)--;
  while (cand[n]) n++;
  for (k = n; k > 1; k--) { UInt8 j = SysRandom(0) % k, t = cand[k - 1]; cand[k - 1] = cand[j]; cand[j] = t; }
  for (k = 0; k < n; k++) {
    g[i] = cand[k];
    if (fill(g, budget)) return true;
  }
  g[i] = 0;
  return false;
}

// counts the solutions of g up to 'limit'; g is left as it was
static UInt16 count(UInt8 *g, UInt16 limit, UInt16 *budget) {
  UInt8 cand[10];
  Int16 i = pick(g, cand);
  UInt16 found = 0;
  UInt8 k;
  if (i == -1) return 1;
  if (i == -2) return 0;
  if (*budget == 0) return limit;   // out of effort: treat it as not unique
  (*budget)--;
  for (k = 0; cand[k] && found < limit; k++) {
    g[i] = cand[k];
    found += count(g, limit - found, budget);
  }
  g[i] = 0;
  return found;
}

static void makePuzzle(UInt8 level) {
  UInt8 full[81], work[81], order[81];
  Int16 i, left = 81, target = clues[level];
  UInt16 budget = 20000;
  MemSet(full, 81, 0);
  while (!fill(full, &budget)) { MemSet(full, 81, 0); budget = 20000; }
  for (i = 0; i < 81; i++) order[i] = i;
  for (i = 80; i > 0; i--) { UInt8 j = SysRandom(0) % (i + 1), t = order[i]; order[i] = order[j]; order[j] = t; }
  MemMove(work, full, 81);
  for (i = 0; i < 81 && left > target; i++) {
    UInt8 keep = work[order[i]], copy[81];
    UInt16 b2 = 4000;
    work[order[i]] = 0;
    MemMove(copy, work, 81);
    if (count(copy, 2, &b2) != 1) work[order[i]] = keep; else left--;
  }
  MemSet(&s, sizeof(s), 0);
  MemMove(s.given, work, 81);
  MemMove(s.cur, work, 81);
  s.level = level;
  s.sel = -1;
  s.magic = 0x5d01;
}

// ------------------------------------------------------------------ the game
static Boolean wrongAt(Int16 i) { return s.cur[i] && !okAt(s.cur, i, s.cur[i]); }

static Boolean complete(void) {
  Int16 i;
  for (i = 0; i < 81; i++) if (!s.cur[i] || wrongAt(i)) return false;
  return true;
}

static void draw(void) {
  Int16 r, c, i;
  Coord x, y, py;
  char t[4];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Sudoku", levelName[s.level]);
  gx = (W - CELL * 9) / 2;
  gy = KTITLE + 8;
  for (r = 0; r < 9; r++) for (c = 0; c < 9; c++) {
    i = r * 9 + c;
    x = gx + c * CELL; y = gy + r * CELL;
    if (i == s.sel) {   // the chosen square: a frame inside
      kFrame(x + 3, y + 3, CELL - 6, CELL - 6, 3);
    }
    if (s.cur[i]) {
      Boolean bad = wrongAt(i);
      FontID f = s.given[i] ? largeBoldFont : largeFont;
      t[0] = '0' + s.cur[i]; t[1] = 0;
      if (bad) { kFill(x + 4, y + 4, CELL - 8, CELL - 8, true); kText(t, x + (CELL - kTextW(t, f)) / 2, y + (CELL - fontH(f)) / 2, f, true); }
      else kText(t, x + (CELL - kTextW(t, f)) / 2, y + (CELL - fontH(f)) / 2, f, false);
    }
  }
  // thin lines between squares, thick between blocks
  for (i = 0; i <= 9; i++) {
    Coord th = i % 3 == 0 ? 4 : 1;
    kFill(gx - th / 2, gy + i * CELL - th / 2, CELL * 9 + th, th, true);
    kFill(gx + i * CELL - th / 2, gy - th / 2, th, CELL * 9 + th, true);
  }
  // the number pad: 1..5 on the first row, 6..9 and erase on the second
  py = gy + CELL * 9 + 10;
  {
    Coord w = (W - 24 - 4 * 6) / 5;
    static const char *lab[10] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "Erase" };
    for (i = 0; i < 10; i++) {
      KButton *b = kAdd(3000 + i, lab[i], 12 + (i % 5) * (w + 6), py + (i / 5) * (PADH + 4), w, PADH);
      if (i < 9 && s.sel >= 0 && s.given[s.sel]) b->off = true;
      if (i == 9 && s.sel >= 0 && s.given[s.sel]) b->off = true;
      kDrawButton(b, largeBoldFont);
    }
  }
  if (s.solved) kText("Solved!", W - KMARGIN - kTextW("Solved!", boldFont) - 70, KRULE + 5, boldFont, false);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (b) {
    if (b->id >= 3000 && b->id <= 3009 && s.sel >= 0 && !s.given[s.sel] && !s.solved) {
      s.cur[s.sel] = b->id == 3009 ? 0 : b->id - 3000 + 1;
      if (complete()) s.solved = 1;
      draw();
    }
    return;
  }
  if (x >= gx && x < gx + CELL * 9 && y >= gy && y < gy + CELL * 9) {
    s.sel = ((y - gy) / CELL) * 9 + (x - gx) / CELL;
    draw();
  }
}

static void loadPrefs(void) {
  UInt16 size = sizeof(s);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s) || s.magic != 0x5d01) makePuzzle(0);
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  loadPrefs();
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
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case aboutCmd: kAlert(AboutAlert); break;
        case easyCmd: makePuzzle(0); break;
        case mediumCmd: makePuzzle(1); break;
        case hardCmd: makePuzzle(2); break;
        case clearCmd: MemMove(s.cur, s.given, 81); s.solved = 0; break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(s), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
