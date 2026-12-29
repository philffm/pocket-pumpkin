// chess.h: the rules of chess for the games server (games.c includes it). Two players, seat 1 is white; the others
// watch. The server alone decides what is legal: castling, en passant, promotion, check, mate and stalemate, and the
// draws by the fifty move rule and by too few pieces. Repetition is not counted: the lead can end the game.
// The board is 8 x 8 characters, row 0 is black's back rank; white is in capitals, '.' is empty.

typedef struct { char b[8][8]; int turn, castle, ep, half; } cs_pos;   // turn 1 white, 2 black; castle: 1 K, 2 Q, 4 k, 8 q; ep: the square a pawn may be taken on, -1 none
static cs_pos cs;
static int cs_win, cs_check, cs_last[2] = { -1, -1 };   // win: 0 running, 1 white, 2 black, 3 draw

static void cs_start(void) {
  static const char *first[8] = { "rnbqkbnr", "pppppppp", "........", "........", "........", "........", "PPPPPPPP", "RNBQKBNR" };
  int r;
  for (r = 0; r < 8; r++) memcpy(cs.b[r], first[r], 8);
  cs.turn = 1; cs.castle = 15; cs.ep = -1; cs.half = 0;
  cs_win = cs_check = 0; cs_last[0] = cs_last[1] = -1;
}
static int cs_side(char p) { return p == '.' ? 0 : p >= 'A' && p <= 'Z' ? 1 : 2; }
static int cs_on(int r, int c) { return r >= 0 && r < 8 && c >= 0 && c < 8; }

// is the square attacked by that side
static int cs_hit(const cs_pos *s, int r, int c, int by) {
  static const int kn[8][2] = { {1,2}, {2,1}, {-1,2}, {-2,1}, {1,-2}, {2,-1}, {-1,-2}, {-2,-1} };
  static const int dir[8][2] = { {1,0}, {-1,0}, {0,1}, {0,-1}, {1,1}, {1,-1}, {-1,1}, {-1,-1} };
  int i, d, pr = by == 1 ? r + 1 : r - 1;   // where a pawn of that side would stand
  char pawn = by == 1 ? 'P' : 'p', knight = by == 1 ? 'N' : 'n', king = by == 1 ? 'K' : 'k';
  for (i = -1; i <= 1; i += 2) if (cs_on(pr, c + i) && s->b[pr][c + i] == pawn) return 1;
  for (i = 0; i < 8; i++) if (cs_on(r + kn[i][0], c + kn[i][1]) && s->b[r + kn[i][0]][c + kn[i][1]] == knight) return 1;
  for (i = 0; i < 8; i++)
    for (d = 1; d < 8; d++) {
      int y = r + dir[i][0] * d, x = c + dir[i][1] * d;
      char p, l;
      if (!cs_on(y, x)) break;
      if ((p = s->b[y][x]) == '.') continue;
      if (cs_side(p) == by) {
        l = (char)(p | 32);
        if ((d == 1 && p == king) || l == 'q' || (i < 4 ? l == 'r' : l == 'b')) return 1;
      }
      break;
    }
  return 0;
}
static int cs_in_check(const cs_pos *s, int side) {
  int r, c;
  char king = side == 1 ? 'K' : 'k';
  for (r = 0; r < 8; r++) for (c = 0; c < 8; c++) if (s->b[r][c] == king) return cs_hit(s, r, c, 3 - side);
  return 0;
}

// the move as it would be played (from and to are row * 8 + column); promo: q r b n, used when a pawn arrives
static cs_pos cs_after(const cs_pos *s, int from, int to, char promo) {
  cs_pos n = *s;
  int fr_ = from / 8, fc = from % 8, tr = to / 8, tc = to % 8, side = s->turn, i;
  char p = n.b[fr_][fc], l = (char)(p | 32), took = n.b[tr][tc];
  n.half = l == 'p' || took != '.' ? 0 : n.half + 1;
  n.ep = -1;
  n.b[tr][tc] = p; n.b[fr_][fc] = '.';
  if (l == 'p') {
    if (to == s->ep) n.b[fr_][tc] = '.';   // en passant: the pawn that went past
    if (tr - fr_ == 2 || fr_ - tr == 2) n.ep = (fr_ + tr) / 2 * 8 + fc;
    if (tr == 0 || tr == 7) n.b[tr][tc] = (char)(side == 1 ? promo - 32 : promo);
  }
  if (l == 'k' && (tc - fc == 2 || fc - tc == 2)) {   // castling: the rook jumps over
    int rf = tc == 6 ? 7 : 0, rt = tc == 6 ? 5 : 3;
    n.b[tr][rt] = n.b[tr][rf]; n.b[tr][rf] = '.';
  }
  {   // a king or rook that moved, or a rook that was taken, ends that castling
    static const int sq[6] = { 60, 63, 56, 4, 7, 0 }, lost[6] = { 3, 1, 2, 12, 4, 8 };
    for (i = 0; i < 6; i++) if (from == sq[i] || to == sq[i]) n.castle &= ~lost[i];
  }
  n.turn = 3 - side;
  return n;
}

