// pumpkin-games: the multiplayer server. The Kindle hosts the game, the phones play on a web page (no app), the
// Kindle's own screen (a Palm app, later) shows the board. One small static program, like pumpkin-screen:
//
//   pumpkin-games PORT [wordlist.txt] [en=DICTPACK] [de=DICTPACK] [out=TABLEFILE]
//
// Phones open  http://<kindle>:PORT/  , type a name, join. The first two to join play Four in a Row; Tilewords takes
// 2 to 4. Everything is plain HTTP: GET /api/state?id=..&v=N waits (long poll) until the game changed since version N.
// There is one game at a time; whoever joined first (seat 1) may start another with /api/new.
// Words for Tilewords are checked against the word list (one word a line); without a list every word is accepted
// (the players agree among themselves: see README in docs/GAMES.md).
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <time.h>
#include <unistd.h>

#define MAXP 6          // players and watchers
#define MAXW 40         // long polls waiting
#define BUF 8192
#define TW 15           // Tilewords board is 15 x 15
#define RACK 7

// ------------------------------------------------------------------------------------------------ state
typedef struct { char id[17]; char name[24]; int seat; time_t seen; int score; char rack[RACK + 1]; int likes; } player_t;   // likes: bit 0 Four in a Row, bit 1 Tilewords
static player_t pl[MAXP];
static int np;
static unsigned ver = 1;
static enum { G_NONE, G_FOURROW, G_TILEWORDS } game = G_NONE;
static char msg[160];   // the last thing worth telling everybody ("Ann played HOUSE for 14")

// Four in a Row: 6 rows x 7 columns, row 0 is the top
static int fr[6][7], fr_turn = 1, fr_win;

// Tilewords
static char tw[TW][TW + 1];
static int tw_turn = 1, tw_over, tw_first = 1, tw_passes;
static char bag[200]; static int nbag;
static const char *tw_lang = "en";

static unsigned rnd_state;
static unsigned rnd(void) { rnd_state = rnd_state * 1664525u + 1013904223u; return rnd_state >> 8; }

// ------------------------------------------------------------------------------------------------ word list
static char **words; static int nwords;
static int cmp_s(const void *a, const void *b) { return strcmp(*(char *const *)a, *(char *const *)b); }
static void load_words(const char *path) {
  FILE *f = fopen(path, "r"); char line[64]; int cap = 0;
  if (!f) return;
  while (fgets(line, sizeof line, f)) {
    size_t n = strcspn(line, "\r\n"), i;
    if (n < 2 || n > TW) continue;
    for (i = 0; i < n; i++) { if (!isalpha((unsigned char)line[i])) break; line[i] = toupper((unsigned char)line[i]); }
    if (i < n) continue;
    line[n] = 0;
    if (nwords == cap) { cap = cap ? cap * 2 : 4096; words = realloc(words, cap * sizeof *words); }
    words[nwords++] = strdup(line);
  }
  fclose(f);
  qsort(words, nwords, sizeof *words, cmp_s);
}
// Dict packs (docs/DICT.md): the headwords of an installed dictionary are a word list too, nothing is copied. The
// index is KDI1, count, 12, size, then 16-byte records (12 key bytes, zero padded, and the offset in "entries"); keys
// are lowercase ASCII letters. A word of 12 letters or more has its rest at the offset in "entries" (up to the \0).
static FILE *pk_idx[2], *pk_ent[2];   // 0: English, 1: German
static unsigned pk_n[2];
static void load_pack(int lang, const char *dir) {
  char path[512], head[16];
  snprintf(path, sizeof path, "%s/index", dir);
  if (!(pk_idx[lang] = fopen(path, "rb"))) return;
  snprintf(path, sizeof path, "%s/entries", dir);
  pk_ent[lang] = fopen(path, "rb");
  if (!pk_ent[lang] || fread(head, 1, 16, pk_idx[lang]) != 16 || memcmp(head, "KDI1", 4)) {
    fclose(pk_idx[lang]); pk_idx[lang] = NULL; if (pk_ent[lang]) fclose(pk_ent[lang]); pk_ent[lang] = NULL; return;
  }
  pk_n[lang] = (unsigned char)head[4] | (unsigned char)head[5] << 8 | (unsigned char)head[6] << 16 | (unsigned)(unsigned char)head[7] << 24;
}
static int pack_rec(int l, unsigned i, char *pre, unsigned *off) {
  unsigned char r[16];
  if (fseek(pk_idx[l], 16 + (long)i * 16, SEEK_SET) || fread(r, 1, 16, pk_idx[l]) != 16) return -1;
  memcpy(pre, r, 12); *off = r[12] | r[13] << 8 | r[14] << 16 | (unsigned)r[15] << 24;
  return 0;
}
static int pack_has(int l, const char *word) {   // word: lowercase letters
  char q[13] = { 0 }, pre[12];
  size_t n = strlen(word);
  unsigned lo = 0, hi = pk_n[l], off;
  memcpy(q, word, n < 12 ? n : 12);
  while (lo < hi) { unsigned m = (lo + hi) / 2; if (pack_rec(l, m, pre, &off)) return 0; if (memcmp(pre, q, 12) < 0) lo = m + 1; else hi = m; }
  for (; lo < pk_n[l]; lo++) {   // every record with this 12-byte start
    if (pack_rec(l, lo, pre, &off) || memcmp(pre, q, 12)) return 0;
    if (n < 12) return 1;
    { char tail[64]; size_t k = 0; int ch;
      if (fseek(pk_ent[l], off, SEEK_SET)) return 0;
      while (k < sizeof tail - 1 && (ch = fgetc(pk_ent[l])) > 0) tail[k++] = (char)ch;
      tail[k] = 0;
      if (!strcmp(tail, word + 12)) return 1; }
  }
  return 0;
}
static int is_word(const char *w, int lang) {
  char lw[TW + 1]; size_t i;
  for (i = 0; w[i] && i < TW; i++) lw[i] = (char)tolower((unsigned char)w[i]);
  lw[i] = 0;
  if (pk_idx[lang]) return pack_has(lang, lw);
  if (!nwords) return 1;
  { char uw[TW + 1]; const char *k = uw; for (i = 0; lw[i]; i++) uw[i] = (char)toupper((unsigned char)lw[i]); uw[i] = 0;   // the list is in capitals; a blank is a small letter on the board
    return bsearch(&k, words, nwords, sizeof *words, cmp_s) != NULL; }
}

