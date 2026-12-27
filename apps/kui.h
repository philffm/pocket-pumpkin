// kui.h: small drawing helpers for the Kindle tool apps (Note Pad, Expense, Clock), in double-density
// coordinates (the app sets kCoordinatesDouble and keeps it, so pen events come in the same units).
// Buttons are drawn by the app and hit-tested here: the layout follows the screen, Graffiti open or not.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "ktokens.h"   // the numbers of design/tokens.json; keep it next to this file

static Coord W, H;   // the screen in double coordinates (402 x 450 with Graffiti hidden)

typedef struct { Boolean tall; /* takes taps over the whole height of the title */ RectangleType r; const char *label; UInt16 id; Boolean on, inv, off; } KButton;
#ifndef KMAXB
#define KMAXB 48
#endif
static KButton kb[KMAXB];
static UInt16 nkb;

static void kScreen(void) {
  RectangleType r;
  WinGetDisplayExtent(&W, &H);
  RctSetRectangle(&r, 0, 0, W, H);
  WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
}
static void kFill(Coord x, Coord y, Coord w, Coord h, Boolean black) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  if (black) WinDrawRectangle(&r, 0); else WinEraseRectangle(&r, 0);
}
static void kFrame(Coord x, Coord y, Coord w, Coord h, Coord t) {   // a box with a border t thick
  kFill(x, y, w, t, true); kFill(x, y + h - t, w, t, true); kFill(x, y, t, h, true); kFill(x + w - t, y, t, h, true);
}
// the text of a status line "error: no network": after the first word, the colon and the spaces; never beyond the end
static const char *kStatusText(const char *st) {
  while (*st && *st != ' ' && *st != ':') st++;
  if (*st == ':') st++;
  while (*st == ' ') st++;
  return st;
}
static void kText(const char *s, Coord x, Coord y, FontID f, Boolean inv) {
  FontID old = FntSetFont(f);
  if (inv) WinDrawInvertedChars(s, StrLen(s), x, y); else WinDrawChars(s, StrLen(s), x, y);
  FntSetFont(old);
}
static Coord kTextW(const char *s, FontID f) { FontID old = FntSetFont(f); Coord w = FntCharsWidth(s, StrLen(s)); FntSetFont(old); return w; }
static void kTextC(const char *s, Coord cx, Coord y, FontID f) { kText(s, cx - kTextW(s, f) / 2, y, f, false); }

// the title tab: black label on the left, text on the right, a thick rule under both (as in Home)
// the design tokens of docs/DESIGN.md, in points. Change a value there and here, not in the apps.
#define KTITLE 34        // title.height
#define KRULE 4          // the thick rule under the title
#define KPAD 10          // the title text from the tab's edges
#define KMARGIN 8        // the title's right text from the screen edge
#define KGAP 8           // gap-button
#define KBTNPAD 26       // a button: this much wider than its label
#define KRADIUS 4        // radius-4, in standard coordinates: Palm's round frame
static void kTitle(const char *t, const char *right) {
  Coord w = kTextW(t, largeBoldFont) + 2 * KPAD;
  kFill(0, 0, W, KTITLE, false);
  kFill(0, 0, w, KTITLE - KRULE, true);
  kText(t, KPAD, KRULE, largeBoldFont, true);
  kFill(0, KTITLE - KRULE, W, KRULE, true);
  if (right) kText(right, W - KMARGIN - kTextW(right, boldFont), KRULE + 5, boldFont, false);
}

// Keyboard focus (design/LANGUAGE.md): Tab goes through the buttons in the order they were added, a ring marks the one
// in turn, Enter taps it, Esc or any typing lets go. A finger on the screen lets go too. An app with its own way
// of doing this defines KUI_NO_FOCUS before this file.
#define KRING 3          // focus.width
#define KRINGGAP 2       // focus.offset
static UInt16 kFocus;    // the id of the button in turn (ids start above 0), 0: none
static Boolean kRingOn, kRingDue, kSynth, kPressOn;
static RectangleType kRingAt;

