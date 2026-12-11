// Lock: the sleep screen of PumpkinOS on Kindle. Shown when the power button puts the Kindle to sleep
// (libkindle -> hard key 7 -> SysHandleEvent), left on the next press (hard key 8). E-ink keeps the picture
// without power: time, date, today's weather, the next Date Book events, a quote of the day and the Nextcloud
// sync status.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "sections.h"
#include "DateDB.h"
#include "pin.h"
#include "wx_icons.h"

#define MAXNEXT 5

typedef struct { DateType date; TimeType start; char title[48]; } NextEvent;

static const char *dayName[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *monthName[] = { "", "January", "February", "March", "April", "May", "June", "July",
  "August", "September", "October", "November", "December" };

// ------------------------------------------------------------------ big seven-segment digits
//  segments: 0 top, 1 top right, 2 bottom right, 3 bottom, 4 bottom left, 5 top left, 6 middle
static const UInt8 segs[10] = { 0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f };

static void bar(Coord x, Coord y, Coord w, Coord h) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  WinDrawRectangle(&r, h < w ? h / 2 : w / 2);   // rounded ends
}

static void digit(Coord x, Coord y, Coord w, Coord h, Coord t, UInt8 d) {
  UInt8 s = segs[d];
  Coord g = t / 3, half = h / 2;
  if (s & 0x01) bar(x + g, y, w - 2 * g, t);
  if (s & 0x02) bar(x + w - t, y + g, t, half - g);
  if (s & 0x04) bar(x + w - t, y + half + g / 2, t, half - g);
  if (s & 0x08) bar(x + g, y + h - t, w - 2 * g, t);
  if (s & 0x10) bar(x, y + half + g / 2, t, half - g);
  if (s & 0x20) bar(x, y + g, t, half - g);
  if (s & 0x40) bar(x + g, y + half - t / 2, w - 2 * g, t);
}

// ------------------------------------------------------------------ data
static UInt16 nextEvents(NextEvent *out) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadOnly);
  DateTimeType now;
  DateType today;
  UInt32 todayDays;
  UInt16 i, n = 0;
  if (!db) return 0;
  TimSecondsToDateTime(TimGetSeconds(), &now);
  today.year = now.year - firstYear; today.month = now.month; today.day = now.day;
  todayDays = DateToDays(today);
  for (i = 0; i < DmNumRecords(db); i++) {
    ApptDBRecordType r;
    MemHandle h;
    UInt32 days;
    Boolean timed;
    UInt16 j;
    if (ApptGetRecord(db, i, &r, &h) != errNone) continue;
    days = DateToDays(r.when->date);
    timed = r.when->startTime.hours != 0xff;
    // today's events still to come (or running), and the next 7 days
    if (days >= todayDays && days <= todayDays + 7 &&
        !(days == todayDays && timed && (r.when->endTime.hours < now.hour ||
          (r.when->endTime.hours == now.hour && r.when->endTime.minutes < now.minute)))) {
      NextEvent e;
      e.date = r.when->date;
      e.start = r.when->startTime;
      StrNCopy(e.title, r.description ? r.description : "", sizeof(e.title) - 1);
      e.title[sizeof(e.title) - 1] = 0;
      // insert sorted by date and time (untimed first on their day)
      for (j = n; j > 0; j--) {
        NextEvent *p = &out[j - 1];
        UInt32 pd = DateToDays(p->date);
        UInt16 pt = p->start.hours == 0xff ? 0 : p->start.hours * 60 + p->start.minutes + 1;
        UInt16 et = timed ? e.start.hours * 60 + e.start.minutes + 1 : 0;
        if (pd < days || (pd == days && pt <= et)) break;
        if (j < MAXNEXT) out[j] = *p;
      }
      if (j < MAXNEXT) { out[j] = e; if (n < MAXNEXT) n++; }
    }
    MemHandleUnlock(h);
  }
  DmCloseDatabase(db);
  return n;
}

