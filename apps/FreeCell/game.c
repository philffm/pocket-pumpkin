// FreeCell for PumpkinOS on Kindle (design "More games"). Eight columns, four cells, four foundations.
// Tap a card (it and the cards on it are picked up if they run down in alternating colors), then where it goes:
// a column, a cell, a foundation. Tap a picked card again to send it to its foundation. Safe cards go up by
// themselves. The deals are the classic numbered ones (game #1 .. #32000), so a game can be played again.
// The game in progress is kept in the app's preferences.
#include <PalmOS.h>
#include "resource.h"
#include "../kui.h"

#define CREATOR 'KfcL'
#define MAXC 24
#define NUNDO 64

typedef struct {
  UInt8 col[8][MAXC];   // cards 1..52: rank (c-1)/4 (0 = ace), suit (c-1)%4: clubs, diamonds, hearts, spades
  UInt8 n[8];
  UInt8 cell[4];
  UInt8 found[4];       // cards on each suit's foundation (0..13)
  UInt16 game, moves;
  UInt8 won;
} Board;

static Board b, undo[NUNDO];
static UInt16 nundo;
static Int16 selCol = -1, selIdx, selCell = -1;   // what is picked up: a run in a column, or a cell
static Coord cw, ch, gap, x0, topY, colY, offMax;

#define RANK(c) (((c) - 1) / 4)
#define SUIT(c) (((c) - 1) % 4)
#define RED(c)  (SUIT(c) == 1 || SUIT(c) == 2)

// ------------------------------------------------------------------ deals
static void deal(UInt16 game) {   // the classic Microsoft FreeCell deals
  UInt8 deck[52];
  UInt32 seed = game;
  Int16 i, left;
  MemSet(&b, sizeof(b), 0);
  for (i = 0; i < 52; i++) deck[i] = i;   // i = rank * 4 + suit
  for (i = 0, left = 52; left > 0; i++, left--) {
    UInt16 j;
    UInt8 t;
    seed = (seed * 214013 + 2531011) & 0x7fffffff;
    j = (UInt16)((seed >> 16) % left);
    t = deck[j]; deck[j] = deck[left - 1]; deck[left - 1] = t;
    b.col[i % 8][b.n[i % 8]++] = deck[left - 1] + 1;
  }
  b.game = game;
  nundo = 0;
  selCol = selCell = -1;
}

// ------------------------------------------------------------------ rules
static Boolean stacks(UInt8 a, UInt8 on) { return RANK(on) == RANK(a) + 1 && RED(a) != RED(on); }
static Boolean runFrom(Int16 c, Int16 i) {   // cards i.. of column c run down in alternating colors
  Int16 k;
  for (k = i; k + 1 < b.n[c]; k++) if (!stacks(b.col[c][k + 1], b.col[c][k])) return false;
  return true;
}
static Int16 freeCells(void) { Int16 i, n = 0; for (i = 0; i < 4; i++) if (!b.cell[i]) n++; return n; }
static Int16 emptyCols(void) { Int16 i, n = 0; for (i = 0; i < 8; i++) if (!b.n[i]) n++; return n; }
static Int16 maxRun(Boolean toEmpty) {   // how many cards can move at once (through free cells and empty columns)
  Int16 e = emptyCols() - (toEmpty ? 1 : 0), m = freeCells() + 1;
  while (e-- > 0) m *= 2;
  return m;
}
static Boolean toFoundation(UInt8 c) { return c && b.found[SUIT(c)] == RANK(c); }

static void save(void) {
  if (nundo == NUNDO) { MemMove(&undo[0], &undo[1], sizeof(Board) * (NUNDO - 1)); nundo--; }
  undo[nundo++] = b;
}

// cards nobody needs any more go up by themselves: an ace or two always, any other once both foundations of
// the other color are at least as high
static void autoPlay(void) {
  Boolean moved;
  do {
    Int16 i;
    moved = false;
    for (i = 0; i < 12 && !moved; i++) {
      UInt8 c = i < 8 ? (b.n[i] ? b.col[i][b.n[i] - 1] : 0) : b.cell[i - 8];
      Int16 r, o1, o2;
      if (!toFoundation(c)) continue;
      r = RANK(c);
      o1 = RED(c) ? 0 : 1; o2 = RED(c) ? 3 : 2;   // the other color's suits
      if (r > 1 && (b.found[o1] < r || b.found[o2] < r)) continue;
      b.found[SUIT(c)]++;
      if (i < 8) b.n[i]--; else b.cell[i - 8] = 0;
      moved = true;
    }
  } while (moved);
  if (b.found[0] == 13 && b.found[1] == 13 && b.found[2] == 13 && b.found[3] == 13) b.won = 1;
}

