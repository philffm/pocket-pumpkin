// dictbuild: a dictd dictionary (FreeDict's .dictd.tar.xz) made into a Dict pack on the Kindle itself; nothing of the
// dictionary is ever uploaded by us. Static, libc only; built for the Kindle by build.sh. Started by
// pumpkinos-kindle/dict.sh ("get <id>"). Pack format and protocols: docs/DICT.md.
//
//   curl ... | dictbuild unpack WORKDIR [--sha512 HEX]
//                                                  the .tar.xz from stdin: its .index, .dict.dz (or .dict) and COPYING
//                                                  into WORKDIR (made if missing, flat, nothing else is written); with
//                                                  --sha512 the whole download must have that sum (FreeDict's own)
//   dictbuild build WORKDIR OUTDIR [--name NAME] [--progress FILE] [--drop-input]
//                                                  the pack from those files into OUTDIR (must not exist yet);
//                                                  --drop-input deletes the .index and .dict.dz once read (less room)
//   dictbuild look PACKDIR WORD                    the entry of WORD as the app finds it (tests)
//   dictbuild prefix PACKDIR TEXT [N]              how many headwords start with TEXT, and the first N (tests)
//   dictbuild unxz < a.xz > a  |  dictbuild gunzip < a.gz > a     the two decoders on their own (tests)
//
// No library: the xz (LZMA2) and gzip (deflate) decoders are here, so the Kindle needs neither xz nor a tar that
// knows -J. A broken or cut download (CRC-64 of xz, CRC-32 and length of gzip, an archive without its end) gives
// exit status 1 and nothing written in OUTDIR; WORKDIR is the caller's to delete.
//
// Memory: unpack about 9 MB (the 8 MiB window of LZMA2); build about 1.1 times the text it keeps plus 25 bytes a
// headword (English-German: 460 000 headwords, see docs/DICT.md for the measured peak). The .dict.dz and .index
// are mapped, not read.
#define _FILE_OFFSET_BITS 64
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <stdint.h>
#include <stdarg.h>
#include <time.h>
#include <errno.h>
#include <signal.h>
#include <fcntl.h>
#include <unistd.h>
#include <dirent.h>
#include <sys/stat.h>
#include <sys/mman.h>
#include "../../apps/Dict/dictfold.h"

typedef uint64_t u64;
typedef uint32_t u32;
typedef uint16_t u16;
typedef uint8_t u8;

#define KEYPRE 12          // the bytes of a key in an index record
#define MAXREC 16000       // a headword's entry is cut after the sense that passes this (the rest is counted)
#define MAXEX 3            // examples kept per sense

// ------------------------------------------------------------------------------------------------ odds and ends
static char outdir[512], progPath[512], sfPath[700];
static int outMade, ok, dropInput;
static const char *packFiles[] = { "index", "entries", "info", "licence", "COPYING", NULL };
static void cleanup(void) {   // on a failure: what was written of the pack
  char p[700];
  int i;
  if (sfPath[0]) unlink(sfPath);
  if (ok || !outdir[0] || !outMade) return;   // an OUTDIR that was there already is not ours
  for (i = 0; packFiles[i]; i++) { snprintf(p, sizeof p, "%s/%s", outdir, packFiles[i]); unlink(p); snprintf(p, sizeof p, "%s/%s.tmp", outdir, packFiles[i]); unlink(p); }
  if (outMade) rmdir(outdir);
}
static void die(const char *fmt, ...) {
  va_list ap;
  fputs("dictbuild: ", stderr);
  va_start(ap, fmt); vfprintf(stderr, fmt, ap); va_end(ap);
  fputc('\n', stderr);
  cleanup();
  exit(1);
}
static void *xrealloc(void *p, size_t n) { p = realloc(p, n ? n : 1); if (!p) die("out of memory (%lu bytes more)", (unsigned long)n); return p; }
static void *xmalloc(size_t n) { return xrealloc(NULL, n); }
static double now(void) { struct timespec ts; clock_gettime(CLOCK_MONOTONIC, &ts); return ts.tv_sec + ts.tv_nsec / 1e9; }
static void progress(const char *stage, int pct) {   // one line "stage percent" for dict.sh, replaced whole
  static char last[64];
  char line[64], tmp[600];
  FILE *f;
  if (!progPath[0]) return;
  snprintf(line, sizeof line, "%s %d\n", stage, pct);
  if (!strcmp(line, last)) return;
  strcpy(last, line);
  snprintf(tmp, sizeof tmp, "%s.tmp", progPath);
  if ((f = fopen(tmp, "w")) == NULL) return;
  fputs(line, f);
  fclose(f);
  rename(tmp, progPath);
}

// ------------------------------------------------------------------------------------------------ CRC-32 and CRC-64
static u32 crc32t[256];
static u64 crc64t[256];
static void crcInit(void) {
  u32 i, k;
  for (i = 0; i < 256; i++) {
    u32 c = i; u64 d = i;
    for (k = 0; k < 8; k++) { c = c & 1 ? 0xEDB88320u ^ (c >> 1) : c >> 1; d = d & 1 ? 0xC96C5795D7870F42ull ^ (d >> 1) : d >> 1; }
    crc32t[i] = c; crc64t[i] = d;
  }
}
static u32 crc32(u32 c, const u8 *p, size_t n) { c = ~c; while (n--) c = crc32t[(c ^ *p++) & 0xFF] ^ (c >> 8); return ~c; }
static u64 crc64(u64 c, const u8 *p, size_t n) { c = ~c; while (n--) c = crc64t[(c ^ *p++) & 0xFF] ^ (c >> 8); return ~c; }

// ------------------------------------------------------------------------------------------------ SHA-512 (of the download)
static const u64 K512[80] = {
  0x428a2f98d728ae22ull, 0x7137449123ef65cdull, 0xb5c0fbcfec4d3b2full, 0xe9b5dba58189dbbcull, 0x3956c25bf348b538ull, 0x59f111f1b605d019ull,
  0x923f82a4af194f9bull, 0xab1c5ed5da6d8118ull, 0xd807aa98a3030242ull, 0x12835b0145706fbeull, 0x243185be4ee4b28cull, 0x550c7dc3d5ffb4e2ull,
  0x72be5d74f27b896full, 0x80deb1fe3b1696b1ull, 0x9bdc06a725c71235ull, 0xc19bf174cf692694ull, 0xe49b69c19ef14ad2ull, 0xefbe4786384f25e3ull,
  0x0fc19dc68b8cd5b5ull, 0x240ca1cc77ac9c65ull, 0x2de92c6f592b0275ull, 0x4a7484aa6ea6e483ull, 0x5cb0a9dcbd41fbd4ull, 0x76f988da831153b5ull,
  0x983e5152ee66dfabull, 0xa831c66d2db43210ull, 0xb00327c898fb213full, 0xbf597fc7beef0ee4ull, 0xc6e00bf33da88fc2ull, 0xd5a79147930aa725ull,
  0x06ca6351e003826full, 0x142929670a0e6e70ull, 0x27b70a8546d22ffcull, 0x2e1b21385c26c926ull, 0x4d2c6dfc5ac42aedull, 0x53380d139d95b3dfull,
  0x650a73548baf63deull, 0x766a0abb3c77b2a8ull, 0x81c2c92e47edaee6ull, 0x92722c851482353bull, 0xa2bfe8a14cf10364ull, 0xa81a664bbc423001ull,
  0xc24b8b70d0f89791ull, 0xc76c51a30654be30ull, 0xd192e819d6ef5218ull, 0xd69906245565a910ull, 0xf40e35855771202aull, 0x106aa07032bbd1b8ull,
  0x19a4c116b8d2d0c8ull, 0x1e376c085141ab53ull, 0x2748774cdf8eeb99ull, 0x34b0bcb5e19b48a8ull, 0x391c0cb3c5c95a63ull, 0x4ed8aa4ae3418acbull,
  0x5b9cca4f7763e373ull, 0x682e6ff3d6b2b8a3ull, 0x748f82ee5defb2fcull, 0x78a5636f43172f60ull, 0x84c87814a1f0ab72ull, 0x8cc702081a6439ecull,
  0x90befffa23631e28ull, 0xa4506cebde82bde9ull, 0xbef9a3f7b2c67915ull, 0xc67178f2e372532bull, 0xca273eceea26619cull, 0xd186b8c721c0c207ull,
  0xeada7dd6cde0eb1eull, 0xf57d4f7fee6ed178ull, 0x06f067aa72176fbaull, 0x0a637dc5a2c898a6ull, 0x113f9804bef90daeull, 0x1b710b35131c471bull,
  0x28db77f523047d84ull, 0x32caab7b40c72493ull, 0x3c9ebe0a15c9bebcull, 0x431d67c49c100d4cull, 0x4cc5d4becb3e42b6ull, 0x597f299cfc657e2aull,
  0x5fcb6fab3ad6faecull, 0x6c44198c4a475817ull };
