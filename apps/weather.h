// The weather page: warnings, now, what to wear, sun, moon, air, pollen and seven days. Shared by the Weather app and
// Today (tap the weather there). weather.sh wrote PALM/Weather/full; the moon is worked out here. Include after kui.h,
// wxquote.h and sunpos.h.
#ifndef KWEATHER_H
#define KWEATHER_H
static UInt8 page;   // 0 Today, 1 the weather page
static void degree(Coord x, Coord y, Coord r) {   // a small ring for the big temperature
  RectangleType o;
  RctSetRectangle(&o, x, y, 2 * r, 2 * r);
  WinDrawRectangleFrame(roundFrame, &o);
  RctInsetRectangle(&o, 1);
  WinDrawRectangleFrame(roundFrame, &o);
}
static Coord weatherBottom;
static char fullBuf[1400];
static UInt32 fullSum;

static void fullLoad(void) {
  UInt16 i;
  if (!wqRead("/PALM/Weather/full", fullBuf, sizeof(fullBuf))) fullBuf[0] = 0;
  for (fullSum = 0, i = 0; fullBuf[i]; i++) fullSum = fullSum * 33 + (UInt8)fullBuf[i];
}
// field n (from 0) of the line at p, "" when it has none
static const char *field(const char *p, UInt16 n, char *out, UInt16 max) {
  UInt16 k = 0;
  while (n && *p && *p != '\n') if (*p++ == '|') n--;
  while (!n && *p && *p != '|' && *p != '\n' && k + 1 < max) out[k++] = *p++;
  out[k] = 0;
  return out;
}
static const char *lineOf(char tag, UInt16 nth) {   // the nth line starting "tag|"
  const char *p = fullBuf;
  while (p && *p) {
    if (p[0] == tag && p[1] == '|' && !nth--) return p;
    p = StrChr(p, '\n');
    if (p) p++;
  }
  return NULL;
}
static Int16 whole(const char *p, UInt16 n) {   // "5.4" -> 5, "-0.6" -> -1
  char t[16];
  const char *s = field(p, n, t, sizeof(t));
  Boolean neg = *s == '-';
  Int32 v = StrAToI(neg ? s + 1 : s);
  const char *dot = StrChr(s, '.');
  if (dot && dot[1] >= '5') v++;
  return (Int16)(neg ? -v : v);
}
static void banner(const char *text, Coord y) {
  kFill(8, y, W - 16, 26, true);
  kText("!", 16, y + 5, boldFont, true);
  kText(text, 30, y + 5, boldFont, true);
}
static void tile(Coord x, Coord y, Coord w, const char *head, const char *big, const char *small) {
  kFrame(x, y, w, 90, 2);
  kTextC(head, x + w / 2, y + 4, stdFont);
  if (big[0]) kTextC(big, x + w / 2, y + 30, boldFont);
  if (small[0]) kTextC(small, x + w / 2, y + 66, stdFont);
}
static void moon(Coord cx, Coord cy, Coord r, double phase) {   // phase 0 new .. 180 full .. 360, as seen in the north
  Int16 dy, dx;
  for (dy = -r; dy <= r; dy++) {
    Coord w = 0, t;
    while ((w + 1) * (w + 1) + dy * dy <= r * r) w++;
    t = (Coord)(w * kspCos(phase));
    for (dx = -w; dx <= w; dx++) {
      Boolean lit = phase <= 180 ? dx >= t : dx <= -t;
      if (!lit || dx == -w || dx == w) WinDrawPixel(cx + dx, cy + dy);
    }
  }
}
static const char *moonName(double p) {
  if (p < 12 || p > 348) return "new moon";
  if (p < 78) return "waxing sickle";
  if (p < 102) return "first quarter";
  if (p < 168) return "waxing";
  if (p < 192) return "full moon";
  if (p < 258) return "waning";
  if (p < 282) return "last quarter";
  return "waning sickle";
}
static void drawFull(void) {
  Weather wx;
  char t[80], a[24], b[24], top[24];
  const char *c, *d, *l;
  Coord y = KTITLE + 4, x, tw, cw;
  UInt16 i;
  Int16 feels = 0, wind = 0, pop = 0;
  Boolean have;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  fullLoad();
  top[0] = 0;
  if ((l = lineOf('u', 0))) { field(l, 1, a, sizeof(a)); if (StrLen(a) == 4) StrPrintF(top, "Updated %c%c:%s", a[0], a[1], a + 2); }
  kTitle("Weather", top);
  have = readWeather(&wx);
  c = lineOf('c', 0); d = lineOf('d', 0);
  if (!have) kText("No weather yet. Set your town in Home > Menu > Weather...", 12, y + 8, stdFont, false);
  for (i = 0; i < 2 && (l = lineOf('w', i)); i++) {
    char ev[48];
    field(l, 1, ev, sizeof(ev)); field(l, 2, a, sizeof(a));   // until: yyyy-mm-ddThh:mm, UTC
    if (c && StrLen(a) >= 16) {
      Int32 at = (Int32)StrAToI(a + 11) * 3600 + StrAToI(a + 14) * 60 + StrAToI(field(c, 4, b, sizeof(b)));
      at = ((at % 86400) + 86400) % 86400;
      StrPrintF(t, "%s until %ld:%s%ld", ev, at / 3600, at % 3600 < 600 ? "0" : "", at % 3600 / 60);
    } else StrCopy(t, ev);
    banner(t, y);
    y += 30;
  }
  if (have) {
    drawIconBig(wxIcon(wx.code), 14, y);
    StrPrintF(t, "%d", wx.temp);
    x = 110 + kDigitsW(t, 24, 6);
    kDigits(t, 110 + kDigitsW(t, 24, 6) / 2, y + 4, 24, 40, 6);
    degree(x + 5, y + 4, 5);
    kText(wxText(wx.code), x + 26, y + 22, boldFont, false);
    if (c) {
      static const char *const from[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
      feels = whole(c, 1); wind = whole(c, 2);
      StrPrintF(t, "Feels %d\xB0   Wind %s %d km/h", feels, from[((whole(c, 3) + 22) / 45) & 7], wind);
      kText(t, 110, y + 56, stdFont, false);
    }
    y += WX_ICON_BIG + 6;
    if (!c) feels = wx.temp;
    pop = d ? whole(d, 5) : 0;
    StrCopy(t, "Wear: ");
    StrCat(t, feels < 0 ? "winter coat, hat, gloves" : feels < 8 ? "warm coat" : feels < 15 ? "jacket" : feels < 22 ? "light jumper" : "T-shirt");
    if (wxWet(wx.code) || pop >= 50) StrCat(t, wind >= 40 ? ", rain jacket" : ", umbrella");
    if (wxIcon(wx.code) == WX_SNOW) StrCat(t, ", boots");
    kText(t, 14, y, boldFont, false);
    y += 24;
  }
  tw = (W - 16 - 12) / 4; x = 8;
  if (d) {
    char up[8], down[8];
    Int32 len;
    field(d, 7, up, sizeof(up)); field(d, 8, down, sizeof(down));
    StrPrintF(a, "%s %s", up, down);
    len = (StrAToI(down) * 60 + (StrLen(down) == 5 ? StrAToI(down + 3) : 0)) - (StrAToI(up) * 60 + (StrLen(up) == 5 ? StrAToI(up + 3) : 0));
    tile(x, y, tw, "Sun", "", "");
    kTextC(up, x + tw / 2, y + 26, boldFont);
    kTextC(down, x + tw / 2, y + 46, boldFont);
    if (len > 0) { StrPrintF(b, "%ld h %ld m", len / 60, len % 60); kTextC(b, x + tw / 2, y + 68, stdFont); }
  } else tile(x, y, tw, "Sun", "-", "");
  x += tw + 4;
  {
    double days = ((double)(TimGetSeconds() - 2082844800UL) - 947182440.0) / 86400.0, p;
    days -= (double)(Int32)(days / 29.530588853) * 29.530588853;
    p = days / 29.530588853 * 360.0;
    tile(x, y, tw, "Moon", "", "");
    moon(x + tw / 2, y + 44, 15, p);
    kTextC(moonName(p), x + tw / 2, y + 66, stdFont);
  }
  x += tw + 4;
  a[0] = b[0] = 0;
  if ((l = lineOf('a', 0))) {
    Int16 q = whole(l, 1);
    StrPrintF(a, "%d", q);
    StrCopy(b, q <= 20 ? "good" : q <= 40 ? "fair" : q <= 60 ? "moderate" : q <= 80 ? "poor" : "very poor");
  }
  tile(x, y, tw, "Air", l ? a : "-", b);
  x += tw + 4;
  a[0] = b[0] = 0;
  if (l) {
    static const char *const pn[5] = { "grass", "birch", "alder", "mugwort", "ragweed" };
    Int16 most = 0, k = 0;
    for (i = 0; i < 5; i++) { Int16 v = whole(l, 2 + i); if (v > most) { most = v; k = i; } }
    StrCopy(a, most == 0 ? "none" : most < 10 ? "low" : most < 50 ? "medium" : "high");
    if (most) StrCopy(b, pn[k]);
  }
  tile(x, y, tw, "Pollen", l ? a : "-", b);
  y += 100;
  cw = (W - 8) / 7;
  for (i = 0; i < 7 && (d = lineOf('d', i)) && y + 120 <= H; i++) {
    Coord cx = 4 + i * cw + cw / 2;
    field(d, 1, a, sizeof(a));
    if (i == 0 || StrLen(a) < 10) StrCopy(b, "Today");
    else StrCopy(b, kDay[DayOfWeek((Int16)StrAToI(a + 5), (Int16)StrAToI(a + 8), (Int16)StrAToI(a))]);
    kTextC(b, cx, y, boldFont);
    drawIcon(wxIcon(whole(d, 2)), cx - WX_ICON / 2, y + 18);
    StrPrintF(t, "%d\xB0", whole(d, 3)); kTextC(t, cx, y + 62, boldFont);
    StrPrintF(t, "%d\xB0", whole(d, 4)); kTextC(t, cx, y + 82, stdFont);
    StrPrintF(t, "%d%%", whole(d, 5)); kTextC(t, cx, y + 104, stdFont);
  }
}
#endif
