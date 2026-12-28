// Find My: this Kindle tells passing Apple devices that it is here, so its owner can find it. Off unless switched on.
// Works with the "custom key" files of findmykindle (https://github.com/DroidThug/findmykindle, MIT), whose key
// scheme and advertisement this follows; the code here is our own.
//   DIR/findmy.seed   "paired_at master_key skn" (seconds; 56 and 64 hex digits). Secret: who has it can follow the Kindle.
//   DIR/findmy.on     exists while switched on
// Every 15 minutes since paired_at: skn = KDF(skn, "update"); (u, v) = KDF(skn, "diversify"); d = u * master + v;
// the key is the x of d * G on P-224. It is sent as a non-connectable advertisement under an address made of it.

// ------------------------------------------------------------------ SHA-256 and the X9.63 KDF
static uint32_t fm_ror(uint32_t x, int n) { return (x >> n) | (x << (32 - n)); }
static void fm_sha256(const uint8_t *d, int n, uint8_t out[32]) {   // n below 120
  static const uint32_t k[64] = {
    0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,
    0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,
    0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
    0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
  uint32_t h[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
  uint8_t m[192] = { 0 };
  int blocks = (n + 72) / 64;
  memcpy(m, d, n);
  m[n] = 0x80;
  m[blocks * 64 - 2] = (n * 8) >> 8; m[blocks * 64 - 1] = (uint8_t)(n * 8);
  for (int b = 0; b < blocks; b++) {
    uint32_t w[64], s[8];
    for (int i = 0; i < 16; i++) w[i] = (uint32_t)m[b*64+4*i] << 24 | m[b*64+4*i+1] << 16 | m[b*64+4*i+2] << 8 | m[b*64+4*i+3];
    for (int i = 16; i < 64; i++) w[i] = w[i-16] + (fm_ror(w[i-15],7) ^ fm_ror(w[i-15],18) ^ (w[i-15]>>3)) + w[i-7] + (fm_ror(w[i-2],17) ^ fm_ror(w[i-2],19) ^ (w[i-2]>>10));
    memcpy(s, h, sizeof s);
    for (int i = 0; i < 64; i++) {
      uint32_t a = s[0], e = s[4];
      uint32_t t1 = s[7] + (fm_ror(e,6) ^ fm_ror(e,11) ^ fm_ror(e,25)) + ((e & s[5]) ^ (~e & s[6])) + k[i] + w[i];
      uint32_t t2 = (fm_ror(a,2) ^ fm_ror(a,13) ^ fm_ror(a,22)) + ((a & s[1]) ^ (a & s[2]) ^ (s[1] & s[2]));
      for (int j = 7; j > 0; j--) s[j] = s[j-1];
      s[4] += t1; s[0] = t1 + t2;
    }
    for (int i = 0; i < 8; i++) h[i] += s[i];
  }
  for (int i = 0; i < 32; i++) out[i] = h[i / 4] >> (24 - 8 * (i % 4));
}
static void fm_kdf(const uint8_t key[32], const char *label, uint8_t *out, int n) {   // SHA256(key | counter | label) ...
  uint8_t in[64], h[32];
  int ln = (int)strlen(label);
  for (uint32_t c = 1; n > 0; c++, out += 32, n -= 32) {
    memcpy(in, key, 32);
    in[32] = c >> 24; in[33] = c >> 16; in[34] = c >> 8; in[35] = c;
    memcpy(in + 36, label, ln);
    fm_sha256(in, 36 + ln, h);
    memcpy(out, h, n < 32 ? n : 32);
  }
}

// ------------------------------------------------------------------ P-224: numbers of seven 32-bit words, lowest first
typedef struct { uint32_t w[7]; } fm_n;
static const fm_n FM_P = {{ 1, 0, 0, 0xffffffff, 0xffffffff, 0xffffffff, 0xffffffff }};
static const fm_n FM_ORDER = {{ 0x5c5c2a3d, 0x13dd2945, 0xe0b8f03e, 0xffff16a2, 0xffffffff, 0xffffffff, 0xffffffff }};
static const fm_n FM_GX = {{ 0x115c1d21, 0x343280d6, 0x56c21122, 0x4a03c1d3, 0x321390b9, 0x6bb4bf7f, 0xb70e0cbd }};
static const fm_n FM_GY = {{ 0x85007e34, 0x44d58199, 0x5a074764, 0xcd4375a0, 0x4c22dfe6, 0xb5f723fb, 0xbd376388 }};
static uint32_t fm_addc(fm_n *r, const fm_n *a, const fm_n *b) {
  uint64_t c = 0;
  for (int i = 0; i < 7; i++) { c += (uint64_t)a->w[i] + b->w[i]; r->w[i] = (uint32_t)c; c >>= 32; }
  return (uint32_t)c;
}
static uint32_t fm_subb(fm_n *r, const fm_n *a, const fm_n *b) {   // the borrow
  int64_t c = 0;
  for (int i = 0; i < 7; i++) { c += (int64_t)a->w[i] - b->w[i]; r->w[i] = (uint32_t)c; c >>= 32; }
  return c != 0;
}
static int fm_geq(const fm_n *a, const fm_n *b) { fm_n t; return !fm_subb(&t, a, b); }
static int fm_zero(const fm_n *a) { uint32_t x = 0; for (int i = 0; i < 7; i++) x |= a->w[i]; return !x; }
static void fm_add(fm_n *r, const fm_n *a, const fm_n *b, const fm_n *m) {   // a, b below m
  uint32_t c = fm_addc(r, a, b);
  if (c || fm_geq(r, m)) fm_subb(r, r, m);
}
static void fm_sub(fm_n *r, const fm_n *a, const fm_n *b, const fm_n *m) { if (fm_subb(r, a, b)) fm_addc(r, r, m); }
static void fm_mul(fm_n *r, const fm_n *a, const fm_n *b) {   // mod p, by the shape of the prime (FIPS 186, D.2.2)
  uint32_t c[14] = { 0 };
  for (int i = 0; i < 7; i++) {
    uint64_t t = 0;
    for (int j = 0; j < 7; j++) { t += (uint64_t)a->w[i] * b->w[j] + c[i+j]; c[i+j] = (uint32_t)t; t >>= 32; }
    c[i+7] = (uint32_t)t;
  }
  fm_n s1 = {{ c[0],c[1],c[2],c[3],c[4],c[5],c[6] }}, s2 = {{ 0,0,0,c[7],c[8],c[9],c[10] }}, s3 = {{ 0,0,0,c[11],c[12],c[13],0 }};
  fm_n d1 = {{ c[7],c[8],c[9],c[10],c[11],c[12],c[13] }}, d2 = {{ c[11],c[12],c[13],0,0,0,0 }};
  fm_n *all[5] = { &s1, &s2, &s3, &d1, &d2 };
  for (int i = 0; i < 5; i++) if (fm_geq(all[i], &FM_P)) fm_subb(all[i], all[i], &FM_P);
  fm_add(r, &s1, &s2, &FM_P); fm_add(r, r, &s3, &FM_P); fm_sub(r, r, &d1, &FM_P); fm_sub(r, r, &d2, &FM_P);
}
// a big-endian number of n bytes mod m, a bit at a time
static void fm_reduce(fm_n *r, const uint8_t *d, int n, const fm_n *m) {
  static const fm_n one = {{ 1 }};
  memset(r, 0, sizeof *r);
  for (int i = 0; i < n * 8; i++) {
    fm_add(r, r, r, m);
    if (d[i / 8] >> (7 - i % 8) & 1) fm_add(r, r, &one, m);
  }
}
typedef struct { fm_n x, y, z; } fm_pt;   // Jacobian; z = 0: the point at infinity
static void fm_double(fm_pt *p) {
  if (fm_zero(&p->z)) return;
  fm_n delta, gamma, beta, alpha, t, u;
  fm_mul(&delta, &p->z, &p->z); fm_mul(&gamma, &p->y, &p->y); fm_mul(&beta, &p->x, &gamma);
  fm_sub(&t, &p->x, &delta, &FM_P); fm_add(&u, &p->x, &delta, &FM_P); fm_mul(&alpha, &t, &u);
  fm_add(&t, &alpha, &alpha, &FM_P); fm_add(&alpha, &t, &alpha, &FM_P);
  fm_add(&t, &p->y, &p->z, &FM_P); fm_mul(&u, &t, &t); fm_sub(&u, &u, &gamma, &FM_P); fm_sub(&p->z, &u, &delta, &FM_P);
  fm_add(&beta, &beta, &beta, &FM_P); fm_add(&beta, &beta, &beta, &FM_P);   // 4 beta
  fm_mul(&t, &alpha, &alpha); fm_sub(&t, &t, &beta, &FM_P); fm_sub(&p->x, &t, &beta, &FM_P);
  fm_sub(&t, &beta, &p->x, &FM_P); fm_mul(&u, &alpha, &t);
  fm_mul(&gamma, &gamma, &gamma); fm_add(&gamma, &gamma, &gamma, &FM_P); fm_add(&gamma, &gamma, &gamma, &FM_P); fm_add(&gamma, &gamma, &gamma, &FM_P);
  fm_sub(&p->y, &u, &gamma, &FM_P);
}
static void fm_addg(fm_pt *p) {   // p += G
  static const fm_n one = {{ 1 }};
  if (fm_zero(&p->z)) { p->x = FM_GX; p->y = FM_GY; p->z = one; return; }
  fm_n zz, u2, s2, h, r, hh, hhh, v, t;
  fm_mul(&zz, &p->z, &p->z); fm_mul(&u2, &FM_GX, &zz); fm_mul(&t, &p->z, &zz); fm_mul(&s2, &FM_GY, &t);
  fm_sub(&h, &u2, &p->x, &FM_P); fm_sub(&r, &s2, &p->y, &FM_P);
  if (fm_zero(&h)) { if (fm_zero(&r)) fm_double(p); else memset(&p->z, 0, sizeof p->z); return; }
  fm_mul(&hh, &h, &h); fm_mul(&hhh, &h, &hh); fm_mul(&v, &p->x, &hh);
  fm_mul(&t, &r, &r); fm_sub(&t, &t, &hhh, &FM_P); fm_sub(&t, &t, &v, &FM_P); fm_sub(&p->x, &t, &v, &FM_P);
  fm_sub(&t, &v, &p->x, &FM_P); fm_mul(&t, &r, &t); fm_mul(&hhh, &p->y, &hhh); fm_sub(&p->y, &t, &hhh, &FM_P);
  fm_mul(&p->z, &p->z, &h);
}
// the 28 bytes that are advertised for this master key and this step of the ratchet
static void fm_key(const uint8_t master[28], const uint8_t sk[32], uint8_t out[28]) {
  static const fm_n one = {{ 1 }};
  uint8_t at[72];
  fm_n n1, u, v, m, d = {{ 0 }}, inv, e;
  fm_subb(&n1, &FM_ORDER, &one);
  fm_kdf(sk, "diversify", at, 72);
  fm_reduce(&u, at, 36, &n1); fm_addc(&u, &u, &one);
  fm_reduce(&v, at + 36, 36, &n1); fm_addc(&v, &v, &one);
  fm_reduce(&m, master, 28, &FM_ORDER);
  for (int i = 223; i >= 0; i--) {   // d = u * m mod order
    fm_add(&d, &d, &d, &FM_ORDER);
    if (u.w[i / 32] >> (i % 32) & 1) fm_add(&d, &d, &m, &FM_ORDER);
  }
  fm_add(&d, &d, &v, &FM_ORDER);
  fm_pt p;
  memset(&p, 0, sizeof p);
  for (int i = 223; i >= 0; i--) { fm_double(&p); if (d.w[i / 32] >> (i % 32) & 1) fm_addg(&p); }
  // x = X / Z^2, the inverse by Fermat: Z^(p - 2)
  fm_subb(&e, &FM_P, &one); fm_subb(&e, &e, &one);
  inv = one;
  for (int i = 223; i >= 0; i--) { fm_mul(&inv, &inv, &inv); if (e.w[i / 32] >> (i % 32) & 1) fm_mul(&inv, &inv, &p.z); }
  fm_mul(&inv, &inv, &inv);
  fm_mul(&v, &p.x, &inv);
  for (int i = 0; i < 28; i++) out[i] = v.w[6 - i / 4] >> (24 - 8 * (i % 4));
}
