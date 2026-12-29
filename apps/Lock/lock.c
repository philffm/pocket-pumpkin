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
#include "../wxquote.h"
#include "../agenda.h"
#include "../depline.h"
#include "../nowline.h"
#include "qrcodegen.h"
#include "../emergency.h"
#include "../lockart.h"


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

// ------------------------------------------------------------------ the emergency pass (../emergency.h)
// Shown over the lock screen or the PIN pad; nothing on it leads anywhere but back there.
static Boolean showPass;
static Boolean emHas;          // there is one
static char emText[EM_MAX];
static void emButton(const char *s, Coord x, Coord y, Coord bw, Coord bh) {   // white on black, in the caller's coordinates
  RectangleType b;
  FontID old = FntSetFont(boldFont);
  RctSetRectangle(&b, x, y, bw, bh);
  WinDrawRectangle(&b, 6);
  WinDrawInvertedChars(s, StrLen(s), x + (bw - FntCharsWidth(s, StrLen(s))) / 2, y + (bh - FntCharHeight()) / 2);
  FntSetFont(old);
}
static void drawPass(void) {   // the whole screen, with Done at the bottom
  RectangleType r;
  Coord w, h;
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
  WinGetDisplayExtent(&w, &h);
  RctSetRectangle(&r, 0, 0, w, h);
  WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
  WinScreenLock(winLockCopy);
  emDraw(emText, w, h);
  RctSetRectangle(&r, 12, h - 46, 108, 40);
  WinDrawRectangleFrame(roundFrame, &r);
  RctInsetRectangle(&r, -1);
  WinDrawRectangleFrame(roundFrame, &r);
  FntSetFont(largeBoldFont);
  WinDrawChars("Done", 4, 66 - FntCharsWidth("Done", 4) / 2, h - 26 - FntCharHeight() / 2);
  WinScreenUnlock();
  WinSetCoordinateSystem(prev);
}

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
  if (emHas) emButton("Emergency", w / 2 - 48, h - 30, 96, 22);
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
static Boolean powerSave;      // Home menu ▸ Power saving: the Kindle really sleeps; no clock, no Unlock button
static UInt32 lockedAt;        // shown instead of the clock
static Coord swipeY = -1;      // where a swipe from the bottom started (standard coordinates), -1: none
static Coord nowY = -1;        // top of the Pause/Play row (double coordinates), -1: not shown
static Boolean nowSoon;        // tapped: draw again in a moment, when audio.sh has done it
static Int16 openApp = -1;     // the app to open once unlocked (dock swipe), -1: back to where we were

static Boolean fileExists(const char *path) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

// run.sh lets the Kindle sleep while this file exists (power saving), and keeps it awake otherwise
static void setAsleep(Boolean on) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  if (on) { VFSDirCreate(vol, "/PALM"); VFSFileCreate(vol, "/PALM/asleep"); }
  else VFSFileDelete(vol, "/PALM/asleep");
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

