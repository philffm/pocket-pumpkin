// Mahjong for PumpkinOS on Kindle (design "Mahjong C"): the real four-player game, Hong Kong rules, against three
// computer players, with a coach that says what to discard, what you wait on and how many faan a win would bring.
// Tiles 0-8 characters, 9-17 dots, 18-26 bamboo, 27-30 winds E S W N, 31 red, 32 green, 33 white dragon,
// 34-37 flowers 1-4, 38-41 seasons 1-4. Player 0 is you; play goes 0 1 2 3 (Ana, Mei, Kenji).
#include <PalmOS.h>
#include "resource.h"
#include "../kui.h"
#include "tiles.h"

#define CREATOR 'KmjH'
#ifndef AUTOPLAY
#define AUTOPLAY 0   // 1: the computer plays your seat too (tests)
#endif
#define NONE 0xff
#define MINFAAN 3

enum { CHOW, PUNG, KONG };
typedef struct { UInt8 type, tile, from, hidden; } Meld;
typedef struct { UInt8 c[34]; Meld m[4]; UInt8 nm, flowers, nriver; UInt8 river[40]; Int16 score; } Player;   // river: 0x80 = claimed
enum { M_TURN, M_CLAIM, M_END, M_OVER };
enum { N_DRAW, N_AI, N_AIDISC, N_RESOLVE };
typedef struct {
  UInt16 version;
  UInt8 wall[144], wpos, wend;
  Player p[4];
  UInt8 dealer, round, rounds, hands, mode, coach;
  UInt8 drawn[4], repl;                          // the tile each player drew last (NONE after a claim); drawn on a replacement
  UInt8 next, np, nt, passed;                    // what the engine does next
  UInt8 ctile, cfrom, copt, chows[3];            // the discard you may claim, and how
  UInt8 winner, wfrom, wtile, faan, nitems, items[16][2];
  Int16 pay[4];
  char log[64];
} Game;
#define VERSION 3
static Game g;
static UInt8 sel = NONE;          // the lifted tile in your hand (index in the shown order)
static Boolean rules;             // the rules page is open
static UInt8 rulesPage;
enum { O_WIN = 1, O_PUNG = 2, O_KONG = 4, O_CHOW = 8 };

static const char *names[4] = { "You", "Ana", "Mei", "Kenji" };
static const char *winds[4] = { "East", "South", "West", "North" };
static const Int16 table[11] = { 1, 2, 4, 8, 16, 24, 32, 48, 64, 96, 128 };

// ------------------------------------------------------------------ tile words
static void tileName(UInt8 t, char *b) {
  static const char *suit[3] = { "character", "dot", "bamboo" };
  static const char *hon[7] = { "East", "South", "West", "North", "Red dragon", "Green dragon", "White dragon" };
  if (t < 27) StrPrintF(b, "%d %s%s", t % 9 + 1, suit[t / 9], (t % 9 && t < 18) ? "s" : "");
  else if (t < 34) StrCopy(b, hon[t - 27]);
  else StrPrintF(b, "%s %d", t < 38 ? "Flower" : "Season", (t - 34) % 4 + 1);
}
static UInt8 seat(UInt8 p) { return (UInt8)((p + 4 - g.dealer) % 4); }

// ------------------------------------------------------------------ the wall
static UInt8 rnd(UInt16 n) { return (UInt8)(SysRandom(0) % n); }
static UInt8 take(UInt8 p, Boolean fromEnd) {   // a tile into p's hand; flowers are put aside and replaced
  for (;;) {
    UInt8 t;
    if (g.wpos >= g.wend) return NONE;
    t = fromEnd ? g.wall[--g.wend] : g.wall[g.wpos++];
    if (t >= 34) { g.p[p].flowers |= (UInt8)(1 << (t - 34)); fromEnd = true; g.repl = 1; continue; }
    g.p[p].c[t]++;
    return t;
  }
}
static UInt16 left(void) { return g.wend - g.wpos; }

static void dealHand(void) {
  UInt16 i, k = 0;
  UInt8 p;
  for (i = 0; i < 34; i++) { g.wall[k++] = (UInt8)i; g.wall[k++] = (UInt8)i; g.wall[k++] = (UInt8)i; g.wall[k++] = (UInt8)i; }
  for (i = 34; i < 42; i++) g.wall[k++] = (UInt8)i;
  for (i = 143; i > 0; i--) { UInt8 j = (UInt8)(SysRandom(0) % (i + 1)), t = g.wall[i]; g.wall[i] = g.wall[j]; g.wall[j] = t; }
  g.wpos = 0; g.wend = 144;
  for (p = 0; p < 4; p++) { Int16 s = g.p[p].score; MemSet(&g.p[p], sizeof(Player), 0); g.p[p].score = s; g.drawn[p] = NONE; }
  for (i = 0; i < 13; i++) for (p = 0; p < 4; p++) take(p, false);
  g.repl = 0; g.passed = 0; g.winner = NONE; g.log[0] = 0;
  g.next = N_DRAW; g.np = g.dealer;
  sel = NONE;
}
static void newGame(void) {
  UInt8 c = g.coach, r = g.rounds;
  MemSet(&g, sizeof(g), 0);
  g.version = VERSION; g.coach = c; g.rounds = r ? r : 1;
  g.p[0].score = g.p[1].score = g.p[2].score = g.p[3].score = 1000;
  g.dealer = 0; g.round = 0;
  dealHand();
}

// ------------------------------------------------------------------ hands: shanten (tiles from ready; 0 = ready, -1 = complete)
static Int8 best;
static void scan(UInt8 *c, Int16 i, Int8 sets, Int8 part, Int8 head) {
  Int8 p;
  while (i < 34 && !c[i]) i++;
  if (i >= 34) { p = part; if (sets + p > 4) p = 4 - sets; if (8 - 2 * sets - p - head < best) best = 8 - 2 * sets - p - head; return; }
  if (8 - 2 * sets - (4 - sets) - 1 >= best) return;   // even the best case can't beat what we have
  if (c[i] >= 3) { c[i] -= 3; scan(c, i, sets + 1, part, head); c[i] += 3; }
  if (i < 27 && i % 9 <= 6 && c[i + 1] && c[i + 2]) { c[i]--; c[i + 1]--; c[i + 2]--; scan(c, i, sets + 1, part, head); c[i]++; c[i + 1]++; c[i + 2]++; }
  if (c[i] >= 2) {
    c[i] -= 2;
    if (!head) scan(c, i, sets, part, 1);
    scan(c, i, sets, part + 1, head);
    c[i] += 2;
  }
  if (i < 27 && i % 9 <= 7 && c[i + 1]) { c[i]--; c[i + 1]--; scan(c, i, sets, part + 1, head); c[i]++; c[i + 1]++; }
  if (i < 27 && i % 9 <= 6 && c[i + 2]) { c[i]--; c[i + 2]--; scan(c, i, sets, part + 1, head); c[i]++; c[i + 2]++; }
  c[i]--; scan(c, i + 1, sets, part, head); c[i]++;
}
static Int8 shanten(UInt8 *c, UInt8 melds) {
  UInt8 i, pairs = 0, kinds = 0, orph = 0, opair = 0;
  Int8 s;
  best = 8 - 2 * (Int8)melds;
  scan(c, 0, (Int8)melds, 0, 0);
  if (melds) return best;
  for (i = 0; i < 34; i++) if (c[i]) { kinds++; if (c[i] >= 2) pairs++; }
  s = 6 - pairs + (kinds < 7 ? 7 - kinds : 0);
  if (s < best) best = s;
  for (i = 0; i < 34; i++) if ((i >= 27 || i % 9 == 0 || i % 9 == 8) && c[i]) { orph++; if (c[i] >= 2) opair = 1; }
  s = 13 - orph - opair;
  if (s < best) best = s;
  return best;
}

