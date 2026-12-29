// desktop test of mathcore.h:  cc -o /tmp/mt mathtest.c && /tmp/mt
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "mathcore.h"

// evaluate the task text independently to cross-check the answer
static int eval(const char *t) {
  int a, b, c; char op1, op2; unsigned char m;
  if (sscanf(t, "%d%% of %d", &a, &b) == 2) return b * a / 100;
  if (sscanf(t, "Half of %d", &a) == 1) return a / 2;
  if (sscanf(t, "%d %c %d %c %d", &a, &op1, &b, &op2, &c) == 5) {
    int p = (op1 == '\xd7') ? a * b : 0;
    if (op1 == '\xd7') return op2 == '+' ? p + c : p - c;
    return a + b * c;   // "b + a x c"
  }
  if (sscanf(t, "%d %c %d", &a, &op1, &b) == 3) { m = (unsigned char)op1; return m == 0xd7 ? a * b : m == 0xf7 ? a / b : op1 == '+' ? a + b : a - b; }
  return -99999;
}
int main(void) {
  unsigned seed = 12345; int lv, i, bad = 0;
  for (lv = 1; lv <= 10; lv++) {
    int lo = 1 << 30, hi = -(1 << 30);
    for (i = 0; i < 3000; i++) {
      MMTask t; mmTask(lv, &seed, &t);
      if (eval(t.text) != t.answer) { printf("BAD L%d %s = %d (eval %d)\n", lv, t.text, t.answer, eval(t.text)); bad++; }
      if (t.answer < 0 && lv < 10) { printf("NEG L%d %s\n", lv, t.text); bad++; }
      if (t.answer < lo) lo = t.answer; if (t.answer > hi) hi = t.answer;
      if (lv == 1 && (t.answer > 10 || t.answer < 0)) { printf("L1 range %s\n", t.text); bad++; }
      if (lv == 2 && (t.answer > 20 || t.answer < 0)) { printf("L2 range %s\n", t.text); bad++; }
      if (lv == 3 && (t.answer > 100 || t.answer < 0)) { printf("L3 range %s\n", t.text); bad++; }
    }
    { MMTask t; mmTask(lv, &seed, &t); printf("L%-2d e.g. %-14s = %-5d range %d..%d\n", lv, t.text, t.answer, lo, hi); }
  }
  { int ok; MMTask t = { "x", 17 };
    if (!mmCheck(&t, "17") || mmCheck(&t, "-17") || mmCheck(&t, "") || mmCheck(&t, "-") || mmCheck(&t, "1a")) { puts("check FAIL"); bad++; }
    t.answer = -5; if (!mmCheck(&t, "-5")) { puts("neg check FAIL"); bad++; }
    mmParse("12", &ok); if (!ok) bad++; }
  { int v[] = { 30, 10, 20 }, w[] = { 10, 20, 30, 40 };
    if (mmMedian(v, 3) != 20 || mmMedian(w, 4) != 25) { puts("median FAIL"); bad++; } }
  if (mmNewLevel(5, 0, 50, 0) != 6 || mmNewLevel(5, 0, 90, 0) != 5 || mmNewLevel(5, 2, 50, 0) != 4 || mmNewLevel(5, 2, 50, 1) != 5 ||
      mmNewLevel(1, 3, 50, 0) != 1 || mmNewLevel(10, 0, 10, 0) != 10 || mmNewLevel(5, 1, 50, 0) != 5) { puts("level FAIL"); bad++; }
  { MMState s; mmInit(&s); s.last = 100; s.streak = 13;
    mmStreakDone(&s, 101); if (s.streak != 14) { puts("streak+ FAIL"); bad++; }
    mmStreakDone(&s, 101); if (s.streak != 14) { puts("streak= FAIL"); bad++; }
    mmStreakDone(&s, 103); if (s.streak != 1) { puts("streak reset FAIL"); bad++; }
    if (mmStreakShown(&s, 104) != 1 || mmStreakShown(&s, 105) != 0) { puts("shown FAIL"); bad++; } }
  { MMState s, r; char buf[600]; int i; mmInit(&s); s.level = 6; s.streak = 14; s.last = 5000; s.manual = 4999; s.tday = 5000; s.tcount = 4;
    for (i = 0; i < 17; i++) mmHistAdd(&s, 4980 + i, i % 11);
    mmHistAdd(&s, 4996, 3);
    mmFormat(&s, buf); mmLoad(&r, buf);
    printf("%s", buf);
    if (r.level != 6 || r.streak != 14 || r.last != 5000 || r.manual != 4999 || r.tday != 5000 || r.tcount != 4 || r.nh != 14 || r.hday[0] != 4983 || mmHistGet(&r, 4996) != 16 % 11) { puts("state FAIL"); bad++; }
    mmLoad(&r, "garbage\nlevel x\nlevel 99\n"); if (r.level != 10) { puts("clamp FAIL"); bad++; } }
  { int ans[3] = { 1, 12, -4 }; char al[3] = { 1, 1, 1 };
    if (mmShot(ans, al, 3, "1", 0) != -1 || mmShot(ans, al, 3, "1", 1) != 0 || mmShot(ans, al, 3, "12", 0) != 1 || mmShot(ans, al, 3, "-4", 0) != 2
        || mmShot(ans, al, 3, "-", 1) != -1 || mmShot(ans, al, 3, "", 1) != -1 || mmShot(ans, al, 3, "7", 1) != -1) { puts("shot FAIL"); bad++; }
    al[1] = 0; if (mmShot(ans, al, 3, "1", 0) != 0) { puts("shot alone FAIL"); bad++; } }
  puts(bad ? "FAILED" : "ALL OK");
  return bad != 0;
}
