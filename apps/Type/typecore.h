// typecore.h: the pure parts of Type (no Palm calls): speed, accuracy, weak keys, the state text, word wrap by widths.
// Tested on a desktop with cc (typetest.c).
#ifndef TYPECORE_H
#define TYPECORE_H

#define TC_LESSONS 8   // 7 lessons and the speed test

typedef struct { int best[TC_LESSONS]; int weak[256]; int keyed; } TCState;

// words per minute: 5 characters = 1 word; tenths = elapsed time in tenths of a second
static int tcWpm(int chars, int tenths) {
  if (tenths < 10) tenths = 10;   // under a second counts as a second: no absurd numbers from a single key
  return (int)((long)chars * 120 / tenths);
}
// accuracy in percent: right keystrokes of all keystrokes (the right ones are the characters of the text)
static int tcAcc(int chars, int mistakes) {
  int all = chars + mistakes;
  return all > 0 ? (int)((long)chars * 100 / all) : 100;
}
// the three most missed keys (count > 0), most first; ties go to the lower code. Returns how many; out is 3 codes
static int tcTop3(const int *counts, int *out) {
  int n = 0, k, c, best;
  char used[256];
  for (c = 0; c < 256; c++) used[c] = 0;
  for (k = 0; k < 3; k++) {
    best = -1;
    for (c = 0; c < 256; c++) if (!used[c] && counts[c] > 0 && (best < 0 || counts[c] > counts[best])) best = c;
    if (best < 0) break;
    used[best] = 1; out[n++] = best;
  }
  return n;
}
// word wrap: the length of the next row of s (at most max characters or the width limit), breaking after a space.
// width(i) is the pixel width of the first i characters from the row's start, as the caller measures it.
typedef int (*TCWidth)(const char *s, int n);
static int tcRowLen(const char *s, int limit, TCWidth w) {
  int n = 0, last = 0;
  while (s[n]) {
    if (w(s, n + 1) > limit && n > 0) break;
    n++;
    if (s[n - 1] == ' ') last = n;
  }
  if (!s[n]) return n;                  // the rest fits
  if (last) return last;                // up to and including the last space
  return n;                             // one long word: cut it
}

static char *tcCat(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *tcNum(char *o, int n) {
  char t[12]; int i = 0;
  if (n < 0) { *o++ = '-'; n = -n; }
  if (!n) t[i++] = '0';
  while (n) { t[i++] = (char)('0' + n % 10); n /= 10; }
  while (i) *o++ = t[--i];
  *o = 0;
  return o;
}
static void tcInit(TCState *s) { int i; for (i = 0; i < TC_LESSONS; i++) s->best[i] = 0; for (i = 0; i < 256; i++) s->weak[i] = 0; s->keyed = 0; }
// "b <lesson> <wpm>", "w <code> <count>", "keyed 1"
static int tcFormat(const TCState *s, char *out) {
  char *o = out; int i;
  for (i = 0; i < TC_LESSONS; i++) if (s->best[i]) { o = tcCat(o, "b "); o = tcNum(o, i); o = tcCat(o, " "); o = tcNum(o, s->best[i]); o = tcCat(o, "\n"); }
  for (i = 0; i < 256; i++) if (s->weak[i]) { o = tcCat(o, "w "); o = tcNum(o, i); o = tcCat(o, " "); o = tcNum(o, s->weak[i]); o = tcCat(o, "\n"); }
  if (s->keyed) o = tcCat(o, "keyed 1\n");
  return (int)(o - out);
}
static void tcLoad(TCState *s, const char *p) {
  tcInit(s);
  while (*p) {
    char k = *p;
    int a = 0, b = 0, ha = 0, hb = 0;
    while (*p && *p != ' ' && *p != '\n') p++;
    while (*p == ' ') p++;
    while (*p >= '0' && *p <= '9') { a = a * 10 + *p++ - '0'; ha = 1; }
    while (*p == ' ') p++;
    while (*p >= '0' && *p <= '9') { b = b * 10 + *p++ - '0'; hb = 1; }
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (k == 'b' && ha && hb && a < TC_LESSONS) s->best[a] = b;
    else if (k == 'w' && ha && hb && a < 256) s->weak[a] = b;
    else if (k == 'k' && ha) s->keyed = a != 0;
  }
}
// weak-key counts must not grow without end: halve them all once one passes 9999
static void tcAddWeak(TCState *s, int code, int n) {
  int i;
  if (code < 0 || code > 255) return;
  s->weak[code] += n;
  if (s->weak[code] > 9999) for (i = 0; i < 256; i++) s->weak[i] /= 2;
}
#endif
