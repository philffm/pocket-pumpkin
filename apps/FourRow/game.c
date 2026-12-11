// Four in a Row for PumpkinOS on Kindle: you (filled discs) against the Kindle (rings). Tap a column to drop.
#include "resource.h"
#include "common.h"

#define COLS 7
#define ROWS 6
#define CREATOR 'F4Rw'

typedef struct { Int8 b[ROWS][COLS]; UInt8 turn, over, winner, twoP; UInt16 wins, losses, draws; Int8 lastC, lastR; } State;
static State s;
static Coord bx, by, cell;

static void newGame(void) {
  UInt16 w = s.wins, l = s.losses, d = s.draws;
  UInt8 two = s.twoP;
  MemSet(&s, sizeof(s), 0);
  s.wins = w; s.losses = l; s.draws = d; s.twoP = two;
  s.lastC = -1;
}

static Int16 dropRow(Int16 c) {
  Int16 r;
  for (r = ROWS - 1; r >= 0; r--) if (!s.b[r][c]) return r;
  return -1;
}

static Boolean winAt(Int8 p) {
  Int16 r, c, k, dr[4] = {0, 1, 1, 1}, dc[4] = {1, 0, 1, -1}, d, n;
  for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) if (s.b[r][c] == p)
    for (d = 0; d < 4; d++) {
      for (n = 1, k = 1; k < 4; k++) {
        Int16 rr = r + dr[d] * k, cc = c + dc[d] * k;
        if (rr < 0 || rr >= ROWS || cc < 0 || cc >= COLS || s.b[rr][cc] != p) break;
        n++;
      }
      if (n == 4) return true;
    }
  return false;
}

static Boolean full(void) {
  Int16 c;
  for (c = 0; c < COLS; c++) if (!s.b[0][c]) return false;
  return true;
}

// heuristic: count open windows of four
static Int16 score(void) {
  Int16 r, c, d, k, sc = 0, dr[4] = {0, 1, 1, 1}, dc[4] = {1, 0, 1, -1};
  for (r = 0; r < ROWS; r++) if (s.b[r][3] == 2) sc += 3; else if (s.b[r][3] == 1) sc -= 3;
  for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) for (d = 0; d < 4; d++) {
    Int16 me = 0, you = 0, er = r + dr[d] * 3, ec = c + dc[d] * 3;
    if (er < 0 || er >= ROWS || ec < 0 || ec >= COLS) continue;
    for (k = 0; k < 4; k++) {
      Int8 v = s.b[r + dr[d] * k][c + dc[d] * k];
      if (v == 2) me++; else if (v == 1) you++;
    }
    if (me && you) continue;
    if (me == 3) sc += 20; else if (me == 2) sc += 4;
    if (you == 3) sc -= 24; else if (you == 2) sc -= 4;
  }
  return sc;
}

static Int16 negamax(Int16 depth, Int16 alpha, Int16 beta, Int8 p) {
  static const Int16 order[COLS] = {3, 2, 4, 1, 5, 0, 6};
  Int16 i, c, r, v, best = -30000;
  if (winAt(3 - p)) return -10000 - depth;
  if (full()) return 0;
  if (depth == 0) return p == 2 ? score() : -score();
  for (i = 0; i < COLS; i++) {
    c = order[i];
    if ((r = dropRow(c)) < 0) continue;
    s.b[r][c] = p;
    v = -negamax(depth - 1, -beta, -alpha, 3 - p);
    s.b[r][c] = 0;
    if (v > best) best = v;
    if (v > alpha) alpha = v;
    if (alpha >= beta) break;
  }
  return best;
}

static Int16 cpuMove(void) {
  static const Int16 order[COLS] = {3, 2, 4, 1, 5, 0, 6};
  Int16 i, c, r, v, best = -32000, bestC = 3;
  for (i = 0; i < COLS; i++) {
    c = order[i];
    if ((r = dropRow(c)) < 0) continue;
    s.b[r][c] = 2;
    v = -negamax(5, -32000, 32000, 1);
    s.b[r][c] = 0;
    if (v > best) { best = v; bestC = c; }
  }
  return bestC;
}

