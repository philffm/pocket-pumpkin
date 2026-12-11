// Lights Out for PumpkinOS on Kindle. Tapping a square flips it and its four neighbours; turn all lights off.
#include "resource.h"
#include "common.h"

#define N 5
#define CREATOR 'LtOt'

typedef struct { UInt8 b[N][N]; UInt16 level, moves, best; UInt8 solved; } State;
static State s;
static Coord bx, by, cell;

static void flip(Int16 r, Int16 c) {
  Int16 i, dr[5] = {0, 1, -1, 0, 0}, dc[5] = {0, 0, 0, 1, -1};
  for (i = 0; i < 5; i++) {
    Int16 rr = r + dr[i], cc = c + dc[i];
    if (rr >= 0 && rr < N && cc >= 0 && cc < N) s.b[rr][cc] ^= 1;
  }
}

static Boolean allOff(void) {
  Int16 r, c;
  for (r = 0; r < N; r++) for (c = 0; c < N; c++) if (s.b[r][c]) return false;
  return true;
}

// a level is made by pressing random squares from an all-dark board, so it is always solvable
static void newLevel(void) {
  Int16 i, presses = 3 + s.level * 2;
  if (presses > 15) presses = 15;
  MemSet(s.b, sizeof(s.b), 0);
  do {
    for (i = 0; i < presses; i++) flip(SysRandom(0) % N, SysRandom(0) % N);
  } while (allOff());
  s.moves = 0;
  s.solved = 0;
}

static void draw(void) {
  char info[40];
  Coord top, w, h, r, c, x, y;
  G_FitForm();
  G_Clear();
  StrPrintF(info, "Level %u  Moves %u", s.level + 1, s.moves);
  top = G_Header("Lights Out", info);
  w = gW - 8;
  h = gH - top - 18;
  cell = (w < h ? w : h) / N;
  bx = (gW - cell * N) / 2;
  by = top + 2;
  for (r = 0; r < N; r++) for (c = 0; c < N; c++) {
    x = bx + c * cell + 2;
    y = by + r * cell + 2;
    if (s.b[r][c]) G_Fill(x, y, cell - 4, cell - 4, 4);
    else G_Frame(x, y, cell - 4, cell - 4);
  }
  if (s.solved) G_Footer("Lights out! Tap for next level.");
  else G_Footer("Turn every light off");
}

static void tap(Coord x, Coord y) {
  Int16 r, c;
  if (s.solved) { s.level++; newLevel(); draw(); return; }
  if (x < bx || y < by) return;
  c = (x - bx) / cell;
  r = (y - by) / cell;
  if (r >= N || c >= N) return;
  flip(r, c);
  s.moves++;
  if (allOff()) s.solved = 1;
  draw();
}

static void newGame(void) { newLevel(); }

static void loadPrefs(void) {
  UInt16 size = sizeof(s);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s)) {
    MemSet(&s, sizeof(s), 0);
    newLevel();
  }
}

static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent:
      if (e->screenY > 16 && e->screenY < gH - 14) { tap(e->screenX, e->screenY); return true; }
      break;
    case ctlSelectEvent:
      if (e->data.ctlSelect.controlID == NewButton) { newGame(); draw(); return true; }
      break;
    case menuEvent:
      if (e->data.menu.itemID == newCmd) { newGame(); draw(); }
      else if (e->data.menu.itemID == aboutCmd) FrmAlert(AboutAlert);
      return true;
    default: break;
  }
  return false;
}
#include "../appmain.h"
