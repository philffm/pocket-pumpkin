// Dict: an offline dictionary (kindle-palmos). Packs made on the Kindle by dict.sh and tools/dictbuild from FreeDict's
// dictd files live in PALM/Dict/<id>/; this app reads them itself (binary search on the index through VFS), so a
// lookup needs no helper and no network. Views: Look up (the list narrows with every letter), Entry, History,
// Dictionaries (installed ones and the catalog; dict.sh downloads and builds over Wi-Fi). Formats and the protocols
// for other apps (PALM/Dict/lookup, words, history): docs/DICT.md.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "dictfold.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define BASE "/PALM/Dict"
#define ROWH 46
#define KEYPRE 12
#define MAXHIST 50
#define MAXLINES 900
#define MAXDICTS 12
#define MAXREC 20000

enum { V_LOOK, V_ENTRY, V_HIST, V_DICTS, V_DETAIL };
static const char *viewName[3] = { "Look up", "History", "Dictionaries" };   // the drop-down's three, in its order
enum { B_TRIGGER = 1, B_PAIR, B_QUERY, B_DONE, B_HIST, B_FULL, B_PREV, B_NEXT, B_BACK, B_WPREV, B_WNEXT, B_WIKI, B_KEEP,
       B_REFRESH, B_STOP, B_GET, B_USE, B_REMOVE, B_CLEAR,
       B_ITEM = 100, B_PICK = 120, B_ROW = 200 };

static UInt16 vol;
static UInt8 view, popup;          // popup: 1 the views, 2 the dictionaries
static Boolean utf8;               // the Unicode plug-in is there: text is drawn as UTF-8
static char message[96];           // the status line

