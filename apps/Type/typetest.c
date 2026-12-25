// desktop test of typecore.h:  cc -o /tmp/tt typetest.c && /tmp/tt
#include <stdio.h>
#include <string.h>
#include "typecore.h"

static int w8(const char *s, int n) { (void)s; return n * 8; }   // a fixed-width font, 8 per character
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void) {
  int counts[256], out[3], n;
  TCState s, r; char buf[3000];
  CHECK(tcWpm(300, 600) == 60);         // 300 chars = 60 words in 60 s
  CHECK(tcWpm(150, 300) == 60);         // 150 chars = 30 words in 30 s = 60 wpm
  CHECK(tcWpm(200, 600) == 40);
  CHECK(tcWpm(10, 5) == tcWpm(10, 10));
  CHECK(tcAcc(95, 5) == 95 && tcAcc(0, 0) == 100 && tcAcc(10, 0) == 100 && tcAcc(1, 3) == 25);
  memset(counts, 0, sizeof counts);
  CHECK(tcTop3(counts, out) == 0);
  counts['e'] = 5; counts['a'] = 9; counts[';'] = 5; counts['z'] = 1; counts['q'] = 2;
  n = tcTop3(counts, out);
  CHECK(n == 3 && out[0] == 'a' && out[1] == ';' && out[2] == 'e');   // tie 5/5: lower code (';' = 59) first
  counts['a'] = 0; counts['e'] = 0; counts[';'] = 0; n = tcTop3(counts, out);
  CHECK(n == 2 && out[0] == 'q' && out[1] == 'z');
  // wrap: width 8 per char, limit 80 -> 10 chars
  CHECK(tcRowLen("hello world foo", 80, w8) == 6);       // "hello " (a 10-char row would end mid-word)
  CHECK(tcRowLen("hi there", 80, w8) == 8);              // fits whole
  CHECK(tcRowLen("abcdefghijklmnop", 80, w8) == 10);     // one long word is cut
  CHECK(tcRowLen("ab cdefghijklmnop", 80, w8) == 3);
  CHECK(tcRowLen("", 80, w8) == 0);
  tcInit(&s); s.best[2] = 41; s.best[7] = 55; s.weak['a'] = 7; s.weak[0xe4] = 3; s.keyed = 1;
  tcFormat(&s, buf); tcLoad(&r, buf);
  CHECK(r.best[2] == 41 && r.best[7] == 55 && r.best[0] == 0 && r.weak['a'] == 7 && r.weak[0xe4] == 3 && r.keyed == 1);
  tcLoad(&r, "junk\nb 99 5\nb 1\nw 300 2\n"); CHECK(r.best[1] == 0 && r.keyed == 0);
  tcInit(&s); s.weak['x'] = 9999; s.weak['y'] = 100; tcAddWeak(&s, 'x', 1); CHECK(s.weak['x'] == 5000);
  tcAddWeak(&s, 'x', 1); CHECK(s.weak['y'] < 100);
  puts(fails ? "FAILED" : "ALL OK");
  return fails != 0;
}
