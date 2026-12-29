// The sharp pixels of the one-row dock (dockgen/onegen.py), for libkindle and libkindlesim. Included after nib() and dockRef().
// Which picture each of the eight keys holds (plain or ringed, keyboard or pad) is found by comparing its columns of the
// strip with the small art; a key that matches none (something drawn over it) stays as the stretched strip.
#include "one_img.h"
#include "one_icons.h"
// The dock is drawn here at the panel's own size (any device, upright or turned), with the shapes of dockgen/onegen.py:
// each pixel is 4 x 4 samples. The pictures keep their shape: their size follows the dock's height, the keys' places
// follow its width.
#define ONE_MAXW 2560
#define ONE_MAXH 256
typedef struct { float x0, y0, x1, y1, r; } one_box_t;
static inline int one_in(const one_box_t *b, float x, float y) {   // inside a box with round corners
  float dx = 0, dy = 0;
  if (x < b->x0 || x >= b->x1 || y < b->y0 || y >= b->y1) return 0;
  if (x < b->x0 + b->r) dx = b->x0 + b->r - x; else if (x > b->x1 - b->r) dx = x - (b->x1 - b->r);
  if (y < b->y0 + b->r) dy = b->y0 + b->r - y; else if (y > b->y1 - b->r) dy = y - (b->y1 - b->r);
  return dx * dx + dy * dy <= b->r * b->r;
}
// a box's black rim, width wide; fill >= 0 also paints the inside. s: the samples (4 per pixel each way)
static void one_rim(unsigned char *s, int sw, int sh, float x0, float y0, float x1, float y1, float r, float width, int fill) {
  one_box_t o = { x0 * 4, y0 * 4, x1 * 4, y1 * 4, r * 4 }, in = { (x0 + width) * 4, (y0 + width) * 4, (x1 - width) * 4, (y1 - width) * 4, r > width ? (r - width) * 4 : 0 };
  int x, y;
  for (y = o.y0 < 0 ? 0 : (int)o.y0; y < sh && y < o.y1; y++)
    for (x = o.x0 < 0 ? 0 : (int)o.x0; x < sw && x < o.x1; x++) {
      float px = x + 0.5f, py = y + 0.5f;
      if (!one_in(&o, px, py)) continue;
      if (!one_in(&in, px, py)) s[y * sw + x] = 0; else if (fill >= 0) s[y * sw + x] = (unsigned char)fill;
    }
}
static void one_tri(unsigned char *s, int sw, int sh, float cx, float cy, float aw, float ah, int up) {
  int x, y;
  for (y = (int)((cy - ah) * 4); y <= (int)((cy + ah) * 4) && y < sh; y++) {
    float t = ((y + 0.5f) / 4 - (cy - ah)) / (2 * ah);   // 0 at the top, 1 at the bottom
    float half;
    if (y < 0 || t < 0 || t > 1) continue;
    half = aw * (up ? t : 1 - t);
    for (x = (int)((cx - half) * 4); x < (int)((cx + half) * 4) && x < sw; x++) if (x >= 0) s[y * sw + x] = 0;
  }
}
static void one_stamp(unsigned char *s, int sw, int sh, const one_icon_t *ic, float cx, float cy, float k) {   // k: panel px per icon px
  int w = (int)(ic->w * k * 4 + 0.5f), h = (int)(ic->h * k * 4 + 0.5f), x, y;
  int x0 = (int)(cx * 4 + 0.5f) - w / 2, y0 = (int)(cy * 4 + 0.5f) - h / 2;
  for (y = 0; y < h; y++) for (x = 0; x < w; x++) {
    float u = (x + 0.5f) * ic->w / w - 0.5f, v = (y + 0.5f) * ic->h / h - 0.5f, fu, fv, g;
    int u0, v0, u1, v1;
    if (x0 + x < 0 || x0 + x >= sw || y0 + y < 0 || y0 + y >= sh) continue;
    if (u < 0) u = 0;
    if (v < 0) v = 0;
    u0 = (int)u; v0 = (int)v; u1 = u0 + 1 < ic->w ? u0 + 1 : u0; v1 = v0 + 1 < ic->h ? v0 + 1 : v0; fu = u - u0; fv = v - v0;
    g = (ic->px[v0 * ic->w + u0] * (1 - fu) + ic->px[v0 * ic->w + u1] * fu) * (1 - fv) + (ic->px[v1 * ic->w + u0] * (1 - fu) + ic->px[v1 * ic->w + u1] * fu) * fv;
    if (g < 0xE0) s[(y0 + y) * sw + x0 + x] = (unsigned char)g;
  }
}
// the whole bar with every key ringed (on) or not, and the keyboard or the pad key: 16 gray levels, one byte a pixel
static void one_draw(unsigned char *out, int hw, int hh, int on, int pad) {
  static const short cxs[8] = { 58, 170, 282, 442, 634, 808, 912, 1014 };   // the keys' middles on a 1072 px wide dock
  static unsigned char s[(ONE_MAXH * 4) * (256 * 4)];   // one slice of the bar at a time, 256 px wide
  float sc = hw / 1072.0f, ks = hh / 107.0f, cy = hh / 2.0f + 2 * ks;
  int tile;
  for (tile = 0; tile < hw; tile += 256) {
    int tw = hw - tile < 256 ? hw - tile : 256, sw = tw * 4, sh = hh * 4, i, x, y;
    for (y = 0; y < sh; y++) for (x = 0; x < sw; x++) s[y * sw + x] = y < (int)(4 * ks + 0.5f) * 4 ? 0 : 0xEE;
    for (i = 0; i < 8; i++) {
      float c = cxs[i] * sc - tile;
      if (i == 3 || i == 4) {   // page keys: stadiums with a black rim, a heavier one while held
        float w = 168 * (sc < ks ? sc : ks), h = 78 * ks;
        one_rim(s, sw, sh, c - w / 2, cy - h / 2, c + w / 2, cy + h / 2, h / 2, (on ? 11 : 5) * ks, 255);
        one_tri(s, sw, sh, c, cy, 19 * ks, 12 * ks, i == 3);
      } else if (i == 5) {      // the apps: four squares
        float a = 22 * ks, g = 3 * ks, z = 19 * ks, dx[2], dy[2];
        int m, n;
        dx[0] = dy[0] = -a; dx[1] = dy[1] = g;
        for (m = 0; m < 2; m++) for (n = 0; n < 2; n++) one_rim(s, sw, sh, c + dx[m], cy + dy[n], c + dx[m] + z, cy + dy[n] + z, 5 * ks, 5 * ks, -1);
      } else {
        const one_icon_t *ic = &one_icons[i < 3 ? i : i == 6 ? 3 : pad ? 5 : 4];
        one_stamp(s, sw, sh, ic, c, cy, 1.15f * ks);
      }
      if (on) {   // open or pressed: a ring round the key, never wider than the key's cell
        float x0 = one_edge[i] * hw / (float)ONE_W + 6 * sc - tile, x1 = one_edge[i + 1] * hw / (float)ONE_W - 6 * sc - tile;
        float half = (i == 3 || i == 4 ? 96 : 57) * ks;
        if (x0 < c - half) x0 = c - half;
        if (x1 > c + half) x1 = c + half;
        one_rim(s, sw, sh, x0, 10 * ks, x1, hh - 6 * ks, 10 * ks, 6 * ks, -1);
      }
    }
    for (y = 0; y < hh; y++) for (x = 0; x < tw; x++) {
      int sum = 0, m, n;
      for (m = 0; m < 4; m++) for (n = 0; n < 4; n++) sum += s[(y * 4 + m) * sw + x * 4 + n];
      out[y * hw + tile + x] = (unsigned char)((((sum + 8) / 16) * 15 + 127) / 255);
    }
  }
}
typedef struct { int w, h; const unsigned char *key[8]; } one_t;
static void one_look(one_t *o, const uint16_t *rows, int sw, int scale) {   // rows: the strip's last ONE_H rows; scale: panel px per strip row * 1024
  static unsigned char art[2][2][ONE_MAXW * ONE_MAXH];   // drawn when first needed; memory not touched costs nothing
  static int artW, artH;
  static char have[2][2];
  int k, on, pad, x, y, h = (ONE_H * scale + 1023) / 1024;
  o->w = 0;
  if (sw < ONE_W || sw > ONE_MAXW || h < ONE_H / 2 || h > ONE_MAXH) return;   // the stretched strip stays
  if (sw != artW || h != artH) { artW = sw; artH = h; have[0][0] = have[0][1] = have[1][0] = have[1][1] = 0; }
  o->w = sw; o->h = h;
  for (k = 0; k < 8; k++) {
    int bestd = (one_edge[k + 1] - one_edge[k]) * ONE_H / 8, bon = -1, bpad = 0;
    o->key[k] = NULL;
    for (on = 0; on < 2; on++) for (pad = 0; pad < 2; pad++) {
      int d = 0;
      for (y = 0; y < ONE_H && d < bestd; y++) for (x = one_edge[k]; x < one_edge[k + 1]; x++)
        if (gray565(rows[y * ONE_W + x]) != dockRef(nib(one_tab[on][pad], y * ONE_W + x))) d++;
      if (d < bestd) { bestd = d; bon = on; bpad = pad; }
    }
    if (bon < 0) continue;
    if (!have[bon][bpad]) { one_draw(art[bon][bpad], sw, h, bon, bpad); have[bon][bpad] = 1; }
    o->key[k] = art[bon][bpad];
  }
}
static inline int one_pixel(const one_t *o, int c, int row) {   // the sharp level at a panel column and a row of the dock, -1: none
  int k;
  if (c >= o->w || row < 0 || row >= o->h) return -1;
  for (k = 0; k < 7 && c * ONE_W >= one_edge[k + 1] * o->w; k++);
  return o->key[k] ? o->key[k][row * o->w + c] : -1;
}