// ------------------------------------------------------------------ files
static char *readMax(const char *path, UInt32 max, UInt32 *len) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *b;
  if (len) *len = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > max) size = max;
  if ((b = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, b, &got); b[got] = 0; if (len) *len = got; }
  VFSFileClose(f);
  return b;
}
static UInt32 fileSize(const char *path) {
  FileRef f;
  UInt32 size = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileSize(f, &size);
  VFSFileClose(f);
  return size;
}
static Boolean exists(const char *path) { FileRef f; if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false; VFSFileClose(f); return true; }
static void appendLine(const char *path, const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  if (VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
// field k of a "a|b|c" line into out
static char *field(const char *s, UInt16 k, char *out, UInt16 max) {
  UInt16 i = 0;
  while (k && *s && *s != '\n') if (*s++ == '|') k--;
  while (*s && *s != '|' && *s != '\n' && *s != '\r' && i + 1 < max) out[i++] = *s++;
  out[i] = 0;
  return out;
}
static const char *nextLine(const char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }
static void clean(char *s) { for (; *s; s++) if (*s == '|' || *s == '\n' || *s == '\r' || *s == '\t') *s = ' '; }

// ------------------------------------------------------------------ text for the screen
// The packs are UTF-8. With the Unicode plug-in the text is drawn as it is; else as Windows-1252, the IPA of the
// pronunciations in ASCII (X-SAMPA-like: ʃ S, ə @, ˈ '), anything else the font lacks as '?'.
static const struct { UInt16 cp; char c; } ipa[] = {
  { 0x2C8, '\'' }, { 0x2CC, ',' }, { 0x2D0, ':' }, { 0x259, '@' }, { 0x26A, 'I' }, { 0x28A, 'U' }, { 0x25B, 'E' },
  { 0x251, 'A' }, { 0x252, 'Q' }, { 0x254, 'O' }, { 0x28C, 'V' }, { 0x283, 'S' }, { 0x292, 'Z' }, { 0x3B8, 'T' },
  { 0x14B, 'N' }, { 0x279, 'r' }, { 0x25C, '3' }, { 0x250, '6' }, { 0x261, 'g' }, { 0x27E, '4' }, { 0x294, '?' },
  { 0x1D7B, 'I' }, { 0x25A, '@' }, { 0x26B, 'l' }, { 0x26C, 'K' }, { 0x2B2, 'j' },
};
static const UInt16 w1252[32] = { 0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17D, 0,
                                  0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0, 0x17E, 0x178 };
static UInt16 toShow(const char *s, UInt16 n, char *out, UInt16 max) {
  UInt16 i = 0, k = 0;
  if (!max) return 0;
  while (i < n && s[i] && k + 1 < max) {
    unsigned long cp;
    UInt16 j, used = (UInt16)dfNext((const unsigned char *)s + i, n - i, &cp);
    char c = '?';
    for (j = 0; j < sizeof(ipa) / sizeof(ipa[0]); j++) if (ipa[j].cp == cp) break;
    if (j < sizeof(ipa) / sizeof(ipa[0])) c = ipa[j].c;   // the plug-in's fonts lack most of IPA too
    else if (utf8) {   // as it is
      if (k + used + 1 > max) break;
      MemMove(out + k, s + i, used); k += used; i += used;
      continue;
    } else if (cp < 0x80 || (cp >= 0xA0 && cp <= 0xFF)) c = (char)cp;
    else for (j = 0; j < 32; j++) if (w1252[j] == cp) { c = (char)(0x80 + j); break; }
    out[k++] = c;
    i += used;
  }
  out[k] = 0;
  return k;
}
// text cut to fit w, with ".."
static void fitted(const char *s, Coord x, Coord y, Coord w, FontID f, Boolean right) {
  char cut[120];
  UInt16 len = StrLen(s);
  FontID old = FntSetFont(f);
  if (FntCharsWidth(s, len) > w) {
    if (len > sizeof(cut) - 3) len = sizeof(cut) - 3;
    while (len && FntCharsWidth(s, len) + FntCharsWidth("..", 2) > w) len--;
    if (utf8) while (len && ((UInt8)s[len] & 0xC0) == 0x80) len--;
    MemMove(cut, s, len); StrCopy(cut + len, "..");
    s = cut; len = StrLen(cut);
  }
  WinDrawChars(s, len, right ? x - FntCharsWidth(s, len) : x, y);
  FntSetFont(old);
}
static void triangle(Coord x, Coord cy) { Coord k; for (k = 0; k < 5; k++) kFill(x + k, cy + k - 2, 9 - 2 * k, 1, true); }
static void dotted(Coord y) { kDotRule(y); }
static void bar(void) { kFill(0, H - KT_BAR_H, W, KT_BAR_RULE, true); }
static KButton *button(UInt16 id, const char *label, Coord x, Coord w, Boolean primary) {
  KButton *b = kAdd(id, label, x, H - KT_BAR_H + 8, w, KT_BUTTON_H);
  b->inv = primary;
  kDrawButton(b, boldFont);
  return b;
}
static void pager(UInt16 p, UInt16 of) {   // ‹ n / m › at the right of the bar; an arrow with nothing further is grey
  KButton *b;
  char t[16];
  if (of < 2) return;
  b = kAdd(B_PREV, "<", W - 164, H - KT_BAR_H + 8, 40, KT_BUTTON_H); b->off = p == 0; kDrawButton(b, boldFont);
  StrPrintF(t, "%u/%u", p + 1, of); kTextC(t, W - 88, H - KT_BAR_H + 19, boldFont);
  b = kAdd(B_NEXT, ">", W - 52, H - KT_BAR_H + 8, 40, KT_BUTTON_H); b->off = p + 1 >= of; kDrawButton(b, boldFont);
}
static void statusLine(void) {
  if (message[0]) fitted(message, KT_MARGIN, H - KT_BAR_H - 22, W - 2 * KT_MARGIN, stdFont, false);
}

// ------------------------------------------------------------------ a pack
typedef struct { char id[32], name[48], lic[48]; UInt32 heads, bytes; } Pack;
static Pack packs[MAXDICTS];
static UInt16 npacks;
static Int16 curPack = -1;
static FileRef fIdx, fEnt;
static Boolean open_;
static UInt32 nIdx, eSize;

static void infoValue(const char *info, const char *key, char *out, UInt16 max) {
  const char *p = info;
  UInt16 kl = StrLen(key);
  out[0] = 0;
  for (; p && *p; p = nextLine(p))
    if (!StrNCompare(p, key, kl) && p[kl] == ' ') {
      UInt16 i = 0;
      p += kl + 1;
      while (*p && *p != '\n' && *p != '\r' && i + 1 < max) out[i++] = *p++;
      out[i] = 0;
      return;
    }
}
static void scanPacks(void) {   // the folders of PALM/Dict that hold a whole pack (an info file)
  FileRef dir;
  FileInfoType info;
  UInt32 it = vfsIteratorStart;
  char fn[40];
  npacks = 0;
  if (VFSFileOpen(vol, BASE, vfsModeRead, &dir) != errNone) return;
  info.nameP = fn; info.nameBufLen = sizeof(fn);
  while (it != vfsIteratorStop && npacks < MAXDICTS && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
    char path[80], *t, h[16];
    Pack *p = &packs[npacks];
    static const char *const files[] = { "index", "entries", "info", "licence", "COPYING" };
    UInt16 i;
    if (!(info.attributes & vfsFileAttrDirectory) || fn[0] == '.' || StrLen(fn) >= sizeof(p->id)) continue;
    StrPrintF(path, BASE "/%s/info", fn);
    if ((t = readMax(path, 2000, NULL)) == NULL) continue;
    StrCopy(p->id, fn);
    infoValue(t, "name", p->name, sizeof(p->name));
    if (!p->name[0]) StrCopy(p->name, fn);
    infoValue(t, "licence", p->lic, sizeof(p->lic));
    infoValue(t, "headwords", h, sizeof(h));
    p->heads = StrAToI(h);
    MemPtrFree(t);
    for (p->bytes = 0, i = 0; i < 5; i++) { StrPrintF(path, BASE "/%s/%s", fn, files[i]); p->bytes += fileSize(path); }
    npacks++;
  }
  VFSFileClose(dir);
}
static void packClose(void) { if (open_) { VFSFileClose(fIdx); VFSFileClose(fEnt); open_ = false; } }
static Boolean packOpen(Int16 i) {
  char path[80];
  UInt8 h[16];
  UInt32 got = 0;
  packClose();
  curPack = -1;
  if (i < 0 || i >= (Int16)npacks) return false;
  StrPrintF(path, BASE "/%s/index", packs[i].id);
  if (VFSFileOpen(vol, path, vfsModeRead, &fIdx) != errNone) return false;
  StrPrintF(path, BASE "/%s/entries", packs[i].id);
  if (VFSFileOpen(vol, path, vfsModeRead, &fEnt) != errNone) { VFSFileClose(fIdx); return false; }
  VFSFileRead(fIdx, 16, h, &got);
  if (got != 16 || MemCmp(h, "KDI1", 4)) { VFSFileClose(fIdx); VFSFileClose(fEnt); return false; }
  nIdx = h[4] | (UInt32)h[5] << 8 | (UInt32)h[6] << 16 | (UInt32)h[7] << 24;
  eSize = h[12] | (UInt32)h[13] << 8 | (UInt32)h[14] << 16 | (UInt32)h[15] << 24;
  open_ = true; curPack = i;
  kWriteFile(BASE, BASE "/current", packs[i].id, StrLen(packs[i].id));
  return true;
}
static UInt32 recAt(UInt32 i, char *pre) {   // the entry's offset; pre: the index's 12 bytes of its key
  UInt8 r[16];
  UInt32 got = 0;
  VFSFileSeek(fIdx, vfsOriginBeginning, 16 + i * 16);
  VFSFileRead(fIdx, 16, r, &got);
  if (pre) { MemMove(pre, r, KEYPRE); pre[KEYPRE] = 0; }
  return r[KEYPRE] | (UInt32)r[KEYPRE + 1] << 8 | (UInt32)r[KEYPRE + 2] << 16 | (UInt32)r[KEYPRE + 3] << 24;
}
static UInt32 recEnd(UInt32 i) { return i + 1 < nIdx ? recAt(i + 1, NULL) : eSize; }
// the first n bytes of entry i (its key's tail, the headword shown, the first lines)
static UInt16 recHead(UInt32 i, char *buf, UInt16 n, char *pre) {
  UInt32 o = recAt(i, pre), e = recEnd(i), got = 0;
  if (e > o && e - o < n) n = (UInt16)(e - o);
  VFSFileSeek(fEnt, vfsOriginBeginning, o);
  VFSFileRead(fEnt, n, buf, &got);
  buf[got < n ? got : n - 1] = 0;
  return (UInt16)got;
}
static void keyAt(UInt32 i, char *k) {   // the whole key (at least DF_MAXKEY + 1)
  char pre[KEYPRE + 1], t[DF_MAXKEY + 2];
  UInt32 o = recAt(i, pre), got = 0;
  StrCopy(k, pre);
  if (StrLen(pre) < KEYPRE) return;
  VFSFileSeek(fEnt, vfsOriginBeginning, o);
  VFSFileRead(fEnt, DF_MAXKEY + 1 - KEYPRE, t, &got);
  t[got] = 0;
  StrNCat(k, t, DF_MAXKEY + 1);
}
static Int16 cmpAt(UInt32 i, const char *q) {
  char pre[KEYPRE + 1], full[DF_MAXKEY + 2];
  Int16 c;
  recAt(i, pre);
  c = StrNCompareAscii(pre, q, KEYPRE);
  if (c || StrLen(q) < KEYPRE) return c;
  keyAt(i, full);
  return StrCompareAscii(full, q);
}
static UInt32 lowerB(const char *q) {
  UInt32 lo = 0, hi = nIdx;
  while (lo < hi) { UInt32 m = (lo + hi) / 2; if (cmpAt(m, q) < 0) lo = m + 1; else hi = m; }
  return lo;
}
static UInt32 prefixEnd(const char *q) {   // the first key after all that start with q
  char k[DF_MAXKEY + 2];
  UInt16 n = StrLen(q);
  if (!n) return nIdx;
  StrCopy(k, q); k[n - 1]++;
  return lowerB(k);
}
static Boolean exact(const char *q, UInt32 *at) {
  char k[DF_MAXKEY + 2];
  UInt32 i;
  if (!open_ || !q[0]) return false;
  i = lowerB(q);
  if (i >= nIdx) return false;
  keyAt(i, k);
  if (StrCompareAscii(k, q)) return false;
  *at = i;
  return true;
}
// a row of the list: the headword shown and the first translation, for the screen
static void rowText(UInt32 i, char *disp, UInt16 dmax, char *gloss, UInt16 gmax) {
  char buf[480], pre[KEYPRE + 1], *p, *e;
  UInt16 n = recHead(i, buf, sizeof(buf), pre);
  disp[0] = gloss[0] = 0;
  if (!n) return;
  p = buf + StrLen(buf) + 1;   // after the key's tail
  if (p >= buf + n) return;
  e = StrChr(p, '\n');
  if (!e) return;
  if (e > p) toShow(p, (UInt16)(e - p), disp, dmax);
  else { char k[DF_MAXKEY + 2]; StrCopy(k, pre); if (StrLen(pre) == KEYPRE) StrNCat(k, buf, sizeof(k)); toShow(k, StrLen(k), disp, dmax); }
  for (p = e + 1; *p; p = e + 1) {
    if (!(e = StrChr(p, '\n'))) break;
    if (*p == 'T') { toShow(p + 1, (UInt16)(e - p - 1), gloss, gmax); return; }
  }
}

// ------------------------------------------------------------------ Look up
static FieldType *qfield(void) { FormType *f = FrmGetActiveForm(); return FrmGetObjectPtr(f, FrmGetObjectIndex(f, QueryField)); }
static char typed[DF_MAXKEY + 1], q[DF_MAXKEY + 2], showing[DF_MAXKEY + 1];
static UInt32 lo, hi, typedAt;
static UInt16 lpage;
static Boolean kbdOpen;
static UInt16 openSoon, hideSoon;
// English forms to their headword, tried in this order when nothing starts with what was typed (or in a lookup
// from another app): -'s/-s/-es/-ies, -ed/-d/-ied, -ing (with a doubled consonant or a dropped e), -er/-est
static Boolean lemma(const char *w, char *out) {
  static const struct { const char *end, *put; UInt8 dbl; } rule[] = {
    { "ies", "y", 0 }, { "es", "", 0 }, { "s", "", 0 }, { "ied", "y", 0 }, { "ed", "", 1 }, { "ed", "", 0 }, { "ed", "e", 0 }, { "d", "", 0 },
    { "ing", "", 1 }, { "ing", "", 0 }, { "ing", "e", 0 }, { "ier", "y", 0 }, { "iest", "y", 0 }, { "er", "", 1 }, { "er", "", 0 }, { "est", "", 1 }, { "est", "", 0 },
  };
  UInt16 n = StrLen(w), i;
  UInt32 at;
  for (i = 0; i < sizeof(rule) / sizeof(rule[0]); i++) {
    UInt16 el = StrLen(rule[i].end), stem;
    if (n <= el + 1 || StrCompareAscii(w + n - el, rule[i].end)) continue;
    stem = n - el;
    if (rule[i].dbl) { if (stem < 3 || w[stem - 1] != w[stem - 2] || StrChr("aeiou", w[stem - 1])) continue; stem--; }
    if (rule[i].end[0] == 's' && el == 1 && n > 1 && w[n - 2] == 's') continue;   // "glass": not a plural
    MemMove(out, w, stem); StrCopy(out + stem, rule[i].put);
    if (exact(out, &at)) return true;
  }
  return false;
}
// All text: the word looked for inside every entry, so a dictionary also works backwards (the translation finds the
// headword), and examples and synonyms are found. No index: the entries are read through once, a piece at a time.
#define FT_MAX 150
#define FT_CHUNK 32768
typedef struct { UInt32 at; UInt8 rank; char line[67]; } Hit;   // rank 0: a translation is exactly it, 1: has it, 2: elsewhere
static Hit *hits;
static char *ftBuf;
static UInt16 nhits, ftKeep;       // ftKeep: bytes of a cut entry at the start of the buffer
static UInt32 ftPos, ftRec, ftMore;
static UInt8 full;                 // 0 off, 1 reading, 2 done
static Boolean ftTail;             // the next string is an entry's key tail, not its text
static void ftStop(void) {
  full = 0; nhits = 0;
  if (ftBuf) { MemPtrFree(ftBuf); ftBuf = NULL; }
  if (hits) { MemPtrFree(hits); hits = NULL; }
}
static void ftStart(void) {
  ftStop();
  if (!open_ || !q[0]) return;
  hits = MemPtrNew(FT_MAX * sizeof(Hit)); ftBuf = MemPtrNew(FT_CHUNK + 1);
  if (!hits || !ftBuf) { ftStop(); StrCopy(message, "not enough memory to search the text"); return; }
  ftPos = ftRec = ftMore = 0; ftKeep = 0; ftTail = true; lpage = 0; full = 1;
}
static Boolean hasWord(const char *t, const char *w) {   // w as whole words of t (both folded)
  UInt16 n = StrLen(w);
  const char *p = t;
  while ((p = StrStr(p, w)) != NULL) {
    if ((p == t || p[-1] == ' ') && (p[n] == 0 || p[n] == ' ')) return true;
    p++;
  }
  return false;
}
// one line of an entry, part by part (between , ; . and brackets): 0 a part is the word, 1 a part has it, 9 neither
static UInt8 ftLine(const char *p, const char *e) {
  char key[DF_MAXKEY + 1];
  UInt8 best = 9;
  const char *a = p;
  for (;; p++) {
    if (p == e || *p == ',' || *p == ';' || *p == '.' || *p == '(' || *p == ')' || *p == '[' || *p == ']' || *p == '{' || *p == '}' || *p == '<' || *p == '>' || *p == '/') {
      if (p > a && dfFold(a, (int)(p - a), key)) {
        if (!StrCompareAscii(key, q)) return 0;
        if (hasWord(key, q)) best = 1;
      }
      if (p == e) return best;
      a = p + 1;
    }
  }
}
static void ftAdd(UInt32 at, UInt8 rank, const char *p, const char *e) {
  UInt16 i, n;
  if (nhits == FT_MAX) { ftMore++; if (hits[FT_MAX - 1].rank <= rank) return; nhits--; }
  for (i = nhits; i && hits[i - 1].rank > rank; i--) hits[i] = hits[i - 1];
  hits[i].at = at; hits[i].rank = rank;
  n = (UInt16)(e - p); if (n > sizeof(hits[i].line) - 1) n = sizeof(hits[i].line) - 1;
  MemMove(hits[i].line, p, n); hits[i].line[n] = 0;
  nhits++;
}
static void ftEntry(const char *t) {   // an entry's text: its best line
  const char *p = StrChr(t, '\n'), *e, *bp = NULL, *be = NULL;
  UInt8 best = 9;
  if (!p) return;
  for (p++; *p && best; p = *e ? e + 1 : e) {
    UInt8 r;
    for (e = p; *e && *e != '\n'; e++);
    if (*p != 'T' && *p != 'E' && *p != 'Y' && *p != 'N') continue;
    r = ftLine(p + 1, e);
    if (r < 9 && *p != 'T') r = 2;
    if (r < best) { best = r; bp = p + 1; be = e; }
  }
  if (bp) ftAdd(ftRec, best, bp, be);
}
static void ftStep(void) {   // the next piece; records are "key tail\0text\0"
  UInt32 got = 0, want = FT_CHUNK - ftKeep;
  char *p, *end, *z;
  if (full != 1) return;
  if (want > eSize - ftPos) want = eSize - ftPos;
  VFSFileSeek(fEnt, vfsOriginBeginning, ftPos);
  if (want) VFSFileRead(fEnt, want, ftBuf + ftKeep, &got);
  ftPos += got;
  end = ftBuf + ftKeep + got;
  for (p = ftBuf; p < end; p = z + 1) {
    for (z = p; z < end && *z; z++);
    if (z == end) break;
    if (!ftTail) { ftEntry(p); ftRec++; }
    ftTail = !ftTail;
  }
  ftKeep = p < end ? (UInt16)(end - p) : 0;
  if (ftKeep == FT_CHUNK) {   // an entry longer than a piece: its start is searched, the rest skipped, by the index
    ftBuf[FT_CHUNK] = 0;
    ftEntry(ftBuf);
    ftPos = recEnd(ftRec); ftRec++; ftTail = true; ftKeep = 0;
  }
  MemMove(ftBuf, p, ftKeep);
  if (!got || ftPos >= eSize) { full = 2; MemPtrFree(ftBuf); ftBuf = NULL; }
}
static void narrow(void) {   // the list for what was typed
  ftStop();
  char s[DF_MAXKEY + 2];
  UInt32 at;
  dfFoldZ(typed, q);
  lpage = 0; showing[0] = 0;
  if (!open_ || !q[0]) { lo = hi = 0; return; }
  lo = lowerB(q); hi = prefixEnd(q);
  if (hi > lo) return;
  if (lemma(q, s) && exact(s, &at)) { StrCopy(showing, s); lo = at; hi = prefixEnd(s); }
}
static Boolean readTyped(void) {
  const char *t = FldGetTextPtr(qfield());
  char n[DF_MAXKEY + 1];
  StrNCopy(n, t ? t : "", DF_MAXKEY); n[DF_MAXKEY] = 0;
  if (!StrCompare(n, typed)) return false;
  StrCopy(typed, n);
  return true;
}
static void setField(const char *s) {
  FieldType *f = qfield();
  if (FldGetTextLength(f)) FldDelete(f, 0, FldGetTextLength(f));
  if (s[0]) FldInsert(f, s, StrLen(s));
}
static void fieldShown(Boolean on) {
  FormType *frm = FrmGetActiveForm();
  UInt16 i = FrmGetObjectIndex(frm, QueryField);
  if (on) FrmShowObject(frm, i); else { FrmSetFocus(frm, noFocus); FrmHideObject(frm, i); }
}
static void type(void) {   // the field has the keys and the keyboard comes up
  FormType *frm = FrmGetActiveForm();
  FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField));
  PINSetInputAreaState(pinInputAreaOpen);
  kbdOpen = true; openSoon = 4;
}
static void closeKeyboard(void) { openSoon = 0; if (kbdOpen) PINSetInputAreaState(pinInputAreaClosed); kbdOpen = false; }
static UInt16 perList(void) { Int16 n = (H - KT_BAR_H - 24 - (KTITLE + 96)) / ROWH; return n > 1 ? (UInt16)n : 1; }
static void pairRow(Coord y) {   // the dictionary in use: "English -> German", the arrow drawn, and "change"
  const char *nm = curPack >= 0 ? packs[curPack].name : "No dictionary yet";
  char a[48];
  const char *arrow = StrStr(nm, "->");
  Coord x = KT_MARGIN;
  kAdd(B_PAIR, "", 0, y, W, 36);
  if (arrow) {
    UInt16 n = (UInt16)(arrow - nm);
    while (n && nm[n - 1] == ' ') n--;
    MemMove(a, nm, n); a[n] = 0;
    kText(a, x, y + 9, boldFont, false); x += kTextW(a, boldFont) + 8;
    kFill(x, y + 17, 18, 2, true); kFill(x + 12, y + 13, 2, 10, true); kFill(x + 14, y + 15, 2, 6, true); kFill(x + 16, y + 16, 2, 4, true);
    x += 26;
    arrow += 2; while (*arrow == ' ') arrow++;
    kText(arrow, x, y + 9, boldFont, false);
  } else kText(nm, x, y + 9, boldFont, false);
  triangle(W - KT_MARGIN - 60 - 14, y + 18);
  kText("change", W - KT_MARGIN - kTextW("change", stdFont), y + 9, stdFont, false);
}
static void drawLook(void) {
  Coord y = KTITLE + 4, by;
  UInt16 per = perList(), i, pages;
  KButton *b;
  pairRow(y);
  y += 40;
  b = kAdd(B_QUERY, "", KT_MARGIN, y, W - 2 * KT_MARGIN, 44); kDrawButton(b, stdFont);
  { FormType *frm = FrmGetActiveForm();
    RectangleType r;
    RctSetRectangle(&r, 24, y + 9, W - 48, 28);
    FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, QueryField), &r);
    fieldShown(true);
    FldDrawField(qfield()); }
  y += 52;
  { UInt32 n = full ? nhits : hi - lo; pages = n && (full || hi > lo) ? (UInt16)((n + per - 1) / per) : 1; }
  if (lpage >= pages) lpage = pages - 1;
  if (full) {
    if (full == 2 && !nhits) kText("Not found in any entry.", KT_MARGIN, y + 10, boldFont, false);
  } else if (curPack < 0) {
    kText("No dictionary on this Kindle yet.", KT_MARGIN, y + 10, boldFont, false);
    kText("Dictionaries, in the list at the top right,", KT_MARGIN, y + 34, stdFont, false);
    kText("gets one over Wi-Fi.", KT_MARGIN, y + 54, stdFont, false);
  } else if (!q[0]) {
    kText("Type a word: the list follows every letter.", KT_MARGIN, y + 10, stdFont, false);
  } else if (hi == lo) {
    kText("No word starts like this.", KT_MARGIN, y + 10, boldFont, false);
    kText("All text looks inside the entries too.", KT_MARGIN, y + 34, stdFont, false);
  }
  for (i = 0; i < per && (full ? (UInt32)lpage * per + i < nhits : lo + (UInt32)lpage * per + i < hi); i++) {
    UInt32 at = full ? hits[(UInt32)lpage * per + i].at : lo + (UInt32)lpage * per + i;
    char d[72], g[80];
    Coord dw;
    rowText(at, d, sizeof(d), g, sizeof(g));
    if (full) { Hit *h = &hits[(UInt32)lpage * per + i]; toShow(h->line, StrLen(h->line), g, sizeof(g)); }   // the line it was found in
    by = y + i * ROWH;
    kAdd((UInt16)(B_ROW + i), "", 0, by, W, ROWH);
    fitted(d, KT_MARGIN, by + 13, W * 6 / 10, boldFont, false);
    dw = kTextW(d, boldFont); if (dw > W * 6 / 10) dw = W * 6 / 10;
    if (g[0]) fitted(g, W - KT_MARGIN, by + 14, W - 2 * KT_MARGIN - dw - 16, stdFont, true);
    dotted(by + ROWH - 2);
  }
  { char st[96];
    if (message[0]) StrCopy(st, message);
    else if (full == 1) StrPrintF(st, "reading the entries\x85 %lu%%, %u found", ftPos / (eSize / 100 + 1), nhits);
    else if (full == 2) StrPrintF(st, ftMore ? "in all text: the best %u" : "in all text: %u", nhits);
    else if (showing[0]) StrPrintF(st, "showing: %s", showing);
    else if (q[0] && hi > lo) StrPrintF(st, "%lu words", hi - lo);
    else st[0] = 0;
    if (st[0]) fitted(st, KT_MARGIN, H - KT_BAR_H - 22, W - 2 * KT_MARGIN, stdFont, false); }
  bar();
  button(B_DONE, "Done", 6, 70, false);
  button(B_HIST, "History", 84, 90, false);
  if (curPack >= 0 && q[0]) button(B_FULL, full == 1 ? "Stop" : "All text", 182, 90, false);
  pager(lpage, pages);
}

