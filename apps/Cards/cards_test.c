// cc -Wall -o /tmp/cards_test cards_test.c && /tmp/cards_test
#include <stdio.h>
#include <string.h>
#include "cards_logic.h"
static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL line %d: %s\n", __LINE__, #c); fails++; } } while (0)
int main(void) {
  char deck[] = "\xEF\xBB\xBF# Spanish\r\n# second\n\nhola | hello\r\nno bar here\n|empty\nadios|\ngracias|thanks | a lot\n  uno|one  \n";
  CardT c[10]; char title[40]; ProgT p[10]; ProgHdr h; char buf[600]; int q[20], n, today = 45000, i;
  n = clParseDeck(deck, c, 10, title, 40);
  CHECK(n == 3); CHECK(!strcmp(title, "Spanish"));
  CHECK(!strcmp(c[0].front, "hola") && !strcmp(c[0].back, "hello"));
  CHECK(!strcmp(c[1].front, "gracias") && !strcmp(c[1].back, "thanks | a lot"));
  CHECK(!strcmp(c[2].front, "uno") && !strcmp(c[2].back, "one"));
  clParseProg("", p, 3, &h);
  CHECK(clNewAllowed(&h, today) == 10);
  clAnswer(&p[0], &h, 1, today); CHECK(p[0].box == 2 && p[0].due == today + 1); CHECK(h.newCount == 1 && h.newDay == today);
  clAnswer(&p[0], &h, 1, today + 1); CHECK(p[0].box == 3 && p[0].due == today + 4); CHECK(h.newCount == 1);
  clAnswer(&p[0], &h, 1, 1); clAnswer(&p[0], &h, 1, 1); clAnswer(&p[0], &h, 1, 1); CHECK(p[0].box == 5 && p[0].due == 22);
  clAnswer(&p[0], &h, 0, today); CHECK(p[0].box == 1 && p[0].due == today);
  clAnswer(&p[1], &h, 0, today); CHECK(p[1].box == 1 && p[1].due == today && h.newCount == 2);
  h.rev = 1;
  clFormatProg(buf, p, 3, &h);
  { ProgT p2[3]; ProgHdr h2; clParseProg(buf, p2, 3, &h2);
    CHECK(h2.rev == 1 && h2.newDay == today && h2.newCount == 2);
    for (i = 0; i < 3; i++) CHECK(p2[i].box == p[i].box && (!p[i].box || p2[i].due == p[i].due)); }
  CHECK(clNewAllowed(&h, today + 1) == 10);
  h.newCount = 10; CHECK(clNewAllowed(&h, today) == 0);
  n = clBuildQueue(p, 3, today, 10, q); CHECK(n == 3 && q[2] == 2); CHECK((q[0] == 0 && q[1] == 1) || (q[0] == 1 && q[1] == 0));
  n = clBuildQueue(p, 3, today, 0, q); CHECK(n == 2);
  p[0].due = today + 3; p[1].due = today + 1;
  { int due, nw, next; clCounts(p, 3, today, 10, &due, &nw, &next); CHECK(due == 0 && nw == 1 && next == 1);
    clCounts(p, 3, today, 0, &due, &nw, &next); CHECK(nw == 0 && next == 1);
    p[1].due = today + 7; clCounts(p, 3, today, 10, &due, &nw, &next); CHECK(next == 3);
    p[2].box = 2; p[2].due = today + 21; clCounts(p, 3, today, 10, &due, &nw, &next); CHECK(next == 3 && nw == 0 && due == 0); }
  { int a[8] = { 0, 1, 2, 3, 4, 5, 6, 7 }, pos = -1, k;
    clMiss(a, 8, 0); for (k = 0; k < 8; k++) if (a[k] == 0) pos = k;
    CHECK(pos >= 3 && pos <= 5); CHECK(a[0] != 0);
    { int seen[8] = {0}; for (k = 0; k < 8; k++) seen[a[k]]++; for (k = 0; k < 8; k++) CHECK(seen[k] == 1); }
    { int b[2] = { 0, 1 }; clMiss(b, 2, 0); CHECK(b[0] == 1 && b[1] == 0); }
    { int b[1] = { 0 }; clMiss(b, 1, 0); CHECK(b[0] == 0); }
    { int b[6] = { 9, 8, 0, 1, 2, 3 }; clMiss(b, 6, 2); CHECK(b[0] == 9 && b[1] == 8 && b[2] == 1); } }
  { ProgT s[20]; ProgHdr hh; int qq[20], qn, qh = 0, steps = 0;
    clParseProg("", s, 20, &hh); qn = clBuildQueue(s, 20, today, 10, qq); CHECK(qn == 10);
    while (qh < qn && steps < 1000) { int cd = qq[qh]; int know = (clRand() % 3) != 0; clAnswer(&s[cd], &hh, know, today);
      if (know) qh++; else clMiss(qq, qn, qh); steps++; }
    CHECK(qh == qn); for (i = 0; i < 10; i++) CHECK(s[i].box >= 1); }
  printf(fails ? "%d FAILED\n" : "all ok\n", fails);
  return fails != 0;
}