// move what is picked up to a column (0..7), a cell (8..11) or the foundations (12); true when it went
static Boolean moveTo(Int16 dest) {
  UInt8 c;
  Int16 k, count;
  if (selCell >= 0) {
    c = b.cell[selCell];
    if (dest >= 8 && dest < 12) { if (b.cell[dest - 8]) return false; save(); b.cell[dest - 8] = c; b.cell[selCell] = 0; }
    else if (dest == 12) { if (!toFoundation(c)) return false; save(); b.found[SUIT(c)]++; b.cell[selCell] = 0; }
    else {
      if (b.n[dest] && !stacks(c, b.col[dest][b.n[dest] - 1])) return false;
      save(); b.col[dest][b.n[dest]++] = c; b.cell[selCell] = 0;
    }
  } else {
    count = b.n[selCol] - selIdx;
    c = b.col[selCol][selIdx];
    if (dest >= 8) {   // cells and foundations take one card
      if (count != 1) return false;
      if (dest < 12) { if (b.cell[dest - 8]) return false; save(); b.cell[dest - 8] = c; }
      else { if (!toFoundation(c)) return false; save(); b.found[SUIT(c)]++; }
      b.n[selCol]--;
    } else {
      if (dest == selCol) return false;
      if (b.n[dest] && !stacks(c, b.col[dest][b.n[dest] - 1])) return false;
      if (count > maxRun(b.n[dest] == 0)) return false;
      if (b.n[dest] + count > MAXC) return false;
      save();
      for (k = 0; k < count; k++) b.col[dest][b.n[dest]++] = b.col[selCol][selIdx + k];
      b.n[selCol] = selIdx;
    }
  }
  b.moves++;
  autoPlay();
  return true;
}

// ------------------------------------------------------------------ drawing
// suits, 9 x 9, drawn 2x: black suits filled, red suits as outlines (e-ink has no red)
static const char *suitPix[4][9] = {
  { "...###...", "...###...", ".#.###.#.", "#########", "#########", ".#..#..#.", "....#....", "...###...", "........." },   // clubs
  { "....#....", "...###...", "..#####..", ".#######.", "#########", ".#######.", "..#####..", "...###...", "....#...." },   // diamonds
  { ".##...##.", "####.####", "#########", "#########", ".#######.", "..#####..", "...###...", "....#....", "........." },   // hearts
  { "....#....", "...###...", "..#####..", ".#######.", "#########", "#########", ".##.#.##.", "....#....", "...###..." },   // spades
};
static void suit(Int16 s, Coord x, Coord y, Coord px, Boolean white) {
  Int16 r, c;
  Boolean outline = s == 1 || s == 2;
  for (r = 0; r < 9; r++) for (c = 0; c < 9; c++) {
    Boolean on = suitPix[s][r][c] == '#';
    if (on && outline) {   // an outline: only pixels next to the outside
      Boolean in = r > 0 && r < 8 && c > 0 && c < 8 && suitPix[s][r - 1][c] == '#' && suitPix[s][r + 1][c] == '#' && suitPix[s][r][c - 1] == '#' && suitPix[s][r][c + 1] == '#';
      if (in) on = false;
    }
    if (on) kFill(x + c * px, y + r * px, px, px, !white);
  }
}
static const char *rankText[13] = { "A", "2", "3", "4", "5", "6", "7", "8", "9", "10", "J", "Q", "K" };

static void card(UInt8 c, Coord x, Coord y, Coord h, Boolean sel, Boolean full) {
  RectangleType r;
  RctSetRectangle(&r, x, y, cw, h);
  WinEraseRectangle(&r, 5);
  if (sel) WinDrawRectangle(&r, 5);
  else { WinDrawRectangleFrame(roundFrame, &r); }
  kText(rankText[RANK(c)], x + 3, y + 2, boldFont, sel);
  suit(SUIT(c), x + cw - 19, y + 5, 2, sel);
  if (full && h >= 50) suit(SUIT(c), x + (cw - 27) / 2, y + h - 34, 3, sel);
}

static void slot(Coord x, Coord y, Int16 s) {   // an empty cell (dashed) or foundation (with its suit faint)
  Coord i;
  if (s < 0) {
    for (i = 0; i < cw; i += 6) { kFill(x + i, y, 3, 2, true); kFill(x + i, y + ch - 2, 3, 2, true); }
    for (i = 0; i < ch; i += 6) { kFill(x, y + i, 2, 3, true); kFill(x + cw - 2, y + i, 2, 3, true); }
  } else {
    RectangleType r;
    RctSetRectangle(&r, x, y, cw, ch);
    WinDrawRectangleFrame(roundFrame, &r);
    suit(s, x + (cw - 27) / 2, y + (ch - 27) / 2, 3, false);
  }
}