// ------------------------------------------------------------------ an entry
typedef struct { const char *s; UInt16 len; UInt8 font, num; Coord x, gap; } Line;   // num: the sense number drawn in front
static Line *lines;
static UInt16 nlines, epage, epages, *estart;
static char *etext;                 // the entry as shown: pieces, each ended by 0
static UInt32 eAt;                  // its index
static char eHead[72], ePron[48], eWord[72];   // the headword shown (eWord: as in the pack, UTF-8)
static Boolean eKept;
static Int16 eWiki = -1;            // the Wiki app's kept article of that word
static char fromSource[24], fromSentence[200];   // where the lookup came from (another app), for the word list
static FontID lineFont(UInt8 f) { return f == 2 ? largeFont : f == 1 ? boldFont : stdFont; }
static Coord lineH(UInt8 f) { FontID o = FntSetFont(lineFont(f)); Coord h = FntLineHeight(); FntSetFont(o); return h; }
static UInt8 pendingNum;   // a sense number for the next piece's first line
static void addPiece(const char *s, UInt8 font, Coord x, Coord gap) {
  FontID o = FntSetFont(lineFont(font));
  Boolean firstLine = true;
  while (*s && nlines < MAXLINES) {
    UInt16 n = FntWordWrap(s, W - x - KT_MARGIN), len;
    if (!n) n = 1;
    for (len = n; len && (s[len - 1] == ' ' || s[len - 1] == '\n'); len--) ;
    lines[nlines].s = s; lines[nlines].len = len; lines[nlines].font = font; lines[nlines].x = x; lines[nlines].gap = firstLine ? gap : 0;
    lines[nlines].num = firstLine ? pendingNum : 0;
    nlines++; firstLine = false; pendingNum = 0;
    s += n;
    while (*s == ' ') s++;
  }
  FntSetFont(o);
}
static Coord entryTop(void) { return KTITLE + 8 + 30 + (ePron[0] ? 22 : 0) + (message[0] ? 22 : 0) + 6; }
static Coord entryBottom(void) { return H - KT_BAR_H - KT_ROW - 4; }
static void paginate(void) {
  Coord y = 0, room = entryBottom() - entryTop();
  UInt16 i;
  epages = 1; estart[0] = 0;
  for (i = 0; i < nlines; i++) {
    Coord h = lineH(lines[i].font) + lines[i].gap;
    if (y + h > room && i && epages < 200) { estart[epages++] = i; y = 0; h -= lines[i].gap; }
    y += h;
  }
  if (epage >= epages) epage = epages - 1;
}
static Boolean inWords(const char *w) {   // the word list has this word (field 1 of a line)
  char *t = readMax(BASE "/words", 200000, NULL), f[72];
  const char *p;
  Boolean is = false;
  if (!t) return false;
  for (p = t; *p && !is; p = nextLine(p)) if (!StrCompare(field(p, 0, f, sizeof(f)), w)) is = true;
  MemPtrFree(t);
  return is;
}
static void wordsRemove(const char *w) {
  UInt32 len;
  char *t = readMax(BASE "/words", 200000, &len), f[72], *o, *out;
  const char *p;
  if (!t) return;
  out = o = MemPtrNew(len + 1);
  if (out) {
    for (p = t; *p; ) {
      const char *e = nextLine(p);
      if (StrCompare(field(p, 0, f, sizeof(f)), w)) { MemMove(o, p, e - p); o += e - p; }
      p = e;
    }
    kWriteFile(BASE, BASE "/words", out, (UInt32)(o - out));
    MemPtrFree(out);
  }
  MemPtrFree(t);
}
static void historyPush(const char *id, const char *w) {
  UInt32 len;
  char *t = readMax(BASE "/history", 20000, &len), line[112], f1[40], f2[80], *out, *o;
  const char *p;
  UInt16 n = 1;
  StrPrintF(line, "%s|%s\n", id, w);
  out = o = MemPtrNew(StrLen(line) + len + 2);
  if (!out) { if (t) MemPtrFree(t); return; }
  StrCopy(o, line); o += StrLen(line);
  for (p = t; p && *p && n < MAXHIST; ) {
    const char *e = nextLine(p);
    field(p, 0, f1, sizeof(f1)); field(p, 1, f2, sizeof(f2));
    if (f2[0] && (StrCompare(f1, id) || StrCompare(f2, w))) { MemMove(o, p, e - p); o += e - p; if (o[-1] != '\n') *o++ = '\n'; n++; }
    p = e;
  }
  kWriteFile(BASE, BASE "/history", out, (UInt32)(o - out));
  MemPtrFree(out);
  if (t) MemPtrFree(t);
}
static Int16 wikiArticle(const char *w) {   // the number of a kept Wikipedia article titled like the word, or -1
  char *t = readMax("/PALM/Wiki/list", 16000, NULL), wk[DF_MAXKEY + 1], tk[DF_MAXKEY + 1];
  const char *p;
  Int16 n = -1;
  if (!t) return -1;
  dfFoldZ(w, wk);
  for (p = t; *p && n < 0; p = nextLine(p)) {
    const char *a = StrChr(p, '\t'), *b = a ? StrChr(a + 1, '\t') : NULL, *c = b ? StrChr(b + 1, '\t') : NULL, *e = StrChr(p, '\n');
    if (!c || (e && c > e)) continue;
    if (StrNCompare(a + 1, "wikipedia", 9)) continue;
    dfFold(c + 1, (Int16)((e ? e : c + StrLen(c)) - c - 1), tk);
    if (!StrCompare(tk, wk)) n = (Int16)StrAToI(p);
  }
  MemPtrFree(t);
  return n;
}
// the entry i, read and laid out: pieces in etext, wrapped into lines
#define ERESERVE 480   // one '=' line adds at most 6 + 1 + 139 + 1 + 199 + 1 + 47 + 1 = 395, others a prefix of 10 + 1
static void openEntry(UInt32 i, Boolean log) {
  UInt32 o, e, got = 0, len;
  char *raw, *p, *w, pron[48] = "", topPron[48] = "";
  UInt16 sense = 0, nsenses = 0;
  UInt32 ecap;   // etext's size; ERESERVE: what one line can add at most ('=': number, 140, 200, pron, spaces; others: a prefix)
  Boolean cut = false;
  Coord gapNext = 0;
  if (!open_ || i >= nIdx) return;
  o = recAt(i, NULL); e = recEnd(i);
  len = e > o ? e - o : 0;
  if (len > MAXREC) len = MAXREC;
  if ((raw = MemPtrNew(len + 1)) == NULL) return;
  VFSFileSeek(fEnt, vfsOriginBeginning, o);
  VFSFileRead(fEnt, len, raw, &got);
  raw[got] = 0;
  if (etext) MemPtrFree(etext);
  ecap = (UInt32)got * 2 + 400 + ERESERVE;   // pieces grow a little (numbers, "Note: "); the reserve keeps the last line's room
  etext = MemPtrNew(ecap);
  if (!etext) { MemPtrFree(raw); return; }
  w = etext; nlines = 0; eAt = i; epage = 0; pendingNum = 0;
  p = raw + StrLen(raw);
  if (p < raw + got) p++;   // after the key's tail (a damaged entry may have no end of its own)
  { char *nl = StrChr(p, '\n'), k[DF_MAXKEY + 2];
    if (nl && nl > p) { UInt16 n = (UInt16)(nl - p); if (n > sizeof(eWord) - 1) n = sizeof(eWord) - 1; MemMove(eWord, p, n); eWord[n] = 0; }
    else { keyAt(i, k); StrNCopy(eWord, k, sizeof(eWord) - 1); eWord[sizeof(eWord) - 1] = 0; }
    p = nl ? nl + 1 : p + StrLen(p); }
  toShow(eWord, StrLen(eWord), eHead, sizeof(eHead));
  { const char *q2; for (q2 = p; *q2; q2 = nextLine(q2)) if (*q2 == '=') nsenses++; }
  while (*p) {
    char *nl = StrChr(p, '\n'), c = *p;
    if (ecap - (UInt32)(w - etext) < ERESERVE) { cut = true; break; }   // no room for one more line: the rest is cut (each sense line repeats its pron)
    if (nl) *nl = 0;
    p++;
    if (c == '=') {   // headword<TAB>pron<TAB>rest
      char *t1 = StrChr(p, '\t'), *t2 = t1 ? StrChr(t1 + 1, '\t') : NULL, num[8], *start = w;
      if (t1) *t1 = 0;
      if (t2) *t2 = 0;
      sense++;
      if (t1) {
        if (t1[1] == '-' && t1[2] == 0) pron[0] = 0;
        else if (t1[1]) toShow(t1 + 1, StrLen(t1 + 1), pron, sizeof(pron));
        if (sense == 1) StrCopy(topPron, pron);
      }
      if (nsenses > 1) { StrPrintF(num, "%u.", sense); StrCopy(w, num); w += StrLen(w); }
      if (*p) { if (w > start) *w++ = ' '; w += toShow(p, StrLen(p), w, 140); }
      if (t2 && t2[1]) { if (w > start) *w++ = ' '; w += toShow(t2 + 1, StrLen(t2 + 1), w, 200); }
      if (sense > 1 && pron[0] && StrCompare(pron, topPron)) { if (w > start) *w++ = ' '; StrCopy(w, pron); w += StrLen(w); }
      *w = 0;
      if (nsenses > 1 && (UInt16)(w - start) == StrLen(num)) { w = start; *w = 0; pendingNum = (UInt8)(sense < 255 ? sense : 255); gapNext = sense > 1 ? 10 : 0; }   // only its number: in front of the translation
      else if (w > start) { addPiece(start, 1, KT_MARGIN, sense > 1 ? 10 : 0); w++; gapNext = 0; }
      else gapNext = sense > 1 ? 10 : 0;
    } else {
      char *start = w;
      UInt8 font = 0;
      Coord x = nsenses > 1 ? KT_MARGIN + 30 : KT_MARGIN;
      if (c == 'T') font = 1;
      else if (c == 'E') x += 14;
      else if (c == 'Y') { StrCopy(w, StrChr(p, ',') ? "Synonyms: " : "Synonym: "); w += StrLen(w); }
      else if (c == 'N') { StrCopy(w, "Note: "); w += StrLen(w); }
      else if (c == 'M') { StrPrintF(w, "%.12s more senses are not kept in this pack.", p); w += StrLen(w); p += StrLen(p); x = KT_MARGIN; }
      if (c != 'M') {
        UInt32 room = ecap - (UInt32)(w - etext) - ERESERVE / 2;   // >= ERESERVE / 2 - 10 here: the ellipsis keeps its room
        UInt16 k = toShow(p, StrLen(p), w, (UInt16)(room > 60000 ? 60000 : room));
        if (k + 8 >= room) cut = true;
        w += k;
      }
      *w = 0;
      if (w > start) { addPiece(start, font, x, gapNext ? gapNext : !nlines ? 0 : (c == 'T' ? 4 : 2)); w++; gapNext = 0; }
    }
    if (!nl) break;
    p = nl + 1;
  }
  if (cut) { StrCopy(w, "..."); addPiece(w, 0, KT_MARGIN, 2); }   // a pack entry longer than etext holds: cut, not overrun
  MemPtrFree(raw);
  StrCopy(ePron, topPron);
  paginate();
  eKept = inWords(eWord);
  eWiki = wikiArticle(eWord);
  view = V_ENTRY; popup = 0;
  if (log && curPack >= 0) historyPush(packs[curPack].id, eWord);
}
static void drawEntry(void) {
  Coord y = KTITLE + 8;
  UInt16 i, end = epage + 1 < epages ? estart[epage + 1] : nlines;
  KButton *b;
  fitted(eHead, KT_MARGIN, y, W - 2 * KT_MARGIN, largeBoldFont, false);
  y += 30;
  if (ePron[0]) { fitted(ePron, KT_MARGIN, y, W - 2 * KT_MARGIN, stdFont, false); y += 22; }
  if (message[0]) { fitted(message, KT_MARGIN, y, W - 2 * KT_MARGIN, boldFont, false); y += 22; }
  kFill(KT_MARGIN, y + 1, W - 2 * KT_MARGIN, 2, true);
  y = entryTop();
  for (i = estart[epage]; i < end; i++) {
    Line *l = &lines[i];
    FontID o;
    if (i > estart[epage]) y += l->gap;
    o = FntSetFont(lineFont(l->font));
    if (l->num) { char nb[8]; StrPrintF(nb, "%u.", l->num); FntSetFont(boldFont); WinDrawChars(nb, StrLen(nb), KT_MARGIN, y); FntSetFont(lineFont(l->font)); }
    WinDrawChars(l->s, l->len, l->x, y);
    y += FntLineHeight();
    FntSetFont(o);
  }
  kCheckRow(B_KEEP, "Keep in my word list", NULL, H - KT_BAR_H - KT_ROW, eKept);
  bar();
  button(B_BACK, "Back", 6, 64, false);
  b = button(B_WPREV, "\xAB", 76, 44, false); b->off = eAt == 0; kDrawButton(b, boldFont);
  b = button(B_WNEXT, "\xBB", 126, 44, false); b->off = eAt + 1 >= nIdx; kDrawButton(b, boldFont);
  if (eWiki >= 0) button(B_WIKI, "Wiki", 176, 62, false);
  pager(epage, epages);
}