// ------------------------------------------------------------------ scoring (faan) of a complete hand
enum { F_SELF, F_CONC, F_CHOWS, F_PUNGS, F_MIXED, F_PURE, F_HONORS, F_DRAGON, F_SEAT, F_ROUND, F_SMALL3, F_BIG3, F_SMALL4, F_BIG4,
       F_7PAIRS, F_13, F_FLOWER, F_NOFLOWER, F_LAST, F_REPL, F_N };
static const char *fname[F_N] = { "Self-drawn", "Concealed hand", "All chows", "All pungs", "Mixed one suit", "Pure one suit", "All honours",
  "Pung of dragons", "Pung of your seat wind", "Pung of the round wind", "Small three dragons", "Big three dragons", "Small four winds",
  "Big four winds", "Seven pairs", "Thirteen orphans", "Your own flower", "No flowers", "Win on the last tile", "Win on a replacement tile" };
typedef struct { UInt8 type, tile; } Set;
static Set sets[4];
static UInt8 nsets;
static UInt8 sp;            // the scored player
static Boolean sSelf, sConc;
static UInt8 fItems[16][2], fN, bestItems[16][2], bestN;
static Int16 fBest;

static void add(UInt8 id, UInt8 n) { if (fN < 16) { fItems[fN][0] = id; fItems[fN][1] = n; fN++; } }
static void common(UInt8 suits, Boolean honors) {   // flowers, self-drawn and the rest that don't depend on the sets
  Player *q = &g.p[sp];
  UInt8 s = seat(sp);
  if (sSelf) add(F_SELF, 1);
  if (sConc && !sSelf) add(F_CONC, 1);
  if (!q->flowers) add(F_NOFLOWER, 1);
  else { UInt8 n = ((q->flowers >> s) & 1) + ((q->flowers >> (4 + s)) & 1); if (n) add(F_FLOWER, n); }
  if (!left()) add(F_LAST, 1);
  if (sSelf && g.repl) add(F_REPL, 1);
  if (suits == 0 && honors) add(F_HONORS, 10);
  else if ((suits == 1 || suits == 2 || suits == 4)) add(honors ? F_MIXED : F_PURE, honors ? 3 : 7);
}
static Int16 total(void) { Int16 t = 0; UInt8 i; for (i = 0; i < fN; i++) t += fItems[i][1]; return t > 13 ? 13 : t; }
static void keep(void) { Int16 t = total(); if (t > fBest) { fBest = t; MemMove(bestItems, fItems, sizeof(fItems)); bestN = fN; } }
static UInt8 suitBits(UInt8 t, Boolean *hon) { if (t >= 27) { *hon = true; return 0; } return (UInt8)(1 << (t / 9)); }

static void evalSets(UInt8 pair) {
  UInt8 i, chows = 0, dpung = 0, wpung = 0, suits = 0, s = seat(sp);
  Boolean hon = false;
  fN = 0;
  for (i = 0; i < 4; i++) {
    Set *x = &sets[i];
    suits |= suitBits(x->tile, &hon);
    if (x->type == CHOW) { chows++; continue; }
    if (x->tile >= 31) dpung++;
    else if (x->tile >= 27) { wpung++; }
  }
  suits |= suitBits(pair, &hon);
  if (chows == 4) add(F_CHOWS, 1);
  if (!chows) add(F_PUNGS, 3);
  if (dpung == 3) add(F_BIG3, 8);
  else if (dpung == 2 && pair >= 31) add(F_SMALL3, 5);
  else if (dpung) add(F_DRAGON, dpung);
  if (wpung == 4) add(F_BIG4, 13);
  else if (wpung == 3 && pair >= 27 && pair < 31) add(F_SMALL4, 6);
  for (i = 0; i < 4; i++) if (sets[i].type != CHOW && sets[i].tile >= 27 && sets[i].tile < 31 && wpung < 3) {
    if (sets[i].tile - 27 == s) add(F_SEAT, 1);
    if (sets[i].tile - 27 == g.round) add(F_ROUND, 1);
  }
  common(suits, hon);
  keep();
}
static void decomp(UInt8 *c, UInt8 pair) {
  UInt8 i = 0;
  while (i < 34 && !c[i]) i++;
  if (i >= 34) { if (nsets == 4) evalSets(pair); return; }
  if (c[i] >= 3) { c[i] -= 3; sets[nsets].type = PUNG; sets[nsets++].tile = i; decomp(c, pair); nsets--; c[i] += 3; }
  if (i < 27 && i % 9 <= 6 && c[i + 1] && c[i + 2]) {
    c[i]--; c[i + 1]--; c[i + 2]--; sets[nsets].type = CHOW; sets[nsets++].tile = i; decomp(c, pair); nsets--; c[i]++; c[i + 1]++; c[i + 2]++;
  }
}
// the best faan of p's hand c (14 tiles with the winning one), -1 when it isn't complete; the items are kept in bestItems
static Int16 score(UInt8 p, UInt8 *c, Boolean self) {
  UInt8 i, k, cc[34], pairs = 0, kinds = 0;
  Player *q = &g.p[p];
  sp = p; sSelf = self; fBest = -1; bestN = 0;
  sConc = true;
  for (i = 0; i < q->nm; i++) if (!q->m[i].hidden) sConc = false;
  MemMove(cc, c, 34);
  for (k = 0; k < 34; k++) if (cc[k] >= 2) {   // a pair, then four sets
    cc[k] -= 2;
    nsets = 0;
    for (i = 0; i < q->nm; i++) { sets[nsets].type = q->m[i].type == CHOW ? CHOW : PUNG; sets[nsets++].tile = q->m[i].tile; }
    decomp(cc, k);
    cc[k] += 2;
  }
  if (!q->nm) {
    Boolean hon = false;
    UInt8 suits = 0, orph = 0, op = 0;
    for (k = 0; k < 34; k++) if (c[k]) { kinds++; if (c[k] == 2) pairs++; suits |= suitBits(k, &hon); }
    if (pairs == 7) { fN = 0; add(F_7PAIRS, 4); common(suits, hon); keep(); }
    for (k = 0; k < 34; k++) if ((k >= 27 || k % 9 == 0 || k % 9 == 8) && c[k]) { orph++; if (c[k] == 2) op++; }
    if (orph == 13 && op == 1) { fN = 0; add(F_13, 13); keep(); fBest = 13; }
  }
  return fBest;
}
static Int16 winFaan(UInt8 p, UInt8 t, Boolean self) {   // the faan if p completes the hand with t (t not in the hand yet unless self)
  UInt8 c[34];
  MemMove(c, g.p[p].c, 34);
  if (!self) c[t]++;
  return score(p, c, self);
}