// ------------------------------------------------------------------------------------------------ tiles
static const int VAL[26] = { 1,3,3,2,1,4,2,4,1,8,5,1,3,1,1,3,10,1,1,1,1,4,4,8,4,10 };
static const char *EN = "AAAAAAAAABBCCDDDDEEEEEEEEEEEEFFGGGHHIIIIIIIIIJKLLLLMMNNNNNNOOOOOOOOPPQRRRRRRSSSSTTTTTTUUUUVVWWXYYZ";
static const char *DE = "AAAAABBCCDDDDEEEEEEEEEEEEEEEFFGGGHHHHIIIIIIJKKLLLMMMMNNNNNNNNNOOOPQRRRRRRSSSSSSSTTTTTTUUUUUUVWXYZ";
static void fill_bag(void) {
  const char *src = !strcmp(tw_lang, "de") ? DE : EN; int i, j; char t;
  nbag = (int)strlen(src); memcpy(bag, src, nbag);
  bag[nbag++] = '?'; bag[nbag++] = '?';   // two blanks: a tile that is any letter, worth nothing; placed as a small letter
  for (i = nbag - 1; i > 0; i--) { j = rnd() % (i + 1); t = bag[i]; bag[i] = bag[j]; bag[j] = t; }
}
static void refill(player_t *p) {
  int n = (int)strlen(p->rack);
  while (n < RACK && nbag > 0) p->rack[n++] = bag[--nbag];
  p->rack[n] = 0;
}

// ------------------------------------------------------------------------------------------------ rules
static char hint[96]; static int hint_seat;   // the letters the player to move has laid down so far, not played yet: the Kindle's screen shows them
static void reset(int kind) {
  int r, c, i;
  game = kind; msg[0] = 0; ver++; hint[0] = 0;
  memset(fr, 0, sizeof fr); fr_turn = 1; fr_win = 0;
  for (r = 0; r < TW; r++) { for (c = 0; c < TW; c++) tw[r][c] = '.'; tw[r][TW] = 0; }
  tw_turn = 1; tw_over = 0; tw_first = 1; tw_passes = 0;
  if (kind == G_TILEWORDS) fill_bag();
  for (i = 0; i < np; i++) { pl[i].score = 0; pl[i].rack[0] = 0; if (kind == G_TILEWORDS && pl[i].seat <= 4) refill(&pl[i]); }
}
static int seats(void) { int i, n = 0; for (i = 0; i < np; i++) if (pl[i].seat > 0) n++; return n; }
// a name as it is kept: valid UTF-8 only, no control characters, no spaces at the ends, shorter than max bytes (cut on a
// character boundary); 0 when nothing is left
static int clean_name(const char *in, char *out, size_t max) {
  size_t n = 0, lead;
  const unsigned char *p = (const unsigned char *)in;
  while (*p) {
    int len = *p < 0x80 ? 1 : (*p >> 5) == 6 ? 2 : (*p >> 4) == 14 ? 3 : (*p >> 3) == 30 ? 4 : 0, k, ok = len > 0;
    for (k = 1; ok && k < len; k++) if ((p[k] & 0xC0) != 0x80) ok = 0;
    if (ok && len == 2 && p[0] < 0xC2) ok = 0;
    if (ok && len == 3 && ((p[0] == 0xE0 && p[1] < 0xA0) || (p[0] == 0xED && p[1] >= 0xA0))) ok = 0;
    if (ok && len == 4 && (p[0] > 0xF4 || (p[0] == 0xF0 && p[1] < 0x90) || (p[0] == 0xF4 && p[1] >= 0x90))) ok = 0;
    if (!ok || (len == 1 && (*p < 32 || *p == 127))) { p++; continue; }
    if (n + len >= max) break;
    memcpy(out + n, p, len); n += len; p += len;
  }
  out[n] = 0;
  while (n && out[n - 1] == ' ') out[--n] = 0;
  lead = strspn(out, " ");
  if (lead) memmove(out, out + lead, n - lead + 1);
  return out[0] != 0;
}
static void drop_player(int i) { memmove(&pl[i], &pl[i + 1], (size_t)(np - i - 1) * sizeof pl[0]); np--; }
static player_t *by_id(const char *id) { int i; for (i = 0; i < np; i++) if (!strcmp(pl[i].id, id)) return &pl[i]; return NULL; }

