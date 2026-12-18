// Highlighting, the same in every reading screen (docs/DESIGN.md), as in KOReader: hold to mark a sentence, or hold
// and drag (or just drag along a line) to mark exactly the words you pass. The marked part can then be stretched or
// shortened: tap or drag another word, or use the arrows for start and end at the top. The bar at the bottom offers
// Highlight (Remove, Save), Copy and Cancel. Highlights are kept in PALM/Highlights/palm, one "source|title|text" per
// line, and show in the Highlights app.
// An app calls ksOpen when a text is opened, ksBegin and then ksLine for each line it draws, ksBar (last) instead
// of its own buttons while ksActive, ksPen for a pen-down that hit no button and ksButton for ids from KS_ID.
#ifndef KSEL_H
#define KSEL_H
#define KS_FILE "/PALM/Highlights/palm"
#define KS_ID 1200
#define KS_N 7          // ids KS_ID .. KS_ID + KS_N - 1
#define KS_LINES 48
#define KS_KEPT 32

typedef struct { const char *s; UInt16 len; Coord x, y, h; FontID f; } KsLine;
static KsLine ksl[KS_LINES];
static UInt16 ksnl, ksn, ksa, ksb;                        // lines on screen; ksn: something is marked, [ksa, ksb)
static struct { UInt16 a, b; } ksk[KS_KEPT];              // the kept highlights found in this text
static UInt16 ksnk;
static Int16 ksEdit;                                      // the kept highlight the marking started from, or -1
static const char *ksText, *ksSource, *ksTitle;
static char *ksKept;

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
  ksText = text; ksSource = source; ksTitle = title; ksn = 0; ksnl = 0; ksEdit = -1;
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
  if (!(ksn && y + h > H - 86)) WinDrawChars(s, len, x, y);   // a line that reaches into the bar (Start and End row) is left out while marking
  if (ksnl < KS_LINES) { KsLine *l = &ksl[ksnl++]; l->s = s; l->len = len; l->x = x; l->y = y; l->h = h; l->f = f; }
  if (ksn && y + h > H - 86) { FntSetFont(old); return; }
  for (k = 0; k < ksnk; k++) if (ksPart(s, from, to, ksk[k].a, ksk[k].b, x, &i, &n, &px, &pw)) kFill(px, y + h - 2, pw, 3, true);
  if (ksn && ksPart(s, from, to, ksa, ksb, x, &i, &n, &px, &pw)) { kFill(px, y, pw, h, true); WinDrawInvertedChars(ksText + i, n, px, y); }
  FntSetFont(old);
}
static Int16 ksSame(void) {   // the kept highlight that is exactly what is marked, or -1
  UInt16 i;
  for (i = 0; i < ksnk; i++) if (ksk[i].a == ksa && ksk[i].b == ksb) return i;
  return -1;
}
static void ksBar(void) {
  const char *label[3] = { ksSame() >= 0 ? "Remove" : ksEdit >= 0 ? "Save" : "Highlight", "Copy", "Cancel" };
  Coord w = (W - 32) / 3;
  UInt16 i;
  for (i = 0; i < 3; i++) {
    KButton *b = kAdd(KS_ID + i, label[i], 8 + i * (w + 8), H - 40, w, 34);
    b->inv = i == 0;
    kDrawButton(b, boldFont);
  }
  // start and end, a word at a time: a row above the buttons, where the thumb is
  {
    Coord half = (W - 24) / 2, y = H - 82;
    kFill(0, y - 4, W, 42, false);
    kFill(0, y - 4, W, KRULE, true);
    for (i = 0; i < 2; i++) {
      const char *name = i ? "End" : "Start";
      Coord x0 = 8 + i * (half + 8), lw = kTextW(name, boldFont) + 6, bw = (half - lw - 8) / 2, j;
      kText(name, x0, y + 8, boldFont, false);
      for (j = 0; j < 2; j++) {
        KButton *b = kAdd(KS_ID + 3 + i * 2 + j, j ? ">" : "<", x0 + lw + j * (bw + 8), y, bw, 34);
        kDrawButton(b, boldFont);
      }
    }
  }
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
    } else {
      for (k = 0; k < ksnk && !((UInt16)at >= ksk[k].a && (UInt16)at < ksk[k].b); k++) ;
      if (k < ksnk) { ksa = ksk[k].a; ksb = ksk[k].b; ksEdit = k; }
      else ksSentence((UInt16)at, &ksa, &ksb);
    }
  } else {   // something is marked: the nearer end goes to this word
    if (wa < ksa) { anchorA = ksb; anchorB = ksb; }
    else if (wb > ksb) { anchorA = ksa; anchorB = ksa; }
    else if (wa - ksa < ksb - wb) { anchorA = ksb; anchorB = ksb; }
    else { anchorA = ksa; anchorB = ksa; }
    ksa = wa < anchorA ? wa : anchorA; ksb = wb > anchorB ? wb : anchorB;
    dragged = true;
  }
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
static void ksButton(UInt16 id) {
  if (id >= KS_ID + 3) { ksStep(id - KS_ID - 3); return; }
  if (id == KS_ID) ksSave();
  else if (id == KS_ID + 1) ksCopy();
  ksn = 0; ksEdit = -1;
}
#endif