// ------------------------------------------------------------------ what each player can see
static UInt8 unseen(UInt8 p, UInt8 t) {
  Int16 n = 4 - g.p[p].c[t];
  UInt8 i, j;
  for (i = 0; i < 4; i++) {
    Player *q = &g.p[i];
    for (j = 0; j < q->nriver; j++) if (q->river[j] == t) n--;
    for (j = 0; j < q->nm; j++) {
      Meld *m = &q->m[j];
      if (m->type == CHOW) { if (t >= m->tile && t <= m->tile + 2) n--; }
      else if (m->tile == t) n -= m->type == KONG ? 4 : 3;
    }
  }
  return n < 0 ? 0 : (UInt8)n;
}
static UInt16 useful(UInt8 p, UInt8 *c, UInt8 melds, Int8 sh, UInt8 *waits, UInt8 *nw) {   // tiles that bring the hand closer
  UInt16 n = 0;
  UInt8 k;
  if (nw) *nw = 0;
  for (k = 0; k < 34; k++) {
    if (c[k] >= 4) continue;
    c[k]++;
    if (shanten(c, melds) < sh) { n += unseen(p, k); if (waits && *nw < 9) waits[(*nw)++] = k; }
    c[k]--;
  }
  return n;
}
static Boolean valueTile(UInt8 p, UInt8 t) { return t >= 31 || (t >= 27 && (t - 27 == seat(p) || t - 27 == g.round)); }
static UInt8 mainSuit(UInt8 p, UInt8 *count) {   // the suit p holds most of, melds included
  UInt8 n[3] = { 0, 0, 0 }, i, s = 0;
  Player *q = &g.p[p];
  for (i = 0; i < 27; i++) n[i / 9] += q->c[i];
  for (i = 0; i < q->nm; i++) if (q->m[i].tile < 27) n[q->m[i].tile / 9] += 3;
  if (n[1] > n[s]) s = 1;
  if (n[2] > n[s]) s = 2;
  if (count) { *count = n[s]; for (i = 27; i < 34; i++) *count += q->c[i]; }
  return s;
}
static Boolean threat(UInt8 p, UInt8 o) {   // o may be ready: three sets out, or two late in the hand
  return o != p && (g.p[o].nm >= 3 || (g.p[o].nm >= 2 && left() < 30));
}
static Boolean inRiver(UInt8 o, UInt8 t) { UInt8 j; for (j = 0; j < g.p[o].nriver; j++) if ((g.p[o].river[j] & 0x7f) == t) return true; return false; }

// the discard p should make, and how good it is (shanten, useful tiles)
static UInt8 chooseDiscard(UInt8 p, Int8 *shOut, UInt16 *ukOut, Boolean defend) {
  Player *q = &g.p[p];
  Int32 bestScore = -0x7fffffff;
  UInt8 t, bt = NONE, cnt, ms = mainSuit(p, &cnt), o;
  Int8 bsh = 9;
  UInt16 buk = 0;
  for (t = 0; t < 34; t++) {
    Int8 sh;
    UInt16 uk;
    Int32 sc;
    if (!q->c[t]) continue;
    q->c[t]--;
    sh = shanten(q->c, q->nm);
    uk = useful(p, q->c, q->nm, sh, NULL, NULL);
    q->c[t]++;
    sc = -(Int32)sh * 10000 + uk * 10;
    if (valueTile(p, t) && q->c[t] >= 2) sc -= 600;                   // keep pairs of dragons and own winds: they make faan
    if (cnt >= 9 && t < 27 && t / 9 != ms) sc += 150;                  // going for one suit: off-suit tiles go first
    if (t >= 27 && q->c[t] == 1 && !valueTile(p, t)) sc += 40;         // lone guest winds are worth little
    if (defend && sh >= 1) for (o = 0; o < 4; o++) if (threat(p, o)) { if (inRiver(o, t)) sc += sh >= 2 ? 30000 : 3000; }
    if (sc > bestScore) { bestScore = sc; bt = t; bsh = sh; buk = uk; }
  }
  if (shOut) *shOut = bsh;
  if (ukOut) *ukOut = buk;
  return bt;
}

// ------------------------------------------------------------------ actions
static void say(const char *who, const char *what, UInt8 t) {
  char n[24];
  tileName(t, n);
  StrPrintF(g.log, "%s %s %s.", who, what, n);
}
static void discard(UInt8 p, UInt8 t) {
  Player *q = &g.p[p];
  q->c[t]--;
  if (q->nriver < 40) q->river[q->nriver++] = t;
  g.drawn[p] = NONE; g.repl = 0;
  say(names[p], p ? "discards" : "discard", t);
  g.next = N_RESOLVE; g.np = p; g.nt = t; g.passed = 0;
}
static void meld(UInt8 p, UInt8 type, UInt8 t, UInt8 from, UInt8 hidden) {
  Player *q = &g.p[p];
  Meld *m = &q->m[q->nm++];
  m->type = type; m->tile = t; m->from = from; m->hidden = hidden;
}
static void claim(UInt8 r, UInt8 type, UInt8 base) {   // r takes the last discard
  Player *f = &g.p[g.np], *q = &g.p[r];
  UInt8 t = g.nt;
  f->river[f->nriver - 1] |= 0x80;
  if (type == CHOW) { UInt8 i; for (i = 0; i < 3; i++) if (base + i != t) q->c[base + i]--; meld(r, CHOW, base, g.np, 0); }
  else { q->c[t] -= type == KONG ? 3 : 2; meld(r, type, t, g.np, 0); }
  say(names[r], type == CHOW ? (r ? "chows" : "chow") : type == PUNG ? (r ? "pungs" : "pung") : (r ? "kongs" : "kong"), t);
  g.drawn[r] = NONE;
  if (type == KONG) { g.next = N_DRAW; g.np = r; g.repl = 1; return; }
  if (r) { g.next = N_AIDISC; g.np = r; }
  else { g.mode = M_TURN; g.next = N_AIDISC; g.np = 0; sel = NONE; }
}
static UInt8 kongOption(UInt8 p, UInt8 *added) {   // a concealed kong, or a pung that can become a kong
  Player *q = &g.p[p];
  UInt8 t, i;
  for (t = 0; t < 34; t++) {
    if (q->c[t] == 4) { *added = 0; return t; }
    if (q->c[t] == 1) for (i = 0; i < q->nm; i++) if (q->m[i].type == PUNG && q->m[i].tile == t) { *added = 1; return t; }
  }
  return NONE;
}
static void doKong(UInt8 p, UInt8 t, UInt8 added) {
  Player *q = &g.p[p];
  UInt8 i;
  if (added) { q->c[t] = 0; for (i = 0; i < q->nm; i++) if (q->m[i].type == PUNG && q->m[i].tile == t) q->m[i].type = KONG; }
  else { q->c[t] = 0; meld(p, KONG, t, p, 1); }
  say(names[p], p ? "declares a kong of" : "declare a kong of", t);
  g.next = N_DRAW; g.np = p; g.repl = 1; g.drawn[p] = NONE;
}