static u64 shaH[8]; static u8 shaBuf[128]; static size_t shaN; static u64 shaLen; static int shaOn;
#define ROR(x, n) (((x) >> (n)) | ((x) << (64 - (n))))
static void shaBlock(const u8 *b) {
  u64 w[80], a, bb, c, d, e, f, g, h;
  int i;
  for (i = 0; i < 16; i++) { int k; w[i] = 0; for (k = 0; k < 8; k++) w[i] = w[i] << 8 | b[i * 8 + k]; }
  for (i = 16; i < 80; i++) {
    u64 s0 = ROR(w[i - 15], 1) ^ ROR(w[i - 15], 8) ^ (w[i - 15] >> 7), s1 = ROR(w[i - 2], 19) ^ ROR(w[i - 2], 61) ^ (w[i - 2] >> 6);
    w[i] = w[i - 16] + s0 + w[i - 7] + s1;
  }
  a = shaH[0]; bb = shaH[1]; c = shaH[2]; d = shaH[3]; e = shaH[4]; f = shaH[5]; g = shaH[6]; h = shaH[7];
  for (i = 0; i < 80; i++) {
    u64 t1 = h + (ROR(e, 14) ^ ROR(e, 18) ^ ROR(e, 41)) + ((e & f) ^ (~e & g)) + K512[i] + w[i];
    u64 t2 = (ROR(a, 28) ^ ROR(a, 34) ^ ROR(a, 39)) + ((a & bb) ^ (a & c) ^ (bb & c));
    h = g; g = f; f = e; e = d + t1; d = c; c = bb; bb = a; a = t1 + t2;
  }
  shaH[0] += a; shaH[1] += bb; shaH[2] += c; shaH[3] += d; shaH[4] += e; shaH[5] += f; shaH[6] += g; shaH[7] += h;
}
static void shaInit(void) {
  static const u64 iv[8] = { 0x6a09e667f3bcc908ull, 0xbb67ae8584caa73bull, 0x3c6ef372fe94f82bull, 0xa54ff53a5f1d36f1ull,
                             0x510e527fade682d1ull, 0x9b05688c2b3e6c1full, 0x1f83d9abfb41bd6bull, 0x5be0cd19137e2179ull };
  memcpy(shaH, iv, sizeof iv); shaN = 0; shaLen = 0; shaOn = 1;
}
static void shaAdd(const u8 *p, size_t n) {
  shaLen += n;
  while (n) {
    size_t k = 128 - shaN < n ? 128 - shaN : n;
    memcpy(shaBuf + shaN, p, k); shaN += k; p += k; n -= k;
    if (shaN == 128) { shaBlock(shaBuf); shaN = 0; }
  }
}
static void shaHex(char *out) {   // 129 bytes
  u64 bits = shaLen * 8;
  u8 one = 0x80, zero = 0, len[16];
  int i;
  shaAdd(&one, 1);
  while (shaN != 112) shaAdd(&zero, 1);
  memset(len, 0, 8);
  for (i = 0; i < 8; i++) len[8 + i] = (u8)(bits >> (56 - 8 * i));
  shaAdd(len, 16);
  for (i = 0; i < 64; i++) sprintf(out + 2 * i, "%02x", (unsigned)(u8)(shaH[i / 8] >> (56 - 8 * (i % 8))));
}

// ------------------------------------------------------------------------------------------------ xz (LZMA2), from stdin
// The .xz container (one or more blocks with one LZMA2 filter each, check none, CRC-32, CRC-64 or SHA-256 (skipped)),
// decoded as it comes; every byte goes to sink(). Stops after the last block (the index and footer are not needed).
typedef void (*Sink)(const u8 *p, size_t n);
static u8 ibuf[65536];
static size_t ipos, ilen;
static u64 itotal;
static int inByte(void) {
  if (ipos == ilen) {
    ilen = fread(ibuf, 1, sizeof ibuf, stdin); ipos = 0;
    if (!ilen) die("the download ends too early (xz)");
    if (shaOn) shaAdd(ibuf, ilen);
  }
  itotal++;
  return ibuf[ipos++];
}
static void inRead(u8 *p, size_t n) { while (n--) *p++ = (u8)inByte(); }

static u8 *win;              // the LZMA2 dictionary, a ring
static u32 wsize, wpos, wfull, wflushed;
static Sink xsink;
static u64 xcrc64; static u32 xcrc32; static int xcheck;
static void wFlush(void) {
  if (wpos > wflushed) {
    if (xcheck == 1) xcrc32 = crc32(xcrc32, win + wflushed, wpos - wflushed);
    else if (xcheck == 4) xcrc64 = crc64(xcrc64, win + wflushed, wpos - wflushed);
    xsink(win + wflushed, wpos - wflushed);
  }
  wflushed = wpos;
  if (wpos == wsize) { wpos = wflushed = 0; wfull = 1; }
}
static inline void wPut(u8 b) { win[wpos++] = b; if (wpos == wsize) wFlush(); }
static inline u8 wGet(u32 dist) {   // the byte dist + 1 back
  u32 i = wpos >= dist + 1 ? wpos - dist - 1 : wpos + wsize - dist - 1;
  return win[i];
}

// the range decoder, over one chunk held in memory
static const u8 *rcp, *rce;
static u32 rRange, rCode;
static int rBad;
static inline u8 rcByte(void) { if (rcp < rce) return *rcp++; rBad = 1; return 0; }
static inline void rcNorm(void) { if (rRange < (1u << 24)) { rRange <<= 8; rCode = (rCode << 8) | rcByte(); } }
static inline int rcBit(u16 *p) {
  u32 bound = (rRange >> 11) * *p;
  int b;
  if (rCode < bound) { rRange = bound; *p += (2048 - *p) >> 5; b = 0; }
  else { rRange -= bound; rCode -= bound; *p -= *p >> 5; b = 1; }
  rcNorm();
  return b;
}
static inline u32 rcDirect(int n) {
  u32 r = 0;
  while (n--) { rRange >>= 1; rCode -= rRange; { u32 t = 0 - (rCode >> 31); rCode += rRange & t; r = (r << 1) + (t + 1); } rcNorm(); }
  return r;
}
static u32 rcTree(u16 *p, int n) { u32 m = 1; int i; for (i = 0; i < n; i++) m = (m << 1) + rcBit(&p[m]); return m - (1u << n); }
static u32 rcRev(u16 *p, int n) { u32 m = 1, s = 0; int i; for (i = 0; i < n; i++) { int b = rcBit(&p[m]); m = (m << 1) + b; s |= (u32)b << i; } return s; }