// a piece of the ring, leaving out every other button: they stand closer than the ring is wide in places
static void kRingPiece(Coord x, Coord y, Coord x2, Coord y2, int from, Boolean show) {
  RectangleType r;
  int i;
  if (x >= x2 || y >= y2) return;
  for (i = from; i < nkb; i++) {
    RectangleType *b = &kb[i].r, *me = &kRingAt;
    Coord bx = b->topLeft.x, by = b->topLeft.y, bx2 = bx + b->extent.x, by2 = by + b->extent.y;
    if (bx < me->topLeft.x + me->extent.x && bx2 > me->topLeft.x && by < me->topLeft.y + me->extent.y && by2 > me->topLeft.y) continue;   // itself, or one it lies in
    if (bx >= x2 || bx2 <= x || by >= y2 || by2 <= y) continue;
    kRingPiece(x, y, x2, by, i + 1, show);
    kRingPiece(x, by2, x2, y2, i + 1, show);
    kRingPiece(x, by > y ? by : y, bx, by2 < y2 ? by2 : y2, i + 1, show);
    kRingPiece(bx2, by > y ? by : y, x2, by2 < y2 ? by2 : y2, i + 1, show);
    return;
  }
  RctSetRectangle(&r, x, y, x2 - x, y2 - y);
  if (show) WinDrawRectangle(&r, 0); else WinEraseRectangle(&r, 0);
}

// black to show it, erased to take it away: an app may have drawn over it in between, and nothing is left black then
static void kRingDraw(Boolean show) {
  Coord g = KRING + KRINGGAP, x = kRingAt.topLeft.x - g, y = kRingAt.topLeft.y - g;
  Coord x2 = kRingAt.topLeft.x + kRingAt.extent.x + g, y2 = kRingAt.topLeft.y + kRingAt.extent.y + g;
  RectangleType r;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x2 > W) x2 = W;
  kRingPiece(x, y, x2, y + KRING, 0, show);
  kRingPiece(x, y2 - KRING, x2, y2, 0, show);
  kRingPiece(x, y + KRING, x + KRING, y2 - KRING, 0, show);
  kRingPiece(x2 - KRING, y + KRING, x2, y2 - KRING, 0, show);
  // the panel is a fraction larger than the screen here: redraw a little more all round, or a hairline stays behind
  RctSetRectangle(&r, x > 3 ? x - 3 : 0, y > 3 ? y - 3 : 0, x2 - x + 6, y2 - y + 6);
  WinInvertRectangle(&r, 0); WinInvertRectangle(&r, 0);
}

