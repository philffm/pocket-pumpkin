// Clock: a big clock and a meeting timer (kindle-palmos). Variants A and C of the design canvas together.
// Tap 5, 10, 25, 30 or 45 to start the timer; +5 min adds time, Pause holds it, End stops it.
// No speaker on the Kindle: for the last 5 minutes the screen turns black (white on black), and at 0
// the front light blinks (Home's light file, PALM/light, which libkindle applies) and TIME'S UP shows
// until the screen is tapped.
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kclk'
typedef struct { UInt32 start, end, left; Boolean running, paused; UInt16 minutes; } Prefs;   // left: seconds, while paused
static Prefs s;
static Boolean ringing;
enum { B_5 = 5, B_10 = 10, B_25 = 25, B_30 = 30, B_45 = 45, B_PLUS = 100, B_PAUSE, B_END };

static UInt32 now(void) { return TimGetSeconds(); }
static Int32 remaining(void) {
  if (!s.running) return 0;
  if (s.paused) return (Int32)s.left;
  return (Int32)(s.end - now());
}

// ------------------------------------------------------------------ the front light (no speaker)
static Int16 readLight(void) {
  UInt16 vol; UInt32 it = vfsIteratorStart, got = 0; FileRef f; char b[8]; Int16 v = 0, i = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, "/PALM/light", vfsModeRead, &f) != errNone) return -1;
  VFSFileRead(f, sizeof(b) - 1, b, &got); VFSFileClose(f); b[got] = 0;
  while (b[i] >= '0' && b[i] <= '9') v = v * 10 + (b[i++] - '0');
  return i ? v : -1;
}
static void writeLight(Int16 v) {
  char b[8];
  StrPrintF(b, "%d\n", v);
  kWriteFile("/PALM", "/PALM/light", b, StrLen(b));
}
static void blink(void) {   // libkindle checks the file a few times a second
  Int16 level = readLight(), on, i;
  on = level > 0 ? level : 14;
  for (i = 0; i < 4; i++) {
    writeLight(level > 0 ? 0 : on); SysTaskDelay(SysTicksPerSecond() * 7 / 10);
    writeLight(level > 0 ? on : 0); SysTaskDelay(SysTicksPerSecond() * 7 / 10);
  }
  writeLight(level >= 0 ? level : 0);
}

// ------------------------------------------------------------------ screen
static Coord clockY = 42, ruleY = 114, labelY = 122, timerY = 150, leftY = 258, barY = 286, chipY = 342;

static void layout(void) {
  static const UInt16 mins[] = { 5, 10, 25, 30, 45 };
  static const char *ml[] = { "5", "10", "25", "30", "45" };
  UInt16 i;
  Coord cw = 64, gap = 10, x;
  kScreen();
  kClear();
  x = (W - (5 * cw + 4 * gap)) / 2;
  for (i = 0; i < 5; i++) kAdd(mins[i], ml[i], x + i * (cw + gap), chipY, cw, 36);
  {
    Coord bw = (W - 24 - 2 * 10) / 3, by = H - 46;
    kAdd(B_PLUS, "+5 min", 12, by, bw, 38);
    kAdd(B_PAUSE, s.paused ? "Resume" : "Pause", 12 + bw + 10, by, bw, 38);
    kAdd(B_END, "End", 12 + 2 * (bw + 10), by, bw, 38);
  }
}

static void drawClock(void) {
  DateTimeType d;
  char t[8];
  TimSecondsToDateTime(now(), &d);
  StrPrintF(t, "%02d:%02d", d.hour, d.minute);
  kFill(0, clockY - 4, W, ruleY - clockY, false);
  kDigits(t, W / 2, clockY, 38, 62, 10);
}

