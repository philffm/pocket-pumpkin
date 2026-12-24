// khires.h: the keyboard picture at the panel's own resolution (no Palm OS in here, plain C99).
//
// Why: the 320 wide keyboard strip is stretched across the screen, so a strip pixel is about 4 panel pixels wide and 2 high: round
// corners turned into ellipses, keys looked twice as wide as they are tall, letters were squeezed to look right. This draws the keys again
// at panel resolution with anti-aliasing: circular corners, even gaps, letters in their own width. The layout and the hit areas are not
// touched: every key is given as a cell on the 320 grid, converted to panel pixels (so a key's picture and its touch area agree).
#ifndef KHIRES_H
#define KHIRES_H
#include <math.h>
#include <stdint.h>
#include <string.h>
#ifndef KHR_HAVE_KBD_FONT   // pumpkin.c has kbd_font.h (it brings kbd_glyph_t) already: it defines this first
#include "kbd_font.h"
#endif
#include "kbd_font_w.h"   // Inter Medium 44 px, 4-bit gray, kbd_font_w[], kbd_font_w_data[], KBD_FONT_W_ASCENT

typedef struct {
  int x0, y0, x1, y1;   // the cell in panel pixels (x1, y1 exclusive); the picture leaves a gap inside it
  const char *label;    // text, or "shift", "bksp", "enter"
  int style;            // 0 key, 1 modifier (light gray), 2 on (black, white writing)
} khr_key_t;

typedef struct {
  uint8_t *img; int w, h;         // 8 bit gray, 255 white
  int paper, edge, key, mod, ink; // gray levels
  float radius, gap, edgew;       // panel pixels
} khr_t;

