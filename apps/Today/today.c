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
#include "../weather.h"
#include "../desksign.h"

#define CREATOR 'Ktdy'

static Coord eventsTop = -1, eventsBottom = -1, todosTop = -1, todosBottom = -1;
static char shownSig[220];   // what is on screen: redraw only when it changes (e-ink)

static void signLoad(void);
static SignState signNow(void);
static SignSlot slot[SIGN_MAX];

static void signature(char *sig, UInt16 max) {
  char wx[48], days[64];
  DateTimeType dt;
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  if (!wqRead("/PALM/Weather/now", wx, sizeof(wx))) wx[0] = 0;
  if (!wqRead("/PALM/Weather/days", days, sizeof(days))) days[0] = 0;
  StrPrintF(sig, "%u.%u %u|%s|%s", dt.day, dt.month, dt.hour, wx, days);   // the hour: past events drop off
  if (page == 2) {   // only what the sign says
    SignState s;
    signLoad();
    s = signNow();
    StrPrintF(sig, "%u|%d %d %d|%s", dt.day, s.busy, s.until, s.next, s.slot >= 0 ? slot[s.slot].title : "");
  }
  if (page == 1) { fullLoad(); StrPrintF(sig + StrLen(sig), "|%lu", fullSum); }
  sig[max - 1] = 0;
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

// ---- the desk sign (page 2): free or busy for whoever walks by. Titles stay hidden until "Titles" is tapped.
// While it shows, the idle lock is off (PALM/autolock 0, as ride.sh does); the old value waits in autolock.sign.
static Boolean signTitles, signHold;   // show what the meeting is; "busy" by hand
static UInt16 slots;

static void signPut(UInt16 vol, const char *path, const char *text) {
  FileRef f;
  UInt32 put;
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeWrite, &f) != errNone) return;
  VFSFileWrite(f, StrLen(text), text, &put);
  VFSFileClose(f);
}

static void signAwake(Boolean on) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart;
  char old[8];
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  if (on) {
    if (!wqRead("/PALM/autolock", old, sizeof(old)) || old[0] == '0') return;   // no idle lock set
    signPut(vol, "/PALM/autolock.sign", old);
    signPut(vol, "/PALM/autolock", "0");
  } else {
    if (!wqRead("/PALM/autolock.sign", old, sizeof(old))) return;
    signPut(vol, "/PALM/autolock", old);
    VFSFileDelete(vol, "/PALM/autolock.sign");
  }
}

static void signLoad(void) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadOnly);
  DateTimeType dt;
  DateType today;
  UInt16 i;
  slots = 0;
  if (!db) return;
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  today.year = dt.year - firstYear; today.month = dt.month; today.day = dt.day;
  for (i = 0; i < DmNumRecords(db) && slots < SIGN_MAX; i++) {
    ApptDBRecordType r;
    MemHandle h;
    if (ApptGetRecord(db, i, &r, &h) != errNone) continue;
    if (r.when->startTime.hours != 0xff && (r.repeat ? ApptRepeatsOnDate(&r, today) : DateToDays(r.when->date) == DateToDays(today))) {
      SignSlot *s = &slot[slots++];
      s->from = r.when->startTime.hours * 60 + r.when->startTime.minutes;
      s->to = r.when->endTime.hours * 60 + r.when->endTime.minutes;
      StrNCopy(s->title, r.description ? r.description : "", sizeof(s->title) - 1);
      s->title[sizeof(s->title) - 1] = 0;
    }
    MemHandleUnlock(h);
  }
  DmCloseDatabase(db);
}

static SignState signNow(void) {
  DateTimeType dt;
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  return signState(slot, slots, dt.hour * 60 + dt.minute);
}

