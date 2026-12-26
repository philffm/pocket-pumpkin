// Today: the day on one page. Weather for three days (weather.sh, Open-Meteo), the quote of the day, the
// next Date Book events and the open To Do items. Tap the events or the To Dos to open their app.
// Shares its parts with the lock screen: ../wxquote.h (weather, quote) and ../agenda.h (events, To Dos).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "sections.h"
#include "DateDB.h"
#include "../kui.h"
#include "../wxquote.h"
#include "../agenda.h"
#include "../sunpos.h"
#include "weather.h"

#define CREATOR 'Ktdy'

static Coord eventsTop = -1, eventsBottom = -1, todosTop = -1, todosBottom = -1;
static char shownSig[220];   // what is on screen: redraw only when it changes (e-ink)

static void signature(char *sig, UInt16 max) {
  char wx[48], days[64];
  DateTimeType dt;
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  if (!wqRead("/PALM/Weather/now", wx, sizeof(wx))) wx[0] = 0;
  if (!wqRead("/PALM/Weather/days", days, sizeof(days))) days[0] = 0;
  StrPrintF(sig, "%u.%u %u|%s|%s", dt.day, dt.month, dt.hour, wx, days);   // the hour: past events drop off
  if (page == 1) { fullLoad(); StrPrintF(sig + StrLen(sig), "|%lu", fullSum); }
  sig[max - 1] = 0;
}

static void degree(Coord x, Coord y, Coord r) {   // a small ring for the big temperature
  RectangleType o;
  RctSetRectangle(&o, x, y, 2 * r, 2 * r);
  WinDrawRectangleFrame(roundFrame, &o);
  RctInsetRectangle(&o, 1);
  WinDrawRectangleFrame(roundFrame, &o);
}

static Coord drawWeatherBlock(Coord y, UInt16 fmt) {
  Weather wx;
  char place[40], line[80], num[8];
  Int16 days[3][3];
  UInt16 nd, i;
  Coord x, cw;
  if (!readWeather(&wx)) {
    kText("No weather yet.", 16, y + 6, boldFont, false);
    kText("Set your town in Home > Menu > Weather...", 16, y + 32, stdFont, false);
    return y + 64;
  }
  drawIconBig(wxIcon(wx.code), 14, y);
  StrPrintF(num, "%d", wx.temp);
  x = 112;
  kDigits(num, x + kDigitsW(num, 30, 7) / 2, y + 4, 30, 54, 7);
  degree(x + kDigitsW(num, 30, 7) + 6, y + 4, 6);
  if (!wqRead("/PALM/Weather/place", place, sizeof(place))) place[0] = 0;
  { Char *nl = StrChr(place, '\n'); if (nl) *nl = 0; }
  StrCopy(line, wxText(wx.code));
  if (wx.rain >= 0 && !wxWet(wx.code)) {
    char tm[timeStringLength];
    TimeToAscii((UInt8)wx.rain, 0, fmt, tm);
    if (!Use24HourFormat(fmt)) {   // "4:00 pm" -> "4 pm"
      Char *colon = StrChr(tm, ':');
      if (colon && colon[1] == '0' && colon[2] == '0') MemMove(colon, colon + 3, StrLen(colon + 3) + 1);
    }
    StrCat(line, ", rain from ");
    StrCat(line, tm);
  }
  kText(place, x + 96, y + 8, boldFont, false);
  kText(line, x + 96, y + 34, stdFont, false);
  y += WX_ICON_BIG + 10;
  // three days in a box
  if ((nd = readDays(days)) > 0) {
    DateTimeType dt;
    TimSecondsToDateTime(TimGetSeconds(), &dt);
    kFrame(12, y, W - 24, 100, 3);
    cw = (W - 24) / 3;
    for (i = 0; i < nd; i++) {
      char d[12], t[16];
      Coord cx = 12 + i * cw + cw / 2;
      if (i == 0) StrCopy(d, "Today");
      else StrCopy(d, kDay[(DayOfWeek(dt.month, dt.day, dt.year) + i) % 7]);
      kTextC(d, cx, y + 6, boldFont);
      drawIcon(wxIcon(days[i][0]), cx - WX_ICON / 2, y + 26);
      StrPrintF(t, "%d\xB0 / %d\xB0", days[i][1], days[i][2]);
      kTextC(t, cx, y + 68, stdFont);
      if (i) { Coord k; for (k = y + 8; k < y + 92; k += 6) WinDrawPixel(12 + i * cw, k); }
    }
    y += 112;
  }
  return y;
}