typedef struct { u16 choice, choice2, low[16][8], mid[16][8], high[256]; } LenDec;
static struct {
  u16 isMatch[12 << 4], isRep[12], isRepG0[12], isRepG1[12], isRepG2[12], isRep0Long[12 << 4];
  u16 posSlot[4][64], posDec[115], align[16];
  LenDec len, repLen;
  u16 lit[0x300 << 4];   // lc + lp <= 4 in LZMA2
} pr;
static int lc, lp, pb, state;
static u32 rep0, rep1, rep2, rep3;
static u64 totalPos;   // bytes since the last dictionary reset
static void lzReset(void) {
  u16 *p = (u16 *)&pr;
  size_t i;
  for (i = 0; i < sizeof pr / 2; i++) p[i] = 1024;
  state = 0; rep0 = rep1 = rep2 = rep3 = 0;
}
static u32 lenDecode(LenDec *d, u32 posState) {
  if (!rcBit(&d->choice)) return rcTree(d->low[posState], 3);
  if (!rcBit(&d->choice2)) return 8 + rcTree(d->mid[posState], 3);
  return 16 + rcTree(d->high, 8);
}
// one LZMA chunk: produce exactly n bytes
static void lzChunk(u32 n) {
  u32 pbMask = (1u << pb) - 1, lpMask = (1u << lp) - 1;
  while (n) {
    u32 posState = (u32)totalPos & pbMask;
    if (rBad) die("the download is damaged (LZMA data ends early)");
    if (!rcBit(&pr.isMatch[(state << 4) + posState])) {
      u8 prev = (wfull || wpos) ? wGet(0) : 0;
      u16 *probs = &pr.lit[0x300 * ((((u32)totalPos & lpMask) << lc) + (prev >> (8 - lc)))];
      u32 sym = 1;
      if (state >= 7) {
        u32 mb = wGet(rep0);
        do {
          u32 mbit = (mb >> 7) & 1, bit;
          mb <<= 1;
          bit = rcBit(&probs[((1 + mbit) << 8) + sym]);
          sym = (sym << 1) | bit;
          if (mbit != bit) break;
        } while (sym < 0x100);
      }
      while (sym < 0x100) sym = (sym << 1) | rcBit(&probs[sym]);
      wPut((u8)sym); totalPos++; n--;
      state = state < 4 ? 0 : state < 10 ? state - 3 : state - 6;
      continue;
    }
    {
      u32 len;
      if (rcBit(&pr.isRep[state])) {
        if (!wfull && !wpos) die("the download is damaged (LZMA)");
        if (!rcBit(&pr.isRepG0[state])) {
          if (!rcBit(&pr.isRep0Long[(state << 4) + posState])) {
            state = state < 7 ? 9 : 11;
            wPut(wGet(rep0)); totalPos++; n--;
            continue;
          }
        } else {
          u32 d;
          if (!rcBit(&pr.isRepG1[state])) d = rep1;
          else { if (!rcBit(&pr.isRepG2[state])) d = rep2; else { d = rep3; rep3 = rep2; } rep2 = rep1; }
          rep1 = rep0; rep0 = d;
        }
        len = lenDecode(&pr.repLen, posState);
        state = state < 7 ? 8 : 11;
      } else {
        u32 ls, slot;
        rep3 = rep2; rep2 = rep1; rep1 = rep0;
        len = lenDecode(&pr.len, posState);
        state = state < 7 ? 7 : 10;
        ls = len < 3 ? len : 3;
        slot = rcTree(pr.posSlot[ls], 6);
        if (slot < 4) rep0 = slot;
        else {
          int nd = (int)(slot >> 1) - 1;
          u32 d = (2 | (slot & 1)) << nd;
          if (slot < 14) d += rcRev(&pr.posDec[d - slot], nd);
          else { d += rcDirect(nd - 4) << 4; d += rcRev(pr.align, 4); }
          rep0 = d;
        }
        if (rep0 == 0xFFFFFFFFu) die("the download is damaged (LZMA end mark in LZMA2)");
      }
      len += 2;
      if (rep0 >= wsize || (!wfull && rep0 >= wpos)) die("the download is damaged (LZMA distance)");
      if (len > n) die("the download is damaged (LZMA match past the chunk)");
      n -= len; totalPos += len;
      while (len--) wPut(wGet(rep0));
    }
  }
}
static void unxz(Sink sink) {
  static const u8 magic[6] = { 0xFD, '7', 'z', 'X', 'Z', 0 };
  u8 h[12], chunk[65536 + 16];
  int checkSize;
  xsink = sink;
  inRead(h, 12);
  if (memcmp(h, magic, 6)) die("the download is not an xz file");
  if (crc32(0, h + 6, 2) != (u32)(h[8] | h[9] << 8 | h[10] << 16 | (u32)h[11] << 24)) die("the download is damaged (xz header)");
  xcheck = h[7] & 0x0F;
  checkSize = xcheck == 0 ? 0 : 4 << ((xcheck - 1) / 3);
  for (;;) {   // blocks
    u8 bh[1024];
    int hsize, flags, nf, i, b = inByte();
    u32 dictSize = 0;
    u64 blockBytes;
    if (b == 0) break;   // the index: all blocks are done
    hsize = (b + 1) * 4;
    bh[0] = (u8)b; inRead(bh + 1, hsize - 1);
    if (crc32(0, bh, hsize - 4) != (u32)(bh[hsize - 4] | bh[hsize - 3] << 8 | bh[hsize - 2] << 16 | (u32)bh[hsize - 1] << 24)) die("the download is damaged (xz block header)");
    // parse the header from memory: put it back through a little reader
    {
      const u8 *q = bh + 2;
      #define VLI(v) do { int s_ = 0; v = 0; for (;;) { u8 c_ = *q++; v |= (u64)(c_ & 0x7F) << s_; s_ += 7; if (!(c_ & 0x80)) break; if (s_ > 56) die("xz header"); } } while (0)
      u64 cs = 0, us = 0, id, ps;
      flags = bh[1];
      nf = (flags & 3) + 1;
      if (flags & 0x40) VLI(cs);
      if (flags & 0x80) VLI(us);
      for (i = 0; i < nf; i++) {
        VLI(id); VLI(ps);
        if (id != 0x21 || i != nf - 1 || ps != 1) die("the xz file uses a filter other than LZMA2 alone");
        {
          u8 d = *q++;
          if (d > 40) die("the download is damaged (LZMA2 dictionary)");
          dictSize = d == 40 ? 0xFFFFFFFFu : (2u | (d & 1)) << (d / 2 + 11);
        }
      }
      #undef VLI
      (void)cs; (void)us;
    }
    if (dictSize > (64u << 20)) die("the xz file needs more memory than this tool allows (%u MB window)", dictSize >> 20);
    if (dictSize < 4096) dictSize = 4096;
    if (!win || wsize != dictSize) { free(win); wsize = dictSize; win = xmalloc(wsize); }
    wpos = wfull = wflushed = 0; totalPos = 0;
    xcrc32 = 0; xcrc64 = 0;
    blockBytes = itotal;
    for (;;) {   // LZMA2 chunks
      int c = inByte();
      u32 un, pk;
      if (c == 0) break;
      if (c == 1 || c == 2) {   // stored
        un = ((u32)inByte() << 8 | inByte()) + 1;
        if (c == 1) { wFlush(); wpos = wfull = wflushed = 0; totalPos = 0; }
        while (un--) { wPut((u8)inByte()); totalPos++; }
        continue;
      }
      if (c < 0x80) die("the download is damaged (LZMA2 chunk)");
      un = ((u32)(c & 0x1F) << 16) + ((u32)inByte() << 8);
      un += (u32)inByte() + 1;
      pk = ((u32)inByte() << 8); pk += (u32)inByte() + 1;
      if (((c >> 5) & 3) == 3) { wFlush(); wpos = wfull = wflushed = 0; totalPos = 0; }
      if (((c >> 5) & 3) >= 2) {
        int p = inByte();
        if (p > 224) die("the download is damaged (LZMA properties)");
        lc = p % 9; p /= 9; lp = p % 5; pb = p / 5;
        if (lc + lp > 4) die("the xz file uses lc + lp > 4");
      }
      if (((c >> 5) & 3) >= 1) lzReset();
      if (pk > 65536) die("the download is damaged (LZMA2 chunk size)");
      inRead(chunk, pk);
      rcp = chunk; rce = chunk + pk; rBad = 0;
      if (rcByte() != 0) die("the download is damaged (range coder)");
      rCode = 0; { int k; for (k = 0; k < 4; k++) rCode = (rCode << 8) | rcByte(); }
      rRange = 0xFFFFFFFFu;
      lzChunk(un);
      if (rBad) die("the download is damaged (LZMA chunk too short)");
    }
    wFlush();
    blockBytes = itotal - blockBytes + hsize;
    while (blockBytes % 4) { if (inByte() != 0) die("the download is damaged (xz padding)"); blockBytes++; }
    {
      u8 ck[64];
      inRead(ck, checkSize);
      if (xcheck == 1 && (u32)(ck[0] | ck[1] << 8 | ck[2] << 16 | (u32)ck[3] << 24) != xcrc32) die("the download is damaged (CRC-32)");
      if (xcheck == 4) { u8 e[8]; int k; for (k = 0; k < 8; k++) e[k] = (u8)(xcrc64 >> (8 * k)); if (memcmp(ck, e, 8)) die("the download is damaged (CRC-64)"); }
    }
  }
}

