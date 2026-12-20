// vault: encrypted storage of the Palm OS data on the Kindle (kindle-palmos).
//
//   vault new  KEYFILE          passphrase on stdin: new random salt, derive the key, write KEYFILE
//   vault open VAULT KEYFILE    passphrase on stdin: derive the key from VAULT's salt, decrypt VAULT to stdout
//                               (only after the tag checked out), then write KEYFILE. Exit 2: wrong passphrase
//   vault seal KEYFILE VAULT    data on stdin: encrypt with a fresh nonce into VAULT.tmp, then rename to VAULT
//   vault test                  self-test against RFC 8439 and RFC 6070-style vectors
//
// VAULT (KPV2, what seal writes) = "KPV2" | salt[16] | rounds (u32 LE) | nonce[12] | chunk | chunk ...
// A chunk is up to 1 MiB of ciphertext and its tag[16]. The last chunk is the first one shorter than 1 MiB + 16 bytes
// (empty, just a tag, when the data is a whole number of MiB). Chunk i has the nonce of the header with i xored into its
// last four bytes; its associated data is the 36 header bytes and one byte, 1 for the last chunk. So chunks cannot be
// reordered, dropped or cut off without a tag failing. Nothing but one chunk is ever in memory: sealing and opening take
// the same few MB however big the data is. open checks every tag before it writes the first byte.
// KPV1 (the first format: one ciphertext and one tag over everything) is still read by open, but needs the whole file in memory.
// VAULT (KPV1) = "KPV1" | salt[16] | rounds (u32 LE) | nonce[12] | ciphertext | tag[16]; the first 36 bytes are the
// associated data. Key = PBKDF2-HMAC-SHA256(passphrase, salt, rounds, 32). Cipher = ChaCha20-Poly1305 (RFC 8439).
// KEYFILE = salt[16] | rounds (u32 LE) | key[32], kept in RAM (/tmp) while Palm OS runs, so saving needs no
// passphrase. The passphrase is read from stdin and never written anywhere.
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <unistd.h>
#include <fcntl.h>
#include <sys/stat.h>

#define ROUNDS 120000   // a few seconds on the Kindle's Cortex-A7

