// Graffiti: learn the strokes (kindle-palmos). One letter or number at a time is shown as a line; you write it in the
// Graffiti box and the next one comes. The app does not recognise anything itself: it waits for the key the system's
// recognizer (libpumpkin grail.c) sends, so it teaches exactly the strokes this Kindle understands. The lines in
// glyphs.h are checked against that recognizer by a host test (apps/Graffiti/test_grail.c).
#include <PalmOS.h>
#include "resource.h"
#include "../kui.h"
#include "glyphs.h"

#define CREATOR 'Kgrf'
#define NGLYPH ((UInt16)(sizeof(glyphs) / sizeof(glyphs[0])))
#define NLETTERS 26
#define B_BACK 1
#define B_SKIP 2

// libpumpkin of system 0.51 and later: switch the input area from the keyboard back to the Graffiti pad. Weak, so the app
// still loads on an older system (it then opens whatever the user left: pad or keyboard).
extern int pumpkin_dia_show_graffiti(void) __attribute__((weak));

typedef struct { UInt16 pos; UInt8 right[40]; } State;
static State s;
static char msg[80];
static Coord bx, by, bs;   // the stroke box

static void say(const char *a) { StrNCopy(msg, a, sizeof(msg) - 1); msg[sizeof(msg) - 1] = 0; }

static Int16 px(const Glyph *g, UInt16 i) { return bx + bs / 10 + (Coord)g->p[i][0] * (bs * 8 / 10) / 100; }
static Int16 py(const Glyph *g, UInt16 i) { return by + bs / 10 + (Coord)g->p[i][1] * (bs * 8 / 10) / 100; }

// a line three pixels thick, so it reads on the panel
static void thick(Coord x1, Coord y1, Coord x2, Coord y2) {
  WinDrawLine(x1, y1, x2, y2);
  WinDrawLine(x1 + 1, y1, x2 + 1, y2);
  WinDrawLine(x1, y1 + 1, x2, y2 + 1);
  WinDrawLine(x1 - 1, y1, x2 - 1, y2);
  WinDrawLine(x1, y1 - 1, x2, y2 - 1);
}

static void drawStroke(const Glyph *g) {
  UInt16 i;
  Coord x1, y1, x2, y2, dx, dy, len, ax, ay;
  RectangleType r;
  for (i = 0; i + 1 < g->n; i++) thick(px(g, i), py(g, i), px(g, i + 1), py(g, i + 1));
  // where the pen goes down
  RctSetRectangle(&r, px(g, 0) - 9, py(g, 0) - 9, 18, 18);
  WinDrawRectangle(&r, 9);
  // an arrow head where it ends
  x1 = px(g, g->n - 2); y1 = py(g, g->n - 2); x2 = px(g, g->n - 1); y2 = py(g, g->n - 1);
  dx = x2 - x1; dy = y2 - y1;
  len = (dx < 0 ? -dx : dx) + (dy < 0 ? -dy : dy);
  if (len > 0) {
    ax = dx * 22 / len; ay = dy * 22 / len;   // about 22 long along the last step (a diamond norm, close enough)
    thick(x2, y2, x2 - ax - ay / 2, y2 - ay + ax / 2);
    thick(x2, y2, x2 - ax + ay / 2, y2 - ay - ax / 2);
  }
}