static void endHand(UInt8 w, UInt8 from, UInt8 t) {
  UInt8 i;
  MemSet(g.pay, sizeof(g.pay), 0);
  g.winner = w; g.wfrom = from; g.wtile = t; g.mode = M_END; sel = NONE;
  if (w != NONE) {
    Int16 f, base;
    UInt8 c[34];
    MemMove(c, g.p[w].c, 34);
    if (from != NONE) c[t]++;
    f = score(w, c, from == NONE);
    g.faan = (UInt8)f; g.nitems = bestN; MemMove(g.items, bestItems, sizeof(bestItems));
    base = table[f > 10 ? 10 : f];
    for (i = 0; i < 4; i++) if (i != w) {
      Int16 v = (from == NONE || from == i) ? 2 * base : base;
      g.pay[i] -= v; g.pay[w] += v;
    }
    for (i = 0; i < 4; i++) g.p[i].score += g.pay[i];
    if (from != NONE) { Player *f2 = &g.p[from]; if (f2->nriver) f2->river[f2->nriver - 1] |= 0x80; g.p[w].c[t]++; }
  }
}
static void nextHand(void) {
  if (g.winner != NONE && g.winner != g.dealer) {
    g.dealer = (g.dealer + 1) % 4;
    if (g.dealer == 0) g.round++;
  }
  g.hands++;
  if (g.round >= g.rounds) { g.mode = M_OVER; return; }
  dealHand();
}

static Int8 afterMeld(UInt8 r, UInt8 t, UInt8 type, UInt8 base);
// the user's choices on a discard
static void userOptions(UInt8 q, UInt8 t) {
  Player *me = &g.p[0];
  g.copt = 0; g.chows[0] = g.chows[1] = g.chows[2] = NONE;
  if (winFaan(0, t, false) >= MINFAAN) g.copt |= O_WIN;
  if (me->c[t] >= 2) g.copt |= O_PUNG;
  if (me->c[t] >= 3) g.copt |= O_KONG;
  if (q == 3 && t < 27) {
    UInt8 n = 0, b;
    for (b = (t % 9 >= 2 ? t - 2 : t - t % 9); b <= t && b % 9 <= 6; b++) {
      UInt8 i, ok = 1;
      if (b / 9 != t / 9) continue;
      for (i = 0; i < 3; i++) if (b + i != t && !me->c[b + i]) ok = 0;
      if (ok && n < 3 && afterMeld(0, t, CHOW, b) < shanten(me->c, me->nm)) { g.chows[n++] = b; g.copt |= O_CHOW; }   // only chows that help
    }
  }
}
static Int8 afterMeld(UInt8 r, UInt8 t, UInt8 type, UInt8 base) {   // tiles from ready after the meld and the best discard
  Player *q = &g.p[r];
  Int8 after;
  UInt8 i;
  if (type == CHOW) { for (i = 0; i < 3; i++) if (base + i != t) q->c[base + i]--; }
  else q->c[t] -= 2;
  q->nm++;
  { UInt8 k; after = 9; for (k = 0; k < 34; k++) if (q->c[k]) { Int8 s; q->c[k]--; s = shanten(q->c, q->nm); q->c[k]++; if (s < after) after = s; } }
  q->nm--;
  if (type == CHOW) { for (i = 0; i < 3; i++) if (base + i != t) q->c[base + i]++; }
  else q->c[t] += 2;
  return after;
}
static Boolean aiWantsMeld(UInt8 r, UInt8 t, UInt8 type, UInt8 base) {   // does the meld bring r closer, and is it worth it?
  Player *q = &g.p[r];
  Int8 before = shanten(q->c, q->nm), after = afterMeld(r, t, type, base);
  UInt8 cnt, ms = mainSuit(r, &cnt);
  if (after >= before) return false;
  if (valueTile(r, t)) return true;                                  // a pung that brings faan
  if (cnt >= 10 && (t >= 27 || t / 9 == ms)) return true;            // on the way to one suit
  { UInt8 pairs = 0, k; for (k = 0; k < 34; k++) if (q->c[k] >= 2) pairs++; if (type != CHOW && pairs + q->nm >= 4) return true; }   // all pungs
  return before >= 3 && type != CHOW && left() < 50;                 // late and far: speed up
}

