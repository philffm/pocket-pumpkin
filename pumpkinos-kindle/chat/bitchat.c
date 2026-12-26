// pumpkin-bitchat: the bitchat location channels of the Chat app (apps/Chat), compatible with https://bitchat.free.
// A channel is a geohash (#u33d). Messages are Nostr events of kind 20000 on the five relays of bitchat's list that are
// closest to the place, over WebSockets with the certificate checked. No account: each channel has a key of its own,
// made here, so two channels cannot be linked. No Bluetooth mesh, no private messages, no presence. See docs/CHAT.md.
//
//   pumpkin-bitchat run DIR CACHE CAFILE TZMINUTES   while the app is open and the screen is not locked
//   pumpkin-bitchat bip340 CSV                       checks signing and verifying against the BIP-340 test vectors
// DIR is PALM/Chat/bitchat (status, convs, roster, chat, request: as the other services). CACHE keeps the channels,
// their keys and messages, and relays.csv (chat.sh fetches it).
#define _GNU_SOURCE
#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <grp.h>
#include <math.h>
#include <netdb.h>
#include <openssl/bn.h>
#include <openssl/ec.h>
#include <openssl/evp.h>
#include <openssl/obj_mac.h>
#include <openssl/rand.h>
#include <openssl/sha.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <poll.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define MAXCH 5
#define NREL 5
#define MAXLOOK 2          // areas listened to for "who is around": 40 km and 5 km round you
#define LOOKREL 3          // relays asked for each: enough to count
#define MAXSEEN 64
#define MAXR ((MAXCH + MAXLOOK) * NREL)
#define MAXMS 100
#define TEXTMAX 1200       // bytes of a message kept
#define RXMAX 65536

static const char *dir, *cache, *cafile;
static int tzmin;

// ------------------------------------------------------------------ BIP-340 signatures (secp256k1)
static EC_GROUP *grp;
static BN_CTX *bn;
static BIGNUM *order, *prime;

static void curve_init(void) {
  grp = EC_GROUP_new_by_curve_name(NID_secp256k1);
  bn = BN_CTX_new(); order = BN_new(); prime = BN_new();
  EC_GROUP_get_order(grp, order, bn);
  EC_GROUP_get_curve(grp, prime, NULL, NULL, bn);
}
static void tagged(const char *tag, const unsigned char *data, size_t n, unsigned char out[32]) {
  unsigned char th[32];
  EVP_MD_CTX *c = EVP_MD_CTX_new();
  SHA256((const unsigned char *)tag, strlen(tag), th);
  EVP_DigestInit_ex(c, EVP_sha256(), NULL);
  EVP_DigestUpdate(c, th, 32); EVP_DigestUpdate(c, th, 32); EVP_DigestUpdate(c, data, n);
  EVP_DigestFinal_ex(c, out, NULL);
  EVP_MD_CTX_free(c);
}
// k*G as x and y; 0 when k is 0
static int times_g(const BIGNUM *k, BIGNUM *x, BIGNUM *y) {
  EC_POINT *p = EC_POINT_new(grp);
  int ok = !BN_is_zero(k) && EC_POINT_mul(grp, p, k, NULL, NULL, bn) && EC_POINT_get_affine_coordinates(grp, p, x, y, bn);
  EC_POINT_free(p);
  return ok;
}
// signs the 32 bytes msg with the secret key; pub receives the x-only public key. msg NULL: only the public key.
static int sign340(const unsigned char sk[32], const unsigned char *msg, const unsigned char aux[32], unsigned char pub[32], unsigned char sig[64]) {
  BIGNUM *d = BN_bin2bn(sk, 32, NULL), *x = BN_new(), *y = BN_new(), *k = BN_new(), *rx = BN_new(), *ry = BN_new(), *e = BN_new(), *s = BN_new();
  unsigned char buf[96], t[32], h[32];
  int ok = 0, i;
  if (BN_is_zero(d) || BN_cmp(d, order) >= 0 || !times_g(d, x, y)) goto done;
  if (BN_is_odd(y)) BN_sub(d, order, d);
  BN_bn2binpad(x, pub, 32);
  if (!msg) { ok = 1; goto done; }
  tagged("BIP0340/aux", aux, 32, h);
  BN_bn2binpad(d, t, 32);
  for (i = 0; i < 32; i++) buf[i] = t[i] ^ h[i];
  memcpy(buf + 32, pub, 32); memcpy(buf + 64, msg, 32);
  tagged("BIP0340/nonce", buf, 96, h);
  BN_bin2bn(h, 32, k);
  BN_nnmod(k, k, order, bn);
  if (!times_g(k, rx, ry)) goto done;
  if (BN_is_odd(ry)) BN_sub(k, order, k);
  BN_bn2binpad(rx, sig, 32);
  memcpy(buf, sig, 32); memcpy(buf + 32, pub, 32); memcpy(buf + 64, msg, 32);
  tagged("BIP0340/challenge", buf, 96, h);
  BN_bin2bn(h, 32, e);
  BN_nnmod(e, e, order, bn);
  BN_mod_mul(s, e, d, order, bn);
  BN_mod_add(s, s, k, order, bn);
  BN_bn2binpad(s, sig + 32, 32);
  OPENSSL_cleanse(t, 32);
  ok = 1;
done:
  BN_clear_free(d); BN_clear_free(k); BN_free(x); BN_free(y); BN_free(rx); BN_free(ry); BN_free(e); BN_free(s);
  return ok;
}
static int verify340(const unsigned char pub[32], const unsigned char msg[32], const unsigned char sig[64]) {
  BIGNUM *px = BN_bin2bn(pub, 32, NULL), *r = BN_bin2bn(sig, 32, NULL), *s = BN_bin2bn(sig + 32, 32, NULL), *e = BN_new(), *x = BN_new(), *y = BN_new();
  EC_POINT *P = EC_POINT_new(grp), *R = EC_POINT_new(grp);
  unsigned char buf[96], h[32];
  int ok = 0;
  if (BN_cmp(px, prime) >= 0 || BN_cmp(r, prime) >= 0 || BN_cmp(s, order) >= 0) goto done;
  if (!EC_POINT_set_compressed_coordinates(grp, P, px, 0, bn)) goto done;   // the point with this x and an even y
  memcpy(buf, sig, 32); memcpy(buf + 32, pub, 32); memcpy(buf + 64, msg, 32);
  tagged("BIP0340/challenge", buf, 96, h);
  BN_bin2bn(h, 32, e);
  BN_nnmod(e, e, order, bn);
  BN_sub(e, order, e);
  if (BN_cmp(e, order) == 0) BN_zero(e);
  if (!EC_POINT_mul(grp, R, s, P, e, bn) || EC_POINT_is_at_infinity(grp, R)) goto done;
  if (!EC_POINT_get_affine_coordinates(grp, R, x, y, bn)) goto done;
  ok = !BN_is_odd(y) && BN_cmp(x, r) == 0;
done:
  EC_POINT_free(P); EC_POINT_free(R); BN_free(px); BN_free(r); BN_free(s); BN_free(e); BN_free(x); BN_free(y);
  return ok;
}

// ------------------------------------------------------------------ small things
static void tohex(const unsigned char *b, int n, char *o) { int i; for (i = 0; i < n; i++) sprintf(o + 2 * i, "%02x", b[i]); }
static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static int unhex(const char *s, unsigned char *o, int n) {
  int i, a, b;
  if ((int)strlen(s) != 2 * n) return 0;
  for (i = 0; i < n; i++) { a = hexval(s[2 * i]); b = hexval(s[2 * i + 1]); if (a < 0 || b < 0) return 0; o[i] = a << 4 | b; }
  return 1;
}
typedef struct { char *p; size_t n, cap; } Str;
static void sadd(Str *s, const char *t, size_t n) {
  if (s->n + n + 1 > s->cap) { s->cap = (s->n + n + 1) * 2; s->p = realloc(s->p, s->cap); if (!s->p) exit(1); }
  memcpy(s->p + s->n, t, n); s->n += n; s->p[s->n] = 0;
}
static void sput(Str *s, const char *t) { sadd(s, t, strlen(t)); }
static void sjson(Str *s, const char *t) {   // a string as NIP-01 writes it
  const unsigned char *p = (const unsigned char *)t;
  char u[8];
  sput(s, "\"");
  for (; *p; p++) {
    if (*p == '"') sput(s, "\\\"");
    else if (*p == '\\') sput(s, "\\\\");
    else if (*p == '\n') sput(s, "\\n");
    else if (*p == '\r') sput(s, "\\r");
    else if (*p == '\t') sput(s, "\\t");
    else if (*p == '\b') sput(s, "\\b");
    else if (*p == '\f') sput(s, "\\f");
    else if (*p < 32) { sprintf(u, "\\u%04x", *p); sput(s, u); }
    else sadd(s, (const char *)p, 1);
  }
  sput(s, "\"");
}

// ------------------------------------------------------------------ JSON: a tree, strings decoded to UTF-8
typedef struct J { char type; char *s; long long num; struct J *kid, *next; char *key; } J;   // type: s n a o l(literal)
static J pool[4000];
static int npool;
static const char *jp;
static void ws(void) { while (*jp == ' ' || *jp == '\n' || *jp == '\r' || *jp == '\t') jp++; }
static int u4(const char *p) { int i, v = 0; for (i = 0; i < 4; i++) { int h = hexval((unsigned char)p[i]); if (h < 0) return -1; v = v << 4 | h; } return v; }
static char *jstr(char **out) {   // decodes in place into *out, which never outgrows the input
  char *start = *out, *o = *out;
  if (*jp != '"') return NULL;
  for (jp++; *jp && *jp != '"'; ) {
    if (*jp != '\\') { *o++ = *jp++; continue; }
    jp++;
    if (*jp == 'u') {
      long cp = u4(jp + 1);
      if (cp < 0) return NULL;
      jp += 5;
      if (cp >= 0xd800 && cp < 0xdc00 && jp[0] == '\\' && jp[1] == 'u') { int lo = u4(jp + 2); if (lo >= 0xdc00 && lo < 0xe000) { cp = 0x10000 + ((cp - 0xd800) << 10) + (lo - 0xdc00); jp += 6; } }
      if (!cp) continue;
      if (cp < 0x80) *o++ = cp;
      else if (cp < 0x800) { *o++ = 0xc0 | cp >> 6; *o++ = 0x80 | (cp & 63); }
      else if (cp < 0x10000) { *o++ = 0xe0 | cp >> 12; *o++ = 0x80 | (cp >> 6 & 63); *o++ = 0x80 | (cp & 63); }
      else { *o++ = 0xf0 | cp >> 18; *o++ = 0x80 | (cp >> 12 & 63); *o++ = 0x80 | (cp >> 6 & 63); *o++ = 0x80 | (cp & 63); }
      continue;
    }
    if (!*jp) return NULL;
    *o++ = *jp == 'n' ? '\n' : *jp == 't' ? '\t' : *jp == 'r' ? '\r' : *jp == 'b' ? '\b' : *jp == 'f' ? '\f' : *jp;
    jp++;
  }
  if (*jp != '"') return NULL;
  jp++;
  *o++ = 0;
  *out = o;
  return start;
}
static J *jval(char **out, int depth) {
  J *v, **tail;
  ws();
  if (npool >= 4000 || depth > 8) return NULL;
  v = &pool[npool++];
  memset(v, 0, sizeof(*v));
  if (*jp == '"') { v->type = 's'; v->s = jstr(out); return v->s ? v : NULL; }
  if (*jp == '[' || *jp == '{') {
    char close = *jp == '[' ? ']' : '}';
    v->type = close == ']' ? 'a' : 'o';
    jp++; ws();
    tail = &v->kid;
    if (*jp == close) { jp++; return v; }
    for (;;) {
      char *key = NULL;
      J *k;
      if (close == '}') { ws(); if (!(key = jstr(out))) return NULL; ws(); if (*jp++ != ':') return NULL; }
      if (!(k = jval(out, depth + 1))) return NULL;
      k->key = key; *tail = k; tail = &k->next;
      ws();
      if (*jp == ',') { jp++; continue; }
      if (*jp == close) { jp++; return v; }
      return NULL;
    }
  }
  if (*jp == '-' || isdigit((unsigned char)*jp)) { char *end; v->type = 'n'; v->num = strtoll(jp, &end, 10); jp = end; while (*jp == '.' || *jp == 'e' || *jp == 'E' || *jp == '+' || *jp == '-' || isdigit((unsigned char)*jp)) jp++; return v; }
  if (isalpha((unsigned char)*jp)) { v->type = 'l'; while (isalpha((unsigned char)*jp)) jp++; return v; }
  return NULL;
}
static J *jget(const J *o, const char *key) { J *k; if (o && o->type == 'o') for (k = o->kid; k; k = k->next) if (k->key && !strcmp(k->key, key)) return k; return NULL; }
static const char *jsv(const J *v) { return v && v->type == 's' ? v->s : ""; }

// ------------------------------------------------------------------ channels, keys, messages
typedef struct { time_t at; int mine; char who[64], id[65], text[TEXTMAX]; } Msg;
typedef struct { char gh[13]; unsigned char sk[32]; char pub[65]; int unread, n; Msg *m; int rel[NREL], nrel; } Chan;
static Chan ch[MAXCH];
static int nch, dirty = 1;
static char nick[40], openGh[20], note[120];
// "who is around": the areas round the saved places, listened to without saying anything
typedef struct { char gh[13], place[64], me[65]; int rel[NREL], nrel, n; struct { char pub[65]; time_t at; } seen[MAXSEEN]; } Look;
static Look *look;
static int nlook, neardirty, viewing;   // viewing: the app shows "Around you"

