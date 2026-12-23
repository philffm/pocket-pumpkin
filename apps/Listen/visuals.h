// The "now playing" pictures (design "Visual 1, 4, 5"): a jukebox's title strips, a record with its tone arm,
// and a linocut night whose hills and trees come from the artist's name. Drawn by the app itself, in integers
// (the app is linked without libm). Moving parts repaint only their own patch: e-ink.
// Included by listen.c after its files and state (it came from the old app Music).

enum { VS_JUKE, VS_VINYL, VS_NIGHT, VS_SPIN, VS_N };   // the number is saved
static UInt8 vStyle = VS_JUKE, vPulse = 1;   // saved as preference 'Klis' 2 (the old app Music's 'Kmpd' 1 read once when there is none)
static Boolean vis;                         // the picture is on the screen instead of the list
static char vShown[64];                     // the song the picture was last drawn for (as long as nTitle)
static Int16 vStep, vArm = -1;
static Coord vY0, vY1;                      // the picture's area
static Int16 vLight = -1;                   // the level to put back after a pulse
static UInt32 vLightAt;

static Boolean darkPic;   // the picture on screen is drawn as a negative
static Boolean neg;   // dark mode (libkindle inverts every pixel): draw Vinyl and Night as negatives, so they come out right

// ------------------------------------------------------------------ shapes
static void vFill(Coord x, Coord y, Coord w, Coord h, Boolean black) { kFill(x, y, w, h, black != neg); }
static const Int16 kSin[19] = { 0, 89, 178, 265, 350, 433, 512, 587, 658, 724, 784, 839, 887, 928, 962, 989, 1008, 1020, 1024 };   // 0..90 deg in 5s
static Int32 isin(Int16 deg) {   // times 1024
  Int16 a;
  while (deg < 0) deg += 360;
  a = deg % 180;
  if (a > 90) a = 180 - a;
  { Int16 i = a / 5, r = a % 5; Int32 v = kSin[i] + (r ? (kSin[i + 1] - kSin[i]) * r / 5 : 0); return (deg % 360) < 180 ? v : -v; }
}
static Int32 icos(Int16 deg) { return isin(deg + 90); }
static Int16 isqrt(Int32 v) { Int32 r = 0, b = 1 << 16; while (b > v) b >>= 2; while (b) { if (v >= r + b) { v -= r + b; r = (r >> 1) + b; } else r >>= 1; b >>= 2; } return (Int16)r; }

static void span(Coord x0, Coord x1, Coord y, Boolean black) {   // one row, kept inside the picture
  if (y < vY0 || y >= vY1) return;
  if (x0 < 0) x0 = 0;
  if (x1 > W) x1 = W;
  if (x1 > x0) vFill(x0, y, x1 - x0, 1, black);
}
static void disc(Coord cx, Coord cy, Int16 r, Boolean black) {
  Int16 dy;
  for (dy = -r; dy <= r; dy++) { Int16 dx = isqrt((Int32)r * r - (Int32)dy * dy); span(cx - dx, cx + dx + 1, cy + dy, black); }
}
static void ring(Coord cx, Coord cy, Int16 r, Int16 t, Boolean black) {   // from radius r - t to r
  Int16 dy, in = r - t;
  for (dy = -r; dy <= r; dy++) {
    Int16 dx = isqrt((Int32)r * r - (Int32)dy * dy);
    if (dy > -in && dy < in) { Int16 di = isqrt((Int32)in * in - (Int32)dy * dy); span(cx - dx, cx - di, cy + dy, black); span(cx + di + 1, cx + dx + 1, cy + dy, black); }
    else span(cx - dx, cx + dx + 1, cy + dy, black);
  }
}
static void arc(Coord cx, Coord cy, Int16 r, Int16 from, Int16 to, Int16 t, Boolean black) {   // degrees, counterclockwise
  Int16 a;
  for (a = from; a <= to; a++) {
    Coord x = cx + (Coord)(r * icos(a) / 1024), y = cy - (Coord)(r * isin(a) / 1024);
    if (y >= vY0 && y < vY1) vFill(x - t / 2, y - t / 2, t, t, black);
  }
}
static void thick(Coord x0, Coord y0, Coord x1, Coord y1, Int16 t, Boolean black) {
  Int16 dx = x1 - x0, dy = y1 - y0, n = (dx < 0 ? -dx : dx) > (dy < 0 ? -dy : dy) ? (dx < 0 ? -dx : dx) : (dy < 0 ? -dy : dy), i;
  if (!n) n = 1;
  for (i = 0; i <= n; i++) {
    Coord x = x0 + (Int32)dx * i / n, y = y0 + (Int32)dy * i / n;
    if (y - t / 2 >= vY0 && y + t / 2 < vY1) vFill(x - t / 2, y - t / 2, t, t, black);
  }
}
static void polygon(const Coord *px, const Coord *py, UInt16 n, Boolean black) {   // filled, row by row
  Coord y, lo = py[0], hi = py[0];
  UInt16 i, j, k;
  for (i = 1; i < n; i++) { if (py[i] < lo) lo = py[i]; if (py[i] > hi) hi = py[i]; }
  if (lo < vY0) lo = vY0;
  if (hi >= vY1) hi = vY1 - 1;
  for (y = lo; y <= hi; y++) {
    Int32 xs[16];
    UInt16 m = 0;
    for (i = 0, j = n - 1; i < n; j = i++) {
      if ((py[i] <= y && py[j] > y) || (py[j] <= y && py[i] > y)) {
        if (m < 16) xs[m++] = px[i] + (Int32)(y - py[i]) * (px[j] - px[i]) / (py[j] - py[i]);
      }
    }
    for (i = 1; i < m; i++) for (k = i; k && xs[k - 1] > xs[k]; k--) { Int32 v = xs[k]; xs[k] = xs[k - 1]; xs[k - 1] = v; }
    for (i = 0; i + 1 < m; i += 2) span((Coord)xs[i], (Coord)xs[i + 1], y, black);
  }
}

