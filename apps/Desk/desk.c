// Desk: a status board for the Mac at home. tools/desk/desk.py on the Mac writes PALM/Desk/status (one item per
// line, fields split by |) and takes PALM/Desk/reply back. Nothing here changes anything on the Mac but those replies.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "sections.h"
#include "DateDB.h"
#include "../kui.h"
#include "../agenda.h"
#include "../nowline.h"

#define CREATOR 'KDsk'
#define BASE "/PALM/Desk"
#define STALE 180        // seconds without news: say so
#define ROWS 8

static UInt16 vol, tab;
static char text[3000];
static UInt32 heard, lastHash;   // when the status file was written (Palm time), 0: never
static Boolean held;             // the screen lock is off because of us
static UInt32 ownMinute;         // the calendar and the player are looked at once a minute

static UInt32 readAll(const char *path, char *buf, UInt32 max, UInt32 *when) {
  FileRef f;
  UInt32 got = 0;
  buf[0] = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, max - 1, buf, &got);
  if (when) VFSFileGetDate(f, vfsFileDateModified, when);
  VFSFileClose(f);
  buf[got] = 0;
  return got;
}
static void writeText(const char *path, const char *s) {
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  kWriteFile(NULL, path, s, StrLen(s));
}
static void reply(const char *line) {   // added to what the Mac has not fetched yet
  char all[600];
  readAll(BASE "/reply", all, sizeof(all) - 80, NULL);
  StrNCat(all, line, sizeof(all) - StrLen(all) - 2);
  StrCat(all, "\n");
  writeText(BASE "/reply", all);
}

// the n-th line starting "key|" into f[0..max-1]; returns how many fields it has, 0: no such line
static char fbuf[200];
static UInt16 item(const char *key, UInt16 n, char **f, UInt16 max) {
  const char *p = text;
  UInt16 kl = StrLen(key), i = 0, k = 0;
  while (*p) {
    const char *e = StrChr(p, '\n');
    UInt16 len = e ? e - p : StrLen(p);
    if (len > kl && !StrNCompare(p, key, kl) && p[kl] == '|' && i++ == n) {
      char *q = fbuf;
      len -= kl + 1;
      if (len > sizeof(fbuf) - 1) len = sizeof(fbuf) - 1;
      MemMove(fbuf, p + kl + 1, len);
      fbuf[len] = 0;
      while (k < max) {
        f[k++] = q;
        if (!(q = StrChr(q, '|'))) break;
        *q++ = 0;
      }
      { UInt16 j; for (j = k; j < max; j++) f[j] = ""; }
      return k;
    }
    if (!e) break;
    p = e + 1;
  }
  return 0;
}
static UInt16 count(const char *key) {
  char *f[1];
  UInt16 n = 0;
  while (n < ROWS && item(key, n, f, 1)) n++;
  return n;
}

static Boolean stale(void) { return !heard || TimGetSeconds() - heard > STALE; }

static Boolean load(void) {   // true: something on screen changes
  UInt32 h = 5381, when = 0;
  const char *p;
  Boolean wasStale = stale();
  readAll(BASE "/status", text, sizeof(text), &when);
  heard = text[0] ? when : 0;
  for (p = text; *p; p++) h = h * 33 + (UInt8)*p;
  h = h * 33 + stale();
  { char b[100] = ""; nowLine(b, 100); for (p = b; *p; p++) h = h * 33 + (UInt8)*p; }
  if (TimGetSeconds() / 60 != ownMinute) { ownMinute = TimGetSeconds() / 60; if (tab == 0) lastHash = 0; }
  if (h == lastHash && wasStale == stale()) return false;
  lastHash = h;
  return true;
}

// the screen stays on only while charging and while the Mac is heard; the usual lock time is kept in autolock.sign,
// which run.sh also puts back at the next start, so a crash cannot leave the lock off
static void hold(void) {
  char b[16], v[8];
  Boolean want;
  readAll("/PALM/battery", b, sizeof(b), NULL);
  want = StrChr(b, ' ') && StrChr(b, ' ')[1] == '1' && !stale();
  if (want && !held) {
    if (!readAll("/PALM/autolock.sign", v, sizeof(v), NULL)) {
      readAll("/PALM/autolock", v, sizeof(v), NULL);
      writeText("/PALM/autolock.sign", v[0] ? v : "10\n");
    }
    writeText("/PALM/autolock", "0\n");
    held = true;
  } else if (!want && held) {
    if (readAll("/PALM/autolock.sign", v, sizeof(v), NULL)) writeText("/PALM/autolock", v);
    VFSFileDelete(vol, "/PALM/autolock.sign");
    held = false;
  }
}