// ------------------------------------------------------------------------------------------------ tar, as it streams by
// Regular files only; of those, only *.index, *.dict.dz, *.dict and COPYING* by their last path part, into WORKDIR
// flat. Anything else (folders, links, other files) is skipped, never written. The archive must end properly.
static char workdir[512];
static u8 th[512];
static size_t thn;
static u64 tleft, tpad;
static FILE *tout;
static int tend, tfiles;
static char tname[256];
static int wanted(const char *b) {
  size_t n = strlen(b);
  if (!n || n > 100 || b[0] == '.') return 0;
  if (strchr(b, '/') || strchr(b, '\\')) return 0;
  if (n > 6 && !strcmp(b + n - 6, ".index")) return 1;
  if (n > 8 && !strcmp(b + n - 8, ".dict.dz")) return 1;
  if (n > 5 && !strcmp(b + n - 5, ".dict")) return 1;
  if (!strncmp(b, "COPYING", 7)) return 1;
  return 0;
}
static u64 octal(const u8 *p, int n) { u64 v = 0; int i; for (i = 0; i < n && p[i]; i++) { if (p[i] == ' ') continue; if (p[i] < '0' || p[i] > '7') return (u64)-1; v = v * 8 + (p[i] - '0'); } return v; }
static void tarHeader(void) {
  int i, zero = 1;
  u32 sum = 0, want;
  char full[300], *base;
  for (i = 0; i < 512; i++) if (th[i]) { zero = 0; break; }
  if (zero) { tend = 1; return; }
  for (i = 0; i < 512; i++) sum += (i >= 148 && i < 156) ? ' ' : th[i];
  want = (u32)octal(th + 148, 8);
  if (sum != want) die("the download is damaged (tar header)");
  tleft = octal(th + 124, 12);
  if (tleft == (u64)-1) die("the download is damaged (tar size)");
  tpad = (512 - tleft % 512) % 512;
  if (!memcmp(th + 257, "ustar", 5) && th[345]) snprintf(full, sizeof full, "%.155s/%.100s", (char *)th + 345, (char *)th);
  else snprintf(full, sizeof full, "%.100s", (char *)th);
  base = strrchr(full, '/'); base = base ? base + 1 : full;
  tout = NULL;
  if ((th[156] == '0' || th[156] == 0) && wanted(base) && !strstr(full, "..") && full[0] != '/') {   // nothing from outside the folder
    char p[800];
    if (tleft > (512ull << 20)) die("a file in the download is too big (%llu bytes)", (unsigned long long)tleft);
    snprintf(p, sizeof p, "%s/%s", workdir, base);
    unlink(p);
    if ((tout = fopen(p, "wb")) == NULL) die("cannot write %s: %s", p, strerror(errno));
    snprintf(tname, sizeof tname, "%s", base);
    tfiles++;
  }
}
static void tarSink(const u8 *p, size_t n) {
  while (n) {
    if (tend) return;   // what follows the end (more zero blocks) is not needed
    if (!tleft && !tpad) {
      size_t k = 512 - thn < n ? 512 - thn : n;
      memcpy(th + thn, p, k); thn += k; p += k; n -= k;
      if (thn == 512) { thn = 0; tarHeader(); if (!tleft && tout) { fclose(tout); tout = NULL; } }
      continue;
    }
    if (tleft) {
      size_t k = tleft < n ? (size_t)tleft : n;
      if (tout && fwrite(p, 1, k, tout) != k) die("cannot write %s (is the card full?)", tname);
      tleft -= k; p += k; n -= k;
      if (!tleft && tout) { if (fclose(tout)) die("cannot write %s (is the card full?)", tname); tout = NULL; }
      continue;
    }
    { size_t k = tpad < n ? (size_t)tpad : n; tpad -= k; p += k; n -= k; }
  }
}
static int cmdUnpack(const char *dir, const char *sha512) {
  snprintf(workdir, sizeof workdir, "%s", dir);
  mkdir(workdir, 0755);
  if (sha512) shaInit();
  unxz(tarSink);
  if (!tend) die("the download ends too early (tar)");
  if (sha512) {   // the rest of the download (the xz index and footer) belongs to the sum too
    char hex[129];
    size_t r;
    while ((r = fread(ibuf, 1, sizeof ibuf, stdin)) > 0) shaAdd(ibuf, r);
    shaHex(hex);
    if (strcasecmp(hex, sha512)) die("the download is not what the list says (SHA-512)");
  }
  if (!tfiles) die("the download holds no dictionary");
  fprintf(stderr, "dictbuild: unpacked %d files, %llu bytes read\n", tfiles, (unsigned long long)itotal);
  return 0;
}

// ------------------------------------------------------------------------------------------------ gzip (deflate)
// From memory (the .dict.dz is mapped), one or more members; every byte goes to sink(). dictzip is plain gzip with
// an extra field (its chunk table), which is skipped.
static const u8 *gp, *ge;
static int gfd = -1;                 // when set: the input comes from this file, a buffer at a time (gp .. ge)
static u8 gbuf[65536];
static u64 gread;
static u32 gbits; static int gnb;
static int gFill(void) {   // more input; 0 at the end
  ssize_t r;
  if (gfd < 0) return 0;
  do r = read(gfd, gbuf, sizeof gbuf); while (r < 0 && errno == EINTR);
  if (r <= 0) return 0;
  gp = gbuf; ge = gbuf + r; gread += r;
  return 1;
}
static inline int gByte(void) { if (gp >= ge && !gFill()) return -1; return *gp++; }
static u8 gwin[32768]; static u32 gwp; static int gwfull;
static Sink gsink;
static u32 gcrc; static u32 glen;
static u8 gout[65536]; static size_t gon;
static void gFlushOut(void) { if (gon) { gcrc = crc32(gcrc, gout, gon); gsink(gout, gon); gon = 0; } }
static inline void gPut(u8 b) { gwin[gwp++] = b; gwp &= 32767; if (!gwp) gwfull = 1; gout[gon++] = b; glen++; if (gon == sizeof gout) gFlushOut(); }
static inline u32 gBits(int n) {
  u32 v;
  while (gnb < n) { int c = gByte(); if (c < 0) die("the dictionary is cut short (gzip)"); gbits |= (u32)c << gnb; gnb += 8; }
  v = gbits & ((1u << n) - 1); gbits >>= n; gnb -= n;
  return v;
}
typedef struct { u16 count[16], sym[320]; } Huff;
static int hBuild(Huff *h, const u8 *len, int n) {
  u16 off[16];
  int i, left = 1;
  memset(h->count, 0, sizeof h->count);
  for (i = 0; i < n; i++) h->count[len[i]]++;
  if (h->count[0] == n) return 0;
  for (i = 1; i < 16; i++) { left <<= 1; left -= h->count[i]; if (left < 0) return -1; }
  off[1] = 0;
  for (i = 1; i < 15; i++) off[i + 1] = off[i] + h->count[i];
  for (i = 0; i < n; i++) if (len[i]) h->sym[off[len[i]]++] = (u16)i;
  return left;
}
static int hDecode(const Huff *h) {
  int code = 0, first = 0, index = 0, l;
  for (l = 1; l < 16; l++) {
    int c;
    code |= (int)gBits(1);
    c = h->count[l];
    if (code - c < first) return h->sym[index + (code - first)];
    index += c; first += c; first <<= 1; code <<= 1;
  }
  die("the dictionary is damaged (deflate code)");
  return 0;
}
static const u16 lbase[29] = { 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258 };
static const u8 lext[29] = { 0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0 };
static const u16 dbase[30] = { 1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577 };
static const u8 dext[30] = { 0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13 };
static void inflateCodes(const Huff *lh, const Huff *dh) {
  for (;;) {
    int s = hDecode(lh);
    if (s < 256) gPut((u8)s);
    else if (s == 256) return;
    else {
      u32 len, dist;
      s -= 257;
      if (s >= 29) die("the dictionary is damaged (deflate length)");
      len = lbase[s] + gBits(lext[s]);
      s = hDecode(dh);
      if (s >= 30) die("the dictionary is damaged (deflate distance)");
      dist = dbase[s] + gBits(dext[s]);
      if (dist > 32768 || (!gwfull && dist > gwp)) die("the dictionary is damaged (deflate distance too far)");
      while (len--) gPut(gwin[(gwp - dist) & 32767]);
    }
  }
}
static void inflateBlocks(void) {
  static Huff fl, fd; static int fixed;
  int last;
  do {
    int type;
    last = (int)gBits(1); type = (int)gBits(2);
    if (type == 0) {
      u32 n;
      int b0, b1, b2, b3;
      gbits = 0; gnb = 0;
      b0 = gByte(); b1 = gByte(); b2 = gByte(); b3 = gByte();
      if (b3 < 0) die("the dictionary is cut short (stored block)");
      n = (u32)(b0 | b1 << 8);
      if ((n ^ 0xFFFF) != (u32)(b2 | b3 << 8)) die("the dictionary is damaged (stored block)");
      while (n--) { int c = gByte(); if (c < 0) die("the dictionary is cut short (stored block)"); gPut((u8)c); }
    } else if (type == 1) {
      if (!fixed) {
        u8 l[320]; int i;
        for (i = 0; i < 144; i++) l[i] = 8;
        for (; i < 256; i++) l[i] = 9;
        for (; i < 280; i++) l[i] = 7;
        for (; i < 288; i++) l[i] = 8;
        hBuild(&fl, l, 288);
        for (i = 0; i < 30; i++) l[i] = 5;
        hBuild(&fd, l, 30);
        fixed = 1;
      }
      inflateCodes(&fl, &fd);
    } else if (type == 2) {
      static const u8 order[19] = { 16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15 };
      u8 l[320];
      Huff lh, dh, ch;
      int nl = (int)gBits(5) + 257, nd = (int)gBits(5) + 1, nc = (int)gBits(4) + 4, i;
      if (nl > 286 || nd > 30) die("the dictionary is damaged (deflate counts)");
      memset(l, 0, sizeof l);
      for (i = 0; i < nc; i++) l[order[i]] = (u8)gBits(3);
      if (hBuild(&ch, l, 19) != 0) die("the dictionary is damaged (deflate code lengths)");
      for (i = 0; i < nl + nd;) {
        int s = hDecode(&ch), rep, v = 0;
        if (s < 16) { l[i++] = (u8)s; continue; }
        if (s == 16) { if (!i) die("the dictionary is damaged (deflate repeat)"); v = l[i - 1]; rep = 3 + (int)gBits(2); }
        else if (s == 17) rep = 3 + (int)gBits(3);
        else rep = 11 + (int)gBits(7);
        if (i + rep > nl + nd) die("the dictionary is damaged (deflate repeat)");
        while (rep--) l[i++] = (u8)v;
      }
      if (!l[256]) die("the dictionary is damaged (no end code)");
      if (hBuild(&lh, l, nl) < 0 || hBuild(&dh, l + nl, nd) < 0) die("the dictionary is damaged (deflate codes)");
      inflateCodes(&lh, &dh);
    } else die("the dictionary is damaged (deflate block type)");
  } while (!last);
}
// the input: n bytes at p, or (p NULL) the file fd, read a buffer at a time
static void gunzip(const u8 *p, size_t n, int fd, Sink sink) {
  int members = 0;
  gp = p; ge = p ? p + n : p; gfd = p ? -1 : fd; gsink = sink;
  for (;;) {
    u8 h[10];
    int i, c, fl;
    u32 v[8];
    c = gByte();
    while (c == 0 && members) c = gByte();   // padding some tools leave
    if (c < 0 && members) break;
    h[0] = (u8)c;
    for (i = 1; i < 10; i++) { c = gByte(); if (c < 0) die("the dictionary is cut short (gzip header)"); h[i] = (u8)c; }
    if (h[0] != 0x1F || h[1] != 0x8B || h[2] != 8) die("the dictionary is not gzip (.dict.dz)");
    fl = h[3];
    if (fl & 4) { u32 x = (u32)gByte(); x |= (u32)gByte() << 8; while (x--) if (gByte() < 0) die("the dictionary is cut short (gzip header)"); }
    if (fl & 8) { while ((c = gByte()) > 0) continue; if (c < 0) die("the dictionary is cut short (gzip header)"); }
    if (fl & 16) { while ((c = gByte()) > 0) continue; if (c < 0) die("the dictionary is cut short (gzip header)"); }
    if (fl & 2) { gByte(); gByte(); }
    gbits = 0; gnb = 0; gwp = 0; gwfull = 0; gcrc = 0; glen = 0; gon = 0;
    inflateBlocks();
    gFlushOut();
    gbits = 0; gnb = 0;   // to the byte
    for (i = 0; i < 8; i++) { c = gByte(); if (c < 0) die("the dictionary is cut short (gzip end)"); v[i] = (u32)c; }
    if ((v[0] | v[1] << 8 | v[2] << 16 | v[3] << 24) != gcrc) die("the dictionary is damaged (CRC-32)");
    if ((v[4] | v[5] << 8 | v[6] << 16 | v[7] << 24) != glen) die("the dictionary is damaged (length)");
    members++;
  }
}