// FREE and BUSY in block letters, 5 x 7, as wide as the screen
static void signWord(const char *word, Coord y, Coord unit, Boolean white) {
  static const char letters[] = "FREBUSY";
  static const UInt8 glyph[7][7] = {
    { 31, 16, 16, 30, 16, 16, 16 }, { 30, 17, 17, 30, 20, 18, 17 }, { 31, 16, 16, 30, 16, 16, 31 },
    { 30, 17, 17, 30, 17, 17, 30 }, { 17, 17, 17, 17, 17, 17, 14 }, { 15, 16, 16, 14, 1, 1, 30 },
    { 17, 17, 10, 4, 4, 4, 4 } };
  Coord x = (W - (Coord)(StrLen(word) * 6 - 1) * unit) / 2;
  UInt16 i, row, col;
  for (i = 0; word[i]; i++, x += 6 * unit) {
    const char *p = StrChr(letters, word[i]);
    if (!p) continue;
    for (row = 0; row < 7; row++)
      for (col = 0; col < 5; col++)
        if (glyph[p - letters][row] & (16 >> col)) kFill(x + col * unit, y + row * unit, unit, unit, !white);
  }
}

static void signTime(const char *lead, short minutes, Coord y, FontID font, Boolean inverted) {
  char line[64], tm[timeStringLength];
  TimeToAscii(minutes / 60, minutes % 60, PrefGetPreference(prefTimeFormat), tm);
  StrPrintF(line, "%s %s", lead, tm);
  if (inverted) WinSetTextColor(UIColorGetTableEntryIndex(UIFieldBackground));
  kTextC(line, W / 2, y, font);
  if (inverted) WinSetTextColor(UIColorGetTableEntryIndex(UIObjectForeground));
}

static void drawSign(void) {
  SignState s;
  Boolean busy;
  Coord unit, top, y;
  signLoad();
  s = signNow();
  busy = s.busy || signHold;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  unit = (W - 48) / 23;
  if (unit * 7 > H / 3) unit = H / 21;
  top = H / 2 - 7 * unit;
  if (top < 24) top = 24;
  if (busy) kFill(0, 0, W, top + 7 * unit + top / 2, true);
  signWord(busy ? "BUSY" : "FREE", top, unit, busy);
  y = top + 7 * unit + top / 2 + 24;
  if (signHold) kTextC("Please do not disturb", W / 2, y, largeBoldFont);
  else if (s.until >= 0) signTime("until", s.until, y, largeBoldFont, false);
  else kTextC(busy ? "" : "for the rest of the day", W / 2, y, largeBoldFont);
  y += 40;
  if (s.busy && s.next >= 0) { signTime("next at", s.next, y, stdFont, false); y += 28; }
  if (signTitles && s.slot >= 0 && !signHold) kTextC(slot[s.slot].title, W / 2, y, boldFont);
  kDrawButton(kAdd(1, "Back", 8, H - 34, 80, 30), boldFont);
  kDrawButton(kAdd(2, signTitles ? "Hide titles" : "Titles", (W - 130) / 2, H - 34, 130, 30), boldFont);
  kDrawButton(kAdd(3, signHold ? "Calendar" : "Busy now", W - 122, H - 34, 114, 30), boldFont);
}

static void draw(void) {
  if (page == 2) { drawSign(); signature(shownSig, sizeof(shownSig)); return; }
  if (page == 1) { { drawFull(); kDrawButton(kAdd(1, "Back", 8, H - 34, 80, 30), boldFont); } signature(shownSig, sizeof(shownSig)); return; }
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
  kDrawButton(kAdd(1, "Desk sign", W - 124, y - 3, 112, 28), boldFont);   // on the heading's line: no row lost
  y += 26;
  if (n == 0) { kText("Nothing in the next 7 days", 16, y, stdFont, false); y += 24; }
  for (i = 0; i < n && i < 3 && (i == 0 || y < H - 90); i++) {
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
  if (y < H - 32) {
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
  signAwake(false);   // left over from a sign that was not closed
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
      if (page) {
        KButton *b = kHit(e.screenX, e.screenY);
        if (b && b->id == 2 && page == 2) signTitles = !signTitles;
        else if (b && b->id == 3 && page == 2) signHold = !signHold;
        else if (b) { if (page == 2) signAwake(false); page = 0; }
        if (b) draw();
        continue;
      }
      { KButton *b = kHit(e.screenX, e.screenY); if (b) { page = 2; signAwake(true); draw(); continue; } }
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
  signAwake(false);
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
