// dictfold.h: the one collation key of the Dict packs, shared by the app (apps/Dict/dict.c) and the builder
// (tools/dictbuild/dictbuild.c), so a typed word and a stored headword always fold the same way.
// The key: lowercase ASCII letters and digits, single spaces between words, nothing else. Accents go (é -> e, ä -> a,
// ß -> ss, æ -> ae), apostrophes, hyphens and other signs are dropped without a space ("vis-à-vis" -> "visavis",
// "Bob's" -> "bobs"), as dictd does it for its own index. Input is UTF-8 where the bytes are valid UTF-8, else
// Windows-1252 byte for byte (what the Palm keyboard types), so both work. No library calls.
#ifndef DICTFOLD_H
#define DICTFOLD_H

#define DF_MAXKEY 63   // longest key kept (bytes); a longer one is cut there

// a code point as the ASCII it folds to: up to 2 letters into out, their count (0: dropped); -1: a space
static int dfFoldCp(unsigned long c, char *out) {
  // Latin-1 letters U+00C0..U+00FF (and the same bytes of Windows-1252)
  static const char *const l1 =
    "a\0a\0a\0a\0a\0a\0aec\0e\0e\0e\0e\0i\0i\0i\0i\0d\0n\0o\0o\0o\0o\0o\0..o\0u\0u\0u\0u\0y\0thss"
    "a\0a\0a\0a\0a\0a\0aec\0e\0e\0e\0e\0i\0i\0i\0i\0d\0n\0o\0o\0o\0o\0o\0..o\0u\0u\0u\0u\0y\0thy\0";
  // Latin Extended-A U+0100..U+017F, two code points a letter mostly (capital, small)
  static const char ea[] =
    "aaaaaa" "cccccccc" "dddd" "eeeeeeeeee" "gggggggg" "hhhh" "iiiiiiiiii" "ii" "jj" "kkk"   // 0100-0138
    "llllllllll" "nnnnnnn" "nn" "oooooo" "oo" "rrrrrr" "ssssssss" "tttttt"                   // 0139-0167
    "uuuuuuuuuuuu" "ww" "yyy" "zzzzzz" "s";                                                   // 0168-017F
  if (c < 0x80) {
    if (c >= 'A' && c <= 'Z') { out[0] = (char)(c + 32); return 1; }
    if ((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9')) { out[0] = (char)c; return 1; }
    if (c == ' ' || c == '\t' || c == '\n' || c == '\r') return -1;
    return 0;   // ' - . , ! ? ( ) / and the rest: dropped
  }
  if (c == 0xA0) return -1;
  if (c >= 0xC0 && c <= 0xFF) {
    const char *p = l1 + (c - 0xC0) * 2;
    if (c == 0xD7 || c == 0xF7) return 0;   // the multiplication and division signs
    out[0] = p[0];
    if (p[1]) { out[1] = p[1]; return 2; }
    return 1;
  }
  if (c >= 0x100 && c <= 0x17F) {
    if (c == 0x152 || c == 0x153) { out[0] = 'o'; out[1] = 'e'; return 2; }   // Œ œ
    if (c == 0x132 || c == 0x133) { out[0] = 'i'; out[1] = 'j'; return 2; }   // Ĳ ĳ
    out[0] = ea[c - 0x100 < sizeof(ea) - 1 ? c - 0x100 : 0];
    return 1;
  }
  if (c >= 0x300 && c <= 0x36F) return 0;   // combining accents
  if (c == 0x2009 || c == 0x2002 || c == 0x2003 || c == 0x202F) return -1;   // thin and other spaces
  return 0;   // anything else (Greek, IPA, signs): not part of a key
}

// Windows-1252 0x80..0x9F that are letters: Š š Ž ž Œ œ Ÿ (the rest are signs)
static unsigned long dfCp1252(unsigned char b) {
  switch (b) {
    case 0x8A: return 0x160; case 0x9A: return 0x161; case 0x8E: return 0x17D; case 0x9E: return 0x17E;
    case 0x8C: return 0x152; case 0x9C: return 0x153; case 0x9F: return 0x178;
  }
  return b < 0xA0 ? 0x2022 : b;   // a sign: dropped
}

// the next code point of s (UTF-8 if valid there, else one Windows-1252 byte); returns how many bytes it took
static int dfNext(const unsigned char *s, int n, unsigned long *cp) {
  unsigned char b = s[0];
  if (b < 0x80) { *cp = b; return 1; }
  if (b >= 0xC2 && b <= 0xDF && n >= 2 && (s[1] & 0xC0) == 0x80) { *cp = ((unsigned long)(b & 0x1F) << 6) | (s[1] & 0x3F); return 2; }
  if (b >= 0xE0 && b <= 0xEF && n >= 3 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80) {
    *cp = ((unsigned long)(b & 0x0F) << 12) | ((unsigned long)(s[1] & 0x3F) << 6) | (s[2] & 0x3F);
    if (*cp >= 0x800) return 3;
  }
  if (b >= 0xF0 && b <= 0xF4 && n >= 4 && (s[1] & 0xC0) == 0x80 && (s[2] & 0xC0) == 0x80 && (s[3] & 0xC0) == 0x80) {
    *cp = ((unsigned long)(b & 0x07) << 18) | ((unsigned long)(s[1] & 0x3F) << 12) | ((unsigned long)(s[2] & 0x3F) << 6) | (s[3] & 0x3F);
    return 4;
  }
  *cp = dfCp1252(b);
  return 1;
}

// fold n bytes of s into key (at least DF_MAXKEY + 1 bytes); returns the key's length
static int dfFold(const char *s, int n, char *key) {
  const unsigned char *p = (const unsigned char *)s;
  int k = 0, space = 0, i = 0;
  while (i < n && p[i]) {
    unsigned long cp;
    char two[2];
    int r, j;
    i += dfNext(p + i, n - i, &cp);
    r = dfFoldCp(cp, two);
    if (r < 0) { space = k > 0; continue; }
    for (j = 0; j < r; j++) {
      if (space) { if (k < DF_MAXKEY) key[k++] = ' '; space = 0; }
      if (k < DF_MAXKEY) key[k++] = two[j];
    }
  }
  key[k] = 0;
  return k;
}
static int dfFoldZ(const char *s, char *key) { int n = 0; while (s[n]) n++; return dfFold(s, n, key); }
#endif