// ------------------------------------------------------------------------------------------------ the dictd files
typedef struct { u32 key, order, off, len, sense, slen; } Item;   // key: offset in keys; sense: in the arena
static Item *items; static u32 nitems;
static char *keys; static size_t nkeys, capkeys;
static char *metaInfo, *metaShort;   // 00-database-info and -short, as the dictionary has them
static u32 infoOff, infoLen, shortOff, shortLen;
static int b64(const char *s, const char *e, u32 *v) {
  u64 n = 0;
  if (s == e) return 0;
  for (; s < e; s++) {
    int c = *s, d;
    if (c >= 'A' && c <= 'Z') d = c - 'A'; else if (c >= 'a' && c <= 'z') d = c - 'a' + 26;
    else if (c >= '0' && c <= '9') d = c - '0' + 52; else if (c == '+') d = 62; else if (c == '/') d = 63; else return 0;
    n = n * 64 + d;
    if (n > 0xFFFFFFFFu) return 0;
  }
  *v = (u32)n;
  return 1;
}
static const u8 *mapFile(const char *path, size_t *n) {
  int fd = open(path, O_RDONLY);
  struct stat st;
  void *m;
  if (fd < 0 || fstat(fd, &st)) die("cannot read %s: %s", path, strerror(errno));
  *n = (size_t)st.st_size;
  if (!*n) die("%s is empty", path);
  m = mmap(NULL, *n, PROT_READ, MAP_PRIVATE, fd, 0);
  close(fd);
  if (m == MAP_FAILED) die("cannot map %s: %s", path, strerror(errno));
  return m;
}
static int isMeta(const char *k, size_t n) {
  return (n >= 10 && !memcmp(k, "00database", 10)) || (n >= 12 && !memcmp(k, "00-database-", 12));
}
static void readIndex(const char *path) {
  size_t n;
  const u8 *m = mapFile(path, &n);
  const char *p = (const char *)m, *end = p + n;
  u32 cap = 0, line = 0;
  while (p < end) {
    const char *e = memchr(p, '\n', end - p), *t1, *t2, *t3;
    char key[DF_MAXKEY + 1];
    u32 off, len;
    int kl;
    if (!e) e = end;
    line++;
    t1 = memchr(p, '\t', e - p);
    t2 = t1 ? memchr(t1 + 1, '\t', e - t1 - 1) : NULL;
    t3 = t2 ? memchr(t2 + 1, '\t', e - t2 - 1) : NULL;
    if (!t1 || !t2 || !b64(t1 + 1, t2, &off) || !b64(t2 + 1, t3 ? t3 : (e > t2 && e[-1] == '\r' ? e - 1 : e), &len)) die("the index is damaged (line %u)", line);
    if (isMeta(p, t1 - p)) {
      char mk[40];
      size_t ml = (size_t)(t1 - p) < sizeof mk - 1 ? (size_t)(t1 - p) : sizeof mk - 1;
      memcpy(mk, p, ml); mk[ml] = 0;
      if (!strcmp(mk, "00databaseinfo") || !strcmp(mk, "00-database-info")) { infoOff = off; infoLen = len; }
      if (!strcmp(mk, "00databaseshort") || !strcmp(mk, "00-database-short")) { shortOff = off; shortLen = len; }
      p = e + 1; continue;
    }
    kl = dfFold(p, (int)(t1 - p), key);
    if (kl && len) {
      if (nitems == cap) { cap = cap ? cap + cap / 2 : 65536; items = xrealloc(items, (size_t)cap * sizeof *items); }
      if (nkeys + kl + 1 > capkeys) { capkeys = capkeys ? capkeys + capkeys / 2 : 1 << 20; keys = xrealloc(keys, capkeys); }
      items[nitems].key = (u32)nkeys; items[nitems].order = nitems; items[nitems].off = off; items[nitems].len = len;
      items[nitems].sense = 0; items[nitems].slen = 0;
      memcpy(keys + nkeys, key, kl + 1); nkeys += kl + 1;
      nitems++;
      if (nitems > 4000000) die("the index has too many headwords");
    }
    p = e + 1;
  }
  munmap((void *)m, n);
  if (!nitems) die("the index has no headwords");
}

// the text kept of every entry goes to a work file (WORKDIR/.senses) as it is made, and is mapped again for writing
// the pack: it never has to sit in memory as a whole
static FILE *sf; static u64 sfn;
static int sfd = -1;
static char *sbuf; static size_t scap;
static u32 aPut(const char *s, u32 n) {
  u32 ref = (u32)sfn;
  if (sfn + n > 0xFFFFFFF0ull) die("the dictionary is too big");
  if (fwrite(s, 1, n, sf) != n) die("cannot write the work file (is the card full?)");
  sfn += n;
  return ref;
}
static const char *aGetN(u32 ref, u32 n, char *buf) {   // into buf (at least n bytes)
  size_t got = 0;
  while (got < n) { ssize_t r = pread(sfd, buf + got, n - got, (off_t)ref + got); if (r <= 0) die("cannot read the work file"); got += r; }
  return buf;
}

