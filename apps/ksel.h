// Highlighting, the same in every reading screen (docs/DESIGN.md), as in KOReader: hold to mark a word (hold it again
// for its sentence), or hold and drag (or just drag along a line) to mark exactly the words you pass. The marked part
// can then be stretched or shortened: tap or drag another word, or use the Start and End arrows in the bar. A small
// menu opens at the marked text: Look up (one word: Dict), Highlight (Remove, Save), Copy and a close cross; the bar
// at the bottom keeps the arrows and Cancel. Highlights are kept in PALM/Highlights/palm, one "source|title|text" per
// line, and show in the Highlights app.
// An app calls ksOpen when a text is opened, ksBegin and then ksLine for each line it draws, ksBar (last: it draws
// the menu too) instead of its own buttons while ksActive, ksPen for a pen-down that hit no button and ksButton for
// ids from KS_ID .. KS_ID + KS_N - 1. ksAway, when the app sets it, runs before Look up leaves for Dict (to come back
// to the same text).
#ifndef KSEL_H
#define KSEL_H
#define KS_FILE "/PALM/Highlights/palm"
#define KS_ID 1200
#define KS_N 10         // ids KS_ID .. KS_ID + KS_N - 1: +0 Highlight (Remove, Save), +1 Copy, +2 Cancel, +3 .. +6 the
                        // arrows, +7 Look up, +8 (kept for Wiki), +9 the menu's close cross
#define KS_LOOKUP (KS_ID + 7)
#define KS_CLOSE (KS_ID + 9)
#define KS_LINES 48
#define KS_KEPT 32
#define KS_BARH 48      // the bar while marking: a 2 u rule, the buttons at H - 40
#define KS_FR 3         // the menu: frame, room inside, button height, tail
#define KS_PAD 6
#define KS_BTN 34
#define KS_TAIL 9

typedef struct { const char *s; UInt16 len; Coord x, y, h; FontID f; } KsLine;
static KsLine ksl[KS_LINES];
static UInt16 ksnl, ksn, ksa, ksb;                        // lines on screen; ksn: something is marked, [ksa, ksb)
static struct { UInt16 a, b; } ksk[KS_KEPT];              // the kept highlights found in this text
static UInt16 ksnk;
static Int16 ksEdit;                                      // the kept highlight the marking started from, or -1
static const char *ksText, *ksSource, *ksTitle;
static char *ksKept;
static RectangleType ksPop;                               // the menu where it was drawn
static Boolean ksPopOn, ksDown;                           // ksDown: the pen is still on the page, no menu yet
static const char *ksNote;                                // a line in the menu ("Install Dict in Shelf")
static void (*ksAway)(void);                              // the app's own: before Look up leaves for Dict

static Boolean ksActive(void) { return ksn > 0; }
static void ksLoad(void) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, size = 0, got = 0;
  FileRef f;
  if (ksKept) { MemPtrFree(ksKept); ksKept = NULL; }
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, KS_FILE, vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if ((ksKept = MemPtrNew(size + 1)) != NULL) {   // whole or not at all: Remove writes it back
    VFSFileRead(f, size, ksKept, &got);
    if (got == size) ksKept[got] = 0; else { MemPtrFree(ksKept); ksKept = NULL; }
  }
  VFSFileClose(f);
}
// the line of the file for [a, b), without the newline
static UInt16 ksRecord(UInt16 a, UInt16 b, char *out, UInt16 max) {
  UInt16 n, i;
  const char *part[2] = { ksSource, ksTitle };
  n = 0;
  for (i = 0; i < 2; i++) {
    const char *p = part[i];
    for (; *p && n < max / 4 * (i + 1); p++) out[n++] = *p == '|' || *p == '\n' ? '/' : *p;
    out[n++] = '|';
  }
  for (i = a; i < b && n < max - 1; i++) out[n++] = ksText[i] == '|' ? '/' : ksText[i] == '\n' ? ' ' : ksText[i];
  out[n] = 0;
  return n;
}
static const char *ksFind(const char *rec, UInt16 len) {   // the kept line equal to rec, or NULL
  const char *p = ksKept;
  while (p && *p) {
    const char *e = StrChr(p, '\n');
    UInt16 l = e ? (UInt16)(e - p) : StrLen(p);
    if (l == len && !MemCmp(p, rec, len)) return p;
    p = e ? e + 1 : NULL;
  }
  return NULL;
}
static char ksKeptAs(char c) { return c == '|' ? '/' : c == '\n' ? ' ' : c; }
// where the kept highlights of this title are in the text
static void ksMatch(void) {
  static char pre[360];
  UInt16 n, len, i, at;
  const char *p = ksKept;
  ksnk = 0;
  n = ksRecord(0, 0, pre, sizeof(pre));
  while (p && *p && ksnk < KS_KEPT) {
    const char *e = StrChr(p, '\n');
    UInt16 l = e ? (UInt16)(e - p) : StrLen(p);
    if (l > n && !MemCmp(p, pre, n)) {
      const char *t = p + n;
      len = l - n;
      for (at = 0; ksText[at]; at++) {
        for (i = 0; i < len && ksText[at + i] && ksKeptAs(ksText[at + i]) == t[i]; i++) ;
        if (i == len) { ksk[ksnk].a = at; ksk[ksnk].b = at + len; ksnk++; break; }
      }
    }
    p = e ? e + 1 : NULL;
  }
}
static void ksOpen(const char *text, const char *source, const char *title) {
  ksText = text; ksSource = source; ksTitle = title; ksn = 0; ksnl = 0; ksEdit = -1; ksNote = NULL; ksPopOn = false;
  ksLoad();
  ksMatch();
}
static void ksBegin(void) { ksnl = 0; }

