// wxquote.h: today's weather and the quote of the day, shared by the lock screen (Lock) and Today.
// weather.sh writes /PALM/Weather/now and /PALM/Weather/days; quotes come from /PALM/quotes.txt or the list here.
// Draws in double coordinates. Uses PalmOS.h and VFSMgr.h.
#ifndef WXQUOTE_H
#define WXQUOTE_H
#include "wx_icons.h"

static Boolean wqRead(const char *path, char *buf, UInt16 max) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got > 0;
}

// weather.sh writes /PALM/Weather/now: "<WMO code> <temp> <max> <min> <rain hour or -1> <HHMM fetched>"
typedef struct { Int16 code, temp, max, min, rain, at; } Weather;

static Boolean readInts(const char *p, Int16 *v, UInt16 n) {
  UInt16 i;
  for (i = 0; i < n; i++) {
    Boolean neg = false, any = false;
    Int16 x = 0;
    while (*p == ' ') p++;
    if (*p == '-') { neg = true; p++; }
    while (*p >= '0' && *p <= '9') { x = x * 10 + (*p++ - '0'); any = true; }
    if (!any) return false;
    v[i] = neg ? -x : x;
  }
  return true;
}

static Boolean readWeather(Weather *wx) {
  char buf[64];
  return wqRead("/PALM/Weather/now", buf, sizeof(buf)) && readInts(buf, &wx->code, 6);
}

static UInt16 wxIcon(Int16 c) {
  if (c == 0) return WX_SUN;
  if (c <= 2) return WX_PART;
  if (c == 3) return WX_CLOUD;
  if (c == 45 || c == 48) return WX_FOG;
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return WX_SNOW;
  if (c >= 95) return WX_STORM;
  return WX_RAIN;
}

static Boolean wxWet(Int16 c) { return (c >= 51 && c <= 67) || (c >= 80 && c <= 82) || c >= 95; }   // raining now

static const char *wxText(Int16 c) {
  if (c == 0) return "clear";
  if (c == 1) return "mostly clear";
  if (c == 2) return "partly cloudy";
  if (c == 3) return "cloudy";
  if (c == 45 || c == 48) return "fog";
  if (c >= 51 && c <= 57) return "drizzle";
  if ((c >= 61 && c <= 67) || (c >= 80 && c <= 82)) return "rain";
  if ((c >= 71 && c <= 77) || c == 85 || c == 86) return "snow";
  return "thunderstorm";
}

static void drawIconSized(const UInt8 *d, Coord size, Coord x0, Coord y0) {   // anti-aliased, black on white
  RGBColorType c, old;
  Coord x, y;
  WinSetForeColorRGB(NULL, &old);
  for (y = 0; y < size; y++) for (x = 0; x < size; x++) {
    UInt8 a = d[y * ((size + 1) / 2) + x / 2];
    a = (x & 1) ? (a & 15) : (a >> 4);
    if (!a) continue;
    c.r = c.g = c.b = (UInt8)(255 - a * 17);
    WinSetForeColorRGB(&c, NULL);
    WinDrawPixel(x0 + x, y0 + y);
  }
  WinSetForeColorRGB(&old, NULL);
}
static void drawIcon(UInt16 k, Coord x, Coord y) { drawIconSized(wx_icon_data + wx_icon_off[k], WX_ICON, x, y); }
static void drawIconBig(UInt16 k, Coord x, Coord y) { drawIconSized(wx_icon_big_data + wx_icon_big_off[k], WX_ICON_BIG, x, y); }

static void triangle(Coord x, Coord y, Boolean up) {   // 11 px wide, centered on y
  Coord i;
  for (i = 0; i < 6; i++) WinDrawLine(x + 5 - i, up ? y - 3 + i : y + 3 - i, x + 5 + i, up ? y - 3 + i : y + 3 - i);
}

// one line under the clock: icon, temperature, "cloudy · ▲9° ▼3° · rain from 4 pm"; returns its height
static Coord drawWeather(Coord w, Coord y, UInt16 fmt) {
  Weather wx;
  char t[12], a[48], hi[8], lo[8], b[40];
  Coord tw, aw, hw, lw, bw, total, x, mid;
  if (!readWeather(&wx)) return 0;
  StrPrintF(t, "%d\xB0", wx.temp);
  StrCopy(a, wxText(wx.code));
  StrCat(a, "  \xB7  ");
  StrPrintF(hi, "%d\xB0", wx.max);
  StrPrintF(lo, "%d\xB0", wx.min);
  b[0] = 0;
  if (wx.rain >= 0 && !wxWet(wx.code)) {
    char tm[timeStringLength];
    TimeToAscii((UInt8)wx.rain, 0, fmt, tm);
    if (!Use24HourFormat(fmt)) {   // "4:00 pm" -> "4 pm"
      Char *colon = StrChr(tm, ':');
      if (colon && colon[1] == '0' && colon[2] == '0') MemMove(colon, colon + 3, StrLen(colon + 3) + 1);
    }
    StrPrintF(b, "  \xB7  rain from %s", tm);
  }
  FntSetFont(largeBoldFont); tw = FntCharsWidth(t, StrLen(t));
  FntSetFont(stdFont);
  aw = FntCharsWidth(a, StrLen(a)); hw = FntCharsWidth(hi, StrLen(hi)); lw = FntCharsWidth(lo, StrLen(lo));
  bw = FntCharsWidth(b, StrLen(b));
  total = WX_ICON + 8 + tw + 12 + aw + 14 + hw + 8 + 14 + lw + bw;
  x = (w - total) / 2;
  if (x < 4) x = 4;
  mid = y + WX_ICON / 2;
  drawIcon(wxIcon(wx.code), x, y);
  x += WX_ICON + 8;
  FntSetFont(largeBoldFont);
  WinDrawChars(t, StrLen(t), x, mid - FntCharHeight() / 2);
  x += tw + 12;
  FntSetFont(stdFont);
  { Coord ty = mid - FntCharHeight() / 2, ay = ty + FntBaseLine() - 7;
    WinDrawChars(a, StrLen(a), x, ty); x += aw;
    triangle(x, ay, true); x += 14;
    WinDrawChars(hi, StrLen(hi), x, ty); x += hw + 8;
    triangle(x, ay, false); x += 14;
    WinDrawChars(lo, StrLen(lo), x, ty); x += lw;
    WinDrawChars(b, StrLen(b), x, ty); }
  return WX_ICON + 4;
}

