// Lock pictures: eight patterns that the Kindle draws itself (no picture files). Settings > Lock picture picks one
// ("/PALM/lockart": 1 to 8, "d" a different one each day, no file: the usual lock screen). Drawn in a 300 x 405
// grid scaled to the screen; whole numbers only. Design: the "Sperrbilder" board.
#ifndef LOCKART_H
#define LOCKART_H

#define ART_COUNT 8
static const char *const artName[ART_COUNT] = { "Waves", "Rings", "Equalizer", "Dots", "Spiral", "Ridges", "Rays", "Grid" };

static const Int8 artSin[65] = { 0, 3, 6, 9, 12, 16, 19, 22, 25, 28, 31, 34, 37, 40, 43, 46, 49, 51, 54, 57, 60, 63, 65, 68, 71, 73, 76, 78, 81, 83, 85, 88, 90, 92, 94, 96, 98, 100, 102, 104, 106, 107, 109, 111, 112, 113, 115, 116, 117, 118, 120, 121, 122, 122, 123, 124, 125, 125, 126, 126, 126, 127, 127, 127, 127 };
static Int16 artS(Int32 a) {   // sine, a full turn is 256, the result -127..127
  UInt8 k = (UInt8)(a & 255);
  if (k <= 64) return artSin[k];
  if (k <= 128) return artSin[128 - k];
  if (k <= 192) return -artSin[k - 128];
  return -artSin[256 - k];
}
static Int16 artC(Int32 a) { return artS(a + 64); }
static Int32 artSqrt(Int32 v) { Int32 r = 0, b = 1L << 28; if (v <= 0) return 0; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return r; }

static Coord artW, artH, artT;   // the screen and the line thickness
static Coord ax(Int32 x) { return (Coord)(x * artW / 300); }
static Coord ay(Int32 y) { return (Coord)(y * artH / 405); }
static void artLineF(Int32 x1, Int32 y1, Int32 x2, Int32 y2, Coord t) {   // in sixteenths of the grid; t thick
  Coord i, a = (Coord)(x1 * artW / 4800), b = (Coord)(y1 * artH / 6480), c = (Coord)(x2 * artW / 4800), d = (Coord)(y2 * artH / 6480);
  for (i = 0; i < t; i++) { WinDrawLine(a, b + i, c, d + i); if (i && t > 1) WinDrawLine(a + i, b, c + i, d); }
}
static void artLine(Int32 x1, Int32 y1, Int32 x2, Int32 y2, Coord t) { artLineF(x1 * 16, y1 * 16, x2 * 16, y2 * 16, t); }
static void artRect(Int32 x, Int32 y, Int32 w, Int32 h, Boolean black) {
  RectangleType r;
  RctSetRectangle(&r, ax(x), ay(y), ax(x + w) - ax(x) < 1 ? 1 : ax(x + w) - ax(x), ay(y + h) - ay(y) < 1 ? 1 : ay(y + h) - ay(y));
  if (black) WinDrawRectangle(&r, 0); else WinEraseRectangle(&r, 0);
}
static void artDot(Int32 cx, Int32 cy, Int32 rad10) {   // a round dot, radius in tenths of a grid unit
  RectangleType r;
  Coord d = (Coord)(rad10 * 2 * artW / 3000);
  if (d < 1) d = 1;
  RctSetRectangle(&r, ax(cx) - d / 2, ay(cy) - d / 2, d, d);
  WinDrawRectangle(&r, d);
}
static void artRing(Int32 cx, Int32 cy, Int32 rad, Coord t) {
  Int32 i, x0 = (cx + rad) * 16, y0 = cy * 16, x, y;
  for (i = 1; i <= 64; i++) {
    x = cx * 16 + rad * 16 * artC(i * 4) / 127; y = cy * 16 + rad * 16 * artS(i * 4) / 127;
    artLineF(x0, y0, x, y, t);
    x0 = x; y0 = y;
  }
}

