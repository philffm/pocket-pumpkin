// The answer Xiaomi's earbuds expect to their 16-byte challenge (it is SAFER+ E21 with a fixed address). Ported from
// python/xiaomi_auth.py of github.com/creeperkafasi/redmi-buds-linux, whose licence is kept here:
//
// MIT License. Copyright (c) 2026 Deniz Tunç
// Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated
// documentation files (the "Software"), to deal in the Software without restriction, including without limitation the
// rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to
// permit persons to whom the Software is furnished to do so, subject to the following conditions: The above copyright
// notice and this permission notice shall be included in all copies or substantial portions of the Software.
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE
// WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE AUTHORS
// OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR
// OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

static int xm_pow45(int e) {   // 45^e mod 257
  int v = 1;
  while (e--) v = v * 45 % 257;
  return v;
}
static uint8_t xm_rol(uint8_t b) { return b << 3 | b >> 5; }

static void xm_auth(const uint8_t challenge[16], uint8_t out[16]) {
  static const uint8_t fixed[16] = { 0x11, 0x22, 0x33, 0x33, 0x22, 0x11, 0x11, 0x22, 0x33, 0x33, 0x22, 0x11, 0x11, 0x22, 0x33, 0x33 };
  uint8_t exp[256], lg[256], key[272], w[17], t[16];
  for (int i = 0, v = 1; i < 256; i++, v = v * 45 % 257) { exp[i] = v; lg[v & 0xff] = i; }

  // the round keys
  memcpy(key, challenge, 16);
  key[15] ^= 0x06;
  memcpy(w, key, 16);
  w[16] = 0;
  for (int i = 0; i < 16; i++) w[16] ^= w[i];
  for (int r = 0; r < 16; r++) {
    for (int j = 0; j < 17; j++) w[j] = xm_rol(w[j]);
    for (int j = 0; j < 16; j++) key[16 + 16 * r + j] = xm_pow45(xm_pow45(17 * (r + 2) + j + 1)) + w[(r + 1 + j) % 17];
  }

#define XOR_HERE(i) (0x9999 >> (i) & 1)   // which bytes are XORed, the others are added
  uint8_t s[16];
  memcpy(s, fixed, 16);
  for (int rnd = 0; rnd < 8; rnd++) {
    const uint8_t *k = key + 32 * rnd;
    for (int i = 0; i < 16; i++) {
      if (rnd == 2) s[i] = XOR_HERE(i) ? s[i] ^ fixed[i] : s[i] + fixed[i];
      s[i] = XOR_HERE(i) ? s[i] ^ k[i] : s[i] + k[i];
      s[i] = XOR_HERE(i) ? exp[s[i]] : lg[s[i]];
      s[i] = XOR_HERE(i) ? s[i] + k[16 + i] : s[i] ^ k[16 + i];
    }
    // the linear layer: pairs (2a + b, a + b), shuffled, four times
    static const uint8_t next[16] = { 8, 11, 12, 15, 2, 1, 6, 5, 10, 9, 14, 13, 0, 7, 4, 3 };
    for (int layer = 0; layer < 4; layer++) {
      for (int i = 0; i < 16; i += 2) { t[i] = 2 * s[i] + s[i + 1]; t[i + 1] = s[i] + s[i + 1]; }
      if (layer < 3) for (int i = 0; i < 16; i++) s[i] = t[next[i]];
      else memcpy(s, t, 16);
    }
  }
  for (int i = 0; i < 16; i++) out[i] = XOR_HERE(i) ? s[i] ^ key[256 + i] : s[i] + key[256 + i];
#undef XOR_HERE
}