// ------------------------------------------------------------------ the engine: runs the computer players until you are needed
static void run(void) {
  UInt16 guard = 0;
  while (g.mode != M_END && g.mode != M_OVER && guard++ < 2000) {
    UInt8 p = g.np;
    Player *q = &g.p[p];
    if (g.next == N_DRAW) {
      UInt8 t = take(p, g.repl);
      if (t == NONE) { StrCopy(g.log, "The wall is empty: a draw."); endHand(NONE, NONE, NONE); return; }
      g.drawn[p] = t;
      if (!p && !AUTOPLAY) { g.mode = M_TURN; sel = NONE; return; }
      g.next = N_AI;
      continue;
    }
    if (g.next == N_AI || g.next == N_AIDISC) {
      Int8 sh;
      UInt8 t, added;
      if (!p && !AUTOPLAY) { g.mode = M_TURN; return; }
      if (g.next == N_AI) {
        if (score(p, q->c, true) >= MINFAAN) { endHand(p, NONE, g.drawn[p]); return; }
        t = kongOption(p, &added);
        if (t != NONE) {
          Int8 s0 = shanten(q->c, q->nm), s1;
          UInt8 save[34];
          MemMove(save, q->c, 34); q->c[t] = 0;
          s1 = shanten(q->c, (UInt8)(q->nm + (added ? 0 : 1)));
          MemMove(q->c, save, 34);
          if (s1 <= s0) { doKong(p, t, added); continue; }
        }
      }
      t = chooseDiscard(p, &sh, NULL, true);
      discard(p, t);
      continue;
    }
    if (g.next == N_RESOLVE) {
      UInt8 d = g.np, t = g.nt, i, r, aiWin = NONE, aiPung = NONE, aiChow = NONE, chowBase = NONE;
      Boolean userAsked = !AUTOPLAY && !(g.passed & 1) && d != 0;
      for (i = 1; i < 4; i++) {   // wins, nearest first
        r = (d + i) % 4;
        if ((r || AUTOPLAY) && winFaan(r, t, false) >= MINFAAN) { aiWin = r; break; }
        if (!r && userAsked) { userOptions(d, t); if (g.copt & O_WIN) break; }
      }
      if (userAsked) userOptions(d, t);
      if (aiWin != NONE) {
        Boolean userFirst = (g.copt & O_WIN) && userAsked && ((0 + 4 - d) % 4) < ((aiWin + 4 - d) % 4);
        if (!userFirst) { say(names[aiWin], "wins on", t); endHand(aiWin, d, t); return; }
      }
      for (r = AUTOPLAY ? 0 : 1; r < 4; r++) if (r != d && g.p[r].c[t] >= 2 && aiWantsMeld(r, t, PUNG, t)) aiPung = r;
      r = (d + 1) % 4;
      if ((r || AUTOPLAY) && t < 27 && aiPung == NONE) {
        UInt8 b;
        for (b = (t % 9 >= 2 ? t - 2 : t - t % 9); b <= t && b % 9 <= 6 && aiChow == NONE; b++) {
          UInt8 k, ok = 1;
          if (b / 9 != t / 9) continue;
          for (k = 0; k < 3; k++) if (b + k != t && !g.p[r].c[b + k]) ok = 0;
          if (ok && aiWantsMeld(r, t, CHOW, b)) { aiChow = r; chowBase = b; }
        }
      }
      if (userAsked) {
        UInt8 o = g.copt;
        if (aiPung != NONE) o &= O_WIN;                     // their pung beats your chow
        if (o) { g.copt = o; g.ctile = t; g.cfrom = d; g.mode = M_CLAIM; return; }
      }
      if (aiPung != NONE) { claim(aiPung, g.p[aiPung].c[t] >= 3 && valueTile(aiPung, t) ? KONG : PUNG, t); continue; }
      if (aiChow != NONE) { claim(aiChow, CHOW, chowBase); continue; }
      g.next = N_DRAW; g.np = (d + 1) % 4; g.repl = 0;
      continue;
    }
  }
}

// ------------------------------------------------------------------ drawing
static void blit(const unsigned char *bm, UInt8 bpr, UInt8 fw, UInt8 fh, Coord x, Coord y) {
  UInt8 r, cx;
  for (r = 0; r < fh; r++) {
    const unsigned char *row = bm + r * bpr;
    cx = 0;
    while (cx < fw) {
      UInt8 s;
      while (cx < fw && !(row[cx >> 3] & (0x80 >> (cx & 7)))) cx++;
      if (cx >= fw) break;
      s = cx;
      while (cx < fw && (row[cx >> 3] & (0x80 >> (cx & 7)))) cx++;
      kFill(x + s, y + r, cx - s, 1, true);
    }
  }
}
// a tile: big (hand) or not; thick: lifted or the newest discard; t NONE = the back
static void tile(UInt8 t, Coord x, Coord y, Boolean big, Boolean thick) {
  Coord w = big ? TLW : TMW, h = big ? TLH : TMH, b = thick ? 2 : 1;
  kFill(x + 1, y, w - 2, h, true); kFill(x, y + 1, w, h - 2, true);
  if (t == NONE) { UInt8 i; for (i = 4; i < h - 3; i += 4) kFill(x + 3, y + i, w - 6, 1, false); return; }
  kFill(x + b, y + b, w - 2 * b, h - 2 * b, false);
  if (big) blit(faceL[t], FLB, FLW, FLH, x + 2, y + 2);
  else blit(faceM[t], FMB, FMW, FMH, x + 2, y + 2);
}
static Coord meldsAt(UInt8 p, Coord x, Coord y) {   // a player's melds as small tiles; returns where they end
  Player *q = &g.p[p];
  UInt8 i, k;
  for (i = 0; i < q->nm; i++) {
    Meld *m = &q->m[i];
    for (k = 0; k < (m->type == KONG ? 4 : 3); k++) {
      UInt8 t = m->type == CHOW ? m->tile + k : m->tile;
      tile((m->hidden && (k == 0 || k == 3)) ? NONE : t, x, y, false, false);
      x += TMW;
    }
    x += 5;
  }
  return x;
}

static Coord maxY = 0x7fff;   // lines below this aren't drawn
static void wrapLines(const char *t, Coord x, Coord *y, Coord w, FontID f) {
  UInt16 len = StrLen(t);
  FntSetFont(f);
  while (len && *y + FntLineHeight() <= maxY) {
    UInt16 k = FntWordWrap(t, w), n = k;
    if (!k) break;
    while (n && (t[n - 1] == '\n' || t[n - 1] == ' ')) n--;
    WinDrawChars(t, n, x, *y);
    t += k; len -= k; *y += FntLineHeight();
    while (len && *t == ' ') { t++; len--; }
  }
}

static UInt8 shown[14], nshown;   // your concealed tiles in the order drawn (drawn tile last)
static void buildShown(void) {
  UInt8 t, k, d = g.mode == M_TURN ? g.drawn[0] : NONE;
  Boolean skipped = false;
  nshown = 0;
  for (t = 0; t < 34; t++) for (k = 0; k < g.p[0].c[t]; k++) {
    if (t == d && !skipped) { skipped = true; continue; }   // keep one aside to show it separately
    if (nshown < 14) shown[nshown++] = t;
  }
  if (g.mode == M_TURN && g.drawn[0] != NONE && nshown < 14) shown[nshown++] = g.drawn[0];
}
static Coord handX(UInt8 i) {
  Boolean gap = g.mode == M_TURN && g.drawn[0] != NONE;
  Coord tw = nshown * (TLW + 1) + (gap ? 6 : 0), x0 = (W - tw) / 2;
  return x0 + i * (TLW + 1) + (gap && i == nshown - 1 ? 6 : 0);
}

static void scoresLine(char *b) {
  StrPrintF(b, "%s round \x95 wall %u", winds[g.round], left());
}

