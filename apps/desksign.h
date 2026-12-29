// desksign.h: free or busy, from today's timed appointments. No Palm OS calls, so tools/desksign_test.sh can run it.
#ifndef DESKSIGN_H
#define DESKSIGN_H
#define SIGN_MAX 40

typedef struct { short from, to; char title[48]; } SignSlot;   // minutes since midnight
typedef struct { short busy, until, next, slot; } SignState;   // until/next -1: nothing more today; slot: whose title

// Busy: until the end of the meetings that run into each other. Free: until the next one starts.
static SignState signState(const SignSlot *s, int n, int now) {
  SignState r = { 0, -1, -1, -1 };
  int i, again = 1;
  for (i = 0; i < n; i++)
    if (s[i].from <= now && now < s[i].to && s[i].to > r.until) { r.busy = 1; r.until = s[i].to; r.slot = i; }
  while (r.busy && again)
    for (again = 0, i = 0; i < n; i++)
      if (s[i].from <= r.until && s[i].to > r.until) { r.until = s[i].to; again = 1; }
  for (i = 0; i < n; i++) {
    if (s[i].from > (r.busy ? r.until : now) && (r.next < 0 || s[i].from < r.next)) {
      r.next = s[i].from;
      if (!r.busy) r.slot = i;
    }
  }
  if (!r.busy) r.until = r.next;
  return r;
}
#endif
