// PIN lock for PumpkinOS on Kindle, shared by Home (set, change, turn off) and Lock (enter to unlock).
// The PIN itself is never stored: /PALM/Security/pin holds a random salt and SHA-256 iterated PIN_ROUNDS times
// over salt and PIN, as hex. This keeps the PIN out of plain sight; it doesn't make a 4-digit PIN strong
// against someone who copies the file (10,000 tries), which is why the data encryption uses a passphrase.
#ifndef PIN_H
#define PIN_H
#include <PalmOS.h>
#include <VFSMgr.h>

#define PIN_FILE   "/PALM/Security/pin"
#define PIN_ROUNDS 20000
#define PIN_MAX    8

// ------------------------------------------------------------------ SHA-256
typedef struct { UInt32 h[8], n; UInt8 buf[64]; UInt32 len; } Sha;
static const UInt32 shaK[64] = {
  0x428a2f98,0x71374491,0xb5c0fbcf,0xe9b5dba5,0x3956c25b,0x59f111f1,0x923f82a4,0xab1c5ed5,0xd807aa98,0x12835b01,0x243185be,0x550c7dc3,
  0x72be5d74,0x80deb1fe,0x9bdc06a7,0xc19bf174,0xe49b69c1,0xefbe4786,0x0fc19dc6,0x240ca1cc,0x2de92c6f,0x4a7484aa,0x5cb0a9dc,0x76f988da,
  0x983e5152,0xa831c66d,0xb00327c8,0xbf597fc7,0xc6e00bf3,0xd5a79147,0x06ca6351,0x14292967,0x27b70a85,0x2e1b2138,0x4d2c6dfc,0x53380d13,
  0x650a7354,0x766a0abb,0x81c2c92e,0x92722c85,0xa2bfe8a1,0xa81a664b,0xc24b8b70,0xc76c51a3,0xd192e819,0xd6990624,0xf40e3585,0x106aa070,
  0x19a4c116,0x1e376c08,0x2748774c,0x34b0bcb5,0x391c0cb3,0x4ed8aa4a,0x5b9cca4f,0x682e6ff3,0x748f82ee,0x78a5636f,0x84c87814,0x8cc70208,
  0x90befffa,0xa4506ceb,0xbef9a3f7,0xc67178f2 };
