// kaivo-dec: opens the records of an encrypted Kaivou sync place (kindle-palmos, read-only phase 1).
//
//   kaivo-dec key SALT ROUNDS KEYFILE [CHECK]   passphrase on stdin (one line, already in Kaivou's spelling: kaivo.lua
//                                                canon). master = PBKDF2-HMAC-SHA256(passphrase, salt, ROUNDS); encKey
//                                                and nameKey by HKDF-SHA256 (empty salt, infos "aish-sync-enc-v1" and
//                                                "aish-sync-name-v1"). With CHECK (meta.json "check", base64) the key
//                                                must open it first: exit 2 = wrong passphrase, and no KEYFILE is written.
//                                                SALT is meta.json's base64, or hex:<hex>.
//   kaivo-dec check KEYFILE CHECK               the gzip inside meta.json's check to stdout (exit 2: the key does not open it)
//   kaivo-dec open KEYFILE FILE                 one record file (FILE or - for stdin) to stdout, still gzipped
//                                                (pipe it through gzip -dc). Exit 2: bad tag (wrong key or damaged file),
//                                                3: not a sync file of version 1. Nothing is written before the tag checked out.
//   kaivo-dec name KEYFILE TYPE:ID ...          the opaque file name of each record (hex of HMAC(nameKey, "type:id"));
//                                                "-" reads one TYPE:ID a line from stdin
//   kaivo-dec selftest                          FIPS-197, GCM, RFC 6070-style PBKDF2, RFC 5869 and the extension's sync-vector.json
//
// A file of the place = version byte 1 | nonce[12] | AES-256-GCM ciphertext | tag[16] (Web Crypto's layout, no AAD).
// KEYFILE (text, mode 600): "kaivo-key 1" / "salt <SALT as given>" / "enc <hex>" / "name <hex>". The passphrase and the
// keys never go to stdout, stderr or a command line; only into KEYFILE.
// SHA-256, HMAC and PBKDF2 come from vault/vault.c (the PBKDF2 inner loop works on whole blocks here, 600,000 rounds).
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