static void toggleMusic(void) {   // a line for audio.sh
  UInt16 vol;
  UInt32 it = vfsIteratorStart, size = 0;
  FileRef f;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  if (VFSFileOpen(vol, "/PALM/Audio/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, "/PALM/Audio/request") != errNone || VFSFileOpen(vol, "/PALM/Audio/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, 7, "toggle\n", NULL);
  VFSFileClose(f);
}

// booktext.sh reading the books: "done|total", shown in the footer
static char indexShown[40];
static void indexing(char *out) {
  char s[24], *bar;
  out[0] = 0;
  if (!wqRead("/PALM/Search/indexing", s, sizeof(s)) || (bar = StrChr(s, '|')) == NULL) return;
  *bar++ = 0;
  if ((bar[0] >= '0' && bar[0] <= '9')) { char *nl = StrChr(bar, '\n'); if (nl) *nl = 0; StrPrintF(out, "Indexing books %s/%s", s, bar); }
}

// ------------------------------------------------------------------ drawing (double-density coordinates)
static void center(const char *s, FontID font, Coord w, Coord y) {
  FntSetFont(font);
  WinDrawChars(s, StrLen(s), (w - FntCharsWidth(s, StrLen(s))) / 2, y);
}


// ------------------------------------------------------------------ the clock of the lock screen
// PALM/Widgets/lockclock (System > Home and lock screen > Widgets > Clock and date > Style): one word. exact is the big digits, the default. The others do
// not claim the minute: words says the time to the quarter, arc puts the sun on the day (to the half hour), hand has only an hour
// hand and quarter dots, bar fills 24 blocks, part says early morning, noon, evening. none draws no clock. Apart from exact the
// screen is only drawn again when the picture would change (every 15 or 30 minutes), so the e-ink panel rests.
enum { LC_EXACT, LC_WORDS, LC_ARC, LC_HAND, LC_BAR, LC_PART, LC_NONE };
static const char *const lcWord[] = { "exact", "words", "arc", "hand", "bar", "part", "none" };
static UInt8 lockClock(void) {
  char b[16];
  UInt16 i, k;
  if (!wqRead("/PALM/Widgets/lockclock", b, sizeof(b))) return LC_EXACT;
  for (k = 0; b[k] && b[k] != '\n' && b[k] != ' '; k++) ;
  b[k] = 0;
  for (i = 0; i <= LC_NONE; i++) if (!StrCompare(b, lcWord[i])) return (UInt8)i;
  return LC_EXACT;
}
static UInt32 lockSig(UInt8 st, UInt32 secs) {   // changes when the picture of that clock would change
  if (st == LC_EXACT) return secs / 60;
  if (st == LC_ARC) return secs / 1800;
  return (secs + 450) / 900;
}
// sin of k * 7.5 degrees, times 1000 (the hands and ticks only stand on multiples of 7.5)
static Int16 s75(Int16 k) {
  static const Int16 tab[13] = { 0, 130, 259, 383, 500, 609, 707, 793, 866, 924, 966, 991, 1000 };
  Int16 q, r;
  k = (Int16)(((k % 48) + 48) % 48);
  q = k / 12; r = k % 12;
  return q == 0 ? tab[r] : q == 1 ? tab[12 - r] : q == 2 ? -tab[r] : -tab[12 - r];
}
static Int16 c75(Int16 k) { return s75((Int16)(k + 12)); }
static void disc(Coord cx, Coord cy, Coord r, Boolean black) {   // a round one, in rows (a big corner radius of a rectangle gives an octagon)
  RectangleType b;
  Coord dy, half;
  for (dy = -r; dy <= r; dy++) {
    for (half = r; half > 0 && (Int32)half * half + (Int32)dy * dy > (Int32)r * r + r; half--) ;
    RctSetRectangle(&b, cx - half, cy + dy, 2 * half + 1, 1);
    if (black) WinDrawRectangle(&b, 0); else WinEraseRectangle(&b, 0);
  }
}
static void ring(Coord cx, Coord cy, Coord r, Coord t) { disc(cx, cy, r, true); disc(cx, cy, r - t, false); }
static void thick(Coord x1, Coord y1, Coord x2, Coord y2, Coord t) {   // a line t thick, as a row of small discs
  Coord dx = x2 - x1, dy = y2 - y1, n = dx < 0 ? -dx : dx, i, m = dy < 0 ? -dy : dy;
  if (m > n) n = m;
  if (n == 0) n = 1;
  for (i = 0; i <= n; i += (t > 2 ? t / 3 : 1)) disc(x1 + (Coord)((Int32)dx * i / n), y1 + (Coord)((Int32)dy * i / n), t / 2, true);
}
static const char *const hourWord[12] = { "twelve", "one", "two", "three", "four", "five", "six", "seven", "eight", "nine", "ten", "eleven" };
static void quarterOf(const DateTimeType *now, Int16 *hh, Int16 *q) {   // to the nearest quarter: 7:12 is a quarter past 7
  *hh = now->hour; *q = (now->minute + 7) / 15;
  if (*q == 4) { *q = 0; *hh = (Int16)(*hh + 1); }
}
static const char *partOf(UInt16 hour, UInt8 *idx) {
  UInt8 p = hour < 5 ? 0 : hour < 9 ? 1 : hour < 12 ? 2 : hour < 14 ? 3 : hour < 18 ? 4 : hour < 22 ? 5 : 0;
  static const char *const nm[6] = { "Night", "Early morning", "Morning", "Noon", "Afternoon", "Evening" };
  *idx = p;
  return nm[p];
}
// draws the clock between y0 and y0 + 112 (double coordinates), centred in w
static void drawLockClock(UInt8 st, Coord w, Coord y0, const DateTimeType *now) {
  Int16 hh, q, k;
  Coord cx = w / 2, cy, r, i;
  char s[40];
  quarterOf(now, &hh, &q);
  if (st == LC_WORDS) {
    const char *h = hourWord[(hh + (q == 3 ? 1 : 0)) % 12];
    if (now->minute % 15) center("ABOUT", stdFont, w, y0 + 2);
    StrCopy(s, q == 0 ? "" : q == 1 ? "a quarter past" : q == 2 ? "half past" : "a quarter to");
    if (s[0]) { center(s, largeBoldFont, w, y0 + 22); center(h, largeBoldFont, w, y0 + 58); }
    else { StrPrintF(s, "%s o'clock", h); center(s, largeBoldFont, w, y0 + 42); }
  } else if (st == LC_ARC) {
    Int16 half = (Int16)((now->hour * 60 + now->minute) / 30);   // 0..47
    Int16 pos = half < 12 ? 0 : half > 36 ? 24 : (Int16)(half - 12);   // 6:00 to 18:00 in half hours; at night it waits at an end
    Boolean day = half >= 12 && half <= 36;
    Coord R = (w - 80) / 2, sx, sy;
    if (R > 84) R = 84;   // the arc must fit between the date and the weather
    cy = y0 + 104;
    thick(cx - R - 8, cy, cx + R + 8, cy, 3);
    for (i = 0; i <= 12; i++) {   // a tick for every hour from 6 to 18, a long one at noon
      Int16 a = (Int16)(24 - 2 * i);   // 180 degrees down to 0, in 7.5 steps
      Coord l = i == 6 ? 18 : 9;
      thick(cx + (Coord)((Int32)(R - l) * c75(a) / 1000), cy - (Coord)((Int32)(R - l) * s75(a) / 1000),
            cx + (Coord)((Int32)(R + 4) * c75(a) / 1000), cy - (Coord)((Int32)(R + 4) * s75(a) / 1000), i == 6 ? 4 : 2);
    }
    k = (Int16)(24 - pos);
    sx = cx + (Coord)((Int32)R * c75(k) / 1000); sy = cy - (Coord)((Int32)R * s75(k) / 1000);
    if (day) { disc(sx, sy, 11, true); for (i = 0; i < 8; i++) thick(sx + (Coord)(17 * c75(i * 6) / 1000), sy - (Coord)(17 * s75(i * 6) / 1000), sx + (Coord)(25 * c75(i * 6) / 1000), sy - (Coord)(25 * s75(i * 6) / 1000), 3); }
    else ring(sx, sy, 11, 3);   // the night: a ring waits at the end
  } else if (st == LC_HAND) {
    r = 46; cx = w / 2; cy = y0 + 50;
    ring(cx, cy, r, 4);
    for (i = 0; i < 12; i++) disc(cx + (Coord)((Int32)(r - 10) * c75(i * 4) / 1000), cy - (Coord)((Int32)(r - 10) * s75(i * 4) / 1000), i % 3 == 0 ? 4 : 2, true);
    k = (Int16)((hh % 12) * 4 + q);   // a quarter of an hour is 7.5 degrees
    thick(cx, cy, cx + (Coord)((Int32)(r - 18) * s75(k) / 1000), cy - (Coord)((Int32)(r - 18) * c75(k) / 1000), 8);
    disc(cx, cy, 6, true);
    for (i = 0; i < 3; i++) { disc(cx - 20 + i * 20, y0 + 106, 6, true); if (i >= q) disc(cx - 20 + i * 20, y0 + 106, 3, false); }   // lit: a full dot; the others are rings
  } else if (st == LC_BAR) {
    Coord bw = (w - 28) / 12, x, y;
    FntSetFont(stdFont);
    for (i = 0; i < 24; i++) {
      RectangleType b;
      x = 14 + (i % 12) * bw; y = y0 + 4 + (i / 12) * 58;
      RctSetRectangle(&b, x, y, bw - 4, 30);
      if (i < hh) WinDrawRectangle(&b, 3);   // the hours gone
      else WinDrawRectangleFrame(rectangleFrame, &b);
      if (i == hh && q > 0) { Int16 j; for (j = 0; j < q; j++) { RectangleType sl; RctSetRectangle(&sl, x + 1 + j * (bw - 6) / 4, y + 1, (bw - 6) / 4 - 1, 28); WinDrawRectangle(&sl, 0); } }
    }
    { static const UInt8 mark[4] = { 0, 6, 12, 18 };
      for (i = 0; i < 4; i++) { StrPrintF(s, "%u", mark[i]); WinDrawChars(s, StrLen(s), 14 + (mark[i] % 12) * bw + 2, y0 + 4 + (mark[i] / 12) * 58 + 32); } }
  } else if (st == LC_PART) {
    UInt8 p;
    const char *nm = partOf(now->hour, &p);
    Coord hy = y0 + 66, lift = p == 3 ? 24 : (p == 2 || p == 4) ? 12 : 0;
    thick(cx - 70, hy, cx + 70, hy, 3);
    if (p == 0) { disc(cx, y0 + 34, 20, true); disc(cx + 9, y0 + 30, 17, false); }   // the night: a moon
    else {
      Coord sy = hy - lift;
      disc(cx, sy, 20, true);
      if (lift == 0) { RectangleType cut; RctSetRectangle(&cut, cx - 24, hy + 1, 48, 24); WinEraseRectangle(&cut, 0); }   // half a sun on the horizon
      for (i = 0; i < 7; i++) { Int16 a = (Int16)(i * 4); if (lift == 0 && (a == 0 || a == 24)) continue;   // the rays above
        thick(cx + (Coord)(28 * c75(a) / 1000), sy - (Coord)(28 * s75(a) / 1000), cx + (Coord)(38 * c75(a) / 1000), sy - (Coord)(38 * s75(a) / 1000), 3); }
    }
    center(nm, largeBoldFont, w, y0 + 78);
  }
}

// ------------------------------------------------------------------ night stand: locked, lying on its side
// PALM/nightstand: "1" the Kindle turned to the left, "2" to the right (System > Settings, or Turn here). The
// picture is made sideways in an offscreen window and turned pixel by pixel. Not with power saving (no clock).
static UInt8 night;          // 0 upright
static Boolean onSide;       // the whole picture is turned (Quick settings): no sideways screen of its own then
static void readNight(void) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  char c = 0;
  night = 0;
  onSide = false;
  if (powerSave || VFSVolumeEnumerate(&vol, &it) != errNone) return;
  if (VFSFileOpen(vol, "/PALM/rotate", vfsModeRead, &f) == errNone) {   // the whole picture lies on its side already
    char t[4] = { 0 };
    VFSFileRead(f, 3, t, &got);
    VFSFileClose(f);
    if (StrAToI(t) == 90 || StrAToI(t) == 270) { onSide = true; return; }
    it = vfsIteratorStart;
  }
  if (VFSFileOpen(vol, "/PALM/nightstand", vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, 1, &c, &got);
  VFSFileClose(f);
  night = c == '1' ? 1 : c == '2' ? 2 : 0;
}
static void turnNight(void) {   // upright -> left -> right -> upright
  UInt16 vol;
  UInt32 it = vfsIteratorStart, put;
  FileRef f;
  char c;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  night = (night + 1) % 3;
  VFSFileDelete(vol, "/PALM/nightstand");
  c = '0' + night;
  if (night && VFSFileCreate(vol, "/PALM/nightstand") == errNone && VFSFileOpen(vol, "/PALM/nightstand", vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, 1, &c, &put);
    VFSFileClose(f);
  }
}
static void nightButton(const char *label, Coord x, Coord y, Coord bw) {
  RectangleType b;
  RctSetRectangle(&b, x, y, bw, 52);
  WinDrawRectangleFrame(roundFrame, &b);
  RctInsetRectangle(&b, -1);
  WinDrawRectangleFrame(roundFrame, &b);
  FntSetFont(largeBoldFont);
  WinDrawChars(label, StrLen(label), x + (bw - FntCharsWidth(label, StrLen(label))) / 2, y + (52 - FntCharHeight()) / 2);
}
static void drawNight(Coord w, Coord h) {
  Coord lw = h, lh = w, x, y, dw = 84, dh = 160, t = 20, total, hour;
  WinHandle screen = WinGetDrawWindow(), off;
  DateTimeType now;
  NextEvent next[MAXNEXT];
  Boolean h24 = Use24HourFormat(PrefGetPreference(prefTimeFormat));
  char s[96];
  Err err;
  off = WinCreateOffscreenWindow(lw, lh, nativeFormat, &err);
  if (!off) return;
  WinSetDrawWindow(off);
  { RectangleType r; RctSetRectangle(&r, 0, 0, lw, lh); WinEraseRectangle(&r, 0); }
  TimSecondsToDateTime(TimGetSeconds(), &now);
  StrPrintF(s, "%s, %u %s", dayName[DayOfWeek(now.month, now.day, now.year)], now.day, monthName[now.month]);
  center(s, largeBoldFont, lw, 18);
  hour = now.hour;
  if (!h24) { hour = hour % 12; if (hour == 0) hour = 12; }
  total = (hour >= 10 ? 4 : 3) * (dw + 20) + 34 - 20;
  x = (lw - total) / 2; y = 68;
  if (hour >= 10) { digit(x, y, dw, dh, t, hour / 10); x += dw + 20; }
  digit(x, y, dw, dh, t, hour % 10); x += dw + 20;
  bar(x + 5, y + dh / 3 - 10, 20, 20);
  bar(x + 5, y + 2 * dh / 3 - 10, 20, 20);
  x += 34;
  digit(x, y, dw, dh, t, now.minute / 10); x += dw + 20;
  digit(x, y, dw, dh, t, now.minute % 10);
  y = 250;
  if (depLine(s)) { center(s, largeBoldFont, lw, y); y += 36; }
  { char song[140];
    if (nowLine(song, 128)) { FntSetFont(boldFont); nowFit(song, lw - 40); center(song, boldFont, lw, y); }
  else if (nextEvents(next)) {
    FntSetFont(stdFont);
    WinDrawTruncChars(next[0].title, StrLen(next[0].title), (lw - (FntCharsWidth(next[0].title, StrLen(next[0].title)) < lw - 40 ? FntCharsWidth(next[0].title, StrLen(next[0].title)) : lw - 40)) / 2, y, lw - 40);
  } }
  { char on[4], who[100], line[130];   // one line here: the number is what counts
    if (emGet(emText, 'O', 0, on, sizeof(on)) && emGet(emText, 'P', 0, who, sizeof(who))) {
      char *tab = StrChr(who, '\t');
      StrPrintF(line, "In an emergency call %s", tab && tab[1] ? tab + 1 : who);
      center(line, boldFont, lw, lh - 96);
    } }
  if ((awake || touchWake) && emHas) nightButton("SOS", lw / 2 - 262, lh - 66, 96);
  if (awake || touchWake) { nightButton("Unlock", lw / 2 - 150, lh - 66, 200); nightButton("Turn", lw / 2 + 70, lh - 66, 100); }
  else center("Press the power button to wake.", stdFont, lw, lh - 30);
  WinSetDrawWindow(screen);
  { Coord lx, ly, n, i;   // turn it onto the screen a row at a time: only the dark pixels need drawing
    static Coord dark[2048];
    IndexedColorType paper;
    WinSetDrawWindow(off); paper = WinGetPixel(0, 0);
    for (ly = 0; ly < lh; ly++) {
      WinSetDrawWindow(off);
      for (lx = 0, n = 0; lx < lw && n < 2048; lx++) if (WinGetPixel(lx, ly) != paper) dark[n++] = lx;
      if (!n) continue;
      WinSetDrawWindow(screen);
      for (i = 0; i < n; i++)
        if (night == 1) WinDrawPixel(w - 1 - ly, dark[i]); else WinDrawPixel(ly, h - 1 - dark[i]);
    }
  }
  WinSetDrawWindow(screen);
  WinDeleteWindow(off, false);
}
// a tap on the sideways screen (double coordinates): 1 Unlock, 2 Turn, 0 nothing
static UInt16 nightTap(Coord px, Coord py, Coord w, Coord h) {
  Coord lx = night == 1 ? py : h - 1 - py, ly = night == 1 ? w - 1 - px : px;
  if (ly < w - 76 || ly > w - 4) return 0;
  if (emHas && lx >= h / 2 - 270 && lx < h / 2 - 162) return 3;
  if (lx >= h / 2 - 158 && lx < h / 2 + 58) return 1;
  if (lx >= h / 2 + 62 && lx < h / 2 + 182) return 2;
  return 0;
}

static Boolean slimFoot;   // under a book cover: lower buttons, so the cover gets the room
static void lockFooter(Coord w, Coord h) {   // the bottom of the lock screen: the hint, or the Unlock button, SOS and Turn
  if (powerSave) {
    center("Locked. Press the power button.", stdFont, w, h - FntLineHeight() - 8);
  } else if (awake || touchWake) {   // a big button at the bottom (a swipe up from there works too)
    RectangleType b;
    Coord bh = slimFoot ? 44 : 56, by = h - bh - (slimFoot ? 10 : 22), sh = slimFoot ? 40 : 48, sy = by + (bh - sh) / 2;
    { Coord uw = emHas ? 170 : 260; RctSetRectangle(&b, (w - uw) / 2, by, uw, bh); }
    WinDrawRectangleFrame(roundFrame, &b);
    RctInsetRectangle(&b, -1);
    WinDrawRectangleFrame(roundFrame, &b);
    FntSetFont(largeBoldFont);
    WinDrawChars("Unlock", 6, (w - FntCharsWidth("Unlock", 6)) / 2, by + (bh - FntCharHeight()) / 2);
    if (emHas) emButton("SOS", 8, sy, 72, sh);
    if (!onSide) {
      FntSetFont(boldFont);   // Turn: lay it on its side
      RctSetRectangle(&b, w - 62, sy, 56, sh);
      WinDrawRectangleFrame(roundFrame, &b);
      WinDrawChars("Turn", 4, w - 34 - FntCharsWidth("Turn", 4) / 2, sy + sh / 2 - FntCharHeight() / 2);
    }
  } else {
    center("Locked. Press the power button to wake.", stdFont, w, h - FntLineHeight() - 8);
  }
}

// Settings > Lock picture: /PALM/lockart "1".."8", "d" a different one each day, no file: the usual lock screen
static UInt16 readArt(void) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  char c = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, "/PALM/lockart", vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, 1, &c, &got);
  VFSFileClose(f);
  if (artFromChar(c)) return artFromChar(c);
  if (c == 'd') return 1 + (TimGetSeconds() / 86400) % ART_COUNT;
  return 0;
}
// While Reader has a book open (PALM/Reader/reading) and books.sh made its cover (PALM/Reader/cache/cover, a KIM1 picture of
// at most 390 x 412, 16 grays; shrunk if the room is less), the lock screen shows the cover instead of the pattern.
#define ART_COVER 200
static Boolean readCover(void) { return fileExists("/PALM/Reader/reading") && fileExists("/PALM/Reader/cache/cover"); }
static void drawCover(Coord w, Coord top) {   // the cover centred above the strip that starts at top
  UInt16 vol, err, pw, ph, rowb, rb2 = 0, r;
  UInt32 it = vfsIteratorStart, size = 0, got = 0;
  FileRef f;
  UInt8 *d, *bits;
  BitmapType *bmp;
  RectangleType fr;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, "/PALM/Reader/cache/cover", vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if (size < 11 || size > 100000 || (d = MemPtrNew(size)) == NULL) { VFSFileClose(f); return; }
  VFSFileRead(f, size, d, &got);
  VFSFileClose(f);
  pw = (UInt16)(d[4] << 8 | d[5]); ph = (UInt16)(d[6] << 8 | d[7]);
  rowb = ((pw + 3) / 4) * 2;
  if (got == size && d[0] == 'K' && d[8] == 4 && pw >= 24 && pw <= w && ph >= 24 && ph <= 600 && size >= (UInt32)10 + (UInt32)rowb * ph) {
    Coord room = top - 16, nh = ph > room ? room : ph, nw = (Coord)((Int32)pw * nh / ph);
    if (nh >= 24 && (bmp = BmpCreate3(nw, nh, 0, kDensityDouble, 4, false, 0, NULL, &err)) != NULL) {
      bits = (UInt8 *)BmpGetBits(bmp);
      if (bits) {
        Coord x = (w - nw) / 2, y = (top - nh) / 2, c;
        BmpGetDimensions(bmp, NULL, NULL, &rb2);
        for (r = 0; r < (UInt16)nh; r++) {
          const UInt8 *from = d + 10 + (UInt32)rowb * (UInt32)((Int32)r * ph / nh);
          UInt8 *to = bits + (UInt32)r * rb2;
          if (nh == ph) { MemMove(to, from, rowb); continue; }
          for (c = 0; c < nw; c++) {   // two pixels a byte, the left one in the high half
            Coord sc = (Coord)((Int32)c * pw / nw);
            UInt8 v = (sc & 1) ? from[sc / 2] & 0x0f : from[sc / 2] >> 4;
            if (c & 1) to[c / 2] |= v; else to[c / 2] = v << 4;
          }
        }
        WinDrawBitmap(bmp, x, y);
        RctSetRectangle(&fr, x - 2, y - 2, nw + 4, nh + 4);
        WinDrawRectangleFrame(simpleFrame, &fr);
      }
      BmpDelete(bmp);
    }
  }
  MemPtrFree(d);
}
static void drawArtScreen(UInt16 art, Coord w, Coord h) {   // the pattern, and a white strip with the date, the time and the footer
  RectangleType r;
  DateTimeType now;
  char s[96], on[4], who[100], when[timeStringLength + 4];
  UInt16 fmt = PrefGetPreference(prefTimeFormat);
  Boolean em = emGet(emText, 'O', 0, on, sizeof(on)) && emGet(emText, 'P', 0, who, sizeof(who));   // Emergency > On the picture
  Coord lh = FntLineHeight(), top = h - 175 - (em ? 40 : 0), emY;
  slimFoot = art == ART_COVER;
  if (slimFoot) {   // one line with date and time, then the footer
    FontID old = FntSetFont(largeBoldFont);
    Coord big = FntCharHeight();
    FntSetFont(old);
    top = h - (big + 20) - (!powerSave && (awake || touchWake) ? 60 : lh + 12) - (em ? 2 * lh + 14 : 0);
  }
  WinScreenLock(winLockCopy);   // many strokes: show the picture once, finished
  if (art == ART_COVER) drawCover(w, top); else artDraw(art, w, h);
  RctSetRectangle(&r, 0, top, w, h - top);
  WinEraseRectangle(&r, 0);
  RctSetRectangle(&r, 0, top, w, 4);
  WinDrawRectangle(&r, 0);
  TimSecondsToDateTime(TimGetSeconds(), &now);
  StrPrintF(s, "%s, %u %s", dayName[DayOfWeek(now.month, now.day, now.year)], now.day, monthName[now.month]);
  if (!slimFoot) center(s, largeBoldFont, w, top + 14);
  { char at[timeStringLength + 16];
    if (powerSave) { TimSecondsToDateTime(lockedAt, &now); TimeToAscii(now.hour, now.minute, fmt, when); StrPrintF(at, "Locked at %s", when); }
    else TimeToAscii(now.hour, now.minute, fmt, at);
    if (!slimFoot) { center(at, largeBoldFont, w, top + 14 + lh + 10); emY = top + 14 + 2 * (lh + 10) + 8; }
    else {
      FontID f = largeBoldFont, old;
      StrCat(s, " \xB7 "); StrCat(s, at);
      old = FntSetFont(f);
      if (FntCharsWidth(s, StrLen(s)) > w - 8) { f = boldFont; FntSetFont(f); }
      emY = top + 10 + FntCharHeight() + 8;
      FntSetFont(old);
      center(s, f, w, top + 10);
    } }
  if (em) {
    char line[130], *tab = StrChr(who, '\t');
    if (tab) *tab = ' ';
    StrPrintF(line, "In an emergency call %s", who);
    emBox(14, emY, w - 28, 2 * lh + 8, false);
    emWrap(line, 22, emY + 4, w - 44, boldFont, 2, false);
  }
  WinScreenUnlock();
  lockFooter(w, h);
  slimFoot = false;
}

