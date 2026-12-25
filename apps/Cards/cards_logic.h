// cards_logic.h: the pure part of Cards (deck parsing, Leitner scheduling, queue). No Palm calls, no libc:
// the app includes it, and cards_test.c tests it on the Mac.
#ifndef CARDS_LOGIC_H
#define CARDS_LOGIC_H

#define CL_MAXC 300        // cards per deck
#define CL_NEWDAY 10       // new cards introduced per day and deck

typedef struct { char *front, *back; } CardT;                 // point into the deck text (cut in place)
typedef struct { unsigned char box; int due; } ProgT;          // box 0: new; 1..5; due: day number
typedef struct { int rev, newDay, newCount; } ProgHdr;

static unsigned int clSeed = 1;
static unsigned int clRand(void) { clSeed = clSeed * 1664525u + 1013904223u; return clSeed >> 8; }

static int clInterval(int box) { static const int d[6] = { 0, 0, 1, 3, 7, 21 }; return box < 0 ? 0 : box > 5 ? 21 : d[box]; }

// the cards of a deck text: "front|back" per line, '#' lines are comments (the first "# Title" names the deck).
// The text is changed (lines are cut); returns the number of cards.
static int clParseDeck(char *t, CardT *c, int max, char *title, int tmax) {
  int n = 0;
  if (title && tmax) title[0] = 0;
  if ((unsigned char)t[0] == 0xEF && (unsigned char)t[1] == 0xBB && (unsigned char)t[2] == 0xBF) t += 3;   // a UTF-8 BOM
  while (*t) {
    char *line = t, *e, *bar = 0;
    while (*t && *t != '\n') t++;
    e = t;
    if (*t) t++;
    while (e > line && (e[-1] == '\r' || e[-1] == ' ' || e[-1] == '\t')) e--;
    *e = 0;
    while (*line == ' ' || *line == '\t') line++;
    if (!*line) continue;
    if (*line == '#') {
      if (title && tmax && !title[0]) {
        int i = 0;
        line++;
        while (*line == ' ') line++;
        while (*line && i < tmax - 1) title[i++] = *line++;
        title[i] = 0;
      }
      continue;
    }
    { char *p; for (p = line; *p; p++) if (*p == '|') { bar = p; break; } }
    if (!bar || n >= max) continue;
    *bar = 0;
    c[n].front = line; c[n].back = bar + 1;
    { char *f = bar; while (f > line && (f[-1] == ' ' || f[-1] == '\t')) *--f = 0; }
    while (*c[n].back == ' ' || *c[n].back == '\t') c[n].back++;
    if (!c[n].front[0] || !c[n].back[0]) continue;
    n++;
  }
  return n;
}