static void draw(void) {
  const Glyph *g = &glyphs[s.pos];
  char info[24], one[2];
  Coord top = KTITLE + 10, btnH = 38, btnY, avail, tx = 14, hintY, cap;
  UInt16 i, done;
  RectangleType r;
  const char *ids[2] = { "Back", "Skip" };
  const UInt16 bid[2] = { B_BACK, B_SKIP };
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  for (done = 0, i = 0; i < NGLYPH; i++) if (s.right[i]) done++;
  StrPrintF(info, "%u of %u", s.pos + 1, NGLYPH);
  kTitle("Graffiti", info);
  // from the bottom up, so nothing overlaps when the keyboard has taken half of the screen
  btnY = H - btnH - 6;
  avail = btnY - top - 30;                  // leaves a line for the hint
  bs = avail < W - 170 ? avail : W - 170;
  if (bs < 90) bs = 90;
  bx = W - bs - 14;
  by = top;
  kFrame(bx, by, bs, bs, 2);
  drawStroke(g);
  // the character on the left, in a tile
  kText("Write", tx, top, boldFont, false);
  one[0] = g->ch; one[1] = 0;
  cap = bs >= 150 ? 76 : 60;
  RctSetRectangle(&r, tx, top + 26, cap, cap);
  WinDrawRectangleFrame(roundFrame, &r);
  {
    FontID old = FntSetFont(largeBoldFont);
    Coord w = FntCharsWidth(one, 1), h = FntLineHeight(), cx = tx + cap / 2 - w / 2, cy = top + 26 + cap / 2 - h / 2;
    WinDrawChars(one, 1, cx, cy); WinDrawChars(one, 1, cx + 1, cy);
    FntSetFont(old);
  }
  kText(g->alpha ? "left half" : "right half", tx, top + 26 + cap + 6, boldFont, false);
  if (bs >= 150) kText(g->alpha ? "(letters)" : "(numbers)", tx, top + 26 + cap + 26, stdFont, false);
  hintY = by + bs + 6;
  kText(g->hint, 14, hintY, boldFont, false);
  if (hintY + 20 + 18 <= btnY) kText(msg[0] ? msg : "Write it in the Graffiti box below.", 14, hintY + 20, stdFont, false);
  else if (msg[0] && hintY + 20 + 18 > btnY) kText(msg, 14, hintY + 20 > btnY - 18 ? btnY - 18 : hintY + 20, stdFont, false);
  StrPrintF(info, "%u learned", done);
  kText(info, 14, btnY + 10, stdFont, false);
  kRow(W - 14 - 2 * 110 - KGAP, btnY, btnH, boldFont, bid, ids, 2);
  for (i = 0; i < nkb; i++) kDrawButton(&kb[i], boldFont);
}

static void go(Int16 to) {
  if (to < 0) to = NGLYPH - 1;
  if (to >= NGLYPH) to = 0;
  s.pos = to;
  msg[0] = 0;
  draw();
}

static Boolean typed(WChar c) {
  const Glyph *g = &glyphs[s.pos];
  char m[48];
  if (c == (WChar)g->ch || (c >= 'A' && c <= 'Z' && c + 32 == (WChar)g->ch)) {
    if (s.right[s.pos] < 250) s.right[s.pos]++;
    if (s.pos + 1 == NGLYPH) { s.pos = 0; say("That was the last one. From the start again."); }
    else { s.pos++; StrPrintF(m, "Yes, %c. Next one.", g->ch); say(m); }
    draw();
    return true;
  }
  if (c == chrSpace) say("That came out as a space. Try again.");
  else if (c == chrBackspace) say("That came out as a backspace. Try again.");
  else if (c == chrLineFeed) say("That came out as a return. Try again.");
  else if (c >= 33 && c < 127) { StrPrintF(m, "That came out as \"%c\". Try again.", (char)c); say(m); }
  else return false;   // hard keys (Home, Find, ...) belong to the system
  draw();
  return true;
}

static void loadPrefs(void) {
  UInt16 size = sizeof(s);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s) || s.pos >= NGLYPH) MemSet(&s, sizeof(s), 0);
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, prev;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  loadPrefs();
  msg[0] = 0;
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaOpen);   // the Graffiti box is the point of this app
      if (pumpkin_dia_show_graffiti) pumpkin_dia_show_graffiti();   // and not the keyboard the user left open
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == penDownEvent) {
      KButton *b = kHit(e.screenX, e.screenY);
      if (b) go(b->id == B_BACK ? (Int16)s.pos - 1 : (Int16)s.pos + 1);
      continue;
    }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) { if (typed(e.data.keyDown.chr)) continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) { kAlert(AboutAlert); draw(); }
      else if (e.data.menu.itemID == lettersCmd) go(0);
      else if (e.data.menu.itemID == numbersCmd) go(NLETTERS);
      else if (e.data.menu.itemID == resetCmd) { MemSet(&s, sizeof(s), 0); msg[0] = 0; draw(); }
      continue;
    }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(s), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return 0;
}