// ------------------------------------------------------------------ words and sentences
static Boolean ksGap(char c) { return c == ' ' || c == '\n' || c == 1; }
// does a sentence end with the character at i?
static Boolean ksEnds(UInt16 i) {
  const char *t = ksText;
  UInt16 j;
  if (t[i] == '\n' || !t[i + 1]) return true;
  if (t[i] != '.' && t[i] != '!' && t[i] != '?') return false;
  for (j = i + 1; t[j] == '"' || t[j] == ')' || t[j] == '\''; j++) ;
  if (t[j] && t[j] != ' ' && t[j] != '\n') return false;
  while (t[j] == ' ') j++;
  return !(t[j] >= 'a' && t[j] <= 'z');   // "e.g. this" goes on
}
static void ksSentence(UInt16 at, UInt16 *a, UInt16 *b) {   // the sentence around at: [a, b)
  UInt16 i = at;
  while (i && !ksEnds(i - 1)) i--;
  while (ksGap(ksText[i])) i++;
  *a = i;
  while (ksText[i] && !ksEnds(i)) i++;
  if (ksText[i] && ksText[i] != '\n') i++;
  while (ksText[i] == '"' || ksText[i] == ')') i++;
  *b = i;
}
static void ksWord(UInt16 at, UInt16 *a, UInt16 *b) {   // the word at (or before) at: [a, b)
  UInt16 i = at, j;
  while (i && (!ksText[i] || ksGap(ksText[i]))) i--;
  j = i;
  while (i && !ksGap(ksText[i - 1])) i--;
  while (ksText[j] && !ksGap(ksText[j])) j++;
  *a = i; *b = j;
}