static void drawRow(UInt8 p, Coord y) {   // name, melds | discards (newest right, marked)
  Player *q = &g.p[p];
  char t[64];
  Coord x;
  UInt8 i, nf = 0, first, room;
  for (i = 0; i < 8; i++) if (q->flowers & (1 << i)) nf++;
  StrPrintF(t, "%s", names[p]);
  kText(t, 6, y, boldFont, false);
  StrPrintF(t, "%s%s%s \x95 %d", winds[seat(p)], p == g.dealer ? ", deals" : "", nf ? (nf == 1 ? " \x95 1 flower" : " \x95 flowers") : "", q->score);
  kText(t, 12 + kTextW(names[p], boldFont), y, stdFont, false);
  y += 20;
  x = meldsAt(p, 6, y);
  if (q->nm) { Coord k; for (k = y; k < y + TMH; k += 3) WinDrawPixel(x, k); x += 6; }
  room = (UInt8)((W - 6 - x) / TMW);
  first = q->nriver > room ? q->nriver - room : 0;
  for (i = first; i < q->nriver; i++) {
    UInt8 t2 = q->river[i] & 0x7f;
    Boolean newest = g.mode == M_CLAIM && p == g.cfrom && i == q->nriver - 1;
    tile(t2, x, y, false, newest);
    if (q->river[i] & 0x80) { kFill(x + 3, y + TMH / 2, TMW - 6, 2, true); }   // taken by someone: struck through
    x += TMW;
  }
}

// the coach: what you'd best do now
static void coachText(char *a, char *b, char *c, UInt8 *waits, UInt8 *nw, UInt8 *suggest) {
  Player *me = &g.p[0];
  char n[24];
  Int8 sh;
  UInt16 uk;
  UInt8 t, o;
  a[0] = b[0] = c[0] = 0; *nw = 0; *suggest = NONE;
  if (g.mode == M_CLAIM) {
    Int8 s0 = shanten(me->c, me->nm);
    tileName(g.ctile, n);
    if (g.copt & O_WIN) { Int16 f = winFaan(0, g.ctile, false); StrPrintF(a, "Mahjong! %s completes your hand: %d faan.", n, f); return; }
    if (g.copt & (O_PUNG | O_CHOW)) {
      Boolean v = valueTile(0, g.ctile);
      Int8 after = 9;
      UInt8 k;
      if (g.copt & O_PUNG) {
        me->c[g.ctile] -= 2; me->nm++;
        for (k = 0; k < 34; k++) if (me->c[k]) { Int8 s; me->c[k]--; s = shanten(me->c, me->nm); me->c[k]++; if (s < after) after = s; }
        me->nm--; me->c[g.ctile] += 2;
        StrPrintF(a, "Pung: %s%s.", after < s0 ? "a step closer" : "no closer", v ? " and +1 faan" : "");
      } else {
        UInt8 bb = g.chows[0], i;
        for (i = 0; i < 3; i++) if (bb + i != g.ctile) me->c[bb + i]--;
        me->nm++;
        for (k = 0; k < 34; k++) if (me->c[k]) { Int8 s; me->c[k]--; s = shanten(me->c, me->nm); me->c[k]++; if (s < after) after = s; }
        me->nm--;
        for (i = 0; i < 3; i++) if (bb + i != g.ctile) me->c[bb + i]++;
        StrPrintF(a, "Chow: %s.", after < s0 ? "a step closer" : "no closer");
      }
      { Boolean conc = true; UInt8 i; for (i = 0; i < me->nm; i++) if (!me->m[i].hidden) conc = false;
        if (conc) StrCopy(b, "Passing keeps your hand concealed (+1 faan)."); }
    }
    return;
  }
  if (g.mode != M_TURN) return;
  if (score(0, me->c, true) >= 0) {
    Int16 f = fBest;
    if (f >= MINFAAN) StrPrintF(a, "Mahjong! Tap Mahjong to win: %d faan.", f);
    else StrPrintF(a, "Complete, but only %d faan: %d needed. Keep playing.", f, MINFAAN);
    if (f >= MINFAAN) return;
  }
  t = chooseDiscard(0, &sh, &uk, true);
  *suggest = t;
  tileName(t, n);
  if (!a[0]) {
    if (sh == 0) StrPrintF(a, "Discard %s and you are ready.", n);
    else StrPrintF(a, "Discard %s: then %d tile%s from ready.", n, sh, sh == 1 ? "" : "s");
  }
  me->c[t]--;
  if (sh == 0) {
    UInt8 i, good = 0, self = 0;
    Int16 un = 0;
    useful(0, me->c, me->nm, 0, waits, nw);
    for (i = 0; i < *nw; i++) {
      Int16 f = winFaan(0, waits[i], false);
      un += unseen(0, waits[i]);
      if (f >= MINFAAN) good++;
      else { me->c[waits[i]]++; if (score(0, me->c, true) >= MINFAAN) self++; me->c[waits[i]]--; }
    }
    if (good == *nw) StrPrintF(b, "Waiting on %d kind%s, %d still unseen. Every win has %d faan or more.", *nw, *nw == 1 ? "" : "s", un, MINFAAN);
    else if (good) StrPrintF(b, "Waiting on %d kinds, %d unseen. Only some reach %d faan: those marked.", *nw, un, MINFAAN);
    else if (self) StrPrintF(b, "Waiting, %d unseen, but a discard gives under %d faan: you must draw it yourself.", un, MINFAAN);
    else StrPrintF(b, "Waiting, but no win reaches %d faan yet. Look for a pung of dragons or your wind, or one suit.", MINFAAN);
  } else StrPrintF(b, "%u tiles would help.", useful(0, me->c, me->nm, sh, NULL, NULL));
  me->c[t]++;
  for (o = 1; o < 4; o++) if (threat(0, o)) {
    StrPrintF(c, "Careful: %s shows %d sets and may be ready. Tiles %s has discarded are safe%s.", names[o], g.p[o].nm, o == 3 ? "he" : "she", inRiver(o, t) ? ", like this one" : "");
    break;
  }
  if (!c[0]) {
    UInt8 cnt, ms;
    for (o = 1; o < 4 && !c[0]; o++) if (g.p[o].nm >= 2) {
      UInt8 i, same = 1, s0 = g.p[o].m[0].tile < 27 ? g.p[o].m[0].tile / 9 : 9;
      for (i = 1; i < g.p[o].nm; i++) if (g.p[o].m[i].tile < 27 && g.p[o].m[i].tile / 9 != s0) same = 0;
      if (same && s0 < 3) { static const char *sn[3] = { "characters", "dots", "bamboo" };
        StrPrintF(c, "%s's sets are all %s: %s may be collecting them. Hold back %s.", names[o], sn[s0], o == 3 ? "he" : "she", sn[s0]); }
    }
    ms = mainSuit(0, &cnt);
    if (!c[0] && cnt >= 9 && !g.p[0].nm) { static const char *sn[3] = { "characters", "dots", "bamboo" };
      StrPrintF(c, "Idea: you hold %d %s and honours. One suit is worth 3 faan, or 7 without honours.", cnt, sn[ms]); }
  }
}