// rounded buttons: added in layout order, drawn, then found by kHit
static void kClear(void) { nkb = 0; kRingOn = false; kRingDue = true; }
static KButton *kAdd(UInt16 id, const char *label, Coord x, Coord y, Coord w, Coord h) {
  KButton *b = &kb[nkb < KMAXB ? nkb++ : KMAXB - 1];
  RctSetRectangle(&b->r, x, y, w, h); b->label = label; b->id = id; b->on = false; b->inv = false; b->off = false; b->tall = false;
  return b;
}
// buttons drawn the way Palm draws its own (Done, Details...): a round frame one low-resolution pixel wide, filled black
// when selected. The pixels are laid down in the app's own (double) coordinates, like everything else on the screen:
// switching to standard coordinates for the frame did not always take on the Kindle, and the frames then appeared at
// half their place and size.
static void kRound(Coord x, Coord y, Coord w, Coord h, Boolean fill) {   // x y w h: the frame's inside, in standard pixels
  Coord x2 = x + w - 1, y2 = y + h - 1, c = (KRADIUS + 1) / 2, row, d;
  if (w < 1 || h < 1) return;
  if (c > h / 2) c = h / 2;
  if (!fill) { kFill(2 * (x + c), 2 * (y - 1), 2 * (w - 2 * c), 2, true); kFill(2 * (x + c), 2 * (y2 + 1), 2 * (w - 2 * c), 2, true); }
  for (row = y; row <= y2; row++) {
    d = row - y <= c ? c - (row - y) : y2 - row <= c ? c - (y2 - row) : 0;   // how far the corner cuts in here
    if (fill) kFill(2 * (x + d), 2 * row, 2 * (w - 2 * d), 2, true);
    else { kFill(2 * (x + d - 1), 2 * row, 2, 2, true); kFill(2 * (x2 - d + 1), 2 * row, 2, 2, true); }
  }
}
static void kDrawButton(KButton *b, FontID f) {
  RectangleType r;
  Boolean dark = b->on || b->inv;
  Coord sx, sy, sw, sh;
  RGBColorType grey = { 0, KT_GRAY_DIMMED, KT_GRAY_DIMMED, KT_GRAY_DIMMED }, fore, text;
  RctSetRectangle(&r, b->r.topLeft.x, b->r.topLeft.y, b->r.extent.x, b->r.extent.y);
  WinEraseRectangle(&r, 0);
  if (b->off) { WinSetForeColorRGB(&grey, &fore); WinSetTextColorRGB(&grey, &text); }
  sx = r.topLeft.x / 2 + 1; sy = r.topLeft.y / 2 + 1; sw = r.extent.x / 2 - 2; sh = r.extent.y / 2 - 2;
  if (dark) kRound(sx, sy, sw, sh, true);
  kRound(sx, sy, sw, sh, false);
  {
    FontID old = FntSetFont(f);
    Coord tw = FntCharsWidth(b->label, StrLen(b->label)), th = FntCharHeight();
    if (dark) WinDrawInvertedChars(b->label, StrLen(b->label), r.topLeft.x + (r.extent.x - tw) / 2, r.topLeft.y + (r.extent.y - th) / 2);
    else WinDrawChars(b->label, StrLen(b->label), r.topLeft.x + (r.extent.x - tw) / 2, r.topLeft.y + (r.extent.y - th) / 2);
    FntSetFont(old);
  }
  if (b->off) { WinSetForeColorRGB(&fore, NULL); WinSetTextColorRGB(&text, NULL); }
}
// the dotted rule under a row: 2 x 2 dots, one every 6, inside the margins
static void kDotRule(Coord y) {
  Coord x;
  for (x = KT_MARGIN; x < W - KT_MARGIN; x += KT_DOT_EVERY) kFill(x, y, KT_DOT, KT_DOT, true);
}
// A checkbox (design/LANGUAGE.md, pattern 5), Palm's own: a square frame with sharp corners, a bold tick when on, empty
// when off. The tick is a square of KT_CHECK_TICK stamped every unit along two legs, pixel for pixel, no smoothing.
// No animation: it is drawn in its new state. Dark mode is the system's inversion, nothing of its own.
static void kCheckLeg(Coord x, Coord y, Coord x0, Coord y0, Coord x1, Coord y1) {
  Coord n = x1 - x0, i, dy = y1 > y0 ? 1 : -1;
  for (i = 0; i <= n; i++) kFill(x + x0 + i, y + y0 + i * dy, KT_CHECK_TICK, KT_CHECK_TICK, true);
}
static void kCheck(Coord x, Coord y, Boolean on) {
  kFill(x, y, KT_CHECK_BOX, KT_CHECK_BOX, false);
  kFrame(x, y, KT_CHECK_BOX, KT_CHECK_BOX, KT_CHECK_STROKE);
  if (!on) return;
  kCheckLeg(x, y, KT_CHECK_X0, KT_CHECK_Y0, KT_CHECK_X1, KT_CHECK_Y1);
  kCheckLeg(x, y, KT_CHECK_X1, KT_CHECK_Y1, KT_CHECK_X2, KT_CHECK_Y2);
}
// A row of 48 for a setting that is on or off: the label at the left, the checkbox at the right (right edge at W - 12),
// the whole row the target, the state also in words ("On"/"Off") left of the box; the state is kept in b->on. One line: the label in std; with sub: the label bold, sub in
// std under it. Returns the button: after the tap, kCheckSet(b, ...) redraws only the box.
// The checkbox sits in a column KT_CHECK_BOX wide at the right edge; a dropdown's sign is centred in the same column,
// so the value words of both ("On", "Off", "Normal") end at the same x: kValueRight.
#define kValueRight (W - KT_CHECK_RIGHT - KT_CHECK_BOX - KT_GAP)
static void kCheckWord(Coord y, Boolean on) {   // the state in words, in bold, ending at kValueRight
  const char *w = on ? "On" : "Off";
  FontID old = FntSetFont(boldFont);
  Coord ww = FntCharsWidth("Off", 3);
  kFill(kValueRight - ww, y + 12, ww, 24, false);
  WinDrawChars(w, StrLen(w), kValueRight - FntCharsWidth(w, StrLen(w)), y + 15);
  FntSetFont(old);
}
static Coord kRowH = KT_ROW;   // Touch size (System > Accessibility): 48, or 56 when it is Large; an app sets it from PALM/touchsize
static KButton *kCheckRow(UInt16 id, const char *label, const char *sub, Coord y, Boolean on) {
  KButton *b = kAdd(id, "", 0, y, W, kRowH);
  Coord room = kValueRight - FntCharsWidth("Off", 3) - KT_MARGIN - KT_GAP;
  FontID old = FntSetFont(sub ? boldFont : stdFont);
  WinDrawTruncChars(label, StrLen(label), KT_MARGIN, (sub ? y + 4 : y + 15) + (kRowH - KT_ROW) / 2, room);
  if (sub) { FntSetFont(stdFont); WinDrawTruncChars(sub, StrLen(sub), KT_MARGIN, y + 24 + (kRowH - KT_ROW) / 2, room); }
  FntSetFont(old);
  b->on = on;
  kCheckWord(y + (kRowH - KT_ROW) / 2, on);
  kCheck(W - KT_CHECK_RIGHT - KT_CHECK_BOX, y + KT_CHECK_TOP + (kRowH - KT_ROW) / 2, on);
  kDotRule(y + kRowH - KT_DOT);
  return b;
}
static void kCheckSet(KButton *b, Boolean on) {
  if (!b) return;
  b->on = on;
  kCheckWord(b->r.topLeft.y, on);
  kCheck(b->r.topLeft.x + b->r.extent.x - KT_CHECK_RIGHT - KT_CHECK_BOX, b->r.topLeft.y + KT_CHECK_TOP, on);
}
// the names of language 1.1.0, when this was a switch; the apps still use them
#define kToggle kCheck
#define kToggleRow kCheckRow
#define kToggleSet kCheckSet
// The one drop-down (the Calculator's): at the right of the title a rounded button with the current choice and a
// triangle, and under it the list in a 2 px frame, the current row black.
static void kTriangle(Coord x, Coord cy) { Coord k; for (k = 0; k < 5; k++) kFill(x + k, cy + k - 2, 9 - 2 * k, 1, true); }
static KButton *kViewButton(UInt16 id, const char *label) {
  Coord tw = kTextW(label, boldFont) + 60, x = W - tw - 8;
  KButton *b = kAdd(id, label, x, 4, tw, 26);
  kDrawButton(b, boldFont);
  kTriangle(W - 28, 16);
  b->tall = true;
  return b;
}
static void kListFrame(Coord x, Coord y, Coord w, Coord h) { kFill(x - 2, y - 2, w + 4, h + 4, true); kFill(x, y, w, h, false); }
static KButton *kListRow(UInt16 id, const char *label, Coord x, Coord y, Coord w, Coord h, Boolean on) {
  KButton *b = kAdd(id, label, x, y, w, h);
  if (on) kFill(x + 2, y + 2, w - 4, h - 4, true);
  kText(label, x + 14, y + (h - 20) / 2, boldFont, on);
  return b;
}
static void kViewList(UInt16 first, const char *const *names, UInt16 n, UInt16 sel, Coord w) {   // rows are first, first + 1, ...
  Coord x = W - w - 6;
  UInt16 i;
  kListFrame(x, KTITLE, w, n * KT_ROW);
  for (i = 0; i < n; i++) kListRow((UInt16)(first + i), names[i], x, KTITLE + i * KT_ROW, w, KT_ROW, i == sel);
}

