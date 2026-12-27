// Unicode for PumpkinOS on Kindle: a language plug-in. An app that asks for it (LanguageInit(5), then LanguageSelect)
// has its text read as UTF-8. Characters up to U+00FF are drawn with the app's own font, the rest from the page
// fonts in this file: one font per block of 256 characters (resource 0x3000 + high byte of the character), made from
// Unscii (Cyrillic, Greek, ...) or, for Chinese, Japanese and Korean, from GNU Unifont. See docs/SCRIPTS.md.
#include <PalmOS.h>

#include "language.h"
#include "../emoji.h"

#define BASE 0x3000

typedef struct {
  MemHandle h[256];
  FontTypeV2 *f[256];
  UInt8 tried[256];   // a page is loaded when a character of it is first drawn: most text needs one or two
} unicode_t;

static UInt32 nextChar(UInt8 *s, UInt32 i, UInt32 len, UInt32 *w, void *data) {
  UInt32 c1 = s[i], c2 = i + 1 < len ? s[i+1] : 0, c3 = i + 2 < len ? s[i+2] : 0, c4 = i + 3 < len ? s[i+3] : 0;
  if (!(c1 & 0x80)) { *w = c1; return 1; }
  if ((c1 & 0xE0) == 0xC0 && (c2 & 0xC0) == 0x80) { *w = ((c1 & 0x1F) << 6) | (c2 & 0x3F); return 2; }
  UInt32 cp = 0, n = 0;
  if ((c1 & 0xF0) == 0xE0 && (c2 & 0xC0) == 0x80 && (c3 & 0xC0) == 0x80) { cp = ((c1 & 0x0F) << 12) | ((c2 & 0x3F) << 6) | (c3 & 0x3F); n = 3; }
  else if ((c1 & 0xF8) == 0xF0 && (c2 & 0xC0) == 0x80 && (c3 & 0xC0) == 0x80 && (c4 & 0xC0) == 0x80) { cp = ((c1 & 0x07) << 18) | ((c2 & 0x3F) << 12) | ((c3 & 0x3F) << 6) | (c4 & 0x3F); n = 4; }
  if (n) {
    int ix = cp >= 0x2000 ? emo_find(cp) : -1;
    if (ix >= 0) {   // an emoji with a picture: drawn in every app that uses this plug-in
      *w = 0xE000 + ix;
      if (i + n + 2 < len && s[i+n] == 0xEF && s[i+n+1] == 0xB8 && s[i+n+2] == 0x8F) n += 3;   // and its "as a picture" mark
    } else *w = cp < 0x10000 ? cp : 0x1FFFF;   // beyond the BMP: no font
    return n;
  }
  *w = c1;   // not UTF-8 (a lone Latin-1 byte): shown as it is
  return 1;
}

static UInt8 mapChar(UInt32 w, FontType **f, void *data) {
  unicode_t *u = (unicode_t *)data;
  *f = FntGetFontPtr();
  if (w < 0x100) return w;
  if (w < 0x10000) {
    UInt16 p = w >> 8;
    if (!u->tried[p]) {
      u->tried[p] = 1;
      if ((u->h[p] = DmGetResource(fontExtRscType, BASE + p)) != NULL) u->f[p] = MemHandleLock(u->h[p]);
    }
    if (u->f[p]) { *f = (FontType *)u->f[p]; return w & 0xFF; }
  }
  switch (w) {   // the punctuation Windows-1252 has
    case 0x2010: case 0x2011: return '-';
    case 0x2012: case 0x2013: return 150;
    case 0x2014: case 0x2015: return 151;
    case 0x2018: return 145; case 0x2019: return 146; case 0x201C: return 147; case 0x201D: return 148;
    case 0x2020: return 134; case 0x2021: return 135; case 0x2022: return 149; case 0x2026: return 133;
    case 0x2030: return 137; case 0x20AC: return 128; case 0x2122: return 153;
  }
  return '?';
}

static void finish(void *data) {
  unicode_t *u = (unicode_t *)data;
  int i;
  if (!u) return;
  for (i = 0; i < 256; i++) if (u->h[i]) { MemHandleUnlock(u->h[i]); DmReleaseResource(u->h[i]); }
  MemPtrFree(u);
}

Err LanguageSet(language_t *lang) {
  unicode_t *u = MemPtrNew(sizeof(unicode_t));
  if (!u) return sysErrParamErr;
  MemSet(u, sizeof(unicode_t), 0);
  lang->nextChar = nextChar;
  lang->mapChar = mapChar;
  lang->finish = finish;
  lang->data = u;
  return errNone;
}