static void fitText(const char *s, Coord x, Coord y, Coord w, FontID f) {
  char b[100];
  FontID old = FntSetFont(f);
  StrNCopy(b, s, sizeof(b) - 3); b[sizeof(b) - 3] = 0;
  nowFit(b, w);
  WinDrawChars(b, StrLen(b), x, y);
  FntSetFont(old);
}
static Coord head(const char *t, Coord y) {
  Coord w = kTextW(t, boldFont) + 16;
  kFill(8, y, w, 24, true);
  kText(t, 16, y + 2, boldFont, true);
  kFill(8, y + 24, W - 16, 2, true);
  return y + 32;
}
static void meter(Coord y, int percent) {
  if (percent < 0) percent = 0;
  if (percent > 100) percent = 100;
  kFrame(16, y, W - 32, 14, 2);
  kFill(16, y, (Coord)((Int32)(W - 32) * percent / 100), 14, true);
}
static void hhmm(UInt32 secs, char *out) {
  DateTimeType d;
  TimSecondsToDateTime(secs, &d);
  StrPrintF(out, "%02d:%02d", d.hour, d.minute);
}

static void drawNow(Coord y, Coord bottom) {
  char *f[4], line[100];
  UInt16 i;
  if (item("run", 0, f, 3) && y + 80 <= bottom) {
    y = head("Running now", y);
    fitText(f[0], 16, y, W - 32, largeBoldFont); y += 28;
    fitText(f[1], 16, y, W - 32, stdFont); y += 24;
    if (f[2][0]) { meter(y, StrAToI(f[2])); y += 22; }
  }
  if (item("mem", 0, f, 2) && y + 70 <= bottom) {
    y = head("Memory free", y + 4);
    StrPrintF(line, "%s %%", f[0]);
    kText(line, 16, y, largeBoldFont, false);
    fitText(f[1], 24 + kTextW(line, largeBoldFont), y + 3, W - 40 - kTextW(line, largeBoldFont), stdFont); y += 28;
    meter(y, StrAToI(f[0])); y += 22;
  }
  for (i = 0; i < 4 && item("h", i, f, 2); i++) {
    if (i == 0) { if (y + 56 > bottom) break; y = head("House", y + 4); }
    if (y + 22 > bottom) break;
    kText(f[0], 16, y, stdFont, false);
    kText(f[1], W - 16 - kTextW(f[1], boldFont), y, boldFont, false);
    y += 22; kDotRule(y - 2);
  }
}
// what the Kindle knows itself: the next appointment and what plays
static void drawOwn(Coord y) {
  NextEvent ev[MAXNEXT];
  char line[140];
  if (nextEvents(ev)) {
    if (ev[0].start.hours == 0xff) StrPrintF(line, "%d.%d.  %s", ev[0].date.day, ev[0].date.month, ev[0].title);
    else StrPrintF(line, "%02d:%02d  %s", ev[0].start.hours, ev[0].start.minutes, ev[0].title);
    fitText(line, 16, y, W - 32, boldFont);
  } else kText("Nothing in the calendar this week", 16, y, stdFont, false);
  if (nowLine(line, 100) == 1) fitText(line, 16, y + 22, W - 32, stdFont);
}

