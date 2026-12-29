// mathcore.h: the pure parts of Mental Math (no Palm calls): task generation, level rule, streak, history, state text.
// Tested on a desktop with cc (mathtest.c).
#ifndef MATHCORE_H
#define MATHCORE_H

#define MM_MUL "\xd7"   // x   (Windows-1252)
#define MM_DIV "\xf7"   // division sign
#define MM_ROUND 10
#define MM_HIST 14
#define MM_FAST 80      // median under 8.0 s, in tenths

typedef struct { char text[28]; int answer; } MMTask;
typedef struct {
  int level, streak, last, manual, tday, tcount;   // days are seconds / 86400
  int hday[MM_HIST], hscore[MM_HIST], nh;          // oldest first
} MMState;

static unsigned mmRand(unsigned *s) {   // xorshift32
  unsigned x = *s ? *s : 2463534242u;
  x ^= x << 13; x ^= x >> 17; x ^= x << 5;
  *s = x;
  return x;
}
static int mmR(unsigned *s, int lo, int hi) { return lo + (int)(mmRand(s) % (unsigned)(hi - lo + 1)); }

static int mmNum(char *o, int n) {   // append n to o, return characters written
  char t[12];
  int i = 0, k = 0, c = 0;
  if (n < 0) { o[c++] = '-'; n = -n; }
  if (!n) t[i++] = '0';
  while (n) { t[i++] = (char)('0' + n % 10); n /= 10; }
  while (i) o[c++] = t[--i];
  (void)k;
  o[c] = 0;
  return c;
}
static char *mmCat(char *o, const char *s) { while (*s) *o++ = *s++; *o = 0; return o; }
static char *mmCatN(char *o, int n) { return o + mmNum(o, n); }
// "a op b" built from numbers and an operator string
static void mmBin(MMTask *t, int a, const char *op, int b, int ans) {
  char *o = t->text;
  o = mmCatN(o, a); o = mmCat(o, " "); o = mmCat(o, op); o = mmCat(o, " "); o = mmCatN(o, b);
  t->answer = ans;
}

static void mmTask(int level, unsigned *s, MMTask *t) {
  int a, b, c, k;
  if (level < 1) level = 1;
  if (level > 10) level = 10;
  if (level == 10) level = mmR(s, 3, 9);
  switch (level) {
  case 1: case 2: case 3: {
    int lim = level == 1 ? 10 : level == 2 ? 20 : 100;
    if (mmR(s, 0, 1)) { a = mmR(s, level == 3 ? 11 : 1, lim - 1); b = mmR(s, 1, lim - a); mmBin(t, a, "+", b, a + b); }
    else { a = mmR(s, level == 3 ? 21 : 2, lim); b = mmR(s, 1, level == 3 ? a - 10 : a); mmBin(t, a, "-", b, a - b); }
    break; }
  case 4: case 5: {
    int m = level == 4 ? 5 : 10;
    a = mmR(s, 2, m); b = mmR(s, 2, m);
    if (mmR(s, 0, 2) == 0) mmBin(t, a * b, MM_DIV, b, a); else mmBin(t, a, MM_MUL, b, a * b);
    break; }
  case 6:
    k = mmR(s, 0, 2);
    if (k == 0) {   // addition with a carry
      do { a = mmR(s, 12, 89); b = mmR(s, 12, 89); } while (a % 10 + b % 10 < 10 || a + b > 180);
      mmBin(t, a, "+", b, a + b);
    } else if (k == 1) {   // subtraction with a borrow
      do { a = mmR(s, 32, 99); b = mmR(s, 12, 89); } while (a % 10 >= b % 10 || b >= a);
      mmBin(t, a, "-", b, a - b);
    } else { a = mmR(s, 2, 10); b = mmR(s, 2, 10); mmBin(t, a, MM_MUL, b, a * b); }
    break;
  case 7: {   // two steps
    char *o = t->text;
    a = mmR(s, 2, 9); b = mmR(s, 2, 9); c = mmR(s, 1, 30);
    k = mmR(s, 0, 2);
    if (k == 0) { o = mmCatN(o, a); o = mmCat(o, " " MM_MUL " "); o = mmCatN(o, b); o = mmCat(o, " + "); mmCatN(o, c); t->answer = a * b + c; }
    else if (k == 1) { if (c >= a * b) c = a * b - 1; o = mmCatN(o, a); o = mmCat(o, " " MM_MUL " "); o = mmCatN(o, b); o = mmCat(o, " - "); mmCatN(o, c); t->answer = a * b - c; }
    else { a = mmR(s, 2, 9); b = mmR(s, 12, 60); c = mmR(s, 2, 9); o = mmCatN(o, b); o = mmCat(o, " + "); o = mmCatN(o, a); o = mmCat(o, " " MM_MUL " "); mmCatN(o, c); t->answer = b + a * c; }
    break; }
  case 8: {
    char *o = t->text;
    k = mmR(s, 0, 3);
    if (k == 0) { a = 10 * mmR(s, 1, 50); o = mmCat(o, "10% of "); mmCatN(o, a); t->answer = a / 10; }
    else if (k == 1) { a = 20 * mmR(s, 1, 10); o = mmCat(o, "25% of "); mmCatN(o, a); t->answer = a / 4; }
    else if (k == 2) { a = 2 * mmR(s, 2, 100); o = mmCat(o, "50% of "); mmCatN(o, a); t->answer = a / 2; }
    else { a = 2 * mmR(s, 2, 60); o = mmCat(o, "Half of "); mmCatN(o, a); t->answer = a / 2; }
    break; }
  default:   // 9: two digits times one digit
    a = mmR(s, 12, 99); b = mmR(s, 2, 9);
    mmBin(t, a, MM_MUL, b, a * b);
    break;
  }
}