static Coord colOff(Int16 c) {   // overlap of a column's cards: as much as fits
  Coord room = H - 44 - colY - ch, o = offMax;
  if (b.n[c] > 1 && (b.n[c] - 1) * o > room) o = room / (b.n[c] - 1);
  return o < 8 ? 8 : o;
}

static void draw(void) {
  char t[32];
  Int16 i, k;
  KButton *bt;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  StrPrintF(t, "Game #%u", b.game);
  kTitle("FreeCell", t);
  gap = 4;
  cw = (W - 9 * gap) / 8;
  ch = cw * 4 / 3;
  x0 = gap;
  offMax = 28;
  topY = KTITLE + 8;
  colY = topY + ch + 12;
  for (i = 0; i < 4; i++) {   // cells, then foundations (a gap between)
    Coord x = x0 + i * (cw + gap);
    if (b.cell[i]) card(b.cell[i], x, topY, ch, selCell == i, true); else slot(x, topY, -1);
  }
  for (i = 0; i < 4; i++) {
    Coord x = x0 + (i + 4) * (cw + gap);
    if (b.found[i]) card((b.found[i] - 1) * 4 + i + 1, x, topY, ch, false, true); else slot(x, topY, i);
  }
  for (i = 0; i < 8; i++) {
    Coord x = x0 + i * (cw + gap), o = colOff(i);
    if (!b.n[i]) { slot(x, colY, -1); continue; }
    for (k = 0; k < b.n[i]; k++) {
      Boolean last = k == b.n[i] - 1;
      card(b.col[i][k], x, colY + k * o, last ? ch : o + 6, selCol == i && k >= selIdx, last);
    }
  }
  bt = kAdd(1, "Undo", 6, H - 40, 90, 34); kDrawButton(bt, boldFont);
  bt = kAdd(2, "New", 104, H - 40, 80, 34); kDrawButton(bt, boldFont);
  StrPrintF(t, b.won ? "Solved! %u moves" : "Moves %u", b.moves);
  kText(t, W - 8 - kTextW(t, stdFont), H - 32, stdFont, false);
}

// ------------------------------------------------------------------ taps
static void newGame(void) {
  deal((UInt16)(SysRandom(TimGetSeconds()) % 32000) + 1);
  draw();
}

static void tap(Coord x, Coord y) {
  KButton *bt = kHit(x, y);
  Int16 col, dest = -1, i;
  if (bt) {
    if (bt->id == 1 && nundo) { b = undo[--nundo]; selCol = selCell = -1; draw(); }
    if (bt->id == 2) newGame();
    return;
  }
  col = (x - x0) / (cw + gap);
  if (col < 0) col = 0;
  if (col > 7) col = 7;
  if (y >= topY && y < topY + ch) dest = col < 4 ? 8 + col : 12;
  else if (y >= colY) dest = col;
  else return;

  if (selCol < 0 && selCell < 0) {   // pick up
    if (dest >= 8 && dest < 12 && b.cell[dest - 8]) selCell = dest - 8;
    else if (dest < 8 && b.n[dest]) {
      Coord o = colOff(dest);
      i = (y - colY) / o;
      if (i >= b.n[dest]) i = b.n[dest] - 1;
      while (i < b.n[dest] - 1 && !runFrom(dest, i)) i++;   // the run below the tap
      selCol = dest; selIdx = i;
    }
    draw();
    return;
  }
  // tapped what is picked up again: up to the foundation if it can go, else put it down
  if ((selCell >= 0 && dest == 8 + selCell) || (selCol >= 0 && dest == selCol)) {
    if (moveTo(12)) { selCol = selCell = -1; }
    else { selCol = selCell = -1; }
    draw();
    return;
  }
  if (!moveTo(dest)) {   // not allowed there: pick up what was tapped instead, if anything
    selCol = selCell = -1;
    if (dest >= 8 && dest < 12 && b.cell[dest - 8]) selCell = dest - 8;
  } else selCol = selCell = -1;
  draw();
  if (b.won) {
    char g[8], m[8];
    StrPrintF(g, "#%u", b.game); StrPrintF(m, "%u", b.moves);
    if (kCustomAlert(WonAlert, g, m, "") == 0) newGame();
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(Board);
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (PrefGetAppPreferences(CREATOR, 0, &b, &size, false) == noPreferenceFound || size != sizeof(Board) || b.game == 0 || b.won)
    deal((UInt16)(SysRandom(TimGetSeconds()) % 32000) + 1);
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
        case newCmd: newGame(); break;
        case restartCmd: deal(b.game); draw(); break;
        case undoCmd: if (nundo) { b = undo[--nundo]; selCol = selCell = -1; } draw(); break;
        case aboutCmd: kAlert(AboutAlert); draw(); break;
      }
      continue;
    }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &b, sizeof(Board), false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