static void draw(void) {
  char t[64], a[96], b[128], c[128];
  UInt8 i, waits[9], nw, suggest;
  Coord y, yh, x;
  KButton *k;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (rules) {
    static const char *pages[2] = {
      "Each player has 13 tiles. In turn you draw one and discard one. A complete hand is four sets and a pair: a chow (three in a row of one suit), a pung (three alike) or a kong (four alike, which draws a replacement).\n\n"
      "You may take any player's discard for a pung, a kong or to win; a chow only from the player before you (Kenji). Flowers and seasons are put aside and replaced.\n\n"
      "A win needs 3 faan. The dealer is East; the deal passes on when another player wins.",
      "Faan: self-drawn 1, concealed hand 1, all chows 1, pung of dragons 1 each, pung of your seat wind 1, of the round wind 1, your own flower or season 1 each, no flowers 1, last tile 1, replacement tile 1, all pungs 3, mixed one suit 3, seven pairs 4, small three dragons 5, small four winds 6, pure one suit 7, big three dragons 8, all honours 10, thirteen orphans and big four winds 13.\n\n"
      "Points: 3 faan 8, 4 faan 16, 5 faan 24, 6 faan 32, 7 faan 48, 8 faan 64, 9 faan 96, 10 or more 128. The player who discarded the winning tile pays double, the others single; a self-drawn win is paid double by all three." };
    kTitle("Mahjong", rulesPage ? "Rules 2/2" : "Rules 1/2");
    y = KTITLE + 10;
    wrapLines(pages[rulesPage], 10, &y, W - 20, stdFont);
    k = kAdd(30, "Back", 6, H - 40, 70, 34); kDrawButton(k, boldFont);
    k = kAdd(31, rulesPage ? "< Page 1" : "Page 2 >", W - 120, H - 40, 114, 34); kDrawButton(k, boldFont);
    return;
  }
  StrPrintF(t, "%s %d", winds[g.round], g.hands + 1);
  kTitle("Mahjong", g.mode >= M_END ? t : (scoresLine(a), a));
  y = KTITLE + 4;

  if (g.mode == M_OVER) {
    UInt8 order[4] = { 0, 1, 2, 3 }, j;
    for (i = 0; i < 4; i++) for (j = i + 1; j < 4; j++) if (g.p[order[j]].score > g.p[order[i]].score) { UInt8 s = order[i]; order[i] = order[j]; order[j] = s; }
    kText("The game is over.", 10, y + 10, largeBoldFont, false);
    y += 44;
    for (i = 0; i < 4; i++) { StrPrintF(t, "%d. %s", i + 1, names[order[i]]); kText(t, 14, y, order[i] ? stdFont : boldFont, false);
      StrIToA(a, g.p[order[i]].score); kText(a, W - 14 - kTextW(a, boldFont), y, boldFont, false); y += 24; }
    k = kAdd(20, "New game", 6, H - 40, 120, 34); k->inv = true; kDrawButton(k, boldFont);
    return;
  }
  if (g.mode == M_END) {
    char n[24];
    if (g.winner == NONE) kText("A draw: the wall is empty.", 10, y + 6, largeBoldFont, false);
    else {
      if (g.wtile != NONE) tileName(g.wtile, n); else n[0] = 0;
      if (!g.winner) { if (g.wfrom == NONE) StrCopy(t, "Mahjong! Self-drawn."); else StrPrintF(t, "Mahjong! On %s's %s.", names[g.wfrom], n); }
      else if (g.wfrom == NONE) StrPrintF(t, "%s wins, self-drawn.", names[g.winner]);
      else if (g.wfrom == 0) StrPrintF(t, "%s wins on your %s.", names[g.winner], n);
      else StrPrintF(t, "%s wins on %s's %s.", names[g.winner], names[g.wfrom], n);
      kText(t, 10, y + 6, largeBoldFont, false);
      y += 32;
      x = 8;   // the winning hand: concealed tiles, then the melds
      for (i = 0; i < 34; i++) { UInt8 m; for (m = 0; m < g.p[g.winner].c[i]; m++) { tile(i, x, y, false, i == g.wtile && m == 0); x += TMW; } }
      x += 6;
      meldsAt(g.winner, x, y);
      y += TMH + 8;
      for (i = 0; i < g.nitems; i++) {
        StrCopy(a, fname[g.items[i][0]]);
        if (g.items[i][0] == F_DRAGON && g.items[i][1] > 1) StrPrintF(a, "Pungs of dragons (%d)", g.items[i][1]);
        if (g.items[i][0] == F_FLOWER && g.items[i][1] > 1) StrCopy(a, "Your own flower and season");
        kText(a, 12, y, stdFont, false);
        StrPrintF(b, "%d faan", g.items[i][1]); kText(b, W - 12 - kTextW(b, stdFont), y, stdFont, false);
        { Coord d; for (d = 10; d < W - 10; d += 6) WinDrawPixel(d, y + 17); }
        y += 21;
      }
      StrPrintF(b, "%d faan", g.faan); kText("Total", 12, y, boldFont, false); kText(b, W - 12 - kTextW(b, boldFont), y, boldFont, false);
      y += 24;
    }
    y += 6;
    for (i = 0; i < 4; i++) {
      StrPrintF(t, "%s", names[i]); kText(t, 12, y, i ? stdFont : boldFont, false);
      if (g.pay[i]) { StrPrintF(a, "%s%d", g.pay[i] > 0 ? "+" : "", g.pay[i]); kText(a, 200, y, boldFont, false); }
      StrIToA(a, g.p[i].score); kText(a, W - 12 - kTextW(a, stdFont), y, stdFont, false);
      y += 18;
    }
    k = kAdd(21, "Next hand", 6, H - 40, 120, 34); k->inv = true; kDrawButton(k, boldFont);
    kText("Hong Kong rules", W - 8 - kTextW("Hong Kong rules", stdFont), H - 31, stdFont, false);
    return;
  }

  // the table: the three others, then you
  for (i = 1; i < 4; i++) { drawRow(i, y); y += 20 + TMH + 4; }
  drawRow(0, y);
  y += 20 + TMH + 4;
  // the hand and the buttons at the bottom
  buildShown();
  yh = H - 42 - TLH - 4;
  coachText(a, b, c, waits, &nw, &suggest);
  // the box: a claim, the coach, or what happened
  {
    Coord bx = 6, by = y, bw = W - 12, bh = yh - 10 - by, ty = by + 6;
    kFrame(bx, by, bw, bh, 2);
    maxY = by + bh - 4;
    if (g.mode == M_CLAIM) {
      char n[24];
      Coord bxp = bx + 10;
      tileName(g.ctile, n);
      tile(g.ctile, bxp, ty, true, true);
      StrPrintF(t, "%s discards %s.", names[g.cfrom], n);
      kText(t, bxp + TLW + 8, ty + 2, boldFont, false);
      { Coord yy = ty + 20; maxY = by + bh - 46; if (g.coach) { wrapLines(a, bxp + TLW + 8, &yy, bw - TLW - 30, stdFont); if (b[0]) wrapLines(b, bxp + TLW + 8, &yy, bw - TLW - 30, stdFont); } }
      x = bx + 10;
      { Coord by2 = by + bh - 42;
        if (g.copt & O_WIN) { k = kAdd(40, "Mahjong!", x, by2, 96, 34); k->inv = true; kDrawButton(k, boldFont); x += 102; }
        if (g.copt & O_KONG) { k = kAdd(41, "Kong", x, by2, 62, 34); kDrawButton(k, boldFont); x += 68; }
        if (g.copt & O_PUNG) { k = kAdd(42, "Pung", x, by2, 62, 34); k->inv = !(g.copt & O_WIN); kDrawButton(k, boldFont); x += 68; }
        if (g.copt & O_CHOW) for (i = 0; i < 3 && g.chows[i] != NONE; i++) {
          static char lab[3][10];
          StrPrintF(lab[i], "%d-%d-%d", g.chows[i] % 9 + 1, g.chows[i] % 9 + 2, g.chows[i] % 9 + 3);
          k = kAdd((UInt16)(43 + i), lab[i], x, by2, 66, 34); kDrawButton(k, boldFont); x += 72; }
        k = kAdd(46, "Pass", x, by2, 60, 34); kDrawButton(k, boldFont); }
    } else if (g.coach) {
      Coord yy = ty;
      kText("COACH", bx + 10, yy, boldFont, false);
      if (g.log[0]) { FntSetFont(stdFont); WinDrawTruncChars(g.log, StrLen(g.log), bx + 70, yy, bw - 80); }
      yy += 20;
      wrapLines(a, bx + 10, &yy, bw - 20, boldFont);
      if (nw) {   // the waits as tiles, those that reach 3 faan on a discard marked
        x = bx + 10;
        for (i = 0; i < nw && x + TMW < bx + bw - 10; i++) { tile(waits[i], x, yy + 1, false, winFaan(0, waits[i], false) >= MINFAAN); x += TMW + 2; }
        yy += TMH + 4;
      }
      wrapLines(b, bx + 10, &yy, bw - 20, stdFont);
      if (c[0] && yy + 24 < by + bh) { Coord d; for (d = bx + 10; d < bx + bw - 10; d += 6) WinDrawPixel(d, yy + 2); yy += 5; wrapLines(c, bx + 10, &yy, bw - 20, stdFont); }
    } else {
      Coord yy = ty;
      wrapLines(g.log, bx + 10, &yy, bw - 20, boldFont);
    }
    maxY = 0x7fff;
  }
  for (i = 0; i < nshown; i++) tile(shown[i], handX(i), yh + (sel == i ? -6 : 0), true, sel == i);
  if (g.mode == M_TURN) {
    UInt8 added;
    Boolean canWin = score(0, g.p[0].c, true) >= MINFAAN;
    k = kAdd(1, "Discard", 6, H - 40, 86, 34); k->inv = sel != NONE; kDrawButton(k, boldFont);
    if (g.coach) { k = kAdd(2, "Hint", 98, H - 40, 60, 34); kDrawButton(k, boldFont); }
    if (kongOption(0, &added) != NONE && left()) { k = kAdd(3, "Kong", g.coach ? 164 : 98, H - 40, 62, 34); kDrawButton(k, boldFont); }
    if (canWin) { k = kAdd(4, "Mahjong!", W - 102, H - 40, 96, 34); k->inv = true; kDrawButton(k, boldFont); }
    else { k = kAdd(5, "Rules", W - 76, H - 40, 70, 34); kDrawButton(k, boldFont); }
  }
}