// ------------------------------------------------------------------ History
static char *hist;
static const char *histAt[MAXHIST];
static UInt16 nhist, hpage;
static void loadHist(void) {
  const char *p;
  if (hist) MemPtrFree(hist);
  hist = readMax(BASE "/history", 20000, NULL);
  nhist = 0;
  for (p = hist; p && *p && nhist < MAXHIST; p = nextLine(p)) if (StrChr(p, '|')) histAt[nhist++] = p;
}
static const char *packName(const char *id) { UInt16 i; for (i = 0; i < npacks; i++) if (!StrCompare(packs[i].id, id)) return packs[i].name; return id; }
static UInt16 perRows(Coord top) { Int16 n = (H - KT_BAR_H - 24 - top) / ROWH; return n > 1 ? (UInt16)n : 1; }
static void drawHist(void) {
  Coord y = KTITLE + 4;
  UInt16 per = perRows(y), i, pages = nhist ? (nhist + per - 1) / per : 1;
  if (hpage >= pages) hpage = pages - 1;
  if (!nhist) { kText("Nothing looked up yet.", KT_MARGIN, y + 12, boldFont, false); kText("The last 50 words you open show here.", KT_MARGIN, y + 36, stdFont, false); }
  for (i = 0; i < per && hpage * per + i < nhist; i++) {
    const char *l = histAt[hpage * per + i];
    char id[32], w[80], s[80];
    Coord by = y + i * ROWH, ww;
    field(l, 0, id, sizeof(id)); field(l, 1, w, sizeof(w));
    toShow(w, StrLen(w), s, sizeof(s));
    kAdd((UInt16)(B_ROW + i), "", 0, by, W, ROWH);
    fitted(s, KT_MARGIN, by + 13, W * 6 / 10, boldFont, false);
    ww = kTextW(s, boldFont); if (ww > W * 6 / 10) ww = W * 6 / 10;
    fitted(packName(id), W - KT_MARGIN, by + 14, W - 2 * KT_MARGIN - ww - 16, stdFont, true);
    dotted(by + ROWH - 2);
  }
  statusLine();
  bar();
  button(B_DONE, "Done", 6, 70, false);
  if (nhist) button(B_CLEAR, "Clear", 84, 76, false);
  pager(hpage, pages);
}