static UInt8 lockStyle;       // the clock look read at the last draw
static UInt32 lockDrawnSig;   // what it showed
// Family on the charger: apps/Family writes /PALM/Family/today (day <days>, asof HH:MM, p|name|events, open|..., pin|..);
// while the Kindle charges the lock screen shows it where "Next" would be. Stale (another day) or not charging: nothing.
static Boolean charging(void) {   // run.sh writes /PALM/battery as "<percent> <charging 0|1>"
  char bat[32];
  UInt16 j = 0;
  if (!wqRead("/PALM/battery", bat, sizeof(bat))) return false;
  while (bat[j] >= '0' && bat[j] <= '9') j++;
  return j > 0 && bat[j] == ' ' && bat[j + 1] == '1';
}
#define FAMLINES 8
static UInt16 famCard(char lines[FAMLINES][110], char *asof, const DateTimeType *now) {
  char buf[760], *p = buf, *nl;
  DateType today;
  UInt16 n = 0;
  if (!charging() || !wqRead("/PALM/Family/today", buf, sizeof(buf))) return 0;
  today.year = now->year - firstYear; today.month = now->month; today.day = now->day;
  if (StrNCompare(buf, "day ", 4) || (UInt32)StrAToI(buf + 4) != DateToDays(today)) return 0;
  asof[0] = 0;
  while (*p && n < FAMLINES) {
    nl = StrChr(p, '\n'); if (nl) *nl = 0;
    if (!StrNCompare(p, "asof ", 5)) { StrNCopy(asof, p + 5, 7); asof[7] = 0; }
    else if (!StrNCompare(p, "p|", 2)) {   // "Mia: events"
      char *bar = StrChr(p + 2, '|');
      if (bar) { *bar = 0; StrPrintF(lines[n++], "%s: %s", p + 2, bar + 1); }
    }
    else if (!StrNCompare(p, "open|", 5)) StrPrintF(lines[n++], "Open: %s", p + 5);
    else if (!StrNCompare(p, "pin|", 4)) StrPrintF(lines[n++], "Pinned: %s", p + 4);
    if (!nl) break;
    p = nl + 1;
  }
  return n;
}