static Boolean readFile(const char *path, char *buf, UInt16 max) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got > 0;
}

static void syncStatus(char *out, UInt16 max) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  char buf[80], *nl, *colon;
  out[0] = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  if (VFSFileOpen(vol, "/PALM/Nextcloud/status", vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  if ((nl = StrChr(buf, '\n')) != NULL) *nl = 0;
  if (!StrNCompare(buf, "ok ", 3)) {   // "ok 13:47: 7 collections, 0 sent" -> "Synced 13:47"
    if ((colon = StrStr(buf, ": ")) != NULL) *colon = 0;
    StrPrintF(out, "Synced %s", buf + 3);
  } else if (buf[0]) {
    StrCopy(out, "Sync error");
  }
}

// ------------------------------------------------------------------ PIN entry (when a PIN is set in Home)
static Boolean entering;      // the keypad is shown
static Pad pad;
static UInt16 wrong;
static UInt32 waitUntil, lastTouch;
static char padMsg[48];

static void drawPad(void) {
  RectangleType r;
  Coord w, h;
  DateTimeType now;
  char t[24];
  WinGetDisplayExtent(&w, &h);
  RctSetRectangle(&r, 0, 0, w, h);
  WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
  WinEraseRectangle(&r, 0);
  TimSecondsToDateTime(TimGetSeconds(), &now);
  TimeToAscii(now.hour, now.minute, PrefGetPreference(prefTimeFormat), t);
  FntSetFont(boldFont);
  WinDrawChars(t, StrLen(t), (w - FntCharsWidth(t, StrLen(t))) / 2, 1);
  pad.x = (w - padWidth()) / 2;
  pad.y = 14;
  if (waitUntil > TimGetSeconds()) StrPrintF(padMsg, "Too many tries. Wait %lu s.", waitUntil - TimGetSeconds());
  padDraw(&pad, "Enter PIN", padMsg);
}

static Boolean padInput(Coord x, Coord y) {   // true when the right PIN was entered
  UInt16 t;
  lastTouch = TimGetSeconds();
  if (waitUntil > TimGetSeconds()) { drawPad(); return false; }
  t = padTap(&pad, x, y);
  padMsg[0] = 0;
  if (t == 2) {
    if (pinCheck(pad.entered)) return true;
    wrong++;
    StrCopy(padMsg, "Wrong PIN");
    if (wrong % 5 == 0) waitUntil = TimGetSeconds() + 30;
    pad.entered[0] = 0;
  }
  if (t) padDraw(&pad, "Enter PIN", padMsg);   // only the keypad: no full-screen redraw per tap
  return false;
}

static Boolean awake;          // woken by the power button, waiting for the swipe
static Boolean touchWake;      // Home menu ▸ Wake by swipe: the touchscreen stays on while locked
static Coord swipeY = -1;      // where a swipe from the bottom started (standard coordinates), -1: none
static Int16 openApp = -1;     // the app to open once unlocked (dock swipe), -1: back to where we were

static Boolean fileExists(const char *path) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

static void requestWake(void) {   // libkindle wakes the Kindle (front light back) when this file appears
  UInt16 vol;
  UInt32 it = vfsIteratorStart;
  if (VFSVolumeEnumerate(&vol, &it) == errNone) { VFSDirCreate(vol, "/PALM"); VFSFileCreate(vol, "/PALM/wake"); }
}

static void launchOpenApp(void) {   // hard button event: SysHandleEvent leaves the app to start after Lock
  EventType k;
  if (openApp < 0) return;
  MemSet(&k, sizeof(k), 0);
  k.eType = keyDownEvent;
  k.data.keyDown.chr = vchrHard1 + openApp;
  k.data.keyDown.modifiers = commandKeyMask;
  SysHandleEvent(&k);
}

static void swallowPenUp(void) {   // the tap that unlocked must not reach the app underneath
  EventType e;
  UInt32 until = TimGetTicks() + SysTicksPerSecond();
  do { EvtGetEvent(&e, 10); } while (e.eType != penUpEvent && TimGetTicks() < until);
}

// ------------------------------------------------------------------ drawing (double-density coordinates)
// ------------------------------------------------------------------ weather and quote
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
  return readFile("/PALM/Weather/now", buf, sizeof(buf)) && readInts(buf, &wx->code, 6);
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

static void drawIcon(UInt16 k, Coord x0, Coord y0) {   // anti-aliased, black on white
  const UInt8 *d = wx_icon_data + wx_icon_off[k];
  RGBColorType c, old;
  Coord x, y;
  WinSetForeColorRGB(NULL, &old);
  for (y = 0; y < WX_ICON; y++) for (x = 0; x < WX_ICON; x++) {
    UInt8 a = d[y * ((WX_ICON + 1) / 2) + x / 2];
    a = (x & 1) ? (a & 15) : (a >> 4);
    if (!a) continue;
    c.r = c.g = c.b = (UInt8)(255 - a * 17);
    WinSetForeColorRGB(&c, NULL);
    WinDrawPixel(x0 + x, y0 + y);
  }
  WinSetForeColorRGB(&old, NULL);
}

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
  if (wx.rain >= 0) {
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
  if (!readFile("/PALM/quotes.txt", file, sizeof(file))) return false;
  for (p = file; *p; p++) if (*p == '\n' && p[1]) lines++;
  lines++;
  k = (UInt16)(day % lines);
  for (p = file, i = 0; *p && i < k; p++) if (*p == '\n') i++;
  for (i = 0; *p && *p != '\n' && *p != '\r' && i < max - 1; i++) buf[i] = *p++;
  buf[i] = 0;
  return StrChr(buf, '|') != NULL;
}

// draws the quote above the footer, bottom at yBottom; returns its top
static Coord drawQuote(Coord w, Coord yBottom, UInt32 day) {
  char q[256], line[160], who[64];
  Char *bar;
  const Char *p;
  Coord lh, maxW = w - 64, y, nl = 0, i;
  UInt16 starts[6], lens[6];
  if (!fileQuote(day, q, sizeof(q))) StrNCopy(q, quotes[day % NQUOTES], sizeof(q) - 1);
  q[sizeof(q) - 1] = 0;
  if ((bar = StrChr(q, '|')) == NULL) return yBottom;
  *bar = 0;
  StrPrintF(who, "\x96 %s", bar + 1);
  StrPrintF(line, "\x84%s\x93", q);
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

static void center(const char *s, FontID font, Coord w, Coord y) {
  FntSetFont(font);
  WinDrawChars(s, StrLen(s), (w - FntCharsWidth(s, StrLen(s))) / 2, y);
}

static void draw(void) {
  RectangleType r;
  Coord w, h, x, y, dw, dh, t, total, footY, quoteY, dayW, timeW;
  DateTimeType now;
  NextEvent next[MAXNEXT];
  UInt16 n, i, hour, fmt = PrefGetPreference(prefTimeFormat);
  Boolean h24 = Use24HourFormat(fmt);
  char s[96], dayStr[MAXNEXT][12], timeStr[MAXNEXT][timeStringLength + 4];
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);

  WinGetDisplayExtent(&w, &h);
  RctSetRectangle(&r, 0, 0, w, h);
  WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
  WinEraseRectangle(&r, 0);
  TimSecondsToDateTime(TimGetSeconds(), &now);

  // date
  StrPrintF(s, "%s, %u %s", dayName[DayOfWeek(now.month, now.day, now.year)], now.day, monthName[now.month]);
  center(s, largeBoldFont, w, 14);

  // time: big digits
  hour = now.hour;
  if (!h24) { hour = hour % 12; if (hour == 0) hour = 12; }
  dw = 52; dh = 96; t = 12;
  total = (hour >= 10 ? 4 : 3) * (dw + 16) + 22 - 16;
  x = (w - total) / 2;
  y = 48;
  if (hour >= 10) { digit(x, y, dw, dh, t, hour / 10); x += dw + 16; }
  digit(x, y, dw, dh, t, hour % 10); x += dw + 16;
  bar(x + 3, y + dh / 3 - 6, 12, 12);   // colon
  bar(x + 3, y + 2 * dh / 3 - 6, 12, 12);
  x += 22 + 4;
  digit(x, y, dw, dh, t, now.minute / 10); x += dw + 16;
  digit(x, y, dw, dh, t, now.minute % 10); x += dw + 6;
  if (!h24) {
    FntSetFont(boldFont);
    WinDrawChars(now.hour < 12 ? "am" : "pm", 2, x, y + dh - FntCharHeight() + 2);
  }

  // today's weather (when a place is set in Home > Menu > Weather...)
  y = 160;
  y += drawWeather(w, y, fmt);

  // the footer, then the quote above it: the events get what is left between
  footY = h - 2 * FntLineHeight() - ((awake || touchWake) ? 88 : 14);
  FntSetFont(stdFont);
  quoteY = drawQuote(w, footY - 10, TimGetSeconds() / 86400);   // a new one every day
  for (x = 16; x < w - 16; x += 6) WinDrawPixel(x, footY - 8);
  // next events
  for (x = 16; x < w - 16; x += 6) WinDrawPixel(x, y);   // dotted rule, as in the launcher footer
  y += 12;
  FntSetFont(boldFont);
  WinDrawChars("Next", 4, 16, y);
  y += FntLineHeight() + 6;
  n = nextEvents(next);
  FntSetFont(stdFont);
  { UInt16 room = (UInt16)((quoteY - 8 - y) / (FntLineHeight() + 6));   // only as many as fit above the quote
    if (n > room) n = room; }
  // columns as wide as their longest entry ("Tomorrow", "Wednesday", "12:30 pm")
  dayW = timeW = 0;
  for (i = 0; i < n; i++) {
    DateType today;
    UInt32 dd;
    today.year = now.year - firstYear; today.month = now.month; today.day = now.day;
    dd = DateToDays(next[i].date) - DateToDays(today);
    if (dd == 0) StrCopy(dayStr[i], "Today");
    else if (dd == 1) StrCopy(dayStr[i], "Tomorrow");
    else StrCopy(dayStr[i], dayName[DayOfWeek(next[i].date.month, next[i].date.day, next[i].date.year + firstYear)]);   // within a week
    if (next[i].start.hours != 0xff) TimeToAscii(next[i].start.hours, next[i].start.minutes, fmt, timeStr[i]);
    else StrCopy(timeStr[i], "all day");
    FntSetFont(boldFont);
    if (FntCharsWidth(dayStr[i], StrLen(dayStr[i])) > dayW) dayW = FntCharsWidth(dayStr[i], StrLen(dayStr[i]));
    FntSetFont(stdFont);
    if (FntCharsWidth(timeStr[i], StrLen(timeStr[i])) > timeW) timeW = FntCharsWidth(timeStr[i], StrLen(timeStr[i]));
  }
  FntSetFont(stdFont);
  if (n == 0) { WinDrawChars("Nothing in the next 7 days", 26, 16, y); y += FntLineHeight() + 4; }
  for (i = 0; i < n; i++) {
    FntSetFont(boldFont);
    WinDrawChars(dayStr[i], StrLen(dayStr[i]), 16, y);
    FntSetFont(stdFont);
    WinDrawChars(timeStr[i], StrLen(timeStr[i]), 16 + dayW + 16, y);
    WinDrawTruncChars(next[i].title, StrLen(next[i].title), 16 + dayW + 16 + timeW + 16, y, w - (16 + dayW + 16 + timeW + 16) - 12);
    y += FntLineHeight() + 6;
  }

  // footer: sync status and battery (run.sh writes /PALM/battery as "<percent> <charging 0|1>")
  syncStatus(s, sizeof(s) - 1);
  {
    char bat[32];
    if (readFile("/PALM/battery", bat, sizeof(bat))) {
      UInt16 v = 0, j = 0;
      while (bat[j] >= '0' && bat[j] <= '9') v = v * 10 + (bat[j++] - '0');
      if (j > 0 && v <= 100) {
        char line[96];
        StrPrintF(line, "%s %u%%", (bat[j] == ' ' && bat[j + 1] == '1') ? "Charging" : "Battery", v);
        if (s[0]) { StrCat(line, "  \xB7  "); StrNCat(line, s, sizeof(line) - 1); }
        StrCopy(s, line);
      }
    }
  }
  { char owner[24], line[120];   // Home > Set up > Your name
    if (readFile("/PALM/owner", owner, sizeof(owner))) {
      Char *nl = StrChr(owner, '\n');
      if (nl) *nl = 0;
      if (owner[0]) { StrPrintF(line, "%s's Palm", owner); if (s[0]) { StrCat(line, "  \xB7  "); StrNCat(line, s, sizeof(line) - 1); } StrNCopy(s, line, sizeof(s) - 1); s[sizeof(s) - 1] = 0; }
    } }
  FntSetFont(stdFont);
  if (s[0]) center(s, stdFont, w, footY);
  if (awake || touchWake) {   // a big button at the bottom (a swipe up from there works too)
    RectangleType b;
    RctSetRectangle(&b, (w - 260) / 2, h - 78, 260, 56);
    WinDrawRectangleFrame(roundFrame, &b);
    RctInsetRectangle(&b, -1);
    WinDrawRectangleFrame(roundFrame, &b);
    FntSetFont(largeBoldFont);
    WinDrawChars("Unlock", 6, (w - FntCharsWidth("Unlock", 6)) / 2, h - 78 + (56 - FntCharHeight()) / 2);
  } else {
    center("Locked. Press the power button to wake.", stdFont, w, h - FntLineHeight() - 8);
  }
  WinSetCoordinateSystem(prev);
}

// ------------------------------------------------------------------ app
static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); if (entering) drawPad(); else draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: if (entering) drawPad(); else draw(); return true;
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  UInt16 area;
  if (cmd != sysAppLaunchCmdNormalLaunch && cmd != sysAppLaunchCmdCustomBase) return 0;
  // custom launch: Home at the start of Palm OS, when a PIN is set: ask for it at once
  entering = cmd == sysAppLaunchCmdCustomBase && pinIsSet();
  awake = false; swipeY = -1; openApp = -1;
  touchWake = fileExists("/PALM/touchwake");
  MemSet(&pad, sizeof(pad), 0);
  padMsg[0] = 0;
  lastTouch = TimGetSeconds();
  area = PINGetInputAreaState();
  FrmGotoForm(LockForm);
  for (;;) {
    EvtGetEvent(&e, (entering ? 5 : 60) * SysTicksPerSecond());
    if (e.eType == appStopEvent) break;
    if (e.eType == keyDownEvent) {
      if (e.data.keyDown.chr == vchrHard8) {          // woken up (power key again): wait for the swipe
        awake = true; entering = false; swipeY = -1; lastTouch = TimGetSeconds();
        draw();
      } else if (e.data.keyDown.chr == vchrHard7) {   // back to sleep
        awake = false; entering = false; pad.entered[0] = 0; swipeY = -1; openApp = -1;
        touchWake = fileExists("/PALM/touchwake");
        draw();
      } else if (e.data.keyDown.chr >= vchrHard1 && e.data.keyDown.chr <= vchrHard4 && (awake || touchWake) && !entering) {
        // pen down on a dock button: a swipe up from it opens that app. The pen moves outside the app, so
        // follow it with EvtGetPen until the button is let go (key up; libpumpkin dia.c releases it on pen up).
        Int16 n = e.data.keyDown.chr - vchrHard1;
        Int16 x0, y0, x, y, top = 0x7fff;
        Coord w, h;
        Boolean down;
        UInt32 until = TimGetTicks() + 5 * SysTicksPerSecond();
        EventType m;
        EvtGetPen(&x0, &y0, &down);
        for (;;) {
          EvtGetEvent(&m, 2);
          EvtGetPen(&x, &y, &down);
          if ((x != x0 || y != y0) && y < top) top = y;
          if ((m.eType == keyUpEvent || m.eType == penUpEvent) && until > TimGetTicks() + 10) until = TimGetTicks() + 10;   // a moment more for the pen up
          if (TimGetTicks() > until) break;
        }
        WinGetDisplayExtent(&w, &h);
        y = top;
        if (y <= h - h / 5) {
          openApp = n;
          if (!awake) { requestWake(); awake = true; }   // woken by touch: tell libkindle
          if (!pinIsSet()) { if (openApp < 0) break; launchOpenApp(); continue; }   // Lock stops on the appStopEvent it queues
          entering = true; pad.entered[0] = 0; padMsg[0] = 0; lastTouch = TimGetSeconds();
          drawPad();
        }
      }
      continue;                                     // every other key is ignored while locked
    }
    if (e.eType == nilEvent) {                      // keep the clock right until the Kindle sleeps
      if (entering && TimGetSeconds() - lastTouch > 60) { entering = false; pad.entered[0] = 0; }   // no PIN typed: back to the clock
      if (entering) { if (waitUntil > TimGetSeconds() - 2) drawPad(); } else draw();
      continue;
    }
    if (e.eType == penDownEvent) {
      if (entering) {
        lastTouch = TimGetSeconds();
        if (padInput(e.screenX, e.screenY)) { swallowPenUp(); if (openApp < 0) break; launchOpenApp(); entering = false; continue; }   // right PIN: unlocked
        continue;
      }
      if (awake || touchWake) {                     // a tap on Unlock, or a swipe starting in the lower third
        Coord w, h;
        WinGetDisplayExtent(&w, &h);
        swipeY = e.screenY > h * 2 / 3 ? e.screenY : -1;
        if (e.screenY >= h - 42 && e.screenX >= w / 2 - 70 && e.screenX <= w / 2 + 70) {   // the Unlock button (standard coordinates)
          openApp = -1;
          swipeY = -1;
          if (!awake) { requestWake(); awake = true; }
          swallowPenUp();
          if (!pinIsSet()) break;
          entering = true; pad.entered[0] = 0; padMsg[0] = 0; lastTouch = TimGetSeconds();
          drawPad();
        }
      }
      continue;
    }
    if ((e.eType == penMoveEvent || e.eType == penUpEvent) && swipeY >= 0 && (awake || touchWake) && !entering) {
      Coord w, h;
      WinGetDisplayExtent(&w, &h);
      if (swipeY - e.screenY >= h / 5) {             // swiped far enough up from the handle
        openApp = -1;
        swipeY = -1;
        if (!awake) { requestWake(); awake = true; }   // woken by touch: tell libkindle
        if (e.eType != penUpEvent) swallowPenUp();
        if (!pinIsSet()) { if (openApp < 0) break; launchOpenApp(); continue; }   // Lock stops on the appStopEvent it queues
        entering = true; pad.entered[0] = 0; padMsg[0] = 0; lastTouch = TimGetSeconds();
        drawPad();
        continue;
      }
      if (e.eType == penUpEvent) swipeY = -1;
      continue;
    }
    if (e.eType == penUpEvent || e.eType == penMoveEvent) continue;
    if (SysHandleEvent(&e)) continue;
    if (MenuHandleEvent(NULL, &e, &err)) continue;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // a calm sleep screen: no Graffiti box
      StatHide();                                  // and no dock: the whole screen is the lock screen
      FrmSetActiveForm(frm);
      FrmSetEventHandler(frm, handler);
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  StatShow();
  PINSetInputAreaState(area);
  return 0;
}

#include "Datebook.h"
// DateDB.c references the Date Book preferences; the lock screen only reads records
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}