static void draw(void) {
  char info[40];
  const char *msg;
  Coord top, w, h, r, c, x, y;
  G_FitForm();
  G_Clear();
  if (s.twoP) StrPrintF(info, "2 players");
  else StrPrintF(info, "W %u  L %u  D %u", s.wins, s.losses, s.draws);
  top = G_Header("Four in a Row", info);
  w = gW - 4;
  h = gH - top - 16;
  cell = w / COLS;
  if (h / ROWS < cell) cell = h / ROWS;
  bx = (gW - cell * COLS) / 2;
  by = top + 1;
  G_Frame(bx - 2, by - 2, cell * COLS + 4, cell * ROWS + 4);
  for (r = 0; r < ROWS; r++) for (c = 0; c < COLS; c++) {
    x = bx + c * cell + 2;
    y = by + r * cell + 2;
    if (s.b[r][c] == 1) G_Fill(x, y, cell - 4, cell - 4, (cell - 4) / 2);
    else if (s.b[r][c] == 2) {
      G_Fill(x, y, cell - 4, cell - 4, (cell - 4) / 2);
      G_Erase(x + 3, y + 3, cell - 10, cell - 10, (cell - 10) / 2);
    } else {
      WinDrawPixel(x + (cell - 4) / 2, y + (cell - 4) / 2);
    }
  }
  if (s.lastC >= 0) {   // mark the Kindle's last move
    x = bx + s.lastC * cell + cell / 2;
    y = by + s.lastR * cell + cell / 2;
    G_Fill(x - 1, y - 1, 3, 3, 0);
  }
  if (s.twoP) {
    if (s.over) msg = s.winner == 1 ? "Discs win! Tap to play again." : s.winner == 2 ? "Rings win! Tap to play again." : "Draw. Tap to play again.";
    else msg = s.turn ? "Rings: tap a column" : "Discs: tap a column";
  } else if (s.over) msg = s.winner == 1 ? "You win! Tap to play again." : s.winner == 2 ? "The Kindle wins. Tap to retry." : "Draw. Tap to play again.";
  else msg = "Your turn: tap a column";
  G_Footer(msg);
}

static void finish(UInt8 winner) {
  s.over = 1;
  s.winner = winner;
  if (s.twoP) return;
  if (winner == 1) s.wins++; else if (winner == 2) s.losses++; else s.draws++;
}

static void play(Int16 c) {
  Int16 r;
  if (s.over) { newGame(); draw(); return; }
  if (c < 0 || c >= COLS || (r = dropRow(c)) < 0) return;
  if (s.twoP) {   // pass-and-play: players alternate on the same Kindle
    Int8 p = s.turn ? 2 : 1;
    s.b[r][c] = p;
    s.lastC = c; s.lastR = r;
    if (winAt(p)) finish(p); else if (full()) finish(0);
    s.turn ^= 1;
    draw();
    return;
  }
  s.b[r][c] = 1;
  if (winAt(1)) { finish(1); draw(); return; }
  if (full()) { finish(0); draw(); return; }
  G_Footer("Thinking...");
  c = cpuMove();
  r = dropRow(c);
  s.b[r][c] = 2;
  s.lastC = c; s.lastR = r;
  if (winAt(2)) finish(2);
  else if (full()) finish(0);
  draw();
}

static void loadPrefs(void) {
  UInt16 size = sizeof(s);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s)) {
    MemSet(&s, sizeof(s), 0);
    newGame();
  }
}

static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent:
      if (e->screenY > 16 && e->screenY < gH - 14) { play((e->screenX - bx) / cell); return true; }
      break;
    case ctlSelectEvent:
      if (e->data.ctlSelect.controlID == NewButton) { newGame(); draw(); return true; }
      break;
    case menuEvent:
      if (e->data.menu.itemID == newCmd) { newGame(); draw(); }
      else if (e->data.menu.itemID == twoCmd) { s.twoP ^= 1; newGame(); draw(); }
      else if (e->data.menu.itemID == aboutCmd) FrmAlert(AboutAlert);
      return true;
    default: break;
  }
  return false;
}
#include "../appmain.h"