static int fr_check(int r, int c, int who) {   // four in a line through the piece just dropped
  static const int d[4][2] = { {0,1}, {1,0}, {1,1}, {1,-1} }; int k, s, n;
  for (k = 0; k < 4; k++) {
    n = 1;
    for (s = 1; s < 4; s++) { int rr = r + d[k][0]*s, cc = c + d[k][1]*s; if (rr<0||rr>5||cc<0||cc>6||fr[rr][cc]!=who) break; n++; }
    for (s = 1; s < 4; s++) { int rr = r - d[k][0]*s, cc = c - d[k][1]*s; if (rr<0||rr>5||cc<0||cc>6||fr[rr][cc]!=who) break; n++; }
    if (n >= 4) return 1;
  }
  return 0;
}
static const char *fr_move(player_t *p, int col) {
  int r;
  if (fr_win) return "the game is over";
  if (p->seat != fr_turn) return "not your turn";
  if (col < 0 || col > 6) return "no such column";
  for (r = 5; r >= 0 && fr[r][col]; r--) ;
  if (r < 0) return "that column is full";
  fr[r][col] = p->seat;
  if (fr_check(r, col, p->seat)) { fr_win = p->seat; snprintf(msg, sizeof msg, "%s wins", p->name); }
  else {
    int c, full = 1; for (c = 0; c < 7; c++) if (!fr[0][c]) full = 0;
    if (full) { fr_win = 3; snprintf(msg, sizeof msg, "A draw"); } else fr_turn = 3 - fr_turn;
  }
  ver++;
  return NULL;
}

// Tilewords: tiles "r,c,L;r,c,L;..." placed from the rack. All in one row or column, joined, touching what is there.
typedef struct { int r, c; char ch; } tile_t;
// the premium squares, one quarter of the board (the rest is its mirror): l double letter, t triple letter, D double word, W triple word
static char prem(int r, int c) {
  static const char Q[8][9] = { "W..l...W", ".D...t..", "..D...l.", "l..D...l", "....D...", ".t...t..", "..l...l.", "W..l...D" };
  return Q[r > 7 ? 14 - r : r][c > 7 ? 14 - c : c];
}
// the whole word through (r,c); fresh: the tiles laid down by this move, only those get their square's premium
static int word_at(int r, int c, int dr, int dc, char *out, int *score, const tile_t *fresh, int nfresh) {
  int r0 = r, c0 = c, n = 0, sum = 0, wmul = 1;
  while (r0 - dr >= 0 && c0 - dc >= 0 && tw[r0 - dr][c0 - dc] != '.') { r0 -= dr; c0 -= dc; }
  while (r0 >= 0 && r0 < TW && c0 >= 0 && c0 < TW && tw[r0][c0] != '.' && n < TW) {
    int v = tw[r0][c0] >= 'A' && tw[r0][c0] <= 'Z' ? VAL[tw[r0][c0] - 'A'] : 0, k, isnew = 0;   // a blank (small letter) is worth nothing
    for (k = 0; k < nfresh; k++) if (fresh[k].r == r0 && fresh[k].c == c0) isnew = 1;
    if (isnew) { char pm = prem(r0, c0); if (pm == 'l') v *= 2; else if (pm == 't') v *= 3; else if (pm == 'D') wmul *= 2; else if (pm == 'W') wmul *= 3; }
    out[n++] = tw[r0][c0]; sum += v; r0 += dr; c0 += dc;
  }
  out[n] = 0; *score = sum * wmul; return n;
}
static const char *tw_move(player_t *p, char *spec) {
  tile_t t[RACK]; int nt = 0, i, j, same_r = 1, same_c = 1, touch = 0, total = 0, words_n = 0;
  char *tok, *save, rackcopy[RACK + 1], w[TW + 2], wl[16][TW + 2]; int sc;
  if (tw_over) return "the game is over";
  if (p->seat != tw_turn) return "not your turn";
  for (tok = strtok_r(spec, ";", &save); tok; tok = strtok_r(NULL, ";", &save)) {
    int r, c, used = 0; char ch;
    if (nt >= RACK) return "too many tiles";
    if (sscanf(tok, "%d,%d,%c%n", &r, &c, &ch, &used) != 3 || tok[used] || r < 0 || r >= TW || c < 0 || c >= TW) return "bad tile";
    if (ch >= 'a' && ch <= 'z') ch = (char)ch;   // a small letter: a blank tile played as that letter
    else ch = (char)toupper((unsigned char)ch);
    if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) return "a tile is a letter";
    if (tw[r][c] != '.') return "that square is taken";
    t[nt].r = r; t[nt].c = c; t[nt].ch = ch; nt++;
  }
  if (nt == 0) return "no tiles";
  strcpy(rackcopy, p->rack);
  for (i = 0; i < nt; i++) {   // every tile comes from the rack (a blank is not in this version)
    char *q = strchr(rackcopy, t[i].ch >= 'a' ? '?' : t[i].ch);
    if (!q) return t[i].ch >= 'a' ? "you do not have a blank" : "you do not have that letter";
    memmove(q, q + 1, strlen(q));   // strlen(q) = the rest and its NUL (one more would read past the buffer)
    for (j = 0; j < i; j++) if (t[j].r == t[i].r && t[j].c == t[i].c) return "two tiles on one square";
    if (t[i].r != t[0].r) same_r = 0;
    if (t[i].c != t[0].c) same_c = 0;
  }
  if (!same_r && !same_c) return "tiles must be in one line";
  for (i = 0; i < nt; i++) tw[t[i].r][t[i].c] = t[i].ch;   // put them down; take back if anything is wrong