// one dictd entry into the kept lines (docs/DICT.md, "entries"): "=headword<TAB>/pronunciation/<TAB>the rest of the
// first line", then T translation, E example, Y synonyms, N note; "see:" lists go, examples after MAXEX go, braces go
static char *xb; static size_t xcap;
static size_t xn;
static void xAdd(const char *s, size_t n) { if (xn + n + 1 > xcap) { xcap = (xn + n + 1) * 2; xb = xrealloc(xb, xcap); } memcpy(xb + xn, s, n); xn += n; }
static void xAddClean(const char *s, size_t n, int braces) {   // runs of spaces made one, braces dropped
  size_t i;
  int sp = 0;
  for (i = 0; i < n; i++) {
    char c = s[i];
    if (braces && (c == '{' || c == '}')) continue;
    if (c == ' ' || c == '\t' || c == '\r') { sp = 1; continue; }
    if (sp) { xAdd(" ", 1); sp = 0; }
    xAdd(&c, 1);
  }
}
static void transform(const char *t, u32 n) {
  const char *p = t, *end = t + n;
  int first = 1, ex = 0;
  xn = 0;
  while (p < end) {
    const char *e = memchr(p, '\n', end - p), *s;
    size_t ind = 0, len;
    if (!e) e = end;
    for (s = p; s < e && *s == ' '; s++) ind++;
    len = e - s;
    while (len && (s[len - 1] == ' ' || s[len - 1] == '\r')) len--;
    if (first) {   // headword /pron/ rest
      const char *sl = NULL, *q, *hwEnd = s + len, *pr = NULL, *prEnd = NULL, *rest;
      for (q = s; q + 1 < s + len; q++) if (q[0] == ' ' && q[1] == '/') { sl = q; break; }
      if (sl) {
        const char *close = memchr(sl + 2, '/', s + len - sl - 2);
        hwEnd = sl;
        if (close) { pr = sl + 1; prEnd = close + 1; rest = prEnd; } else rest = s + len;
      } else {
        for (q = s; q + 1 < s + len; q++) if (q[0] == ' ' && (q[1] == '<' || q[1] == '(')) { hwEnd = q; break; }
        rest = hwEnd;
      }
      while (rest < s + len && *rest == ' ') rest++;
      xAdd("=", 1); xAddClean(s, hwEnd - s, 0); xAdd("\t", 1);
      if (pr) xAdd(pr, prEnd - pr);
      xAdd("\t", 1); xAddClean(rest, s + len - rest, 0); xAdd("\n", 1);
      first = 0;
    } else if (!len) {
    } else if (len >= 4 && !memcmp(s, "see:", 4)) {
    } else if (ind == 3 && len > 7 && !memcmp(s, "Synonym", 7)) {   // without "Synonyms: "
      const char *c = memchr(s, ':', len);
      if (c) { c++; while (c < s + len && *c == ' ') c++; } else c = s;
      xAdd("Y", 1); xAddClean(c, s + len - c, 1); xAdd("\n", 1);
    }
    else if (ind >= 5 && ind <= 7 && *s == '"') { if (++ex <= MAXEX) { xAdd("E", 1); xAddClean(s, len, 0); xAdd("\n", 1); } }
    else if (ind >= 8 && len > 5 && !memcmp(s, "Note:", 5)) {   // without "Note: "
      const char *c = s + 5;
      while (c < s + len && *c == ' ') c++;
      xAdd("N", 1); xAddClean(c, s + len - c, 1); xAdd("\n", 1);
    }
    else { xAdd("T", 1); xAddClean(s, len, 1); xAdd("\n", 1); }
    p = e + 1;
  }
}

// the stream of the .dict, items in the order of their offsets: each one's text is cut out as it passes
static u32 *byOff; static u32 nextIt;
static u64 spos;           // where in the stream
static char *cur; static u32 curCap, curHave;
static u64 dictTotal;
static double tlast;
static void entryDone(void) {
  Item *it = &items[byOff[nextIt]];
  u32 k = nextIt;
  transform(cur, it->len);
  it->sense = aPut(xb, (u32)xn); it->slen = (u32)xn;
  // others that point at the same text share it
  while (k + 1 < nitems && items[byOff[k + 1]].off == it->off && items[byOff[k + 1]].len == it->len) {
    k++; items[byOff[k]].sense = it->sense; items[byOff[k]].slen = it->slen;
  }
  nextIt = k + 1;
  curHave = 0;
}
static void metaCopy(const u8 *p, size_t n, u64 at) {   // the info and short entries, when the stream passes them
  if (infoLen && at < (u64)infoOff + infoLen && at + n > infoOff) {
    u64 a = at > infoOff ? at : infoOff, b = at + n < (u64)infoOff + infoLen ? at + n : (u64)infoOff + infoLen;
    if (!metaInfo) metaInfo = calloc(1, infoLen + 1);
    if (metaInfo) memcpy(metaInfo + (a - infoOff), p + (a - at), b - a);
  }
  if (shortLen && at < (u64)shortOff + shortLen && at + n > shortOff) {
    u64 a = at > shortOff ? at : shortOff, b = at + n < (u64)shortOff + shortLen ? at + n : (u64)shortOff + shortLen;
    if (!metaShort) metaShort = calloc(1, shortLen + 1);
    if (metaShort) memcpy(metaShort + (a - shortOff), p + (a - at), b - a);
  }
}
static void dictSink(const u8 *p, size_t n) {
  u64 at = spos;
  metaCopy(p, n, at);
  spos += n;
  while (n && nextIt < nitems) {
    Item *it = &items[byOff[nextIt]];
    u64 here = spos - n;
    if (here + n <= it->off) return;                    // not there yet
    if (here < it->off) { size_t skip = it->off - here; p += skip; n -= skip; continue; }
    if (here > (u64)it->off + curHave) die("the index points back into the dictionary (overlapping entries)");
    {
      u32 want = it->len - curHave, k = n < want ? (u32)n : want;
      if (it->len > curCap) { curCap = it->len + 1024; cur = xrealloc(cur, curCap); }
      memcpy(cur + curHave, p, k); curHave += k; p += k; n -= k;
      if (curHave == it->len) entryDone();
    }
  }
  if (dictTotal && now() - tlast > 1) { tlast = now(); progress("read", (int)(spos * 80 / dictTotal)); }
}
static int cmpOff(const void *a, const void *b) {
  const Item *x = &items[*(const u32 *)a], *y = &items[*(const u32 *)b];
  if (x->off != y->off) return x->off < y->off ? -1 : 1;
  if (x->len != y->len) return x->len < y->len ? -1 : 1;
  return x->order < y->order ? -1 : x->order > y->order;
}
static int cmpKey(const void *a, const void *b) {
  const Item *x = a, *y = b;
  int c = strcmp(keys + x->key, keys + y->key);
  if (c) return c;
  return x->order < y->order ? -1 : x->order > y->order;
}