// ------------------------------------------------------------------ 1 jukebox
static char jCode[4][4], jName[4][48], jWho[4][40];   // previous, playing, next, the one after
static void jukeLoad(UInt16 index) {
  char *b = readAll(ABASE "/.queue"), *p = b;
  Int32 line = 0;
  MemSet(jCode, sizeof(jCode), 0); MemSet(jName, sizeof(jName), 0); MemSet(jWho, sizeof(jWho), 0);
  for (; p && *p; line++) {
    Int32 slot = line - (Int32)index + 1;
    if (slot > 3) break;
    if (slot >= 0) {
      char skip[4];
      char *q = p;
      copyField(&q, skip, sizeof(skip), '|');
      while (*q && *q != '|' && *q != '\n') q++;
      if (*q == '|') q++;
      copyField(&q, jName[slot], sizeof(jName[0]), '|');
      copyField(&q, jWho[slot], sizeof(jWho[0]), '|');
      StrPrintF(jCode[slot], "%c%u", (char)('A' + (line / 8) % 26), (UInt16)(line % 8 + 1));
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  if (b) MemPtrFree(b);
  if (nTitle[0]) { StrNCopy(jName[1], nTitle, sizeof(jName[0]) - 1); StrNCopy(jWho[1], nArtist, sizeof(jWho[0]) - 1); }   // tags beat file names
  if (nTitle[0] && !jCode[1][0]) StrCopy(jCode[1], "A1");
}
// text cut to fit w, with ".." (WinDrawTruncChars does not cut in double density)
static void fitted(const char *s, Coord x, Coord y, Coord w, Boolean centre) {
  char cut[84];
  UInt16 len = StrLen(s);
  Coord tw = FntCharsWidth(s, len);
  if (tw > w) {
    if (len > sizeof(cut) - 3) len = sizeof(cut) - 3;
    while (len && FntCharsWidth(s, len) + FntCharsWidth("..", 2) > w) len--;
    MemMove(cut, s, len); StrCopy(cut + len, "..");
    s = cut; len = StrLen(cut); tw = FntCharsWidth(s, len);
  }
  if (neg) WinDrawInvertedChars(s, len, centre ? x + (w - tw) / 2 : x, y); else WinDrawChars(s, len, centre ? x + (w - tw) / 2 : x, y);
}
static void centred(const char *s, Coord x, Coord y, Coord w, FontID f) { FntSetFont(f); fitted(s, x, y, w, true); }
static void jukeStrip(UInt16 i, Coord y, Coord h, Boolean on) {
  Coord x = on ? 6 : 24, w = W - 2 * x, cw = on ? 66 : 50;
  if (y < vY0 || y + h > vY1) return;
  kFill(x, y, w, h, false);
  kFrame(x, y, w, h, 3);
  kFill(x + cw, y, 3, h, true);
  if (on) { kFill(x, y, cw, h, true); kText(jCode[i], x + (cw - kTextW(jCode[i], largeBoldFont)) / 2, y + h / 2 - 10, largeBoldFont, true); }
  else if (jCode[i][0]) kText(jCode[i], x + (cw - kTextW(jCode[i], boldFont)) / 2, y + h / 2 - 8, boldFont, false);
  if (!jName[i][0]) return;
  centred(jName[i], x + cw + 8, y + (on ? h / 2 - 24 : h / 2 - 17), w - cw - 16, on ? largeBoldFont : boldFont);
  if (on) kFill(x + cw + (w - cw) / 2 - 50, y + h / 2 + 2, 100, 1, true);
  if (StrCompare(jWho[i], "Radio")) centred(jWho[i], x + cw + 8, y + h / 2 + (on ? 7 : 2), w - cw - 16, stdFont);
}
static void jukeStrips(Coord shift) {   // the four strips, moved down by shift while they roll
  Coord top = vY0 + 92, small = (vY1 - top - 76 - 24) / 3;
  if (small > 56) small = 56;
  kFill(0, top - 4, W, vY1 - top + 4, false);
  jukeStrip(0, top + shift, small, false);
  jukeStrip(1, top + small + 6 + shift, 76, true);
  jukeStrip(2, top + small + 88 + shift, small, false);
  jukeStrip(3, top + 2 * small + 94 + shift, small, false);
}
static void jukeBulbs(Int16 phase) {
  UInt16 i;
  Coord y = vY0 + 70, step = (W - 40) / 12;
  for (i = 0; i <= 12; i++) {
    Coord cx = 20 + i * step;
    disc(cx, y, 8, false); disc(cx, y, 7, true);
    if ((i + phase) & 1) disc(cx, y, 4, false);
  }
}
static void drawJuke(void) {
  Coord cx = W / 2;
  arc(cx, vY0 + 210, 200, 58, 122, 7, true);
  arc(cx, vY0 + 210, 186, 62, 118, 2, true);
  kText("JUKEBOX", cx - kTextW("JUKEBOX", largeBoldFont) / 2, vY0 + 33, largeBoldFont, false);
  jukeBulbs(vStep);
  jukeStrips(0);
}
static void jukeRoll(void) {   // a new song: the strips come up one place, the bulbs alternate
  static const Coord at[3] = { 48, 24, 8 };
  UInt16 i;
  for (i = 0; i < 3; i++) { jukeStrips(at[i]); jukeBulbs((Int16)(i + 1)); SysTaskDelay(SysTicksPerSecond() / 5); }
}

// ------------------------------------------------------------------ 2 vinyl
static Coord rcx, rcy;
static Int16 rr;   // the record
static Int16 armStep(void) { return nDur ? (Int16)((nElapsed > nDur ? nDur : nElapsed) * 8 / nDur) : 0; }
static void vinylArm(void) {   // in from the rim as the song goes on; parked beside it when there is no length
  Coord px = W - 34, py = vY0 + 34, tx, ty, ex, ey;
  Int16 r = (Int16)(rr - 16 - (Int32)(rr - 92) * (vArm < 0 ? 0 : vArm) / 8);
  if (!nDur || !StrCompare(nState, "stop")) { tx = W - 30; ty = rcy + 60; }
  else { tx = rcx + (Coord)(r * icos(325) / 1024); ty = rcy - (Coord)(r * isin(325) / 1024); }
  ex = (px + tx) / 2 + 30; ey = (py + ty) / 2;
  disc(px, py, 22, true); disc(px, py, 18, false); disc(px, py, 7, true);
  thick(px, py, ex, ey, 10, true); thick(ex, ey, tx, ty, 10, true);
  thick(px, py, ex, ey, 4, false); thick(ex, ey, tx, ty, 4, false);
  disc(tx, ty, 16, false); disc(tx, ty, 13, true);
}
static void vinylGlint(Int16 step, Boolean black) {   // two sets of short arcs, between the grooves
  Int16 k, side;
  for (side = 0; side < 2; side++)
    for (k = 0; k < 3; k++) {
      Int16 r = (Int16)(rr - 12 - k * 18), a = (Int16)((step * 45 + side * 180 + 40) % 360);
      if (r > 76) arc(rcx, rcy, r, a - 11, a + 11, 3, black);
    }
}
static void drawVinyl(void) {
  Int16 r, h = vY1 - vY0;
  rr = (Int16)((h < W - 40 ? h : W - 40) / 2 - 8);
  rcx = W / 2 - 14; rcy = vY0 + h / 2 + 2;
  disc(rcx, rcy, rr, true);
  for (r = rr - 7; r > 80; r -= 9) ring(rcx, rcy, r, 1, false);
  disc(rcx, rcy, 70, false);
  disc(rcx, rcy, 6, true);
  centred(StrCompare(nArtist, "Radio") ? nArtist : "Radio", rcx - 62, rcy - 32, 124, boldFont);
  centred(nDur ? "33" : "LIVE", rcx - 40, rcy + 14, 80, largeBoldFont);
  vinylGlint(vStep, false);
  vArm = armStep();
  vinylArm();
}

// ------------------------------------------------------------------ 3 the linocut night
static UInt32 vSeed;
static Int16 rnd(Int16 n) { vSeed = vSeed * 1103515245UL + 12345UL; return n > 0 ? (Int16)((vSeed >> 16) % (UInt16)n) : 0; }
static Coord sunX, sunY, waterY;
static void ridge(Coord base, Int16 amp, Int16 step, Int16 slope, Int16 gap, Boolean white) {   // a range of hills with its engraving
  Coord x, x0 = 0, y0 = base + rnd(2 * amp) - amp, x1 = 0, y1 = y0;
  for (x = 0; x < W; x++) {
    Coord y, hy;
    if (x >= x1) { x0 = x1; y0 = y1; x1 = x0 + step + rnd(step / 2); y1 = base + rnd(2 * amp) - amp; }
    y = y0 + (Int32)(y1 - y0) * (x - x0) / (x1 - x0);
    if (y >= waterY) continue;
    vFill(x, y, 1, waterY - y, !white);
    for (hy = y + (gap - (Int16)((x * slope / 2 + y + 1000 * gap) % gap)) % gap; hy + 2 < waterY; hy += gap)
      if (hy > y + 4) vFill(x, hy, 1, white ? 3 : 2, white);
    vFill(x, y, 1, 4, white);              // the cut edge
    vFill(x, y > vY0 ? y - 2 : y, 1, 2, !white);
  }
}
static void pine(Coord x, Coord foot, Int16 h) {
  Int16 i;
  for (i = 1; i <= 5; i++) {
    Coord top = foot - h + (Coord)((Int32)h * (i - 1) / 6), bot = foot - h + (Coord)((Int32)h * (i + 1) / 6), half = 6 + i * 4;
    Coord wx[3], wy[3], bx[3], by[3];
    wx[0] = x; wy[0] = top - 3; wx[1] = x + half + 3; wy[1] = bot + 2; wx[2] = x - half - 3; wy[2] = bot + 2;
    bx[0] = x; by[0] = top; bx[1] = x + half; by[1] = bot; bx[2] = x - half; by[2] = bot;
    polygon(wx, wy, 3, false);
    polygon(bx, by, 3, true);
  }
  vFill(x - 3, foot - h / 6, 7, h / 6 + 6, true);
}
static Coord pineX[6];
static Int16 pineH[6];
static void pines(void) { Int16 i; for (i = 0; i < 6; i++) pine(pineX[i], vY1 - 6, pineH[i]); }
static void nightWater(void) {   // the record's light on the water: the part that shimmers
  Int16 k, n = (vY1 - waterY - 10) / 8;
  UInt32 keep = vSeed;
  vSeed = 77 + (UInt32)(vStep & 3) * 13;
  vFill(sunX - 110, waterY + 4, 220, vY1 - waterY - 4, true);
  for (k = 0; k < n; k++) {
    Coord y = waterY + 10 + k * 8, half = 104 - k * (80 / (n ? n : 1)), x = sunX - half + rnd(13) - 6, end = x + half * 2;
    while (x < end) { Int16 len = 12 + rnd(18); span(x, x + len < end ? x + len : end, y, false); span(x, x + len < end ? x + len : end, y + 1, false);
                      if (k < n / 2) span(x + 1, x + len - 1 < end ? x + len - 1 : end, y + 2, false);
                      x += len + 6 + rnd(6); }
  }
  vSeed = keep;
}
static void drawNight(void) {
  Int16 a, i, h = vY1 - vY0;
  const char *s;
  vSeed = 2166136261UL;
  for (s = nArtist[0] && StrCompare(nArtist, "Radio") ? nArtist : nTitle; *s; s++) vSeed = (vSeed ^ (UInt8)*s) * 16777619UL;
  sunX = W / 2 + rnd(61) - 30; sunY = vY0 + h * 4 / 10 + rnd(21) - 10; waterY = vY0 + h * 78 / 100;
  vFill(0, vY0, W, h, true);
  { Int16 step = 10 + rnd(3) * 2, turn = rnd(step);   // the engraved sky
    for (a = turn; a < 360; a += step) {
      Coord x[3], y[3];
      x[0] = sunX; y[0] = sunY;
      x[1] = sunX + (Coord)(420 * icos(a) / 1024); y[1] = sunY - (Coord)(420 * isin(a) / 1024);
      x[2] = sunX + (Coord)(420 * icos(a + 4) / 1024); y[2] = sunY - (Coord)(420 * isin(a + 4) / 1024);
      polygon(x, y, 3, false);
    } }
  disc(sunX, sunY, 134, true);
  for (i = 0; i < 40; i++) {   // stars
    Int16 ang = rnd(181), r = 108 + rnd(22);
    Coord x = sunX + (Coord)(r * icos(ang) / 1024), y = sunY - (Coord)(r * isin(ang) / 1024), d = 2 + rnd(3);
    if (y >= vY0) vFill(x, y, d, d, false);
  }
  disc(sunX, sunY, 98, false);   // the record rising
  for (i = 90; i > 46; i -= 7) ring(sunX, sunY, i, 1 + (i % 3), true);
  disc(sunX, sunY, 38, true); ring(sunX, sunY, 29, 2, false); disc(sunX, sunY, 5, false);
  ridge(vY0 + h * 57 / 100, 14 + rnd(12), 52 + rnd(30), 3, 10, true);
  ridge(vY0 + h * 66 / 100, 14 + rnd(14), 70 + rnd(30), -3, 12, false);
  vFill(0, waterY, W, vY1 - waterY, true);
  vFill(0, waterY, W, 3, false);
  for (i = 0; i < 24; i++) { Coord x = rnd(W - 20), y = waterY + 8 + rnd(vY1 - waterY - 12); if (x + 30 < sunX - 110 || x > sunX + 110) span(x, x + 8 + rnd(18), y, false); }
  nightWater();
  for (i = 0; i < 6; i++) { Int16 in = (i % 3) * 30 + rnd(10); pineX[i] = i < 3 ? 22 + in : W - 22 - in; pineH[i] = 64 + rnd(70); }
  pines();
}

// ------------------------------------------------------------------ 4 spin: rings that seem to turn and do not
// Peripheral drift (after A. Kitaoka's "rotating snakes"): steps of black, dark gray, white, light gray around
// a ring make it seem to turn towards the dark-to-light side when you look next to it. Drawn once: no refreshes.
static const UInt8 kGray[4] = { 0, 85, 255, 170 };
static Int16 angle(Int16 dx, Int16 dy) {   // 0..4095 round the circle, close enough for segments
  Int32 ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy, a;
  if (!ax && !ay) return 0;
  a = ax > ay ? 512 * ay / ax : 1024 - 512 * ax / ay;
  if (dx < 0) a = 2048 - a;
  if (dy < 0) a = 4096 - a;
  return (Int16)(a & 4095);
}
static void wheel(Coord cx, Coord cy, Int16 r, Int16 way, const IndexedColorType *ink) {
  Int16 ringW = r / 4 < 14 ? r / 4 : r / 4 > 30 ? 30 : r / 4, dy;
  for (dy = -r; dy <= r; dy++) {
    Int16 half = isqrt((Int32)r * r - (Int32)dy * dy), dx, from = -half;
    UInt8 run = 255;
    if (cy + dy < vY0 || cy + dy >= vY1) continue;
    for (dx = -half; dx <= half + 1; dx++) {
      UInt8 c = 255;
      if (dx <= half) {
        Int16 d = isqrt((Int32)dx * dx + (Int32)dy * dy), ring = d / ringW;
        Int16 n = (ring * 2 + 1) * ringW / 7;   // groups of four round this ring, each about as long as wide
        if (n < 4) n = 4;
        {
          Int32 a = (Int32)angle(dx, dy) * n * 4 / 4096 + (ring & 1) * 2;   // neighbouring rings set off by half
          c = (UInt8)(((ring & 1) ^ (way < 0) ? 3 - (a & 3) : a) & 3);
        }
        if (d % ringW == 0 || d >= r - 1) c = 2;   // a thin white line between rings
      }
      if (c != run) {
        if (run != 255 && dx > from) {
          RectangleType rc;
          RctSetRectangle(&rc, cx + from, cy + dy, dx - from, 1);
          WinSetForeColor(ink[run]);
          WinDrawRectangle(&rc, 0);
        }
        run = c; from = dx;
      }
    }
  }
}
static void drawSpin(void) {
  IndexedColorType ink[4], old;
  Int16 i, h = vY1 - vY0, big, small;
  for (i = 0; i < 4; i++) { RGBColorType c; c.r = c.g = c.b = kGray[i]; c.index = 0; ink[i] = WinRGBToIndex(&c); }
  old = WinSetForeColor(ink[0]);
  big = (h < W ? h : W) / 2 - 34;
  small = (W / 2 - big) / 2 + 28;
  wheel(W / 2, vY0 + h / 2, big, 1, ink);
  for (i = 0; i < 4; i++)
    wheel(i & 1 ? W - small - 2 : small + 2, i & 2 ? vY1 - small - 2 : vY0 + small + 2, small, -1, ink);
  WinSetForeColor(old);
}

// ------------------------------------------------------------------ the backlight
// Palm OS sets the front light from PALM/light (0..24): a pulse writes another level and puts the old one back
static void lightWrite(Int16 level) {
  char t[8];
  StrPrintF(t, "%d\n", level);
  kWriteFile("/PALM", "/PALM/light", t, StrLen(t));
}
static void lightBack(void) { if (vLight >= 0) { lightWrite(vLight); vLight = -1; } }
static void lightPulse(void) {
  char t[8];
  Int16 now;
  if (!vPulse || vLight >= 0) return;
  firstLine("/PALM/light", t, sizeof(t));
  now = t[0] ? (Int16)StrAToI(t) : 0;
  if (now <= 0) return;   // the light is off: leave it dark
  vLight = now;
  lightWrite(now <= 18 ? now + 6 : now - 6);
  vLightAt = TimGetTicks();
}

// ------------------------------------------------------------------ the view
static void visDraw(Coord y0, Coord y1, UInt16 index) {
  Boolean fresh = StrCompare(vShown, nTitle) != 0 && nTitle[0];
  FileRef f;
  vY0 = y0; vY1 = y1;
  neg = false;
  if ((vStyle == VS_VINYL || vStyle == VS_NIGHT) && VFSFileOpen(vol, "/PALM/dark", vfsModeRead, &f) == errNone) {
    VFSFileClose(f);
    neg = true;
    vFill(0, y0, W, y1 - y0, false);   // the paper of the picture, so it stays paper
  }
  if (vStyle == VS_JUKE) { jukeLoad(index); if (fresh && vShown[0]) { kFill(0, y0, W, y1 - y0, false); drawJuke(); jukeRoll(); } else drawJuke(); }
  else if (vStyle == VS_VINYL) drawVinyl();
  else if (vStyle == VS_NIGHT) drawNight();
  else drawSpin();
  darkPic = neg; neg = false;   // only the picture: the song under it is inverted by the screen as usual
  if (fresh) { if (vShown[0]) lightPulse(); StrNCopy(vShown, nTitle, sizeof(vShown) - 1); vShown[sizeof(vShown) - 1] = 0; }
}
// while the picture is up: every few seconds, only the patch that moves (each repaint brings the next
// full-screen flash closer)
static void visTick(void) {
  static UInt32 last;
  UInt32 now = TimGetSeconds();
  // at least a second: two lipc calls close together could finish in the wrong order
  if (vLight >= 0 && TimGetTicks() - vLightAt >= SysTicksPerSecond()) lightBack();
  if (now - last < 6 || StrCompare(nState, "play")) return;
  last = now;
  neg = darkPic;
  if (vStyle == VS_VINYL) {
    if (armStep() != vArm) { vFill(0, vY0, W, vY1 - vY0, false); vStep++; drawVinyl(); neg = false; return; }
    vinylGlint(vStep, true); vStep++; vinylGlint(vStep, false); vinylArm();
  } else if (vStyle == VS_NIGHT) { vStep++; nightWater(); pines(); }   // the trees stand in front
  neg = false;
}
