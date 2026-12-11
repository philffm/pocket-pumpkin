// 2048 for PumpkinOS on Kindle. Swipe on the board, or tap near a side of it, to slide the tiles.
#include "resource.h"
#include "common.h"

#define N 4
#define CREATOR 'T48k'

typedef struct { UInt16 b[N][N]; UInt32 score, best; UInt8 over, won, cont; } State;
static State s;
static Coord bx, by, bs;   // board origin and size
static Coord penX, penY;

static void addTile(void) {
  UInt16 e = 0, i, j, k;
  for (i = 0; i < N; i++) for (j = 0; j < N; j++) if (!s.b[i][j]) e++;
  if (!e) return;
  k = SysRandom(0) % e;
  for (i = 0; i < N; i++) for (j = 0; j < N; j++) if (!s.b[i][j] && k-- == 0) s.b[i][j] = (SysRandom(0) % 10) ? 2 : 4;
}

static void newGame(void) {
  UInt32 best = s.best;
  MemSet(&s, sizeof(s), 0);
  s.best = best;
  addTile(); addTile();
}

// dir: 0 left, 1 right, 2 up, 3 down
static Boolean slide(UInt16 dir, Boolean apply) {
  UInt16 line, k, n, out[N], in[N], *cell[N];
  Boolean moved = false;
  for (line = 0; line < N; line++) {
    for (k = 0; k < N; k++) {
      switch (dir) {
        case 0: cell[k] = &s.b[line][k]; break;
        case 1: cell[k] = &s.b[line][N - 1 - k]; break;
        case 2: cell[k] = &s.b[k][line]; break;
        default: cell[k] = &s.b[N - 1 - k][line]; break;
      }
    }
    for (k = 0, n = 0; k < N; k++) if (*cell[k]) in[n++] = *cell[k];
    MemSet(out, sizeof(out), 0);
    { UInt16 i = 0, o = 0;
      while (i < n) {
        if (i + 1 < n && in[i] == in[i + 1]) {
          out[o] = in[i] * 2;
          if (apply) { s.score += out[o]; if (out[o] == 2048) s.won = 1; }
          i += 2;
        } else out[o] = in[i++];
        o++;
      }
    }
    for (k = 0; k < N; k++) {
      if (*cell[k] != out[k]) moved = true;
      if (apply) *cell[k] = out[k];
    }
  }
  return moved;
}

static Boolean canMove(void) {
  State save = s;
  Boolean r = slide(0, false) || slide(1, false) || slide(2, false) || slide(3, false);
  s = save;
  return r;
}

static void draw(void) {
  char info[40], num[8];
  Coord top, c, gap, i, j, x, y;
  G_FitForm();
  G_Clear();
  StrPrintF(info, "Score %lu  Best %lu", s.score, s.best);
  top = G_Header("2048", info);
  bs = gW - 8;
  if (gH - top - 18 < bs) bs = gH - top - 18;
  bx = (gW - bs) / 2;
  by = top + 2;
  gap = 3;
  c = (bs - gap * (N + 1)) / N;
  for (i = 0; i < N; i++) for (j = 0; j < N; j++) {
    x = bx + gap + j * (c + gap);
    y = by + gap + i * (c + gap);
    if (!s.b[i][j]) {
      G_Frame(x + 3, y + 3, c - 6, c - 6);
    } else {
      StrIToA(num, s.b[i][j]);
      if (s.b[i][j] >= 8) {
        G_Fill(x, y, c, c, 4);
        G_TextC(num, x + c / 2, y + c / 2, s.b[i][j] >= 1024 ? boldFont : largeBoldFont, true);
      } else {
        G_Frame(x, y, c, c);
        G_Frame(x + 1, y + 1, c - 2, c - 2);
        G_TextC(num, x + c / 2, y + c / 2, largeBoldFont, false);
      }
    }
  }
  if (s.over) G_Footer("No moves left. Tap to restart.");
  else if (s.won && !s.cont) G_Footer("2048! Tap to keep going.");
  else G_Footer("Swipe or tap a side");
}

static void move(UInt16 dir) {
  if (slide(dir, true)) {
    addTile();
    if (s.score > s.best) s.best = s.score;
    if (!canMove()) s.over = 1;
    draw();
  }
}

static void pen(Coord x0, Coord y0, Coord x1, Coord y1) {
  Coord dx = x1 - x0, dy = y1 - y0, adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
  if (s.over) { newGame(); draw(); return; }
  if (s.won && !s.cont) { s.cont = 1; draw(); return; }
  if (adx < 8 && ady < 8) {
    // a tap: direction from the board's centre
    dx = x1 - (bx + bs / 2);
    dy = y1 - (by + bs / 2);
    adx = dx < 0 ? -dx : dx;
    ady = dy < 0 ? -dy : dy;
  }
  if (adx >= ady) move(dx < 0 ? 0 : 1);
  else move(dy < 0 ? 2 : 3);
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
    case frmOpenEvent: draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent: penX = e->screenX; penY = e->screenY; return true;
    case penUpEvent: pen(penX, penY, e->screenX, e->screenY); return true;
    case keyDownEvent:
      if (e->data.keyDown.chr == vchrPageUp) { move(2); return true; }
      if (e->data.keyDown.chr == vchrPageDown) { move(3); return true; }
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