// ------------------------------------------------------------------------------------------------ writing the pack
static FILE *wopen(const char *name) {
  char p[700];
  FILE *f;
  snprintf(p, sizeof p, "%s/%s.tmp", outdir, name);
  if ((f = fopen(p, "wb")) == NULL) die("cannot write %s: %s", p, strerror(errno));
  return f;
}
static void wclose(FILE *f, const char *name) {
  char a[700], b[700];
  if (fflush(f) || ferror(f) || fclose(f)) die("cannot write %s (is the card full?)", name);
  snprintf(a, sizeof a, "%s/%s.tmp", outdir, name); snprintf(b, sizeof b, "%s/%s", outdir, name);
  if (rename(a, b)) die("cannot write %s: %s", b, strerror(errno));
}
static void put32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
// the headword shown for a key: a sense's headword that folds to it, else a form in brackets on its first line
// ("2L8" in "too late /.../ (2L8 /.../)"), else the key itself
static void displayFor(const Item *g, const char **sp, u32 n, const char *key, char *out, size_t max) {
  u32 i;
  char k2[DF_MAXKEY + 1];
  size_t kl = strlen(key);
  for (i = 0; i < n; i++) {   // first one written as the key is ("polish" before "Polish", "us" before "US")
    const char *s = sp[i] + 1, *t = memchr(s, '\t', g[i].slen);
    if (t && (size_t)(t - s) == kl && !memcmp(s, key, kl)) { snprintf(out, max, "%s", key); return; }
  }
  for (i = 0; i < n; i++) {
    const char *s = sp[i] + 1, *t = memchr(s, '\t', g[i].slen);
    if (t && dfFold(s, (int)(t - s), k2) && !strcmp(k2, key)) { snprintf(out, max, "%.*s", (int)(t - s), s); return; }
  }
  for (i = 0; i < n; i++) {
    const char *s = sp[i], *nl = memchr(s, '\n', g[i].slen), *q = s;
    while (q && nl && (q = memchr(q, '(', nl - q)) != NULL) {
      const char *e = ++q;
      while (e < nl && *e != ')' && *e != ',' && !(e[0] == ' ' && e + 1 < nl && e[1] == '/')) e++;
      if (dfFold(q, (int)(e - q), k2) && !strcmp(k2, key)) { snprintf(out, max, "%.*s", (int)(e - q), q); return; }
    }
  }
  snprintf(out, max, "%s", key);
}
static u32 nheads, nsenses, ncut;
static const char **sp; static u32 spcap;
static u64 entriesBytes;
static void writePack(const char *name, const char *workDir) {
  FILE *fi = wopen("index"), *fe = wopen("entries");
  u8 hdr[16], rec[16];
  u32 i, j, done = 0;
  char *r = NULL; size_t rcap = 0;
  u64 eoff = 0;
  memcpy(hdr, "KDI1", 4); put32(hdr + 4, 0); put32(hdr + 8, KEYPRE); put32(hdr + 12, 0);
  fwrite(hdr, 1, 16, fi);
  for (i = 0; i < nitems; i = j) {
    const char *key = keys + items[i].key;
    char disp[200], prevPron[200] = "";
    size_t rn = 0, kl = strlen(key), dl;
    u32 k, kept = 0, left = 0;
    #define ENSURE(n) do { if (rn + (n) + 32 > rcap) { rcap = rn + (n) + 32 + MAXREC; r = xrealloc(r, rcap); } } while (0)
    for (j = i + 1; j < nitems && !strcmp(keys + items[j].key, key); j++) continue;
    {   // the texts of the group, from the work file
      size_t tot = 0, at = 0;
      for (k = i; k < j; k++) tot += items[k].slen;
      if (tot > scap) { scap = tot + 65536; sbuf = xrealloc(sbuf, scap); }
      if (j - i > spcap) { spcap = j - i + 64; sp = xrealloc(sp, spcap * sizeof *sp); }
      for (k = i; k < j; k++) { sp[k - i] = aGetN(items[k].sense, items[k].slen, sbuf + at); at += items[k].slen; }
    }
    displayFor(items + i, sp, j - i, key, disp, sizeof disp);
    dl = strlen(disp);
    // the key's tail past the index's 12 bytes, then the headword shown when it is not the key itself
    ENSURE(kl + dl);
    if (kl > KEYPRE) { memcpy(r + rn, key + KEYPRE, kl - KEYPRE); rn += kl - KEYPRE; }
    r[rn++] = 0;
    if (strcmp(disp, key)) { memcpy(r + rn, disp, dl); rn += dl; }
    r[rn++] = '\n';
    for (k = i; k < j; k++) {
      const char *s, *e, *nl, *t1, *t2;
      u32 m;
      for (m = i; m < k; m++) if (items[m].sense == items[k].sense) break;
      if (m < k) continue;   // the same text twice under one key (the index names it twice): once
      if (kept && rn + items[k].slen > MAXREC) { left++; ncut++; continue; }
      s = sp[k - i]; e = s + items[k].slen;
      nl = memchr(s, '\n', e - s); if (!nl) nl = e;
      t1 = memchr(s + 1, '\t', nl - s - 1); t2 = t1 ? memchr(t1 + 1, '\t', nl - t1 - 1) : NULL;
      if (*s != '=' || !t1 || !t2) die("internal: a sense without its first line");
      ENSURE(items[k].slen + 4);
      // the first line again, shorter: the headword only where it is not the one shown, the pronunciation only where
      // it changes ("" the same as before, "-" none)
      r[rn++] = '=';
      if ((size_t)(t1 - s - 1) != dl || memcmp(s + 1, disp, dl)) { memcpy(r + rn, s + 1, t1 - s - 1); rn += t1 - s - 1; }
      r[rn++] = '\t';
      {
        size_t pl = t2 - t1 - 1;
        if (pl >= sizeof prevPron) pl = sizeof prevPron - 1;
        if (!kept) { memcpy(r + rn, t1 + 1, pl); rn += pl; }
        else if (strlen(prevPron) == pl && !memcmp(prevPron, t1 + 1, pl)) { }
        else if (!pl) r[rn++] = '-';
        else { memcpy(r + rn, t1 + 1, pl); rn += pl; }
        memcpy(prevPron, t1 + 1, pl); prevPron[pl] = 0;
      }
      r[rn++] = '\t';
      memcpy(r + rn, t2 + 1, e - t2 - 1); rn += e - t2 - 1;   // the rest of the first line and the other lines
      kept++; nsenses++;
    }
    #undef ENSURE
    if (left) rn += sprintf(r + rn, "M%u\n", left);
    r[rn++] = 0;
    if (eoff > 0xFFFFFFF0u) die("the dictionary is too big for one pack");
    memset(rec, 0, sizeof rec);
    memcpy(rec, key, kl < KEYPRE ? kl : KEYPRE);
    put32(rec + KEYPRE, (u32)eoff);
    fwrite(rec, 1, 16, fi);
    if (fwrite(r, 1, rn, fe) != rn) die("cannot write entries (is the card full?)");
    eoff += rn; nheads++;
    if (++done % 20000 == 0) progress("write", 85 + (int)((u64)i * 14 / nitems));
  }
  free(r);
  wclose(fe, "entries");
  put32(hdr + 4, nheads); put32(hdr + 12, (u32)eoff);
  if (fseek(fi, 0, SEEK_SET) || fwrite(hdr, 1, 16, fi) != 16) die("cannot write index");
  wclose(fi, "index");
  entriesBytes = eoff;
  {
    FILE *f = wopen("licence");
    if (metaInfo) fputs(metaInfo, f); else fputs("This dictionary came without its 00-database-info entry; see COPYING.\n", f);
    wclose(f, "licence");
  }
  {   // COPYING as it came, when it came
    char p[700], buf[65536];
    FILE *in, *out;
    size_t n;
    snprintf(p, sizeof p, "%s/COPYING", workDir);
    if ((in = fopen(p, "rb")) != NULL) {
      out = wopen("COPYING");
      while ((n = fread(buf, 1, sizeof buf, in)) > 0) if (fwrite(buf, 1, n, out) != n) die("cannot write COPYING");
      fclose(in);
      wclose(out, "COPYING");
    }
  }
  {   // info last: a pack with an info file is whole
    FILE *f = wopen("info");
    char sh[200] = "", ed[64] = "", lic[200] = "";
    const char *q;
    if (metaShort) { size_t n = strcspn(metaShort, "\n"); snprintf(sh, sizeof sh, "%.*s", (int)(n < 199 ? n : 199), metaShort); }
    if (metaInfo && (q = strstr(metaInfo, "Edition:")) != NULL) { q += 8; while (*q == ' ') q++; snprintf(ed, sizeof ed, "%.*s", (int)strcspn(q, "\n"), q); }
    if (metaInfo) {   // the licence in a few words, from the info entry
      int gpl3 = strstr(metaInfo, "GNU General Public License, version 3") || strstr(metaInfo, "GPLv3") || strstr(metaInfo, "GPL-3");
      int agpl = strstr(metaInfo, "Affero") != NULL;
      int gpl2 = strstr(metaInfo, "version 2") || strstr(metaInfo, "GPL-2") || strstr(metaInfo, "GPLv2");
      int ccbysa = strstr(metaInfo, "CC-BY-SA") || strstr(metaInfo, "Creative Commons");
      if (gpl3 && agpl) snprintf(lic, sizeof lic, "GPLv3 and AGPLv3");
      else if (gpl3) snprintf(lic, sizeof lic, "GPLv3");
      else if (gpl2) snprintf(lic, sizeof lic, "GPL");
      else if (ccbysa) snprintf(lic, sizeof lic, "CC BY-SA");
    }
    fprintf(f, "format 1\nname %s\n", name && *name ? name : *sh ? sh : "Dictionary");
    if (*sh) fprintf(f, "short %s\n", sh);
    if (*ed) fprintf(f, "edition %s\n", ed);
    fprintf(f, "licence %s\n", *lic ? lic : "see the licence file");
    fprintf(f, "headwords %u\nsenses %u\nentries %llu\n", nheads, nsenses, (unsigned long long)eoff);
    { time_t t = time(NULL); struct tm tm; gmtime_r(&t, &tm); fprintf(f, "built %04d-%02d-%02d\n", tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday); }
    wclose(f, "info");
  }
}