// ------------------------------------------------------------------ SHA-256, HMAC, PBKDF2
typedef struct { uint32_t h[8]; uint8_t buf[64]; uint32_t n; uint64_t len; } sha256;
static const uint32_t K[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
  0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
  0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
  0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void sha_block(sha256 *s, const uint8_t *p) {
  uint32_t w[64], a, b, c, d, e, f, g, h, t1, t2;
  int i;
  for (i = 0; i < 16; i++) w[i] = (uint32_t)p[4*i] << 24 | (uint32_t)p[4*i+1] << 16 | (uint32_t)p[4*i+2] << 8 | p[4*i+3];
  for (i = 16; i < 64; i++) w[i] = w[i-16] + (ROR(w[i-15],7) ^ ROR(w[i-15],18) ^ (w[i-15] >> 3)) + w[i-7] + (ROR(w[i-2],17) ^ ROR(w[i-2],19) ^ (w[i-2] >> 10));
  a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
  for (i = 0; i < 64; i++) {
    t1 = h + (ROR(e,6) ^ ROR(e,11) ^ ROR(e,25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
    t2 = (ROR(a,2) ^ ROR(a,13) ^ ROR(a,22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void sha_init(sha256 *s) {
  static const uint32_t iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
  memcpy(s->h, iv, sizeof(iv)); s->n = 0; s->len = 0;
}
static void sha_add(sha256 *s, const uint8_t *p, size_t n) {
  while (n--) { s->buf[s->n++] = *p++; s->len++; if (s->n == 64) { sha_block(s, s->buf); s->n = 0; } }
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
static void pbkdf2(const uint8_t *pw, size_t pwlen, const uint8_t *salt, size_t slen, uint32_t rounds, uint8_t *out, size_t olen) {
  hmac base, m;
  uint8_t u[32], t[32], be[4];
  uint32_t blk, r;
  size_t i, n;
  hmac_init(&base, pw, pwlen);
  for (blk = 1; olen; blk++) {
    be[0] = blk >> 24; be[1] = blk >> 16; be[2] = blk >> 8; be[3] = blk;
    m = base; sha_add(&m.in, salt, slen); sha_add(&m.in, be, 4); hmac_done(&m, u);
    memcpy(t, u, 32);
    for (r = 1; r < rounds; r++) { m = base; sha_add(&m.in, u, 32); hmac_done(&m, u); for (i = 0; i < 32; i++) t[i] ^= u[i]; }
    n = olen < 32 ? olen : 32;
    memcpy(out, t, n); out += n; olen -= n;
  }
}

// ------------------------------------------------------------------ ChaCha20-Poly1305 (RFC 8439)
#define ROTL(v, n) (((v) << (n)) | ((v) >> (32 - (n))))
#define QR(a, b, c, d) a += b; d ^= a; d = ROTL(d, 16); c += d; b ^= c; b = ROTL(b, 12); a += b; d ^= a; d = ROTL(d, 8); c += d; b ^= c; b = ROTL(b, 7);
static uint32_t le32(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static void put32(uint8_t *p, uint32_t v) { p[0] = v; p[1] = v >> 8; p[2] = v >> 16; p[3] = v >> 24; }
static void chacha_block(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t out[64]) {
  uint32_t s[16], x[16];
  int i;
  s[0] = 0x61707865; s[1] = 0x3320646e; s[2] = 0x79622d32; s[3] = 0x6b206574;
  for (i = 0; i < 8; i++) s[4 + i] = le32(key + 4 * i);
  s[12] = counter; s[13] = le32(nonce); s[14] = le32(nonce + 4); s[15] = le32(nonce + 8);
  memcpy(x, s, sizeof(s));
  for (i = 0; i < 10; i++) {
    QR(x[0], x[4], x[8], x[12]) QR(x[1], x[5], x[9], x[13]) QR(x[2], x[6], x[10], x[14]) QR(x[3], x[7], x[11], x[15])
    QR(x[0], x[5], x[10], x[15]) QR(x[1], x[6], x[11], x[12]) QR(x[2], x[7], x[8], x[13]) QR(x[3], x[4], x[9], x[14])
  }
  for (i = 0; i < 16; i++) put32(out + 4 * i, x[i] + s[i]);
}
static void chacha_xor(const uint8_t key[32], uint32_t counter, const uint8_t nonce[12], uint8_t *p, size_t n) {
  uint8_t ks[64];
  size_t i;
  for (; n; counter++) {
    size_t m = n < 64 ? n : 64;
    chacha_block(key, counter, nonce, ks);
    for (i = 0; i < m; i++) p[i] ^= ks[i];
    p += m; n -= m;
  }
}
// Poly1305 with 26-bit limbs (after poly1305-donna)
typedef struct { uint32_t r[5], h[5], pad[4]; } poly;
static void poly_init(poly *st, const uint8_t key[32]) {
  st->r[0] = (le32(key)) & 0x3ffffff; st->r[1] = (le32(key + 3) >> 2) & 0x3ffff03; st->r[2] = (le32(key + 6) >> 4) & 0x3ffc0ff;
  st->r[3] = (le32(key + 9) >> 6) & 0x3f03fff; st->r[4] = (le32(key + 12) >> 8) & 0x00fffff;
  memset(st->h, 0, sizeof(st->h));
  st->pad[0] = le32(key + 16); st->pad[1] = le32(key + 20); st->pad[2] = le32(key + 24); st->pad[3] = le32(key + 28);
}
static void poly_blocks(poly *st, const uint8_t *m, size_t n, uint32_t hibit) {   // n multiple of 16
  uint32_t r0 = st->r[0], r1 = st->r[1], r2 = st->r[2], r3 = st->r[3], r4 = st->r[4];
  uint32_t s1 = r1 * 5, s2 = r2 * 5, s3 = r3 * 5, s4 = r4 * 5;
  uint32_t h0 = st->h[0], h1 = st->h[1], h2 = st->h[2], h3 = st->h[3], h4 = st->h[4];
  while (n >= 16) {
    uint64_t d0, d1, d2, d3, d4;
    uint32_t c;
    h0 += le32(m) & 0x3ffffff; h1 += (le32(m + 3) >> 2) & 0x3ffffff; h2 += (le32(m + 6) >> 4) & 0x3ffffff;
    h3 += (le32(m + 9) >> 6) & 0x3ffffff; h4 += (le32(m + 12) >> 8) | hibit;
    d0 = (uint64_t)h0*r0 + (uint64_t)h1*s4 + (uint64_t)h2*s3 + (uint64_t)h3*s2 + (uint64_t)h4*s1;
    d1 = (uint64_t)h0*r1 + (uint64_t)h1*r0 + (uint64_t)h2*s4 + (uint64_t)h3*s3 + (uint64_t)h4*s2;
    d2 = (uint64_t)h0*r2 + (uint64_t)h1*r1 + (uint64_t)h2*r0 + (uint64_t)h3*s4 + (uint64_t)h4*s3;
    d3 = (uint64_t)h0*r3 + (uint64_t)h1*r2 + (uint64_t)h2*r1 + (uint64_t)h3*r0 + (uint64_t)h4*s4;
    d4 = (uint64_t)h0*r4 + (uint64_t)h1*r3 + (uint64_t)h2*r2 + (uint64_t)h3*r1 + (uint64_t)h4*r0;
    c = (uint32_t)(d0 >> 26); h0 = (uint32_t)d0 & 0x3ffffff; d1 += c;
    c = (uint32_t)(d1 >> 26); h1 = (uint32_t)d1 & 0x3ffffff; d2 += c;
    c = (uint32_t)(d2 >> 26); h2 = (uint32_t)d2 & 0x3ffffff; d3 += c;
    c = (uint32_t)(d3 >> 26); h3 = (uint32_t)d3 & 0x3ffffff; d4 += c;
    c = (uint32_t)(d4 >> 26); h4 = (uint32_t)d4 & 0x3ffffff; h0 += c * 5;
    c = h0 >> 26; h0 &= 0x3ffffff; h1 += c;
    m += 16; n -= 16;
  }
  st->h[0] = h0; st->h[1] = h1; st->h[2] = h2; st->h[3] = h3; st->h[4] = h4;
}
static void poly_update(poly *st, const uint8_t *m, size_t n) {   // whole 16-byte blocks, last one zero-padded
  uint8_t b[16];
  size_t whole = n & ~(size_t)15;
  if (whole) poly_blocks(st, m, whole, 1 << 24);
  if (n - whole) { memset(b, 0, 16); memcpy(b, m + whole, n - whole); poly_blocks(st, b, 16, 1 << 24); }
}
static void poly_finish(poly *st, uint8_t mac[16]) {
  uint32_t h0 = st->h[0], h1 = st->h[1], h2 = st->h[2], h3 = st->h[3], h4 = st->h[4], c, g0, g1, g2, g3, g4, mask;
  uint64_t f;
  c = h1 >> 26; h1 &= 0x3ffffff; h2 += c; c = h2 >> 26; h2 &= 0x3ffffff; h3 += c;
  c = h3 >> 26; h3 &= 0x3ffffff; h4 += c; c = h4 >> 26; h4 &= 0x3ffffff; h0 += c * 5;
  c = h0 >> 26; h0 &= 0x3ffffff; h1 += c;
  g0 = h0 + 5; c = g0 >> 26; g0 &= 0x3ffffff; g1 = h1 + c; c = g1 >> 26; g1 &= 0x3ffffff;
  g2 = h2 + c; c = g2 >> 26; g2 &= 0x3ffffff; g3 = h3 + c; c = g3 >> 26; g3 &= 0x3ffffff; g4 = h4 + c - (1 << 26);
  mask = (g4 >> 31) - 1;
  g0 &= mask; g1 &= mask; g2 &= mask; g3 &= mask; g4 &= mask; mask = ~mask;
  h0 = (h0 & mask) | g0; h1 = (h1 & mask) | g1; h2 = (h2 & mask) | g2; h3 = (h3 & mask) | g3; h4 = (h4 & mask) | g4;
  h0 = (h0 | (h1 << 26)); h1 = ((h1 >> 6) | (h2 << 20)); h2 = ((h2 >> 12) | (h3 << 14)); h3 = ((h3 >> 18) | (h4 << 8));
  f = (uint64_t)h0 + st->pad[0]; h0 = (uint32_t)f;
  f = (uint64_t)h1 + st->pad[1] + (f >> 32); h1 = (uint32_t)f;
  f = (uint64_t)h2 + st->pad[2] + (f >> 32); h2 = (uint32_t)f;
  f = (uint64_t)h3 + st->pad[3] + (f >> 32); h3 = (uint32_t)f;
  put32(mac, h0); put32(mac + 4, h1); put32(mac + 8, h2); put32(mac + 12, h3);
}
static void aead_tag(const uint8_t key[32], const uint8_t nonce[12], const uint8_t *aad, size_t alen, const uint8_t *ct, size_t clen, uint8_t tag[16]) {
  uint8_t otk[64], lens[16];
  poly st;
  chacha_block(key, 0, nonce, otk);
  poly_init(&st, otk);
  poly_update(&st, aad, alen);
  poly_update(&st, ct, clen);
  memset(lens, 0, 16);
  put32(lens, (uint32_t)alen); put32(lens + 8, (uint32_t)clen);
  poly_blocks(&st, lens, 16, 1 << 24);
  poly_finish(&st, tag);
}

// ------------------------------------------------------------------ files
static uint8_t *slurp(FILE *f, size_t *n) {
  size_t cap = 1 << 20, len = 0, r;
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
static int randbytes(uint8_t *p, size_t n) {
  int fd = open("/dev/urandom", O_RDONLY);
  ssize_t r = fd >= 0 ? read(fd, p, n) : -1;
  if (fd >= 0) close(fd);
  return r == (ssize_t)n ? 0 : -1;
}
static int writefile(const char *path, const uint8_t *a, size_t an, const uint8_t *b, size_t bn, const uint8_t *c, size_t cn, int mode) {
  char tmp[1024];
  FILE *f;
  int fd;
  snprintf(tmp, sizeof(tmp), "%s.tmp", path);
  if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, mode)) < 0 || (f = fdopen(fd, "wb")) == NULL) return -1;
  if (fwrite(a, 1, an, f) != an || (bn && fwrite(b, 1, bn, f) != bn) || (cn && fwrite(c, 1, cn, f) != cn)) { fclose(f); unlink(tmp); return -1; }
  fflush(f); fsync(fileno(f)); fclose(f);
  return rename(tmp, path);
}
static void wipe(void *p, size_t n) { volatile uint8_t *v = p; while (n--) *v++ = 0; }

static int cmd_new(const char *keyfile) {
  char pw[512];
  uint8_t kf[52];
  int n = readpass(pw, sizeof(pw));
  if (n < 1) { fprintf(stderr, "vault: no passphrase\n"); return 1; }
  if (randbytes(kf, 16)) { fprintf(stderr, "vault: no random numbers\n"); return 1; }
  put32(kf + 16, ROUNDS);
  pbkdf2((uint8_t *)pw, n, kf, 16, ROUNDS, kf + 20, 32);
  wipe(pw, sizeof(pw));
  n = writefile(keyfile, kf, 52, NULL, 0, NULL, 0, 0600);
  wipe(kf, sizeof(kf));
  return n ? 1 : 0;
}

#define CHUNK (1 << 20)
static void chunk_nonce(const uint8_t base[12], uint32_t idx, uint8_t out[12]) {
  memcpy(out, base, 12);
  out[8] ^= (uint8_t)idx; out[9] ^= (uint8_t)(idx >> 8); out[10] ^= (uint8_t)(idx >> 16); out[11] ^= (uint8_t)(idx >> 24);
}
// the chunks of f (after the 36 header bytes): check each tag; with out, write what it decrypts to.
// 0 ok, 2 the first tag fails (wrong passphrase, or not this vault), 3 a later one fails or the file is cut off
static int walk_chunks(FILE *f, const uint8_t key[32], const uint8_t hdr[36], FILE *out, uint8_t *buf) {
  uint8_t nonce[12], aad[37], tag[16];
  uint32_t idx = 0;
  size_t r, n;
  int diff, i, last;
  if (fseek(f, 36, SEEK_SET)) return 3;
  memcpy(aad, hdr, 36);
  for (;;) {
    r = fread(buf, 1, CHUNK + 16, f);
    if (r < 16) return idx ? 3 : 2;   // no chunk where there must be one: cut off
    n = r - 16;
    last = r < CHUNK + 16;
    aad[36] = (uint8_t)last;
    chunk_nonce(hdr + 24, idx, nonce);
    aead_tag(key, nonce, aad, 37, buf, n, tag);
    for (diff = 0, i = 0; i < 16; i++) diff |= tag[i] ^ buf[n + i];
    if (diff) return idx ? 3 : 2;
    if (out) {
      chacha_xor(key, 1, nonce, buf, n);
      if (n && fwrite(buf, 1, n, out) != n) return 4;
    }
    idx++;
    if (last) return 0;
  }
}
static int open_v2(FILE *f, const uint8_t hdr[36], const char *keyfile) {
  char pw[512];
  uint8_t key[32], kf[52], *buf;
  uint32_t rounds = le32(hdr + 20);
  int pn, r, i;
  if (rounds < 1000 || rounds > 10000000) { fprintf(stderr, "vault: bad header\n"); return 1; }
  if ((pn = readpass(pw, sizeof(pw))) < 1) { fprintf(stderr, "vault: no passphrase\n"); return 1; }
  pbkdf2((uint8_t *)pw, pn, hdr + 4, 16, rounds, key, 32);
  wipe(pw, sizeof(pw));
  if (!(buf = malloc(CHUNK + 16))) { fprintf(stderr, "vault: out of memory\n"); return 1; }
  r = walk_chunks(f, key, hdr, NULL, buf);   // first all the tags, then the data
  if (r == 0) r = walk_chunks(f, key, hdr, stdout, buf);
  if (r == 0 && fflush(stdout)) r = 4;
  free(buf);
  if (r == 2) { wipe(key, 32); fprintf(stderr, "vault: wrong passphrase or damaged vault\n"); return 2; }
  if (r == 3) { wipe(key, 32); fprintf(stderr, "vault: damaged or cut-off vault\n"); return 3; }
  if (r) { wipe(key, 32); fprintf(stderr, "vault: write failed\n"); return 1; }
  memcpy(kf, hdr + 4, 16); put32(kf + 16, rounds); memcpy(kf + 20, key, 32);
  wipe(key, 32);
  i = writefile(keyfile, kf, 52, NULL, 0, NULL, 0, 0600);
  wipe(kf, sizeof(kf));
  return i ? 1 : 0;
}

static int cmd_open(const char *vault, const char *keyfile) {
  char pw[512];
  uint8_t key[32], tag[16], kf[52], *v, hd[36];
  size_t n, clen;
  uint32_t rounds;
  FILE *f = fopen(vault, "rb");
  int pn, diff = 0, i;
  if (!f) { fprintf(stderr, "vault: cannot read %s\n", vault); return 1; }
  if (fread(hd, 1, 36, f) == 36 && !memcmp(hd, "KPV2", 4)) { i = open_v2(f, hd, keyfile); fclose(f); return i; }
  rewind(f);
  v = slurp(f, &n);   // KPV1: all of it in memory
  fclose(f);
  if (!v || n < 52 || memcmp(v, "KPV1", 4)) { fprintf(stderr, "vault: not a vault\n"); return 1; }
  rounds = le32(v + 20);
  if (rounds < 1000 || rounds > 10000000) { fprintf(stderr, "vault: bad header\n"); return 1; }
  if ((pn = readpass(pw, sizeof(pw))) < 1) { fprintf(stderr, "vault: no passphrase\n"); return 1; }
  pbkdf2((uint8_t *)pw, pn, v + 4, 16, rounds, key, 32);
  wipe(pw, sizeof(pw));
  clen = n - 36 - 16;
  aead_tag(key, v + 24, v, 36, v + 36, clen, tag);
  for (i = 0; i < 16; i++) diff |= tag[i] ^ v[n - 16 + i];
  if (diff) { wipe(key, 32); fprintf(stderr, "vault: wrong passphrase or damaged vault\n"); return 2; }
  chacha_xor(key, 1, v + 24, v + 36, clen);
  if (fwrite(v + 36, 1, clen, stdout) != clen || fflush(stdout)) { fprintf(stderr, "vault: write failed\n"); return 1; }
  memcpy(kf, v + 4, 16); put32(kf + 16, rounds); memcpy(kf + 20, key, 32);
  wipe(key, 32);
  wipe(v, n); free(v);
  i = writefile(keyfile, kf, 52, NULL, 0, NULL, 0, 0600);
  wipe(kf, sizeof(kf));
  return i ? 1 : 0;
}

static int cmd_seal(const char *keyfile, const char *vault) {
  uint8_t kf[52], hdr[36], nonce[12], aad[37], *buf;
  char tmp[1024];
  uint32_t idx = 0;
  size_t n;
  FILE *f = fopen(keyfile, "rb"), *o;
  int fd, last, bad = 0;
  if (!f || fread(kf, 1, 52, f) != 52) { fprintf(stderr, "vault: no key\n"); if (f) fclose(f); return 1; }
  fclose(f);
  memcpy(hdr, "KPV2", 4); memcpy(hdr + 4, kf, 16); memcpy(hdr + 20, kf + 16, 4);
  if (randbytes(hdr + 24, 12)) { fprintf(stderr, "vault: no random numbers\n"); wipe(kf, sizeof(kf)); return 1; }
  if (!(buf = malloc(CHUNK + 16))) { fprintf(stderr, "vault: out of memory\n"); wipe(kf, sizeof(kf)); return 1; }
  snprintf(tmp, sizeof(tmp), "%s.tmp", vault);
  if ((fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600)) < 0 || (o = fdopen(fd, "wb")) == NULL) {
    fprintf(stderr, "vault: could not write %s\n", tmp); wipe(kf, sizeof(kf)); free(buf); return 1;
  }
  bad = fwrite(hdr, 1, 36, o) != 36;
  memcpy(aad, hdr, 36);
  while (!bad) {   // chunk by chunk, so the memory stays the same whatever the size
    n = fread(buf, 1, CHUNK, stdin);
    if (ferror(stdin)) { bad = 1; break; }
    last = n < CHUNK;
    aad[36] = (uint8_t)last;
    chunk_nonce(hdr + 24, idx, nonce);
    chacha_xor(kf + 20, 1, nonce, buf, n);
    aead_tag(kf + 20, nonce, aad, 37, buf, n, buf + n);
    if (fwrite(buf, 1, n + 16, o) != n + 16) bad = 1;
    idx++;
    if (last) break;
  }
  wipe(kf, sizeof(kf)); wipe(buf, CHUNK + 16); free(buf);
  if (!bad) { fflush(o); bad = fsync(fileno(o)) != 0; }
  if (fclose(o)) bad = 1;
  if (bad || rename(tmp, vault)) { unlink(tmp); fprintf(stderr, "vault: could not write %s\n", vault); return 1; }
  return 0;
}

// one file sealed with a key that is kept (the private books): decrypt it with that key, no passphrase.
// All tags are checked before the first byte goes out.
static int cmd_dec(const char *keyfile, const char *file) {
  uint8_t kf[52], hdr[36], *buf;
  FILE *k = fopen(keyfile, "rb"), *f;
  int r;
  if (!k || fread(kf, 1, 52, k) != 52) { fprintf(stderr, "vault: no key\n"); if (k) fclose(k); return 1; }
  fclose(k);
  if (!(f = fopen(file, "rb")) || fread(hdr, 1, 36, f) != 36 || memcmp(hdr, "KPV2", 4)) { fprintf(stderr, "vault: cannot read %s\n", file); if (f) fclose(f); wipe(kf, sizeof(kf)); return 1; }
  if (!(buf = malloc(CHUNK + 16))) { fprintf(stderr, "vault: out of memory\n"); fclose(f); wipe(kf, sizeof(kf)); return 1; }
  r = walk_chunks(f, kf + 20, hdr, NULL, buf);
  if (r == 0) r = walk_chunks(f, kf + 20, hdr, stdout, buf);
  if (r == 0 && fflush(stdout)) r = 4;
  wipe(kf, sizeof(kf)); wipe(buf, CHUNK + 16); free(buf); fclose(f);
  if (r) fprintf(stderr, "vault: could not decrypt %s\n", file);
  return r;
}

// ------------------------------------------------------------------ self-test
static int hexeq(const uint8_t *p, const char *hex) {
  size_t i;
  for (i = 0; hex[2 * i]; i++) { unsigned v; sscanf(hex + 2 * i, "%2x", &v); if (p[i] != v) return 0; }
  return 1;
}
static int cmd_test(void) {
  int ok = 1;
  { // RFC 8439 2.8.2
    uint8_t key[32], nonce[12] = { 7,0,0,0,0x40,0x41,0x42,0x43,0x44,0x45,0x46,0x47 }, aad[12] = { 0x50,0x51,0x52,0x53,0xc0,0xc1,0xc2,0xc3,0xc4,0xc5,0xc6,0xc7 }, tag[16];
    char pt[] = "Ladies and Gentlemen of the class of '99: If I could offer you only one tip for the future, sunscreen would be it.";
    size_t n = strlen(pt), i;
    for (i = 0; i < 32; i++) key[i] = 0x80 + i;
    chacha_xor(key, 1, nonce, (uint8_t *)pt, n);
    aead_tag(key, nonce, aad, 12, (uint8_t *)pt, n, tag);
    ok &= hexeq((uint8_t *)pt, "d31a8d34648e60db7b86afbc53ef7ec2a4aded51296e08fea9e2b5a736ee62d63dbea45e8ca9671282fafb69da92728b1a71de0a9e060b2905d6a5b67ecd3b3692ddbd7f2d778b8c9803aee328091b58fab324e4fad675945585808b4831d7bc3ff4def08e4b7a9de576d26586cec64b6116");
    ok &= hexeq(tag, "1ae10b594f09e26a7e902ecbd0600691");
    printf("chacha20-poly1305: %s\n", ok ? "ok" : "FAIL");
  }
  { // PBKDF2-HMAC-SHA256, "password"/"salt", 1 and 4096 rounds
    uint8_t out[32];
    int a;
    pbkdf2((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 1, out, 32);
    a = hexeq(out, "120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b");
    pbkdf2((const uint8_t *)"password", 8, (const uint8_t *)"salt", 4, 4096, out, 32);
    a &= hexeq(out, "c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a");
    printf("pbkdf2-sha256: %s\n", a ? "ok" : "FAIL");
    ok &= a;
  }
  return ok ? 0 : 1;
}

int main(int argc, char **argv) {
  if (argc == 3 && !strcmp(argv[1], "new")) return cmd_new(argv[2]);
  if (argc == 4 && !strcmp(argv[1], "open")) return cmd_open(argv[2], argv[3]);
  if (argc == 4 && !strcmp(argv[1], "seal")) return cmd_seal(argv[2], argv[3]);
  if (argc == 4 && !strcmp(argv[1], "dec")) return cmd_dec(argv[2], argv[3]);
  if (argc == 2 && !strcmp(argv[1], "test")) return cmd_test();
  fprintf(stderr, "usage: vault new KEYFILE | open VAULT KEYFILE | seal KEYFILE VAULT | dec KEYFILE FILE | test\n");
  return 1;
}
