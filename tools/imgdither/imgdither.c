// imgdither: a picture of a book (JPEG, PNG, GIF, BMP ...) made small, gray and dithered for the Reader.
//   imgdither IN OUT MAXW MAXH [1|4]
// Fits the picture into MAXW x MAXH (never enlarged), averages it down (box filter), stretches the contrast a little
// (so a flat scan uses the whole range), then dithers: 1 = black and white by error diffusion (Floyd-Steinberg),
// 4 = 16 grays. OUT is "KIM1", width and height (16 bit, big endian), bits per pixel and a zero byte, then the rows
// as a Palm bitmap wants them (most significant bit first, 1 = black in 1 bit, 0 = white in 4 bits, a row padded to
// an even number of bytes). Prints "WIDTH HEIGHT" on success; exit 1: not a picture, 2: too big to try, 3: other error.
// No math library is needed. Plain C99.
#include <string.h>
#include <stdlib.h>
#define sys_memset memset   // the copy of stb_image in PumpkinOS calls these
#define sys_memcpy memcpy
#define sys_abs abs
#define STB_IMAGE_IMPLEMENTATION
#define STBI_NO_THREAD_LOCALS   // no thread-local variables: the Kindle's libc is old
#define STBI_NO_LINEAR
#define STBI_NO_HDR
#define STBI_NO_STDIO
#define STBI_ONLY_JPEG
#define STBI_ONLY_PNG
#define STBI_ONLY_GIF
#define STBI_ONLY_BMP
#include "stb_image.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define MAXPIX (24L * 1000 * 1000)   // more than this is not tried (memory)

static unsigned char *slurp(const char *path, long *n) {
  FILE *f = fopen(path, "rb");
  unsigned char *b;
  long len;
  if (!f) return NULL;
  fseek(f, 0, SEEK_END); len = ftell(f); fseek(f, 0, SEEK_SET);
  if (len <= 0 || len > 40L * 1000 * 1000 || !(b = malloc(len))) { fclose(f); return NULL; }
  if (fread(b, 1, len, f) != (size_t)len) { free(b); fclose(f); return NULL; }
  fclose(f); *n = len;
  return b;
}

int main(int argc, char **argv) {
  long n = 0, x, y, i;
  int w, h, comp, maxw, maxh, bits, ow, oh, rowb;
  unsigned char *raw, *pix;
  float *g, *err;
  float lo = 0, hi = 255;
  long hist[256];
  FILE *out;
  if (argc < 5) { fprintf(stderr, "usage: imgdither IN OUT MAXW MAXH [1|4]\n"); return 3; }
  maxw = atoi(argv[3]); maxh = atoi(argv[4]); bits = argc > 5 && atoi(argv[5]) == 4 ? 4 : 1;
  if (maxw < 8 || maxh < 8) return 3;
  if (!(raw = slurp(argv[1], &n))) return 3;
  if (!stbi_info_from_memory(raw, (int)n, &w, &h, &comp)) { free(raw); return 1; }
  if ((long)w * h > MAXPIX) { free(raw); return 2; }
  pix = stbi_load_from_memory(raw, (int)n, &w, &h, &comp, 2);   // gray and alpha
  free(raw);
  if (!pix) return 1;
  // the size: fit, never enlarge
  ow = w; oh = h;
  if (ow > maxw) { oh = (int)((long)oh * maxw / ow); ow = maxw; }
  if (oh > maxh) { ow = (int)((long)ow * maxh / oh); oh = maxh; }
  if (ow < 1) ow = 1;
  if (oh < 1) oh = 1;
  if (!(g = malloc(sizeof(float) * ow * oh)) || !(err = calloc(ow + 2, sizeof(float) * 2))) { stbi_image_free(pix); return 3; }
  // box filter: every output pixel is the mean of the source pixels it covers; transparent parts count as white
  for (y = 0; y < oh; y++) {
    long y0 = y * h / oh, y1 = (y + 1) * h / oh;
    if (y1 <= y0) y1 = y0 + 1;
    for (x = 0; x < ow; x++) {
      long x0 = x * w / ow, x1 = (x + 1) * w / ow, xx, yy, c = 0;
      float s = 0;
      if (x1 <= x0) x1 = x0 + 1;
      for (yy = y0; yy < y1; yy++) for (xx = x0; xx < x1; xx++) {
        const unsigned char *p = pix + 2 * ((long)yy * w + xx);
        s += (p[0] * p[1] + 255 * (255 - p[1])) / 255.0f; c++;
      }
      g[y * ow + x] = s / c;
    }
  }
  stbi_image_free(pix);
  // contrast: the 1st and 99th percentile become black and white (not for a nearly flat picture)
  memset(hist, 0, sizeof(hist));
  for (i = 0; i < (long)ow * oh; i++) hist[(int)g[i]]++;
  { long acc = 0, tot = (long)ow * oh; int v;
    for (v = 0; v < 256; v++) { acc += hist[v]; if (acc * 100 >= tot) { lo = (float)v; break; } }
    acc = 0;
    for (v = 255; v >= 0; v--) { acc += hist[v]; if (acc * 100 >= tot) { hi = (float)v; break; } } }
  if (hi - lo < 40) { lo = 0; hi = 255; }
  rowb = bits == 1 ? ((ow + 15) / 16) * 2 : ((ow + 3) / 4) * 2;
  if (!(out = fopen(argv[2], "wb"))) { free(g); free(err); return 3; }
  fputc('K', out); fputc('I', out); fputc('M', out); fputc('1', out);
  fputc(ow >> 8, out); fputc(ow & 255, out); fputc(oh >> 8, out); fputc(oh & 255, out); fputc(bits, out); fputc(0, out);
  {
    float *cur = err, *nxt = err + (ow + 2);   // the error carried to this row and the next
    unsigned char *row = calloc(1, rowb);
    for (y = 0; y < oh; y++) {
      int ltr = (y & 1) == 0;
      memset(row, 0, rowb);
      for (i = 0; i < ow; i++) {
        long xi = ltr ? i : ow - 1 - i;
        float v = (g[y * ow + xi] - lo) * 255.0f / (hi - lo) + cur[xi + 1], q;
        int level;
        if (v < 0) v = 0; if (v > 255) v = 255;
        if (bits == 1) { level = v >= 128; q = level ? 255.0f : 0.0f; }
        else { level = (int)(v * 15.0f / 255.0f + 0.5f); q = level * 255.0f / 15.0f; }
        {
          float e = v - q;
          int dir = ltr ? 1 : -1;
          cur[xi + 1 + dir] += e * 7.0f / 16; nxt[xi + 1 - dir] += e * 3.0f / 16; nxt[xi + 1] += e * 5.0f / 16; nxt[xi + 1 + dir] += e * 1.0f / 16;
        }
        if (bits == 1) { if (!level) row[xi >> 3] |= 0x80 >> (xi & 7); }          // 1 = black
        else { int pv = 15 - level; row[xi >> 1] |= (xi & 1) ? pv : pv << 4; }    // 0 = white, 15 = black
      }
      fwrite(row, 1, rowb, out);
      { float *t = cur; cur = nxt; nxt = t; memset(nxt, 0, sizeof(float) * (ow + 2)); }
    }
    free(row);
  }
  fclose(out); free(g); free(err);
  printf("%d %d\n", ow, oh);
  return 0;
}