static int findIn(const char *dir, const char *suffix, char *out, size_t max) {
  DIR *d = opendir(dir);
  struct dirent *e;
  int n = 0;
  size_t sl = strlen(suffix);
  if (!d) die("cannot read %s: %s", dir, strerror(errno));
  while ((e = readdir(d)) != NULL) {
    size_t l = strlen(e->d_name);
    if (l > sl && !strcmp(e->d_name + l - sl, suffix) && e->d_name[0] != '.') { if (!n) snprintf(out, max, "%s/%s", dir, e->d_name); n++; }
  }
  closedir(d);
  return n;
}
static void cmdBuild(const char *work, const char *out, const char *name) {
  char ip[700], dp[700];
  const u8 *dz;
  size_t dzn;
  int plain = 0;
  double t0 = now();
  u32 i;
  if (findIn(work, ".index", ip, sizeof ip) != 1) die("the download should hold one .index file");
  if (findIn(work, ".dict.dz", dp, sizeof dp) != 1) { if (findIn(work, ".dict", dp, sizeof dp) != 1) die("the download should hold one .dict.dz file"); plain = 1; }
  snprintf(outdir, sizeof outdir, "%s", out);
  if (mkdir(outdir, 0755)) die("cannot make %s: %s", outdir, strerror(errno));
  outMade = 1;
  progress("read", 0);
  readIndex(ip);
  if (dropInput) unlink(ip);
  byOff = xmalloc((size_t)nitems * sizeof *byOff);
  for (i = 0; i < nitems; i++) byOff[i] = i;
  qsort(byOff, nitems, sizeof *byOff, cmpOff);
  snprintf(sfPath, sizeof sfPath, "%s/.senses", work);
  if ((sf = fopen(sfPath, "wb")) == NULL) die("cannot write %s: %s", sfPath, strerror(errno));
  if (plain) { dz = mapFile(dp, &dzn); dictTotal = dzn; dictSink(dz, dzn); munmap((void *)dz, dzn); }
  else {
    // the size of the text, for the percent: the last 4 bytes of a gzip member hold it (mod 4 GB)
    int fd = open(dp, O_RDONLY);
    u8 t[4];
    if (fd < 0) die("cannot read %s: %s", dp, strerror(errno));
    if (lseek(fd, -4, SEEK_END) >= 0 && read(fd, t, 4) == 4) dictTotal = t[0] | t[1] << 8 | t[2] << 16 | (u32)t[3] << 24;
    lseek(fd, 0, SEEK_SET);
    gunzip(NULL, 0, fd, dictSink);
    close(fd);
  }
  if (nextIt < nitems) die("the index points past the end of the dictionary");
  if (dropInput) unlink(dp);
  free(byOff); free(cur); cur = NULL;
  if (fflush(sf) || ferror(sf) || fclose(sf)) die("cannot write the work file (is the card full?)");
  sf = NULL;
  if ((sfd = open(sfPath, O_RDONLY)) < 0) die("cannot read the work file: %s", strerror(errno));
  progress("sort", 82);
  qsort(items, nitems, sizeof *items, cmpKey);
  progress("write", 85);
  writePack(name, work);
  close(sfd); sfd = -1;
  unlink(sfPath); sfPath[0] = 0;
  ok = 1;
  progress("done", 100);
  fprintf(stderr, "dictbuild: %u headwords, %u senses kept (%u left out of long entries), entries %llu bytes, %.1f s\n",
          nheads, nsenses, ncut, (unsigned long long)entriesBytes, now() - t0);
}

// ------------------------------------------------------------------------------------------------ looking up (tests)
// the same steps as the app: binary search on the index's 12-byte keys, the full key from the entry where they tie
static FILE *pi, *pe;
static u32 pn, pesize;
static void packOpen(const char *dir) {
  char p[700];
  u8 h[16];
  snprintf(p, sizeof p, "%s/index", dir);
  if ((pi = fopen(p, "rb")) == NULL || fread(h, 1, 16, pi) != 16 || memcmp(h, "KDI1", 4)) die("%s is not a pack", dir);
  pn = h[4] | h[5] << 8 | h[6] << 16 | (u32)h[7] << 24;
  pesize = h[12] | h[13] << 8 | h[14] << 16 | (u32)h[15] << 24;
  snprintf(p, sizeof p, "%s/entries", dir);
  if ((pe = fopen(p, "rb")) == NULL) die("%s has no entries", dir);
}
static u32 recAt(u32 i, char *pre) {
  u8 r[16];
  fseek(pi, 16 + (long)i * 16, SEEK_SET);
  if (fread(r, 1, 16, pi) != 16) die("index cut short");
  if (pre) { memcpy(pre, r, KEYPRE); pre[KEYPRE] = 0; }
  return r[KEYPRE] | r[KEYPRE + 1] << 8 | r[KEYPRE + 2] << 16 | (u32)r[KEYPRE + 3] << 24;
}
static void fullKey(u32 i, char *k) {   // the 12 bytes of the index, and the rest from the entry where they are full
  u32 o = recAt(i, k);
  if (strlen(k) < KEYPRE) return;
  fseek(pe, o, SEEK_SET);
  if (!fgets(k + KEYPRE, DF_MAXKEY + 2 - KEYPRE, pe)) k[KEYPRE] = 0;
  k[strnlen(k, DF_MAXKEY + 1)] = 0;
  { char *nl = strchr(k, '\n'); if (nl) *nl = 0; }
}
static int cmpAt(u32 i, const char *q) {   // the key at i against q
  char pre[KEYPRE + 1], full[DF_MAXKEY + 2];
  int c;
  recAt(i, pre);
  c = strncmp(pre, q, KEYPRE);
  if (c || strlen(q) < KEYPRE) return c;
  fullKey(i, full);
  return strcmp(full, q);
}
static u32 lowerBound(const char *q) { u32 lo = 0, hi = pn; while (lo < hi) { u32 m = (lo + hi) / 2; if (cmpAt(m, q) < 0) lo = m + 1; else hi = m; } return lo; }
static void printRec(u32 i) {
  u32 o = recAt(i, NULL), e = i + 1 < pn ? recAt(i + 1, NULL) : pesize;
  char *b = xmalloc(e - o + 1);
  fseek(pe, o, SEEK_SET);
  if (fread(b, 1, e - o, pe) != e - o) die("entries cut short");
  b[e - o] = 0;
  fputs(b + strlen(b) + 1, stdout);
  free(b);
}
static int cmdLook(const char *dir, const char *word) {
  char q[DF_MAXKEY + 1], k[DF_MAXKEY + 2];
  u32 i;
  packOpen(dir);
  dfFoldZ(word, q);
  i = lowerBound(q);
  if (i >= pn) return 1;
  fullKey(i, k);
  if (strcmp(k, q)) return 1;
  printRec(i);
  return 0;
}
static int cmdPrefix(const char *dir, const char *text, int show) {
  char q[DF_MAXKEY + 2], k[DF_MAXKEY + 2];
  u32 a, b, i;
  size_t n;
  packOpen(dir);
  n = (size_t)dfFoldZ(text, q);
  a = lowerBound(q);
  if (n) { q[n - 1]++; b = lowerBound(q); } else b = pn;
  printf("%u\n", b - a);
  for (i = a; i < b && (int)(i - a) < show; i++) { fullKey(i, k); printf("%s\n", k); }
  return 0;
}

// the decoders on their own, for the tests
static void outSink(const u8 *p, size_t n) { if (fwrite(p, 1, n, stdout) != n) die("cannot write"); }

static void on_signal(int s) { (void)s; cleanup(); _exit(1); }
int main(int argc, char **argv) {
  const char *name = NULL;
  int i;
  crcInit();
  signal(SIGTERM, on_signal); signal(SIGINT, on_signal); signal(SIGHUP, on_signal); signal(SIGPIPE, on_signal);
  if (argc >= 2 && !strcmp(argv[1], "unxz")) { unxz(outSink); fflush(stdout); return 0; }
  if (argc >= 2 && !strcmp(argv[1], "gunzip")) {
    u8 *b = NULL; size_t n = 0, cap = 0, r;
    for (;;) { if (n == cap) { cap = cap ? cap * 2 : 1 << 20; b = xrealloc(b, cap); } if (!(r = fread(b + n, 1, cap - n, stdin))) break; n += r; }
    gunzip(b, n, -1, outSink); fflush(stdout); return 0;
  }
  if (argc == 3 && !strcmp(argv[1], "unpack")) return cmdUnpack(argv[2], NULL);
  if (argc == 5 && !strcmp(argv[1], "unpack") && !strcmp(argv[3], "--sha512")) return cmdUnpack(argv[2], argv[4]);
  if (argc >= 4 && !strcmp(argv[1], "build")) {
    for (i = 4; i < argc; i++) {
      if (i + 1 < argc && !strcmp(argv[i], "--name")) name = argv[++i];
      else if (i + 1 < argc && !strcmp(argv[i], "--progress")) snprintf(progPath, sizeof progPath, "%s", argv[++i]);
      else if (!strcmp(argv[i], "--drop-input")) dropInput = 1;
      else die("unknown option %s", argv[i]);
    }
    cmdBuild(argv[2], argv[3], name);
    return 0;
  }
  if (argc == 4 && !strcmp(argv[1], "look")) return cmdLook(argv[2], argv[3]);
  if ((argc == 4 || argc == 5) && !strcmp(argv[1], "prefix")) return cmdPrefix(argv[2], argv[3], argc == 5 ? atoi(argv[4]) : 10);
  fputs("usage: dictbuild unpack WORKDIR [--sha512 HEX] < dictionary.tar.xz\n"
        "       dictbuild build WORKDIR OUTDIR [--name NAME] [--progress FILE] [--drop-input]\n"
        "       dictbuild look PACKDIR WORD | prefix PACKDIR TEXT [N] | unxz | gunzip\n", stderr);
  return 2;
}