// ------------------------------------------------------------------ drawing
// the part of [a, b) in the drawn line that starts at from: its place and length, false when there is none
static Boolean ksPart(const char *s, UInt16 from, UInt16 to, UInt16 a, UInt16 b, Coord x, UInt16 *i, UInt16 *n, Coord *px, Coord *pw) {
  if (a < from) a = from;
  if (b > to) b = to;
  if (b <= a) return false;
  *i = a; *n = b - a;
  *px = x + FntCharsWidth(s, a - from); *pw = FntCharsWidth(ksText + a, b - a);
  return true;
}
// one line of the text, drawn with its marks
static void ksLine(const char *s, UInt16 len, Coord x, Coord y, FontID f) {
  UInt16 from = (UInt16)(s - ksText), to = from + len, i, n, k;
  FontID old = FntSetFont(f);
  Coord h = FntCharHeight(), px, pw;
  if (!(ksn && y + h > H - KS_BARH)) WinDrawChars(s, len, x, y);   // a line that reaches into the bar is left out while marking
  if (ksnl < KS_LINES) { KsLine *l = &ksl[ksnl++]; l->s = s; l->len = len; l->x = x; l->y = y; l->h = h; l->f = f; }
  if (ksn && y + h > H - KS_BARH) { FntSetFont(old); return; }
  for (k = 0; k < ksnk; k++) if (ksPart(s, from, to, ksk[k].a, ksk[k].b, x, &i, &n, &px, &pw)) kFill(px, y + h - 2, pw, 3, true);
  if (ksn && ksPart(s, from, to, ksa, ksb, x, &i, &n, &px, &pw)) { kFill(px, y, pw, h, true); WinDrawInvertedChars(ksText + i, n, px, y); }
  FntSetFont(old);
}
static Int16 ksSame(void) {   // the kept highlight that is exactly what is marked, or -1
  UInt16 i;
  for (i = 0; i < ksnk; i++) if (ksk[i].a == ksa && ksk[i].b == ksb) return i;
  return -1;
}
static Boolean ksOneWord(void) {   // what is marked is a single word
  UInt16 i;
  for (i = ksa; i < ksb; i++) if (ksGap(ksText[i])) return false;
  return ksb > ksa;
}
// where the marking shows: the first and last line on screen holding a part of it, the start x on the first, the end x
// on the last; false when none of it is on screen
static Boolean ksSpan(Int16 *fl, Int16 *ll, Coord *sx, Coord *ex) {
  UInt16 i, n, j;
  Coord px, pw;
  *fl = *ll = -1;
  for (j = 0; j < ksnl; j++) {
    KsLine *l = &ksl[j];
    UInt16 from = (UInt16)(l->s - ksText);
    FontID old;
    if (l->y + l->h > H - KS_BARH) continue;
    old = FntSetFont(l->f);
    if (ksPart(l->s, from, from + l->len, ksa, ksb, l->x, &i, &n, &px, &pw)) {
      if (*fl < 0) { *fl = (Int16)j; *sx = px; }
      *ll = (Int16)j; *ex = px + pw;
    }
    FntSetFont(old);
  }
  return *fl >= 0;
}
static void ksCross(Coord cx, Coord cy) {   // the menu's close cross: two strokes 3 u thick
  Coord d = 7, t;
  for (t = -1; t <= 1; t++) {
    WinDrawLine(cx - d + t, cy - d, cx + d + t, cy + d);
    WinDrawLine(cx - d + t, cy + d, cx + d + t, cy - d);
  }
}
// The menu at the marked text (as in KOReader): one word: Look up, Highlight, Copy; more: Highlight, Copy; a kept
// highlight: Remove, Copy; always the close cross. Above a one-line marking when there is room, else under its end
// (where the finger lifted), else above its start; inside the margins, above the bar, never over the marking (only when
// the marking fills the page). Drawn by ksBar, its buttons first, so Tab reaches them first.
static void ksMenuDraw(void) {
  const char *label[3];
  UInt16 id[3], n = 0, i;
  Coord w[3], pw, ph, px, py, ax, tx, x, by, top = KTITLE + 4, floor = H - KS_BARH - 4, sx = 0, ex = 0, noteH, edge = KS_FR + KS_PAD;
  Int16 fl, ll;
  Boolean below = false, tail = true;
  RectangleType r;
  KButton *b;
  ksPopOn = false;
  if (!ksn || ksDown) return;
  if (ksSame() >= 0) { label[n] = "Remove"; id[n++] = KS_ID; }
  else {
    if (ksOneWord()) { label[n] = "Look up"; id[n++] = KS_LOOKUP; }
    label[n] = ksEdit >= 0 ? "Save" : "Highlight"; id[n++] = KS_ID;
  }
  label[n] = "Copy"; id[n++] = KS_ID + 1;
  pw = 2 * edge + KS_BTN;   // the cross
  for (i = 0; i < n; i++) { w[i] = kTextW(label[i], boldFont) + KBTNPAD; pw += w[i] + KGAP; }
  noteH = ksNote ? 22 : 0;
  if (ksNote && kTextW(ksNote, boldFont) + 2 * edge > pw) pw = kTextW(ksNote, boldFont) + 2 * edge;
  ph = 2 * edge + KS_BTN + noteH;
  if (!ksSpan(&fl, &ll, &sx, &ex)) { py = floor - ph; ax = W / 2; tail = false; }
  else if (fl == ll && ksl[fl].y - KS_TAIL - ph >= top) { py = ksl[fl].y - KS_TAIL - ph; ax = (sx + ex) / 2; }
  else if (ksl[ll].y + ksl[ll].h + KS_TAIL + ph <= floor) { py = ksl[ll].y + ksl[ll].h + KS_TAIL; ax = fl == ll ? (sx + ex) / 2 : ex; below = true; }
  else if (ksl[fl].y - KS_TAIL - ph >= top) { py = ksl[fl].y - KS_TAIL - ph; ax = sx; }
  else { py = floor - ph; ax = ex; tail = false; }
  px = ax - pw / 2;
  if (px > W - KT_MARGIN - pw) px = W - KT_MARGIN - pw;
  if (px < KT_MARGIN) px = KT_MARGIN;
  tx = ax < px + 16 ? px + 16 : ax > px + pw - 16 ? px + pw - 16 : ax;
  // a white box with a black frame, rounded like the buttons, and a small tail toward the marked text
  RctSetRectangle(&r, px, py, pw, ph);
  WinDrawRectangle(&r, 8);
  RctSetRectangle(&r, px + KS_FR, py + KS_FR, pw - 2 * KS_FR, ph - 2 * KS_FR);
  WinEraseRectangle(&r, 5);
  if (tail) for (i = 0; i + 2 < KS_TAIL; i++) {
    Coord half = KS_TAIL - 2 - i;
    if (below) kFill(tx - half, py - 1 - i, 2 * half + 1, 1, true);
    else kFill(tx - half, py + ph + i, 2 * half + 1, 1, true);
  }
  RctSetRectangle(&ksPop, px, py, pw, ph);
  if (ksNote) kTextC(ksNote, px + pw / 2, py + edge + 2, boldFont);
  x = px + edge; by = py + edge + noteH;
  for (i = 0; i < n; i++) {
    b = kAdd(id[i], label[i], x, by, w[i], KS_BTN);
    b->inv = i == 0;   // the first is the default: filled
    kDrawButton(b, boldFont);
    x += w[i] + KGAP;
  }
  kAdd(KS_CLOSE, "", x, by, KS_BTN, KS_BTN);
  ksCross(x + KS_BTN / 2, by + KS_BTN / 2);
  ksPopOn = true;
}
// the bar while marking: Start < >, End < > (a word at a time) and Cancel; the menu is drawn from here too
static void ksBar(void) {
  Coord y = H - 40, cw = kTextW("Cancel", boldFont) + KBTNPAD, ls = kTextW("Start", boldFont) + 6, le = kTextW("End", boldFont) + 6;
  Coord bw = (W - 8 - ls - 6 - 14 - le - 6 - 14 - cw - 8) / 4, x = 8;   // four arrows of one width
  UInt16 i, j;
  KButton *b;
  ksMenuDraw();
  kFill(0, H - KS_BARH, W, KS_BARH, false);
  kFill(0, H - KS_BARH, W, KT_BAR_RULE, true);
  for (i = 0; i < 2; i++) {
    const char *name = i ? "End" : "Start";
    kText(name, x, y + 8, boldFont, false);
    x += i ? le : ls;
    for (j = 0; j < 2; j++) {
      b = kAdd(KS_ID + 3 + i * 2 + j, j ? ">" : "<", x, y, bw, 34);
      kDrawButton(b, boldFont);
      x += bw + 6;
    }
    x += 8;
  }
  b = kAdd(KS_ID + 2, "Cancel", W - 8 - cw, y, cw, 34);
  kDrawButton(b, boldFont);
}