// ------------------------------------------------------------------ Dictionaries
// dictlist (from dict.sh): "id|Name|bytes|state|licence", state new, have, update or local
typedef struct { char id[32], name[48], lic[48]; UInt32 bytes; UInt8 state; Int16 pack; } Row;   // state 0 new, 1 on the Kindle
static Row rows[MAXDICTS * 2];
static UInt16 nrows, dpage, detail;
static char status[96];
static UInt32 asked;                // when a request went out (seconds), 0: none
static Boolean removeArmed;
static char *licText;
static UInt16 lpg, lpgs, lstart[60];
static void request(const char *line) {   // appended: dict.sh takes the file whole
  appendLine(BASE "/req", line);
  asked = TimGetSeconds();
  if (!asked) asked = 1;
}
static void readStatus(void) {
  char *t = readMax(BASE "/status", 200, NULL), *p;
  status[0] = 0;
  if (!t) return;
  for (p = t; *p && *p != '\n' && *p != '\r'; p++) ;
  *p = 0;
  StrNCopy(status, t, sizeof(status) - 1); status[sizeof(status) - 1] = 0;
  MemPtrFree(t);
}
static Boolean busy(void) { return !StrNCompare(status, "busy", 4); }
static void loadRows(void) {
  char *t = readMax(BASE "/dictlist", 8000, NULL);
  const char *p;
  UInt16 i;
  nrows = 0;
  scanPacks();
  for (p = t; p && *p && nrows < MAXDICTS * 2; p = nextLine(p)) {
    Row *r = &rows[nrows];
    char b[16], st[12];
    if (*p == '#' || !StrChr(p, '|')) continue;
    field(p, 0, r->id, sizeof(r->id)); field(p, 1, r->name, sizeof(r->name)); field(p, 2, b, sizeof(b));
    field(p, 3, st, sizeof(st)); field(p, 4, r->lic, sizeof(r->lic));
    r->bytes = StrAToI(b); r->pack = -1;
    for (i = 0; i < npacks; i++) if (!StrCompare(packs[i].id, r->id)) r->pack = (Int16)i;
    r->state = r->pack >= 0;
    if (r->pack >= 0) { r->bytes = packs[r->pack].bytes; if (packs[r->pack].lic[0]) StrCopy(r->lic, packs[r->pack].lic); }
    nrows++;
  }
  if (t) MemPtrFree(t);
  for (i = 0; i < npacks && nrows < MAXDICTS * 2; i++) {   // installed, not in the list (yet)
    UInt16 k;
    for (k = 0; k < nrows; k++) if (!StrCompare(rows[k].id, packs[i].id)) break;
    if (k < nrows) continue;
    StrCopy(rows[nrows].id, packs[i].id); StrCopy(rows[nrows].name, packs[i].name); StrCopy(rows[nrows].lic, packs[i].lic);
    rows[nrows].bytes = packs[i].bytes; rows[nrows].state = 1; rows[nrows].pack = (Int16)i;
    nrows++;
  }
}
static void mb(UInt32 b, char *out) {   // "52 MB", "640 KB"
  if (b >= 10UL * 1048576) StrPrintF(out, "%lu MB", (b + 524288) / 1048576);
  else if (b >= 1048576) StrPrintF(out, "%lu.%lu MB", b / 1048576, (b % 1048576) * 10 / 1048576);
  else StrPrintF(out, "%lu KB", (b + 1023) / 1024);
}
static void busyText(char *out) {   // the status in words
  char id[32], pct[8], kind[8];
  const char *s = status;
  out[0] = 0;
  if (!StrNCompare(s, "busy list", 9)) { StrCopy(out, "Fetching the list..."); return; }
  if (!StrNCompare(s, "busy get ", 9)) {
    UInt16 i;
    const char *nm;
    s += 9;
    for (i = 0; *s && *s != ' ' && i < sizeof(id) - 1; ) id[i++] = *s++;
    id[i] = 0; while (*s == ' ') s++;
    for (i = 0; *s && *s != ' ' && i < sizeof(pct) - 1; ) pct[i++] = *s++;
    pct[i] = 0; while (*s == ' ') s++;
    StrNCopy(kind, s, sizeof(kind) - 1); kind[sizeof(kind) - 1] = 0;
    nm = id;
    for (i = 0; i < nrows; i++) if (!StrCompare(rows[i].id, id)) nm = rows[i].name;
    StrPrintF(out, "%s %s... %s%%", kind[0] == 'b' ? "Building" : "Getting", nm, pct);
    return;
  }
  if (!StrNCompare(s, "ok ", 3)) { StrNCopy(out, s + 3, 90); out[90] = 0; return; }
  if (!StrNCompare(s, "error", 5)) { StrNCopy(out, kStatusText(s), 90); out[90] = 0; return; }
}
static void drawDicts(void) {
  Coord y = KTITLE + 4;
  UInt16 per = (UInt16)((H - KT_BAR_H - 24 - (y + 48)) / KT_ROW_RICH), i, pages;
  char t[100];
  if (per < 1) per = 1;
  pages = nrows ? (nrows + per - 1) / per : 1;
  if (dpage >= pages) dpage = pages - 1;
  kText("Downloads only over Wi-Fi. The Kindle builds", KT_MARGIN, y + 2, stdFont, false);
  kText("each dictionary itself from FreeDict's files.", KT_MARGIN, y + 22, stdFont, false);
  y += 48;
  if (!nrows) kText(busy() ? "Fetching the list..." : "Tap Refresh to fetch the list.", KT_MARGIN, y + 12, boldFont, false);
  for (i = 0; i < per && dpage * per + i < nrows; i++) {
    Row *r = &rows[dpage * per + i];
    Coord by = y + i * KT_ROW_RICH;
    char sz[16];
    kAdd((UInt16)(B_ROW + dpage * per + i), "", 0, by, W, KT_ROW_RICH);
    fitted(r->name, KT_MARGIN, by + 8, W - 2 * KT_MARGIN - 130, boldFont, false);
    if (r->state) kText("on the Kindle", W - KT_MARGIN - kTextW("on the Kindle", boldFont), by + 8, boldFont, false);
    else { KButton *b = kAdd((UInt16)(B_PICK + dpage * per + i), "Get", W - KT_MARGIN - 70, by + 12, 70, KT_BUTTON_H); kDrawButton(b, boldFont); }
    if (r->bytes) mb(r->bytes, sz); else StrCopy(sz, "size unknown");
    StrPrintF(t, "%s%s \x95 %s", r->state ? "" : "download ", sz, r->lic[0] ? r->lic : "licence: see its page");
    fitted(t, KT_MARGIN, by + 32, W - 2 * KT_MARGIN - (r->state ? 0 : 84), stdFont, false);
    dotted(by + KT_ROW_RICH - 2);
  }
  busyText(t);
  if (t[0]) { StrNCopy(message, t, sizeof(message) - 1); message[sizeof(message) - 1] = 0; }
  statusLine();
  bar();
  button(B_DONE, "Done", 6, 70, false);
  if (busy()) button(B_STOP, "Stop", 84, 70, true);
  else button(B_REFRESH, "Refresh", 84, 90, false);
  pager(dpage, pages);
}
// a dictionary's own page: what happens on Get, or (on the Kindle) its licence, Use and Remove
static void licPaginate(void) {
  const char *p = licText;
  Coord y = 0, room = H - KT_BAR_H - 24 - (KTITLE + 4 + 3 * 24 + 40 + 10), lh;
  FontID o = FntSetFont(stdFont);
  lh = FntLineHeight();
  lpgs = 1; lstart[0] = 0; lpg = 0;
  while (p && *p && lpgs < 60) {
    UInt16 n = FntWordWrap(p, W - 2 * KT_MARGIN);
    if (!n) n = 1;
    if (y + lh > room) { lstart[lpgs++] = (UInt16)(p - licText); y = 0; }
    y += lh; p += n;
  }
  FntSetFont(o);
}
static void openDetail(UInt16 i) {
  char path[80], *raw;
  UInt32 len;
  detail = i; view = V_DETAIL; removeArmed = false; message[0] = 0;
  if (licText) { MemPtrFree(licText); licText = NULL; }
  if (rows[i].state) {
    StrPrintF(path, BASE "/%s/licence", rows[i].id);
    if ((raw = readMax(path, 30000, &len)) != NULL) {
      if ((licText = MemPtrNew(len + 1)) != NULL) toShow(raw, (UInt16)(len > 30000 ? 30000 : len), licText, (UInt16)(len + 1));
      MemPtrFree(raw);
    }
  }
  licPaginate();
}
static void drawDetail(void) {
  Row *r = &rows[detail];
  Coord y = KTITLE + 4;
  char t[100], sz[16];
  fitted(r->name, KT_MARGIN, y, W - 2 * KT_MARGIN, boldFont, false); y += 24;
  if (r->bytes) mb(r->bytes, sz); else StrCopy(sz, "size unknown");
  if (r->state) {
    UInt16 end, n;
    const char *p;
    StrPrintF(t, "On the Kindle: %s, %lu headwords", sz, r->pack >= 0 ? packs[r->pack].heads : 0);
    kText(t, KT_MARGIN, y, stdFont, false); y += 24;
    StrPrintF(t, "Licence: %s", r->lic[0] ? r->lic : "as below");
    fitted(t, KT_MARGIN, y, W - 2 * KT_MARGIN, stdFont, false); y += 28;
    { KButton *b = kAdd(B_USE, curPack == r->pack ? "In use" : "Use", KT_MARGIN, y, 90, KT_BUTTON_H);   // its own row: the bar keeps the pager
      b->inv = curPack != r->pack; b->off = curPack == r->pack; kDrawButton(b, boldFont);
      b = kAdd(B_REMOVE, removeArmed ? "Remove!" : "Remove", KT_MARGIN + 100, y, 110, KT_BUTTON_H);
      b->inv = removeArmed; kDrawButton(b, boldFont); }
    y += 40;
    kFill(KT_MARGIN, y + 2, W - 2 * KT_MARGIN, 2, true); y += 10;
    if (licText) {
      FontID o = FntSetFont(stdFont);
      end = lpg + 1 < lpgs ? lstart[lpg + 1] : StrLen(licText);
      for (p = licText + lstart[lpg]; *p && p < licText + end; p += n) {
        UInt16 len;
        n = FntWordWrap(p, W - 2 * KT_MARGIN); if (!n) n = 1;
        for (len = n; len && (p[len - 1] == '\n' || p[len - 1] == ' ' || p[len - 1] == '\r'); len--) ;
        WinDrawChars(p, len, KT_MARGIN, y); y += FntLineHeight();
      }
      FntSetFont(o);
    }
  } else {
    StrPrintF(t, "Download: %s, over Wi-Fi only", sz); kText(t, KT_MARGIN, y, stdFont, false); y += 24;
    if (!r->lic[0] || !StrNCompare(r->lic, "not tried", 9)) StrCopy(t, "Licence: in its own info, shown once installed");   // the catalog knows none
    else StrPrintF(t, "Licence: %s", r->lic);
    fitted(t, KT_MARGIN, y, W - 2 * KT_MARGIN, stdFont, false); y += 24;
    if (!StrNCompare(r->lic, "not tried", 9)) { kText("Not tried yet on a Kindle.", KT_MARGIN, y, stdFont, false); y += 24; }
    y += 10;
    kText("Get downloads FreeDict's dictd files and makes", KT_MARGIN, y, stdFont, false); y += 22;
    kText("them into a pack on this Kindle: a few minutes.", KT_MARGIN, y, stdFont, false); y += 22;
    kText("The download is not kept. The dictionary's", KT_MARGIN, y, stdFont, false); y += 22;
    kText("licence and copyright stay with the pack.", KT_MARGIN, y, stdFont, false);
  }
  busyText(t);
  if (t[0]) { StrNCopy(message, t, sizeof(message) - 1); message[sizeof(message) - 1] = 0; }
  statusLine();
  bar();
  button(B_BACK, "Back", 6, 64, false);
  if (r->state) {
    pager(lpg, lpgs);
  } else if (busy()) button(B_STOP, "Stop", 78, 70, true);
  else button(B_GET, "Get", 78, 70, true);
}