static int gh_ok(const char *g) { size_t n = strlen(g), i; if (n < 2 || n > 8) return 0; for (i = 0; i < n; i++) if (!strchr("0123456789bcdefghjkmnpqrstuvwxyz", g[i])) return 0; return 1; }
static void gh_center(const char *g, double *lat, double *lon) {
  double la[2] = { -90, 90 }, lo[2] = { -180, 180 };
  int even = 1, i, b;
  for (i = 0; g[i]; i++) {
    int v = strchr("0123456789bcdefghjkmnpqrstuvwxyz", g[i]) - "0123456789bcdefghjkmnpqrstuvwxyz";
    for (b = 4; b >= 0; b--, even = !even) { double *r = even ? lo : la, m = (r[0] + r[1]) / 2; r[v >> b & 1 ? 0 : 1] = m; }
  }
  *lat = (la[0] + la[1]) / 2; *lon = (lo[0] + lo[1]) / 2;
}
static void gh_of(double lat, double lon, int len, char *o) {
  double la[2] = { -90, 90 }, lo[2] = { -180, 180 };
  int even = 1, i, b;
  for (i = 0; i < len; i++) {
    int v = 0;
    for (b = 4; b >= 0; b--, even = !even) {
      double *r = even ? lo : la, m = (r[0] + r[1]) / 2, x = even ? lon : lat;
      if (x >= m) { v |= 1 << b; r[0] = m; } else r[1] = m;
    }
    o[i] = "0123456789bcdefghjkmnpqrstuvwxyz"[v];
  }
  o[len] = 0;
}
static Chan *chan(const char *g) { int i; for (i = 0; i < nch; i++) if (!strcmp(ch[i].gh, g)) return &ch[i]; return NULL; }
static void cpath(char *p, size_t n, const char *leaf) {   // the places and the name outlast a restart; keys, messages: the cache
  snprintf(p, n, "%s/%s", !strcmp(leaf, "channels") || !strcmp(leaf, "nick") ? dir : cache, leaf);
}
static void clean(char *s) { for (; *s; s++) if (*s == '|' || (unsigned char)*s < 32) *s = ' '; }
static void load_key(Chan *c) {
  char p[400], leaf[32], hex[80] = "";
  unsigned char pub[32];
  FILE *f;
  snprintf(leaf, sizeof(leaf), "key-%s", c->gh);
  cpath(p, sizeof(p), leaf);
  if ((f = fopen(p, "r"))) { if (fscanf(f, "%64s", hex) != 1) hex[0] = 0; fclose(f); }
  if (!unhex(hex, c->sk, 32) || !sign340(c->sk, NULL, NULL, pub, NULL)) {
    do if (RAND_bytes(c->sk, 32) != 1) exit(1); while (!sign340(c->sk, NULL, NULL, pub, NULL));
    umask(077);
    tohex(c->sk, 32, hex);
    if ((f = fopen(p, "w"))) { fprintf(f, "%s\n", hex); fclose(f); }
  }
  tohex(pub, 32, c->pub);
}
static void save_channel(Chan *c) {
  char p[400], leaf[32], t[410];
  FILE *f;
  int i;
  snprintf(leaf, sizeof(leaf), "log-%s", c->gh);
  cpath(p, sizeof(p), leaf); snprintf(t, sizeof(t), "%s.tmp", p);
  umask(077);
  if (!(f = fopen(t, "w"))) return;
  fprintf(f, "%d\n", c->unread);
  for (i = 0; i < c->n; i++) {
    Str s = { 0 };
    sjson(&s, c->m[i].text);
    fprintf(f, "%lld\t%d\t%s\t%s\t%s\n", (long long)c->m[i].at, c->m[i].mine, c->m[i].id, c->m[i].who, s.p);
    free(s.p);
  }
  fclose(f);
  rename(t, p);
}
static void load_log(Chan *c) {
  static char line[TEXTMAX * 7];
  char p[400], leaf[32];
  FILE *f;
  snprintf(leaf, sizeof(leaf), "log-%s", c->gh);
  cpath(p, sizeof(p), leaf);
  if (!(f = fopen(p, "r"))) return;
  if (fgets(line, sizeof(line), f)) c->unread = atoi(line);
  while (c->n < MAXMS && fgets(line, sizeof(line), f)) {
    Msg *m = &c->m[c->n];
    char *f1 = strtok(line, "\t"), *f2 = strtok(NULL, "\t"), *f3 = strtok(NULL, "\t"), *f4 = strtok(NULL, "\t"), *f5 = strtok(NULL, "\n"), buf[TEXTMAX * 6], *o = buf, *t;
    if (!f1 || !f2 || !f3 || !f4 || !f5 || strlen(f5) >= sizeof(buf)) continue;
    jp = f5;
    if (!(t = jstr(&o))) continue;
    m->at = atoll(f1); m->mine = atoi(f2);
    snprintf(m->id, sizeof(m->id), "%s", f3); snprintf(m->who, sizeof(m->who), "%s", f4); snprintf(m->text, sizeof(m->text), "%s", t);
    c->n++;
  }
  fclose(f);
}
// keeps the list in time order; 0 when this event is there already
static int add_msg(Chan *c, const char *id, time_t at, int mine, const char *who, const char *text) {
  int i;
  Msg *m;
  for (i = 0; i < c->n; i++) if (!strcmp(c->m[i].id, id)) return 0;
  if (c->n == MAXMS) {
    if (at < c->m[0].at) return 0;
    memmove(c->m, c->m + 1, (MAXMS - 1) * sizeof(Msg)); c->n--;
  }
  for (i = c->n; i > 0 && c->m[i - 1].at > at; i--);
  memmove(c->m + i + 1, c->m + i, (c->n - i) * sizeof(Msg));
  c->n++;
  m = &c->m[i];
  m->at = at; m->mine = mine;
  snprintf(m->id, sizeof(m->id), "%s", id);
  snprintf(m->who, sizeof(m->who), "%s", who); clean(m->who);
  snprintf(m->text, sizeof(m->text), "%s", text);
  dirty = 1;
  return 1;
}

// ------------------------------------------------------------------ the files for the app
static int utf8_files(void) { char p[400]; snprintf(p, sizeof(p), "%s/../utf8", dir); return !access(p, F_OK); }
static void to_app(const char *s, FILE *f) {   // UTF-8 as it is, or Latin-1 with ? for the rest
  int u = utf8_files();
  const unsigned char *p = (const unsigned char *)s;
  while (*p) {
    unsigned cp = *p; int n = 1;
    if (cp >= 0xf0) { n = 4; cp &= 7; } else if (cp >= 0xe0) { n = 3; cp &= 15; } else if (cp >= 0xc0) { n = 2; cp &= 31; }
    { int i; for (i = 1; i < n && (p[i] & 0xc0) == 0x80; i++) cp = cp << 6 | (p[i] & 63);
      // a byte that starts no whole UTF-8 sequence is already the app's own (Latin-1: a saved place from Transit)
      if (i < n || (n == 1 && *p >= 0x80)) { if (u && *p >= 0xa0) { fputc(0xc0 | *p >> 6, f); fputc(0x80 | (*p & 63), f); } else fputc(*p >= 0xa0 ? *p : '?', f); p++; continue; } }
    if (cp == '|' || cp < 32) fputc(' ', f);
    else if (u) fwrite(p, 1, n, f);
    else fputc(cp < 128 || (cp >= 0xa0 && cp <= 0xff) ? (int)cp : '?', f);
    p += n;
  }
}
static void from_app(const char *s, char *o, size_t n) {
  size_t k = 0;
  const unsigned char *p = (const unsigned char *)s;
  int u = utf8_files();
  for (; *p && k + 3 < n; p++) {
    if (u || *p < 128) o[k++] = *p;
    else if (*p >= 0xa0) { o[k++] = 0xc0 | *p >> 6; o[k++] = 0x80 | (*p & 63); }
  }
  o[k] = 0;
}
static void stamp(time_t when, char *o, size_t n) {
  time_t a = when + tzmin * 60, b = time(NULL) + tzmin * 60;
  struct tm x, y;
  gmtime_r(&a, &x); gmtime_r(&b, &y);
  if (x.tm_yday == y.tm_yday && x.tm_year == y.tm_year) strftime(o, n, "%H:%M", &x); else strftime(o, n, "%d.%m.", &x);
}
static FILE *view(const char *name, char *t, char *p, size_t n) {
  snprintf(p, n, "%s/%s", dir, name);
  snprintf(t, n, "%s/%s.tmp", dir, name);
  return fopen(t, "w");
}
static void status(const char *s) {
  char t[400], p[400];
  FILE *f = view("status", t, p, sizeof(t));
  if (!f) return;
  fprintf(f, "%s\n", s);
  fclose(f);
  rename(t, p);
}
// places to offer: the saved places of Transit, as the area round each (about 40 km and 5 km across)
static void write_roster(void) {
  char t[400], p[400], src[400], line[600];
  FILE *f = view("roster", t, p, sizeof(t)), *in;
  int n = 0;
  if (!f) return;
  snprintf(src, sizeof(src), "%s/../../Departures/favs", dir);
  if ((in = fopen(src, "r"))) {
    while (n < 40 && fgets(line, sizeof(line), in)) {
      char *s = line, *col[6] = { 0 }, g[13];
      int i, len;
      double la, lo;
      for (i = 0; i < 6 && s; i++) { col[i] = s; if ((s = strchr(s, '\t'))) *s++ = 0; }
      if (!col[5] || sscanf(col[5], "%lf,%lf", &la, &lo) != 2 || la < -90 || la > 90 || lo < -180 || lo > 180) continue;
      for (len = 4; len <= 5; len++, n++) {   // id|name|group|show|status|unread
        gh_of(la, lo, len, g);
        fprintf(f, "%s|#%s|%s||Near ", g, g, len == 4 ? "40 km" : "5 km");   // the tag, then the line under the name
        to_app(col[3] && *col[3] ? col[3] : col[2], f);
        fputs("|0\n", f);
      }
    }
    fclose(in);
  }
  fclose(f);
  rename(t, p);
}
#define BLE_P 24
#define BLE_WHOLE 220000   // the longest packet put together: a picture as bitchat sends it (about 45 KB), with room
#define BLE_M 80
static struct { uint8_t id[8]; char nick[40]; time_t at; } bp[BLE_P];
static struct { uint8_t id[8]; uint64_t ts; time_t at; int mine; char who[40], text[240]; uint8_t peer[8]; int fresh; char name[40], mid[9]; } bm[BLE_M];   // name: the other one, in a private chat   // peer: 0 for a public one
static int ble_link, ble_new;   // connected to a phone; something to show
static char ble_wait[240];   // a message not yet sent, and until when to try
static time_t ble_wait_till, ble_announced, ble_said;
#include "noise.h"
#define BLE_S 6
static struct Sess {
  uint8_t id[8], send[32], recv[32];
  Noise nx;
  int state, unread;   // 0 nothing, 1 we asked, 2 we answered, 3 ready
  uint32_t sn, rn; uint64_t window;
  time_t at, wait_till;
  char wait[240];
} ps[BLE_S];
static struct Sess *sess(const uint8_t *id, int make);
static const char *ble_who(const uint8_t *id);
static int ble_peer_of(const char *g, uint8_t *id);
static void ble_history(int save);
// Reactions, as bitchat writes them: an ordinary message "[react:<8 of the target's id>:<emoji>]". The same one
// again takes it back.
static int react_parse(const char *t, char *target, char *emoji) {
  size_t n = strlen(t);
  if (n < 11 || strncmp(t, "[react:", 7) || t[n - 1] != ']') return 0;
  const char *c = strchr(t + 7, ':');
  if (!c || c == t + 7 || c - (t + 7) > 8 || (t + n - 1) - (c + 1) < 1 || (t + n - 1) - (c + 1) > 32) return 0;
  if (target) { int k = c - (t + 7); for (int i = 0; i < k; i++) target[i] = tolower((unsigned char)t[7 + i]); target[k] = 0; }
  if (emoji) { int k = (t + n - 1) - (c + 1); memcpy(emoji, c + 1, k); emoji[k] = 0; }
  return 1;
}
static void react_word(const char *emoji, FILE *f) {   // a picture where the app has one, else the few usual ones in letters
  static const char *const known[6][2] = { { "\xf0\x9f\x91\x8d", "+1" }, { "\xe2\x9d\xa4", "<3" }, { "\xf0\x9f\x98\x82", ":D" },
    { "\xf0\x9f\x98\xae", ":o" }, { "\xf0\x9f\x98\xa2", ":(" }, { "\xf0\x9f\x94\xa5", "fire" } };
  if (!utf8_files()) for (int i = 0; i < 6; i++) if (!strncmp(emoji, known[i][0], strlen(known[i][0]))) { fputs(known[i][1], f); return; }
  to_app(emoji, f);
}
static void react_sum(int m, FILE *f) {   // the reactions on message m of the same chat
  char em[8][40];
  int count[8] = { 0 }, ne = 0;
  if (!bm[m].mid[0]) return;
  for (int j = 0; j < BLE_M; j++) {
    char target[9], emoji[40];
    int times = 0, first = 1;
    if (!bm[j].ts || memcmp(bm[j].peer, bm[m].peer, 8) || !react_parse(bm[j].text, target, emoji) || strcmp(target, bm[m].mid)) continue;
    for (int k = 0; k < BLE_M; k++) {   // the same one by the same person: every second time takes it back
      if (!bm[k].ts || memcmp(bm[k].peer, bm[m].peer, 8) || strcmp(bm[k].text, bm[j].text) || bm[k].mine != bm[j].mine || memcmp(bm[k].id, bm[j].id, 8)) continue;
      times++;
      if (k < j) first = 0;
    }
    if (!first || !(times & 1)) continue;
    int e = 0;
    while (e < ne && strcmp(em[e], emoji)) e++;
    if (e == ne) { if (ne == 8) continue; snprintf(em[ne++], 40, "%s", emoji); }
    count[e]++;
  }
  for (int e = 0; e < ne; e++) { fputs(e ? " " : "   ", f); react_word(em[e], f); if (count[e] > 1) fprintf(f, "%d", count[e]); }
}
static void ble_line(const char *text, FILE *f) {   // a message as a list shows it
  char emoji[40];
  if (react_parse(text, NULL, emoji)) { fputs("reacted ", f); react_word(emoji, f); } else to_app(text, f);
}
static void ble_mid(char *mid, const uint8_t *sender, uint64_t ts, const uint8_t *text, int n) {   // bitchat's id of a public message
  char in[700], *p = in;
  uint8_t h[32];
  while (n > 0 && isspace(text[n - 1])) n--;
  while (n > 0 && isspace(*text)) { text++; n--; }
  if (n > 600) n = 600;
  for (int i = 0; i < 8; i++) p += sprintf(p, "%02x", sender[i]);
  p += sprintf(p, "|%llu|", (unsigned long long)ts);
  memcpy(p, text, n); p += n;
  SHA256((const unsigned char *)in, p - in, h);
  snprintf(mid, 9, "%02x%02x%02x%02x", h[0], h[1], h[2], h[3]);
}
static void write_views(void) {
  char t[400], p[400], w[16];
  FILE *f;
  int i, k;
  ble_history(0); ble_history(1);
  if ((f = view("convs", t, p, sizeof(t)))) {
    for (i = 0; i < nch; i++) {
      Chan *c = &ch[i];
      Msg *m = c->n ? &c->m[c->n - 1] : NULL;
      if (m) stamp(m->at, w, sizeof(w)); else w[0] = 0;
      fprintf(f, "%s|#%s|%s|%d|1|o|", c->gh, c->gh, w, c->unread);
      if (m) { to_app(m->mine ? "You" : m->who, f); fputs(": ", f); ble_line(m->text, f); }
      fprintf(f, "|%lld\n", m ? (long long)m->at : 0);
    }
    for (k = BLE_M - 1; k >= 0; k--) {   // the Bluetooth chats, each once, with its newest message
      static const uint8_t none[8];
      int j, unread = 0, pub, later = 0;
      char id[20] = "~ble";
      if (!bm[k].ts) continue;
      for (j = k + 1; j < BLE_M; j++) if (bm[j].ts && !memcmp(bm[j].peer, bm[k].peer, 8)) later = 1;
      if (later) continue;
      for (j = 0; j <= k; j++) if (bm[j].ts && !memcmp(bm[j].peer, bm[k].peer, 8) && !react_parse(bm[j].text, NULL, NULL)) unread += bm[j].fresh;
      pub = !memcmp(bm[k].peer, none, 8);
      if (!pub) for (j = 0; j < 8; j++) sprintf(id + 1 + 2 * j, "%02x", bm[k].peer[j]);
      stamp(bm[k].at, w, sizeof(w));
      fprintf(f, "%s|", id); to_app(pub ? "Bluetooth" : ble_who(bm[k].peer), f);
      fprintf(f, "|%s|%d|%d|o|", w, unread, pub);
      to_app(bm[k].mine ? "You" : bm[k].who, f); fputs(": ", f); ble_line(bm[k].text, f);
      fprintf(f, "|%lld\n", (long long)bm[k].at);
    }
    fclose(f);
    rename(t, p);
  }
  if ((f = view("chat", t, p, sizeof(t)))) {
    Chan *c = chan(openGh);
    if (openGh[0] == '~') {
      uint8_t id[8] = { 0 };
      int priv = ble_peer_of(openGh, id);
      struct Sess *x = priv ? sess(id, 0) : NULL;
      fprintf(f, "%s|", openGh); to_app(priv ? ble_who(id) : "Bluetooth", f); fprintf(f, "|%d|o|", !priv);
      to_app(note[0] ? note : !ble_link ? "Looking for a phone in range..." : !priv ? (ble_wait[0] ? "Sending..." : "Public: everyone in range reads this")
             : x && x->state == 3 ? "Private, encrypted end to end" : "Exchanging keys...", f);
      fputc('\n', f);
      for (k = 0; k < BLE_M; k++) if (bm[k].ts && !memcmp(bm[k].peer, id, 8) && !react_parse(bm[k].text, NULL, NULL)) {
        stamp(bm[k].at, w, sizeof(w));
        fprintf(f, "%s\t%s|%c|", w, bm[k].mid, bm[k].mine ? 'o' : 'i');   // after the tab: what a reaction names
        to_app(bm[k].who, f); fputc('|', f);
        to_app(bm[k].text, f); react_sum(k, f); fputc('\n', f);
      }
      if (x && x->wait[0] && !react_parse(x->wait, NULL, NULL)) { fputs("...|o|You|", f); to_app(x->wait, f); fputc('\n', f); }
    }
    if (c) {
      fprintf(f, "%s|#%s|1|o|", c->gh, c->gh);
      to_app(note[0] ? note : "Public: anyone can read this", f);
      fputc('\n', f);
      for (k = 0; k < c->n; k++) {
        stamp(c->m[k].at, w, sizeof(w));
        fprintf(f, "%s|%c|", w, c->m[k].mine ? 'o' : 'i');
        to_app(c->m[k].who, f); fputc('|', f);
        ble_line(c->m[k].text, f); fputc('\n', f);
      }
    }
    fclose(f);
    rename(t, p);
  }
}