static KButton *kHit(Coord x, Coord y) {
  UInt16 i;
  for (i = 0; i < nkb; i++) if (!kb[i].off && (RctPtInRectangle(x, y, &kb[i].r) || (kb[i].tall && y >= 0 && y < KTITLE && x >= kb[i].r.topLeft.x))) return &kb[i];
  return NULL;
}
static KButton *kFind(UInt16 id) { UInt16 i; for (i = 0; i < nkb; i++) if (kb[i].id == id) return &kb[i]; return NULL; }
// a row of buttons sized to their labels, left to right from x; returns the x after the last
static Coord kRow(Coord x, Coord y, Coord h, FontID f, const UInt16 *ids, const char **labels, UInt16 n) {
  UInt16 i;
  for (i = 0; i < n; i++) { Coord w = kTextW(labels[i], f) + KBTNPAD; kAdd(ids[i], labels[i], x, y, w, h); x += w + KGAP; }
  return x;
}

// seven-segment digits as on the lock screen
static const UInt8 kSegs[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };
static void kBar(Coord x, Coord y, Coord w, Coord h) { RectangleType r; RctSetRectangle(&r, x, y, w, h); WinDrawRectangle(&r, h < w ? h / 2 : w / 2); }
static void kDigit(Coord x, Coord y, Coord w, Coord h, Coord t, UInt8 d) {
  UInt8 s = kSegs[d];
  Coord g = t / 3, half = h / 2;
  if (s & 0x01) kBar(x + g, y, w - 2 * g, t);
  if (s & 0x02) kBar(x + w - t, y + g, t, half - g);
  if (s & 0x04) kBar(x + w - t, y + half + g / 2, t, half - g);
  if (s & 0x08) kBar(x + g, y + h - t, w - 2 * g, t);
  if (s & 0x10) kBar(x, y + half + g / 2, t, half - g);
  if (s & 0x20) kBar(x, y + g, t, half - g);
  if (s & 0x40) kBar(x + g, y + half - t / 2, w - 2 * g, t);
}
// width of kDigits text
static Coord kDigitsW(const char *s, Coord w, Coord t) {
  Coord gap = w / 4, colon = t + 2 * gap, total = 0;
  for (; *s; s++) total += (*s == ':' || *s == '.' ? colon : w + gap);
  return total - gap;
}
// "12:34", "22" or "-1.5" centered at cx; digits w x h with stroke t
static void kDigits(const char *s, Coord cx, Coord y, Coord w, Coord h, Coord t) {
  Coord gap = w / 4, colon = t + 2 * gap, total = 0, x;
  const char *p;
  for (p = s; *p; p++) total += (*p == ':' || *p == '.' ? colon : w + gap);
  total -= gap;
  x = cx - total / 2;
  for (p = s; *p; p++) {
    if (*p == ':') { kBar(x + gap, y + h / 3 - t / 2, t, t); kBar(x + gap, y + 2 * h / 3 - t / 2, t, t); x += colon; }
    else if (*p == '.') { kBar(x + gap, y + h - t, t, t); x += colon; }
    else { if (*p >= '0' && *p <= '9') kDigit(x, y, w, h, t, *p - '0'); else if (*p == '-') kBar(x + t / 3, y + h / 2 - t / 2, w - 2 * t / 3, t); x += w + gap; }
  }
}