static void draw(void) {   // with power saving the picture is made once and stays while the Kindle sleeps
  RectangleType r;
  Coord w, h, x, y, dw, dh, t, total, footY, quoteY, dayW, timeW;
  DateTimeType now;
  NextEvent next[MAXNEXT];
  UInt16 n, i, hour, fmt = PrefGetPreference(prefTimeFormat);
  Boolean h24 = Use24HourFormat(fmt);
  char s[96], dayStr[MAXNEXT][12], timeStr[MAXNEXT][timeStringLength + 4], famLines[FAMLINES][110], famAsof[8];
  UInt16 famN = 0;
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);

  WinGetDisplayExtent(&w, &h);
  RctSetRectangle(&r, 0, 0, w, h);
  WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
  WinEraseRectangle(&r, 0);
  readNight();
  nowY = -1;
  if (night) {
    WinScreenLock(winLockCopy);
    drawNight(w, h);
    WinScreenUnlock();
    WinSetCoordinateSystem(prev);
    return;
  }
  { UInt16 art = readCover() ? ART_COVER : readArt();
    if (art) { drawArtScreen(art, w, h); WinSetCoordinateSystem(prev); return; } }
  TimSecondsToDateTime(TimGetSeconds(), &now);
  lockStyle = lockClock();
  lockDrawnSig = lockSig(lockStyle, TimGetSeconds());

  // date
  StrPrintF(s, "%s, %u %s", dayName[DayOfWeek(now.month, now.day, now.year)], now.day, monthName[now.month]);
  center(s, largeBoldFont, w, 14);

  if (powerSave) {   // no clock: a sleeping Kindle can't keep one right
    char when[timeStringLength + 4];
    DateTimeType at;
    TimSecondsToDateTime(lockedAt, &at);
    TimeToAscii(at.hour, at.minute, fmt, when);
    StrPrintF(s, "Locked at %s", when);
    center(s, stdFont, w, 56);
    y = 96;
  } else if (lockStyle != LC_EXACT) {   // an abstract clock, or none
    if (lockStyle != LC_NONE) drawLockClock(lockStyle, w, 48, &now);
    y = lockStyle == LC_NONE ? 60 : 168;
  } else {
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
    y = 160;
  }

  // today's weather (when a place is set in Home > Menu > Weather...)
  y += drawWeather(w, y, fmt);
  { char dep[96];   // the next train to work, or home (Departures)
    if (!powerSave && depLine(dep)) { center(dep, boldFont, w, y); y += 30; } }
  { char song[140];   // what Listen plays, with Pause or Play while the screen takes taps
    UInt16 playing = powerSave ? 0 : nowLine(song, 128);
    if (playing && (awake || touchWake)) {
      const char *what = playing == 1 ? "Pause" : "Play";
      RectangleType b;
      FntSetFont(boldFont);
      RctSetRectangle(&b, 16, y + 2, 96, 34);
      WinDrawRectangleFrame(roundFrame, &b);
      WinDrawChars(what, StrLen(what), 64 - FntCharsWidth(what, StrLen(what)) / 2, y + 19 - FntCharHeight() / 2);
      nowFit(song, w - 140);
      WinDrawChars(song, StrLen(song), 126, y + 19 - FntCharHeight() / 2);
      nowY = y; y += 46;
    } else if (playing) { FntSetFont(boldFont); nowFit(song, w - 32); center(song, boldFont, w, y); y += 30; }
  }

  if (!powerSave) famN = famCard(famLines, famAsof, &now);   // on the charger the family card gets the room the quote would take
  // the footer, then the quote above it: the events get what is left between
  footY = h - 2 * FntLineHeight() - (!powerSave && (awake || touchWake) ? 88 : 14);
  { char on[4], who[100];   // Emergency > "On the picture": readable asleep, even with an empty battery
    Coord top = footY - 8;
    if (emGet(emText, 'O', 0, on, sizeof(on)) && emGet(emText, 'P', 0, who, sizeof(who))) {
      char line[130], *tab = StrChr(who, '\t');
      if (tab) *tab = ' ';
      StrPrintF(line, "In an emergency call %s", who);
      top -= 2 * FntLineHeight() + 14;
      emBox(14, top, w - 28, 2 * FntLineHeight() + 8, false);
      emWrap(line, 22, top + 4, w - 44, boldFont, 2, false);
    }
    FntSetFont(stdFont);
    quoteY = famN ? top - 2 : drawQuote(w, top - 2, TimGetSeconds() / 86400); }   // a new one every day
  for (x = 16; x < w - 16; x += 6) WinDrawPixel(x, footY - 8);
  for (x = 16; x < w - 16; x += 6) WinDrawPixel(x, y);   // dotted rule, as in the launcher footer
  y += 12;
  if (famN) {   // the household's day instead of the next events: one line each, what fits above the quote
    UInt16 k, room = (UInt16)((quoteY - 8 - y) / (FntLineHeight() + 6));
    FntSetFont(boldFont);
    WinDrawChars("Family today", 12, 16, y);
    y += FntLineHeight() + 6;
    FntSetFont(stdFont);
    if (room > 0) room--;
    for (k = 0; k < famN && k < room; k++) {
      WinDrawTruncChars(famLines[k], StrLen(famLines[k]), 16, y, w - 32);
      y += FntLineHeight() + 6;
    }
    if (famAsof[0] && k == famN && y + FntLineHeight() < quoteY) { char as[24]; StrPrintF(as, "as of %s", famAsof); WinDrawChars(as, StrLen(as), 16, y); }
  }
  else {
  // next events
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
    if (dd == 0 && !powerSave) StrCopy(dayStr[i], "Today");
    else if (dd == 1 && !powerSave) StrCopy(dayStr[i], "Tomorrow");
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
  }

  // footer: sync status and battery (run.sh writes /PALM/battery as "<percent> <charging 0|1>")
  syncStatus(s, sizeof(s) - 1);
  indexing(indexShown);
  if (indexShown[0]) StrCopy(s, indexShown);
  {
    char bat[32];
    if (wqRead("/PALM/battery", bat, sizeof(bat))) {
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
    if (!indexShown[0] && wqRead("/PALM/owner", owner, sizeof(owner))) {
      Char *nl = StrChr(owner, '\n');
      if (nl) *nl = 0;
      if (owner[0]) { StrPrintF(line, "%s's Palm", owner); if (s[0]) { StrCat(line, "  \xB7  "); StrNCat(line, s, sizeof(line) - 1); } StrNCopy(s, line, sizeof(s) - 1); s[sizeof(s) - 1] = 0; }
    } }
  FntSetFont(stdFont);
  if (s[0]) center(s, stdFont, w, footY);
  lockFooter(w, h);
  WinSetCoordinateSystem(prev);
}