// ------------------------------------------------------------------ the screen
static void drawPopup(void) {
  UInt16 i, n = popup == 1 ? 3 : npacks;
  Coord w = popup == 1 ? 200 : W - 2 * KT_MARGIN, x = popup == 1 ? W - w - 6 : KT_MARGIN, y = popup == 1 ? KTITLE : KTITLE + 40, h = KT_ROW;
  kClear();
  kFill(x - 2, y - 2, w + 4, n * h + 4, true);
  kFill(x, y, w, n * h, false);
  for (i = 0; i < n; i++) {
    Boolean on = popup == 1 ? (i == 0 ? view == V_LOOK || view == V_ENTRY : i == 1 ? view == V_HIST : view == V_DICTS || view == V_DETAIL) : (Int16)i == curPack;
    const char *t = popup == 1 ? viewName[i] : packs[i].name;
    kAdd((UInt16)((popup == 1 ? B_ITEM : B_PICK) + i), t, x, y + i * h, w, h);
    if (on) kFill(x + 2, y + i * h + 2, w - 4, h - 4, true);
    if (on) kText(t, x + 14, y + i * h + 14, boldFont, true); else fitted(t, x + 14, y + i * h + 14, w - 28, boldFont, false);
  }
}
static void draw(void) {
  const char *vn = viewName[view == V_HIST ? 1 : view == V_DICTS || view == V_DETAIL ? 2 : 0];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Dict", NULL);
  { Coord tw = kTextW(vn, boldFont) + 60, x = W - tw - 8;   // the view, a drop-down (as System's): the text centred, the triangle right
    KButton *b = kAdd(B_TRIGGER, vn, x, 4, tw, 26);
    kDrawButton(b, boldFont);
    triangle(W - 28, 16); }
  if (view != V_LOOK) fieldShown(false);
  if (view == V_LOOK) drawLook();
  else if (view == V_ENTRY) drawEntry();
  else if (view == V_HIST) drawHist();
  else if (view == V_DICTS) drawDicts();
  else drawDetail();
  if (popup) drawPopup();
}