// the typed text, to a number; ok is false for "", "-" and anything with other characters
static int mmParse(const char *s, int *ok) {
  int neg = 0, n = 0, d = 0;
  *ok = 0;
  if (*s == '-') { neg = 1; s++; }
  for (; *s; s++) { if (*s < '0' || *s > '9' || d > 6) return 0; n = n * 10 + (*s - '0'); d++; }
  if (!d) return 0;
  *ok = 1;
  return neg ? -n : n;
}
static int mmCheck(const MMTask *t, const char *typed) { int ok, v = mmParse(typed, &ok); return ok && v == t->answer; }

// Falling sums: which of the sums on screen does the typed text hit? Without Enter it fires only when no other sum's
// answer could still be meant ("1" waits while a 12 is falling). -1: none (yet).
static int mmShot(const int *answer, const char *alive, int n, const char *typed, int enter) {
  int i, ok, v, hit = -1, longer = 0, len = 0;
  while (typed[len]) len++;
  v = mmParse(typed, &ok);
  if (!len) return -1;
  for (i = 0; i < n; i++) {
    char a[12];
    int k = 0, m = 0, x = answer[i], d[10], nd = 0;
    if (!alive[i]) continue;
    if (ok && x == v) { if (hit < 0) hit = i; continue; }
    if (x < 0) { a[k++] = '-'; x = -x; }
    do { d[nd++] = x % 10; x /= 10; } while (x);
    while (nd) a[k++] = (char)('0' + d[--nd]);
    while (m < len && m < k && a[m] == typed[m]) m++;
    if (m == len && k > len) longer = 1;
  }
  return longer && !enter ? -1 : hit;
}

