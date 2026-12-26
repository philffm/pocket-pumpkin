// noise.h: Noise_XX_25519_ChaChaPoly_SHA256, the key exchange of bitchat's private messages, on OpenSSL.
//   -> e          <- e, ee, s, es          -> s, se        then each side has a key to send and one to receive
#include <openssl/hmac.h>
typedef struct {
  uint8_t h[32], ck[32], k[32], s[32], spub[32], e[32], epub[32], re[32], rs[32];
  uint64_t n;
  int has, initiator, step;
} Noise;
static int nx_pub(const uint8_t *sk, uint8_t *pub) {
  EVP_PKEY *p = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, sk, 32);
  size_t n = 32;
  int ok = p && EVP_PKEY_get_raw_public_key(p, pub, &n) == 1;
  EVP_PKEY_free(p);
  return ok;
}
static int nx_dh(const uint8_t *sk, const uint8_t *pk, uint8_t *out) {
  EVP_PKEY *a = EVP_PKEY_new_raw_private_key(EVP_PKEY_X25519, NULL, sk, 32), *b = EVP_PKEY_new_raw_public_key(EVP_PKEY_X25519, NULL, pk, 32);
  EVP_PKEY_CTX *c = a ? EVP_PKEY_CTX_new(a, NULL) : NULL;
  size_t n = 32;
  int ok = c && b && EVP_PKEY_derive_init(c) == 1 && EVP_PKEY_derive_set_peer(c, b) == 1 && EVP_PKEY_derive(c, out, &n) == 1;
  EVP_PKEY_CTX_free(c); EVP_PKEY_free(a); EVP_PKEY_free(b);
  return ok;
}
// ChaCha20-Poly1305 with Noise's nonce (4 zero bytes, the counter little endian). seal: out gets len + 16 bytes;
// open: len counts the 16 byte tag too; returns the length of the plain text, -1: not genuine
static int nx_crypt(int seal, const uint8_t *key, uint64_t counter, const uint8_t *ad, int adn, const uint8_t *in, int len, uint8_t *out) {
  uint8_t nonce[12] = { 0 };
  EVP_CIPHER_CTX *c = EVP_CIPHER_CTX_new();
  int n = seal ? len : len - 16, l = 0, f = 0, ok;
  for (int i = 0; i < 8; i++) nonce[4 + i] = counter >> (8 * i);
  ok = c && n >= 0 && EVP_CipherInit_ex(c, EVP_chacha20_poly1305(), NULL, key, nonce, seal) == 1;
  if (ok && adn) ok = EVP_CipherUpdate(c, NULL, &l, ad, adn) == 1;
  l = 0;
  if (ok && n) ok = EVP_CipherUpdate(c, out, &l, in, n) == 1;
  if (ok && !seal) ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_SET_TAG, 16, (void *)(in + n)) == 1;
  if (ok) ok = EVP_CipherFinal_ex(c, out + l, &f) == 1;
  if (ok && seal) ok = EVP_CIPHER_CTX_ctrl(c, EVP_CTRL_AEAD_GET_TAG, 16, out + n) == 1;
  EVP_CIPHER_CTX_free(c);
  return ok ? seal ? n + 16 : n : -1;
}
static void nx_mix_hash(Noise *x, const uint8_t *d, int n) {
  SHA256_CTX c;
  SHA256_Init(&c); SHA256_Update(&c, x->h, 32); SHA256_Update(&c, d, n); SHA256_Final(x->h, &c);
}
static void nx_hkdf2(const uint8_t *ck, const uint8_t *ikm, int n, uint8_t *o1, uint8_t *o2) {
  uint8_t t[32], b[33], one = 1;
  unsigned l = 32;
  HMAC(EVP_sha256(), ck, 32, ikm, n, t, &l);
  HMAC(EVP_sha256(), t, 32, &one, 1, b, &l);
  memcpy(o1, b, 32); b[32] = 2;
  HMAC(EVP_sha256(), t, 32, b, 33, o2, &l);
}
static int nx_mix_dh(Noise *x, const uint8_t *sk, const uint8_t *pk) {
  uint8_t d[32], ck[32];
  if (!nx_dh(sk, pk, d)) return 0;
  nx_hkdf2(x->ck, d, 32, ck, x->k); memcpy(x->ck, ck, 32);
  x->has = 1; x->n = 0;
  return 1;
}
static int nx_enc(Noise *x, const uint8_t *in, int n, uint8_t *out) {   // encryptAndHash
  int o = n;
  if (x->has) o = nx_crypt(1, x->k, x->n++, x->h, 32, in, n, out);
  else memcpy(out, in, n);
  if (o >= 0) nx_mix_hash(x, out, o);
  return o;
}
static int nx_dec(Noise *x, const uint8_t *in, int n, uint8_t *out) {
  int o = n;
  if (x->has) { if ((o = nx_crypt(0, x->k, x->n++, x->h, 32, in, n, out)) < 0) return -1; }
  else memcpy(out, in, n);
  nx_mix_hash(x, in, n);
  return o;
}
// e: our key for this one exchange (random but in the test)
static void nx_init(Noise *x, int initiator, const uint8_t *s, const uint8_t *e, const uint8_t *prologue, int pn) {
  memset(x, 0, sizeof(*x));
  memcpy(x->h, "Noise_XX_25519_ChaChaPoly_SHA256", 32); memcpy(x->ck, x->h, 32);
  x->initiator = initiator;
  memcpy(x->s, s, 32); nx_pub(s, x->spub); memcpy(x->e, e, 32); nx_pub(e, x->epub);
  nx_mix_hash(x, prologue, pn);
}
static int nx_write(Noise *x, const uint8_t *pay, int n, uint8_t *out) {   // the next handshake message; its length, -1
  int at = 0, r;
  if (x->step == 0 && x->initiator) { memcpy(out, x->epub, 32); at = 32; nx_mix_hash(x, x->epub, 32); }
  else if (x->step == 1 && !x->initiator) {
    memcpy(out, x->epub, 32); at = 32; nx_mix_hash(x, x->epub, 32);
    if (!nx_mix_dh(x, x->e, x->re)) return -1;                       // ee
    if ((r = nx_enc(x, x->spub, 32, out + at)) < 0) return -1; at += r;
    if (!nx_mix_dh(x, x->s, x->re)) return -1;                       // es
  } else if (x->step == 2 && x->initiator) {
    if ((r = nx_enc(x, x->spub, 32, out)) < 0) return -1; at = r;
    if (!nx_mix_dh(x, x->s, x->re)) return -1;                       // se
  } else return -1;
  if ((r = nx_enc(x, pay, n, out + at)) < 0) return -1;
  x->step++;
  return at + r;
}
static int nx_read(Noise *x, const uint8_t *m, int n, uint8_t *pay) {   // the other side's message; its payload's length, -1
  int at = 0, r;
  if (x->step == 0 && !x->initiator) {
    if (n < 32) return -1;
    memcpy(x->re, m, 32); at = 32; nx_mix_hash(x, x->re, 32);
  } else if (x->step == 1 && x->initiator) {
    if (n < 96) return -1;
    memcpy(x->re, m, 32); at = 32; nx_mix_hash(x, x->re, 32);
    if (!nx_mix_dh(x, x->e, x->re)) return -1;                       // ee
    if (nx_dec(x, m + at, 48, x->rs) != 32) return -1; at += 48;
    if (!nx_mix_dh(x, x->e, x->rs)) return -1;                       // es
  } else if (x->step == 2 && !x->initiator) {
    if (n < 64 || nx_dec(x, m, 48, x->rs) != 32) return -1; at = 48;
    if (!nx_mix_dh(x, x->e, x->rs)) return -1;                       // se
  } else return -1;
  if ((r = nx_dec(x, m + at, n - at, pay)) < 0) return -1;
  x->step++;
  return r;
}
static void nx_split(const Noise *x, uint8_t *send, uint8_t *recv) {
  uint8_t a[32], b[32];
  nx_hkdf2(x->ck, (const uint8_t *)"", 0, a, b);
  memcpy(send, x->initiator ? a : b, 32); memcpy(recv, x->initiator ? b : a, 32);
}