// ------------------------------------------------------------------ app
static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); if (showPass) drawPass(); else if (entering) drawPad(); else draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: if (showPass) drawPass(); else if (entering) drawPad(); else draw(); return true;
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
  showPass = false;
  emHas = emRead(emText);
  powerSave = fileExists("/PALM/powersave");
  touchWake = !powerSave && fileExists("/PALM/touchwake");
  lockedAt = TimGetSeconds();
  if (!entering) setAsleep(true);
  MemSet(&pad, sizeof(pad), 0);
  padMsg[0] = 0;
  lastTouch = TimGetSeconds();
  area = PINGetInputAreaState();
  FrmGotoForm(LockForm);
  for (;;) {
    EvtGetEvent(&e, entering || showPass ? 5 * SysTicksPerSecond() : (nowSoon ? 2 : 60) * SysTicksPerSecond());
    if (e.eType == appStopEvent) break;
    if (e.eType == keyDownEvent) {
      if (e.data.keyDown.chr == vchrHard8) {          // woken up (power key again): wait for the swipe
        setAsleep(false);
        if (powerSave) {                              // the power button is the unlock button
          if (!pinIsSet()) break;
          awake = true; entering = true; pad.entered[0] = 0; padMsg[0] = 0; lastTouch = TimGetSeconds();
          drawPad();
          continue;
        }
        awake = true; entering = false; swipeY = -1; lastTouch = TimGetSeconds();
        draw();
      } else if (e.data.keyDown.chr == vchrHard7) {   // back to sleep
        showPass = false; emHas = emRead(emText);
        awake = false; entering = false; pad.entered[0] = 0; swipeY = -1; openApp = -1;
        touchWake = !powerSave && fileExists("/PALM/touchwake");
        lockedAt = TimGetSeconds();
        setAsleep(true);
        draw();
      } else if (e.data.keyDown.chr >= vchrHard1 && e.data.keyDown.chr <= vchrHard4 && !powerSave && (awake || touchWake) && !entering && !showPass) {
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
      nowSoon = false;
      if (showPass) {
        if (TimGetSeconds() - lastTouch <= 120) continue;
        showPass = false; lastTouch = TimGetSeconds();   // left open: back to where it was opened
        if (entering) drawPad(); else draw();
        continue;
      }
      if (entering && TimGetSeconds() - lastTouch > 60) { entering = false; pad.entered[0] = 0; }   // no PIN typed: back to the clock
      if (entering) { if (waitUntil > TimGetSeconds() - 2) drawPad(); }
      else if (!powerSave) { if (lockSig(lockClock(), TimGetSeconds()) != lockDrawnSig) draw(); }   // only when the clock would look different
      else { char now[40]; indexing(now); if (StrCompare(now, indexShown)) draw(); }   // asleep: only when the count moved
      continue;
    }
    if (e.eType == penDownEvent) {
      if (showPass) {                               // only Done does anything
        Coord w, h;
        WinGetDisplayExtent(&w, &h);
        lastTouch = TimGetSeconds();
        if (e.screenY >= h - 24 && e.screenX < 64) {
          swallowPenUp();
          showPass = false; swipeY = -1;
          if (entering) drawPad(); else draw();
        }
        continue;
      }
      if (entering) {
        Coord w, h;
        WinGetDisplayExtent(&w, &h);
        lastTouch = TimGetSeconds();
        if (emHas && e.screenY >= h - 32 && e.screenX >= w / 2 - 50 && e.screenX <= w / 2 + 50) {   // Emergency, below the keypad
          swallowPenUp();
          showPass = true; drawPass();
          continue;
        }
        if (padInput(e.screenX, e.screenY)) { swallowPenUp(); if (openApp < 0) break; launchOpenApp(); entering = false; continue; }   // right PIN: unlocked
        continue;
      }
      if (!powerSave && (awake || touchWake)) {     // a tap on Unlock, or a swipe starting in the lower third
        Coord w, h;
        WinGetDisplayExtent(&w, &h);
        Boolean sos = emHas && !powerSave && e.screenY >= h - 40 && e.screenX < w / 2 - 45;   // Emergency, left of Unlock
        if (!night && nowY >= 0 && e.screenX < 60 && e.screenY >= nowY / 2 - 2 && e.screenY < nowY / 2 + 21) {
          swallowPenUp(); toggleMusic(); nowSoon = true; swipeY = -1; lastTouch = TimGetSeconds(); continue;
        }
        if (night || (!powerSave && e.screenY >= h - 40 && ((e.screenX > w / 2 + 70 && !onSide) || sos))) {   // sideways buttons, Turn, or Emergency
          UInt16 hit = sos ? 3 : 2;
          swipeY = -1;
          if (night) {
            Coord dwid, dhei;
            UInt16 p = WinSetCoordinateSystem(kCoordinatesDouble);
            WinGetDisplayExtent(&dwid, &dhei);
            WinSetCoordinateSystem(p);
            hit = nightTap(e.screenX * 2, e.screenY * 2, dwid, dhei);
          }
          if (!hit) continue;
          if (!awake) { requestWake(); awake = true; }
          swallowPenUp();
          if (hit == 3) { showPass = true; lastTouch = TimGetSeconds(); drawPass(); continue; }
          if (hit == 2) { turnNight(); draw(); continue; }
          openApp = -1;
          if (!pinIsSet()) break;
          entering = true; pad.entered[0] = 0; padMsg[0] = 0; lastTouch = TimGetSeconds();
          drawPad();
          continue;
        }
        swipeY = e.screenY > h * 2 / 3 ? e.screenY : -1;
        if (e.screenY >= h - 42 && e.screenX >= w / 2 - (emHas ? 45 : 70) && e.screenX <= w / 2 + (emHas ? 45 : 70)) {   // the Unlock button (standard coordinates)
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
    if ((e.eType == penMoveEvent || e.eType == penUpEvent) && swipeY >= 0 && (awake || touchWake) && !entering && !showPass) {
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
  setAsleep(false);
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
