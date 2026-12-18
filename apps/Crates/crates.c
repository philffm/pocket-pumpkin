// Crates for PumpkinOS on Kindle: push every crate onto a mark. Levels are made, not stored: a finished board is
// played backwards (crates pulled away from their marks), so every level can be solved, and a level number
// always makes the same board. Drawn with the design language in apps/kui.h.
#include <PalmOS.h>
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kcrt'
#define MAXN 8
#define WALL 1
#define GOAL 2
#define CRATE 4
#define MAXHIST 600

typedef struct { UInt16 magic, level; } Saved;
static UInt8 g[MAXN * MAXN];
static Int16 rows, cols, px, py, ncrates;
static UInt16 level, moves, nhist;
static UInt8 hist[MAXHIST];   // bits 0-1: direction, bit 2: a crate was pushed
static Boolean solved;
static Coord gx, gy, cs;

static const Int16 DX[4] = { 0, 1, 0, -1 }, DY[4] = { -1, 0, 1, 0 };
#define AT(x, y) g[(y) * MAXN + (x)]
static Boolean inside(Int16 x, Int16 y) { return x >= 0 && y >= 0 && x < cols && y < rows; }
static Boolean freeAt(Int16 x, Int16 y) { return inside(x, y) && !(AT(x, y) & (WALL | CRATE)); }

// is the player able to walk (not push) from (px,py) to (tx,ty)?
static Boolean reach(Int16 tx, Int16 ty) {
  UInt8 seen[MAXN * MAXN];
  Int16 qx[MAXN * MAXN], qy[MAXN * MAXN], h = 0, t = 0, d;
  MemSet(seen, sizeof(seen), 0);
  qx[t] = px; qy[t++] = py; seen[py * MAXN + px] = 1;
  while (h < t) {
    Int16 x = qx[h], y = qy[h++];
    if (x == tx && y == ty) return true;
    for (d = 0; d < 4; d++) {
      Int16 nx = x + DX[d], ny = y + DY[d];
      if (freeAt(nx, ny) && !seen[ny * MAXN + nx]) { seen[ny * MAXN + nx] = 1; qx[t] = nx; qy[t++] = ny; }
    }
  }
  return false;
}

static Boolean allOn(void) {
  Int16 x, y;
  for (y = 0; y < rows; y++) for (x = 0; x < cols; x++) if ((AT(x, y) & CRATE) && !(AT(x, y) & GOAL)) return false;
  return true;
}

static void makeLevel(UInt16 n) {
  UInt16 attempt;
  for (attempt = 0; attempt < 20; attempt++) {
    Int16 x, y, i, pulls, tries, want;
    rows = cols = 6 + (n / 4 > 2 ? 2 : n / 4);
    ncrates = 1 + (n / 3 > 3 ? 3 : n / 3);
    SysRandom(n * 7919 + 13 + attempt * 101);
    MemSet(g, sizeof(g), 0);
    for (y = 0; y < rows; y++) for (x = 0; x < cols; x++) if (x == 0 || y == 0 || x == cols - 1 || y == rows - 1) AT(x, y) = WALL;
    for (i = 0, want = 2 + (n / 2 > 8 ? 8 : n / 2); i < want; i++) AT(1 + SysRandom(0) % (cols - 2), 1 + SysRandom(0) % (rows - 2)) = WALL;
    for (i = 0; i < ncrates; ) {
      x = 1 + SysRandom(0) % (cols - 2); y = 1 + SysRandom(0) % (rows - 2);
      if (AT(x, y) == 0) { AT(x, y) = CRATE | GOAL; i++; }
    }
    do { px = 1 + SysRandom(0) % (cols - 2); py = 1 + SysRandom(0) % (rows - 2); } while (!freeAt(px, py));
    // play it backwards: pull a crate one step away from where it stands, as far as the player can get behind it
    pulls = 10 + 8 * ncrates;
    for (tries = 0; tries < 3000 && pulls > 0; tries++) {
      Int16 cx = SysRandom(0) % cols, cy = SysRandom(0) % rows, d = SysRandom(0) % 4;
      Int16 ax = cx + DX[d], ay = cy + DY[d], bx = ax + DX[d], by = ay + DY[d];
      if (!(inside(cx, cy) && (AT(cx, cy) & CRATE)) || !freeAt(ax, ay) || !freeAt(bx, by) || !reach(ax, ay)) continue;
      AT(cx, cy) &= ~CRATE; AT(ax, ay) |= CRATE;   // the crate follows the player, who steps back one more
      px = bx; py = by;
      pulls--;
    }
    if (pulls < 8 * ncrates && !allOn()) break;   // enough moved, and not all crates still on their marks
  }
  moves = 0; nhist = 0; solved = false;
}