#define UNDO do { int u_; for (u_ = 0; u_ < nt; u_++) tw[t[u_].r][t[u_].c] = '.'; } while (0)
  // joined: no gap in the line between the first and the last tile
  if (nt > 1) {
    int dr = same_r ? 0 : 1, dc = same_r ? 1 : 0, r = t[0].r, c = t[0].c, lo_r = r, lo_c = c, hi_r = r, hi_c = c;
    for (i = 1; i < nt; i++) { if (t[i].r < lo_r || t[i].c < lo_c) { lo_r = t[i].r; lo_c = t[i].c; } if (t[i].r > hi_r || t[i].c > hi_c) { hi_r = t[i].r; hi_c = t[i].c; } }
    for (r = lo_r, c = lo_c; r <= hi_r && c <= hi_c; r += dr, c += dc) if (tw[r][c] == '.') { UNDO; return "there is a gap"; }
  }
  // touching: the first word covers the middle, later ones join a letter that was there
  if (tw_first) { for (i = 0; i < nt; i++) if (t[i].r == TW / 2 && t[i].c == TW / 2) touch = 1; if (!touch) { UNDO; return "the first word covers the middle"; } }
  else {
    for (i = 0; i < nt; i++) {
      static const int d[4][2] = { {0,1},{0,-1},{1,0},{-1,0} }; int k;
      for (k = 0; k < 4; k++) {
        int rr = t[i].r + d[k][0], cc = t[i].c + d[k][1], mine = 0;
        if (rr < 0 || rr >= TW || cc < 0 || cc >= TW || tw[rr][cc] == '.') continue;
        for (j = 0; j < nt; j++) if (t[j].r == rr && t[j].c == cc) mine = 1;
        if (!mine) touch = 1;
      }
    }
    if (!touch) { UNDO; return "it has to touch a word on the board"; }
  }
  // the words made: along the line, and across each new tile
  {
    int dr = same_r ? 0 : 1, dc = same_r ? 1 : 0, cross_r = same_r ? 1 : 0, cross_c = same_r ? 0 : 1;
    int n = word_at(t[0].r, t[0].c, dr, dc, w, &sc, t, nt);
    if (n >= 2 || nt == 1) {
      if (n >= 2) { if (words_n < 16) strcpy(wl[words_n++], w); total += sc; }
    }
    for (i = 0; i < nt; i++) {
      n = word_at(t[i].r, t[i].c, cross_r, cross_c, w, &sc, t, nt);
      if (n >= 2) { if (words_n < 16) strcpy(wl[words_n++], w); total += sc; }
    }
    if (nt == 1) {   // a single tile: its other direction counts too (done above as 'cross'); the main one was added when long
      n = word_at(t[0].r, t[0].c, 0, 1, w, &sc, t, nt); (void)n;
    }
  }
  if (!words_n) { UNDO; return "that makes no word"; }
  for (i = 0; i < words_n; i++) if (!is_word(wl[i], !strcmp(tw_lang, "de"))) { static char nw[64]; UNDO; snprintf(nw, sizeof nw, "%.40s is not in the word list", wl[i]); return nw; }
  if (nt == RACK) total += 15;   // all seven at once
  strcpy(p->rack, rackcopy); p->score += total;
  tw_first = 0; tw_passes = 0;
  refill(p);
  snprintf(msg, sizeof msg, "%s played %s for %d", p->name, wl[0], total);
  if (!p->rack[0] && nbag == 0) { tw_over = 1; snprintf(msg + strlen(msg), sizeof msg - strlen(msg), ". Game over"); }
  else { int n = seats() > 4 ? 4 : seats(); tw_turn = tw_turn % n + 1; }
  ver++;
  return NULL;