static Coord drawQuoteBlock(Coord y) {
  char text[260], who[64];
  const Char *p;
  Coord lh, maxW = W - 48, n = 0;
  if (!quoteOfDay(TimGetSeconds() / 86400, text, sizeof(text), who, sizeof(who))) return y;
  FntSetFont(largeFont);
  lh = FntLineHeight();
  for (p = text; *p && n < 4; n++) {
    UInt16 len = FntWordWrap(p, maxW), k = len;
    while (k > 0 && p[k - 1] == ' ') k--;
    WinDrawChars(p, k, 24, y + n * lh);
    p += len;
  }
  y += n * lh + 4;
  kText(who, W - 24 - kTextW(who, stdFont), y, stdFont, false);
  return y + 30;
}

static void draw(void) {
  if (page == 1) { drawFull(); signature(shownSig, sizeof(shownSig)); return; }
  DateTimeType dt;
  NextEvent ev[MAXNEXT];
  OpenTodo td[3];
  UInt16 n, i, total, fmt = PrefGetPreference(prefTimeFormat);
  char top[24], line[80], tm[timeStringLength];
  Coord y, x;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  StrPrintF(top, "%s %u %s", kDay[DayOfWeek(dt.month, dt.day, dt.year)], dt.day, kMon[dt.month]);
  kTitle("Today", top);
  y = drawWeatherBlock(KTITLE + 10, fmt);
  weatherBottom = y;
  y = drawQuoteBlock(y + 4);

  // the bottom: next events and open To Dos, as much as fits
  eventsTop = eventsBottom = todosTop = todosBottom = -1;
  n = nextEvents(ev);
  { Coord k; for (k = 12; k < W - 12; k += 6) WinDrawPixel(k, y); }
  y += 8;
  eventsTop = y;
  kText("Next", 16, y, boldFont, false);
  y += 26;
  if (n == 0) { kText("Nothing in the next 7 days", 16, y, stdFont, false); y += 24; }
  for (i = 0; i < n && i < 3 && y < H - 90; i++) {
    DateType today;
    UInt32 dd;
    today.year = dt.year - firstYear; today.month = dt.month; today.day = dt.day;
    dd = DateToDays(ev[i].date) - DateToDays(today);
    if (ev[i].start.hours != 0xff) TimeToAscii(ev[i].start.hours, ev[i].start.minutes, fmt, tm); else StrCopy(tm, "all day");
    StrPrintF(line, "%s %s", dd == 0 ? "" : dd == 1 ? "Tomorrow" : kDay[DayOfWeek(ev[i].date.month, ev[i].date.day, ev[i].date.year + firstYear)], tm);
    kText(line[0] == ' ' ? line + 1 : line, 16, y, boldFont, false);
    x = 16 + kTextW(line[0] == ' ' ? line + 1 : line, boldFont) + 12;
    FntSetFont(stdFont);
    WinDrawTruncChars(ev[i].title, StrLen(ev[i].title), x, y, W - x - 12);
    y += 24;
  }
  eventsBottom = y;
  n = openTodos(td, 3, &total);
  if (y < H - 50) {
    todosTop = y + 4;
    { Coord k; for (k = 12; k < W - 12; k += 6) WinDrawPixel(k, y + 2); }
    y += 10;
    StrPrintF(line, total == 1 ? "1 To Do" : "%u To Dos", total);
    kText(total ? line : "No open To Dos", 16, y, boldFont, false);
    y += 26;
    for (i = 0; i < n && y < H - 26; i++) {
      FntSetFont(stdFont);
      WinDrawChars("\x95", 1, 18, y);   // a bullet
      WinDrawTruncChars(td[i].text, StrLen(td[i].text), 34, y, W - 50);
      y += 24;
    }
    todosBottom = y;
  }
  signature(shownSig, sizeof(shownSig));
}

static void launch(UInt32 creator) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id = 0;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creator, true, &card, &id) == errNone && id)
    SysUIAppSwitch(0, id, sysAppLaunchCmdNormalLaunch, NULL);
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  char sig[220];
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 60 * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // a page to read: all the room for it
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == nilEvent) {   // new weather, a new hour or day: draw again; otherwise leave the e-ink alone
      signature(sig, sizeof(sig));
      if (StrCompare(sig, shownSig)) draw();
      continue;
    }
    if (e.eType == penDownEvent) {
      if (page == 1) {
        KButton *b = kHit(e.screenX, e.screenY);
        if (b) { page = 0; draw(); }
        continue;
      }
      if (e.screenY >= KTITLE && e.screenY < weatherBottom) { page = 1; draw(); continue; }
      if (e.screenY >= eventsTop && e.screenY < eventsBottom) { launch('date'); continue; }
      if (todosTop >= 0 && e.screenY >= todosTop && e.screenY < todosBottom) { launch('todo'); continue; }
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}

#include "Datebook.h"
// DateDB.c references the Date Book preferences; Today only reads records
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}
