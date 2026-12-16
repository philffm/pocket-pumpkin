// Lock pictures: twelve patterns that the Kindle draws itself (no picture files). Settings > Lock picture picks one
// ("/PALM/lockart": 1 to 9 and a, b, c, "d" a different one each day, no file: the usual lock screen). Drawn in a 300 x 405
// grid scaled to the screen; whole numbers only. Design: the "Sperrbilder" board.
#ifndef LOCKART_H
#define LOCKART_H

#define ART_COUNT 16
static const char *const artName[ART_COUNT] = { "Waves", "Rings", "Equalizer", "Dots", "Spiral", "Ridges", "Rays", "Grid", "Cascade", "Sticky notes", "Spreadsheet", "Helper", "Critical Mass", "Plant-based", "One planet", "Crossing" };
static UInt16 artFromChar(char c) { return c >= '1' && c <= '9' ? c - '0' : c >= 'a' && c <= 'c' ? 10 + c - 'a' : c >= 'e' && c <= 'h' ? 13 + c - 'e' : 0; }   // 'd' is Daily   // the file holds one character
static char artToChar(UInt16 n) { return n <= 9 ? '0' + n : n <= 12 ? 'a' + n - 10 : 'e' + n - 13; }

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

static void artFrame(Int32 x, Int32 y, Int32 w, Int32 h, Int32 t) {
  artRect(x, y, w, t, true); artRect(x, y + h - t, w, t, true); artRect(x, y, t, h, true); artRect(x + w - t, y, t, h, true);
}
static void artArc(Int32 cx, Int32 cy, Int32 rad, Int32 a0, Int32 a1, Coord t) {   // a full turn is 256, 0 right, 64 down
  Int32 i, x0 = cx * 16 + rad * 16 * artC(a0) / 127, y0 = cy * 16 + rad * 16 * artS(a0) / 127, x, y;
  for (i = a0 + 4; i <= a1; i += 4) {
    x = cx * 16 + rad * 16 * artC(i) / 127; y = cy * 16 + rad * 16 * artS(i) / 127;
    artLineF(x0, y0, x, y, t); x0 = x; y0 = y;
  }
}
static void artStadium(Int32 cx, Int32 top, Int32 bottom, Int32 rad, Coord t) {   // a tall rounded loop
  artArc(cx, top + rad, rad, 128, 256, t);
  artArc(cx, bottom - rad, rad, 0, 128, t);
  artLine(cx - rad, top + rad, cx - rad, bottom - rad, t);
  artLine(cx + rad, top + rad, cx + rad, bottom - rad, t);
}