#undef UNDO
}
static const char *tw_pass(player_t *p) {
  int n = seats() > 4 ? 4 : seats();
  if (tw_over) return "the game is over";
  if (p->seat != tw_turn) return "not your turn";
  tw_passes++; snprintf(msg, sizeof msg, "%s passed", p->name);
  if (tw_passes >= n * 2) { tw_over = 1; snprintf(msg, sizeof msg, "Everybody passed. Game over"); }
  tw_turn = tw_turn % n + 1; ver++;
  return NULL;
}

// ------------------------------------------------------------------------------------------------ output
static char json[BUF * 4];
static int jlen;
static void J(const char *fmt, ...) __attribute__((format(printf, 1, 2)));
#include <stdarg.h>
static void J(const char *fmt, ...) { va_list ap; va_start(ap, fmt); jlen += vsnprintf(json + jlen, sizeof json - jlen, fmt, ap); va_end(ap); }
static void jstr(const char *s) { J("\""); for (; *s; s++) { if (*s == '"' || *s == '\\') J("\\%c", *s); else if ((unsigned char)*s >= 32) J("%c", *s); } J("\""); }
// the games the table can play, and who wants which next (a collaborative jukebox: the most liked goes first)
static int like_count(int g) { int i, n = 0; for (i = 0; i < np; i++) if (pl[i].likes & (1 << g)) n++; return n; }
static int next_game(void) {   // 0 Four in a Row, 1 Tilewords, -1: nobody asked; the game that is on now does not count, the next one is asked for
  int g, best = -1, bn = 0, now = game == G_FOURROW ? 0 : game == G_TILEWORDS ? 1 : -1;
  for (g = 0; g < 2; g++) if (g != now && like_count(g) > bn) { best = g; bn = like_count(g); }
  return best;
}
static void state_json(player_t *me) {
  int i, r, c;
  jlen = 0;
  J("{\"v\":%u,\"game\":\"%s\",\"msg\":", ver, game == G_FOURROW ? "fourrow" : game == G_TILEWORDS ? "tilewords" : "none");
  jstr(msg);
  J(",\"me\":%d,\"words\":%d,\"players\":[", me ? me->seat : -1, (nwords || pk_idx[0]) ? (pk_idx[!strcmp(tw_lang, "de")] || nwords ? 1 : 0) : 0);
  for (i = 0; i < np; i++) { if (i) J(","); J("{\"name\":"); jstr(pl[i].name); J(",\"seat\":%d,\"score\":%d}", pl[i].seat, pl[i].score); }
  J("],\"likes\":[%d,%d],\"mine\":%d,\"next\":%d", like_count(0), like_count(1), me ? me->likes : 0, next_game());
  if (game == G_FOURROW) {
    J(",\"turn\":%d,\"winner\":%d,\"board\":[", fr_turn, fr_win);
    for (r = 0; r < 6; r++) for (c = 0; c < 7; c++) J("%s%d", r || c ? "," : "", fr[r][c]);
    J("]");
  } else if (game == G_TILEWORDS) {
    J(",\"turn\":%d,\"over\":%d,\"bag\":%d,\"lang\":\"%s\",\"rack\":\"%s\",\"board\":[", tw_turn, tw_over, nbag, tw_lang, me ? me->rack : "");
    for (r = 0; r < TW; r++) { J("%s\"%s\"", r ? "," : "", tw[r]); }
    J("]");
  }
  J("}");
}

static void send_all(int fd, const char *p, size_t n) { while (n) { ssize_t k = send(fd, p, n, MSG_NOSIGNAL); if (k <= 0) { if (errno == EINTR) continue; return; } p += k; n -= k; } }
static void reply(int fd, const char *status, const char *type, const char *body, size_t n) {
  char h[256]; int k = snprintf(h, sizeof h, "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nAccess-Control-Allow-Origin: *\r\nConnection: close\r\n\r\n", status, type, n);
  send_all(fd, h, k); send_all(fd, body, n);
}
static void reply_json(int fd, const char *status) { reply(fd, status, "application/json; charset=utf-8", json, jlen); }
static void reply_err(int fd, const char *e) { jlen = 0; J("{\"error\":"); jstr(e); J(",\"msg\":"); jstr(msg); J("}"); reply_json(fd, "200 OK"); }

#include "page.h"   // generated from page.html by mkpage.py: static const char PAGE[]
#include <sys/time.h>

// ------------------------------------------------------------------------------------------------ requests
static char *param(char *q, const char *key, char *out, size_t n) {   // value of key in "a=1&b=2" (percent-decoded)
  size_t kl = strlen(key); char *p = q;
  out[0] = 0;
  while (p && *p) {
    if (!strncmp(p, key, kl) && p[kl] == '=') {
      char *v = p + kl + 1; size_t i = 0;
      while (*v && *v != '&' && i + 1 < n) {
        if (*v == '%' && isxdigit((unsigned char)v[1]) && isxdigit((unsigned char)v[2])) { char h[3] = { v[1], v[2], 0 }; out[i++] = (char)strtol(h, NULL, 16); v += 3; }
        else if (*v == '+') { out[i++] = ' '; v++; } else out[i++] = *v++;
      }
      out[i] = 0; return out;
    }
    p = strchr(p, '&'); if (p) p++;
  }
  return NULL;
}
static struct { int fd; unsigned v; char id[17]; time_t t; } waiting[MAXW];
static int nwait;