static inline float khr_clamp(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static inline void khr_mix(khr_t *r, int x, int y, int gray, float a) {
  uint8_t *p; int v;
  if (a <= 0 || x < 0 || y < 0 || x >= r->w || y >= r->h) return;
  p = &r->img[y * r->w + x]; v = *p + (int)((gray - *p) * a + (gray > *p ? 0.5f : -0.5f)); *p = (uint8_t)(v < 0 ? 0 : v > 255 ? 255 : v);
}

// a rounded rectangle, anti-aliased by its distance field; inset shrinks it
static void khr_round(khr_t *r, float x0, float y0, float x1, float y1, float rad, int gray) {
  float cx = (x0 + x1) / 2, cy = (y0 + y1) / 2, hx = (x1 - x0) / 2 - rad, hy = (y1 - y0) / 2 - rad;
  int px, py;
  for (py = (int)floorf(y0) - 1; py <= (int)ceilf(y1) + 1; py++) for (px = (int)floorf(x0) - 1; px <= (int)ceilf(x1) + 1; px++) {
    float qx = fabsf(px + 0.5f - cx) - hx, qy = fabsf(py + 0.5f - cy) - hy;
    float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
    float d = sqrtf(ox * ox + oy * oy) + (qx > qy ? (qx < 0 ? qx : 0) : (qy < 0 ? qy : 0)) - rad;
    khr_mix(r, px, py, gray, khr_clamp(0.5f - d));
  }
}

// a line with round ends and a width, anti-aliased by its distance to the segment
static void khr_line(khr_t *r, float x0, float y0, float x1, float y1, float w, int gray) {
  float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy, hw = w / 2;
  int px, py, ax = (int)floorf((x0 < x1 ? x0 : x1) - hw) - 1, bx = (int)ceilf((x0 > x1 ? x0 : x1) + hw) + 1;
  int ay = (int)floorf((y0 < y1 ? y0 : y1) - hw) - 1, by = (int)ceilf((y0 > y1 ? y0 : y1) + hw) + 1;
  for (py = ay; py <= by; py++) for (px = ax; px <= bx; px++) {
    float t = l2 > 0 ? ((px + 0.5f - x0) * dx + (py + 0.5f - y0) * dy) / l2 : 0, qx, qy, d;
    t = t < 0 ? 0 : t > 1 ? 1 : t;
    qx = x0 + t * dx - (px + 0.5f); qy = y0 + t * dy - (py + 0.5f);
    d = sqrtf(qx * qx + qy * qy) - hw;
    khr_mix(r, px, py, gray, khr_clamp(0.5f - d));
  }
}

static void khr_icon(khr_t *r, const char *name, float cx, float cy, float u, int ink) {   // u: half the icon's height, panel pixels
  float w = u * 0.17f;
  if (!strcmp(name, "shift")) {          // an upward arrow, outlined
    khr_line(r, cx - u, cy + 0.1f * u, cx, cy - u, w, ink); khr_line(r, cx, cy - u, cx + u, cy + 0.1f * u, w, ink);
    khr_line(r, cx - u, cy + 0.1f * u, cx - 0.42f * u, cy + 0.1f * u, w, ink); khr_line(r, cx + 0.42f * u, cy + 0.1f * u, cx + u, cy + 0.1f * u, w, ink);
    khr_line(r, cx - 0.42f * u, cy + 0.1f * u, cx - 0.42f * u, cy + u, w, ink); khr_line(r, cx + 0.42f * u, cy + 0.1f * u, cx + 0.42f * u, cy + u, w, ink);
    khr_line(r, cx - 0.42f * u, cy + u, cx + 0.42f * u, cy + u, w, ink);
  } else if (!strcmp(name, "bksp")) {    // a key outline pointing left with a cross in it
    float L = cx - 1.35f * u, R = cx + 1.1f * u, T = cy - 0.8f * u, B = cy + 0.8f * u, N = cx - 0.45f * u;
    khr_line(r, L, cy, N, T, w, ink); khr_line(r, L, cy, N, B, w, ink); khr_line(r, N, T, R, T, w, ink); khr_line(r, N, B, R, B, w, ink); khr_line(r, R, T, R, B, w, ink);
    khr_line(r, cx - 0.1f * u, cy - 0.35f * u, cx + 0.65f * u, cy + 0.35f * u, w, ink); khr_line(r, cx - 0.1f * u, cy + 0.35f * u, cx + 0.65f * u, cy - 0.35f * u, w, ink);
  } else if (!strcmp(name, "enter")) {   // a return arrow
    khr_line(r, cx + 1.0f * u, cy - 0.9f * u, cx + 1.0f * u, cy + 0.2f * u, w, ink); khr_line(r, cx + 1.0f * u, cy + 0.2f * u, cx - 1.0f * u, cy + 0.2f * u, w, ink);
    khr_line(r, cx - 1.0f * u, cy + 0.2f * u, cx - 0.45f * u, cy - 0.35f * u, w, ink); khr_line(r, cx - 1.0f * u, cy + 0.2f * u, cx - 0.45f * u, cy + 0.75f * u, w, ink);
  }
}

static int khr_text_w(const char *s) { int n, w = 0; for (n = 0; s[n]; n++) w += kbd_font_w[(unsigned char)s[n]].w + 3; return w ? w - 3 : 0; }
static void khr_text(khr_t *r, const char *s, float cx, float cy, int ink, int paper) {
  int n, i, yy, xx = (int)(cx - khr_text_w(s) / 2.0f + 0.5f), base = (int)(cy + 16.5f);   // capitals centered: the baseline is half a cap height below
  const kbd_glyph_t *g;
  for (n = 0; s[n]; n++) {
    g = &kbd_font_w[(unsigned char)s[n]];
    for (yy = 0; yy < g->h; yy++) for (i = 0; i < g->w; i++) {
      int a = kbd_font_w_data[g->off + yy * ((g->w + 1) / 2) + i / 2]; a = (i & 1) ? (a & 15) : (a >> 4);
      if (a) khr_mix(r, xx + i, base - KBD_FONT_W_ASCENT + g->top + yy, ink, a / 15.0f);
    }
    xx += g->w + 3;
  }
  (void)paper;
}

static void khr_draw_key(khr_t *r, const khr_key_t *k) {
  float x0 = k->x0 + r->gap, y0 = k->y0 + r->gap, x1 = k->x1 - r->gap, y1 = k->y1 - r->gap, cx = (x0 + x1) / 2, cy = (y0 + y1) / 2;
  int fill = k->style == 2 ? r->ink : k->style == 1 ? r->mod : r->key, ink = k->style == 2 ? r->key : r->ink;
  if (k->style == 2) khr_round(r, x0, y0, x1, y1, r->radius, r->ink);
  else { khr_round(r, x0, y0, x1, y1, r->radius, r->edge); khr_round(r, x0 + r->edgew, y0 + r->edgew, x1 - r->edgew, y1 - r->edgew, r->radius - r->edgew, fill); }
  if (!k->label) return;
  if (!strcmp(k->label, "shift") || !strcmp(k->label, "bksp") || !strcmp(k->label, "enter")) khr_icon(r, k->label, cx, cy, 0.30f * (y1 - y0), ink);
  else khr_text(r, k->label, cx, cy, ink, fill);
}

static void khr_render(khr_t *r, const khr_key_t *keys, int n) {
  int i;
  memset(r->img, r->paper, (size_t)r->w * r->h);
  for (i = 0; i < n; i++) khr_draw_key(r, &keys[i]);
}
#endif