static void drawTimer(void) {
  char t[24], a[8], b[8];
  Int32 left = remaining();
  DateTimeType ds, de;
  UInt16 i;
  kFill(0, labelY, W, chipY - labelY - 4, false);
  for (i = 0; i < nkb; i++) {
    kb[i].on = kb[i].id < 100 && s.running && s.minutes == kb[i].id;
    if (kb[i].id == B_PAUSE) kb[i].label = s.paused ? "Resume" : "Pause";
    if (kb[i].id >= 100 && !s.running) { kFill(kb[i].r.topLeft.x, kb[i].r.topLeft.y, kb[i].r.extent.x, kb[i].r.extent.y, false); continue; }
    kDrawButton(&kb[i], boldFont);
  }
  if (ringing) {
    kTextC("TIME'S UP", W / 2, labelY + 60, largeBoldFont);
    kTextC("tap to stop", W / 2, labelY + 100, stdFont);
    return;
  }
  if (!s.running) {
    kTextC("Timer", W / 2, labelY, boldFont);
    kDigits("--", W / 2, timerY, 64, 104, 15);
    kTextC("tap a time to start", W / 2, leftY, boldFont);
    return;
  }
  TimSecondsToDateTime(s.start, &ds);
  TimSecondsToDateTime(s.paused ? now() + s.left : s.end, &de);
  if (s.paused) StrPrintF(t, "Timer \xB7 paused");
  else StrPrintF(t, "Timer \xB7 ends %02d:%02d", de.hour, de.minute);
  kTextC(t, W / 2, labelY, boldFont);
  if (left >= 60) { StrPrintF(t, "%ld", (long)((left + 59) / 60)); kDigits(t, W / 2, timerY, 64, 104, 15); kTextC("minutes left", W / 2, leftY, largeBoldFont); }
  else { StrPrintF(t, "%ld", (long)(left > 0 ? left : 0)); kDigits(t, W / 2, timerY, 64, 104, 15); kTextC("seconds left", W / 2, leftY, largeBoldFont); }
  {   // how much of the time has gone: a bar from the start to the end
    UInt32 total = (s.paused ? (now() - s.start) + s.left : s.end - s.start);
    UInt32 gone = total > (UInt32)(left > 0 ? left : 0) ? total - (UInt32)(left > 0 ? left : 0) : 0;
    Coord bw = W - 36;
    kFrame(18, barY, bw, 18, 3);
    kFill(18, barY, total ? (Coord)((Int32)bw * (Int32)gone / (Int32)total) : 0, 18, true);
    StrPrintF(a, "%02d:%02d", ds.hour, ds.minute);
    TimSecondsToDateTime(s.start + total, &de);
    StrPrintF(b, "%02d:%02d", de.hour, de.minute);
    kText(a, 18, barY + 21, stdFont, false);
    kText(b, W - 18 - kTextW(b, stdFont), barY + 21, stdFont, false);
  }
}

static Boolean dark(void) { return (s.running && !s.paused && remaining() <= 300) || ringing; }

static void drawAll(void) {
  RectangleType r;
  layout();
  kFill(0, 0, W, H, false);
  {
    DateTimeType d; char right[24];
    TimSecondsToDateTime(now(), &d);
    StrPrintF(right, "%s %d %s", kDay[DayOfWeek(d.month, d.day, d.year)], d.day, kMon[d.month]);
    kTitle("Clock", right);
  }
  drawClock();
  kFill(14, ruleY - 4, W - 28, 4, true);
  drawTimer();
  if (dark()) { RctSetRectangle(&r, 0, KTITLE, W, H - KTITLE); WinInvertRectangle(&r, 0); }   // the last 5 minutes: black
}

// ------------------------------------------------------------------ timer
static void startTimer(UInt16 min) {
  s.minutes = min; s.start = now(); s.end = s.start + (UInt32)min * 60; s.running = true; s.paused = false; ringing = false;
}
static void tap(Coord x, Coord y) {
  KButton *b;
  if (ringing) { ringing = false; s.running = false; drawAll(); return; }
  if ((b = kHit(x, y)) == NULL) return;
  if (b->id < 100) startTimer(b->id);
  else if (!s.running) return;
  else if (b->id == B_PLUS) { if (s.paused) s.left += 300; else s.end += 300; }
  else if (b->id == B_PAUSE) {
    if (s.paused) { s.end = now() + s.left; s.paused = false; }
    else { s.left = (UInt32)(remaining() > 0 ? remaining() : 0); s.paused = true; }
  } else if (b->id == B_END) s.running = false;
  drawAll();
}

static Int32 nextWait(void) {   // ticks until the next redraw: the next minute, or every second at the end
  DateTimeType d;
  Int32 left = remaining();
  TimSecondsToDateTime(now(), &d);
  if (s.running && !s.paused && left <= 61) return SysTicksPerSecond();
  if (s.running && !s.paused && left % 60 < 60 - d.second) return (left % 60 + 1) * SysTicksPerSecond();
  return (60 - d.second) * SysTicksPerSecond();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, prev, size = sizeof(s), er;
  Boolean wasDark = false;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  MemSet(&s, sizeof(s), 0);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s)) MemSet(&s, sizeof(s), 0);
  if (s.running && !s.paused && remaining() <= 0) s.running = false;   // it ran out while Clock was closed
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, nextWait());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { drawAll(); wasDark = dark(); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); wasDark = dark(); continue; }
    if (e.eType == nilEvent) {
      if (s.running && !s.paused && remaining() <= 0) { ringing = true; s.running = false; drawAll(); kAudio("sound beep timer"); blink(); wasDark = true; continue; }
      if (dark() != wasDark) { drawAll(); wasDark = dark(); continue; }
      if (dark()) drawAll(); else { drawClock(); drawTimer(); }
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert); drawAll(); continue; }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(s), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return 0;
}
