// SBC encoder for A2DP, written from the A2DP specification (appendix B): 44.1 kHz stereo, 8 subbands,
// 16 blocks, joint stereo, loudness allocation. One frame takes 128 stereo samples.
#include <math.h>
#include <stdint.h>
#include <string.h>

#define SBC_SAMPLES 128

static const float sbc_proto[80] = {
  0.00000000e+00f, 1.56575398e-04f, 3.43256425e-04f, 5.54620202e-04f, 8.23919506e-04f, 1.13992507e-03f, 1.47640169e-03f, 1.78371725e-03f,
  2.01182542e-03f, 2.10371989e-03f, 1.99454554e-03f, 1.61656283e-03f, 9.02154502e-04f, -1.78805361e-04f, -1.64973098e-03f, -3.49717454e-03f,
  5.65949473e-03f, 8.02941163e-03f, 1.04584443e-02f, 1.27472335e-02f, 1.46525263e-02f, 1.59045603e-02f, 1.62208471e-02f, 1.53184106e-02f,
  1.29371806e-02f, 8.85757540e-03f, 2.92408442e-03f, -4.91578024e-03f, -1.46404076e-02f, -2.61098752e-02f, -3.90751381e-02f, -5.31873032e-02f,
  6.79989431e-02f, 8.29847578e-02f, 9.75753918e-02f, 1.11196689e-01f, 1.23264548e-01f, 1.33264415e-01f, 1.40753505e-01f, 1.45389847e-01f,
  1.46955068e-01f, 1.45389847e-01f, 1.40753505e-01f, 1.33264415e-01f, 1.23264548e-01f, 1.11196689e-01f, 9.75753918e-02f, 8.29847578e-02f,
  -6.79989431e-02f, -5.31873032e-02f, -3.90751381e-02f, -2.61098752e-02f, -1.46404076e-02f, -4.91578024e-03f, 2.92408442e-03f, 8.85757540e-03f,
  1.29371806e-02f, 1.53184106e-02f, 1.62208471e-02f, 1.59045603e-02f, 1.46525263e-02f, 1.27472335e-02f, 1.04584443e-02f, 8.02941163e-03f,
  -5.65949473e-03f, -3.49717454e-03f, -1.64973098e-03f, -1.78805361e-04f, 9.02154502e-04f, 1.61656283e-03f, 1.99454554e-03f, 2.10371989e-03f,
  2.01182542e-03f, 1.78371725e-03f, 1.47640169e-03f, 1.13992507e-03f, 8.23919506e-04f, 5.54620202e-04f, 3.43256425e-04f, 1.56575398e-04f };

typedef struct { float x[2][80]; float m[8][16]; int bitpool, ready; } sbc_t;

static void sbc_init(sbc_t *s, int bitpool) {
  memset(s, 0, sizeof(*s));
  s->bitpool = bitpool;
  for (int k = 0; k < 8; k++) for (int i = 0; i < 16; i++) s->m[k][i] = cosf((k + 0.5f) * (i - 4) * (float)M_PI / 8);
}

static int sbc_frame_length(int bitpool) { return 4 + 8 + (8 + 16 * bitpool + 7) / 8; }

typedef struct { uint8_t *p; int bit; } sbc_bits_t;
static void sbc_put(sbc_bits_t *w, unsigned v, int n) {
  for (int i = n - 1; i >= 0; i--, w->bit++) if (v >> i & 1) w->p[w->bit >> 3] |= 0x80 >> (w->bit & 7);
}
static uint8_t sbc_crc(uint8_t crc, const uint8_t *p, int bits) {   // x^8+x^4+x^3+x^2+1
  for (int i = 0; i < bits; i++) {
    int b = (p[i >> 3] >> (7 - (i & 7))) & 1;
    crc = (uint8_t)((crc << 1) ^ (((crc >> 7) ^ b) ? 0x1d : 0));
  }
  return crc;
}
static int sbc_scale(float max) {
  int s = 0;
  while (s < 15 && max >= (float)(2 << s)) s++;
  return s;
}

