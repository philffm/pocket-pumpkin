// chess_test.c: chess.h against the known move counts ("perft") and a few games. cc -O2 tools/chess_test.c -o /tmp/ct && /tmp/ct
#include <stdio.h>
#include <string.h>
#include "../pumpkinos-kindle/games/chess.h"
static int bad;
static long perft(const cs_pos *s, int depth) {
  long n = 0;
  int f, t, i;
  for (f = 0; f < 64; f++) if (cs_side(s->b[f / 8][f % 8]) == s->turn) for (t = 0; t < 64; t++) if (cs_legal(s, f, t)) {
    int pawn = (s->b[f / 8][f % 8] | 32) == 'p' && (t < 8 || t >= 56);
    for (i = 0; i < (pawn ? 4 : 1); i++) {
      cs_pos m = cs_after(s, f, t, "qrbn"[i]);
      n += depth > 1 ? perft(&m, depth - 1) : 1;
    }
  }
  return n;
}
static void count(const char *name, const char *rows, int turn, int castle, int ep, int depth, long want) {
  cs_pos s; long got; int r;
  memset(&s, 0, sizeof s);
  for (r = 0; r < 8; r++) memcpy(s.b[r], rows + r * 8, 8);
  s.turn = turn; s.castle = castle; s.ep = ep;
  got = perft(&s, depth);
  printf("%s %s depth %d: %ld\n", got == want ? "ok  " : "FAIL", name, depth, got);
  bad += got != want;
}
static void check(const char *name, int ok) { printf("%s %s\n", ok ? "ok  " : "FAIL", name); bad += !ok; }
static int play(const char *moves) {
  char m[8]; int n;
  cs_start();
  while (sscanf(moves, "%6s%n", m, &n) == 1) { const char *e = cs_move(cs.turn, m); if (e) { printf("     %s: %s\n", m, e); return 0; } moves += n; }
  return 1;
}
int main(void) {
  cs_start();
  count("start", &cs.b[0][0], 1, 15, -1, 4, 197281);
  count("kiwipete", "r...k..rp.ppqpb.bn..pnp....PN....p..P.....N..Q.pPPPBBPPPR...K..R", 1, 15, -1, 3, 97862);
  count("endgame", "..........p........p....KP.....r.R...p.k............P.P.........", 1, 0, -1, 4, 43238);
  count("promotions", "r...k..rPppp.ppp.b...nbNnP......BBP.P...q....N..Pp.P..PPR..Q.RK.", 1, 12, -1, 3, 9467);
  check("fool's mate is mate", play("f2f3 e7e5 g2g4 d8h4") && cs_win == 2 && cs_check);
  check("no move after the end", cs_move(cs.turn, "e2e4") != NULL);
  check("en passant takes the pawn", play("e2e4 a7a6 e4e5 d7d5 e5d6") && cs.b[3][3] == '.' && cs.b[2][3] == 'P');
  check("castling moves the rook", play("e2e4 e7e5 g1f3 b8c6 f1c4 g8f6 e1g1") && cs.b[7][6] == 'K' && cs.b[7][5] == 'R' && cs.b[7][7] == '.');
  check("under-promotion", play("h2h4 g7g5 h4g5 h7h6 g5h6 f8g7 h6g7 g8f6 g7h8n") && cs.b[0][7] == 'N');
  check("the wrong side cannot move", play("e2e4") && cs_move(1, "d2d4") != NULL);
  check("stalemate is a draw", play("e2e3 a7a5 d1h5 a8a6 h5a5 h7h5 h2h4 a6h6 a5c7 f7f6 c7d7 e8f7 d7b7 d8d3 b7b8 d3h7 b8c8 f7g6 c8e6") && cs_win == 3 && !cs_check);
  return bad;
}