// ------------------------------------------------------------------ taps
static void save(void) { PrefSetAppPreferences(CREATOR, 0, VERSION, &g, sizeof(g), false); }
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  UInt8 i;
  if (b) {
    switch (b->id) {
      case 1: if (sel != NONE && g.mode == M_TURN) { discard(0, shown[sel]); sel = NONE; g.mode = M_TURN; run(); } break;
      case 2: { char a[96], bb[128], c[128]; UInt8 w[9], nw, s; coachText(a, bb, c, w, &nw, &s);
        if (s != NONE) { buildShown(); for (i = nshown; i > 0; i--) if (shown[i - 1] == s) { sel = i - 1; break; } } } break;
      case 3: { UInt8 added, t = kongOption(0, &added); if (t != NONE) { doKong(0, t, added); sel = NONE; run(); } } break;
      case 4: endHand(0, NONE, g.drawn[0] != NONE ? g.drawn[0] : NONE); break;
      case 5: rules = true; rulesPage = 0; break;
      case 20: newGame(); run(); break;
      case 21: nextHand(); if (g.mode != M_OVER) { g.mode = M_TURN; run(); } break;
      case 30: rules = false; break;
      case 31: rulesPage = !rulesPage; break;
      case 40: { UInt8 t = g.ctile, f = g.cfrom; g.nt = t; g.np = f; endHand(0, f, t); } break;
      case 41: g.mode = M_TURN; claim(0, KONG, g.ctile); run(); break;
      case 42: g.mode = M_TURN; claim(0, PUNG, g.ctile); break;
      case 43: case 44: case 45: g.mode = M_TURN; claim(0, CHOW, g.chows[b->id - 43]); break;
      case 46: g.passed |= 1; g.mode = M_TURN; g.next = N_RESOLVE; g.np = g.cfrom; g.nt = g.ctile; run(); break;
    }
    save();
    draw();
    return;
  }
  if (g.mode == M_TURN && y > H - 42 - TLH - 14 && y < H - 42) {   // a tile in your hand: lift it, tap again to discard
    buildShown();
    for (i = 0; i < nshown; i++) if (x >= handX(i) && x < handX(i) + TLW + 1) {
      if (sel == i) { discard(0, shown[i]); sel = NONE; run(); save(); }
      else sel = i;
      draw();
      return;
    }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(g);
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  SysRandom(TimGetSeconds());
  if (PrefGetAppPreferences(CREATOR, 0, &g, &size, false) == noPreferenceFound || size != sizeof(g) || g.version != VERSION || AUTOPLAY) {
    MemSet(&g, sizeof(g), 0);
    g.coach = 1; g.rounds = 1;
    newGame();
    run();
  }
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case newCmd: if (kAlert(NewAlert) == 0) { newGame(); run(); } break;
        case coachCmd: g.coach = !g.coach; break;
        case lengthCmd: if (kAlert(LengthAlert) == 0) g.rounds = 1; else g.rounds = 4; break;
        case rulesCmd: rules = true; rulesPage = 0; break;
        case aboutCmd: kAlert(AboutAlert); break;
      }
      save();
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  save();
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
