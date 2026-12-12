// System: settings for Palm OS on the Kindle (design "System B"): the version and software updates, how often
// to look for them, storage, battery and Wi-Fi, and Exit to Kindle.
// shelf.sh does the network side (see its header): this app writes PALM/Update/request ("check", "install",
// "info") and reads PALM/Update/state, PALM/Update/latest and PALM/System/info. To install, Palm OS closes with
// launch "update" and run.sh unpacks the package; Home ends Palm OS when it finds PALM/Update/go.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define MAXN 6
static UInt16 vol = 0xffff;
static char state[48], version[16], storage[16], wifi[24], autoMode[10], notes[MAXN][100], sig[200];
static UInt16 nnotes;
static Int16 battery = -1;
static Boolean charging, askedRestart;

enum { B_UPDATE = 1, B_AUTO, B_EXIT };

// ------------------------------------------------------------------ files
static char *readAll(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static void firstLine(const char *path, char *out, UInt16 max) {
  char *p = readAll(path), *nl;
  out[0] = 0;
  if (!p) return;
  if ((nl = StrChr(p, '\n')) != NULL) *nl = 0;
  StrNCopy(out, p, max - 1); out[max - 1] = 0;
  MemPtrFree(p);
}
static void writeText(const char *dir, const char *path, const char *text) {
  kWriteFile(dir, path, text, StrLen(text));
}
static void request(const char *what) {   // appended: Home may have left "install" there a moment ago
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Update");
  if (VFSFileOpen(vol, "/PALM/Update/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, "/PALM/Update/request") != errNone || VFSFileOpen(vol, "/PALM/Update/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(what), what, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}

// "key value" line of a small file
static void keyValue(const char *data, const char *key, char *out, UInt16 max) {
  const char *p;
  UInt16 n = StrLen(key), i = 0;
  out[0] = 0;
  for (p = data; p && *p; ) {
    if (!StrNCompare(p, key, n) && p[n] == ' ') {
      p += n + 1;
      while (*p && *p != '\n' && i < max - 1) out[i++] = *p++;
      out[i] = 0;
      return;
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
}

static Boolean load(void) {   // true when something on the screen changed
  char *info = readAll("/PALM/System/info"), *latest = readAll("/PALM/Update/latest"), bat[16], s[200];
  firstLine("/PALM/Update/state", state, sizeof(state));
  firstLine("/PALM/Update/auto", autoMode, sizeof(autoMode));
  if (!autoMode[0]) StrCopy(autoMode, "daily");
  keyValue(info, "version", version, sizeof(version));
  keyValue(info, "storage", storage, sizeof(storage));
  keyValue(info, "wifi", wifi, sizeof(wifi));
  firstLine("/PALM/battery", bat, sizeof(bat));
  battery = bat[0] ? (Int16)StrAToI(bat) : -1;
  charging = StrStr(bat, " 1") != NULL;
  nnotes = 0;
  if (latest) {   // what's new: the "- " lines
    char *p = latest;
    while (*p && nnotes < MAXN) {
      char *e = StrChr(p, '\n');
      if (e) *e = 0;
      if (p[0] == '-' && p[1] == ' ') { StrNCopy(notes[nnotes], p + 2, 99); notes[nnotes][99] = 0; nnotes++; }
      if (!e) break;
      p = e + 1;
    }
    MemPtrFree(latest);
  }
  if (info) MemPtrFree(info);
  StrPrintF(s, "%s|%s|%s|%s|%s|%d%d|%u", state, autoMode, version, storage, wifi, battery, charging, nnotes);
  if (!StrCompare(s, sig)) return false;
  StrCopy(sig, s);
  return true;
}

// ------------------------------------------------------------------ screen
static Coord y;
static void head(const char *t) {
  kText(t, 14, y + 12, boldFont, false);
  y += 36;
}
static void row(const char *label, const char *value) {   // label left, value right, dotted rule below
  Coord x;
  kText(label, 14, y + 10, stdFont, false);
  if (value) kText(value, W - 14 - kTextW(value, boldFont), y + 10, boldFont, false);
  for (x = 10; x < W - 10; x += 4) WinDrawPixel(x, y + 38);
  y += 40;
}

static void draw(void) {
  char v[48];
  KButton *b;
  Boolean avail = !StrNCompare(state, "available ", 10), ready = !StrNCompare(state, "ready ", 6);
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("System", NULL);
  b = kAdd(B_EXIT, "Exit to Kindle", W - 150, 4, 142, 26);   // in the title bar: the rest needs the room
  kDrawButton(b, boldFont);
  y = KTITLE + 4;
  head("SOFTWARE");
  row("Palm OS for Kindle", version[0] ? version : "...");
  // the update row: state on the left, the one button that fits on the right
  { Coord x;
    const char *label = NULL;
    UInt16 id = B_UPDATE;
    if (avail) StrPrintF(v, "%s available", state + 10);
    else if (ready) StrPrintF(v, "%s ready to install", state + 6);
    else if (!StrNCompare(state, "downloading ", 12)) StrPrintF(v, "Downloading... %s%%", state + 12);
    else if (!StrNCompare(state, "current", 7)) StrCopy(v, "Up to date");
    else if (!StrCompare(state, "checking")) StrCopy(v, "Looking...");
    else if (!StrNCompare(state, "error: ", 7)) { StrNCopy(v, state + 7, sizeof(v) - 1); v[sizeof(v) - 1] = 0; }
    else StrCopy(v, "Not checked yet");
    kText("Update", 14, y + 10, stdFont, false);
    label = avail ? "Install" : ready ? "Restart" : (StrNCompare(state, "downloading ", 12) && StrCompare(state, "checking")) ? "Check" : NULL;
    if (label) {
      Coord bw = kTextW(label, boldFont) + 28;
      b = kAdd(id, label, W - 12 - bw, y + 3, bw, 34);
      b->inv = avail || ready;
      kDrawButton(b, boldFont);
      x = W - 22 - bw;
    } else x = W - 12;
    FntSetFont(boldFont);
    { Coord room = x - 90, w = FntCharsWidth(v, StrLen(v));
      if (w > room) WinDrawTruncChars(v, StrLen(v), 90, y + 10, room);
      else WinDrawChars(v, StrLen(v), x - w, y + 10); }
    { Coord xx; for (xx = 10; xx < W - 10; xx += 4) WinDrawPixel(xx, y + 38); }
    y += 40;
    if (!StrNCompare(state, "downloading ", 12)) {   // a bar under the row
      Coord bw = W - 28;
      kFrame(14, y, bw, 12, 2);
      kFill(16, y + 2, (Coord)((Int32)(bw - 4) * StrAToI(state + 12) / 100), 8, true);
      y += 22;
    }
  }
  StrCopy(v, !StrCompare(autoMode, "weekly") ? "Weekly" : !StrCompare(autoMode, "off") ? "Never" : "Daily");
  kAdd(B_AUTO, "", 0, y, W, 40);   // the whole row cycles the setting
  row("Look for updates", v);
  if ((avail || ready) && nnotes) {
    UInt16 i;
    kText("What's new", 14, y + 8, boldFont, false);
    y += 32;
    // one line each, as many as fit above THIS KINDLE (a header and three rows)
    for (i = 0; i < nnotes && y + 22 <= H - (36 + 3 * 40 + 4); i++) {
      kText("\x95", 16, y, stdFont, false);
      FntSetFont(stdFont);
      WinDrawTruncChars(notes[i], StrLen(notes[i]), 32, y, W - 46);
      y += 22;
    }
    y += 4;
  }
  head("THIS KINDLE");
  StrPrintF(v, "%s GB free", storage[0] ? storage : "?");
  row("Storage", storage[0] ? v : "...");
  if (battery >= 0) StrPrintF(v, "%d %%%s", battery, charging ? ", charging" : ""); else StrCopy(v, "?");
  row("Battery", v);
  row("Wi-Fi", !wifi[0] ? "..." : !StrCompare(wifi, "CONNECTED") ? "connected" : !StrCompare(wifi, "unknown") ? "?" : "not connected");
}

// Palm OS closes; Home ends it when it finds PALM/Update/go (and run.sh installs when launch is "update")
static void closePalm(Boolean install) {
  if (install) writeText("/PALM/Kindle", "/PALM/Kindle/launch", "update");
  writeText("/PALM/Update", "/PALM/Update/go", "1");
  { EventType stop; MemSet(&stop, sizeof(stop), 0); stop.eType = appStopEvent; EvtAddEventToQueue(&stop); }
}

static void askRestart(void) {
  askedRestart = true;
  if (kCustomAlert(RestartAlert, state + 6, NULL, NULL) == 0) closePalm(true);
  else draw();
}

static void tap(Coord x, Coord yy) {
  KButton *b = kHit(x, yy);
  if (!b) return;
  switch (b->id) {
    case B_UPDATE:
      if (!StrNCompare(state, "ready ", 6)) { askRestart(); return; }
      if (!StrNCompare(state, "available ", 10)) { request("install"); StrCopy(state, "downloading 0"); }
      else { request("check"); StrCopy(state, "checking"); }
      sig[0] = 0;
      draw();
      break;
    case B_AUTO:
      writeText("/PALM/Update", "/PALM/Update/auto", !StrCompare(autoMode, "daily") ? "weekly" : !StrCompare(autoMode, "weekly") ? "off" : "daily");
      load();
      draw();
      break;
    case B_EXIT:
      if (kAlert(ExitAlert2) == 0) closePalm(false);
      break;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  request("info");
  load();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (!StrNCompare(state, "downloading", 11) || !StrCompare(state, "checking") ? 2 : 5) * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == nilEvent) {
      if (load()) {
        draw();
        // the download just finished while this screen is open: offer the restart once
        if (!StrNCompare(state, "ready ", 6) && !askedRestart) askRestart();
      }
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == checkCmd) { request("check"); StrCopy(state, "checking"); sig[0] = 0; }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