// ------------------------------------------------------------------ taps
static void goView(UInt8 v) {
  popup = 0; message[0] = 0;
  if (v != V_LOOK) closeKeyboard();
  if (v == V_HIST) { loadHist(); hpage = 0; }
  if (v == V_DICTS) { readStatus(); loadRows(); if (!nrows && !busy()) { request("list"); StrCopy(status, "busy list"); } }
  view = v;
}
static Boolean useId(const char *id) {   // that pack, if it is on the Kindle
  UInt16 i;
  if (curPack >= 0 && !StrCompare(packs[curPack].id, id)) return true;
  for (i = 0; i < npacks; i++) if (!StrCompare(packs[i].id, id)) return packOpen((Int16)i);
  return false;
}
static void openWiki(void) {   // the kept article in the Wiki app (as Offgrid's Library does it)
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  char s[24];
  if (eWiki < 0) return;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kwik', true, &card, &id) != errNone) { StrCopy(message, "The Wiki app is not on this Kindle."); return; }
  StrPrintF(s, "art\t%d\n", eWiki);
  kWriteFile("/PALM/Wiki", "/PALM/Wiki/open", s, StrLen(s));
  closeKeyboard();
  SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static void keep(KButton *b) {
  char line[340], src[24], w[72], sen[200];
  eKept = !eKept;
  kCheckSet(b, eKept);
  if (eKept) {
    StrCopy(src, fromSource[0] ? fromSource : "Dict");
    StrCopy(w, eWord); StrCopy(sen, fromSentence);
    clean(w); clean(src); clean(sen);
    StrPrintF(line, "%s|%s|%s", w, src, sen);
    appendLine(BASE "/words", line);
  } else wordsRemove(eWord);
}
static Boolean tap(Coord x, Coord y) {   // true: the app ends
  KButton *b = kHit(x, y);
  if (popup) {
    UInt8 was = popup;
    popup = 0;
    if (b && was == 1 && b->id >= B_ITEM && b->id < B_ITEM + 3) goView(b->id == B_ITEM ? V_LOOK : b->id == B_ITEM + 1 ? V_HIST : V_DICTS);
    else if (b && was == 2 && b->id >= B_PICK && b->id < B_PICK + npacks) { packOpen((Int16)(b->id - B_PICK)); narrow(); }
    draw();
    return false;
  }
  if (!b) return false;
  message[0] = 0;
  switch (b->id) {
    case B_TRIGGER: popup = 1; closeKeyboard(); break;
    case B_PAIR: if (npacks > 1) { popup = 2; closeKeyboard(); } else goView(V_DICTS); break;
    case B_QUERY: type(); return false;
    case B_DONE: return true;
    case B_FULL:
      if (full) ftStop();
      else { closeKeyboard(); readTyped(); narrow(); message[0] = 0; ftStart(); }
      lpage = 0;
      break;
    case B_HIST: goView(V_HIST); break;
    case B_BACK: if (view == V_DETAIL) { goView(V_DICTS); } else { view = V_LOOK; } break;
    case B_PREV:
      if (view == V_LOOK && lpage) lpage--; else if (view == V_ENTRY && epage) epage--; else if (view == V_HIST && hpage) hpage--;
      else if (view == V_DICTS && dpage) dpage--; else if (view == V_DETAIL && lpg) lpg--;
      break;
    case B_NEXT:
      if (view == V_LOOK) lpage++; else if (view == V_ENTRY) { if (epage + 1 < epages) epage++; } else if (view == V_HIST) hpage++;
      else if (view == V_DICTS) dpage++; else if (view == V_DETAIL && lpg + 1 < lpgs) lpg++;
      break;
    case B_WPREV: if (eAt) { fromSource[0] = fromSentence[0] = 0; openEntry(eAt - 1, true); } break;
    case B_WNEXT: if (eAt + 1 < nIdx) { fromSource[0] = fromSentence[0] = 0; openEntry(eAt + 1, true); } break;
    case B_WIKI: openWiki(); break;
    case B_KEEP: keep(b); return false;
    case B_CLEAR: VFSFileDelete(vol, BASE "/history"); loadHist(); break;
    case B_REFRESH: request("list"); StrCopy(status, "busy list"); break;
    case B_STOP: request("stop"); break;
    case B_GET: { char l[48]; StrPrintF(l, "get %s", rows[detail].id); request(l); StrPrintF(status, "busy get %s 0", rows[detail].id); } break;
    case B_USE: if (rows[detail].pack >= 0) { packOpen(rows[detail].pack); narrow(); } break;
    case B_REMOVE: {
      char l[48];
      if (!removeArmed) { removeArmed = true; StrCopy(message, "Tap Remove! to delete it from the Kindle."); break; }
      if (rows[detail].pack == curPack) packClose(), curPack = -1;
      StrPrintF(l, "remove %s", rows[detail].id); request(l);
      StrCopy(message, "Removing...");
      goView(V_DICTS);
    } break;
    default:
      if (b->id >= B_ROW) {
        UInt16 k = b->id - B_ROW;
        if (view == V_LOOK && full) {   // a row of the text search
          UInt32 n = (UInt32)lpage * perList() + k;
          if (n < nhits) { fromSource[0] = fromSentence[0] = 0; openEntry(hits[n].at, true); }
          break;
        }
        if (view == V_LOOK) { closeKeyboard(); fromSource[0] = fromSentence[0] = 0; openEntry(lo + (UInt32)lpage * perList() + k, true); }
        else if (view == V_HIST && k + hpage * perRows(KTITLE + 4) < nhist) {
          char id[32], w[80], key[DF_MAXKEY + 1];
          const char *l = histAt[hpage * perRows(KTITLE + 4) + k];
          UInt32 at;
          field(l, 0, id, sizeof(id)); field(l, 1, w, sizeof(w));
          dfFoldZ(w, key);
          fromSource[0] = fromSentence[0] = 0;
          if (useId(id) && exact(key, &at)) openEntry(at, true); else StrCopy(message, "That dictionary is no longer on the Kindle.");
        } else if (view == V_DICTS && k < nrows) openDetail(k);
      } else if (b->id >= B_PICK && view == V_DICTS && b->id - B_PICK < nrows) openDetail(b->id - B_PICK);
  }
  draw();
  return false;
}

// a word another app asked for (PALM/Dict/lookup: "word|source|sentence"): its entry, or the nearest by the rules
static void lemmaMsg(const char *asked, const char *found) {   // the line under the pronunciation
  if (StrLen(asked) + StrLen(found) < 70) StrPrintF(message, "\"%s\" is not in it: showing %s", asked, found);
  else StrPrintF(message, "showing %s", found);
}
// a possessive ("shelter's", "shelter’s"): the key of the word without it. The fold drops apostrophes, so without
// this "shelter's" would be "shelters", the plural.
static Boolean possessive(const char *w, char *key) {
  UInt16 n = StrLen(w), cut = 0;
  char b[DF_MAXKEY + 1];
  if (n >= 3 && (w[n - 1] == 's' || w[n - 1] == 'S')) {
    if (w[n - 2] == '\'' || (UInt8)w[n - 2] == 0x92) cut = 2;
    else if (n >= 5 && (UInt8)w[n - 4] == 0xE2 && (UInt8)w[n - 3] == 0x80 && (UInt8)w[n - 2] == 0x99) cut = 4;
  }
  if (!cut || n - cut > DF_MAXKEY) return false;
  MemMove(b, w, n - cut); b[n - cut] = 0;
  dfFoldZ(b, key);
  return key[0] != 0;
}
static void wanted(void) {
  char *t = readMax(BASE "/lookup", 600, NULL), w[DF_MAXKEY + 1], k[DF_MAXKEY + 2], s[DF_MAXKEY + 2];
  UInt32 at;
  if (!t) return;
  VFSFileDelete(vol, BASE "/lookup");
  field(t, 0, w, sizeof(w)); field(t, 1, fromSource, sizeof(fromSource)); field(t, 2, fromSentence, sizeof(fromSentence));
  MemPtrFree(t);
  if (!w[0]) return;
  StrCopy(typed, w);
  dfFoldZ(w, k);
  view = V_LOOK;
  if (!open_) { StrCopy(message, "No dictionary on this Kindle yet."); return; }
  if (possessive(w, s) && exact(s, &at)) { openEntry(at, true); return; }
  if (exact(k, &at)) { openEntry(at, true); return; }
  if (lemma(k, s) && exact(s, &at)) { lemmaMsg(k, s); openEntry(at, true); return; }
  narrow();
  StrPrintF(message, "\"%s\" is not in this dictionary.", w);
}

static Boolean armed;
UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt32 it = vfsIteratorStart, pollAt = 0;
  UInt16 prev;
  Boolean first = true;
  char id[40], *t;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  { language_t *ul = LanguageInit(langUTF8); utf8 = false; if (ul) { LanguageSelect(ul); utf8 = true; } }
  lines = MemPtrNew(MAXLINES * sizeof(Line));
  estart = MemPtrNew(200 * sizeof(UInt16));
  if (!lines || !estart) return 0;
  scanPacks();
  id[0] = 0;
  if ((t = readMax(BASE "/current", 38, NULL)) != NULL) { field(t, 0, id, sizeof(id)); MemPtrFree(t); }
  if (!id[0] || !useId(id)) packOpen(npacks ? 0 : -1);
  view = V_LOOK; popup = 0; message[0] = 0; typed[0] = 0; q[0] = 0; lo = hi = 0;
  readStatus();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, full == 1 && view == V_LOOK ? 0 : typedAt || openSoon || hideSoon ? SysTicksPerSecond() / 4 : asked || busy() ? SysTicksPerSecond() : evtWaitForever);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) {
      if (e.eType == frmOpenEvent) FrmDrawForm(FrmGetActiveForm());
      if (first && e.eType == frmOpenEvent) {
        first = false;
        kScreen();   // the entry is measured in the screen's own coordinates
        wanted();
        if (view == V_LOOK) { setField(typed); readTyped(); narrow(); }
      }
      if (view == V_ENTRY) { kScreen(); paginate(); }
      draw();
      if (e.eType == frmOpenEvent && view == V_LOOK && !typed[0] && open_) type();
      continue;
    }
    // act when the pen lifts (closing the keyboard with the pen down crashes PumpkinOS)
    if (e.eType == penDownEvent) {
      if (!popup && view == V_ENTRY && !kHit(e.screenX, e.screenY)) {   // a swipe turns the page
        Int16 sw = kSwipe(e.screenX, e.screenY);
        if (sw > 0 && epage + 1 < epages) { epage++; draw(); } else if (sw < 0 && epage) { epage--; draw(); }
        continue;
      }
      armed = true;
      continue;
    }
    if (e.eType == penUpEvent && armed) {
      armed = false;
      if (tap(e.screenX, e.screenY)) break;
      continue;
    }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {
      WChar c = e.data.keyDown.chr;
      FormType *frm = FrmGetActiveForm();
      if (c == vchrPageUp || c == vchrPageDown) {
        Int16 d = c == vchrPageUp ? -1 : 1;
        if (view == V_ENTRY) { if (d < 0 ? epage > 0 : epage + 1 < epages) { epage += d; draw(); } }
        else if (view == V_LOOK) { if (d < 0 ? lpage > 0 : (UInt32)(lpage + 1) * perList() < (full ? nhits : hi - lo)) { lpage += d; draw(); } }
        continue;
      }
      if (view == V_LOOK && (c == '\n' || c == '\r')) {   // the word typed: its entry, or the nearest
        UInt32 at;
        char s[DF_MAXKEY + 2];
        readTyped(); narrow(); message[0] = 0;
        fromSource[0] = fromSentence[0] = 0;
        if (possessive(typed, s) && exact(s, &at)) { closeKeyboard(); openEntry(at, true); }
        else if (exact(q, &at)) { closeKeyboard(); openEntry(at, true); }
        else if (lemma(q, s) && exact(s, &at)) { closeKeyboard(); lemmaMsg(q, s); openEntry(at, true); }
        else if (hi > lo) { closeKeyboard(); openEntry(lo, true); }
        else if (q[0]) { closeKeyboard(); ftStart(); }   // no headword: look inside the entries
        draw();
        continue;
      }
      if (view == V_LOOK && FrmGetFocus(frm) == noFocus && ((c >= ' ' && c < 0x100) || c == '\b'))
        FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField));   // typing comes back to the field
      if (view != V_LOOK && c >= ' ' && c < 0x100) continue;
    }
    if (e.eType == nilEvent) {
      if (full == 1 && view == V_LOOK && !popup) {   // the text search: a piece between events; the screen every fifth
        UInt32 was = ftPos / (eSize / 5 + 1);
        ftStep();
        if (full == 2 || ftPos / (eSize / 5 + 1) != was) draw();
      }
      if (openSoon) { openSoon--; PINSetInputAreaState(pinInputAreaOpen); }
      if (hideSoon && !armed && !--hideSoon) { closeKeyboard(); draw(); }
      if (typedAt && TimGetTicks() - typedAt >= SysTicksPerSecond() * 3 / 10) { typedAt = 0; narrow(); message[0] = 0; draw(); }
      if ((asked || busy()) && TimGetSeconds() != pollAt) {
        char was[96];
        pollAt = TimGetSeconds();
        StrCopy(was, status);
        readStatus();
        if (!exists(BASE "/req") && StrCompare(was, status)) {
          Int16 keepPack = curPack;
          char cid[32];
          cid[0] = 0;
          if (keepPack >= 0) StrCopy(cid, packs[keepPack].id);
          asked = 0;
          loadRows();   // a pack came or went
          if (cid[0]) { if (!useId(cid)) packOpen(npacks ? 0 : -1); } else if (npacks) packOpen(0);
          if (view == V_DICTS || view == V_DETAIL) draw();
        } else if (view == V_DICTS || view == V_DETAIL) draw();
        if (asked && TimGetSeconds() - asked > 15 && exists(BASE "/req") && !busy()) { asked = 0; StrCopy(status, "error: dict.sh does not answer (needs the system update with Dict)"); if (view == V_DICTS || view == V_DETAIL) draw(); }
      }
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
    if (view == V_LOOK && readTyped()) { typedAt = TimGetTicks(); if (!typedAt) typedAt = 1; }
  }
  closeKeyboard();
  ftStop();
  packClose();
  if (etext) MemPtrFree(etext);
  if (hist) MemPtrFree(hist);
  if (licText) MemPtrFree(licText);
  MemPtrFree(lines); MemPtrFree(estart);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