static void sbc_allocate(int bitpool, int scf[2][8], int bits[2][8]) {
  static const int offset[8] = { -4, 0, 0, 0, 0, 0, 1, 2 };
  int need[2][8], max = 0, count = 0, slice = 0, bitslice, ch, sb;
  for (ch = 0; ch < 2; ch++) for (sb = 0; sb < 8; sb++) {
    int l = scf[ch][sb] - offset[sb];
    need[ch][sb] = !scf[ch][sb] ? -5 : l > 0 ? l / 2 : l;
    if (need[ch][sb] > max) max = need[ch][sb];
  }
  bitslice = max + 1;
  do {
    bitslice--;
    count += slice;
    slice = 0;
    for (ch = 0; ch < 2; ch++) for (sb = 0; sb < 8; sb++) {
      if (need[ch][sb] > bitslice + 1 && need[ch][sb] < bitslice + 16) slice++;
      else if (need[ch][sb] == bitslice + 1) slice += 2;
    }
  } while (count + slice < bitpool);
  if (count + slice == bitpool) { count += slice; bitslice--; }
  for (ch = 0; ch < 2; ch++) for (sb = 0; sb < 8; sb++) {
    int b = need[ch][sb] - bitslice;
    bits[ch][sb] = b < 2 ? 0 : b > 16 ? 16 : b;
  }
  for (ch = 0, sb = 0; count < bitpool && sb < 8; ) {
    if (bits[ch][sb] >= 2 && bits[ch][sb] < 16) { bits[ch][sb]++; count++; }
    else if (need[ch][sb] == bitslice + 1 && bitpool > count + 1) { bits[ch][sb] = 2; count += 2; }
    if (ch) { ch = 0; sb++; } else ch = 1;
  }
  for (ch = 0, sb = 0; count < bitpool && sb < 8; ) {
    if (bits[ch][sb] < 16) { bits[ch][sb]++; count++; }
    if (ch) { ch = 0; sb++; } else ch = 1;
  }
}

// pcm: SBC_SAMPLES pairs of left and right. out: sbc_frame_length(bitpool) bytes. Returns that length.
static int sbc_encode(sbc_t *s, const int16_t *pcm, uint8_t *out) {
  float v[16][2][8], max;
  int scf[2][8], bits[2][8], joint = 0, len = sbc_frame_length(s->bitpool), blk, ch, sb, i;
  for (blk = 0; blk < 16; blk++) for (ch = 0; ch < 2; ch++) {
    float *x = s->x[ch], y[16];
    memmove(x + 8, x, 72 * sizeof(float));
    for (i = 0; i < 8; i++) x[7 - i] = pcm[(blk * 8 + i) * 2 + ch];
    for (i = 0; i < 16; i++) y[i] = sbc_proto[i] * x[i] + sbc_proto[i + 16] * x[i + 16] + sbc_proto[i + 32] * x[i + 32] +
                                    sbc_proto[i + 48] * x[i + 48] + sbc_proto[i + 64] * x[i + 64];
    for (sb = 0; sb < 8; sb++) {
      float t = 0;
      for (i = 0; i < 16; i++) t += s->m[sb][i] * y[i];
      v[blk][ch][sb] = t;
    }
  }
  for (ch = 0; ch < 2; ch++) for (sb = 0; sb < 8; sb++) {
    for (max = 0, blk = 0; blk < 16; blk++) if (fabsf(v[blk][ch][sb]) > max) max = fabsf(v[blk][ch][sb]);
    scf[ch][sb] = sbc_scale(max);
  }
  for (sb = 0; sb < 7; sb++) {   // the last subband is never joined
    float mm = 0, ms = 0;
    for (blk = 0; blk < 16; blk++) {
      float m = fabsf(v[blk][0][sb] + v[blk][1][sb]) / 2, d = fabsf(v[blk][0][sb] - v[blk][1][sb]) / 2;
      if (m > mm) mm = m;
      if (d > ms) ms = d;
    }
    int a = sbc_scale(mm), b = sbc_scale(ms);
    if (a + b < scf[0][sb] + scf[1][sb]) {
      joint |= 1 << (7 - sb);
      scf[0][sb] = a; scf[1][sb] = b;
      for (blk = 0; blk < 16; blk++) {
        float l = v[blk][0][sb], r = v[blk][1][sb];
        v[blk][0][sb] = (l + r) / 2;
        v[blk][1][sb] = (l - r) / 2;
      }
    }
  }
  sbc_allocate(s->bitpool, scf, bits);
  memset(out, 0, len);
  out[0] = 0x9c;
  out[1] = 0xbd;   // 44.1 kHz, 16 blocks, joint stereo, loudness, 8 subbands
  out[2] = s->bitpool;
  sbc_bits_t w = { out + 4, 0 };
  sbc_put(&w, joint, 8);
  for (ch = 0; ch < 2; ch++) for (sb = 0; sb < 8; sb++) sbc_put(&w, scf[ch][sb], 4);
  out[3] = sbc_crc(sbc_crc(0x0f, out + 1, 16), out + 4, w.bit);
  for (blk = 0; blk < 16; blk++) for (ch = 0; ch < 2; ch++) for (sb = 0; sb < 8; sb++) {
    if (!bits[ch][sb]) continue;
    int levels = (1 << bits[ch][sb]) - 1;
    int q = (int)((v[blk][ch][sb] / (float)(2 << scf[ch][sb]) + 1.0f) * levels / 2);
    sbc_put(&w, q < 0 ? 0 : q >= levels ? levels - 1 : q, bits[ch][sb]);
  }
  return len;
}
