#!/bin/sh
# apps/desksign.h: free or busy from a day's appointments
cd "$(dirname "$0")/.." || exit 1
T=$(mktemp -d) || exit 1
cat > "$T/t.c" <<'C'
#include <stdio.h>
#include "desksign.h"
static int fail;
static void chk(const char *what, const SignSlot *s, int n, int now, int busy, int until, int next, int slot) {
  SignState r = signState(s, n, now);
  int ok = r.busy == busy && r.until == until && r.next == next && r.slot == slot;
  printf("%s %s\n", ok ? "ok  " : "FAIL", what);
  if (!ok) { printf("     busy %d until %d next %d slot %d\n", r.busy, r.until, r.next, r.slot); fail = 1; }
}
int main(void) {
  SignSlot d[] = { {600, 660, "a"}, {660, 690, "b"}, {680, 720, "c"}, {900, 960, "d"} };
  chk("no appointments: free all day", d, 0, 500, 0, -1, -1, -1);
  chk("before the first", d, 4, 500, 0, 600, 600, 0);
  chk("the start counts", d, 4, 600, 1, 720, 900, 0);
  chk("back to back and overlapping run on", d, 4, 630, 1, 720, 900, 0);
  chk("the end is free again", d, 4, 720, 0, 900, 900, 3);
  chk("after the last", d, 4, 960, 0, -1, -1, -1);
  return fail;
}
C
cc -Wall -Iapps -o "$T/t" "$T/t.c" && "$T/t"; r=$?; rm -rf "$T"; exit $r