static int clNum(const char **p) {
  int v = 0, neg = 0;
  while (**p == ' ') (*p)++;
  if (**p == '-') { neg = 1; (*p)++; }
  while (**p >= '0' && **p <= '9') { v = v * 10 + (**p - '0'); (*p)++; }
  return neg ? -v : v;
}
// the progress file: "# rev 1", "# new <day> <count>", then "index|box|due" per card with progress
static void clParseProg(const char *t, ProgT *p, int n, ProgHdr *h) {
  int i;
  for (i = 0; i < n; i++) { p[i].box = 0; p[i].due = 0; }
  h->rev = 0; h->newDay = 0; h->newCount = 0;
  while (*t) {
    if (*t == '#') {
      t++;
      while (*t == ' ') t++;
      if (t[0] == 'r' && t[1] == 'e' && t[2] == 'v') { t += 3; h->rev = clNum(&t) ? 1 : 0; }
      else if (t[0] == 'n' && t[1] == 'e' && t[2] == 'w') { t += 3; h->newDay = clNum(&t); h->newCount = clNum(&t); }
    } else if (*t >= '0' && *t <= '9') {
      int idx = clNum(&t), box, due;
      if (*t == '|') t++;
      box = clNum(&t);
      if (*t == '|') t++;
      due = clNum(&t);
      if (idx >= 0 && idx < n && box >= 1 && box <= 5) { p[idx].box = (unsigned char)box; p[idx].due = due; }
    }
    while (*t && *t != '\n') t++;
    if (*t) t++;
  }
}
static int clPut(char *o, int v) {
  char tmp[12];
  int n = 0, k = 0;
  if (v < 0) { o[k++] = '-'; v = -v; }
  if (!v) tmp[n++] = '0';
  while (v) { tmp[n++] = (char)('0' + v % 10); v /= 10; }
  while (n) o[k++] = tmp[--n];
  return k;
}
// out needs 40 + 24 * n bytes; returns the length
static int clFormatProg(char *o, const ProgT *p, int n, const ProgHdr *h) {
  int k = 0, i;
  o[k++] = '#'; o[k++] = ' '; o[k++] = 'r'; o[k++] = 'e'; o[k++] = 'v'; o[k++] = ' '; o[k++] = h->rev ? '1' : '0'; o[k++] = '\n';
  o[k++] = '#'; o[k++] = ' '; o[k++] = 'n'; o[k++] = 'e'; o[k++] = 'w'; o[k++] = ' ';
  k += clPut(o + k, h->newDay); o[k++] = ' '; k += clPut(o + k, h->newCount); o[k++] = '\n';
  for (i = 0; i < n; i++) {
    if (!p[i].box) continue;
    k += clPut(o + k, i); o[k++] = '|'; k += clPut(o + k, p[i].box); o[k++] = '|'; k += clPut(o + k, p[i].due); o[k++] = '\n';
  }
  o[k] = 0;
  return k;
}

// how many new cards may still be introduced today
static int clNewAllowed(const ProgHdr *h, int today) {
  int used = h->newDay == today ? h->newCount : 0;
  return used >= CL_NEWDAY ? 0 : CL_NEWDAY - used;
}
// one answer: Know it: box + 1 (a new card goes to 2), due today + interval; Do not know: box 1, due today
static void clAnswer(ProgT *p, ProgHdr *h, int know, int today) {
  if (!p->box) {   // a new card is used up for today's allowance
    if (h->newDay != today) { h->newDay = today; h->newCount = 0; }
    h->newCount++;
  }
  if (know) { int b = p->box ? p->box + 1 : 2; p->box = (unsigned char)(b > 5 ? 5 : b); }
  else p->box = 1;
  p->due = today + clInterval(p->box);
}
// the study queue: due cards shuffled, then new cards (deck order, as many as are allowed today)
static int clBuildQueue(const ProgT *p, int n, int today, int newAllowed, int *q) {
  int i, k = 0, due, j;
  for (i = 0; i < n; i++) if (p[i].box && p[i].due <= today) q[k++] = i;
  due = k;
  for (i = due - 1; i > 0; i--) { int t; j = (int)(clRand() % (unsigned)(i + 1)); t = q[i]; q[i] = q[j]; q[j] = t; }
  for (i = 0; i < n && newAllowed > 0; i++) if (!p[i].box) { q[k++] = i; newAllowed--; }
  return k;
}
// counts for the deck list; next: days until the next review (-1: nothing scheduled)
static void clCounts(const ProgT *p, int n, int today, int newAllowed, int *due, int *nw, int *next) {
  int i, avail = 0;
  *due = 0; *next = -1;
  for (i = 0; i < n; i++) {
    if (!p[i].box) { avail++; continue; }
    if (p[i].due <= today) (*due)++;
    else if (*next < 0 || p[i].due - today < *next) *next = p[i].due - today;
  }
  *nw = avail < newAllowed ? avail : newAllowed;
  if (avail > *nw && (*next < 0 || *next > 1)) *next = 1;   // more new cards tomorrow
}
// a missed card goes back after 3 to 5 other cards of the queue (q[head] is the one answered)
static void clMiss(int *q, int qn, int head) {
  int card = q[head], pos = head + 3 + (int)(clRand() % 3), i;
  if (pos > qn - 1) pos = qn - 1;
  for (i = head; i < pos; i++) q[i] = q[i + 1];
  q[pos] = card;
}
#endif
