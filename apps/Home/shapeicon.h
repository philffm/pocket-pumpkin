// shapeicon.h: an icon drawn as a few shapes on a 48 x 48 canvas, rendered in Home's icon styles. Created and
// community apps carry such a drawing (resource tISH), written by an AI in the app's "--|" lines. The commands:
//   line x1 y1 x2 y2 | poly x y x y ... (open) | shape x y x y ... (closed) | circle cx cy r | rect x y w h r
//   curve x1 y1 cx cy x2 y2 (quadratic)        "fill " before one: solid; "tint ": gray, shown by Two-tone only
// The text comes from outside: unknown lines are skipped, and lines, points and numbers are all capped.
// Plain C, no Palm calls. The result is 44 x 44, 2 bits a pixel (0 white ... 3 black), as in iconsets.h.
#ifndef SHAPEICON_H
#define SHAPEICON_H

#define SH_HI     132            // three samples a pixel each way
#define SH_BITS   (44 * 44 / 4)
#define SH_LINES  24
#define SH_PTS    16

enum { SH_SEG, SH_POLY, SH_CIRCLE, SH_RECT };
typedef struct { float ox, oy, k; unsigned char *hi; } ShCanvas;   // k: samples per canvas unit

// paint every sample of the box (canvas units) for which the shape says yes
static void shPaint(ShCanvas *c, int kind, const float *v, int n, float half, int filled, unsigned char color,
                    float x0, float y0, float x1, float y1) {
  int ix, iy, ax = (int)(c->ox + x0 * c->k) - 1, ay = (int)(c->oy + y0 * c->k) - 1,
      bx = (int)(c->ox + x1 * c->k) + 1, by = (int)(c->oy + y1 * c->k) + 1;
  if (ax < 0) ax = 0;
  if (ay < 0) ay = 0;
  if (bx > SH_HI - 1) bx = SH_HI - 1;
  if (by > SH_HI - 1) by = SH_HI - 1;
  for (iy = ay; iy <= by; iy++) {
    float py = (iy + 0.5f - c->oy) / c->k;
    for (ix = ax; ix <= bx; ix++) {
      float px = (ix + 0.5f - c->ox) / c->k;
      int in = 0;
      if (kind == SH_SEG) {             // v: two points; round ends
        float dx = v[2] - v[0], dy = v[3] - v[1], l = dx * dx + dy * dy, t = l > 0 ? ((px - v[0]) * dx + (py - v[1]) * dy) / l : 0, ex, ey;
        t = t < 0 ? 0 : t > 1 ? 1 : t;
        ex = px - v[0] - t * dx; ey = py - v[1] - t * dy;
        in = ex * ex + ey * ey <= half * half;
      } else if (kind == SH_POLY) {     // v: n points, filled, even-odd
        int i, j;
        for (i = 0, j = n - 1; i < n; j = i++)
          if ((v[2 * i + 1] > py) != (v[2 * j + 1] > py) &&
              px < (v[2 * j] - v[2 * i]) * (py - v[2 * i + 1]) / (v[2 * j + 1] - v[2 * i + 1]) + v[2 * i]) in = !in;
      } else if (kind == SH_CIRCLE) {   // v: cx cy r
        float d = (px - v[0]) * (px - v[0]) + (py - v[1]) * (py - v[1]), o = v[2] + (filled ? 0 : half), i = v[2] - half;
        in = d <= o * o && (filled || i <= 0 || d >= i * i);
      } else {                          // v: x y w h r
        float g = filled ? 0 : half, r = v[4], qx, qy, ro = r + g;
        qx = v[0] + r - px; if (px - (v[0] + v[2] - r) > qx) qx = px - (v[0] + v[2] - r);
        qy = v[1] + r - py; if (py - (v[1] + v[3] - r) > qy) qy = py - (v[1] + v[3] - r);
        if (ro > 0) { float cx = qx > 0 ? qx : 0, cy = qy > 0 ? qy : 0; in = qx <= ro && qy <= ro && cx * cx + cy * cy <= ro * ro; }
        else in = qx <= ro && qy <= ro;
        if (in && !filled) {            // not inside the inner edge
          float ri = r - half, cx = qx > 0 ? qx : 0, cy = qy > 0 ? qy : 0;
          if (ri > 0 ? qx <= ri && qy <= ri && cx * cx + cy * cy <= ri * ri : qx <= ri && qy <= ri) in = 0;
        }
      }
      if (in) c->hi[iy * SH_HI + ix] = color;
    }
  }
}

static void shSeg(ShCanvas *c, float ax, float ay, float bx, float by, float half, unsigned char color) {
  float v[4];
  v[0] = ax; v[1] = ay; v[2] = bx; v[3] = by;
  shPaint(c, SH_SEG, v, 2, half, 0, color, (ax < bx ? ax : bx) - half, (ay < by ? ay : by) - half,
          (ax > bx ? ax : bx) + half, (ay > by ? ay : by) + half);
}

