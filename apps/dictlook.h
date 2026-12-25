// dictlook.h: a word looked up in an installed Dict pack (PALM/Dict/<the one in use>), for apps other than Dict. The pack format is in
// docs/DICT.md; the key of a word is the one of apps/Dict/dictfold.h. Use: dlOpen(vol), then dlLookup() as often as needed, dlClose().
// Text comes out as Windows-1252 (what the Palm fonts draw): accents of Latin-1 stay, a few signs become ASCII, the rest "?".
#ifndef DICTLOOK_H
#define DICTLOOK_H
#include "../Dict/dictfold.h"

#define DL_PRE 12     // the key prefix the index keeps
#define DL_MAXREC 1800   // how much of an entry is read: enough for the first sense

static UInt16 dlVol;
static FileRef dlIdx, dlEnt;
static Boolean dlIsOpen;
static UInt32 dlN, dlSize;

static void dlClose(void) { if (dlIsOpen) { VFSFileClose(dlIdx); VFSFileClose(dlEnt); dlIsOpen = false; } }
static Boolean dlOpen(UInt16 vol) {   // the pack named in PALM/Dict/current
  char id[40], path[80];
  UInt8 h[16];
  UInt32 got = 0;
  FileRef f;
  dlClose();
  dlVol = vol;
  if (VFSFileOpen(vol, "/PALM/Dict/current", vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, sizeof(id) - 1, id, &got);
  VFSFileClose(f);
  id[got] = 0;
  { char *e = StrChr(id, '\n'); if (e) *e = 0; }
  if (!id[0]) return false;
  StrPrintF(path, "/PALM/Dict/%s/index", id);
  if (VFSFileOpen(vol, path, vfsModeRead, &dlIdx) != errNone) return false;
  StrPrintF(path, "/PALM/Dict/%s/entries", id);
  if (VFSFileOpen(vol, path, vfsModeRead, &dlEnt) != errNone) { VFSFileClose(dlIdx); return false; }
  got = 0;
  VFSFileRead(dlIdx, 16, h, &got);
  if (got != 16 || MemCmp(h, "KDI1", 4)) { VFSFileClose(dlIdx); VFSFileClose(dlEnt); return false; }
  dlN = h[4] | (UInt32)h[5] << 8 | (UInt32)h[6] << 16 | (UInt32)h[7] << 24;
  dlSize = h[12] | (UInt32)h[13] << 8 | (UInt32)h[14] << 16 | (UInt32)h[15] << 24;
  dlIsOpen = true;
  return true;
}
static UInt32 dlRecAt(UInt32 i, char *pre) {   // the entry's offset; pre: the 12 key bytes of the index
  UInt8 r[16];
  UInt32 got = 0;
  VFSFileSeek(dlIdx, vfsOriginBeginning, 16 + i * 16);
  VFSFileRead(dlIdx, 16, r, &got);
  if (pre) { MemMove(pre, r, DL_PRE); pre[DL_PRE] = 0; }
  return r[DL_PRE] | (UInt32)r[DL_PRE + 1] << 8 | (UInt32)r[DL_PRE + 2] << 16 | (UInt32)r[DL_PRE + 3] << 24;
}
static UInt32 dlRecEnd(UInt32 i) { return i + 1 < dlN ? dlRecAt(i + 1, NULL) : dlSize; }
static void dlKeyAt(UInt32 i, char *k) {
  char pre[DL_PRE + 1], t[DF_MAXKEY + 2];
  UInt32 o = dlRecAt(i, pre), got = 0;
  StrCopy(k, pre);
  if (StrLen(pre) < DL_PRE) return;
  VFSFileSeek(dlEnt, vfsOriginBeginning, o);
  VFSFileRead(dlEnt, DF_MAXKEY + 1 - DL_PRE, t, &got);
  t[got] = 0;
  StrNCat(k, t, DF_MAXKEY + 1);
}
static Boolean dlExact(const char *q, UInt32 *at) {   // binary search for the key q
  char full[DF_MAXKEY + 2], pre[DL_PRE + 1];
  UInt32 lo = 0, hi = dlN;
  while (lo < hi) {
    UInt32 m = (lo + hi) / 2;
    Int16 c;
    dlRecAt(m, pre);
    c = StrNCompareAscii(pre, q, DL_PRE);
    if (!c && StrLen(q) >= DL_PRE) { dlKeyAt(m, full); c = StrCompareAscii(full, q); }
    if (c < 0) lo = m + 1; else hi = m;
  }
  if (lo >= dlN) return false;
  dlKeyAt(lo, full);
  if (StrCompareAscii(full, q)) return false;
  *at = lo;
  return true;
}
// UTF-8 (or Windows-1252 that is not valid UTF-8) to Windows-1252
static void dlPalm(const char *s, UInt16 n, char *out, UInt16 max) {
  UInt16 o = 0, i = 0;
  const unsigned char *p = (const unsigned char *)s;
  while (i < n && p[i] && o + 1 < max) {
    unsigned long cp = p[i];
    UInt16 len = 1;
    if (cp >= 0xC2 && cp <= 0xDF && i + 1 < n && (p[i + 1] & 0xC0) == 0x80) { cp = ((cp & 0x1F) << 6) | (p[i + 1] & 0x3F); len = 2; }
    else if (cp >= 0xE0 && cp <= 0xEF && i + 2 < n && (p[i + 1] & 0xC0) == 0x80 && (p[i + 2] & 0xC0) == 0x80) { cp = ((cp & 0x0F) << 12) | ((p[i + 1] & 0x3F) << 6) | (p[i + 2] & 0x3F); len = 3; }
    else if (cp >= 0xF0 && cp <= 0xF4 && i + 3 < n && (p[i + 1] & 0xC0) == 0x80 && (p[i + 2] & 0xC0) == 0x80 && (p[i + 3] & 0xC0) == 0x80) { cp = 0x3F; len = 4; }
    if (len > 1 && cp > 0xFF) {
      if (cp == 0x2019 || cp == 0x2018) cp = '\'';
      else if (cp == 0x201C || cp == 0x201D) cp = '"';
      else if (cp == 0x2013 || cp == 0x2014) cp = '-';
      else if (cp == 0x2026) cp = '.';
      else if (cp == 0x20AC) cp = 0x80;
      else cp = '?';
    }
    out[o++] = (char)cp;
    i += len;
  }
  out[o] = 0;
}
// English forms to their headword (as Dict does for a lookup from another app)
static Boolean dlLemma(const char *w, char *out, UInt32 *at) {
  static const struct { const char *end, *put; UInt8 dbl; } rule[] = {
    { "ies", "y", 0 }, { "es", "", 0 }, { "s", "", 0 }, { "ied", "y", 0 }, { "ed", "", 1 }, { "ed", "", 0 }, { "ed", "e", 0 }, { "d", "", 0 },
    { "ing", "", 1 }, { "ing", "", 0 }, { "ing", "e", 0 }, { "ier", "y", 0 }, { "iest", "y", 0 }, { "er", "", 1 }, { "er", "", 0 }, { "est", "", 1 }, { "est", "", 0 },
  };
  UInt16 n = StrLen(w), i;
  for (i = 0; i < sizeof(rule) / sizeof(rule[0]); i++) {
    UInt16 el = StrLen(rule[i].end), stem;
    if (n <= el + 1 || StrCompareAscii(w + n - el, rule[i].end)) continue;
    stem = n - el;
    if (rule[i].dbl) { if (stem < 3 || w[stem - 1] != w[stem - 2] || StrChr("aeiou", w[stem - 1])) continue; stem--; }
    if (rule[i].end[0] == 's' && el == 1 && n > 1 && w[n - 2] == 's') continue;
    MemMove(out, w, stem); StrCopy(out + stem, rule[i].put);
    if (dlExact(out, at)) return true;
  }
  return false;
}
// the headword as the pack shows it, and its first translations ("a; b; c"), for the word (its base form when it is not there itself)
static Boolean dlLookup(const char *word, char *head, UInt16 hmax, char *gloss, UInt16 gmax) {
  char key[DF_MAXKEY + 2], alt[DF_MAXKEY + 2], *raw, *p, *nl;
  UInt32 at, o, e, got = 0;
  UInt16 senses = 0, taken = 0;
  if (!dlIsOpen || !word[0]) return false;
  dfFoldZ(word, key);
  if (!key[0]) return false;
  if (!dlExact(key, &at) && !dlLemma(key, alt, &at)) return false;
  o = dlRecAt(at, NULL); e = dlRecEnd(at);
  if (e <= o) return false;
  if (e - o > DL_MAXREC) e = o + DL_MAXREC;
  if ((raw = MemPtrNew(e - o + 1)) == NULL) return false;
  VFSFileSeek(dlEnt, vfsOriginBeginning, o);
  VFSFileRead(dlEnt, e - o, raw, &got);
  raw[got] = 0;
  head[0] = gloss[0] = 0;
  p = raw + StrLen(raw) + 1;                 // after the key's tail
  if (p < raw + got && (nl = StrChr(p, '\n')) != NULL) {
    if (nl > p) dlPalm(p, (UInt16)(nl - p), head, hmax);
    else { char k[DF_MAXKEY + 2]; dlKeyAt(at, k); dlPalm(k, StrLen(k), head, hmax); }
    p = nl + 1;
    while (*p) {
      UInt16 gl = StrLen(gloss);
      nl = StrChr(p, '\n');
      if (!nl) break;
      if (*p == '=') { if (++senses > 1) break; }
      else if (*p == 'T' && taken < 3 && gl + 4 < gmax) {
        char one[100];
        dlPalm(p + 1, (UInt16)(nl - p - 1), one, sizeof(one));
        { UInt16 r = 0, w2 = 0; Boolean in = false;   // the grammar notes "<masc>" and "{n}" are left out of a card
          for (; one[r]; r++) {
            if (one[r] == '<' || one[r] == '{') { in = true; continue; }
            if (one[r] == '>' || one[r] == '}') { in = false; continue; }
            if (!in) one[w2++] = one[r];
          }
          one[w2] = 0;
          while (w2 && one[w2 - 1] == ' ') one[--w2] = 0; }
        if (!one[0]) { p = nl + 1; continue; }
        if (gl) StrCat(gloss, "; ");
        StrNCat(gloss, one, gmax - 1);
        taken++;
      }
      p = nl + 1;
    }
  }
  MemPtrFree(raw);
  return gloss[0] != 0;
}
#endif