static const char *kDay[] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *kMon[] = { "", "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

// write a whole file through VFS (creates /PALM/<dir> first); used for the SVG and CSV exports
static Boolean kWriteFile(const char *dir, const char *path, const char *data, UInt32 len) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, n;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return false;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, dir);
  char tmp[128];
  if (StrLen(path) > sizeof(tmp) - 5) return false;
  StrCopy(tmp, path); StrCat(tmp, ".new");
  VFSFileDelete(vol, tmp);
  if (VFSFileCreate(vol, tmp) != errNone || VFSFileOpen(vol, tmp, vfsModeWrite, &f) != errNone) return false;
  n = 0;
  VFSFileWrite(f, len, data, &n);
  VFSFileClose(f);
  if (n != len) { VFSFileDelete(vol, tmp); return false; }   // full: the old file stays
  if (VFSFileRename(vol, tmp, path) != errNone) { VFSFileDelete(vol, path); if (VFSFileRename(vol, tmp, path) != errNone) return false; }
  return n == len;
}

// a line for audio.sh (sounds over Bluetooth): "sound beep timer", "sound chime alarm" ... appended to PALM/Audio/request
static void kAudio(const char *line) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, size = 0;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Audio");
  if (VFSFileOpen(vol, "/PALM/Audio/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, "/PALM/Audio/request") != errNone || VFSFileOpen(vol, "/PALM/Audio/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}

// the usage log (screen time, reading): one line "<seconds> <kind> <text>" appended to PALM/Usage/<file>, on TimGetSeconds' clock.
// It stays on the Kindle, in the encrypted data when that is on. A file over 1 MB starts again from empty.
static void kLog(const char *file, const char *kind, const char *text) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, size = 0;
  FileRef f;
  char path[48], head[32];
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Usage");
  if (VFSFileOpen(vol, "/PALM/Usage/off", vfsModeRead, &f) == errNone) { VFSFileClose(f); return; }   // the file "off": nothing is recorded
  StrPrintF(path, "/PALM/Usage/%s", file);
  if (VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  if (size > 1000000) { VFSFileResize(f, 0); size = 0; }
  VFSFileSeek(f, vfsOriginBeginning, size);
  StrPrintF(head, "%lu %s ", TimGetSeconds(), kind);
  VFSFileWrite(f, StrLen(head), head, NULL);
  VFSFileWrite(f, StrLen(text), text, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}

// alerts and dialogs are drawn in standard coordinates: switch for them and back
static UInt16 kAlert(UInt16 id) { UInt16 p = WinSetCoordinateSystem(kCoordinatesStandard), r = FrmAlert(id); WinSetCoordinateSystem(p); return r; }
static UInt16 kCustomAlert(UInt16 id, const char *a, const char *b, const char *c) {
  UInt16 p = WinSetCoordinateSystem(kCoordinatesStandard), r = FrmCustomAlert(id, a, b ? b : "", c ? c : ""); WinSetCoordinateSystem(p); return r;
}

// Menus draw and track the pen in standard coordinates. While one is open the app takes its events in
// standard coordinates and hands them to the menu; otherwise in double coordinates.
static Boolean kMenuOpen(void) { MenuBarType *m = MenuGetActiveMenu(); return m && m->attr.visible; }
#ifndef KUI_NO_FOCUS
// can the keyboard reach it: not switched off, and no button added later lies over it (a popup over the page)
static Boolean kReachable(UInt16 i) {
  Coord cx = kb[i].r.topLeft.x + kb[i].r.extent.x / 2, cy = kb[i].r.topLeft.y + kb[i].r.extent.y / 2;
  UInt16 j;
  if (kb[i].off || !kb[i].id) return false;
  for (j = i + 1; j < nkb; j++) if (RctPtInRectangle(cx, cy, &kb[j].r)) return false;
  return true;
}
static Int16 kFocusAt(void) {
  UInt16 i;
  for (i = 0; kFocus && i < nkb; i++) if (kb[i].id == kFocus && kReachable(i)) return i;
  return -1;
}
static void kRingShow(void) {   // after the app has drawn its screen, or after a move
  Int16 i = kFocusAt();
  if (kRingOn) { kRingDraw(false); kRingOn = false; }
  if (i >= 0) { kRingAt = kb[i].r; kRingDraw(true); kRingOn = true; }
  kRingDue = false;
}
static void kFocusKey(EventType *e) {
  FormType *frm;
  WChar c = e->data.keyDown.chr;
  Int16 at, i, n;
  if (c == 0x1F81 && kFocus && !kMenuOpen()) { kFocus = 0; kRingShow(); e->eType = nilEvent; return; }   // Esc lets go first
  if (e->data.keyDown.modifiers & commandKeyMask) return;
  if (kMenuOpen() || !(frm = FrmGetActiveForm()) || FrmGetFocus(frm) != noFocus) return;   // the menu's or the field's keys
  at = kFocusAt();
  if (c == '\t') {
    for (n = 1; n <= (Int16)nkb; n++) {
      i = (at + n) % nkb;
      if (kReachable(i)) { kFocus = kb[i].id; kRingShow(); e->eType = nilEvent; break; }
    }
  } else if (c == '\n' && at >= 0) {
    EventType pen;
    MemSet(&pen, sizeof(pen), 0);
    pen.screenX = kb[at].r.topLeft.x + kb[at].r.extent.x / 2;
    pen.screenY = kb[at].r.topLeft.y + kb[at].r.extent.y / 2;
    pen.eType = penDownEvent; pen.penDown = true; EvtAddEventToQueue(&pen);
    pen.eType = penUpEvent; pen.penDown = false; EvtAddEventToQueue(&pen);
    kSynth = true;
    e->eType = nilEvent;
  } else if (kFocus) {
    kFocus = 0; kRingShow();
  }
}
#endif
static void kGetEvent(EventType *e, Int32 timeout) {
  WinSetCoordinateSystem(kMenuOpen() ? kCoordinatesStandard : kCoordinatesDouble);
#ifndef KUI_NO_FOCUS
  if (kRingDue && kFocus && !kMenuOpen()) kRingShow();
#endif
  EvtGetEvent(e, timeout);
#ifndef KUI_NO_FOCUS
  if (e->eType == keyDownEvent) kFocusKey(e);
  else if (e->eType == penDownEvent) {
    if (kSynth) kSynth = false; else if (kFocus) { kFocus = 0; kRingShow(); }
    // pressed: the same ring as the keyboard focus, round the button (a fill would leave a ghost on e-ink); gone when the pen lifts
    if (!kMenuOpen()) {
      KButton *b = kHit(e->screenX, e->screenY);
      if (b && b->label[0]) { if (kRingOn) kRingDraw(false); kRingAt = b->r; kRingDraw(true); kRingOn = true; kPressOn = true; }
    }
  } else if (e->eType == penUpEvent && kPressOn) {
    kPressOn = false;
    if (kRingOn) { kRingDraw(false); kRingOn = false; }
    if (kFocus) kRingDue = true;   // a focus ring that was under it comes back
  }
#endif
  // the key that opens the menu: it draws itself while handling it, so it needs standard coordinates already
  if (e->eType == keyDownEvent && e->data.keyDown.chr == vchrMenu) WinSetCoordinateSystem(kCoordinatesStandard);
}
// for a wait on a helper: half a second in which the dock and Home still work (the app's own buttons do not).
// False when the app is being left: stop waiting, the event is queued again for the main loop.
static Boolean kPump(void) {
  EventType e;
  EvtGetEvent(&e, SysTicksPerSecond() / 2);
  if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); return false; }
  if (e.eType != nilEvent) SysHandleEvent(&e);
  return true;
}
// a swipe that starts on bare screen: 1 (towards the left: next), -1 (back) or 0 (a tap, or anything slower than 0.4 s);
// a quick, long, flat stroke. Waits for the pen-up, so call it only when a tap on bare screen does nothing
static Int16 kSwipe(Coord x, Coord y) {
  EventType e;
  Coord px = x, py = y;
  Boolean down = true;
  UInt32 t = TimGetTicks();
  while (down && TimGetTicks() - t < SysTicksPerSecond() * 2 / 5) {
    EvtGetEvent(&e, 2);
    if (e.eType == penUpEvent) down = false;
    else if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); return 0; }
    else if (e.eType == penMoveEvent) { px = e.screenX; py = e.screenY; }
    else if (e.eType != nilEvent) SysHandleEvent(&e);
  }
  if (down) return 0;
  if ((px - x > 120 || x - px > 120) && ((px - x > 2 * (py - y) && px - x > 2 * (y - py)) || (x - px > 2 * (py - y) && x - px > 2 * (y - py)))) return px < x ? 1 : -1;
  return 0;
}
static Boolean kMenu(EventType *e) {
  UInt16 err, p = WinSetCoordinateSystem(kCoordinatesStandard);
  Boolean h = MenuHandleEvent(NULL, e, &err);
  WinSetCoordinateSystem(kMenuOpen() ? kCoordinatesStandard : kCoordinatesDouble);
  (void)p;
  return h;
}