static void answer_state(int fd, const char *id) {
  player_t *me = by_id(id); if (me) me->seen = time(NULL);
  state_json(me); reply_json(fd, "200 OK");
}
// The table on the Kindle's own screen: after every change a small text file (out=FILE) says what the Games app draws.
//   game fourrow|tilewords|none / turn N / over 0|1 / msg TEXT / one "p SEAT SCORE NAME" per person / "b ROW" per board row
static const char *snap_path;
static void snapshot(void) {
  char tmp[512], row[64]; FILE *f; int i, r, c;
  if (!snap_path) return;
  snprintf(tmp, sizeof tmp, "%s.new", snap_path);
  if (!(f = fopen(tmp, "w"))) return;
  fprintf(f, "game %s\nturn %d\nover %d\nmsg %s\n", game == G_FOURROW ? "fourrow" : game == G_TILEWORDS ? "tilewords" : "none",
          game == G_FOURROW ? fr_turn : tw_turn, game == G_FOURROW ? fr_win : tw_over, msg);
  for (i = 0; i < np; i++) { char nm[24]; int k; for (k = 0; pl[i].name[k] && k < 23; k++) nm[k] = (pl[i].name[k] == '\n' || pl[i].name[k] == '\r') ? ' ' : pl[i].name[k]; nm[k] = 0; fprintf(f, "p %d %d %s\n", pl[i].seat, pl[i].score, nm); }
  fprintf(f, "likes %d %d\nnext %d\n", like_count(0), like_count(1), next_game());
  if (hint[0] && game == G_TILEWORDS) fprintf(f, "hint %d %s\n", hint_seat, hint);
  if (game == G_FOURROW) for (r = 0; r < 6; r++) { for (c = 0; c < 7; c++) row[c] = (char)('0' + fr[r][c]); row[7] = 0; fprintf(f, "b %s\n", row); }
  else if (game == G_TILEWORDS) for (r = 0; r < TW; r++) fprintf(f, "b %s\n", tw[r]);
  fclose(f);
  rename(tmp, snap_path);
}
static void wake(void) {   // the game changed: everybody waiting gets the new state
  int i;
  snapshot();
  for (i = 0; i < nwait; i++) { if (waiting[i].v != ver) { answer_state(waiting[i].fd, waiting[i].id); close(waiting[i].fd); waiting[i--] = waiting[--nwait]; } }
}