static void artDraw(UInt16 n, Coord w, Coord h) {
  Int32 i, j, x, y, px, py;
  RectangleType all;
  artW = w; artH = h; artT = w / 170; if (artT < 1) artT = 1;
  RctSetRectangle(&all, 0, 0, w, h);
  WinEraseRectangle(&all, 0);
  switch (n) {
    case 1:   // Waves
      for (j = 0; j < 18; j++) {
        px = 0; py = 0;
        for (x = 0; x <= 300; x += 4) {
          y = (30 + j * 20) * 16 + 9 * 16 * artS(x * 237 / 128 + j * 22) * artS(x * 58 / 128 + j * 8) / 16129;
          if (x) artLineF(px * 16, py, x * 16, y, artT);
          px = x; py = y;
        }
      }
      break;
    case 2:   // Rings
      for (i = 10; i < 230; i += 12) artRing(150, 200, i, artT * (1 + (i / 30) % 3) / 1);
      break;
    case 3:   // Equalizer
      for (i = 0; i < 20; i++) {
        Int32 bh = 40 + (artS(i * 28) < 0 ? -artS(i * 28) : artS(i * 28)) * 150 / 127 + (i * 37) % 41;
        artRect(12 + i * 14, 375 - bh, 9, bh, true);
      }
      break;
    case 4:   // Dots
      for (y = 12; y < 405; y += 14)
        for (x = 12; x < 300; x += 14) {
          Int32 d = artSqrt((x - 150) * (x - 150) + (y - 200) * (y - 200)) * 1000 / 230, r10 = 62 * (1000 - d) / 1000;
          artDot(x, y, r10 < 6 ? 6 : r10);
        }
      break;
    case 5:   // Spiral
      px = 150 * 16; py = 200 * 16;
      for (i = 0; i <= 656; i++) {
        Int32 rad = 48 + i * 322 * 16 / 1000, a = i * 285 / 100;
        x = 150 * 16 + rad * artC(a) / 127; y = 200 * 16 + rad * artS(a) / 127;
        if (i) artLineF(px, py, x, y, artT * 2);
        px = x; py = y;
      }
      break;
    case 6:   // Ridges
      for (j = 0; j < 22; j++) {
        Int32 y0 = 70 + j * 14, ox = 0, oy = 0;
        for (x = 0; x <= 300; x += 5) {
          Int32 dx = x - 150, u = dx * dx * 1000 / 3025, g = 1000000 / (1000 + u + u * u / 2000);
          Int32 rnd = (((x * 7 + j * 13) * 2531) >> 3) & 63;   // jitter, the same every time
          y = y0 - g * (40 + rnd / 2) / 1000 - (rnd & 3);
          if (y < 2) y = 2;   // stay on the screen
          if (x) {
            Int32 top = oy < y ? oy : y;
            artRect(ox, top, 6, 100, false);   // hide what is behind: this ridge and the next 100 units down
            artLine(ox, oy, x, y, artT);
          }
          ox = x; oy = y;
        }
      }
      break;
    case 7:   // Rays
      for (i = 0; i < 72; i++) {
        Int32 a = i * 256 / 72, r1 = 20 + (i % 3) * 14;
        artLineF(150 * 16 + r1 * 16 * artC(a) / 127, 200 * 16 + r1 * 16 * artS(a) / 127, 150 * 16 + 255 * 16 * artC(a) / 127, 200 * 16 + 255 * 16 * artS(a) / 127, (i & 1) ? artT : artT * 2);
      }
      artDot(150, 200, 160);
      break;
    default:  // Grid
      for (j = 0; j < 27; j++)
        for (i = 0; i < 20; i++) {
          Int32 sv = 127 + artS(i * 20 + j * 14), s = 11 * sv / 254 * (40 + 60 * j / 26) / 100;
          if (s < 1) s = 1;
          artRect(10 + i * 14 + (11 - s) / 2, 10 + j * 14 + (11 - s) / 2, s, s, true);
        }
      break;
  }
}
#endif