static void artLeaf(Int32 x0, Int32 y0, Int32 x1, Int32 y1, Int32 wm) {   // a leaf from the stem (x0,y0) to its tip, wm wide at the middle
  Int32 k, dx = x1 - x0, dy = y1 - y0, len = artSqrt(dx * dx + dy * dy), n;
  if (!len) return;
  n = len / 2 + 2;
  for (k = 0; k <= n; k++) {
    Int32 cx = x0 * 16 + dx * 16 * k / n, cy = y0 * 16 + dy * 16 * k / n, hw = wm * 16 * artS(128 * k / n) / 127;
    artLineF(cx + dy * hw / len, cy - dx * hw / len, cx - dy * hw / len, cy + dx * hw / len, artT * 2);
  }
}
static void artEllipse(Int32 cx, Int32 cy, Int32 rx, Int32 ry, Coord t) {
  Int32 i, x0 = (cx + rx) * 16, y0 = cy * 16, x, y;
  for (i = 1; i <= 64; i++) {
    x = cx * 16 + rx * 16 * artC(i * 4) / 127; y = cy * 16 + ry * 16 * artS(i * 4) / 127;
    artLineF(x0, y0, x, y, t); x0 = x; y0 = y;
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
    case 9:   // Cascade: windows stacked one over the other
      for (i = 0; i < 5; i++) {
        Int32 wx = 8 + i * 28, wy = 10 + i * 50;
        artRect(wx, wy, 170, 120, false);
        artFrame(wx, wy, 170, 120, artT > 1 ? 2 : 1);
        artRect(wx, wy, 170, 18, true);
        for (j = 0; j < 3; j++) artRect(wx + 170 - 16 - j * 14, wy + 4, 10, 10, false);
        artRect(wx + 8, wy + 5, 40, 8, false);
        for (j = 0; j < 4; j++) artRect(wx + 10, wy + 30 + j * 20 - (j > 2 ? 4 : 0), 150 - ((i * 23 + j * 37) % 70), 5, true);
      }
      break;
    case 10:  // Sticky notes
      for (j = 0; j < 4; j++)
        for (i = 0; i < 3; i++) {
          Int32 nx = 10 + i * 98 + (j & 1) * 8, ny = 14 + j * 98 + (i & 1) * 6, hot = ((i + j * 2) % 5) == 0, k;
          artRect(nx, ny, 84, 84, hot);
          artFrame(nx, ny, 84, 84, 2);
          for (k = 0; k < 14; k++) artRect(nx + 82 - (14 - k), ny + 68 + k, 14 - k, 1, !hot);   // the folded corner
          for (k = 0; k < 3; k++) artRect(nx + 10, ny + 16 + k * 16, 64 - ((i * 19 + j * 29 + k * 31) % 30), 4, !hot);
        }
      break;
    case 11:  // Spreadsheet
      for (j = 0; j < 20; j++)
        for (i = 0; i < 6; i++) {
          Int32 cx = 12 + i * 46, cy = 12 + j * 19, dark = (!i || !j) ? 1 : (((i * 7 + j * 13) * 37) % 11 < 2);
          artRect(cx, cy, 46, 19, dark);
          if (!dark) { artRect(cx, cy, 46, 1, true); artRect(cx, cy, 1, 19, true); }
          if (dark && i && j) artRect(cx + 4, cy + 7, 12 + ((i + j) % 4) * 6, 4, false);
        }
      artRect(12, 12 + 20 * 19, 6 * 46 + 1, 1, true);
      for (i = 0; i < 6; i++) { Int32 bh = 20 + ((i * 53 + 17) % 70); artRect(22 + i * 46, 400 - bh, 26, bh, true); }
      break;
    case 12:  // Helper: a paperclip with eyes, and what it would say (kept in the upper part: a strip covers the foot)
      artStadium(105, 96, 268, 56, artT * 2);
      artStadium(105, 140, 232, 30, artT * 2);
      artRing(84, 128, 17, artT * 2); artRing(126, 128, 17, artT * 2);
      artDot(88, 132, 70); artDot(130, 132, 70);
      artLine(62, 104, 98, 98, artT * 2); artLine(112, 98, 148, 104, artT * 2);
      artRect(176, 14, 114, 74, false); artFrame(176, 14, 114, 74, artT > 1 ? 3 : 2);
      artLine(184, 88, 150, 104, artT * 2); artLine(208, 88, 150, 104, artT * 2);
      for (j = 0; j < 3; j++) artRect(188, 28 + j * 18, 90 - ((j * 31) % 36), 5, true);
      break;
    case 13:  // Critical Mass: bikes from the side, rows of them
      for (j = 0; j < 5; j++)
        for (i = 0; i < 4; i++) {
          Int32 bx = 12 + i * 72 + (j & 1) * 34, by = 40 + j * 52;
          if (bx > 250) continue;
          artRing(bx, by, 11, artT); artRing(bx + 36, by, 11, artT);                     // wheels
          artLine(bx, by, bx + 14, by, artT); artLine(bx + 14, by, bx + 10, by - 20, artT); artLine(bx + 10, by - 20, bx, by, artT);
          artLine(bx + 14, by, bx + 31, by - 20, artT); artLine(bx + 10, by - 20, bx + 31, by - 20, artT); artLine(bx + 31, by - 20, bx + 36, by, artT);
          artLine(bx + 31, by - 20, bx + 31, by - 27, artT * 2); artLine(bx + 31, by - 27, bx + 39, by - 27, artT * 2);   // handlebar
          artLine(bx + 4, by - 23, bx + 15, by - 23, artT * 2);                          // saddle
        }
      break;
    case 14:  // Plant-based: a sprout, two big leaves, a small fork on top
      artRect(30, 238, 240, 5, true);
      artRect(148, 92, 4, 148, true);
      artLeaf(150, 206, 62, 160, 24); artLeaf(150, 206, 238, 160, 24);
      artLeaf(150, 152, 98, 116, 17); artLeaf(150, 152, 202, 116, 17);
      artRect(134, 82, 32, 6, true);
      artRect(134, 22, 5, 62, true); artRect(147, 22, 6, 62, true); artRect(161, 22, 5, 62, true);
      break;
    case 15:  // One planet: a half-dark disc, a thin orbit, "you are here"
      for (i = -100; i < 100; i += 2) { Int32 hw = artSqrt(100 * 100 - i * i); artRect(150 - hw, 136 + i, hw, 2, true); }
      artRing(150, 136, 100, artT * 2);
      artRing(150, 136, 114, artT);
      for (i = -2; i <= 2; i++) { Int32 yy = 136 + i * 28, hw = artSqrt(100 * 100 - (i * 28) * (i * 28)); artLine(150 + 8, yy, 150 + hw - 6, yy, artT); }
      artDot(262, 36, 70);                                     // a small moon
      artRing(190, 112, 11, artT * 2);                         // you are here
      artLine(190, 100, 190, 70, artT * 2); artLine(190, 70, 182, 79, artT * 2); artLine(190, 70, 198, 79, artT * 2);
      break;
    case 16:  // Crossing: where the cars were, the bikes are (left arm cars, right arm bikes)
      artRect(0, 95, 110, 3, true); artRect(0, 173, 110, 3, true); artRect(190, 95, 110, 3, true); artRect(190, 173, 110, 3, true);
      artRect(110, 0, 3, 95, true); artRect(110, 175, 3, 90, true); artRect(188, 0, 3, 95, true); artRect(188, 175, 3, 90, true);
      for (i = 0; i < 6; i++) { artRect(i * 20 + 2, 134, 10, 3, true); artRect(194 + i * 20, 134, 10, 3, true); }
      for (i = 0; i < 4; i++) { artRect(149, 4 + i * 22, 3, 10, true); artRect(149, 184 + i * 22, 3, 10, true); }
      for (i = 0; i < 2; i++) { artRect(10 + i * 48, 104, 28, 14, true); artRect(18 + i * 48, 107, 12, 8, false); artDot(16 + i * 48, 121, 40); artDot(32 + i * 48, 121, 40); }   // two cars
      for (i = 0; i < 3; i++) {   // bikes in both lanes of the right arm, one in the left arm's other lane
        Int32 bx = 214 + i * 30;
        artRing(bx, 118, 7, artT); artRing(bx + 16, 118, 7, artT); artLine(bx + 8, 108, bx + 16, 118, artT); artLine(bx + 8, 108, bx, 118, artT); artLine(bx + 2, 106, bx + 10, 106, artT);
        artRing(bx, 156, 7, artT); artRing(bx + 16, 156, 7, artT); artLine(bx + 8, 146, bx + 16, 156, artT); artLine(bx + 8, 146, bx, 156, artT); artLine(bx + 2, 144, bx + 10, 144, artT);
      }
      artRing(24, 156, 7, artT); artRing(40, 156, 7, artT); artLine(32, 146, 40, 156, artT); artLine(32, 146, 24, 156, artT); artLine(26, 144, 34, 144, artT);
      artRing(131, 40, 7, artT); artRing(147, 40, 7, artT); artLine(139, 30, 147, 40, artT); artLine(139, 30, 131, 40, artT);
      artRing(164, 214, 7, artT); artRing(180, 214, 7, artT); artLine(172, 204, 180, 214, artT); artLine(172, 204, 164, 214, artT);
      artDot(150, 135, 90);                                    // the middle of the crossing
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