// ------------------------------------------------------------------ the pen
// the character under the pen; off the text, the nearest line counts
static Int32 ksAt(Coord x, Coord y) {   // the text offset under the pen, or -1 (32 bits: a Wiki article can be 64000 bytes)
  UInt16 i, at, best = 0;
  Int32 d, bd = 0x7fffffff;
  KsLine *l;
  FontID old;
  if (!ksnl) return -1;
  for (i = 0; i < ksnl; i++) {
    d = y < ksl[i].y ? ksl[i].y - y : y > ksl[i].y + ksl[i].h ? y - (ksl[i].y + ksl[i].h) : 0;
    if (d < bd && ksl[i].len) { bd = d; best = i; }
  }
  l = &ksl[best];
  old = FntSetFont(l->f);
  for (at = 0; at + 1 < l->len && l->x + FntCharsWidth(l->s, at + 1) < x; at++) ;
  FntSetFont(old);
  return (Int32)((l->s - ksText) + at);
}
// the pen's next move or release, from the event queue (EvtGetPen can keep saying "down" after a release on the
// Kindle's driver); false when the pen has been lifted. Waits at most ticks.
static Int16 ksSwipe;     // after ksPen: 1 or -1 when the stroke was a swipe (next, back), else 0; the app clears it
static Boolean ksMoved;   // the last ksTrack saw a move
static Boolean ksTrack(Coord *x, Coord *y, Int32 ticks) {
  EventType e;
  ksMoved = false;
  EvtGetEvent(&e, ticks);
  if (e.eType == penUpEvent) return false;
  if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); return false; }   // leaving the app: not ours to swallow
  if (e.eType == penMoveEvent) { *x = e.screenX; *y = e.screenY; ksMoved = true; }
  else if (e.eType != nilEvent) SysHandleEvent(&e);
  return true;
}
static Boolean ksFar(Coord x, Coord y, Coord px, Coord py) { return px - x > 16 || x - px > 16 || py - y > 16 || y - py > 16; }
// a pen-down that hit no button; true when the screen has to be drawn again. While the pen stays down the
// marking follows it, redrawn through redraw only when it changes (e-ink)
static Boolean ksPen(Coord x, Coord y, void (*redraw)(void)) {
  UInt16 i, a, b, wa, wb, anchorA, anchorB;
  Coord px = x, py = y;
  Boolean down = true, onLine = false, dragged = false;
  Int32 at;
  Int16 k;
  ksSwipe = 0;
  if (ksn && ksPopOn && RctPtInRectangle(x, y, &ksPop)) return false;   // the menu's frame, beside its buttons: nothing
  if (!ksn) {   // nothing marked yet: it takes a hold or a drag, so that a stray tap does nothing
    UInt32 t = TimGetTicks();
    while (down && TimGetTicks() - t < SysTicksPerSecond() * 2 / 5) {   // marking starts after this hold, or at the pen-up
      down = ksTrack(&px, &py, 2);
      if (ksFar(x, y, px, py)) dragged = true;
    }
    if (!down && !dragged) return false;
    // a quick, long, flat stroke that is over within the hold time is a swipe, not a marking: the app turns the page
    if (!down && (px - x > 120 || x - px > 120) && (px - x > 2 * (py - y) && px - x > 2 * (y - py) || x - px > 2 * (py - y) && x - px > 2 * (y - py))) {
      ksSwipe = px < x ? 1 : -1;
      return true;
    }
  }
  if (ksnl && y >= ksl[0].y - 6 && y < ksl[ksnl - 1].y + ksl[ksnl - 1].h + 6) onLine = true;
  if (!onLine || (at = ksAt(x, y)) < 0) return false;
  ksWord((UInt16)at, &wa, &wb);
  if (wb <= wa) return false;
  if (!ksn) {
    anchorA = wa; anchorB = wb; ksEdit = -1; ksn = 1;
    if (dragged) {   // exactly the words passed
      ksa = wa; ksb = wb;
      if ((at = ksAt(px, py)) >= 0) { ksWord((UInt16)at, &a, &b); if (a < ksa) ksa = a; if (b > ksb) ksb = b; }
    } else {   // a hold: a kept highlight whole, else the word
      for (k = 0; k < ksnk && !((UInt16)at >= ksk[k].a && (UInt16)at < ksk[k].b); k++) ;
      if (k < ksnk) { ksa = ksk[k].a; ksb = ksk[k].b; ksEdit = k; }
      else { ksa = wa; ksb = wb; }
    }
  } else {   // something is marked: a hold on it takes its sentence, else the nearer end goes to this word
    Boolean held = false;
    if (down && (UInt16)at >= ksa && (UInt16)at < ksb) {
      UInt32 t = TimGetTicks();
      while (down && !ksFar(x, y, px, py) && TimGetTicks() - t < SysTicksPerSecond() * 2 / 5) down = ksTrack(&px, &py, 2);
      if (down && !ksFar(x, y, px, py)) {
        ksSentence((UInt16)at, &a, &b);
        if (a < ksa) ksa = a;
        if (b > ksb) ksb = b;
        anchorA = ksa; anchorB = ksb; held = true;
      }
    }
    if (!held) {
      if (wa < ksa) { anchorA = ksb; anchorB = ksb; }
      else if (wb > ksb) { anchorA = ksa; anchorB = ksa; }
      else if (wa - ksa < ksb - wb) { anchorA = ksb; anchorB = ksb; }
      else { anchorA = ksa; anchorB = ksa; }
      ksa = wa < anchorA ? wa : anchorA; ksb = wb > anchorB ? wb : anchorB;
    }
    dragged = true;
  }
  ksNote = NULL;
  ksDown = true;   // no menu while the finger is on the page: it opens at the pen-up
  if (down && redraw) { redraw(); while ((down = ksTrack(&px, &py, 0)) && ksMoved) ; }
  while (down) {
    if (!(down = ksTrack(&px, &py, SysTicksPerSecond() / 10))) break;
    if (!dragged && !ksFar(x, y, px, py)) continue;
    dragged = true;
    if ((at = ksAt(px, py)) < 0) continue;
    ksWord((UInt16)at, &a, &b);
    if (a > anchorA) a = anchorA;
    if (b < anchorB) b = anchorB;
    if (b > a && (a != ksa || b != ksb)) {
      ksa = a; ksb = b;
      if (redraw) redraw();
      // the redraw took a while: take what piled up meanwhile (the last position, or the pen-up) before the next one
      while ((down = ksTrack(&px, &py, 0)) && ksMoved) ;
    }
  }
  ksDown = false;
  return true;
}
// new highlights go on the end of the file: what is there is not rewritten
static void ksAppend(const char *rec, UInt16 len) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, size = 0;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Highlights");
  if (VFSFileOpen(vol, KS_FILE, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, KS_FILE) != errNone || VFSFileOpen(vol, KS_FILE, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, len, rec, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static void ksDrop(UInt16 a, UInt16 b) {   // takes the kept highlight [a, b) out of the file
  static char rec[700];
  UInt16 len = ksRecord(a, b, rec, sizeof(rec));
  const char *at = ksFind(rec, len);
  if (at) {   // only with the whole file in memory (at points into it)
    UInt32 size = StrLen(ksKept), p = at - ksKept, cut = len + (at[len] == '\n' ? 1 : 0);
    MemMove(ksKept + p, ksKept + p + cut, size - p - cut + 1);
    kWriteFile("/PALM/Highlights", KS_FILE, ksKept, size - cut);
    ksLoad();
  }
}
static void ksSave(void) {
  static char rec[700];
  UInt16 len;
  Int16 same = ksSame();
  if (same >= 0) ksDrop(ksk[same].a, ksk[same].b);
  else {
    len = ksRecord(ksa, ksb, rec, sizeof(rec));
    if (ksEdit >= 0 && ksEdit < ksnk) ksDrop(ksk[ksEdit].a, ksk[ksEdit].b);   // stretched or shortened: replaced
    ksAppend(rec, len);
    ksLoad();
  }
  ksMatch();
}
static void ksCopy(void) {
  static char clip[1000];
  UInt16 k, n = 0;
  for (k = ksa; k < ksb && n < sizeof(clip) - 1; k++) clip[n++] = ksText[k];
  ClipboardAddItem(clipboardText, clip, n);
}
static void ksStep(UInt16 which) {   // 0, 1: the start a word back, on; 2, 3: the end
  UInt16 a, b, i;
  if (which == 0 && ksa) { i = ksa - 1; while (i && ksGap(ksText[i])) i--; ksWord(i, &a, &b); if (a < ksa) ksa = a; }
  else if (which == 1) { ksWord(ksa, &a, &b); i = b; while (ksGap(ksText[i])) i++; if (ksText[i] && i < ksb) ksa = i; }
  else if (which == 2) { ksWord(ksb - 1, &a, &b); if (a > ksa) { i = a - 1; while (i > ksa && ksGap(ksText[i])) i--; ksb = i + 1; } }
  else if (which == 3) { i = ksb; while (ksGap(ksText[i])) i++; if (ksText[i]) { ksWord(i, &a, &b); ksb = b; } }
}
// ------------------------------------------------------------------ Look up: the Dict app (docs/DICT.md)
// punctuation at the ends of the marked word, in bytes: ASCII other than letters and digits, the quotes, dashes and
// ellipsis of UTF-8 (E2 80 xx) and of Windows-1252, and « » ¡ ¿
static Boolean ksAlnum(UInt8 c) { return (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z'); }
static Boolean ksCpPunct(UInt8 c) { return c == 0x82 || c == 0x84 || c == 0x85 || c == 0x8B || (c >= 0x91 && c <= 0x97) || c == 0x9B || c == 0xA1 || c == 0xAB || c == 0xBB || c == 0xBF; }
static UInt16 ksLead(const UInt8 *s, UInt16 n) {
  if (!n) return 0;
  if (s[0] < 0x80) return ksAlnum(s[0]) ? 0 : 1;
  if (n >= 3 && s[0] == 0xE2 && s[1] == 0x80) return 3;
  if (n >= 2 && s[0] == 0xC2 && (s[1] == 0xAB || s[1] == 0xBB || s[1] == 0xA1 || s[1] == 0xBF)) return 2;
  return ksCpPunct(s[0]) ? 1 : 0;
}
static UInt16 ksTrail(const UInt8 *s, UInt16 n) {
  if (!n) return 0;
  if (s[n - 1] < 0x80) return ksAlnum(s[n - 1]) ? 0 : 1;
  if (n >= 3 && s[n - 3] == 0xE2 && s[n - 2] == 0x80) return 3;
  if (n >= 2 && s[n - 2] == 0xC2 && (s[n - 1] == 0xAB || s[n - 1] == 0xBB || s[n - 1] == 0xA1 || s[n - 1] == 0xBF)) return 2;
  return ksCpPunct(s[n - 1]) && (n == 1 || s[n - 2] < 0x80) ? 1 : 0;   // a lone byte: Windows-1252, not the end of a UTF-8 letter
}
// a field of the lookup line: control characters (headings, pictures, line breaks) and | become spaces, runs of spaces
// one; at most max bytes, not ending inside a UTF-8 letter
static UInt16 ksField(char *out, const char *s, UInt16 len, UInt16 max) {
  UInt16 i, n = 0;
  for (i = 0; i < len && n < max; i++) {
    char c = (UInt8)s[i] < 0x20 || s[i] == '|' ? ' ' : s[i];
    if (c == ' ' && (!n || out[n - 1] == ' ')) continue;
    out[n++] = c;
  }
  if (i < len && n) {   // cut short: not in the middle of a UTF-8 letter
    UInt16 j = n - 1;
    UInt8 c;
    while (j && ((UInt8)out[j] & 0xC0) == 0x80) j--;
    c = (UInt8)out[j];
    if (c >= 0xC0 && n - j < (c >= 0xF0 ? 4 : c >= 0xE0 ? 3 : 2)) n = j;
  }
  while (n && out[n - 1] == ' ') n--;
  return n;
}
// writes PALM/Dict/lookup ("word|source|sentence") and starts Dict; false (and a line in the menu) when Dict is not
// installed. The word is the marking without the punctuation around it ("shelter's" stays: Dict knows possessives),
// the source the book's or article's title, the sentence the one around it, cut at a space to fit what Dict keeps.
static Boolean ksLookup(void) {
  DmSearchStateType st;
  UInt16 card, n, a = ksa, b = ksb, sa, sb, k;
  LocalID id;
  char line[300];
  const char *src = ksTitle && *ksTitle ? ksTitle : ksSource ? ksSource : "";
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kdic', true, &card, &id) != errNone) {
    ksNote = "Install Dict in App Shelf";
    return false;
  }
  while (b > a && (k = ksLead((const UInt8 *)ksText + a, b - a)) != 0) a += k;
  while (b > a && (k = ksTrail((const UInt8 *)ksText + a, b - a)) != 0) b -= k;
  if (b <= a) return true;
  n = ksField(line, ksText + a, b - a, 63);
  line[n++] = '|';
  n += ksField(line + n, src, StrLen(src), 23);   // Dict keeps 23 bytes of the source
  line[n++] = '|';
  ksSentence(a, &sa, &sb);
  if (sb - sa > 190) {   // Dict keeps 199 bytes: cut at the last space before 190
    for (k = sa + 190; k > sa + 100 && ksText[k] != ' ' && ksText[k] != '\n'; k--) ;
    sb = k > sa + 100 ? k : sa + 190;
  }
  n += ksField(line + n, ksText + sa, sb - sa, 195);
  line[n++] = '\n';
  kWriteFile("/PALM/Dict", "/PALM/Dict/lookup", line, n);
  if (ksAway) ksAway();
  SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
  return true;
}

static void ksButton(UInt16 id) {
  if (id >= KS_ID + 3 && id <= KS_ID + 6) { ksStep(id - KS_ID - 3); return; }
  ksNote = NULL;
  if (id == KS_LOOKUP) { if (!ksLookup()) return; }   // no Dict: stays marked, the menu says where to get it
  else if (id == KS_ID) ksSave();
  else if (id == KS_ID + 1) ksCopy();
  ksn = 0; ksEdit = -1; ksPopOn = false;
}
#endif