// median of n values (tenths of seconds); sorts a copy
static int mmMedian(const int *v, int n) {
  int c[64], i, j, x;
  if (n <= 0) return 0;
  if (n > 64) n = 64;
  for (i = 0; i < n; i++) c[i] = v[i];
  for (i = 1; i < n; i++) { x = c[i]; for (j = i - 1; j >= 0 && c[j] > x; j--) c[j + 1] = c[j]; c[j + 1] = x; }
  return n % 2 ? c[n / 2] : (c[n / 2 - 1] + c[n / 2]) / 2;
}
// the level after a round: all right and a median under 8 s -> +1; two or more wrong -> -1 (not by hand today)
static int mmNewLevel(int level, int wrong, int medianTenths, int manualToday) {
  if (wrong == 0 && medianTenths < MM_FAST) return level < 10 ? level + 1 : 10;
  if (wrong >= 2 && !manualToday) return level > 1 ? level - 1 : 1;
  return level;
}
// a finished round on day d: a missed day starts again at 1
static void mmStreakDone(MMState *st, int d) {
  if (st->last == d) { if (st->streak < 1) st->streak = 1; }
  else if (st->last == d - 1) st->streak++;
  else st->streak = 1;
  st->last = d;
}
static int mmStreakShown(const MMState *st, int today) { return st->last >= today - 1 ? st->streak : 0; }
// the best score of a day, kept for the last 14 days
static void mmHistAdd(MMState *st, int day, int score) {
  int i;
  for (i = 0; i < st->nh; i++) if (st->hday[i] == day) { if (score > st->hscore[i]) st->hscore[i] = score; return; }
  if (st->nh == MM_HIST) { for (i = 1; i < st->nh; i++) { st->hday[i - 1] = st->hday[i]; st->hscore[i - 1] = st->hscore[i]; } st->nh--; }
  st->hday[st->nh] = day; st->hscore[st->nh] = score; st->nh++;
}
static int mmHistGet(const MMState *st, int day) {   // -1: no round that day
  int i;
  for (i = 0; i < st->nh; i++) if (st->hday[i] == day) return st->hscore[i];
  return -1;
}
// the tasks answered today (kept across the day, shown as "4 of 10")
static int mmToday(const MMState *st, int today) { return st->tday == today ? (st->tcount > MM_ROUND ? MM_ROUND : st->tcount) : 0; }
static void mmCount(MMState *st, int today) { if (st->tday != today) { st->tday = today; st->tcount = 0; } st->tcount++; }

static void mmInit(MMState *st) {
  int i; char *p = (char *)st;
  for (i = 0; i < (int)sizeof(*st); i++) p[i] = 0;
  st->level = 1;
}
// text form: "level 6\nstreak 14\n..." and "h <day> <score>" lines
static int mmFormat(const MMState *st, char *o) {
  char *s = o;
  int i;
  o = mmCat(o, "level "); o = mmCatN(o, st->level); o = mmCat(o, "\nstreak "); o = mmCatN(o, st->streak);
  o = mmCat(o, "\nlast "); o = mmCatN(o, st->last); o = mmCat(o, "\nmanual "); o = mmCatN(o, st->manual);
  o = mmCat(o, "\ntday "); o = mmCatN(o, st->tday); o = mmCat(o, "\ntcount "); o = mmCatN(o, st->tcount); o = mmCat(o, "\n");
  for (i = 0; i < st->nh; i++) { o = mmCat(o, "h "); o = mmCatN(o, st->hday[i]); o = mmCat(o, " "); o = mmCatN(o, st->hscore[i]); o = mmCat(o, "\n"); }
  return (int)(o - s);
}
static void mmLoad(MMState *st, const char *p) {
  mmInit(st);
  while (*p) {
    char key[10]; int k = 0, ok, a = 0, b = 0, hasB = 0;
    while (*p && *p != ' ' && *p != '\n' && k < 9) key[k++] = *p++;
    key[k] = 0;
    while (*p == ' ') p++;
    { int neg = 0, d = 0; if (*p == '-') { neg = 1; p++; } while (*p >= '0' && *p <= '9') { a = a * 10 + *p++ - '0'; d++; } if (neg) a = -a; ok = d; }
    while (*p == ' ') p++;
    if (*p >= '0' && *p <= '9') { while (*p >= '0' && *p <= '9') b = b * 10 + *p++ - '0'; hasB = 1; }
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (!ok) continue;
    if (!k) continue;
    if (key[0] == 'l' && key[1] == 'e') st->level = a < 1 ? 1 : a > 10 ? 10 : a;
    else if (key[0] == 's') st->streak = a;
    else if (key[0] == 'l') st->last = a;
    else if (key[0] == 'm') st->manual = a;
    else if (key[0] == 't' && key[1] == 'd') st->tday = a;
    else if (key[0] == 't') st->tcount = a;
    else if (key[0] == 'h' && hasB && st->nh < MM_HIST) { st->hday[st->nh] = a; st->hscore[st->nh] = b; st->nh++; }
  }
}
#endif