// quote of the day: /PALM/quotes.txt ("text|author" a line, Windows-1252) if it exists, otherwise these
static const char *quotes[] = {
  "Wer andere kennt, ist klug. Wer sich selbst kennt, ist weise.|Laozi",
  "Es ist nicht genug zu wissen, man muss auch anwenden; es ist nicht genug zu wollen, man muss auch tun.|Goethe",
  "Habe Mut, dich deines eigenen Verstandes zu bedienen!|Kant",
  "Es irrt der Mensch, solang er strebt.|Goethe",
  "Der Worte sind genug gewechselt, lasst mich auch endlich Taten sehn!|Goethe",
  "Ernst ist das Leben, heiter ist die Kunst.|Schiller",
  "Die Axt im Haus erspart den Zimmermann.|Schiller",
  "Wer nichts wei\xDF, muss alles glauben.|Marie von Ebner-Eschenbach",
  "Wer nichts als Chemie versteht, versteht auch die nicht recht.|Lichtenberg",
  "Ich wei\xDF nicht, ob es besser wird, wenn es anders wird. Aber es muss anders werden, wenn es gut werden soll.|Lichtenberg",
  "Die Grenzen meiner Sprache bedeuten die Grenzen meiner Welt.|Wittgenstein",
  "Humor ist, wenn man trotzdem lacht.|Otto Julius Bierbaum",
  "Ich wei\xDF, dass ich nichts wei\xDF.|Sokrates",
  "Nicht weil es schwer ist, wagen wir es nicht, sondern weil wir es nicht wagen, ist es schwer.|Seneca",
  "Das Gl\xFC" "ck deines Lebens h\xE4ngt von der Beschaffenheit deiner Gedanken ab.|Marc Aurel",
  "Edel sei der Mensch, hilfreich und gut!|Goethe",
  "Gut Ding will Weile haben.|Sprichwort",
};
#define NQUOTES (sizeof(quotes) / sizeof(quotes[0]))

// the n-th line of quotes.txt into buf, or false
static Boolean fileQuote(UInt32 day, char *buf, UInt16 max) {
  static char file[2048];
  UInt16 lines = 0, i, k;
  char *p;
  if (!wqRead("/PALM/quotes.txt", file, sizeof(file))) return false;
  for (p = file; *p; p++) if (*p == '\n' && p[1]) lines++;
  lines++;
  k = (UInt16)(day % lines);
  for (p = file, i = 0; *p && i < k; p++) if (*p == '\n') i++;
  for (i = 0; *p && *p != '\n' && *p != '\r' && i < max - 1; i++) buf[i] = *p++;
  buf[i] = 0;
  return StrChr(buf, '|') != NULL;
}

// the quote of the day: text in quotation marks, and "- author"
static Boolean quoteOfDay(UInt32 day, char *text, UInt16 tmax, char *who, UInt16 wmax) {
  char q[256];
  Char *bar;
  if (!fileQuote(day, q, sizeof(q))) StrNCopy(q, quotes[day % NQUOTES], sizeof(q) - 1);
  q[sizeof(q) - 1] = 0;
  if ((bar = StrChr(q, '|')) == NULL) return false;
  *bar = 0;
  if (StrLen(q) + 3 > tmax || StrLen(bar + 1) + 3 > wmax) return false;
  StrPrintF(who, "\x96 %s", bar + 1);
  StrPrintF(text, "\x84%s\x93", q);
  return true;
}

// draws the quote above the footer, bottom at yBottom; returns its top
static Coord drawQuote(Coord w, Coord yBottom, UInt32 day) {
  char line[260], who[64];
  const Char *p;
  Coord lh, maxW = w - 64, y, nl = 0, i;
  UInt16 starts[6], lens[6];
  if (!quoteOfDay(day, line, sizeof(line), who, sizeof(who))) return yBottom;
  FntSetFont(stdFont);
  lh = FntLineHeight();
  for (p = line; *p && nl < 4; ) {   // word wrap, at most four lines
    UInt16 n = FntWordWrap(p, maxW);
    starts[nl] = (UInt16)(p - line); lens[nl] = n;
    while (n > 0 && p[n - 1] == ' ') { n--; lens[nl] = n; }
    nl++;
    p += FntWordWrap(p, maxW);
  }
  y = yBottom - (nl + 1) * lh - 4;
  for (i = 0; i < nl; i++) WinDrawChars(line + starts[i], lens[i], (w - FntCharsWidth(line + starts[i], lens[i])) / 2, y + i * lh);
  WinDrawChars(who, StrLen(who), (w - FntCharsWidth(who, StrLen(who))) / 2, y + nl * lh + 4);
  return y;
}


// the three days of /PALM/Weather/days: code, max, min each; returns how many
static UInt16 readDays(Int16 d[3][3]) {
  char buf[96], *p = buf;
  UInt16 n = 0;
  if (!wqRead("/PALM/Weather/days", buf, sizeof(buf))) return 0;
  while (n < 3 && *p) {
    if (!readInts(p, d[n], 3)) break;
    n++;
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  return n;
}
#endif