static void drawQueue(Coord y, Coord bottom) {
  char *f[3];
  UInt16 i;
  y = head("Queue", y);
  if (!count("q")) kText("Nothing is queued.", 16, y, stdFont, false);
  for (i = 0; i < ROWS && y + 44 <= bottom && item("q", i, f, 3); i++) {
    fitText(f[1], 40, y, W - 56, boldFont);
    kText(f[0], 16, y, boldFont, false);
    fitText(f[2], 40, y + 20, W - 56, stdFont);
    y += 44; kDotRule(y - 3);
  }
}
static void drawWait(Coord y, Coord bottom) {
  char *f[4];
  UInt16 i;
  y = head("Waiting for you", y);
  if (!count("w")) kText("Nothing waits. Enjoy the quiet.", 16, y, stdFont, false);
  char done[600], key[24];
  UInt16 shown = 0;
  readAll(BASE "/reply", done, sizeof(done), NULL);
  for (i = 0; i < ROWS && y + 58 <= bottom && item("w", i, f, 4); i++) {
    StrPrintF(key, "seen %s", f[0]);
    if (StrStr(done, key)) continue;
    shown++;
    Coord kw = kTextW(f[1], boldFont) + 14;
    kFrame(12, y, W - 24, 54, 2);
    kFill(20, y + 6, kw, 20, true);
    kText(f[1], 27, y + 7, boldFont, true);
    fitText(f[2], 28 + kw, y + 7, W - 108 - kw, boldFont);
    fitText(f[3], 20, y + 30, W - 108, stdFont);
    kDrawButton(kAdd(100 + i, "Seen", W - 76, y + 12, 56, 30), stdFont);
    y += 62;
  }
  if (!shown && count("w")) { kText("Marked as seen.", 16, y, stdFont, false); y += 24; }
  if (y + 24 <= bottom) kText("Merging and sending stay on the Mac.", 16, y + 4, stdFont, false);
}

static void draw(void) {
  static char w[24];   // the buttons keep pointers to their labels
  char right[60], *f[3];
  Coord y = KTITLE + 6, by;
  UInt16 waiting;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  waiting = count("w");
  if (!heard) StrCopy(right, "not heard yet");
  else if (stale()) { StrCopy(right, "silent since "); hhmm(heard, right + StrLen(right)); }
  else if (item("mac", 0, f, 2)) { StrNCopy(right, f[1], sizeof(right) - 1); right[sizeof(right) - 1] = 0; }
  else right[0] = 0;
  kTitle(item("mac", 0, f, 2) && f[0][0] ? f[0] : "Desk", right);
  by = H - 40;
  if (!heard) {
    kText("Waiting for the Mac.", 16, y + 10, largeBoldFont, false);
    kText("Run tools/desk/desk.py there.", 16, y + 42, stdFont, false);
    drawOwn(y + 80);
  } else {
    if (stale()) { kFill(8, y, W - 16, 26, true); kText("Old news: the Mac has stopped sending", 16, y + 4, boldFont, true); y += 32; }
    if (tab == 0) { drawNow(y, by - 52); kFill(8, by - 50, W - 16, 2, true); drawOwn(by - 44); }
    else if (tab == 1) drawQueue(y, by - 4);
    else drawWait(y, by - 4);
  }
  StrPrintF(w, "Waiting (%d)", waiting);
  { Coord bw = (W - 32) / 4;
    kDrawButton(kAdd(1, "Now", 8, by, bw, 32), boldFont);
    kDrawButton(kAdd(2, "Queue", 8 + bw + 5, by, bw, 32), boldFont);
    kDrawButton(kAdd(3, w, 8 + 2 * (bw + 5), by, bw, 32), boldFont);
    char sent[8];
    Boolean waits = readAll(BASE "/reply", sent, sizeof(sent), NULL) && (StrStr(sent, "pause") || StrStr(sent, "resume")) && !stale();
    kDrawButton(kAdd(4, waits ? "Sent" : item("pause", 0, f, 1) && f[0][0] ? "Resume" : "Pause 1 h", 8 + 3 * (bw + 5), by, bw, 32), boldFont);
    kFill(8 + tab * (bw + 5) + 10, by + 34, bw - 20, 4, true);   // the page in view
  }
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char *f[4], line[60];
  if (!b) return;
  if (b->id >= 1 && b->id <= 3) tab = b->id - 1;
  else if (b->id == 4) reply(item("pause", 0, f, 1) && f[0][0] ? "resume" : "pause 60");
  else if (b->id >= 100 && item("w", b->id - 100, f, 4)) { StrPrintF(line, "seen %s", f[0]); reply(line); }
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, BASE);
  writeText(BASE "/open", "1\n");   // the Mac sends often while this is here
  load();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, SysTicksPerSecond() * 5);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { hold(); draw(); continue; }
    if (e.eType == nilEvent) { if (load()) draw(); hold(); continue; }   // redraw only when something changed (e-ink)
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert); draw(); continue; }
    FrmDispatchEvent(&e);
  }
  heard = 0; hold();   // the lock comes back when leaving
  VFSFileDelete(vol, BASE "/open");
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}

#include "Datebook.h"
// DateDB.c references the Date Book preferences; Desk only reads records
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}