// ------------------------------------------------------------------ SHA-256, HMAC, PBKDF2 (after vault.c)
typedef struct { uint32_t h[8]; uint8_t buf[64]; uint32_t n; uint64_t len; } sha256;
static const uint32_t K[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
  0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
  0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
  0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(uint32_t hs[8], const uint8_t *p) {
  uint32_t w[64], a, b, c, d, e, f, g, h, t1, t2;
  int i;
  for (i = 0; i < 16; i++) w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
  for (i = 16; i < 64; i++) w[i] = w[i-16] + (ROR(w[i-15],7) ^ ROR(w[i-15],18) ^ (w[i-15] >> 3)) + w[i-7] + (ROR(w[i-2],17) ^ ROR(w[i-2],19) ^ (w[i-2] >> 10));
  a = hs[0]; b = hs[1]; c = hs[2]; d = hs[3]; e = hs[4]; f = hs[5]; g = hs[6]; h = hs[7];
  for (i = 0; i < 64; i++) {
    t1 = h + (ROR(e,6) ^ ROR(e,11) ^ ROR(e,25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
    t2 = (ROR(a,2) ^ ROR(a,13) ^ ROR(a,22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  hs[0] += a; hs[1] += b; hs[2] += c; hs[3] += d; hs[4] += e; hs[5] += f; hs[6] += g; hs[7] += h;
}
static void sha_init(sha256 *s) {
  static const uint32_t iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
  memcpy(s->h, iv, sizeof(iv)); s->n = 0; s->len = 0;
}
static void sha_add(sha256 *s, const uint8_t *p, size_t n) {
  while (n--) { s->buf[s->n++] = *p++; s->len++; if (s->n == 64) { sha_block(s->h, s->buf); s->n = 0; } }
}
static void sha_done(sha256 *s, uint8_t out[32]) {
  uint64_t bits = s->len * 8;
  uint8_t pad = 0x80, z = 0, l[8];
  int i;
  sha_add(s, &pad, 1);
  while (s->n != 56) sha_add(s, &z, 1);
  for (i = 0; i < 8; i++) l[i] = (uint8_t)(bits >> (56 - 8 * i));
  sha_add(s, l, 8);
  for (i = 0; i < 32; i++) out[i] = (uint8_t)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}
typedef struct { sha256 in, out; } hmac;
static void hmac_init(hmac *m, const uint8_t *key, size_t klen) {
  uint8_t k[64], ip[64], op[64];
  int i;
  memset(k, 0, 64);
  if (klen > 64) { sha256 t; sha_init(&t); sha_add(&t, key, klen); sha_done(&t, k); } else memcpy(k, key, klen);
  for (i = 0; i < 64; i++) { ip[i] = k[i] ^ 0x36; op[i] = k[i] ^ 0x5c; }
  sha_init(&m->in); sha_add(&m->in, ip, 64);
  sha_init(&m->out); sha_add(&m->out, op, 64);
}
static void hmac_done(hmac *m, uint8_t out[32]) {
  uint8_t t[32];
  sha_done(&m->in, t);
  sha_add(&m->out, t, 32);
  sha_done(&m->out, out);
}
static void hmac_sha256(const uint8_t *key, size_t klen, const uint8_t *msg, size_t mlen, uint8_t out[32]) {
  hmac m;
  hmac_init(&m, key, klen); sha_add(&m.in, msg, mlen); hmac_done(&m, out);
}
// one HMAC of a 32-byte message: the ipad/opad states are ready, so each half is a single compression of a padded block
static void hmac32_fast(const uint32_t istate[8], const uint32_t ostate[8], uint8_t blk[64], uint8_t out[32]) {
  uint32_t h[8];
  int i;
  memcpy(h, istate, 32); sha_block(h, blk);
  for (i = 0; i < 8; i++) { blk[4*i] = h[i] >> 24; blk[4*i+1] = h[i] >> 16; blk[4*i+2] = h[i] >> 8; blk[4*i+3] = h[i]; }
  memcpy(h, ostate, 32); sha_block(h, blk);
  for (i = 0; i < 8; i++) { out[4*i] = h[i] >> 24; out[4*i+1] = h[i] >> 16; out[4*i+2] = h[i] >> 8; out[4*i+3] = h[i]; }
}
static void pbkdf2(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint32_t rounds, uint8_t *out, size_t olen) {
  hmac base, m;
  uint8_t u[32], t[32], be[4], blk[64];
  uint32_t b, r;
  size_t i, n;
  hmac_init(&base, pw, pwlen);
  // padded block of a 32-byte message after the 64-byte key block: 0x80, zeros, length 96 bytes = 768 bits
  memset(blk, 0, 64); blk[32] = 0x80; blk[62] = 0x03; blk[63] = 0x00;
  for (b = 1; olen; b++) {
    be[0] = b >> 24; be[1] = b >> 16; be[2] = b >> 8; be[3] = b;
    m = base; sha_add(&m.in, salt, slen); sha_add(&m.in, be, 4); hmac_done(&m, u);
    memcpy(t, u, 32);
    for (r = 1; r < rounds; r++) {
      memcpy(blk, u, 32);
      hmac32_fast(base.in.h, base.out.h, blk, u);
      for (i = 0; i < 32; i++) t[i] ^= u[i];
    }
    n = olen < 32 ? olen : 32;
    memcpy(out, t, n); out += n; olen -= n;
  }
}
// HKDF-SHA256 (RFC 5869) with an empty salt and one 32-byte block, as Web Crypto's deriveKey does in the extension
static void hkdf32(const uint8_t *ikm, size_t ilen, const char *info, uint8_t out[32]) {
  uint8_t zero[32] = { 0 }, prk[32], msg[128];
  size_t n = strlen(info);
  hmac_sha256(zero, 32, ikm, ilen, prk);
  memcpy(msg, info, n); msg[n] = 1;
  hmac_sha256(prk, 32, msg, n + 1, out);
}

// ------------------------------------------------------------------ AES-256 (encryption direction only: GCM needs no other)
static uint8_t SBOX[256];
static void aes_tables(void) {   // the S-box from GF(2^8) inverses, so no table is typed in by hand
  uint8_t p = 1, q = 1, x;
  if (SBOX[0]) return;
  do {
    p = p ^ (uint8_t)(p << 1) ^ (p & 0x80 ? 0x1b : 0);          // p * 3
    q ^= q << 1; q ^= q << 2; q ^= q << 4; if (q & 0x80) q ^= 0x09;   // q / 3
    x = q ^ (uint8_t)(q << 1 | q >> 7) ^ (uint8_t)(q << 2 | q >> 6) ^ (uint8_t)(q << 3 | q >> 5) ^ (uint8_t)(q << 4 | q >> 4);
    SBOX[p] = x ^ 0x63;
  } while (p != 1);
  SBOX[0] = 0x63;
}
typedef struct { uint8_t rk[240]; } aes256;
static void aes_setkey(aes256 *a, const uint8_t key[32]) {
  uint8_t t[4], rcon = 1, x;
  int i;
  aes_tables();
  memcpy(a->rk, key, 32);
  for (i = 8; i < 60; i++) {
    memcpy(t, a->rk + 4 * (i - 1), 4);
    if (i % 8 == 0) {
      x = t[0]; t[0] = SBOX[t[1]] ^ rcon; t[1] = SBOX[t[2]]; t[2] = SBOX[t[3]]; t[3] = SBOX[x];
      rcon = (uint8_t)(rcon << 1) ^ (rcon & 0x80 ? 0x1b : 0);
    } else if (i % 8 == 4) { t[0] = SBOX[t[0]]; t[1] = SBOX[t[1]]; t[2] = SBOX[t[2]]; t[3] = SBOX[t[3]]; }
    a->rk[4*i] = a->rk[4*(i-8)] ^ t[0]; a->rk[4*i+1] = a->rk[4*(i-8)+1] ^ t[1];
    a->rk[4*i+2] = a->rk[4*(i-8)+2] ^ t[2]; a->rk[4*i+3] = a->rk[4*(i-8)+3] ^ t[3];
  }
}
#define XT(v) ((uint8_t)((v) << 1) ^ ((v) & 0x80 ? 0x1b : 0))
static void aes_encrypt(const aes256 *a, const uint8_t in[16], uint8_t out[16]) {
  uint8_t s[16], u[16];
  int r, i, c;
  for (i = 0; i < 16; i++) s[i] = in[i] ^ a->rk[i];
  for (r = 1; r <= 14; r++) {
    for (i = 0; i < 16; i++) u[i] = SBOX[s[(i + 4 * (i % 4)) % 16]];   // SubBytes and ShiftRows (column-major state)
    if (r < 14) {
      for (c = 0; c < 4; c++) {                                       // MixColumns
        uint8_t *col = u + 4 * c, a0 = col[0], a1 = col[1], a2 = col[2], a3 = col[3], all = a0 ^ a1 ^ a2 ^ a3;
        col[0] ^= all ^ XT(a0 ^ a1); col[1] ^= all ^ XT(a1 ^ a2); col[2] ^= all ^ XT(a2 ^ a3); col[3] ^= all ^ XT(a3 ^ a0);
      }
    }
    for (i = 0; i < 16; i++) s[i] = u[i] ^ a->rk[16 * r + i];
  }
  memcpy(out, s, 16);
}

// ------------------------------------------------------------------ GCM (NIST SP 800-38D), 96-bit nonce, no AAD
typedef struct { uint64_t hi, lo; } u128;
static u128 load128(const uint8_t *p) {
  u128 v = { 0, 0 };
  int i;
  for (i = 0; i < 8; i++) { v.hi = v.hi << 8 | p[i]; v.lo = v.lo << 8 | p[8 + i]; }
  return v;
}
static void store128(uint8_t *p, u128 v) {
  int i;
  for (i = 0; i < 8; i++) { p[7 - i] = (uint8_t)(v.hi >> (8 * i)); p[15 - i] = (uint8_t)(v.lo >> (8 * i)); }
}
// 4-bit tables (Shoup): M[i] = i * H in GCM's reflected bit order
typedef struct { u128 m[16]; } ghash_key;
static const uint64_t R4[16] = {
  0x0000, 0x1c20, 0x3840, 0x2460, 0x7080, 0x6ca0, 0x48c0, 0x54e0, 0xe100, 0xfd20, 0xd940, 0xc560, 0x9180, 0x8da0, 0xa9c0, 0xb5e0 };
static void ghash_init(ghash_key *g, const uint8_t h[16]) {
  u128 v = load128(h);
  int i, j;
  g->m[0].hi = g->m[0].lo = 0;
  g->m[8] = v;
  for (i = 4; i > 0; i >>= 1) {   // m[4] = m[8]*x, m[2] = m[4]*x, m[1] = m[2]*x
    uint64_t carry = v.lo & 1;
    v.lo = (v.lo >> 1) | (v.hi << 63); v.hi = (v.hi >> 1) ^ (carry ? 0xe100000000000000ULL : 0);
    g->m[i] = v;
  }
  for (i = 2; i < 16; i <<= 1)
    for (j = 1; j < i; j++) { g->m[i + j].hi = g->m[i].hi ^ g->m[j].hi; g->m[i + j].lo = g->m[i].lo ^ g->m[j].lo; }
}
static void ghash_mul(const ghash_key *g, uint8_t x[16]) {   // x = x * H
  u128 z;
  int i, first = 1;
  uint8_t nib;
  z.hi = z.lo = 0;
  for (i = 15; i >= 0; i--) {
    int half;
    for (half = 0; half < 2; half++) {
      nib = half ? x[i] >> 4 : x[i] & 0x0f;
      if (!first) {
        uint8_t rem = (uint8_t)(z.lo & 0x0f);
        z.lo = (z.lo >> 4) | (z.hi << 60); z.hi = (z.hi >> 4) ^ (R4[rem] << 48);
      }
      first = 0;
      z.hi ^= g->m[nib].hi; z.lo ^= g->m[nib].lo;
    }
  }
  store128(x, z);
}
static void ghash_blocks(const ghash_key *g, uint8_t y[16], const uint8_t *p, size_t n) {
  size_t i, k;
  for (i = 0; i < n; i += 16) {
    k = n - i < 16 ? n - i : 16;
    while (k--) y[k] ^= p[i + k];
    ghash_mul(g, y);
  }
}
static int ct_equal(const uint8_t *a, const uint8_t *b, size_t n) {
  uint8_t d = 0;
  while (n--) d |= *a++ ^ *b++;
  return d == 0;
}
static void ctr_block(uint8_t ctr[16]) { int i; for (i = 15; i >= 12; i--) if (++ctr[i]) break; }
// ct (n bytes) + tag[16] → plain (n bytes, may be ct itself). 0, or -1 on a bad tag (plain is then all zero).
static int gcm_decrypt(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *ct, size_t n, const uint8_t tag[16], uint8_t *plain) {
  aes256 a;
  ghash_key g;
  uint8_t h[16] = { 0 }, j0[16], ek[16], y[16] = { 0 }, lens[16] = { 0 }, ctr[16];
  uint64_t bits = (uint64_t)n * 8;
  size_t i, k;
  int ok, b;
  aes_setkey(&a, key);
  aes_encrypt(&a, h, h);
  ghash_init(&g, h);
  ghash_blocks(&g, y, ct, n);
  for (b = 0; b < 8; b++) lens[15 - b] = (uint8_t)(bits >> (8 * b));
  ghash_blocks(&g, y, lens, 16);
  memcpy(j0, nonce, 12); j0[12] = j0[13] = j0[14] = 0; j0[15] = 1;
  aes_encrypt(&a, j0, ek);
  for (i = 0; i < 16; i++) y[i] ^= ek[i];
  ok = ct_equal(y, tag, 16);
  if (!ok) { memset(plain, 0, n); memset(&a, 0, sizeof(a)); return -1; }
  memcpy(ctr, j0, 16);
  for (i = 0; i < n; i += 16) {
    ctr_block(ctr);
    aes_encrypt(&a, ctr, ek);
    k = n - i < 16 ? n - i : 16;
    while (k--) plain[i + k] = ct[i + k] ^ ek[k];
  }
  memset(&a, 0, sizeof(a));
  return 0;
}
// for the self-test only
static void gcm_encrypt(const uint8_t key[32], const uint8_t nonce[12], uint8_t *p, size_t n, uint8_t tag[16]) {
  aes256 a;
  ghash_key g;
  uint8_t h[16] = { 0 }, j0[16], ek[16], y[16] = { 0 }, lens[16] = { 0 }, ctr[16];
  uint64_t bits = (uint64_t)n * 8;
  size_t i, k;
  int b;
  aes_setkey(&a, key);
  aes_encrypt(&a, h, h);
  ghash_init(&g, h);
  memcpy(j0, nonce, 12); j0[12] = j0[13] = j0[14] = 0; j0[15] = 1;
  memcpy(ctr, j0, 16);
  for (i = 0; i < n; i += 16) {
    ctr_block(ctr); aes_encrypt(&a, ctr, ek);
    k = n - i < 16 ? n - i : 16;
    while (k--) p[i + k] ^= ek[k];
  }
  ghash_blocks(&g, y, p, n);
  for (b = 0; b < 8; b++) lens[15 - b] = (uint8_t)(bits >> (8 * b));
  ghash_blocks(&g, y, lens, 16);
  aes_encrypt(&a, j0, ek);
  for (i = 0; i < 16; i++) tag[i] = y[i] ^ ek[i];
}

// ------------------------------------------------------------------ encodings, files
static void wipe(void *p, size_t n) { volatile uint8_t *v = p; while (n--) *v++ = 0; }
static int hexval(int c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : c >= 'A' && c <= 'F' ? c - 'A' + 10 : -1; }
static long fromhex(const char *s, uint8_t *out, size_t max) {
  size_t n = 0;
  while (s[0] && s[1]) {
    int a = hexval(s[0]), b = hexval(s[1]);
    if (a < 0 || b < 0 || n >= max) return -1;
    out[n++] = (uint8_t)(a << 4 | b); s += 2;
  }
  return *s ? -1 : (long)n;
}
static void tohex(const uint8_t *p, size_t n, char *out) {
  static const char d[] = "0123456789abcdef";
  size_t i;
  for (i = 0; i < n; i++) { out[2*i] = d[p[i] >> 4]; out[2*i+1] = d[p[i] & 15]; }
  out[2 * n] = 0;
}
// base64 (standard alphabet; anything else, like padding or line breaks, is skipped, as crypto.lua's fromB64 does)
static long fromb64(const char *s, uint8_t *out, size_t max) {
  uint32_t acc = 0;
  int bits = 0;
  size_t n = 0;
  for (; *s; s++) {
    int c = *s, v = c >= 'A' && c <= 'Z' ? c - 'A' : c >= 'a' && c <= 'z' ? c - 'a' + 26 : c >= '0' && c <= '9' ? c - '0' + 52 : c == '+' ? 62 : c == '/' ? 63 : -1;
    if (v < 0) continue;
    acc = acc << 6 | (uint32_t)v; bits += 6;
    if (bits >= 8) { bits -= 8; if (n >= max) return -1; out[n++] = (uint8_t)(acc >> bits); }
  }
  return (long)n;
}
static uint8_t *slurp(FILE *f, size_t *n) {
  size_t cap = 1 << 16, len = 0, r;
  uint8_t *b = malloc(cap);
  while (b && (r = fread(b + len, 1, cap - len, f)) > 0) {
    len += r;
    if (len == cap) { uint8_t *nb = realloc(b, cap *= 2); if (!nb) { free(b); return NULL; } b = nb; }
  }
  *n = len;
  return b;
}
static int readpass(char *pw, size_t max) {
  size_t n;
  if (!fgets(pw, (int)max, stdin)) return -1;
  n = strlen(pw);
  while (n && (pw[n - 1] == '\n' || pw[n - 1] == '\r')) pw[--n] = 0;
  return (int)n;
}

typedef struct { uint8_t enc[32], name[32]; } keys;
static void derive(const char *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint32_t rounds, keys *k) {
  uint8_t master[32];
  pbkdf2((const uint8_t *)pw, pwlen, salt, slen, rounds, master, 32);
  hkdf32(master, 32, "aish-sync-enc-v1", k->enc);
  hkdf32(master, 32, "aish-sync-name-v1", k->name);
  wipe(master, sizeof(master));
}
static int loadkeys(const char *path, keys *k) {
  char line[256], *v;
  int got = 0;
  FILE *f = fopen(path, "r");
  if (!f) { fprintf(stderr, "kaivo-dec: no key file\n"); return -1; }
  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\r\n")] = 0;
    if (!strncmp(line, "enc ", 4)) { v = line + 4; if (fromhex(v, k->enc, 32) == 32) got |= 1; }
    else if (!strncmp(line, "name ", 5)) { v = line + 5; if (fromhex(v, k->name, 32) == 32) got |= 2; }
  }
  wipe(line, sizeof(line));
  fclose(f);
  if (got != 3) { fprintf(stderr, "kaivo-dec: the key file is not readable\n"); wipe(k, sizeof(*k)); return -1; }
  return 0;
}
// bytes of a sync file → gzip bytes in place (*plain points into buf). 0, 2 = bad tag, 3 = not a version 1 file
static int open_bytes(const keys *k, uint8_t *buf, size_t n, uint8_t **plain, size_t *pn) {
  if (n < 1 + 12 + 16 || buf[0] != 1) return 3;
  if (gcm_decrypt(k->enc, buf + 1, buf + 13, n - 29, buf + n - 16, buf + 13)) return 2;
  *plain = buf + 13; *pn = n - 29;
  return 0;
}

// ------------------------------------------------------------------ commands
static int cmd_key(const char *saltarg, const char *rounds_s, const char *keyfile, const char *check) {
  char pw[1024], tmp[1024], hx[65];
  uint8_t salt[256], *cb = NULL, *plain;
  long sl;
  size_t pn;
  int n, rc = 0, fd;
  unsigned long rounds = strtoul(rounds_s, NULL, 10);
  keys k;
  FILE *f;
  sl = !strncmp(saltarg, "hex:", 4) ? fromhex(saltarg + 4, salt, sizeof(salt)) : fromb64(saltarg, salt, sizeof(salt));
  if (sl < 1 || rounds < 1 || rounds > 100000000UL || strchr(saltarg, '\n')) { fprintf(stderr, "kaivo-dec: bad salt or rounds\n"); return 1; }
  n = readpass(pw, sizeof(pw));
  if (n < 1) { fprintf(stderr, "kaivo-dec: no passphrase\n"); return 1; }
  derive(pw, (size_t)n, salt, (size_t)sl, (uint32_t)rounds, &k);
  wipe(pw, sizeof(pw));
  if (check) {
    size_t cl = strlen(check);
    long m;
    cb = malloc(cl + 1);
    if (!cb || (m = fromb64(check, cb, cl)) < 0) { fprintf(stderr, "kaivo-dec: bad check\n"); free(cb); wipe(&k, sizeof(k)); return 1; }
    rc = open_bytes(&k, cb, (size_t)m, &plain, &pn);
    free(cb);
    if (rc) { wipe(&k, sizeof(k)); return rc == 2 ? 2 : 1; }
  }
  snprintf(tmp, sizeof(tmp), "%s.tmp", keyfile);
  unlink(tmp);
  if ((fd = open(tmp, O_WRONLY | O_CREAT | O_EXCL, 0600)) < 0 || (f = fdopen(fd, "w")) == NULL) { fprintf(stderr, "kaivo-dec: cannot write the key file\n"); wipe(&k, sizeof(k)); return 1; }
  fprintf(f, "kaivo-key 1\nsalt %s\n", saltarg);
  tohex(k.enc, 32, hx); fprintf(f, "enc %s\n", hx);
  tohex(k.name, 32, hx); fprintf(f, "name %s\n", hx);
  wipe(hx, sizeof(hx)); wipe(&k, sizeof(k));
  if (fflush(f) || fsync(fileno(f))) { fclose(f); unlink(tmp); return 1; }
  fclose(f);
  if (rename(tmp, keyfile)) { unlink(tmp); return 1; }
  return 0;
}
static int write_all(const uint8_t *p, size_t n) { return fwrite(p, 1, n, stdout) == n && fflush(stdout) == 0 ? 0 : 1; }
static int cmd_open(const char *keyfile, const char *file) {
  keys k;
  FILE *f;
  size_t n, pn;
  uint8_t *buf, *plain;
  int rc;
  if (loadkeys(keyfile, &k)) return 1;
  f = strcmp(file, "-") ? fopen(file, "rb") : stdin;
  if (!f) { fprintf(stderr, "kaivo-dec: cannot read the file\n"); wipe(&k, sizeof(k)); return 1; }
  buf = slurp(f, &n);
  if (f != stdin) fclose(f);
  if (!buf) { wipe(&k, sizeof(k)); return 1; }
  rc = open_bytes(&k, buf, n, &plain, &pn);
  wipe(&k, sizeof(k));
  if (rc == 0) rc = write_all(plain, pn);
  else fprintf(stderr, rc == 2 ? "kaivo-dec: wrong key or damaged file\n" : "kaivo-dec: not a sync file of version 1\n");
  free(buf);
  return rc;
}
static int cmd_check(const char *keyfile, const char *check) {
  keys k;
  size_t cl = strlen(check), pn;
  uint8_t *cb = malloc(cl + 1), *plain;
  long m;
  int rc;
  if (!cb) return 1;
  if (loadkeys(keyfile, &k)) { free(cb); return 1; }
  m = fromb64(check, cb, cl);
  rc = m < 0 ? 3 : open_bytes(&k, cb, (size_t)m, &plain, &pn);
  wipe(&k, sizeof(k));
  if (rc == 0) rc = write_all(plain, pn);
  free(cb);
  return rc;
}
static void name_of(const keys *k, const char *key, char out[65]) {
  uint8_t mac[32];
  hmac_sha256(k->name, 32, (const uint8_t *)key, strlen(key), mac);
  tohex(mac, 32, out);
}
static int cmd_name(const char *keyfile, int argc, char **argv) {
  keys k;
  char hx[65], line[4096];
  int i;
  if (loadkeys(keyfile, &k)) return 1;
  for (i = 0; i < argc; i++) {
    if (strcmp(argv[i], "-")) { name_of(&k, argv[i], hx); printf("%s\n", hx); continue; }
    while (fgets(line, sizeof(line), stdin)) {
      line[strcspn(line, "\r\n")] = 0;
      name_of(&k, line, hx); printf("%s\n", hx);
    }
  }
  wipe(&k, sizeof(k));
  return fflush(stdout) ? 1 : 0;
}

// ------------------------------------------------------------------ self-test
static int hexeq(const uint8_t *p, const char *hex) {
  size_t i;
  for (i = 0; hex[2 * i]; i++) { if (p[i] != (uint8_t)(hexval(hex[2*i]) << 4 | hexval(hex[2*i+1]))) return 0; }
  return 1;
}
static int report(const char *what, int ok) { printf("%s: %s\n", what, ok ? "ok" : "FAIL"); return ok; }
static int cmd_selftest(void) {
  int ok = 1;
  { // FIPS-197 appendix C.3
    aes256 a; uint8_t key[32], in[16], out[16]; int i;
    for (i = 0; i < 32; i++) key[i] = (uint8_t)i;
    for (i = 0; i < 16; i++) in[i] = (uint8_t)(i * 0x11);
    aes_setkey(&a, key); aes_encrypt(&a, in, out);
    ok &= report("aes-256 (FIPS-197 C.3)", hexeq(out, "8ea2b7ca516745bfeafc49904b496089"));
  }
  { // AES-256-GCM, made with Python's cryptography (OpenSSL): 61 bytes (3 blocks and a part), and an empty message
    uint8_t key[32], nonce[12], p[61], tag[16], ct[61 + 16]; int i, a;
    for (i = 0; i < 32; i++) key[i] = (uint8_t)i;
    for (i = 0; i < 12; i++) nonce[i] = (uint8_t)(0xa0 + i);
    for (i = 0; i < 61; i++) p[i] = (uint8_t)(i * 7 + 3);
    gcm_encrypt(key, nonce, p, 61, tag);
    a = hexeq(p, "e5126d355aed2f8b5927ce835024a5b203d6d8981d21dfc837bc9f46b865a0dd319cb60750245e2944be2df83e44c6b5144127200da667facacc92fe03")
      && hexeq(tag, "74b06f7a091f436d17f098016df23333");
    memcpy(ct, p, 61); memcpy(ct + 61, tag, 16);
    a = a && gcm_decrypt(key, nonce, ct, 61, ct + 61, ct) == 0;
    for (i = 0; i < 61; i++) a = a && ct[i] == (uint8_t)(i * 7 + 3);
    memcpy(ct, p, 61); ct[60] ^= 1;
    a = a && gcm_decrypt(key, nonce, ct, 61, tag, ct) == -1;   // one flipped bit: refused
    gcm_encrypt(key, nonce, p, 0, tag);
    a = a && hexeq(tag, "5c699625af4b93a0f8220a2a6119c5d0");
    ok &= report("aes-256-gcm", a);
  }
  { // PBKDF2-HMAC-SHA256, "password"/"salt", 1, 2 and 4096 rounds (RFC 7914 / RFC 6070 style)
    uint8_t out[40]; int a;
    pbkdf2((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 1, out, 32);
    a = hexeq(out, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    pbkdf2((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 2, out, 32);
    a &= hexeq(out, "ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43");
    pbkdf2((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 4096, out, 32);
    a &= hexeq(out, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    pbkdf2((const uint8_t *)"passwordPASSWORDpassword", 24, (const uint8_t *)"saltSALTsaltSALTsaltSALTsaltSALTsalt", 36, 4096, out, 40);
    a &= hexeq(out, "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1c635518c7dac47e9");
    ok &= report("pbkdf2-sha256", a);
  }
  { // RFC 5869 test case 3 (empty salt and info), as test_crypto.lua checks it
    uint8_t ikm[22], out[32]; memset(ikm, 0x0b, 22);
    hkdf32(ikm, 22, "", out);
    ok &= report("hkdf-sha256 (RFC 5869 #3)", hexeq(out, "8da4e775a563c18f715f802a063c5a31b8a11f5c5ee1879ec3454e5f3c738d2d"));
  }
  { // the extension's own vector: plugin/tests/fixtures/sync-vector.json (generated by gen-sync-vector.mjs)
    static const char *names[][2] = {
      { "article:a1", "4590c7cf7f59fc9875f478bec14c7374a62533cd37dad3d9c0e77c157a6ca93e" },
      { "hl:hl_x_1", "df9e0f03a4c8353b91fc26116deb4dac54fe9a0101b6dfad7703de7d4599f0f5" },
      { "note:n_abc", "3a2684449c285ffba2004fbc4371ca037369830c63ecbb926180ba1207bf71b9" },
      { "coll:c-9", "993b93b9d1a19b33656068f94ce602db1eb4901db48bed040644325a3891b9d8" },
      { "article:\xc3\xbcn\xc3\xaf-c\xc3\xb6""d\xc3\xa9", "cc54ba7db1310705a28da46fbfcff79929da70b437e43fe932154d5d6ad32a67" } };
    static const char *record = "AaChoqOkpaanqKmqqxjjNcg9CN9L+w8nM32NBhU4i2kTXISHzaDXuXPaKSkTxOXW1BSPBM/CmFOF7iQv40EV75UrX5Lk+Nr2X4j/"
      "bAJREtA0+pEmn5+WxzNAzL1P1TAEueAOs407WH78l48d3GYLMgQ0gvgq3+8GetN5Tv4J25Umd6aBJX5JICvgrBsH/fZLjYHeI0NvsjhlBx9PY4fltzdqoQ60P/Fa7CrpiTqHJB9prYtfrMkIEHg/4PSjqua6uag=";
    static const char *check = "AaChoqOkpaanqKmqqxjjNcg9CN9L+w/fL/tt5AtFl/dywASerPYF0FQMPCPh1m4PBNAp+0oCoUxy3evNi8Do";
    const char *pw = "correct horse battery staple";
    uint8_t salt[16], master[32], buf[512], *plain, dig[32];
    char hx[65];
    size_t pn, i;
    long n;
    int a, b;
    sha256 s;
    keys k;
    for (i = 0; i < 16; i++) salt[i] = (uint8_t)(i + 1);
    pbkdf2((const uint8_t *)pw, strlen(pw), salt, 16, 1000, master, 32);
    a = hexeq(master, "9b7dc070f266b594f8042939e64c3a54c5a08ae2b13ce73d084156f1c481e60f");
    ok &= report("sync-vector master key", a);
    derive(pw, strlen(pw), salt, 16, 1000, &k);
    for (b = 1, i = 0; i < 5; i++) { name_of(&k, names[i][0], hx); b &= !strcmp(hx, names[i][1]); }
    ok &= report("sync-vector file names", b);
    n = fromb64(check, buf, sizeof(buf));
    b = n > 0 && open_bytes(&k, buf, (size_t)n, &plain, &pn) == 0;
    if (b) { sha_init(&s); sha_add(&s, plain, pn); sha_done(&s, dig); b = hexeq(dig, "37b2808eb742a55dae56d4d8001fdff84c9c74a89f0e24825c72357d709c5bd7"); }
    ok &= report("sync-vector meta check opens", b);
    // the vector's record (article:a1): its gzip, checked by digest (the JSON inside is checked by the tests with gzip -dc)
    n = fromb64(record, buf, sizeof(buf));
    b = n > 0 && open_bytes(&k, buf, (size_t)n, &plain, &pn) == 0;
    if (b) { sha_init(&s); sha_add(&s, plain, pn); sha_done(&s, dig); b = hexeq(dig, "9873acd267a64dced7ef919a576418ce07917d889b2f4010206c702952253c04"); }
    ok &= report("sync-vector record opens", b);
    n = fromb64(check, buf, sizeof(buf)); buf[40] ^= 1;
    ok &= report("damaged file refused", open_bytes(&k, buf, (size_t)n, &plain, &pn) == 2);
    buf[0] = 2;
    ok &= report("unknown version refused", open_bytes(&k, buf, (size_t)n, &plain, &pn) == 3);
    wipe(&k, sizeof(k));
  }
  return ok ? 0 : 1;
}

int main(int argc, char **argv) {
  if ((argc == 5 || argc == 6) && !strcmp(argv[1], "key")) return cmd_key(argv[2], argv[3], argv[4], argc == 6 ? argv[5] : NULL);
  if (argc == 4 && !strcmp(argv[1], "check")) return cmd_check(argv[2], argv[3]);
  if (argc == 4 && !strcmp(argv[1], "open")) return cmd_open(argv[2], argv[3]);
  if (argc >= 4 && !strcmp(argv[1], "name")) return cmd_name(argv[2], argc - 3, argv + 3);
  if (argc == 2 && !strcmp(argv[1], "selftest")) return cmd_selftest();
  fprintf(stderr, "usage: kaivo-dec key SALT ROUNDS KEYFILE [CHECK] | check KEYFILE CHECK | open KEYFILE FILE | name KEYFILE TYPE:ID|- ... | selftest\n");
  return 1;
}