// ------------------------------------------------------------------ relays: a WebSocket each
typedef struct { char host[128]; int port, fd, up; SSL *ssl; time_t retry, ping; int wait; unsigned char *rx; size_t n; Str msg, tx; } Relay;
static Relay rl[MAXR];
static int nrl;
static SSL_CTX *ctx;

static void drop(Relay *r, time_t now) {
  if (r->ssl) SSL_free(r->ssl);
  if (r->fd >= 0) close(r->fd);
  r->ssl = NULL; r->fd = -1; r->up = 0; r->n = 0; r->msg.n = 0; r->tx.n = 0;
  r->wait = r->wait ? (r->wait < 300 ? r->wait * 2 : 300) : 5;
  r->retry = now + r->wait;
}
static void flush(Relay *r) {
  while (r->up && r->tx.n) {
    int w = SSL_write(r->ssl, r->tx.p, r->tx.n);
    if (w > 0) { memmove(r->tx.p, r->tx.p + w, r->tx.n - w); r->tx.n -= w; continue; }
    w = SSL_get_error(r->ssl, w);
    if (w != SSL_ERROR_WANT_WRITE && w != SSL_ERROR_WANT_READ) drop(r, time(NULL));
    return;
  }
}
static void frame(Relay *r, int op, const char *data, size_t n) {   // a client's frames are masked
  unsigned char h[14], mask[4], *body;
  size_t i, k = 0;
  if (!r->up || r->tx.n > 100000 || RAND_bytes(mask, 4) != 1) return;
  h[k++] = 0x80 | op;
  if (n < 126) h[k++] = 0x80 | n;
  else { h[k++] = 0x80 | 126; h[k++] = n >> 8; h[k++] = n & 255; }
  memcpy(h + k, mask, 4); k += 4;
  body = malloc(n + 1);
  if (!body) return;
  for (i = 0; i < n; i++) body[i] = data[i] ^ mask[i & 3];
  sadd(&r->tx, (char *)h, k);
  sadd(&r->tx, (char *)body, n);
  free(body);
  flush(r);
}
static void look_req(Relay *r, const Look *l);
static void subscribe(Relay *r, int ri) {
  int i, k;
  for (i = 0; i < nlook; i++) for (k = 0; k < look[i].nrel; k++) if (look[i].rel[k] == ri) look_req(r, &look[i]);
  for (i = 0; i < nch; i++) for (k = 0; k < ch[i].nrel; k++) if (ch[i].rel[k] == ri) {
    char m[256];
    snprintf(m, sizeof(m), "[\"REQ\",\"g-%s\",{\"kinds\":[20000],\"#g\":[\"%s\"],\"since\":%lld,\"limit\":100}]", ch[i].gh, ch[i].gh, (long long)time(NULL) - 3600);
    frame(r, 1, m, strlen(m));
  }
}
static int tcp(const char *host, int port) {
  struct addrinfo hints = { 0 }, *res, *a;
  char ps[8];
  int fd = -1;
  struct timeval tv = { 8, 0 };
  hints.ai_socktype = SOCK_STREAM;
  snprintf(ps, sizeof(ps), "%d", port);
  if (getaddrinfo(host, ps, &hints, &res)) return -1;
  for (a = res; a; a = a->ai_next) {
    if ((fd = socket(a->ai_family, a->ai_socktype, a->ai_protocol)) < 0) continue;
    setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (!connect(fd, a->ai_addr, a->ai_addrlen)) break;
    close(fd); fd = -1;
  }
  freeaddrinfo(res);
  return fd;
}
static int open_relay(Relay *r) {
  unsigned char key[16];
  char k64[32], req[512], res[2048];
  int got = 0, n;
  if ((r->fd = tcp(r->host, r->port)) < 0) return 0;
  r->ssl = SSL_new(ctx);
  SSL_set_fd(r->ssl, r->fd);
  SSL_set_tlsext_host_name(r->ssl, r->host);
  SSL_set_hostflags(r->ssl, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
  if (!SSL_set1_host(r->ssl, r->host) || SSL_connect(r->ssl) != 1) return 0;
  if (RAND_bytes(key, 16) != 1) return 0;
  EVP_EncodeBlock((unsigned char *)k64, key, 16);
  n = snprintf(req, sizeof(req), "GET / HTTP/1.1\r\nHost: %s\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: %s\r\nSec-WebSocket-Version: 13\r\n\r\n", r->host, k64);
  if (SSL_write(r->ssl, req, n) != n) return 0;
  // byte by byte to the empty line: what follows is already frames
  while (got < (int)sizeof(res) - 1) {
    if (SSL_read(r->ssl, res + got, 1) != 1) return 0;
    got++;
    if (got >= 4 && !memcmp(res + got - 4, "\r\n\r\n", 4)) break;
  }
  res[got] = 0;
  if (strncmp(res, "HTTP/1.1 101", 12)) return 0;
  fcntl(r->fd, F_SETFL, fcntl(r->fd, F_GETFL) | O_NONBLOCK);
  SSL_set_mode(r->ssl, SSL_MODE_ACCEPT_MOVING_WRITE_BUFFER | SSL_MODE_ENABLE_PARTIAL_WRITE);
  r->up = 1; r->wait = 0; r->n = 0; r->ping = time(NULL);
  return 1;
}

// ------------------------------------------------------------------ events
static int event_id(const char *pub, long long at, int kind, const char *tags, const char *content, unsigned char id[32]) {
  Str s = { 0 };
  char head[120];
  snprintf(head, sizeof(head), "[0,\"%s\",%lld,%d,", pub, at, kind);
  sput(&s, head); sput(&s, tags); sput(&s, ",");
  sjson(&s, content);
  sput(&s, "]");
  SHA256((unsigned char *)s.p, s.n, id);
  free(s.p);
  return 1;
}
static void on_event(const J *ev) {
  const char *id = jsv(jget(ev, "id")), *pub = jsv(jget(ev, "pubkey")), *sig = jsv(jget(ev, "sig")), *content = jsv(jget(ev, "content"));
  J *tags = jget(ev, "tags"), *kind = jget(ev, "kind"), *at = jget(ev, "created_at"), *t, *e;
  unsigned char pk[32], sg[64], want[32], have[32];
  const char *g = "", *n = "";
  char who[64];
  Str ts = { 0 };
  Chan *c;
  int i, mine;
  time_t now = time(NULL);
  if (!tags || tags->type != 'a' || !kind || (kind->num != 20000 && kind->num != 20001) || !at) return;
  if (at->num > now + 300 || at->num < now - 86400) return;
  if (!unhex(pub, pk, 32) || !unhex(sig, sg, 64) || !unhex(id, have, 32)) return;
  sput(&ts, "[");
  for (t = tags->kid; t; t = t->next) {
    if (t->type != 'a') { free(ts.p); return; }
    sput(&ts, t == tags->kid ? "[" : ",[");
    for (e = t->kid, i = 0; e; e = e->next, i++) {
      if (e->type != 's') { free(ts.p); return; }
      if (i) sput(&ts, ",");
      sjson(&ts, e->s);
    }
    sput(&ts, "]");
    if (t->kid && t->kid->next) {
      if (!strcmp(t->kid->s, "g")) g = t->kid->next->s;
      if (!strcmp(t->kid->s, "n")) n = t->kid->next->s;
    }
  }
  sput(&ts, "]");
  for (i = 0; i < nlook; i++) if (!strcmp(look[i].gh, g)) {
    Look *l = &look[i];
    int k;
    if (!strcmp(pub, l->me)) break;   // yourself
    for (k = 0; k < l->n && strcmp(l->seen[k].pub, pub); k++);
    if (k == l->n) {   // someone new: only a signed event counts
      event_id(pub, at->num, (int)kind->num, ts.p, content, want);
      if (k == MAXSEEN || memcmp(want, have, 32) || !verify340(pk, want, sg)) break;
      snprintf(l->seen[k].pub, sizeof(l->seen[k].pub), "%s", pub);
      l->seen[k].at = 0; l->n++; neardirty = 1;
    }
    if (at->num > l->seen[k].at) l->seen[k].at = at->num;
    break;
  }
  if (kind->num == 20000 && *content && (c = chan(g))) {
    event_id(pub, at->num, 20000, ts.p, content, want);
    for (i = 0; i < c->n; i++) if (!strcmp(c->m[i].id, id)) break;
    if (i == c->n && !memcmp(want, have, 32) && verify340(pk, want, sg)) {
      mine = !strcmp(pub, c->pub);
      snprintf(who, sizeof(who), "%.24s#%s", *n ? n : "anon", pub + 60);
      if (add_msg(c, id, at->num, mine, who, content)) {
        if (!mine && strcmp(openGh, c->gh) && c->unread < 999) c->unread++;
        save_channel(c);
      }
    }
  }
  free(ts.p);
}
static void on_message(Relay *r, char *text) {
  static char dec[RXMAX];
  char *o = dec;
  J *root, *a;
  if (strlen(text) >= sizeof(dec)) return;
  npool = 0; jp = text;
  root = jval(&o, 0);
  if (!root || root->type != 'a' || !(a = root->kid)) return;
  if (!strcmp(jsv(a), "EVENT") && a->next && a->next->next) on_event(a->next->next);
  else if (!strcmp(jsv(a), "OK") && a->next && a->next->next && a->next->next->next) {
    // a relay refusing our message is told only if none takes it: the message comes back from those that do
    if (a->next->next->type == 'l' && strstr(text, ",false,")) fprintf(stderr, "%s refused: %s\n", r->host, jsv(a->next->next->next));
  }
}
static void on_read(Relay *r) {
  int got;
  for (;;) {
    if (r->n >= RXMAX) { drop(r, time(NULL)); return; }
    got = SSL_read(r->ssl, r->rx + r->n, RXMAX - r->n);
    if (got <= 0) {
      int e = SSL_get_error(r->ssl, got);
      if (e != SSL_ERROR_WANT_READ && e != SSL_ERROR_WANT_WRITE) drop(r, time(NULL));
      return;
    }
    r->n += got;
    for (;;) {
      size_t len, h = 2;
      int op, fin;
      unsigned char *p = r->rx;
      if (r->n < 2) break;
      fin = p[0] & 0x80; op = p[0] & 15; len = p[1] & 127;
      if (p[1] & 0x80) { drop(r, time(NULL)); return; }
      if (len == 126) { if (r->n < 4) break; len = p[2] << 8 | p[3]; h = 4; }
      else if (len == 127) { drop(r, time(NULL)); return; }
      if (h + len > RXMAX) { drop(r, time(NULL)); return; }
      if (r->n < h + len) break;
      if (op == 9) frame(r, 10, (char *)p + h, len < 125 ? len : 125);
      else if (op == 8) { drop(r, time(NULL)); return; }
      else if (op == 0 || op == 1) {
        if (op == 1) r->msg.n = 0;
        if (r->msg.n + len < RXMAX) sadd(&r->msg, (char *)p + h, len); else r->msg.n = 0;
        if (fin && r->msg.n) { on_message(r, r->msg.p); r->msg.n = 0; }
      }
      if (!r->up) return;
      memmove(p, p + h + len, r->n - h - len);
      r->n -= h + len;
    }
  }
}

// ------------------------------------------------------------------ which relays a channel uses (as bitchat picks them)
typedef struct { char host[128]; double score; } Cand;
static void pick_relays(Chan *c) {
  char p[400], line[300];
  Cand top[NREL];
  int n = 0, i, k;
  double la, lo, rad = 3.14159265358979323846 / 180, qx, qy, qz;
  FILE *f;
  c->nrel = 0;
  cpath(p, sizeof(p), "relays.csv");
  if (!(f = fopen(p, "r"))) return;
  gh_center(c->gh, &la, &lo);
  qx = cos(la * rad) * cos(lo * rad); qy = cos(la * rad) * sin(lo * rad); qz = sin(la * rad);
  while (fgets(line, sizeof(line), f)) {
    char host[128], *h = host;
    double a, o, s;
    if (sscanf(line, "%127[^,],%lf,%lf", host, &a, &o) != 3) continue;
    if (!strncmp(h, "wss://", 6)) h += 6;
    if (strchr(h, '/')) *strchr(h, '/') = 0;
    if (!*h || h[strspn(h, "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789.-:")]) continue;
    s = 1 - (qx * cos(a * rad) * cos(o * rad) + qy * cos(a * rad) * sin(o * rad) + qz * sin(a * rad));
    for (i = 0; i < n && (top[i].score < s || (top[i].score == s && strcmp(top[i].host, h) < 0)); i++);
    for (k = 0; k < n; k++) if (!strcmp(top[k].host, h)) break;
    if (k < n || i >= NREL) continue;
    if (n < NREL) n++;
    memmove(top + i + 1, top + i, (n - 1 - i) * sizeof(Cand));
    snprintf(top[i].host, sizeof(top[i].host), "%s", h); top[i].score = s;
  }
  fclose(f);
  for (i = 0; i < n; i++) {
    char host[128];
    int port = 443, j;
    char *colon;
    snprintf(host, sizeof(host), "%s", top[i].host);
    if ((colon = strchr(host, ':'))) { *colon = 0; port = atoi(colon + 1); }
    for (j = 0; j < nrl; j++) if (rl[j].port == port && !strcmp(rl[j].host, host)) break;
    if (j == nrl) {
      if (nrl == MAXR) continue;
      memset(&rl[j], 0, sizeof(Relay));
      snprintf(rl[j].host, sizeof(rl[j].host), "%s", host); rl[j].port = port; rl[j].fd = -1;
      rl[j].rx = malloc(RXMAX);
      if (!rl[j].rx) continue;
      nrl++;
    }
    c->rel[c->nrel++] = j;
  }
}
static int used(int ri) {
  int i, k;
  for (i = 0; i < nch; i++) for (k = 0; k < ch[i].nrel; k++) if (ch[i].rel[k] == ri) return 1;
  for (i = 0; i < nlook; i++) for (k = 0; k < look[i].nrel; k++) if (look[i].rel[k] == ri) return 1;
  return 0;
}

// ------------------------------------------------------------------ who is around
// bitchat's apps say "here" (kind 20001, no name) every minute or so in areas of 2, 4 and 5 characters
static void look_req(Relay *r, const Look *l) {
  char m[256];
  snprintf(m, sizeof(m), "[\"REQ\",\"n-%s\",{\"kinds\":[20000,20001],\"#g\":[\"%s\"],\"since\":%lld,\"limit\":100}]", l->gh, l->gh, (long long)time(NULL) - 300);
  frame(r, 1, m, strlen(m));
}
static void write_near(void) {   // area|size|place|how many were there in the last five minutes
  char t[400], p[400];
  FILE *f = view("near", t, p, sizeof(t));
  time_t now = time(NULL);
  int i, k, n;
  if (!f) return;
  for (i = 0; i < nlook; i++) {
    for (k = n = 0; k < look[i].n; k++) if (look[i].seen[k].at > now - 300) n++;
    fprintf(f, "%s|%s|", look[i].gh, strlen(look[i].gh) == 4 ? "40 km" : "5 km");
    to_app(look[i].place, f);
    fprintf(f, "|%d\n", n);
  }
  fclose(f);
  rename(t, p);
}
static void look_stop(void) {
  int i, k;
  for (i = 0; i < nlook; i++) for (k = 0; k < look[i].nrel; k++) {
    char m[64];
    snprintf(m, sizeof(m), "[\"CLOSE\",\"n-%s\"]", look[i].gh);
    if (rl[look[i].rel[k]].up) frame(&rl[look[i].rel[k]], 1, m, strlen(m));
  }
  nlook = 0;
}
// where you are, as Transit knows it: the place chosen with "I am here", else Home, else the first one saved
static int where_line(char *out, size_t max) {
  char src[400], here[64] = "", line[600];
  FILE *f;
  int best = 0;
  snprintf(src, sizeof(src), "%s/../../Departures/here", dir);
  if ((f = fopen(src, "r"))) { if (fgets(here, sizeof(here), f)) here[strcspn(here, "\r\n")] = 0; fclose(f); }
  snprintf(src, sizeof(src), "%s/../../Departures/favs", dir);
  if (!(f = fopen(src, "r"))) return 0;
  while (fgets(line, sizeof(line), f)) {
    char copy[600], labels[80], *s = copy, *col[6] = { 0 };
    int i, rank;
    snprintf(copy, sizeof(copy), "%s", line);
    for (i = 0; i < 6 && s; i++) { col[i] = s; if ((s = strchr(s, '\t'))) *s++ = 0; }
    if (!col[5]) continue;
    snprintf(labels, sizeof(labels), ",%s,", col[0]);
    rank = here[0] && !strcmp(col[4], here) ? 3 : strstr(labels, ",Home,") ? 2 : 1;
    if (rank > best) { best = rank; snprintf(out, max, "%s", line); }
  }
  fclose(f);
  return best;
}
static void look_start(void) {
  char line[600];
  int i, k, len;
  look_stop();
  if (!look && !(look = calloc(MAXLOOK, sizeof(Look)))) return;
  if (where_line(line, sizeof(line))) {
    char *s = line, *col[6] = { 0 }, g[13];
    double la, lo;
    for (i = 0; i < 6 && s; i++) { col[i] = s; if ((s = strchr(s, '\t'))) *s++ = 0; }
    if (col[5] && sscanf(col[5], "%lf,%lf", &la, &lo) == 2 && la >= -90 && la <= 90 && lo >= -180 && lo <= 180)
      for (len = 4; len <= 5; len++) {
        static Chan tmp;
        Look *l = &look[nlook];
        gh_of(la, lo, len, g);
        snprintf(tmp.gh, sizeof(tmp.gh), "%s", g);
        pick_relays(&tmp);
        if (!tmp.nrel) continue;
        memset(l, 0, sizeof(*l));
        snprintf(l->gh, sizeof(l->gh), "%s", g);
        snprintf(l->place, sizeof(l->place), "%s", col[3] && *col[3] ? col[3] : col[2]);
        load_key(&tmp);   // the key this area has when you write there too
        snprintf(l->me, sizeof(l->me), "%s", tmp.pub);
        l->nrel = tmp.nrel < LOOKREL ? tmp.nrel : LOOKREL;
        memcpy(l->rel, tmp.rel, l->nrel * sizeof(int));
        nlook++;
        for (k = 0; k < l->nrel; k++) if (rl[l->rel[k]].up) look_req(&rl[l->rel[k]], l);
      }
  }
  neardirty = 1;
}

// ------------------------------------------------------------------ being seen: only when "Show me here" is on
// bitchat's presence (kind 20001): the area and nothing else, no name, no text, signed with the area's own key
static int shown(void) { char p[400]; snprintf(p, sizeof(p), "%s/show", dir); return !access(p, F_OK); }
static void send_msg(Chan *c, const char *text);
static int say_here(const Look *l) {
  unsigned char id[32], aux[32], pub[32], sig[64];
  char idh[65], sigh[129], head[200];
  static Chan me;
  Str tags = { 0 }, ev = { 0 };
  long long at = time(NULL);
  int k, sent = 0;
  snprintf(me.gh, sizeof(me.gh), "%s", l->gh);
  load_key(&me);
  if (RAND_bytes(aux, 32) != 1) return 0;
  sput(&tags, "[[\"g\",\""); sput(&tags, l->gh); sput(&tags, "\"]]");
  event_id(me.pub, at, 20001, tags.p, "", id);
  if (sign340(me.sk, id, aux, pub, sig)) {
    tohex(id, 32, idh); tohex(sig, 64, sigh);
    sput(&ev, "[\"EVENT\",{\"id\":\""); sput(&ev, idh); sput(&ev, "\",\"pubkey\":\""); sput(&ev, me.pub);
    snprintf(head, sizeof(head), "\",\"created_at\":%lld,\"kind\":20001,\"tags\":", at);
    sput(&ev, head); sput(&ev, tags.p); sput(&ev, ",\"content\":\"\",\"sig\":\""); sput(&ev, sigh); sput(&ev, "\"}]");
    for (k = 0; k < l->nrel; k++) if (rl[l->rel[k]].up) { frame(&rl[l->rel[k]], 1, ev.p, ev.n); sent++; }
  }
  free(tags.p); free(ev.p);
  return sent;
}
static void beat(time_t now) {   // every 40 to 80 seconds, as bitchat does
  static time_t next;
  unsigned char r = 0;
  int i, sent = 0;
  if (!shown()) { next = 0; if (!viewing && nlook) look_stop(); return; }
  if (!nlook) look_start();
  if (now < next) return;
  for (i = 0; i < nlook; i++) sent += say_here(&look[i]);
  if (!sent) return;   // no relay yet: try again next round
  RAND_bytes(&r, 1);
  next = now + 40 + r % 41;
}

// ------------------------------------------------------------------ what the app asks for
static void save_channels(void) {
  char p[400];
  FILE *f;
  int i;
  cpath(p, sizeof(p), "channels");
  if (!(f = fopen(p, "w"))) return;
  for (i = 0; i < nch; i++) fprintf(f, "%s\n", ch[i].gh);
  fclose(f);
}
static Chan *join(const char *g) {
  Chan *c = chan(g);
  int k;
  if (c) return c;
  if (nch == MAXCH) { snprintf(note, sizeof(note), "Five places at most: leave one first"); return NULL; }
  c = &ch[nch];
  memset(c, 0, sizeof(*c));
  snprintf(c->gh, sizeof(c->gh), "%s", g);
  if (!(c->m = calloc(MAXMS, sizeof(Msg)))) return NULL;
  nch++;
  load_key(c); load_log(c); pick_relays(c);
  for (k = 0; k < c->nrel; k++) if (rl[c->rel[k]].up) subscribe(&rl[c->rel[k]], c->rel[k]);
  save_channels();
  dirty = 1;
  return c;
}
static void leave(const char *g) {
  Chan *c = chan(g);
  char p[400], leaf[32];
  int i, k;
  if (!c) return;
  for (k = 0; k < c->nrel; k++) { char m[64]; snprintf(m, sizeof(m), "[\"CLOSE\",\"g-%s\"]", c->gh); frame(&rl[c->rel[k]], 1, m, strlen(m)); }
  snprintf(leaf, sizeof(leaf), "log-%s", c->gh); cpath(p, sizeof(p), leaf); unlink(p);
  snprintf(leaf, sizeof(leaf), "key-%s", c->gh); cpath(p, sizeof(p), leaf); unlink(p);   // joining again is a new person
  free(c->m);
  i = c - ch;
  memmove(c, c + 1, (nch - i - 1) * sizeof(Chan));
  nch--;
  save_channels();
  dirty = 1;
}
static void send_msg(Chan *c, const char *text) {
  unsigned char id[32], aux[32], pub[32], sig[64];
  char idh[65], sigh[129], head[200];
  Str tags = { 0 }, ev = { 0 };
  long long at = time(NULL);
  int k, sent = 0;
  if (RAND_bytes(aux, 32) != 1) return;
  // "teleport": the Kindle has no GPS, so it cannot say it is at the place (bitchat marks such senders)
  sput(&tags, "[[\"g\",\""); sput(&tags, c->gh); sput(&tags, "\"]");
  if (nick[0]) { sput(&tags, ",[\"n\","); sjson(&tags, nick); sput(&tags, "]"); }
  sput(&tags, ",[\"t\",\"teleport\"]]");
  event_id(c->pub, at, 20000, tags.p, text, id);
  if (!sign340(c->sk, id, aux, pub, sig)) goto done;
  tohex(id, 32, idh); tohex(sig, 64, sigh);
  sput(&ev, "[\"EVENT\",{\"id\":\""); sput(&ev, idh); sput(&ev, "\",\"pubkey\":\""); sput(&ev, c->pub);
  snprintf(head, sizeof(head), "\",\"created_at\":%lld,\"kind\":20000,\"tags\":", at);
  sput(&ev, head); sput(&ev, tags.p); sput(&ev, ",\"content\":"); sjson(&ev, text);
  sput(&ev, ",\"sig\":\""); sput(&ev, sigh); sput(&ev, "\"}]");
  for (k = 0; k < c->nrel; k++) if (rl[c->rel[k]].up) { frame(&rl[c->rel[k]], 1, ev.p, ev.n); sent++; }
  if (sent) {
    char who[64];
    snprintf(who, sizeof(who), "%.24s#%s", nick[0] ? nick : "anon", c->pub + 60);
    add_msg(c, idh, at, 1, who, text);
    save_channel(c);
    note[0] = 0;
  } else snprintf(note, sizeof(note), "Not sent: no relay connected");
done:
  free(tags.p); free(ev.p);
  dirty = 1;
}
// What a bitchat phone near by tells over Bluetooth (kbt writes each notification to bc.rx): signed announces give
// names, public messages their text. Nothing is answered.
static struct { uint8_t id[8]; int total, got; uint8_t *part[640]; int len[640]; time_t at; } frag;   // room for a picture
static int inf_bit(const uint8_t *in, int n, int *pos) { if (*pos >= n * 8) return -1; int b = in[*pos >> 3] >> (*pos & 7) & 1; (*pos)++; return b; }
static int inf_bits(const uint8_t *in, int n, int *pos, int c) { int v = 0; for (int i = 0; i < c; i++) { int b = inf_bit(in, n, pos); if (b < 0) return -1; v |= b << i; } return v; }
static int inf_sym(const uint8_t *in, int n, int *pos, const uint16_t *cnt, const uint16_t *sym) {
  int code = 0, first = 0, index = 0;
  for (int len = 1; len < 16; len++) {
    int b = inf_bit(in, n, pos);
    if (b < 0) return -1;
    code |= b;
    if (code - first < cnt[len]) return sym[index + code - first];
    index += cnt[len]; first = (first + cnt[len]) << 1; code <<= 1;
  }
  return -1;
}
static void inf_build(const uint8_t *len, int n, uint16_t *cnt, uint16_t *sym) {
  uint16_t off[16];
  memset(cnt, 0, 16 * sizeof(*cnt));
  for (int i = 0; i < n; i++) cnt[len[i]]++;
  cnt[0] = 0; off[1] = 0;
  for (int i = 1; i < 15; i++) off[i + 1] = off[i] + cnt[i];
  for (int i = 0; i < n; i++) if (len[i]) sym[off[len[i]]++] = i;
}
static int inflate_raw(const uint8_t *in, int n, uint8_t *out, int max) {   // raw deflate (RFC 1951); -1: not it
  static const uint16_t lb[29] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
  static const uint8_t le_[29] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
  static const uint16_t db[30] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
  static const uint8_t de[30] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
  static const uint8_t order[19] = { 16,17,18,0,8,7,9,6,10,5,11,4,12,3,13,2,14,1,15 };
  uint16_t lc[16], ls[288], dc[16], ds[32];
  uint8_t len[320];
  int pos = 0, o = 0, last = 0;
  while (!last) {
    last = inf_bit(in, n, &pos);
    int type = inf_bits(in, n, &pos, 2);
    if (last < 0 || type < 0 || type == 3) return -1;
    if (type == 0) {
      pos = (pos + 7) & ~7;
      int l = inf_bits(in, n, &pos, 16);
      if (l < 0 || inf_bits(in, n, &pos, 16) < 0 || pos / 8 + l > n || o + l > max) return -1;
      memcpy(out + o, in + pos / 8, l); o += l; pos += l * 8;
      continue;
    }
    if (type == 1) {
      for (int i = 0; i < 288; i++) len[i] = i < 144 ? 8 : i < 256 ? 9 : i < 280 ? 7 : 8;
      inf_build(len, 288, lc, ls);
      for (int i = 0; i < 30; i++) len[i] = 5;
      inf_build(len, 30, dc, ds);
    } else {
      int nl = inf_bits(in, n, &pos, 5) + 257, nd = inf_bits(in, n, &pos, 5) + 1, nc = inf_bits(in, n, &pos, 4) + 4;
      if (nl > 286 || nd > 30 || nc < 4) return -1;
      uint8_t cl[19] = { 0 };
      uint16_t cc[16], cs[19];
      for (int i = 0; i < nc; i++) cl[order[i]] = inf_bits(in, n, &pos, 3) & 7;
      inf_build(cl, 19, cc, cs);
      for (int i = 0; i < nl + nd;) {
        int s = inf_sym(in, n, &pos, cc, cs), rep = 0, val = 0;
        if (s < 0) return -1;
        if (s < 16) { len[i++] = s; continue; }
        if (s == 16) { if (!i) return -1; val = len[i - 1]; rep = 3 + inf_bits(in, n, &pos, 2); }
        else if (s == 17) rep = 3 + inf_bits(in, n, &pos, 3);
        else rep = 11 + inf_bits(in, n, &pos, 7);
        if (rep < 0 || i + rep > nl + nd) return -1;
        while (rep--) len[i++] = val;
      }
      inf_build(len, nl, lc, ls);
      inf_build(len + nl, nd, dc, ds);
    }
    for (;;) {
      int s = inf_sym(in, n, &pos, lc, ls);
      if (s < 0 || s > 285) return -1;
      if (s == 256) break;
      if (s < 256) { if (o >= max) return -1; out[o++] = s; continue; }
      int l = lb[s - 257] + inf_bits(in, n, &pos, le_[s - 257]), d = inf_sym(in, n, &pos, dc, ds);
      if (d < 0 || d > 29) return -1;
      int dist = db[d] + inf_bits(in, n, &pos, de[d]);
      if (dist > o || o + l > max) return -1;
      for (; l; l--, o++) out[o] = out[o - dist];
    }
  }
  return o;
}
static void ble_text(char *to, size_t max, const uint8_t *s, int n) {   // one line, no separators
  int k = 0;
  for (int i = 0; i < n && k + 1 < (int)max; i++) to[k++] = s[i] < 32 || s[i] == '|' || s[i] == 127 ? ' ' : s[i];
  while (k && ((uint8_t)to[k - 1] & 0xc0) == 0x80 && k + 1 >= (int)max) k--;
  to[k] = 0;
}
static int ble_to_me(const uint8_t *id);
static int ed_ok(const uint8_t *key, const uint8_t *sig, const uint8_t *m, size_t n) {
  EVP_PKEY *p = EVP_PKEY_new_raw_public_key(EVP_PKEY_ED25519, NULL, key, 32);
  EVP_MD_CTX *c = EVP_MD_CTX_new();
  int ok = p && c && EVP_DigestVerifyInit(c, NULL, NULL, NULL, p) == 1 && EVP_DigestVerify(c, sig, 64, m, n) == 1;
  EVP_MD_CTX_free(c); EVP_PKEY_free(p);
  return ok;
}
// What bitchat signs is the packet with ttl 0 and no signature, filled up to a block size the way PKCS#7 does it: the
// next 256, or in other versions the next of 256, 512, 1024, 2048 with 16 to spare. Unpadded is tried too.
static int sig_ok(const uint8_t *key, const uint8_t *sig, const uint8_t *m, int n) {
  static uint8_t buf[2048];
  int to[3] = { n, (n + 255) / 256 * 256, 256 }, i, k;
  while (to[2] < n + 16 && to[2] < 2048) to[2] *= 2;
  for (i = 0; i < 3; i++) {
    k = to[i];
    if (k < n || k - n > 255 || k > (int)sizeof(buf)) continue;
    memcpy(buf, m, n); memset(buf + n, k - n, k - n);
    if (ed_ok(key, sig, buf, k)) return 1;
  }
  return 0;
}
static void ble_private(const uint8_t *sender, int type, const uint8_t *pay, int len);
static void ble_picture(const uint8_t *sender, const uint8_t *peer, const uint8_t *file, int len);
static void ble_packet(const uint8_t *d, int n, int depth) {
  static uint8_t big[BLE_WHOLE], signed_[8192];
  if (n < 22 || (d[0] != 1 && d[0] != 2)) return;
  int head = d[0] == 2 ? 16 : 14, flags = d[11], type = d[1];
  long plen = d[0] == 2 ? (long)d[12] << 24 | d[13] << 16 | d[14] << 8 | d[15] : d[12] << 8 | d[13];
  int at = head, end;
  const uint8_t *sender = d + at, *pay;
  at += 8;
  if (flags & 1) at += 8;
  if (d[0] == 2 && (flags & 8)) { if (at >= n) return; at += 1 + d[at] * 8; }
  if (plen < 0 || plen > n || at + plen > n) return;
  end = at + plen;
  pay = d + at;
  int len = plen;
  if ((flags & 2) && end + 64 > n) return;
  if (flags & 4) {   // compressed: the size it had, then deflate
    int lf = d[0] == 2 ? 4 : 2;
    if (len < lf) return;
    int want = lf == 4 ? pay[0] << 24 | pay[1] << 16 | pay[2] << 8 | pay[3] : pay[0] << 8 | pay[1];
    if (want < 0 || want > (int)sizeof(big) || inflate_raw(pay + lf, len - lf, big, want) != want) return;
    pay = big; len = want;
  }
  if (type == 0x20 && !depth && len > 13) {   // a piece of a longer packet
    int i = pay[8] << 8 | pay[9], total = pay[10] << 8 | pay[11];
    if (total < 1 || total > 640 || i >= total) return;
    if (memcmp(frag.id, pay, 8) || frag.total != total) { for (int k = 0; k < 640; k++) free(frag.part[k]); memset(&frag, 0, sizeof(frag)); memcpy(frag.id, pay, 8); frag.total = total; }
    if (frag.part[i] || !(frag.part[i] = malloc(len - 13))) return;
    memcpy(frag.part[i], pay + 13, len - 13); frag.len[i] = len - 13;
    if (++frag.got < total) return;
    static uint8_t whole[BLE_WHOLE];
    int w = 0;
    for (int k = 0; k < total; k++) { if (w + frag.len[k] > (int)sizeof(whole)) return; memcpy(whole + w, frag.part[k], frag.len[k]); w += frag.len[k]; }
    ble_packet(whole, w, 1);
    return;
  }
  if (type == 1) {   // announce: type, length, value: 1 the name, 3 the key that signs
    const uint8_t *nick = NULL, *key = NULL;
    int nn = 0;
    for (int i = 0; i + 2 <= len && i + 2 + pay[i + 1] <= len; i += 2 + pay[i + 1]) {
      if (pay[i] == 1) { nick = pay + i + 2; nn = pay[i + 1]; }
      if (pay[i] == 3 && pay[i + 1] == 32) key = pay + i + 2;
    }
    if (!nick || !key || !(flags & 2) || end > (int)sizeof(signed_)) return;
    memcpy(signed_, d, end); signed_[2] = 0; signed_[11] &= ~(2 | 0x10);   // as signed: ttl 0, no signature
    if (!sig_ok(key, d + end, signed_, end)) return;
    int x = 0;
    for (int i = 0; i < BLE_P; i++) { if (bp[i].at && !memcmp(bp[i].id, sender, 8)) { x = i; break; } if (bp[i].at < bp[x].at) x = i; }
    memcpy(bp[x].id, sender, 8); bp[x].at = time(NULL);
    ble_text(bp[x].nick, sizeof(bp[x].nick), nick, nn);
  } else if (type == 2 && len > 0) {
    uint64_t ts = 0;
    for (int i = 3; i < 11; i++) ts = ts << 8 | d[i];
    for (int i = 0; i < BLE_M; i++) if (bm[i].ts == ts && !memcmp(bm[i].id, sender, 8)) return;
    memmove(bm, bm + 1, sizeof(bm[0]) * (BLE_M - 1));
    memset(&bm[BLE_M - 1], 0, sizeof(bm[0]));
    memcpy(bm[BLE_M - 1].id, sender, 8); bm[BLE_M - 1].ts = ts; bm[BLE_M - 1].at = time(NULL);
    snprintf(bm[BLE_M - 1].who, sizeof(bm[0].who), "someone");
    for (int j = 0; j < BLE_P; j++) if (bp[j].at && !memcmp(bp[j].id, sender, 8)) snprintf(bm[BLE_M - 1].who, sizeof(bm[0].who), "%s", bp[j].nick);
    ble_text(bm[BLE_M - 1].text, sizeof(bm[0].text), pay, len);
    bm[BLE_M - 1].fresh = strcmp(openGh, "~ble") != 0;
    ble_mid(bm[BLE_M - 1].mid, sender, ts, pay, len);
    ble_new = 1;
  } else if (type == 0x22 && !(flags & 1)) {
    ble_picture(sender, NULL, pay, len);
  } else if ((type == 0x10 || type == 0x11) && (flags & 1)) {
    if (ble_to_me(d + head + 8)) ble_private(sender, type, pay, len);
  } else if (type == 3) {
    for (int i = 0; i < BLE_P; i++) if (!memcmp(bp[i].id, sender, 8)) memset(&bp[i], 0, sizeof(bp[i]));
  }
}
static void ble_take(const char *k) {
  char path[600], take[620];
  static char line[1100];
  static uint8_t pkt[540];
  snprintf(path, sizeof(path), "%s/bc.rx", k); snprintf(take, sizeof(take), "%s.take", path);
  if (rename(path, take)) return;
  FILE *f = fopen(take, "r");
  if (!f) return;
  while (fgets(line, sizeof(line), f)) {
    int n = 0;
    unsigned v;
    while (n < (int)sizeof(pkt) && sscanf(line + 2 * n, "%2x", &v) == 1) pkt[n++] = v;
    ble_packet(pkt, n, 0);
  }
  fclose(f); unlink(take);
}
static void ble_app(const char *s, FILE *f) { to_app(s, f); }
// ---- writing: our own keys (kept in the cache), an announcement so that our messages verify, then the message. Public:
// everyone in range reads it. Nothing of this is sent before the first message is written.
static struct { uint8_t xsk[32], xpub[32], esk[32], epub[32], id[8]; int have; } me_;
static int raw_pub(int type, const uint8_t *sk, uint8_t *pub) {
  EVP_PKEY *p = EVP_PKEY_new_raw_private_key(type, NULL, sk, 32);
  size_t n = 32;
  int ok = p && EVP_PKEY_get_raw_public_key(p, pub, &n) == 1;
  EVP_PKEY_free(p);
  return ok;
}
static int ble_keys(void) {
  char p[600];
  uint8_t h[32], k[64];
  FILE *f;
  if (me_.have) return 1;
  snprintf(p, sizeof(p), "%s/ble-key", cache);
  f = fopen(p, "r");
  if (!f || fread(k, 1, 64, f) != 64) {
    if (RAND_bytes(k, 64) != 1) { if (f) fclose(f); return 0; }
    if (f) fclose(f);
    umask(077);
    if ((f = fopen(p, "w"))) { if (fwrite(k, 1, 64, f) != 64) {} }
  }
  if (f) fclose(f);
  memcpy(me_.xsk, k, 32); memcpy(me_.esk, k + 32, 32);
  if (!raw_pub(EVP_PKEY_X25519, me_.xsk, me_.xpub) || !raw_pub(EVP_PKEY_ED25519, me_.esk, me_.epub)) return 0;
  SHA256(me_.xpub, 32, h); memcpy(me_.id, h, 8);   // who we are on the mesh
  return me_.have = 1;
}
static const char *ble_name(char *out, size_t max) {
  if (nick[0]) snprintf(out, max, "%s", nick);
  else snprintf(out, max, "anon%04u", (unsigned)(me_.id[0] << 8 | me_.id[1]) % 10000);
  return out;
}
static int ble_build(uint8_t type, uint64_t ts, const uint8_t *pay, int len, uint8_t *out) {   // a signed packet; its length
  uint8_t pre[1024];
  size_t sl = 64;
  int n = 22 + len, block = 256;
  if (len > 400) return 0;
  out[0] = 1; out[1] = type; out[2] = 0;
  for (int i = 0; i < 8; i++) out[3 + i] = ts >> (56 - 8 * i);
  out[11] = 0; out[12] = len >> 8; out[13] = len;
  memcpy(out + 14, me_.id, 8); memcpy(out + 22, pay, len);
  memcpy(pre, out, n);
  while (block < n + 16) block *= 2;   // signed: ttl 0, no signature, filled to a block
  if (block - n <= 255) { memset(pre + n, block - n, block - n); }
  EVP_PKEY *k = EVP_PKEY_new_raw_private_key(EVP_PKEY_ED25519, NULL, me_.esk, 32);
  EVP_MD_CTX *c = EVP_MD_CTX_new();
  int ok = k && c && EVP_DigestSignInit(c, NULL, NULL, NULL, k) == 1 && EVP_DigestSign(c, out + n, &sl, pre, block - n <= 255 ? block : n) == 1;
  EVP_MD_CTX_free(c); EVP_PKEY_free(k);
  out[2] = 7; out[11] = 2;
  return ok ? n + 64 : 0;
}
static int ble_write(const char *k, const uint8_t *d, int n) {
  char path[600], line[1100] = "bcsend ";
  int fd, at = 7, ok;
  if (n <= 0 || at + 2 * n + 2 > (int)sizeof(line)) return 0;
  for (int i = 0; i < n; i++) at += snprintf(line + at, sizeof(line) - at, "%02x", d[i]);
  line[at++] = '\n';
  snprintf(path, sizeof(path), "%s/ctl", k);
  if ((fd = open(path, O_WRONLY | O_NONBLOCK)) < 0) return 0;
  ok = write(fd, line, at) == at;
  close(fd);
  return ok;
}
static void ble_announce(const char *k) {
  uint8_t pay[128], pkt[1024];
  char name[40];
  struct timeval tv;
  int p = 0, n;
  if (!ble_keys()) return;
  ble_name(name, sizeof(name));
  n = strlen(name);
  pay[p++] = 1; pay[p++] = n; memcpy(pay + p, name, n); p += n;
  pay[p++] = 2; pay[p++] = 32; memcpy(pay + p, me_.xpub, 32); p += 32;
  pay[p++] = 3; pay[p++] = 32; memcpy(pay + p, me_.epub, 32); p += 32;
  gettimeofday(&tv, NULL);
  if ((n = ble_build(1, (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000, pay, p, pkt)) && ble_write(k, pkt, n)) ble_announced = time(NULL);
}
// ---- private messages: a Noise session with one person, started when their chat is opened or when they start one
static int ble_to_me(const uint8_t *id) { return ble_keys() && !memcmp(id, me_.id, 8); }
static struct Sess *sess(const uint8_t *id, int make) {
  int old = 0, i;
  for (i = 0; i < BLE_S; i++) { if (ps[i].at && !memcmp(ps[i].id, id, 8)) return &ps[i]; if (ps[i].at < ps[old].at) old = i; }
  if (!make) return NULL;
  memset(&ps[old], 0, sizeof(ps[old]));
  memcpy(ps[old].id, id, 8); ps[old].at = time(NULL);
  return &ps[old];
}
static const char *ble_who(const uint8_t *id) {
  for (int j = 0; j < BLE_P; j++) if (bp[j].at && !memcmp(bp[j].id, id, 8)) return bp[j].nick;
  for (int j = BLE_M - 1; j >= 0; j--) if (bm[j].name[0] && !memcmp(bm[j].peer, id, 8)) return bm[j].name;   // out of range: as we knew them
  return "someone";
}
static int ble_is_open(const uint8_t *peer) {
  char id[20] = "~ble";
  static const uint8_t none[8];
  if (memcmp(peer, none, 8)) for (int i = 0; i < 8; i++) sprintf(id + 1 + 2 * i, "%02x", peer[i]);
  return !strcmp(openGh, id);
}
static char ble_dir[300];   // kbt's folder, for answers from inside the reader
static int ble_direct(const uint8_t *to, int type, const uint8_t *pay, int len) {   // to one person, unsigned, padded as bitchat does
  uint8_t p[560];
  struct timeval tv;
  int n = 30 + len, block = 256;
  if (len > 440 || !ble_keys()) return 0;
  gettimeofday(&tv, NULL);
  uint64_t ts = (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
  p[0] = 1; p[1] = type; p[2] = 7;
  for (int i = 0; i < 8; i++) p[3 + i] = ts >> (56 - 8 * i);
  p[11] = 1; p[12] = len >> 8; p[13] = len;
  memcpy(p + 14, me_.id, 8); memcpy(p + 22, to, 8); memcpy(p + 30, pay, len);
  while (block < n) block *= 2;
  if (block - n <= 255 && block <= 512) { memset(p + n, block - n, block - n); n = block; }
  return ble_write(ble_dir, p, n);
}
static int ble_box(struct Sess *s, int kind, const uint8_t *data, int n) {   // encrypted: counter, then the sealed kind and data
  uint8_t plain[400], out[440];
  if (s->state != 3 || n > (int)sizeof(plain) - 1) return 0;
  plain[0] = kind; memcpy(plain + 1, data, n);
  uint32_t c = s->sn++;
  out[0] = c >> 24; out[1] = c >> 16; out[2] = c >> 8; out[3] = c;
  int l = nx_crypt(1, s->send, c, NULL, 0, plain, n + 1, out + 4);
  return l > 0 && ble_direct(s->id, 0x11, out, l + 4);
}
static void ble_add(const uint8_t *peer, int mine, const char *who, const uint8_t *text, int n) {
  char from[40];
  snprintf(from, sizeof(from), "%s", who);   // may point into the list that moves now
  who = from;
  memmove(bm, bm + 1, sizeof(bm[0]) * (BLE_M - 1));
  struct timeval tv;
  memset(&bm[BLE_M - 1], 0, sizeof(bm[0]));
  gettimeofday(&tv, NULL);
  bm[BLE_M - 1].ts = (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
  bm[BLE_M - 1].at = tv.tv_sec; bm[BLE_M - 1].mine = mine;
  memcpy(bm[BLE_M - 1].peer, peer, 8);
  bm[BLE_M - 1].fresh = !mine && !ble_is_open(peer);
  { const char *n = ble_who(peer); if (strcmp(n, "someone")) { char c[40]; snprintf(c, sizeof(c), "%s", n); memcpy(bm[BLE_M - 1].name, c, sizeof(c)); } }
  memcpy(bm[BLE_M - 1].id, peer, 8); memcpy(bm[BLE_M - 1].peer, peer, 8);
  snprintf(bm[BLE_M - 1].who, sizeof(bm[0].who), "%s", who);
  ble_text(bm[BLE_M - 1].text, sizeof(bm[0].text), text, n);
  dirty = 1;
}
// ---- pictures: kept as they came; turned into gray dots (bin/imgdither) only when asked for, as another user
#define BLE_PICS 8
static int pic_next;
static void ble_picture(const uint8_t *sender, const uint8_t *peer, const uint8_t *d, int len) {   // a file packet: type, length, value
  const uint8_t *body = NULL;
  int bl = 0, at = 0;
  char p[600], text[24];
  while (at + 3 <= len) {
    int t = d[at], l = d[at + 1] << 8 | d[at + 2];
    at += 3;
    if (t == 4) {   // the content has a length of four bytes
      if (at + 2 > len) return;
      l = l << 16 | d[at] << 8 | d[at + 1]; at += 2;
    }
    if (l < 0 || l > len - at) return;
    if (t == 4) { body = d + at; bl = l; }
    at += l;
  }
  if (!body || bl < 4) return;
  static const uint8_t none[8];
  if (!(body[0] == 0xff && body[1] == 0xd8) && memcmp(body, "\x89PNG", 4)) {
    ble_add(peer ? peer : none, 0, ble_who(sender), (const uint8_t *)"[a file that is not a picture]", 30);
    return;
  }
  uint8_t h[32];
  static uint8_t seen[BLE_PICS][32];
  SHA256(body, bl, h);
  for (int i = 0; i < BLE_PICS; i++) if (!memcmp(seen[i], h, 32)) return;
  pic_next++;
  memcpy(seen[pic_next % BLE_PICS], h, 32);
  snprintf(p, sizeof(p), "%s/pic%d", cache, pic_next % BLE_PICS);
  FILE *f = fopen(p, "w");
  if (!f) return;
  if (fwrite(body, 1, bl, f) != (size_t)bl) {}
  fclose(f);
  snprintf(text, sizeof(text), "[picture %d]", pic_next % BLE_PICS);
  ble_add(peer ? peer : none, 0, ble_who(sender), (const uint8_t *)text, strlen(text));
}
// The Bluetooth messages are kept in the app's folder (inside the encrypted storage), so their chats stay in the list.
static void ble_history(int save) {
  static int loaded;
  static uint8_t last[32];
  char p[400], t[410];
  uint8_t h[32];
  uint32_t head[3] = { 0x62743101, sizeof(bm[0]), (uint32_t)pic_next };
  FILE *f;
  snprintf(p, sizeof(p), "%s/history", dir);
  if (!save) {
    if (loaded) return;
    loaded = 1;
    if ((f = fopen(p, "r"))) {
      uint32_t got[3];
      if (fread(got, sizeof(got), 1, f) == 1 && got[0] == head[0] && got[1] == head[1] && fread(bm, sizeof(bm), 1, f) == 1) pic_next = got[2] % (1u << 30);
      else memset(bm, 0, sizeof(bm));
      fclose(f);
      for (int i = 0; i < BLE_M; i++) { bm[i].who[39] = 0; bm[i].text[239] = 0; bm[i].name[39] = 0; }
    }
    SHA256((const unsigned char *)bm, sizeof(bm), last);
    return;
  }
  SHA256((const unsigned char *)bm, sizeof(bm), h);
  if (!memcmp(h, last, 32)) return;
  snprintf(t, sizeof(t), "%s.new", p);
  if (!(f = fopen(t, "w"))) return;
  chmod(t, 0600);
  int ok = fwrite(head, sizeof(head), 1, f) == 1 && fwrite(bm, sizeof(bm), 1, f) == 1;
  if (!fclose(f) && ok && !rename(t, p)) memcpy(last, h, 32);
}
static void ble_show(int n) {   // picture n to DIR/pic.kim; "pic.kim" without a picture: it could not be read
  char in[600], out[600], work[] = "/tmp/bcpic.XXXXXX", a[64], b[64];
  static uint8_t buf[260000];
  FILE *f;
  size_t len = 0;
  int status = 1;
  const char *tool = getenv("IMGDITHER") ? getenv("IMGDITHER") : "./bin/imgdither";
  snprintf(out, sizeof(out), "%s/pic.kim", dir);
  unlink(out);
  if (n < 0 || n >= BLE_PICS) return;
  snprintf(in, sizeof(in), "%s/pic%d", cache, n);
  if ((f = fopen(in, "r"))) { len = fread(buf, 1, sizeof(buf), f); fclose(f); }
  if (len && mkdtemp(work)) {
    snprintf(a, sizeof(a), "%s/in", work); snprintf(b, sizeof(b), "%s/out", work);
    if ((f = fopen(a, "w"))) { if (fwrite(buf, 1, len, f) != len) {} fclose(f); }
    chmod(a, 0644);
    char own[64];   // a copy of the tool: the other user need not be able to read the drive
    snprintf(own, sizeof(own), "%s/tool", work);
    { FILE *from = fopen(tool, "r"), *to = from ? fopen(own, "w") : NULL; static char c[16384]; size_t k;
      while (to && (k = fread(c, 1, sizeof(c), from)) > 0) if (fwrite(c, 1, k, to) != k) break;
      if (to) fclose(to);
      if (from) fclose(from); }
    chmod(own, 0755);
    if (!getuid()) chmod(work, 0733); // the other user may write its result, not look around
    pid_t pid = fork();
    if (!pid) {   // a stranger's file: no rights, little time and memory
      struct rlimit t = { 20, 20 }, m = { 160 << 20, 160 << 20 }, s = { 1 << 20, 1 << 20 };
      setrlimit(RLIMIT_CPU, &t); setrlimit(RLIMIT_FSIZE, &s);
      if (!getenv("IMGDITHER")) setrlimit(RLIMIT_AS, &m);
      if (!getuid() && (setgroups(0, NULL) || setgid(65534) || setuid(65534))) _exit(9);
      int nul = open("/dev/null", O_WRONLY);
      if (nul >= 0) { dup2(nul, 1); dup2(nul, 2); }
      execl(own, "imgdither", a, b, "304", "330", "4", (char *)NULL);
      _exit(9);
    }
    if (pid > 0) waitpid(pid, &status, 0);
    len = 0;
    int fd = open(b, O_RDONLY | O_NOFOLLOW);
    if (!status && fd >= 0) { ssize_t r = read(fd, buf, sizeof(buf)); if (r > 10 && !memcmp(buf, "KIM1", 4)) len = r; }
    if (fd >= 0) close(fd);
    unlink(a); unlink(b); unlink(own); rmdir(work);
  }
  if ((f = fopen(out, "w"))) { if (len && !status) { if (fwrite(buf, 1, len, f) != len) {} } else fputs("no", f); fclose(f); }
}
static void ble_start(struct Sess *s) {   // message 1 of the exchange
  uint8_t e[32], msg[64];
  if (RAND_bytes(e, 32) != 1 || !ble_keys()) return;
  nx_init(&s->nx, 1, me_.xsk, e, (const uint8_t *)"", 0);
  int n = nx_write(&s->nx, (const uint8_t *)"", 0, msg);
  if (n > 0 && ble_direct(s->id, 0x10, msg, n)) { s->state = 1; s->at = time(NULL); dirty = 1; }
}
static int ble_theirs(const Noise *x, const uint8_t *id) {   // the key shown in the exchange is the one their id comes from
  uint8_t h[32];
  SHA256(x->rs, 32, h);
  return !memcmp(h, id, 8);
}
static void ble_private(const uint8_t *sender, int type, const uint8_t *pay, int len) {
  static uint8_t out[BLE_WHOLE];
  uint8_t msg[128], e[32];
  struct Sess *s;
  int n;
  if (type == 0x10) {
    if (len == 32) {   // they start
      s = sess(sender, 1);
      if (s->state == 1 && memcmp(me_.id, sender, 8) < 0) return;   // both started: ours stands (bitchat's rule)
      if (RAND_bytes(e, 32) != 1) return;
      nx_init(&s->nx, 0, me_.xsk, e, (const uint8_t *)"", 0);
      if (nx_read(&s->nx, pay, len, out) < 0 || (n = nx_write(&s->nx, (const uint8_t *)"", 0, msg)) < 0) return;
      s->state = 2; s->at = time(NULL);
      ble_direct(sender, 0x10, msg, n);
    } else if ((s = sess(sender, 0)) && s->state == 1) {   // their answer to ours
      if (nx_read(&s->nx, pay, len, out) < 0 || !ble_theirs(&s->nx, sender) || (n = nx_write(&s->nx, (const uint8_t *)"", 0, msg)) < 0) { s->state = 0; return; }
      if (!ble_direct(sender, 0x10, msg, n)) return;
      nx_split(&s->nx, s->send, s->recv); s->state = 3; s->sn = s->rn = 0; s->window = 0; dirty = 1;
    } else if (s && s->state == 2) {   // their last word
      if (nx_read(&s->nx, pay, len, out) < 0 || !ble_theirs(&s->nx, sender)) { s->state = 0; return; }
      nx_split(&s->nx, s->send, s->recv); s->state = 3; s->sn = s->rn = 0; s->window = 0; dirty = 1;
    }
    return;
  }
  s = sess(sender, 1);
  if (s->state != 3) { if (time(NULL) - s->at > 10) { s->at = time(NULL); ble_start(s); } return; }   // they have a session, we lost ours
  if (len < 4 + 16 || len > (int)sizeof(out)) return;
  uint32_t c = (uint32_t)pay[0] << 24 | pay[1] << 16 | pay[2] << 8 | pay[3];
  if (s->window && c <= s->rn && (s->rn - c > 63 || s->window >> (s->rn - c) & 1)) return;   // seen before
  if ((n = nx_crypt(0, s->recv, c, NULL, 0, pay + 4, len - 4, out)) < 1) return;
  if (!s->window || c > s->rn) { s->window = s->window && c - s->rn < 64 ? s->window << (c - s->rn) : 0; s->window |= 1; s->rn = c; }
  else s->window |= (uint64_t)1 << (s->rn - c);
  if (out[0] == 0x20) { ble_picture(sender, sender, out + 1, n - 1); return; }
  if (out[0] != 1) return;   // a private message; receipts and the rest are not shown
  const uint8_t *mid = NULL, *text = NULL;
  int ml = 0, tl = 0;
  for (int i = 1; i + 2 <= n && i + 2 + out[i + 1] <= n; i += 2 + out[i + 1]) {
    if (out[i] == 0) { mid = out + i + 2; ml = out[i + 1]; }
    if (out[i] == 1) { text = out + i + 2; tl = out[i + 1]; }
  }
  if (!mid || !text) return;
  ble_add(sender, 0, ble_who(sender), text, tl);
  for (int i = 0; i < 8 && i < ml; i++) bm[BLE_M - 1].mid[i] = tolower(mid[i]);
  { char open[20] = "~"; for (int i = 0; i < 8; i++) sprintf(open + 1 + 2 * i, "%02x", sender[i]); if (strcmp(open, openGh)) s->unread++; }
  ble_box(s, 3, mid, ml);   // "delivered"
}
static int ble_peer_of(const char *g, uint8_t *id) {   // "~0123456789abcdef": one person
  unsigned v;
  if (*g != '~' || strlen(g) != 17) return 0;
  for (int i = 0; i < 8; i++) { if (sscanf(g + 1 + 2 * i, "%2x", &v) != 1) return 0; id[i] = v; }
  return 1;
}
static void ble_tell(const uint8_t *id, const char *text) {   // a private message, sent once the exchange is through
  struct Sess *s;
  if (!ble_keys() || !*text) return;
  s = sess(id, 1);
  snprintf(s->wait, sizeof(s->wait), "%.200s", text);
  s->wait_till = time(NULL) + 90;
  dirty = 1;
}
static void ble_private_tick(time_t now) {
  uint8_t id[8];
  struct Sess *s;
  if (ble_link && ble_announced && ble_peer_of(openGh, id) && (s = sess(id, 1))) {   // their chat is open
    s->unread = 0;
    if ((s->state == 0 || (s->state < 3 && now - s->at > 10)) && now - ble_said >= 2) ble_start(s);
  }
  for (int i = 0; i < BLE_S; i++) {
    s = &ps[i];
    if (!s->at || !s->wait[0]) continue;
    if (now > s->wait_till) { s->wait[0] = 0; snprintf(note, sizeof(note), "Not sent: they did not answer"); dirty = 1; continue; }
    if (s->state != 3 || !ble_link) continue;
    uint8_t tlv[300], r[16];
    int n = 0, l = strlen(s->wait);
    char mid[40];
    if (RAND_bytes(r, 16) != 1) continue;
    snprintf(mid, sizeof(mid), "%02X%02X%02X%02X-%02X%02X-%02X%02X-%02X%02X-%02X%02X%02X%02X%02X%02X", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7], r[8], r[9], r[10], r[11], r[12], r[13], r[14], r[15]);
    tlv[n++] = 0; tlv[n++] = 36; memcpy(tlv + n, mid, 36); n += 36;
    tlv[n++] = 1; tlv[n++] = l; memcpy(tlv + n, s->wait, l); n += l;
    if (!ble_box(s, 1, tlv, n)) continue;
    ble_add(s->id, 1, "You", (const uint8_t *)s->wait, l);
    for (int i = 0; i < 8; i++) bm[BLE_M - 1].mid[i] = tolower((unsigned char)mid[i]);
    s->wait[0] = 0; note[0] = 0;
  }
}
static void ble_say(const char *text) {   // shown at once, sent as soon as a phone is connected
  if (!ble_keys() || !*text) return;
  snprintf(ble_wait, sizeof(ble_wait), "%.200s", text);
  ble_wait_till = time(NULL) + 90;
  dirty = 1;
}
static void ble_send_waiting(const char *k) {
  uint8_t pkt[1024];
  struct timeval tv;
  time_t now = time(NULL);
  int n;
  if (ble_announced && !ble_link) ble_announced = 0;   // a new connection needs a new announcement
  if (ble_announced && now - ble_announced >= 30) ble_announce(k);
  snprintf(ble_dir, sizeof(ble_dir), "%s", k);
  if (ble_link && !ble_announced && openGh[0] == '~') { ble_announce(k); ble_said = now; }
  ble_private_tick(now);
  if (!ble_wait[0]) return;
  if (now > ble_wait_till) { ble_wait[0] = 0; snprintf(note, sizeof(note), "Not sent: nobody in range"); dirty = 1; return; }
  if (!ble_link) return;
  if (!ble_announced) { ble_announce(k); ble_said = now; return; }
  if (now - ble_said < 2) return;   // let the announcement be checked first
  gettimeofday(&tv, NULL);
  uint64_t ts = (uint64_t)tv.tv_sec * 1000 + tv.tv_usec / 1000;
  if (!(n = ble_build(2, ts, (const uint8_t *)ble_wait, strlen(ble_wait), pkt)) || !ble_write(k, pkt, n)) return;
  memmove(bm, bm + 1, sizeof(bm[0]) * (BLE_M - 1));
  memset(&bm[BLE_M - 1], 0, sizeof(bm[0]));
  memcpy(bm[BLE_M - 1].id, me_.id, 8); bm[BLE_M - 1].ts = ts; bm[BLE_M - 1].at = now; bm[BLE_M - 1].mine = 1;
  snprintf(bm[BLE_M - 1].who, sizeof(bm[0].who), "You");
  snprintf(bm[BLE_M - 1].text, sizeof(bm[0].text), "%s", ble_wait);
  ble_mid(bm[BLE_M - 1].mid, me_.id, ts, (const uint8_t *)ble_wait, strlen(ble_wait));
  ble_wait[0] = 0; note[0] = 0; dirty = 1;
}
// Bluetooth (kbt, it only listens): while "Around you" is open, ask for the scan and copy its count to
// DIR/ble. No DIR/ble: this Kindle's Bluetooth is not ours to ask (no kbt, or it is not running).
static void ble_poll(int off) {
  static time_t asked_at;
  const char *k = getenv("KBT_DIR") ? getenv("KBT_DIR") : "/var/local/kbt";
  char path[600], out[600], n[16] = "";
  time_t now = time(NULL);
  int fd;
  FILE *f;
  snprintf(out, sizeof(out), "%s/ble", dir);
  if (off || now - asked_at >= 30) {
    snprintf(path, sizeof(path), "%s/ctl", k);
    if ((fd = open(path, O_WRONLY | O_NONBLOCK)) >= 0) { const char *c = off ? "bc off\n" : "bc on\n"; if (write(fd, c, strlen(c)) < 0) {} close(fd); }
    asked_at = off ? 0 : now;
  }
  snprintf(path, sizeof(path), "%s/bc", k);
  if (!off && (f = fopen(path, "r"))) { if (!fgets(n, sizeof(n), f)) n[0] = 0; fclose(f); }
  if (!n[0]) { unlink(out); return; }
  if (off) return;
  { int count = 0, link = 0; if (sscanf(n, "%d %d", &count, &link) < 1) return; if (link != ble_link) { ble_link = link; dirty = 1; } snprintf(n, sizeof(n), "%d\n", count); }
  snprintf(ble_dir, sizeof(ble_dir), "%s", k);
  ble_take(k);
  ble_send_waiting(k);
  if (ble_new) { ble_new = 0; dirty = 1; }
  if (!(f = fopen(out, "w"))) return;
  fputs(n, f);
  for (int i = 0; i < BLE_P; i++) if (bp[i].at && now - bp[i].at < 300) {
    struct Sess *s = sess(bp[i].id, 0);
    fputs("p|", f); ble_app(bp[i].nick, f); fputc('|', f);
    for (int j = 0; j < 8; j++) fprintf(f, "%02x", bp[i].id[j]);
    fprintf(f, "|%d\n", s ? s->unread : 0);
  }
  for (int i = BLE_M - 4; i < BLE_M; i++) if (bm[i].ts && !memcmp(bm[i].peer, "\0\0\0\0\0\0\0\0", 8) && !react_parse(bm[i].text, NULL, NULL)) {
    fputs("m|", f); ble_app(bm[i].who, f); fputs(": ", f); ble_app(bm[i].text, f); fputc('\n', f);
  }
  fclose(f);
}
static void requests(void) {
  char p[400], r[410], line[TEXTMAX];
  FILE *f;
  ble_history(0);
  snprintf(p, sizeof(p), "%s/request", dir);
  snprintf(r, sizeof(r), "%s.run", p);
  if (rename(p, r)) return;
  if (!(f = fopen(r, "r"))) return;
  while (fgets(line, sizeof(line), f)) {
    char *cmd, *id, *text, *s;
    Chan *c;
    line[strcspn(line, "\n")] = 0;
    cmd = line;
    id = strchr(cmd, ' ');
    if (id) *id++ = 0;
    if (!strcmp(cmd, "close")) { openGh[0] = 0; dirty = 1; continue; }
    if (!id) continue;
    if (!strcmp(cmd, "look")) { viewing = !strcmp(id, "on"); if (viewing) look_start(); else if (!shown()) look_stop(); continue; }
    if (!strcmp(cmd, "pic")) { ble_show(atoi(id)); continue; }
    if (!strcmp(cmd, "react") && id[0] == '~') {   // react <chat> <message> <which of the six>
      static const char *const six[6] = { "\xf0\x9f\x91\x8d", "\xe2\x9d\xa4\xef\xb8\x8f", "\xf0\x9f\x98\x82", "\xf0\x9f\x98\xae", "\xf0\x9f\x98\xa2", "\xf0\x9f\x94\xa5" };
      char *ref = strchr(id, ' '), *which, text[64];
      uint8_t pid[8];
      if (!ref) continue;
      *ref++ = 0;
      if (!(which = strchr(ref, ' '))) continue;
      *which++ = 0;
      if (strlen(ref) != 8 || strspn(ref, "0123456789abcdef-") != 8 || *which < '0' || *which > '5') continue;
      snprintf(text, sizeof(text), "[react:%s:%s]", ref, six[*which - '0']);
      note[0] = 0;
      if (!strcmp(id, "~ble")) ble_say(text); else if (ble_peer_of(id, pid)) ble_tell(pid, text);
      continue;
    }
    if (!strcmp(cmd, "open") && id[0] == '~') {
      uint8_t pid[8];
      struct Sess *x;
      note[0] = 0; snprintf(openGh, sizeof(openGh), "%s", id);
      if (ble_peer_of(id, pid) && (x = sess(pid, 0))) x->unread = 0;
      for (int i = 0; i < BLE_M; i++) if (ble_is_open(bm[i].peer)) bm[i].fresh = 0;
      dirty = 1; continue;
    }
    if (!strcmp(cmd, "send") && id[0] == '~') {
      char utf[TEXTMAX], *t = strchr(id, ' ');
      uint8_t pid[8];
      if (!t) continue;
      *t++ = 0; from_app(t, utf, sizeof(utf)); note[0] = 0;
      if (!strcmp(id, "~ble")) ble_say(utf); else if (ble_peer_of(id, pid)) ble_tell(pid, utf);
      continue;
    }
    if (!strcmp(cmd, "nick")) {
      char pth[400];
      FILE *n;
      from_app(id, nick, sizeof(nick)); clean(nick); nick[24] = 0;
      cpath(pth, sizeof(pth), "nick");
      if ((n = fopen(pth, "w"))) { fprintf(n, "%s\n", nick); fclose(n); }
      continue;
    }
    text = strchr(id, ' ');
    if (text) *text++ = 0;
    if (*id == '#') id++;
    for (s = id; *s; s++) *s = tolower((unsigned char)*s);
    if (!gh_ok(id)) { snprintf(note, sizeof(note), "A place is # and 2 to 8 geohash characters"); dirty = 1; continue; }
    if (!strcmp(cmd, "join") || !strcmp(cmd, "add")) join(id);
    else if (!strcmp(cmd, "leave")) leave(id);
    else if (!strcmp(cmd, "open")) { note[0] = 0; if ((c = join(id))) { snprintf(openGh, sizeof(openGh), "%s", id); c->unread = 0; save_channel(c); dirty = 1; } }
    else if (!strcmp(cmd, "send") && text && *text) {
      char utf[TEXTMAX];
      from_app(text, utf, sizeof(utf));
      if ((c = chan(id))) send_msg(c, utf);
    }
  }
  fclose(f);
  unlink(r);
}

// ------------------------------------------------------------------ the loop
static int wanted(void) {
  char a[400], s[400];
  snprintf(a, sizeof(a), "%s/../active", dir);
  snprintf(s, sizeof(s), "%s/../../asleep", dir);
  if (access(a, F_OK) || !access(s, F_OK)) return 0;
  snprintf(a, sizeof(a), "%s/on", dir);   // switched on in Chat > Services
  return !access(a, F_OK);
}
static void run(void) {
  char p[400], line[80], st[120], last[120] = "";
  FILE *f;
  ctx = SSL_CTX_new(TLS_client_method());
  SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
  if (!SSL_CTX_load_verify_locations(ctx, cafile, NULL)) { status("error: the list of certificates is missing"); sleep(10); return; }
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);
  cpath(p, sizeof(p), "nick");
  if ((f = fopen(p, "r"))) { if (fgets(nick, sizeof(nick), f)) nick[strcspn(nick, "\n")] = 0; fclose(f); }
  cpath(p, sizeof(p), "channels");
  if ((f = fopen(p, "r"))) {
    char g[MAXCH][13];
    int n = 0, i;
    while (n < MAXCH && fgets(line, sizeof(line), f)) { line[strcspn(line, "\n")] = 0; if (gh_ok(line)) snprintf(g[n++], 13, "%.8s", line); }
    fclose(f);
    for (i = 0; i < n; i++) join(g[i]);
  }
  write_roster();
  while (wanted()) {
    struct pollfd pf[MAXR];
    int map[MAXR], np = 0, i, up = 0, need = 0;
    time_t now = time(NULL);
    requests();
    beat(now);
    for (i = 0; i < nrl; i++) {
      Relay *r = &rl[i];
      if (!used(i)) { if (r->fd >= 0) drop(r, now); continue; }
      need++;
      // one new connection a round: connecting blocks, and the app should see what the others bring meanwhile
      if (r->fd < 0 && now >= r->retry) { if (open_relay(r)) subscribe(r, i); else drop(r, now); break; }
    }
    for (i = 0; i < nrl; i++) if (rl[i].up) {
      if (now - rl[i].ping > 30) { rl[i].ping = now; frame(&rl[i], 9, "", 0); }
      flush(&rl[i]);
      if (!rl[i].up) continue;
      up++;
      pf[np].fd = rl[i].fd; pf[np].events = POLLIN | (rl[i].tx.n ? POLLOUT : 0); map[np++] = i;
    }
    { int pending = 0; for (i = 0; i < nrl; i++) if (!rl[i].up && used(i) && now >= rl[i].retry) pending = 1;
      poll(pf, np, pending ? 100 : 1000); }
    for (i = 0; i < np; i++) if (rl[map[i]].up && (pf[i].revents || SSL_pending(rl[map[i]].ssl))) on_read(&rl[map[i]]);
    { char l[400]; int missing = 0;
      cpath(l, sizeof(l), "relays.csv");
      for (i = 0; i < nch; i++) if (!ch[i].nrel) missing = 1;
      if (missing && access(l, R_OK)) { status("busy getting the list of relays"); write_views(); return; } }   // chat.sh fetches it
    ble_poll(0);   // Bluetooth as long as Chat is open and bitchat is on: its messages come into the list
    if (neardirty || (nlook && now % 10 == 0)) { neardirty = 0; write_near(); }
    if (!nch && !nlook) strcpy(st, "setup");
    else if (up) snprintf(st, sizeof(st), "ok %s|o|", nick[0] ? nick : "anon");
    else if (!need) strcpy(st, "error: the list of relays has no usable entry");
    else strcpy(st, "busy connecting");
    if (strcmp(st, last)) { status(st); strcpy(last, st); }
    if (dirty) { dirty = 0; write_views(); }
  }
  ble_poll(1);   // the radio off again
}

static int bip340(const char *csv) {
  FILE *f = fopen(csv, "r");
  char line[1200];
  int bad = 0, n = 0;
  if (!f || !fgets(line, sizeof(line), f)) return 2;
  while (fgets(line, sizeof(line), f)) {
    char *col[8] = { 0 }, *s = line;
    unsigned char sk[32], pk[32], aux[32], msg[32], sig[64], pub[32], out[64];
    int i, want;
    for (i = 0; i < 8 && s; i++) { col[i] = s; if ((s = strchr(s, ','))) *s++ = 0; }
    if (!col[6] || !unhex(col[4], msg, 32) || !unhex(col[2], pk, 32) || !unhex(col[5], sig, 64)) continue;   // other message lengths: not used by Nostr
    want = !strncmp(col[6], "TRUE", 4);
    n++;
    if (verify340(pk, msg, sig) != want) { printf("vector %s: verify is wrong\n", col[0]); bad++; }
    if (*col[1] && unhex(col[1], sk, 32) && unhex(col[3], aux, 32)) {
      if (!sign340(sk, msg, aux, pub, out) || memcmp(pub, pk, 32) || memcmp(out, sig, 64)) { printf("vector %s: signing is wrong\n", col[0]); bad++; }
    }
  }
  fclose(f);
  printf("%d vectors, %d wrong\n", n, bad);
  return bad || !n;
}

int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  curve_init();
  if (argc == 3 && !strcmp(argv[1], "bip340")) return bip340(argv[2]);
  if (argc != 6 || strcmp(argv[1], "run")) { fprintf(stderr, "usage: pumpkin-bitchat run DIR CACHE CAFILE TZMINUTES\n"); return 2; }
  dir = argv[2]; cache = argv[3]; cafile = argv[4]; tzmin = atoi(argv[5]);
  mkdir(cache, 0700);
  run();
  return 0;
}
