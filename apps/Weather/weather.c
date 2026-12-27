// Weather: the weather for your town, on two views. "Week" is the page Today shows too (../weather.h): warnings, now,
// what to wear, sun, moon, air, pollen and seven days. "48 h" draws the next two days hour by hour. weather.sh fetches
// both (Open-Meteo); the app only reads PALM/Weather and writes the town.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../wxquote.h"
#include "../sunpos.h"
#include "../weather.h"

#define BASE "/PALM/Weather"
#define NH 48
typedef struct { UInt8 hour, rain; Int16 temp, hpa; } Hour;
static Hour hr[NH];
static UInt16 nhr, view, vol;
static UInt32 shown;
enum { B_WEEK = 1, B_HOURS, B_TOWN, B_RELOAD };

static void loadHours(void) {
  static char buf[1600];
  char *p;
  nhr = 0;
  if (!wqRead(BASE "/hours", buf, sizeof buf)) return;
  for (p = buf; p && *p && nhr < NH; ) {
    Hour *h = &hr[nhr++];
    h->hour = (UInt8)StrAToI(p);
    h->temp = whole(p, 1);
    h->rain = (UInt8)whole(p, 2);
    h->hpa = whole(p, 4);
    p = StrChr(p, '\n');
    if (p) p++;
  }
}
static void thick(Coord x0, Coord y0, Coord x1, Coord y1) {
  Int16 i;
  for (i = -1; i <= 1; i++) WinPaintLine(x0, y0 + i, x1, y1 + i);
}
static void drawHours(void) {
  Coord top = KTITLE + 52, th = (H - KTITLE - 208) * 3 / 5, rt = top + th + 40, rh = H - 110 - rt, l = 34, w = W - l - 12;
  Int16 lo = 999, hi = -999;
  UInt16 i;
  char t[64];
  kScreen(); kFill(0, 0, W, H, false); kClear();
  kTitle("48 hours", NULL);
  if (nhr < 2) { kTextC("No hours yet.", W / 2, H / 2 - 30, boldFont); kTextC("Set your town, then wait a moment.", W / 2, H / 2 - 8, stdFont); return; }
  for (i = 0; i < nhr; i++) { if (hr[i].temp < lo) lo = hr[i].temp; if (hr[i].temp > hi) hi = hr[i].temp; }
  if (hi - lo < 4) { hi += 2; lo -= 2; }
  kText("Temperature", l, KTITLE + 8, boldFont, false);
  StrPrintF(t, "%d\xB0", hi); kText(t, 4, top - 7, stdFont, false);
  StrPrintF(t, "%d\xB0", lo); kText(t, 4, top + th - 7, stdFont, false);
  for (i = 0; i < nhr; i++) {
    Coord x = l + (Int32)i * w / (nhr - 1), y = top + (Int32)(hi - hr[i].temp) * th / (hi - lo);
    if (i) thick(l + (Int32)(i - 1) * w / (nhr - 1), top + (Int32)(hi - hr[i - 1].temp) * th / (hi - lo), x, y);
    if (hr[i].hour % 6 == 0) {   // every six hours: the hour below, the temperature above the line
      Coord d;
      for (d = top; d < rt + rh; d += 6) WinDrawPixel(x, d);
      StrPrintF(t, "%d\xB0", hr[i].temp); kTextC(t, x, y - 20, boldFont);
      StrPrintF(t, "%02d", hr[i].hour); kTextC(t, x, rt + rh + 4, stdFont);
    }
  }
  kText("Chance of rain", l, rt - 22, boldFont, false);
  kText("100", 4, rt - 2, stdFont, false);
  kFill(l, rt + rh, w, 1, true);
  for (i = 0; i < nhr; i++) {
    Coord x = l + (Int32)i * w / nhr, bh = (Int32)hr[i].rain * rh / 100;
    if (bh) kFill(x + 1, rt + rh - bh, w / nhr - 2, bh, true);
  }
  if (nhr > 12 && hr[0].hpa && hr[12].hpa) {   // a falling pressure is the old sign of worse weather
    Int16 d = hr[12].hpa - hr[0].hpa;
    if (d) StrPrintF(t, "Pressure %d hPa, %s %d in 12 hours", hr[0].hpa, d < 0 ? "falling" : "rising", d < 0 ? -d : d);
    else StrPrintF(t, "Pressure %d hPa, steady", hr[0].hpa);
    kTextC(t, W / 2, H - 70, stdFont);
  }
}
static void draw(void) {
  KButton *b;
  loadHours();
  if (view) drawHours(); else drawFull();
  b = kAdd(B_WEEK, "Week", 8, H - 34, 76, 30); b->inv = !view; kDrawButton(b, boldFont);
  b = kAdd(B_HOURS, "48 h", 90, H - 34, 76, 30); b->inv = view; kDrawButton(b, boldFont);
  kDrawButton(kAdd(B_TOWN, "Town", W - 172, H - 34, 76, 30), boldFont);
  kDrawButton(kAdd(B_RELOAD, "Reload", W - 90, H - 34, 82, 30), boldFont);
}
static UInt32 sum(void) {   // what the files hold now: draw again only when it changes
  static char buf[1600];
  UInt32 s = 0;
  UInt16 i, k;
  static const char *const f[3] = { BASE "/full", BASE "/hours", BASE "/now" };
  for (k = 0; k < 3; k++) if (wqRead(f[k], buf, sizeof buf)) for (i = 0; buf[i]; i++) s = s * 33 + (UInt8)buf[i];
  return s;
}
static void town(void) {
  char place[48], typed[48], *nl;
  UInt16 b;
  typed[0] = 0;
  if (!wqRead(BASE "/place", place, sizeof place)) StrCopy(place, "none");
  if ((nl = StrChr(place, '\n'))) *nl = 0;
  b = FrmCustomResponseAlert(TownAlert, place, "", "", typed, sizeof typed - 1, NULL);
  if (b == 0 && typed[0]) { kWriteFile(BASE, BASE "/place", typed, StrLen(typed)); }
}
static void tap(Coord x, Coord y) {
  KButton *k = kHit(x, y);
  if (!k) return;
  if (k->id == B_WEEK) view = 0;
  else if (k->id == B_HOURS) view = 1;
  else if (k->id == B_TOWN) town();
  else VFSFileDelete(vol, BASE "/.place_seen");   // weather.sh then fetches again within ten seconds
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 10 * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { shown = sum(); draw(); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == nilEvent) { UInt32 s = sum(); if (s != shown) { shown = s; draw(); } continue; }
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