static void serve(int fd, char *buf, ssize_t n) {   // buf holds one whole request (read by the main loop)
  char *body, *path, *q, id[24], t1[64], t2[1024];
  int post;
  buf[n] = 0;
  post = !strncmp(buf, "POST ", 5);
  if (!post && strncmp(buf, "GET ", 4)) { reply(fd, "405 Method Not Allowed", "text/plain", "no", 2); close(fd); return; }
  path = buf + (post ? 5 : 4);
  { char *e = strchr(path, ' '); if (!e) { close(fd); return; } *e = 0; }
  body = strstr(path + strlen(path) + 1, "\r\n\r\n"); body = body ? body + 4 : buf + n;
  q = strchr(path, '?'); if (q) *q++ = 0; else q = path + strlen(path);
  if (!strcmp(path, "/") || !strcmp(path, "/index.html")) { reply(fd, "200 OK", "text/html; charset=utf-8", PAGE, sizeof PAGE - 1); close(fd); return; }
  if (!strcmp(path, "/api/state")) {
    unsigned v = param(q, "v", t1, sizeof t1) ? (unsigned)strtoul(t1, NULL, 10) : 0;
    param(q, "id", id, sizeof id);
    if (v == ver && nwait < MAXW) { waiting[nwait].fd = fd; waiting[nwait].v = v; snprintf(waiting[nwait].id, sizeof waiting[0].id, "%s", id); waiting[nwait].t = time(NULL); nwait++; return; }
    answer_state(fd, id); close(fd); return;
  }
  if (!post) { reply(fd, "404 Not Found", "text/plain", "no", 2); close(fd); return; }
  param(body, "id", id, sizeof id);
  if (!strcmp(path, "/api/join")) {
    player_t *p; int s, used[8] = {0}, i;
    char nm[24]; time_t now = time(NULL);
    if (!param(body, "name", t2, 100) || !clean_name(t2, nm, sizeof nm)) { reply_err(fd, "type a name"); close(fd); return; }
    for (i = 0; i < np; i++)   // the same name again after a reload or a lost id: the same seat, if that one has been quiet for a while
      if (!strcmp(pl[i].name, nm) && now - pl[i].seen > 10) { pl[i].seen = now; jlen = 0; J("{\"id\":\"%s\",\"seat\":%d}", pl[i].id, pl[i].seat); reply_json(fd, "200 OK"); close(fd); return; }
    if (np >= MAXP) {   // make room: a watcher quiet for 5 minutes, or anybody quiet for 5 minutes while no game runs
      int old = -1;
      for (i = 0; i < np; i++) if (now - pl[i].seen > 300 && (pl[i].seat == 0 || game == G_NONE) && (old < 0 || pl[i].seen < pl[old].seen)) old = i;
      if (old >= 0) drop_player(old);
    }
    if (np >= MAXP) { reply_err(fd, "the table is full"); close(fd); return; }
    p = &pl[np++]; memset(p, 0, sizeof *p);
    snprintf(p->name, sizeof p->name, "%s", nm);
    for (i = 0; i < 12; i++) p->id[i] = "abcdefghijklmnopqrstuvwxyz0123456789"[rnd() % 36];
    for (i = 0; i < np - 1; i++) if (pl[i].seat > 0) used[pl[i].seat] = 1;
    for (s = 1; s <= 4 && used[s]; s++) ;
    p->seat = s <= 4 ? s : 0; p->seen = time(NULL);
    if (game == G_TILEWORDS && p->seat) refill(p);
    ver++;
    jlen = 0; J("{\"id\":\"%s\",\"seat\":%d}", p->id, p->seat); reply_json(fd, "200 OK"); close(fd); wake(); return;
  }
  {
    player_t *p = by_id(id); const char *err = NULL;
    if (!p) { reply_err(fd, "join first"); close(fd); return; }
    p->seen = time(NULL);
    if (!strcmp(path, "/api/new")) {
      if (p->seat < 1) { reply_err(fd, "watchers cannot start a game"); close(fd); return; }
      param(body, "game", t1, sizeof t1); param(body, "lang", t2, 8);
      if (game != G_NONE && p->seat != 1) err = "only the first player can start another game";
      else if (!strcmp(t1, "fourrow")) { if (seats() < 2) err = "Four in a Row needs two players"; else { reset(G_FOURROW); { int k; for (k = 0; k < np; k++) pl[k].likes &= ~1; } } }
      else if (!strcmp(t1, "tilewords")) { if (seats() < 2) err = "Tilewords needs at least two players"; else { tw_lang = !strcmp(t2, "de") ? "de" : "en"; reset(G_TILEWORDS); { int k; for (k = 0; k < np; k++) pl[k].likes &= ~2; } } }
      else if (!strcmp(t1, "none")) reset(G_NONE);
      else err = "unknown game";
    } else if (!strcmp(path, "/api/move")) {
      if (game == G_FOURROW) {
        const char *q2 = t1; int digits = 0;
        if (!param(body, "col", t1, sizeof t1)) err = "no column";
        else { for (; *q2 >= '0' && *q2 <= '9'; q2++) digits++; err = (digits && !*q2 && digits < 3) ? fr_move(p, atoi(t1)) : "no such column"; }
      }
      else if (game == G_TILEWORDS) err = param(body, "tiles", t2, sizeof t2) ? tw_move(p, t2) : "no tiles";
      else err = "no game";
    } else if (!strcmp(path, "/api/like")) {   // a heart on a game toggles; it is used up when that game starts
      param(body, "game", t1, sizeof t1);
      if (!strcmp(t1, "fourrow")) p->likes ^= 1; else if (!strcmp(t1, "tilewords")) p->likes ^= 2; else err = "unknown game";
    } else if (!strcmp(path, "/api/hint")) {   // the phone shows the Kindle which letters are laid down right now (no new version: nobody else is woken)
      char *tok, *sv, out[96]; size_t n = 0; int k = 0;
      hint[0] = 0;
      if (game == G_TILEWORDS && p->seat == tw_turn && !tw_over && param(body, "tiles", t2, sizeof t2)) {
        out[0] = 0;
        for (tok = strtok_r(t2, ";", &sv); tok && k < RACK; tok = strtok_r(NULL, ";", &sv), k++) {
          int r, c, used = 0; char ch;
          if (sscanf(tok, "%d,%d,%c%n", &r, &c, &ch, &used) != 3 || tok[used] || r < 0 || r >= TW || c < 0 || c >= TW) break;
          if (!((ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z'))) break;
          n += (size_t)snprintf(out + n, sizeof out - n, "%s%d,%d,%c", n ? ";" : "", r, c, ch);
        }
        if (out[0]) { snprintf(hint, sizeof hint, "%s", out); hint_seat = p->seat; }
      }
    } else if (!strcmp(path, "/api/pass")) err = game == G_TILEWORDS ? tw_pass(p) : "no passing here";
    else err = "unknown request";
    if (!err && (!strcmp(path, "/api/move") || !strcmp(path, "/api/pass") || !strcmp(path, "/api/new"))) hint[0] = 0;   // played: no longer a draft
    if (err) reply_err(fd, err); else { state_json(p); reply_json(fd, "200 OK"); }
    close(fd); wake();
  }
}

// connections that have not sent a whole request yet: never waited for in a blocking read, so a silent socket costs nothing
#define MAXC 24
static struct { int fd; ssize_t n; time_t t; char buf[BUF + 1]; } cn[MAXC];
static int ncn;
static int complete(const char *buf, ssize_t n) {   // 1: a whole request, 0: more to come, -1: too big
  const char *he = strstr(buf, "\r\n\r\n"), *cl;
  long len = 0;
  if (!he) return n >= BUF ? -1 : 0;
  cl = strcasestr(buf, "\r\ncontent-length:");
  if (cl && cl < he) { len = strtol(cl + 17, NULL, 10); if (len < 0 || len > BUF) return -1; }
  return (he + 4 - buf) + len <= n ? 1 : (n >= BUF ? -1 : 0);
}
static volatile sig_atomic_t quit;
static void on_quit(int s) { (void)s; quit = 1; }
int main(int argc, char **argv) {
  int port, s, on = 1;
  if (argc > 2 && !strcmp(argv[1], "check")) {   // pumpkin-games check [en=PACK] [de=PACK] [list.txt] -- WORD...  (tests)
    int a, de = 0;
    for (a = 2; a < argc && strcmp(argv[a], "--"); a++) {
      if (!strncmp(argv[a], "en=", 3)) load_pack(0, argv[a] + 3); else if (!strncmp(argv[a], "de=", 3)) load_pack(1, argv[a] + 3); else load_words(argv[a]);
    }
    for (a++; a < argc; a++) { if (!strcmp(argv[a], "de")) { de = 1; continue; } printf("%s %s\n", argv[a], is_word(argv[a], de) ? "yes" : "no"); }
    return 0;
  }
  port = argc > 1 ? atoi(argv[1]) : 8765;
  struct sockaddr_in a;
  { int a; for (a = 2; a < argc; a++) {   // PORT [wordlist.txt] [en=PACKDIR] [de=PACKDIR]
      if (!strncmp(argv[a], "en=", 3)) load_pack(0, argv[a] + 3);
      else if (!strncmp(argv[a], "de=", 3)) load_pack(1, argv[a] + 3);
      else if (!strncmp(argv[a], "out=", 4)) snap_path = argv[a] + 4;
      else if (strcmp(argv[a], "-")) load_words(argv[a]);
  } }
  rnd_state = (unsigned)time(NULL) ^ (unsigned)getpid();
  signal(SIGPIPE, SIG_IGN); signal(SIGTERM, on_quit); signal(SIGINT, on_quit);
  s = socket(AF_INET, SOCK_STREAM, 0);
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);
  memset(&a, 0, sizeof a); a.sin_family = AF_INET; a.sin_port = htons(port); a.sin_addr.s_addr = htonl(INADDR_ANY);
  if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof a) || listen(s, 16)) { perror("listen"); return 1; }
  fprintf(stderr, "pumpkin-games on port %d, %d words, packs en %u de %u\n", port, nwords, pk_n[0], pk_n[1]);
  snapshot();
  while (!quit) {
    int i; time_t now = time(NULL);
    struct pollfd pf[MAXC + 1];
    pf[0].fd = s; pf[0].events = POLLIN;
    for (i = 0; i < ncn; i++) { pf[i + 1].fd = cn[i].fd; pf[i + 1].events = POLLIN; }
    poll(pf, ncn + 1, 1000);
    for (i = ncn - 1; i >= 0; i--) {   // whoever sent something; the quiet ones are dropped after 3 s
      int done = 0;
      if (pf[i + 1].revents & (POLLIN | POLLHUP | POLLERR)) {
        ssize_t k = recv(cn[i].fd, cn[i].buf + cn[i].n, BUF - cn[i].n, 0);
        if (k <= 0) done = -1;
        else { int c; cn[i].n += k; cn[i].buf[cn[i].n] = 0; c = complete(cn[i].buf, cn[i].n); done = c > 0 ? 1 : c < 0 ? 2 : 0; }
      } else if (now - cn[i].t >= 3) done = -1;
      if (!done) continue;
      if (done == 1) serve(cn[i].fd, cn[i].buf, cn[i].n);   // answers and closes, or keeps the socket for a long poll
      else if (done == 2) { reply(cn[i].fd, "431 Request Header Fields Too Large", "text/plain", "too big", 7); close(cn[i].fd); }
      else close(cn[i].fd);
      if (i != ncn - 1) memcpy(&cn[i], &cn[ncn - 1], sizeof cn[0]);
      ncn--;
    }
    if (pf[0].revents & POLLIN) {
      int fd = accept(s, NULL, NULL);
      if (fd >= 0) { if (ncn < MAXC) { cn[ncn].fd = fd; cn[ncn].n = 0; cn[ncn].t = now; ncn++; } else close(fd); }
    }
    for (i = 0; i < nwait; i++) if (now - waiting[i].t >= 25) { answer_state(waiting[i].fd, waiting[i].id); close(waiting[i].fd); waiting[i--] = waiting[--nwait]; }
  }
  return 0;
}
