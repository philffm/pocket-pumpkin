// Highlighting, the same in every reading screen (docs/DESIGN.md): hold a sentence, it turns black, and a bar at
// the bottom offers Highlight (or Remove), Copy and Cancel; more taps add sentences. Highlights are kept in
// PALM/Highlights/palm, one "source|title|sentence" per line, and show in the Highlights app.
// An app calls ksOpen when a text is opened, ksBegin and then ksLine for each line it draws, ksBar instead of
// its own buttons while ksActive, ksPen for a tap that hit no button and ksButton for ids from KS_ID.
#ifndef KSEL_H
#define KSEL_H
#define KS_FILE "/PALM/Highlights/palm"
#define KS_ID 1200
#define KS_LINES 48
#define KS_MARKS 8

typedef struct { const char *s; UInt16 len; Coord x, y, h; FontID f; } KsLine;
static KsLine ksl[KS_LINES];
static UInt16 ksnl, ksn, ksa[KS_MARKS], ksb[KS_MARKS];   // lines on screen; selected sentences [a, b)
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
static void ksOpen(const char *text, const char *source, const char *title) {
  ksText = text; ksSource = source; ksTitle = title; ksn = 0; ksnl = 0;
  ksLoad();
}
static void ksBegin(void) { ksnl = 0; }

// ------------------------------------------------------------------ sentences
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
  while (ksText[i] == ' ' || ksText[i] == '\n' || ksText[i] == 1) i++;
  *a = i;
  while (ksText[i] && !ksEnds(i)) i++;
  if (ksText[i] && ksText[i] != '\n') i++;
  while (ksText[i] == '"' || ksText[i] == ')') i++;
  *b = i;
}
// the line of the file for a sentence, without the newline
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
static Boolean ksIsKept(UInt16 a, UInt16 b) {
  static char rec[700];
  UInt16 len;
  if (!ksKept) return false;
  len = ksRecord(a, b, rec, sizeof(rec));
  return ksFind(rec, len) != NULL;
}
static Int16 ksMarked(UInt16 a) { UInt16 i; for (i = 0; i < ksn; i++) if (ksa[i] == a) return i; return -1; }

// ------------------------------------------------------------------ drawing
// one line of the text, drawn with its marks
static void ksLine(const char *s, UInt16 len, Coord x, Coord y, FontID f) {
  UInt16 from = (UInt16)(s - ksText), to = from + len, p, a, b;
  FontID old = FntSetFont(f);
  Coord h = FntCharHeight();
  WinDrawChars(s, len, x, y);
  if (ksnl < KS_LINES) { KsLine *l = &ksl[ksnl++]; l->s = s; l->len = len; l->x = x; l->y = y; l->h = h; l->f = f; }
  for (p = from; p < to; p = b > p ? b : p + 1) {
    UInt16 i, j;
    Coord px, pw;
    ksSentence(p, &a, &b);
    i = a > from ? a : from; j = b < to ? b : to;
    if (j <= i) continue;
    px = x + FntCharsWidth(s, i - from); pw = FntCharsWidth(ksText + i, j - i);
    if (ksMarked(a) >= 0) { kFill(px, y, pw, h, true); WinDrawInvertedChars(ksText + i, j - i, px, y); }
    else if (ksIsKept(a, b)) kFill(px, y + h - 2, pw, 3, true);
  }
  FntSetFont(old);
}
static Boolean ksAllKept(void) {
  UInt16 i;
  for (i = 0; i < ksn; i++) if (!ksIsKept(ksa[i], ksb[i])) return false;
  return true;
}
static void ksBar(void) {
  const char *label[3] = { ksAllKept() ? "Remove" : "Highlight", "Copy", "Cancel" };
  Coord w = (W - 32) / 3;
  UInt16 i;
  for (i = 0; i < 3; i++) {
    KButton *b = kAdd(KS_ID + i, label[i], 8 + i * (w + 8), H - 40, w, 34);
    b->inv = i == 0;
    kDrawButton(b, boldFont);
  }
}

// ------------------------------------------------------------------ taps
// a tap or hold on the text; true when the screen has to be drawn again
static Boolean ksPen(Coord x, Coord y) {
  UInt16 i, at, a, b;
  Int16 k;
  KsLine *l = NULL;
  for (i = 0; i < ksnl; i++) if (y >= ksl[i].y - 3 && y < ksl[i].y + ksl[i].h + 3) l = &ksl[i];
  if (!l || !l->len) return false;
  if (!ksn) {   // nothing selected yet: it takes a hold, so that a stray tap does nothing
    UInt32 t = TimGetTicks();
    Boolean down = true;
    Coord px, py;
    while (down && TimGetTicks() - t < SysTicksPerSecond() * 2 / 5) { SysTaskDelay(2); EvtGetPen(&px, &py, &down); }
    if (!down) return false;
  }
  { FontID old = FntSetFont(l->f);
    for (at = 0; at + 1 < l->len && l->x + FntCharsWidth(l->s, at + 1) < x; at++) ;
    FntSetFont(old); }
  ksSentence((UInt16)(l->s - ksText) + at, &a, &b);
  if (b <= a) return false;
  if ((k = ksMarked(a)) >= 0) {
    for (i = k; i + 1 < ksn; i++) { ksa[i] = ksa[i + 1]; ksb[i] = ksb[i + 1]; }
    ksn--;
  } else if (ksn < KS_MARKS) { ksa[ksn] = a; ksb[ksn] = b; ksn++; }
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
static void ksSave(Boolean remove) {
  static char rec[700];
  UInt16 i, len;
  for (i = 0; i < ksn; i++) {
    const char *at;
    len = ksRecord(ksa[i], ksb[i], rec, sizeof(rec));
    at = ksFind(rec, len);
    if (!remove && !at) ksAppend(rec, len);
    else if (remove && at) {   // only with the whole file in memory (at points into it)
      UInt32 size = StrLen(ksKept), p = at - ksKept, cut = len + (at[len] == '\n' ? 1 : 0);
      MemMove(ksKept + p, ksKept + p + cut, size - p - cut + 1);
      kWriteFile("/PALM/Highlights", KS_FILE, ksKept, size - cut);
    }
    ksLoad();
  }
}
static void ksCopy(void) {
  static char clip[1000];
  UInt16 i, k, n = 0;
  for (i = 0; i < ksn; i++) {
    if (n && n < sizeof(clip) - 1) clip[n++] = ' ';
    for (k = ksa[i]; k < ksb[i] && n < sizeof(clip) - 1; k++) clip[n++] = ksText[k];
  }
  ClipboardAddItem(clipboardText, clip, n);
}
static void ksButton(UInt16 id) {
  if (id == KS_ID) ksSave(ksAllKept());
  else if (id == KS_ID + 1) ksCopy();
  ksn = 0;
}
#endif