// may the piece on from go to to, leaving the own king safe
static int cs_legal(const cs_pos *s, int from, int to) {
  int fr_ = from / 8, fc = from % 8, tr = to / 8, tc = to % 8, dr = tr - fr_, dc = tc - fc, side = s->turn;
  int adr = dr < 0 ? -dr : dr, adc = dc < 0 ? -dc : dc;
  char p = s->b[fr_][fc], l = (char)(p | 32);
  cs_pos n;
  if (cs_side(p) != side || from == to || cs_side(s->b[tr][tc]) == side) return 0;
  if (l == 'p') {
    int up = side == 1 ? -1 : 1, home = side == 1 ? 6 : 1;
    if (!dc && dr == up) { if (s->b[tr][tc] != '.') return 0; }
    else if (!dc && dr == 2 * up && fr_ == home) { if (s->b[tr][tc] != '.' || s->b[fr_ + up][fc] != '.') return 0; }
    else if (adc == 1 && dr == up) { if (s->b[tr][tc] == '.' && to != s->ep) return 0; }
    else return 0;
  } else if (l == 'n') { if (!((adr == 1 && adc == 2) || (adr == 2 && adc == 1))) return 0; }
  else if (l == 'k') {
    if (adr <= 1 && adc <= 1) ;
    else if (!dr && adc == 2 && fc == 4 && fr_ == (side == 1 ? 7 : 0)) {   // castling: the way free, the king not in, through or into check
      int bit = (dc > 0 ? 1 : 2) << (side == 1 ? 0 : 2), step = dc > 0 ? 1 : -1, c;
      if (!(s->castle & bit) || s->b[fr_][dc > 0 ? 7 : 0] != (side == 1 ? 'R' : 'r')) return 0;
      for (c = fc + step; c > 0 && c < 7; c += step) if (s->b[fr_][c] != '.') return 0;
      if (cs_hit(s, fr_, fc, 3 - side) || cs_hit(s, fr_, fc + step, 3 - side)) return 0;
    } else return 0;
  } else {
    int straight = !dr || !dc, slant = adr == adc, i, steps = adr > adc ? adr : adc;
    if (l == 'r' ? !straight : l == 'b' ? !slant : !(straight || slant)) return 0;
    for (i = 1; i < steps; i++) if (s->b[fr_ + (dr > 0 ? i : dr < 0 ? -i : 0)][fc + (dc > 0 ? i : dc < 0 ? -i : 0)] != '.') return 0;
  }
  n = cs_after(s, from, to, 'q');
  return !cs_in_check(&n, side);
}
static int cs_has_move(const cs_pos *s) {
  int f, t;
  for (f = 0; f < 64; f++) if (cs_side(s->b[f / 8][f % 8]) == s->turn) for (t = 0; t < 64; t++) if (cs_legal(s, f, t)) return 1;
  return 0;
}
static int cs_bare(const cs_pos *s) {   // nobody can mate any more: kings, and at most one knight or bishop
  int r, c, minor = 0;
  for (r = 0; r < 8; r++) for (c = 0; c < 8; c++) {
    char l = (char)(s->b[r][c] | 32);
    if (s->b[r][c] == '.' || l == 'k') continue;
    if (l != 'n' && l != 'b') return 0;
    minor++;
  }
  return minor <= 1;
}
// "e2e4", or "e7e8n" for a promotion to a knight; NULL when it was played. seat: who asks
static const char *cs_move(int seat, const char *m) {
  int from, to;
  char promo = 'q';
  if (cs_win) return "the game is over";
  if (seat != cs.turn) return "not your turn";
  if (strlen(m) < 4 || m[0] < 'a' || m[0] > 'h' || m[2] < 'a' || m[2] > 'h' || m[1] < '1' || m[1] > '8' || m[3] < '1' || m[3] > '8') return "no such square";
  if (m[4]) { if (!strchr("qrbn", m[4]) || m[5]) return "no such piece"; promo = m[4]; }
  from = ('8' - m[1]) * 8 + m[0] - 'a'; to = ('8' - m[3]) * 8 + m[2] - 'a';
  if (!cs_legal(&cs, from, to)) return cs_check ? "your king is in check" : "that piece cannot go there";
  cs = cs_after(&cs, from, to, promo);
  cs_last[0] = from; cs_last[1] = to;
  cs_check = cs_in_check(&cs, cs.turn);
  if (!cs_has_move(&cs)) cs_win = cs_check ? 3 - cs.turn : 3;
  else if (cs.half >= 100 || cs_bare(&cs)) cs_win = 3;
  return NULL;
}