static void move(Int16 d) {
  Int16 nx = px + DX[d], ny = py + DY[d];
  UInt8 flag = d;
  if (solved || !inside(nx, ny) || (AT(nx, ny) & WALL)) return;
  if (AT(nx, ny) & CRATE) {
    Int16 bx = nx + DX[d], by = ny + DY[d];
    if (!freeAt(bx, by)) return;
    AT(nx, ny) &= ~CRATE; AT(bx, by) |= CRATE;
    flag |= 4;
  }
  px = nx; py = ny; moves++;
  if (nhist < MAXHIST) hist[nhist++] = flag;
  if (allOn()) solved = true;
}

static void undo(void) {
  UInt8 h;
  Int16 d, ox, oy;
  if (!nhist) return;
  h = hist[--nhist]; d = h & 3;
  ox = px - DX[d]; oy = py - DY[d];
  if (h & 4) { AT(px + DX[d], py + DY[d]) &= ~CRATE; AT(px, py) |= CRATE; }
  px = ox; py = oy;
  if (moves) moves--;
  solved = false;
}

static void draw(void) {
  Int16 x, y;
  char t[24];
  Coord by;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  StrPrintF(t, "Level %u", level + 1);
  kTitle("Crates", t);
  cs = (H - KTITLE - 10 - 64) / rows;
  if ((W - 24) / cols < cs) cs = (W - 24) / cols;
  if (cs > 56) cs = 56;
  gx = (W - cs * cols) / 2; gy = KTITLE + 10;
  for (y = 0; y < rows; y++) for (x = 0; x < cols; x++) {
    Coord cx = gx + x * cs, cy = gy + y * cs;
    UInt8 c = AT(x, y);
    if (c & WALL) kFill(cx, cy, cs, cs, true);
    else {
      if (c & GOAL) kFill(cx + cs / 2 - 5, cy + cs / 2 - 5, 10, 10, true);
      if (c & CRATE) {
        if (c & GOAL) kFill(cx + 3, cy + 3, cs - 6, cs - 6, true);
        else { kFrame(cx + 3, cy + 3, cs - 6, cs - 6, 4); kFill(cx + cs / 2 - 3, cy + cs / 2 - 3, 6, 6, true); }
      }
    }
  }
  {   // the player: a round blob, with a white dot when standing on a mark
    RectangleType r;
    RctSetRectangle(&r, gx + px * cs + 7, gy + py * cs + 7, cs - 14, cs - 14);
    WinDrawRectangle(&r, (cs - 14) / 2);
    if (AT(px, py) & GOAL) kFill(gx + px * cs + cs / 2 - 3, gy + py * cs + cs / 2 - 3, 6, 6, false);
  }
  by = gy + cs * rows + 12;
  {
    Coord w = (W - 24 - 2 * KGAP) / 3;
    KButton *b;
    b = kAdd(2001, "Undo", 12, by, w, 48); if (!nhist) b->off = true; kDrawButton(b, boldFont);
    b = kAdd(2002, "Restart", 12 + w + KGAP, by, w, 48); kDrawButton(b, boldFont);
    b = kAdd(2003, solved ? "Next" : "Skip", 12 + 2 * (w + KGAP), by, w, 48); b->on = solved; kDrawButton(b, boldFont);
  }
  if (solved) { StrPrintF(t, "Solved in %u", moves); kText(t, 12, by + 56, boldFont, false); }
  else { StrPrintF(t, "%u moves", moves); kText(t, 12, by + 56, stdFont, false); }
}

static void restart(void) { makeLevel(level); }

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (b) {
    if (b->id == 2001) undo();
    else if (b->id == 2002) restart();
    else if (b->id == 2003) { level++; makeLevel(level); }
    draw();
    return;
  }
  if (x >= gx && y >= gy && x < gx + cs * cols && y < gy + cs * rows) {
    Int16 tx = (x - gx) / cs, ty = (y - gy) / cs, dx = tx - px, dy = ty - py, d, n, i;
    if (!dx && !dy) return;
    if ((dx < 0 ? -dx : dx) >= (dy < 0 ? -dy : dy)) { d = dx > 0 ? 1 : 3; n = dx < 0 ? -dx : dx; }
    else { d = dy > 0 ? 2 : 0; n = dy < 0 ? -dy : dy; }
    for (i = 0; i < n; i++) {
      Int16 ox = px, oy = py;
      move(d);
      if (px == ox && py == oy) break;
    }
    draw();
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(Saved);
  Saved sv;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  level = 0;
  if (PrefGetAppPreferences(CREATOR, 0, &sv, &size, true) != noPreferenceFound && size == sizeof(sv) && sv.magic == 0xc4a7) level = sv.level;
  makeLevel(level);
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
        case restartCmd: restart(); break;
        case prevCmd: if (level) level--; makeLevel(level); break;
        case nextCmd: level++; makeLevel(level); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  sv.magic = 0xc4a7; sv.level = level;
  PrefSetAppPreferences(CREATOR, 0, 1, &sv, sizeof(sv), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
