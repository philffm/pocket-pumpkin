// The sharp pixels of the one-row dock (dockgen/onegen.py), for libkindle and libkindlesim. Included after nib() and dockRef().
// Which picture each of the eight keys holds (plain or ringed, keyboard or pad) is found by comparing its columns of the
// strip with the small art; a key that matches none (something drawn over it) stays as the stretched strip.
#include "one_img.h"
#include "one_hi.h"
#include "one_hi2.h"   // the Paperwhite 2024
#include "one_hi3.h"   // Resolution Sharp on the first panel
#include "one_hi4.h"   // the same on its side
#include "one_hi5.h"   // Retro on its side
typedef struct { int w, h; const unsigned char *key[8]; } one_t;
static void one_look(one_t *o, const uint16_t *rows, int sw, int scale) {   // rows: the strip's last ONE_H rows; scale: panel px per strip row * 1024
  const unsigned char *const (*tab)[2] = NULL;
  int k, on, pad, x, y;
  o->w = 0;
  {   // the art made for this width and this height; none (another resolution): the stretched strip stays
    int h = (ONE_H * scale) / 1024;
    if (abs(sw - ONE_HI_W) <= 8 && abs(h - ONE_HI_H) <= 2) { o->w = ONE_HI_W; o->h = ONE_HI_H; tab = one_hi_tab; }
    else if (abs(sw - ONE_HI3_W) <= 8 && abs(h - ONE_HI3_H) <= 2) { o->w = ONE_HI3_W; o->h = ONE_HI3_H; tab = one_hi3_tab; }
    else if (abs(sw - ONE_HI4_W) <= 8 && abs(h - ONE_HI4_H) <= 2) { o->w = ONE_HI4_W; o->h = ONE_HI4_H; tab = one_hi4_tab; }
    else if (abs(sw - ONE_HI5_W) <= 8 && abs(h - ONE_HI5_H) <= 2) { o->w = ONE_HI5_W; o->h = ONE_HI5_H; tab = one_hi5_tab; }
    else if (abs(sw - ONE_HI2_W) <= 8 && abs(h - ONE_HI2_H) <= 2) { o->w = ONE_HI2_W; o->h = ONE_HI2_H; tab = one_hi2_tab; }
  }
  if (!tab) return;
  for (k = 0; k < 8; k++) {
    int bestd = (one_edge[k + 1] - one_edge[k]) * ONE_H / 8;
    o->key[k] = NULL;
    for (on = 0; on < 2; on++) for (pad = 0; pad < 2; pad++) {
      int d = 0;
      for (y = 0; y < ONE_H && d < bestd; y++) for (x = one_edge[k]; x < one_edge[k + 1]; x++)
        if (gray565(rows[y * ONE_W + x]) != dockRef(nib(one_tab[on][pad], y * ONE_W + x))) d++;
      if (d < bestd) { bestd = d; o->key[k] = tab[on][pad]; }
    }
  }
}
static inline int one_pixel(const one_t *o, int c, int row) {   // the sharp level at a panel column and a row of the dock, -1: none
  int k;
  if (c >= o->w || row < 0 || row >= o->h) return -1;
  for (k = 0; k < 7 && c * ONE_W >= one_edge[k + 1] * o->w; k++);
  return o->key[k] ? nib(o->key[k], row * o->w + c) : -1;
}