#define ROR(x, n) (((x) >> (n)) | ((x) << (32 - (n))))
static void shaBlock(Sha *s, const UInt8 *p) {
  UInt32 w[64], a, b, c, d, e, f, g, h, t1, t2;
  UInt16 i;
  for (i = 0; i < 16; i++) w[i] = ((UInt32)p[i * 4] << 24) | ((UInt32)p[i * 4 + 1] << 16) | ((UInt32)p[i * 4 + 2] << 8) | p[i * 4 + 3];
  for (i = 16; i < 64; i++) {
    UInt32 s0 = ROR(w[i - 15], 7) ^ ROR(w[i - 15], 18) ^ (w[i - 15] >> 3), s1 = ROR(w[i - 2], 17) ^ ROR(w[i - 2], 19) ^ (w[i - 2] >> 10);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  a = s->h[0]; b = s->h[1]; c = s->h[2]; d = s->h[3]; e = s->h[4]; f = s->h[5]; g = s->h[6]; h = s->h[7];
  for (i = 0; i < 64; i++) {
    t1 = h + (ROR(e, 6) ^ ROR(e, 11) ^ ROR(e, 25)) + ((e & f) ^ (~e & g)) + shaK[i] + w[i];
    t2 = (ROR(a, 2) ^ ROR(a, 13) ^ ROR(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = b; b = a; a = t1 + t2;
  }
  s->h[0] += a; s->h[1] += b; s->h[2] += c; s->h[3] += d; s->h[4] += e; s->h[5] += f; s->h[6] += g; s->h[7] += h;
}
static void shaInit(Sha *s) {
  static const UInt32 iv[8] = { 0x6a09e667,0xbb67ae85,0x3c6ef372,0xa54ff53a,0x510e527f,0x9b05688c,0x1f83d9ab,0x5be0cd19 };
  MemMove(s->h, iv, sizeof(iv)); s->n = 0; s->len = 0;
}
static void shaAdd(Sha *s, const UInt8 *p, UInt32 n) {
  while (n--) { s->buf[s->n++] = *p++; s->len++; if (s->n == 64) { shaBlock(s, s->buf); s->n = 0; } }
}
static void shaDone(Sha *s, UInt8 *out) {
  UInt32 bits = s->len * 8;
  UInt8 one = 0x80, zero = 0, lenb[8];
  UInt16 i;
  shaAdd(s, &one, 1);
  while (s->n != 56) shaAdd(s, &zero, 1);
  for (i = 0; i < 8; i++) lenb[i] = i < 4 ? 0 : (UInt8)(bits >> (8 * (7 - i)));
  shaAdd(s, lenb, 8);
  for (i = 0; i < 32; i++) out[i] = (UInt8)(s->h[i / 4] >> (24 - 8 * (i % 4)));
}

// ------------------------------------------------------------------ PIN file
static UInt16 pinVol(void) {
  UInt16 v = 0xffff;
  UInt32 it = vfsIteratorStart;
  VFSVolumeEnumerate(&v, &it);
  return v;
}

static void pinHash(const char *pin, const UInt8 *salt, UInt8 *out) {
  Sha s;
  UInt16 i;
  shaInit(&s); shaAdd(&s, salt, 16); shaAdd(&s, (const UInt8 *)pin, StrLen(pin)); shaDone(&s, out);
  for (i = 1; i < PIN_ROUNDS; i++) { shaInit(&s); shaAdd(&s, out, 32); shaAdd(&s, salt, 16); shaDone(&s, out); }
}

static void toHex(const UInt8 *p, UInt16 n, char *out) {
  static const char hx[] = "0123456789abcdef";
  UInt16 i;
  for (i = 0; i < n; i++) { out[i * 2] = hx[p[i] >> 4]; out[i * 2 + 1] = hx[p[i] & 15]; }
  out[n * 2] = 0;
}

static Boolean fromHex(const char *s, UInt8 *p, UInt16 n) {
  UInt16 i;
  for (i = 0; i < n * 2; i++) {
    char c = s[i];
    UInt8 v = c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : 255;
    if (v == 255) return false;
    if (i & 1) p[i / 2] |= v; else p[i / 2] = (UInt8)(v << 4);
  }
  return true;
}

static Boolean pinLoad(UInt8 *salt, UInt8 *hash) {
  UInt16 vol = pinVol();
  FileRef f;
  UInt32 got = 0;
  char buf[140];
  if (vol == 0xffff || VFSFileOpen(vol, PIN_FILE, vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got >= 97 && fromHex(buf, salt, 16) && buf[32] == '\n' && fromHex(buf + 33, hash, 32);
}

static Boolean pinIsSet(void) { UInt8 s[16], h[32]; return pinLoad(s, h); }

static Boolean pinCheck(const char *pin) {
  UInt8 salt[16], hash[32], test[32];
  if (!pinLoad(salt, hash)) return true;   // no PIN: always open
  pinHash(pin, salt, test);
  return MemCmp(hash, test, 32) == 0;
}

static Boolean pinSave(const char *pin) {
  UInt16 vol = pinVol(), i;
  UInt8 salt[16], hash[32];
  char buf[140];
  FileRef f;
  UInt32 put, seed = TimGetTicks() ^ (TimGetSeconds() << 7);
  if (vol == 0xffff) return false;
  for (i = 0; i < 16; i++) { seed = seed * 1103515245UL + 12345 + (UInt32)SysRandom(0); salt[i] = (UInt8)(seed >> 16); }
  pinHash(pin, salt, hash);
  toHex(salt, 16, buf);
  buf[32] = '\n';
  toHex(hash, 32, buf + 33);
  StrCat(buf, "\n");
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Security");
  VFSFileDelete(vol, PIN_FILE);
  if (VFSFileCreate(vol, PIN_FILE) != errNone || VFSFileOpen(vol, PIN_FILE, vfsModeWrite, &f) != errNone) return false;
  VFSFileWrite(f, StrLen(buf), buf, &put);
  VFSFileClose(f);
  return put == StrLen(buf);
}

static void pinRemove(void) { UInt16 vol = pinVol(); if (vol != 0xffff) VFSFileDelete(vol, PIN_FILE); }

// ------------------------------------------------------------------ keypad (standard coordinates)
// 3 x 4 keys: 1 2 3 / 4 5 6 / 7 8 9 / Del 0 OK, below a title and a row of dots for the digits entered.
#define PAD_KW 44
#define PAD_KH 20
#define PAD_GAP 4

typedef struct { Coord x, y; char entered[PIN_MAX + 1]; } Pad;

static const char *padLabel(UInt16 k) {
  static const char *l[12] = { "1", "2", "3", "4", "5", "6", "7", "8", "9", "Del", "0", "OK" };
  return l[k];
}

static void padKeyRect(Pad *p, UInt16 k, RectangleType *r) {
  RctSetRectangle(r, p->x + (k % 3) * (PAD_KW + PAD_GAP), p->y + 26 + (k / 3) * (PAD_KH + PAD_GAP), PAD_KW, PAD_KH);
}

static void padDraw(Pad *p, const char *title, const char *msg) {
  RectangleType r;
  UInt16 k, n = StrLen(p->entered);
  Coord w = 3 * PAD_KW + 2 * PAD_GAP, cx = p->x + w / 2;
  FontID old = FntSetFont(boldFont);
  RctSetRectangle(&r, p->x - 4, p->y, w + 8, 26 + 4 * (PAD_KH + PAD_GAP));
  WinEraseRectangle(&r, 0);
  if (msg && msg[0]) title = msg;   // "Wrong PIN" and the like take the title's place
  WinDrawChars(title, StrLen(title), cx - FntCharsWidth(title, StrLen(title)) / 2, p->y);
  { UInt16 shown = n < 4 ? 4 : (n < PIN_MAX ? n + 1 : PIN_MAX);   // dots: filled for digits entered, rings to go
    for (k = 0; k < shown; k++) {
      Coord dx = cx - (shown * 12) / 2 + k * 12 + 2;
      RctSetRectangle(&r, dx, p->y + 13, 8, 8);
      if (k < n) WinDrawRectangle(&r, 4); else WinDrawRectangleFrame(roundFrame, &r);
    } }
  FntSetFont(largeBoldFont);
  for (k = 0; k < 12; k++) {
    const char *l = padLabel(k);
    padKeyRect(p, k, &r);
    WinDrawRectangleFrame(roundFrame, &r);
    if (k == 9 || k == 11) FntSetFont(boldFont);
    WinDrawChars(l, StrLen(l), r.topLeft.x + (PAD_KW - FntCharsWidth(l, StrLen(l))) / 2, r.topLeft.y + (PAD_KH - FntLineHeight()) / 2);
    if (k == 9 || k == 11) FntSetFont(largeBoldFont);
  }
  FntSetFont(old);
}

// a tap: returns 0 (nothing), 1 (digit or delete, redraw), 2 (OK with at least 4 digits)
static UInt16 padTap(Pad *p, Coord x, Coord y) {
  UInt16 k, n = StrLen(p->entered);
  RectangleType r;
  for (k = 0; k < 12; k++) {
    padKeyRect(p, k, &r);
    if (!RctPtInRectangle(x, y, &r)) continue;
    WinInvertRectangle(&r, 4);   // press feedback
    if (k == 9) { if (n) p->entered[n - 1] = 0; return 1; }
    if (k == 11) return n >= 4 ? 2 : 1;
    if (n < PIN_MAX) { p->entered[n] = padLabel(k)[0]; p->entered[n + 1] = 0; }
    return 1;
  }
  return 0;
}

static Coord padWidth(void) { return 3 * PAD_KW + 2 * PAD_GAP; }
static Coord padHeight(void) { return 26 + 4 * (PAD_KH + PAD_GAP); }

#endif
