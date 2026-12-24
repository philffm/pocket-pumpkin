// Host test of the Family merge core: cc -Wno-deprecated-declarations -Wno-format -fsanitize=address,undefined -Iapps/Family -o /tmp/test_famsync apps/Family/test_famsync.c && /tmp/test_famsync
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
typedef unsigned int UInt32; typedef unsigned short UInt16; typedef unsigned char UInt8; typedef int Boolean;
#define true 1
#define false 0
#define MemSet(p,n,v) memset(p,v,n)
#define StrPrintF sprintf
#include "famsync.h"
static FsEnt T[FS_MAX]; static UInt16 N;
static int fails;
#define CHECK(c,m) do { if (!(c)) { printf("FAIL %s\n", m); fails++; } else printf("ok   %s\n", m); } while (0)
int main(void) {
  UInt32 h = fsHash(1, "Anna", 0, 20000, 930, 20, "Piano");
  UInt32 h2 = fsHash(1, "Anna", 0, 20000, 930, 20, "Piano");
  UInt32 h3 = fsHash(1, "Ben", 0, 20000, 930, 20, "Piano");
  char buf[2000], l[200];
  FsEnt *e;
  CHECK(h == h2 && h != h3, "hash is the content");
  // device A adds, device B (later) ticks; A's old tick must lose; then A deletes, B's older add must lose
  sprintf(l, "100 a %08x Anna|1|0|20000|930|20|Piano\n", h); strcpy(buf, l);
  sprintf(l, "150 c %08x 1\n", h); strcat(buf, l);
  sprintf(l, "120 c %08x 0\n", h); strcat(buf, l);
  fsParse(T, &N, buf, (UInt32)strlen(buf));
  e = fsFind(T, &N, h, false);
  CHECK(e && e->exist && e->done == 1 && e->stampC == 150, "newest tick wins, in any order");
  CHECK(e && !strcmp(e->name, "Anna") && e->kind == 1 && e->mins == 930 && e->pad == 20 && !strcmp(e->text, "Piano") && e->day == 20000, "fields parsed");
  sprintf(l, "200 d %08x\n", h); strcpy(buf, l);
  sprintf(l, "180 a %08x Anna|1|0|20000|930|20|Piano\n", h); strcat(buf, l);
  fsParse(T, &N, buf, (UInt32)strlen(buf));
  e = fsFind(T, &N, h, false);
  CHECK(e && !e->exist && e->stampE == 200, "a delete beats an older add");
  sprintf(l, "300 a %08x Anna|1|0|20000|930|20|Piano\n", h); strcpy(buf, l);
  fsParse(T, &N, buf, (UInt32)strlen(buf));
  CHECK(fsFind(T, &N, h, false)->exist == 1, "a newer add brings it back");
  strcpy(buf, "garbage\n12 x\n\n99 a zz\n1 c 0000000g 1");
  fsParse(T, &N, buf, (UInt32)strlen(buf));
  CHECK(N >= 1, "garbage lines do not crash");
  {  // table full
    UInt16 i; N = 0;
    for (i = 0; i < FS_MAX + 20; i++) { sprintf(l, "5 a %08x A|1|0|1|1|0|x", i + 1); fsLine(T, &N, l); }
    CHECK(N == FS_MAX, "the table stops at its size");
  }
  printf(fails ? "FAILED\n" : "ALL RIGHT\n");
  return fails != 0;
}