// one line of the drawing; mode 0 outline, 1 fill, 2 tint
static void shLine(ShCanvas *c, const char *s, const char *end, int pass, float width, unsigned char ink, int tint) {
  float v[2 * SH_PTS], half = width / 2;
  char word[8];
  int mode = 0, n = 0, w, i;
  unsigned char color = ink;
  for (;;) {
    while (s < end && *s == ' ') s++;
    for (w = 0; s < end && *s >= 'a' && *s <= 'z'; s++) if (w < 7) word[w++] = *s;
    word[w] = 0;
    if (word[0] == 'f' && word[1] == 'i') mode = 1; else if (word[0] == 't') mode = 2; else break;
  }
  if ((mode == 2) != (pass == 0) || (mode == 2 && tint < 0)) return;   // gray first, everything else over it
  if (mode == 2) color = (unsigned char)tint;
  while (n < 2 * SH_PTS) {      // numbers, clamped to the canvas and a little around it
    float x = 0, f = 0.1f;
    int neg = 0, got = 0;
    while (s < end && (*s == ' ' || *s == ',')) s++;
    if (s < end && *s == '-') { neg = 1; s++; }
    for (; s < end && *s >= '0' && *s <= '9'; s++, got = 1) if (x < 1000) x = x * 10 + (*s - '0');
    if (s < end && *s == '.') for (s++; s < end && *s >= '0' && *s <= '9'; s++, got = 1, f *= 0.1f) x += f * (*s - '0');
    if (!got) break;
    if (neg) x = -x;
    v[n++] = x < -8 ? -8 : x > 56 ? 56 : x;
  }
  if (word[0] == 'l' && n >= 4) shSeg(c, v[0], v[1], v[2], v[3], half, color);
  else if ((word[0] == 'p' || (word[0] == 's' && word[1] == 'h')) && n >= 4) {
    int pts = n / 2, closed = word[0] == 's';
    if (mode && pts > 2) {
      float lx = v[0], ly = v[1], hx = v[0], hy = v[1];
      for (i = 1; i < pts; i++) {
        if (v[2 * i] < lx) lx = v[2 * i];
        if (v[2 * i] > hx) hx = v[2 * i];
        if (v[2 * i + 1] < ly) ly = v[2 * i + 1];
        if (v[2 * i + 1] > hy) hy = v[2 * i + 1];
      }
      shPaint(c, SH_POLY, v, pts, half, 1, color, lx, ly, hx, hy);
    } else {
      for (i = 0; i + 1 < pts; i++) shSeg(c, v[2 * i], v[2 * i + 1], v[2 * i + 2], v[2 * i + 3], half, color);
      if (closed && pts > 2) shSeg(c, v[2 * pts - 2], v[2 * pts - 1], v[0], v[1], half, color);
    }
  } else if (word[0] == 'c' && word[1] == 'i' && n >= 3 && v[2] > 0) {
    float r = v[2] + half;
    shPaint(c, SH_CIRCLE, v, 1, half, mode != 0, color, v[0] - r, v[1] - r, v[0] + r, v[1] + r);
  } else if (word[0] == 'r' && n >= 4 && v[2] > 0 && v[3] > 0) {
    float r = n >= 5 ? v[4] : 0, most = (v[2] < v[3] ? v[2] : v[3]) / 2;
    v[4] = r < 0 ? 0 : r > most ? most : r;
    shPaint(c, SH_RECT, v, 1, half, mode != 0, color, v[0] - half, v[1] - half, v[0] + v[2] + half, v[1] + v[3] + half);
  } else if (word[0] == 'c' && word[1] == 'u' && n >= 6) {
    float px = v[0], py = v[1];
    for (i = 1; i <= 12; i++) {
      float t = i / 12.0f, u = 1 - t, x = u * u * v[0] + 2 * u * t * v[2] + t * t * v[4], y = u * u * v[1] + 2 * u * t * v[3] + t * t * v[5];
      shSeg(c, px, py, x, y, half, color);
      px = x; py = y;
    }
  }
}

// style 1 Line, 2 Tile, 3 Two-tone (anything else: Line). hi: SH_HI * SH_HI bytes of room; out: SH_BITS bytes.
// Returns 0 when nothing came out of it.
static int shapeIcon(const char *text, unsigned long len, int style, unsigned char *hi, unsigned char *out) {
  ShCanvas c;
  const char *s, *e, *end = text + (len > 2048 ? 2048 : len);
  int pass, lines, x, y, i, any = 0;
  float width = style == 2 ? 2.8f : style == 3 ? 3.2f : 2.4f;
  c.hi = hi; c.ox = c.oy = 0; c.k = SH_HI / 48.0f;
  for (i = 0; i < SH_HI * SH_HI; i++) hi[i] = 255;
  if (style == 2) {             // the black rounded square, and the drawing smaller and white inside it
    float tile[5] = { 0, 0, 48, 48, 11 };
    shPaint(&c, SH_RECT, tile, 1, 0, 1, 0, 0, 0, 48, 48);
    c.ox = c.oy = 0.08f * SH_HI; c.k *= 0.84f;
  }
  for (pass = 0; pass < 2; pass++)
    for (s = text, lines = 0; s < end && *s && lines < SH_LINES; s = e + 1, lines++) {
      for (e = s; e < end && *e && *e != '\n'; e++) ;
      shLine(&c, s, e, pass, width, style == 2 ? 255 : 0, style == 3 ? 176 : -1);
    }
  for (i = 0; i < SH_BITS; i++) out[i] = 0;
  for (y = 0; y < 44; y++)
    for (x = 0; x < 44; x++) {
      int sum = 0, a, b, l;
      for (b = 0; b < 3; b++) for (a = 0; a < 3; a++) sum += hi[(3 * y + b) * SH_HI + 3 * x + a];
      sum /= 9;
      l = sum > 232 ? 0 : sum > 150 ? 1 : sum > 70 ? 2 : 3;
      if (style == 2 ? l != 3 : l != 0) any = 1;
      out[(y * 44 + x) >> 2] |= (unsigned char)(l << (6 - 2 * ((y * 44 + x) & 3)));
    }
  return any;
}
#endif
