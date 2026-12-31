// System: settings for Palm OS on the Kindle (design "System B"): the version and software updates, how often
// to look for them, storage, battery and Wi-Fi, and Exit to Kindle.
// shelf.sh does the network side (see its header): this app writes PALM/Update/request ("check", "install",
// "info") and reads PALM/Update/state, PALM/Update/latest and PALM/System/info. To install, Palm OS closes with
// launch "update" and run.sh unpacks the package; Home ends Palm OS when it finds PALM/Update/go.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../dock.h"
#include "../tz.h"
#include "qrcodegen.h"

#define MAXN 8
static UInt16 vol = 0xffff;
#include "../mapreq.h"   // asking maps.sh, as the maps of the apps do
static char state[48], version[16], storage[16], wifi[24], autoMode[10], notes[MAXN][420], sig[260];
static UInt16 nnotes;
static Int16 battery = -1;
static Boolean charging, askedRestart;
static void closePalm(Boolean install);
static Boolean restartSure;   // Reboot OS was tapped once
static char sshauth[12], ssh[40], btConn[40], btPin[12], radio[4];   // radio: "0" the Kindle's flight mode (wirelessEnable 0), "1", "?"
static char model[40];             // the device (device.sh: "model NAME" in PALM/System/info), empty when not known
static Boolean noBT, noLight;      // PALM/System/caps says "bluetooth 0" / "frontlight 0": that part is left out (no file: all shown)
static Boolean hasWarm;            // caps says "warmlight 1": the Warm light tile is shown (no file or 0: left out, there is nothing to switch)
static UInt8 qInfo;          // Quick settings: ask shelf.sh for the Wi-Fi state a few times more after a tap
static Int16 btOn = -1;
#define MAXD 8
typedef struct { char mac[18], name[32]; } Dev;
static Dev paired[MAXD], found[MAXD];
static UInt16 npaired, nfound;
static UInt8 ret;             // the page Bluetooth, Sounds and Wi-Fi go back to
static UInt8 page;            // 0 the main page, 1 Bluetooth, 2 add a device, 3 Sounds
static Boolean evOn[5] = { true, true, true, false, false }, quiet = true;
static const char *evKey[5] = { "alarm", "timer", "startup", "tap", "notify" };
static UInt16 artNo(char c) { return c >= '1' && c <= '9' ? c - '0' : c >= 'a' && c <= 'c' ? 10 + c - 'a' : c >= 'e' && c <= 'h' ? 13 + c - 'e' : 0; }
static const char *const artNames[16] = { "Waves", "Rings", "Equalizer", "Dots", "Spiral", "Ridges", "Rays", "Grid", "Cascade", "Sticky notes", "Spreadsheet", "Helper", "Critical Mass", "Plant-based", "One planet", "Crossing" };   // as in lockart.h
static const char *evName[5] = { "Alarms and reminders", "Clock timer at 0", "Starting Palm OS", "Taps and keys", "Sync done, new posts" };
static const char *evSound[5] = { "chime", "beep", "startup", "click", "pop" };

enum { B_UPDATE = 1, B_AUTO, B_EXIT, B_BT, B_SOUNDS, B_SSH, B_BACK, B_BTON, B_ADD, B_SCANAGAIN, B_PAIROK, B_PAIRNO, B_QUIET, B_SET,
  B_DARK, B_STAND, B_SWIPE, B_SAVE, B_DEP, B_KBD, B_PODS, B_PIN, B_ENC, B_WEATHER, B_DOCK, B_SETUP, B_STANDARD, B_PREV, B_NEXT, B_IDLE, B_WIFI, B_WRESTART, B_BOLD, B_WIDTH, B_START, B_ART, B_QHOUR, B_SHARE, B_SSTART, B_SBAND, B_VIEW, B_NEWS, B_BEDQ, B_G1, B_G2, B_G3, B_PMODE, B_ICONS, B_KEYFX, B_G4, B_G5, B_G6, B_SYS, B_QUICK, B_KBPAGE, B_KBPOWER, B_KBSCAN, B_SCREEN, B_SCPOWER, B_SCCONTROL, B_SCDISP, B_CAST, B_CASTFIND, B_WIDGETS, B_WDEVERY, B_TVPANEL, B_PIXEL, B_SCKEEP, B_CASTTO = B_SCKEEP + 1, B_SSHAUTH, B_SSHPORT };
#define B_WDON 4000   // a widget row: switch, up, down (4000+i, 4100+i, 4200+i)
#define B_WDSTY 4300   // a widget row's Style button (4300+i), and the looks on the Style page (4400+j)
#define B_WDPICK 4400
#define B_TOUCH 4601   // Accessibility: Touch size (Normal, Large; PALM/touchsize) and Long press (PALM/holdms)
#define B_HOLD 4602
#define B_KBCLOSED 4603   // Accessibility: Keyboard closed at start (on unless the file PALM/kbopen exists; libpumpkin reads it when Palm OS starts)
#define B_HAND 4605   // Dock: Hand (PALM/lefthand: the icon row mirrored; libpumpkin and libkindle read it on every redraw)
#define B_SHARPKBD 4604   // Accessibility: Sharp keyboard (PALM/sharpkbd; libpumpkin makes the sharp pictures when the keyboard is next opened)
#define B_RESET 4610   // Privacy and security > Reset OS (design boards Reset 1 to 3): pages 30 (what goes), 31 (type RESET)
#define B_RNEXT 4611
#define B_G7 4621   // Settings: Home and lock screen (page 15)
#define B_G8 4622   // Settings: Storage and offline (page 25)
#define B_MORE 4623
#define B_RESTART 4720   // About > Reboot OS: two taps
#define B_RKEEP 4612
#define B_RDEL 4613
#define B_RGO 4614
#define B_RCANCEL 4615
#define B_RDONE 4616   // the last page of a Reset (page 32): Set up now / Exit to Kindle
#define B_REXIT 4617
#define B_WDLK 4500    // its looks (4500+j)
#define B_MAPS 4701   // Storage and offline > Offline maps (page 23): the offline map packs of every app
#define B_MPGET 4710   // + i: Get or Update that pack of the list
#define B_MPDEL 4730   // + i: Remove it (asks once more)
#define B_MPREF 4750
#define B_MPSTOP 4751
#define B_MPMORE 4752
#define B_MPHERE 4753   // a map around the last known position
#define B_STORAGE 4702   // Storage and offline > Storage (page 24): what takes the room
#define B_STDEL 4760   // + i: Remove that map or dictionary (asks once more)
#define B_STMORE 4790
#define B_DD 3000   // the entries of an open list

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
static UInt32 quietEnd(void) {   // PALM/quiet: when the Quiet hour ends, Unix seconds (0: none)
  char k[16]; UInt32 v = 0; UInt16 i;
  firstLine("/PALM/quiet", k, sizeof(k));
  for (i = 0; k[i] >= '0' && k[i] <= '9'; i++) v = v * 10 + (k[i] - '0');
  return v;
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

static Boolean fileThere(const char *path);
static Boolean load(void) {   // true when something on the screen changed
  char *info = readAll("/PALM/System/info"), *latest = readAll("/PALM/Update/latest"), bat[16], s[260];
  firstLine("/PALM/Update/state", state, sizeof(state));
  firstLine("/PALM/Update/auto", autoMode, sizeof(autoMode));
  if (!autoMode[0]) StrCopy(autoMode, "daily");
  keyValue(info, "version", version, sizeof(version));
  keyValue(info, "storage", storage, sizeof(storage));
  keyValue(info, "wifi", wifi, sizeof(wifi));
  keyValue(info, "ssh", ssh, sizeof(ssh));
  keyValue(info, "sshauth", sshauth, sizeof(sshauth));
  keyValue(info, "radio", radio, sizeof(radio));
  keyValue(info, "model", model, sizeof(model));
  { char *caps = readAll("/PALM/System/caps"), v[4];   // device.sh: "name 0|1"; a name not there is shown
    keyValue(caps, "bluetooth", v, sizeof(v)); noBT = caps && v[0] == '0';
    keyValue(caps, "frontlight", v, sizeof(v)); noLight = caps && v[0] == '0';
    keyValue(caps, "warmlight", v, sizeof(v)); hasWarm = caps && v[0] == '1';
    if (caps) MemPtrFree(caps); }
  { char *bt = readAll("/PALM/Audio/bt"), *p, v[8];   // from audio.sh: "enabled 1", "connected NAME", "p|mac|name", "f|mac|name", "pairing N"
    keyValue(bt, "enabled", v, sizeof(v)); btOn = v[0] ? (Int16)StrAToI(v) : -1;
    keyValue(bt, "connected", btConn, sizeof(btConn));
    keyValue(bt, "pairing", btPin, sizeof(btPin));
    npaired = nfound = 0;
    for (p = bt; p && *p; ) {
      if ((p[0] == 'p' || p[0] == 'f') && p[1] == '|') {
        Dev *d = p[0] == 'p' ? (npaired < MAXD ? &paired[npaired++] : NULL) : (nfound < MAXD ? &found[nfound++] : NULL);
        UInt16 i = 0;
        p += 2;
        if (d) { while (*p && *p != '|' && i < 17) d->mac[i++] = *p++; d->mac[i] = 0; if (*p == '|') p++;
                 i = 0; while (*p && *p != '\n' && i < 31) d->name[i++] = *p++; d->name[i] = 0; }
      }
      while (*p && *p != '\n') p++;
      if (*p) p++;
    }
    if (bt) MemPtrFree(bt); }
  { char *sv = readAll("/PALM/Audio/sounds"), v[8], k[12]; UInt16 i;
    for (i = 0; i < 5; i++) { StrCopy(k, evKey[i]); keyValue(sv, k, v, sizeof(v)); if (v[0]) evOn[i] = v[0] == '1'; }
    if (sv) MemPtrFree(sv);
    firstLine("/PALM/Audio/quiet", v, sizeof(v)); if (v[0]) quiet = v[1] == 'n'; }
  firstLine("/PALM/battery", bat, sizeof(bat));
  battery = bat[0] ? (Int16)StrAToI(bat) : -1;
  charging = StrStr(bat, " 1") != NULL;
  nnotes = 0;
  if (latest) {   // what's new: the "- " lines
    char *p = latest;
    while (*p && nnotes < MAXN) {
      char *e = StrChr(p, '\n');
      if (e) *e = 0;
      if (p[0] == '-' && p[1] == ' ') { StrNCopy(notes[nnotes], p + 2, 419); notes[nnotes][419] = 0; nnotes++; }
      if (!e) break;
      p = e + 1;
    }
    MemPtrFree(latest);
  }
  if (info) MemPtrFree(info);
  StrPrintF(s, "%s|%s|%s|%s|%s|%d%d|%u|%s|%d%s|%u%u%s|%s%d%s", state, autoMode, version, storage, wifi, battery, charging, nnotes, ssh, btOn, btConn, npaired, nfound, btPin, radio, fileThere("/PALM/flightmode"), sshauth);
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
// s cut off with "..." so it is at most w wide, into out (64 bytes): a value must not run over the label next to it
static void fitInto(const char *s, FontID f, Coord w, char *out) {
  UInt16 n;
  StrNCopy(out, s, 60); out[60] = 0;
  if (kTextW(out, f) <= w) return;
  for (n = StrLen(out); n > 1; ) {
    n--;
    StrCopy(out + n, "...");
    if (kTextW(out, f) <= w) return;
  }
}
static void row(const char *label, const char *value) {   // label left, value right, dotted rule below
  Coord x;
  kText(label, 14, y + 10, stdFont, false);
  if (value) {
    char t[64];
    fitInto(value, boldFont, W - 28 - kTextW(label, stdFont) - 12, t);   // the room the label leaves
    kText(t, W - 14 - kTextW(t, boldFont), y + 10, boldFont, false);
  }
  for (x = 10; x < W - 10; x += 4) WinDrawPixel(x, y + 34);
  y += 36;
}

static void drawBT(void);
static void drawAdd(void);
static void drawAddPage(void);
static void drawSounds(void);
static void drawSettings(void);
static void drawQuick(void);
static void drawPlayOn(void);
static void bar(Boolean exit_, const char *label);
static void drawGroup(void);
static void drawReset(void);
static void drawResetSure(void);
static void drawResetDone(void);
static void drawDock(void);
static void drawPick(void);
static void drawShare(void);
static void drawWifi(void);
static void drawNews(void);
static void drawKbd(void);
static void drawScreen(void);
static void drawWidgets(void);
static void drawMaps(void);
static Boolean mapsTap(UInt16 id);
static void drawStorage(void);
static Boolean storageTap(UInt16 id);
static void stScan(void);
static Boolean mpPoll(void);
static void mpEnter(void);
static void drawWdStyle(void);
static void drawWdLock(void);
static void drawCast(void);
static Boolean scLoad(void);
static Boolean scOn;
static void back(void);
static void openPage(UInt8 p);
static void ddDraw(void);
static void drawPage(void) {
  char v[48];
  KButton *b;
  Boolean avail = !StrNCompare(state, "available ", 10), ready = !StrNCompare(state, "ready ", 6);
  kScreen();
  kRowH = fileThere("/PALM/touchsize") ? 56 : KT_ROW;
  kFill(0, 0, W, H, false);
  kClear();
  if (page == 1) { drawBT(); return; }
  if (page == 33) { drawPlayOn(); return; }
  if (page == 2) { drawAddPage(); return; }
  if (page == 3) { drawSounds(); return; }
  if (page == 4) { drawSettings(); return; }
  if (page == 16) { drawQuick(); return; }
  if ((page >= 10 && page <= 15) || page == 25) { drawGroup(); return; }
  if (page == 5) { drawDock(); return; }
  if (page == 6) { drawPick(); return; }
  if (page == 7) { drawWifi(); return; }
  if (page == 8) { drawShare(); return; }
  if (page == 9) { drawNews(); return; }
  if (page == 17) { drawKbd(); return; }
  if (page == 18) { drawScreen(); return; }
  if (page == 19) { drawCast(); return; }
  if (page == 20) { drawWidgets(); return; }
  if (page == 21) { drawWdStyle(); return; }
  if (page == 22) { drawWdLock(); return; }
  if (page == 23) { drawMaps(); return; }
  if (page == 24) { drawStorage(); return; }
  if (page == 30) { drawReset(); return; }
  if (page == 31) { drawResetSure(); return; }
  if (page == 32) { drawResetDone(); return; }
  kTitle("About this device", NULL);
  y = KTITLE + 4;
  head("SOFTWARE");
  row("OS", version[0] ? version : "...");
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
  if ((avail || ready || !StrNCompare(state, "downloading ", 12)) && nnotes) {   // the notes have a page of their own: they don't fit between the rows
    kAdd(B_NEWS, "", 0, y, W, 36);
    row("What's new  >", "");
  }
  head("THIS DEVICE");
  if (model[0]) row("Device", model);
  if (battery >= 0) StrPrintF(v, "%d %%%s", battery, charging ? ", charging" : ""); else StrCopy(v, "?");
  row("Battery", v);
  kAdd(B_SETUP, "", 0, y, W, 36);
  row("Set up, step by step  >", "");
  kAdd(B_RESTART, "", 0, y, W, 36);
  row(restartSure ? "Reboot OS: tap again" : "Reboot OS", "");
  bar(true, "Back");
}

static void drawNews(void) {   // what's new in the version on offer: every note, word-wrapped; the package loads while it is read
  UInt16 i;
  char v[40];
  Boolean down = !StrNCompare(state, "downloading ", 12), ready = !StrNCompare(state, "ready ", 6);
  KButton *b;
  kTitle("System", "What's new");
  y = KTITLE + 10;
  if (down) {   // a bar and the percent
    Coord bw = W - 28;
    StrPrintF(v, "Loading... %s%%", state + 12);
    kText(v, 14, y, boldFont, false);
    kFrame(14, y + 24, bw, 12, 2);
    kFill(16, y + 26, (Coord)((Int32)(bw - 4) * StrAToI(state + 12) / 100), 8, true);
    y += 48;
  } else if (ready) { StrPrintF(v, "%s is loaded. Tap Install when you are done.", state + 6); kText(v, 14, y, boldFont, false); y += 30; }
  for (i = 0; i < nnotes; i++) {
    const char *t = notes[i];
    kText("\x95", 12, y, stdFont, false);
    FntSetFont(stdFont);
    while (*t && y < H - 52) {
      UInt16 n = FntWordWrap(t, W - 44), len;
      if (!n) break;
      len = n;
      while (len && (t[len - 1] == ' ' || t[len - 1] == '\n')) len--;
      WinDrawChars(t, len, 28, y);
      y += FntCharHeight() + 2;
      t += n;
    }
    y += 8;
  }
  back();
  if (ready) { b = kAdd(B_UPDATE, "Install", W - 130, H - 42, 120, 34); b->inv = true; kDrawButton(b, boldFont); }
}
static void draw(void) { drawPage(); ddDraw(); }
static void back(void) { KButton *b = kAdd(B_BACK, "Done", 6, H - 42, 80, 34); kDrawButton(b, boldFont); }

// ------------------------------------------------------------------ Settings: everything in one place
static UInt32 callerCr;    // opened by an app's Bluetooth link (the file PALM/bluetooth holds its creator): Done on the Bluetooth page goes back to it
static void goCaller(void) {   // back to the app whose link brought us here
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  UInt32 cr = callerCr;
  callerCr = 0;
  if (cr && DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, cr, true, &card, &id) == errNone && id)
    SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static Boolean fileThere(const char *path) {
  FileRef f;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

// ------------------------------------------------------------------ drop-down lists
// A value with a choice opens a list of its entries (ddFor: which setting, or B_VIEW: System or Settings) over the
// page; a tap on an entry takes it, a tap anywhere else closes the list. While it is open only its entries are buttons.
static UInt16 ddFor, ddN, ddCur, ddPage;   // ddPage: which run of entries a long list shows
static Coord ddY;                       // the row the list belongs to
static const char *ddOpt[18];
static const char *const standOpt[3] = { "Off", "Turned left", "Turned right" };
static const char *const idleOpt[5] = { "Off", "1 min", "5 min", "10 min", "30 min" };
static const char *const idleVal[5] = { "", "1", "5", "10", "30" };
// Power modes: what the Kindle does when you stop touching it. libkindle dims the light (PALM/powermode), "Lock after" is the
// lock, power.sh switches Wi-Fi off while locked; the fourth also lets the Kindle really sleep (Power saving).
static const char *const pmOpt[4] = { "Normal", "Balanced", "Saver", "Maximum" };
static const char *const pmVal[4] = { "normal", "balanced", "saver", "max" };
static const char *const pmLock[4] = { "", "5", "1", "1" };   // "Lock after" minutes, none for Normal
static UInt16 pmNow(void) {
  char k[12];
  UInt16 i;
  firstLine("/PALM/powermode", k, sizeof(k));
  for (i = 0; i < 4; i++) if (!StrCompare(k, pmVal[i])) return i;
  return 0;
}
static const char *const qhOpt[4] = { "Off", "30 min", "1 hour", "2 hours" };
static const char *const viewOpt[2] = { "System", "Settings" };
static Boolean isMenu(UInt16 id) { return id == B_KEYFX || id == B_TOUCH || id == B_HOLD || id == B_START || id == B_STAND || id == B_IDLE || id == B_QHOUR || id == B_ART || id == B_KBD || id == B_PMODE || id == B_ICONS || id == B_PIXEL || id == B_SSHAUTH || id == B_SSHPORT; }
// Accessibility. Touch size: Normal (rows 48) or Large (56), PALM/touchsize; the shared rows of kui.h follow kRowH. Long press: PALM/holdms,
// the time a key is held before its variants show (libpumpkin dia.c reads it; 500 is the default, kbdhold.patch).
static const char *const touchName[2] = { "Normal", "Large" };
static const char *const keyName[3] = { "Nothing", "Outline", "Filled" };   // what a touched key shows: PALM/keyfx "none", "outline" (also when the file is absent) or anything else (the old empty file)
static UInt16 keyNow(void) { char k[10]; if (!fileThere("/PALM/keyfx")) return 1; firstLine("/PALM/keyfx", k, sizeof(k)); return k[0] == 'o' ? 1 : k[0] == 'n' ? 0 : 2; }   // no file: the outline (libpumpkin keyfxdefault.patch)
static const char *const holdName[4] = { "0.3 s", "0.5 s", "0.8 s", "1.2 s" }, *const holdVal[4] = { "300", "500", "800", "1200" };
static UInt16 holdNow(void) {
  char k[8]; UInt16 i;
  firstLine("/PALM/holdms", k, sizeof(k));
  for (i = 0; i < 4; i++) if (!StrCompare(k, holdVal[i])) return i;
  return 1;
}
// Pixel style (PALM/pixelstyle, read by the start script when Palm OS starts; docs/SHARP.md): Sharp, the default, 2 x 2 panel pixels for each
// (smaller controls, more on screen, no blur from scaling), or Retro, the older 402 x 544 grid. What runs now shows in the height: Retro's is 468 at most, Sharp's 648.
static const char *const pxName[2] = { "Larger", "More space" };
static const char *const pxHelp = "More space: smaller controls, more on screen. Applies after the next start.";
static UInt16 pxStyle(void) {
  char w[8];
  firstLine("/PALM/pixelstyle", w, sizeof(w));
  return !StrCompare(w, "retro") ? 0 : 1;   // Sharp is the default: only the word retro chooses Retro
}
static UInt8 lookFrom;    // Look: the first row shown; rows that do not fit above the bar go on a second part (< and >)
static Int16 lookN, lookFit;
#define LOOK(...) do { if (lookN >= lookFrom && lookN < lookFrom + lookFit) { __VA_ARGS__; } lookN++; } while (0)
static const char *kbdName[5] = { "QWERTZ Deutsch", "QWERTY English", "AZERTY Fran\xE7" "ais", "QWERTY Espa\xF1ol", "QWERTY Nordic" };
static void audio(const char *line);
static void rule48(Coord ry) {   // the dotted rule of a settings row: 2 x 2 dots, one every 6
  Coord x;
  for (x = 12; x < W - 12; x += 6) kFill(x, ry, 2, 2, true);
}
static void chevron(Coord x, Coord cy) {   // drawn, not typed into the label
  Coord k;
  for (k = 0; k < 6; k++) { kFill(x + k * 2, cy - 6 + k, 3, 2, true); kFill(x + k * 2, cy + 5 - k, 3, 2, true); }
}
// a row 48 units high, the whole of it a button: label left, value right; a value ending in ">" shows a chevron instead
static void item(UInt16 id, const char *label, const char *value) {
  char v[48], t[64];
  UInt16 n;
  Boolean go;
  StrNCopy(v, value, sizeof(v) - 1); v[sizeof(v) - 1] = 0;
  n = StrLen(v);
  while (n && (v[n - 1] == '>' || v[n - 1] == ' ')) n--;
  go = StrLen(value) && value[StrLen(value) - 1] == '>';
  v[n] = 0;
  kAdd(id, "", 0, y, W, kRowH);
  kText(label, 12, y + 15 + (kRowH - 48) / 2, stdFont, false);
  fitInto(v, boldFont, W - (go ? 34 : 12) - 12 - kTextW(label, stdFont) - 12, t);   // the room the label leaves
  kText(t, W - (go ? 34 : 12) - kTextW(t, boldFont), y + 15 + (kRowH - 48) / 2, boldFont, false);
  if (go) chevron(W - 26, y + 22 + (kRowH - 48) / 2);
  rule48(y + kRowH - 2);
  y += kRowH;
}
// a setting that is on or off: Palm's checkbox at the right (kui.h); the tap flips it and redraws only the box
static void itemToggle(UInt16 id, const char *label, Boolean on) {
  kToggleRow(id, label, NULL, y, on);
  y += kRowH;
}
static const char *const authName[3] = { "Key only", "Password", "No password" }, *const authWord[3] = { "key", "password", "open" };
static UInt16 authNow(void) { return !StrCompare(sshauth, "open") ? 2 : !StrCompare(sshauth, "password") ? 1 : 0; }
static const char *sshPort(void) {   // from "on PORT ADDRESS" or "off PORT"
  const char *p = StrChr(ssh, ' ');
  return p && !StrNCompare(p + 1, "22 ", 3) ? "22" : p && !StrCompare(p + 1, "22") ? "22" : "2222";
}
static void itemMenu(UInt16 id, const char *label, const char *value) {   // like item, with the sign of a list
  kAdd(id, "", 0, y, W, kRowH);
  kText(label, 12, y + 15 + (kRowH - 48) / 2, stdFont, false);
  kText(value, kValueRight - kTextW(value, boldFont), y + 15 + (kRowH - 48) / 2, boldFont, false);
  kTriangle(W - KT_CHECK_RIGHT - KT_CHECK_BOX / 2 - 4, y + 22 + (kRowH - 48) / 2);   // centred in the checkbox's column
  rule48(y + kRowH - 2);
  y += kRowH;
}
// a group of the top page: the name in bold, under it a line of what is set
static void groupRow(UInt16 id, const char *name, const char *what, Int16 gh) {
  char t[64];
  kAdd(id, "", 0, y, W, gh);
  kText(name, 12, y + 4 + (gh - 48) / 2, boldFont, false);
  fitInto(what, stdFont, W - 46, t);
  kText(t, 12, y + 24 + (gh - 48) / 2, stdFont, false);
  chevron(W - 26, y + 22 + (gh - 48) / 2);
  rule48(y + gh - 2);
  y += gh;
}
// Home's start screen: one word in PALM/launcher (apps/Home/launchers.h)
static const char *iconWord[] = { "classic", "line", "tile", "two" };   // PALM/iconset: Home's icon style
static const char *iconName[] = { "Classic", "Line", "Tile", "Two-tone" };
static UInt16 iconStyle(void) {
  char w[12];
  UInt16 i;
  firstLine("/PALM/iconset", w, sizeof(w));
  for (i = 1; i < 4; i++) if (!StrCompare(w, iconWord[i])) return i;
  return 0;
}
static const char *startWord[] = { "classic", "daily", "write", "town" };
static const char *startName[] = { "Classic grid", "Daily sheet", "Write", "Kiez" };
static UInt16 startScreen(void) {
  char w[12];
  UInt16 i;
  firstLine("/PALM/launcher", w, sizeof(w));
  for (i = 1; i < 4; i++) if (!StrCompare(w, startWord[i])) return i;
  return 0;
}
static void bar(Boolean exit_, const char *label) {   // the bottom bar: Back or Done at the left, Exit to Kindle when this is the top
  KButton *b = kAdd(B_BACK, label, 6, H - 42, 80, 34);
  kDrawButton(b, boldFont);
  if (exit_) { b = kAdd(B_EXIT, "Exit to Kindle", W - 162, H - 42, 156, 34); kDrawButton(b, boldFont); }
  if (exit_ && page == 4) { b = kAdd(B_QUICK, "Quick", 96, H - 42, 90, 34); kDrawButton(b, boldFont); }
}
static UInt8 grpFrom;   // the group page a shortcut was tapped on: Back goes there, not to the top
static void drawSettings(void) {   // the top: eight groups, each with a line of what is set; a group opens its own short page
  char v[60], k[8];
  Boolean avail = !StrNCompare(state, "available ", 10), ready = !StrNCompare(state, "ready ", 6), loading = !StrNCompare(state, "downloading ", 12);
  kTitle("Settings", NULL);
  y = KTITLE + 4;
  if (avail || ready || loading) {   // the card shows only when there is an update
    KButton *ub;
    Coord bw = 96;
    kFrame(10, y, W - 20, 52, 2);
    StrPrintF(v, "Update %s", avail ? state + 10 : ready ? state + 6 : "loading");
    kText(v, 20, y + 6, boldFont, false);
    kText(ready ? "Ready to install" : loading ? "Loading in the background" : "Read what is new, then install", 20, y + 28, stdFont, false);
    ub = kAdd(ready || avail ? B_UPDATE : B_NEWS, ready ? "Restart" : "Details", W - 20 - bw, y + 8, bw, 36);
    ub->inv = true;
    kDrawButton(ub, boldFont);
    y += 60;
  }
  { Int16 gh = (H - 44 - y) / 8;   // eight groups: a little tighter where they would not fit, then in two parts
    if (gh < 40 || kRowH > KT_ROW) gh = kRowH; else if (gh > kRowH) gh = kRowH;
    lookFit = (H - 44 - y) / gh; if (lookFit < 8) lookFit--; else lookFit = 8;
    lookN = 0; if (lookFrom >= 8) lookFrom = 0;
  StrCopy(v, fileThere("/PALM/dark") ? "Dark" : "Light"); if (fileThere("/PALM/boldtext")) StrCat(v, ", bold");
  StrCat(v, " \x95 "); StrCat(v, iconName[iconStyle()]); StrCat(v, " icons");
  LOOK(groupRow(B_G1, "Display", v, gh));
  StrCopy(v, startName[startScreen()]); StrCat(v, " \x95 widgets, dock");
  LOOK(groupRow(B_G7, "Home and lock screen", v, gh));
  firstLine("/PALM/keyboard", k, sizeof(k));
  StrCopy(v, kbdName[k[0] >= '0' && k[0] <= '4' ? k[0] - '0' : 0]);
  LOOK(groupRow(B_G5, "Typing and sound", v, gh));
  firstLine("/PALM/autolock", k, sizeof(k));
  StrCopy(v, pmOpt[pmNow()]);
  if (k[0]) { StrCat(v, " \x95 locks after "); StrCat(v, k); StrCat(v, " min"); } else StrCat(v, " \x95 never locks");
  LOOK(groupRow(B_G2, "Battery and sleep", v, gh));
  StrCopy(v, fileThere("/PALM/Security/encrypted") ? "Encryption on" : "Encryption off");
  if (fileThere("/PALM/Security/sealfail")) StrCat(v, " \x95 last save failed");   // vault.sh writes this when sealing fails
  LOOK(groupRow(B_G3, "Privacy and security", v, gh));
  StrCopy(v, !StrCompare(wifi, "CONNECTED") ? "Wi-Fi connected" : "Wi-Fi not connected");
  if (!noBT) StrCat(v, btOn == 0 ? " \x95 Bluetooth off" : btConn[0] ? " \x95 Bluetooth connected" : " \x95 Bluetooth on");
  LOOK(groupRow(B_G4, "Connections", v, gh));
  StrPrintF(v, "%s GB free \x95 maps", storage[0] ? storage : "?");
  LOOK(groupRow(B_G8, "Storage and offline", v, gh));
  StrPrintF(v, "OS %s", version[0] ? version : "...");
  if (model[0]) { StrCat(v, " \x95 "); StrNCat(v, model, sizeof(v) - 1 - StrLen(v)); }
  LOOK(groupRow(B_G6, "About", v, gh));
  if (lookN > lookFit) {   // the bottom bar is full here: the second part has a row of its own
    groupRow(B_MORE, lookFrom ? "Back to the first" : "More", lookFrom ? "Display, typing, battery" : "The other groups", gh); }
  }
  bar(true, "Done");
}
// Reset OS (design boards Reset 1 to 3): for before the Kindle is given away. Page 30 says what goes and what stays and asks about the
// own apps and music in palm/; page 31 asks to type RESET. Then Palm OS closes with PALM/Kindle/launch = reset (or reset-all) and run.sh
// does the rest (reset.sh; with encryption it asks the passphrase again there, before anything goes).
static Boolean rAll;   // also delete palm/ (your own apps and offline music)
static char rWord[8];
static UInt8 rN;
static void para(const char *t, FontID f, Coord x) {   // word-wrapped, from y down
  FntSetFont(f);
  while (*t) {
    UInt16 n = FntWordWrap(t, W - x - 14), len;
    if (!n) break;
    len = n;
    while (len && (t[len - 1] == ' ' || t[len - 1] == '\n')) len--;
    WinDrawChars(t, len, x, y);
    y += FntCharHeight() + 2;
    t += n;
  }
}
static void resetLine(const char *t, Boolean box, Boolean on, Coord rh) {   // a line of the lists: a tick box, or empty for what stays
  if (box) { kFill(14, y + (rh - 24) / 2, 24, 24, false); kFrame(14, y + (rh - 24) / 2, 24, 24, 2); if (on) kFill(20, y + (rh - 24) / 2 + 6, 12, 12, true); }
  kText(t, 50, y + (rh - 18) / 2, stdFont, false);
  y += rh;
}
static void drawReset(void) {
  Coord rh = H >= 660 ? 34 : 26;
  kTitle("Reset OS", NULL);
  y = KTITLE + 6;
  para("Use this before you give the Kindle away or sell it. Palm OS then starts again like new.", stdFont, 14);
  y += 4;
  head("CLEARED");
  resetLine("Accounts and passwords", true, true, rh);
  resetLine("Mail, notes, contacts, calendar", true, true, rh);
  resetLine("Nextcloud, Mastodon, Bluesky logins", true, true, rh);
  resetLine("Settings, favorites, history", true, true, rh);
  resetLine("Passphrase and the encrypted vault", true, true, rh);
  resetLine("Logs and caches", true, true, rh);
  if (H >= 600) {
    head("STAYS");
    resetLine("Palm OS and its apps", false, false, rh);
    resetLine("Books and files outside Palm OS", false, false, rh);
    resetLine("The Kindle's Wi-Fi and Amazon account", false, false, rh);
  } else { kText("Stays: Palm OS and its apps, your books, the Kindle's Wi-Fi", 14, y + 4, stdFont, false); y += 28; }
  head("YOUR OWN APPS AND OFFLINE MUSIC (palm/)");
  kAdd(B_RKEEP, "", 0, y, W, rh + 6); resetLine("Keep them", true, !rAll, rh + 6);
  kAdd(B_RDEL, "", 0, y, W, rh + 6); resetLine("Delete them too", true, rAll, rh + 6);
  { KButton *b = kAdd(B_RCANCEL, "Cancel", 6, H - 42, 120, 34); kDrawButton(b, boldFont);
    b = kAdd(B_RNEXT, "Next", W - 126, H - 42, 120, 34); kDrawButton(b, boldFont); }
}
static void drawResetSure(void) {
  KButton *b;
  Boolean ok = rN == 5 && !StrCompare(rWord, "RESET");
  kTitle("Reset OS", NULL);
  y = KTITLE + 10;
  kText("Erase everything you made?", 14, y, boldFont, false); y += 30;
  para("This cannot be undone. Everything on the list before is cleared.", stdFont, 14);
  if (rAll) para("Your own apps and offline music in palm/ go too.", stdFont, 14); else para("Your own apps and offline music are kept.", stdFont, 14);
  y += 8;
  kText("Type RESET to continue", 14, y, boldFont, false); y += 26;
  kFrame(14, y, W - 28, 44, 2);
  kText(rWord, 24, y + 12, boldFont, false);
  kFill(26 + kTextW(rWord, boldFont), y + 8, 2, 28, true);
  y += 54;
  if (fileThere("/PALM/Security/encrypted") && y < H - 110) para("Encryption is on: Palm OS asks for the passphrase next.", stdFont, 14);
  b = kAdd(B_RCANCEL, "Cancel", 6, H - 42, 120, 34); kDrawButton(b, boldFont);
  b = kAdd(B_RGO, "Reset", W - 126, H - 42, 120, 34); b->off = !ok; kDrawButton(b, boldFont);
}

// Reset 5: shown once at the first start after a Reset (reset.sh leaves PALM/Reset/done; Home opens System for it before the setup wizard)
static void drawResetDone(void) {
  Coord x;
  KButton *b;
  static const char *const todo[3] = {
    "Revoke app passwords and tokens you made for Nextcloud, Mastodon, Bluesky and your mail. They stay valid on those services until you delete them there.",
    "Remove your Wi-Fi networks in the Kindle's own settings.",
    "Deregister the Kindle from your Amazon account, if you give it away." };
  UInt16 i;
  kTitle("Reset OS", NULL);
  y = KTITLE + 12;
  kText("Palm OS is like new", 14, y, boldFont, false); y += 34;
  para("The next start shows the setup wizard. Three things stay with you or with the Kindle, and Palm OS cannot do them:", stdFont, 14);
  y += 6;
  head("STILL TO DO");
  for (i = 0; i < 3; i++) {
    Coord y0 = y;
    kFrame(14, y0, 26, 26, 2);
    { char n[2]; n[0] = '1' + i; n[1] = 0; kText(n, 23, y0 + 4, boldFont, false); }
    para(todo[i], stdFont, 52);
    y += 8;
  }
  (void)x;
  b = kAdd(B_REXIT, "Exit to Kindle", 6, H - 42, 160, 34); kDrawButton(b, boldFont);
  b = kAdd(B_RDONE, "Set up now", W - 166, H - 42, 160, 34); kDrawButton(b, boldFont);
}
// Every group page lists its rows through LOOK, so what does not fit above the bottom bar goes on a second part (< and >).
// A setting lives in one group. A shortcut row in another group shows its value and opens the page where it lives.
static void quietText(char *v) {
  UInt32 end = quietEnd(), now = TimGetSeconds() - 2082844800UL;   // Quiet hour: Wi-Fi off until then (quiet.sh)
  if (end > now) { DateTimeType d; char hm[timeStringLength + 4]; TimSecondsToDateTime(end + 2082844800UL, &d); TimeToAscii(d.hour, d.minute, PrefGetPreference(prefTimeFormat), hm); StrPrintF(v, "until %s", hm); }
  else StrCopy(v, "Off");
}
static void batteryText(char *v) {
  if (battery >= 0) StrPrintF(v, "%d %%%s", battery, charging ? ", charging" : ""); else StrCopy(v, "?");
}
static void note(const char *text) {   // a line of help under the rows, only where it fits
  if (!lookFrom && y + 28 <= H - 44) kText(text, 12, y + 8, stdFont, false);
  y += 20;
}
static void drawGroup(void) {
  char v[48], k[8];
  kTitle(page == 10 ? "Display" : page == 11 ? "Battery and sleep" : page == 12 ? "Privacy and security" : page == 13 ? "Connections" :
         page == 14 ? "Typing and sound" : page == 15 ? "Home and lock screen" : "Storage and offline", NULL);
  y = KTITLE + 4;
  lookN = 0; lookFit = (H - 44 - y) / kRowH;
  if (page == 10) {   // Display
    LOOK(itemToggle(B_DARK, "Dark mode", fileThere("/PALM/dark")));
    LOOK(itemToggle(B_BOLD, "Bold text", fileThere("/PALM/boldtext")));   // the system reads it when an app starts
    LOOK({ UInt16 s = pxStyle(); StrCopy(v, pxName[s]); if ((s == 1) != (H > 480)) StrCat(v, ", next start"); itemMenu(B_PIXEL, "Resolution", v); });
    LOOK(itemMenu(B_ICONS, "Icon style", iconName[iconStyle()]));
    LOOK(itemMenu(B_TOUCH, "Touch size", touchName[fileThere("/PALM/touchsize") ? 1 : 0]));
    note("Touch size Large: rows 56 high instead of 48.");
  } else if (page == 11) {   // Battery and sleep
    LOOK(itemMenu(B_PMODE, "Power mode", pmOpt[pmNow()]));
    LOOK(itemToggle(B_SAVE, "Power saving", fileThere("/PALM/powersave")));
    LOOK(itemToggle(B_SWIPE, "Wake by swipe", fileThere("/PALM/touchwake")));
    LOOK({ firstLine("/PALM/autolock", k, sizeof(k));
           if (k[0]) { StrCopy(v, k); StrCat(v, " min"); } else StrCopy(v, "Off");
           itemMenu(B_IDLE, "Lock after", v); });
    LOOK({ quietText(v); itemMenu(B_QHOUR, "Quiet hour, Wi-Fi off", v); });
    LOOK({ firstLine("/PALM/nightstand", k, sizeof(k));
           itemMenu(B_STAND, "Night stand, lying", k[0] == '1' ? "Turned left" : k[0] == '2' ? "Turned right" : "Off"); });
    LOOK({ batteryText(v); StrCat(v, "  >"); item(B_G6, "Battery level", v); });   // shortcut: About
    note("Power mode sets Lock after and Power saving too.");
  } else if (page == 12) {   // Privacy and security
    LOOK(item(B_PIN, "PIN lock", ">"));
    LOOK(item(B_ENC, "Encryption", fileThere("/PALM/Security/encrypted") ? (fileThere("/PALM/Security/sealfail") ? "On, save failed  >" : "On  >") : "Off  >"));
    if (StrCompare(ssh, "none")) {   // KOReader's SSH server, when KOReader has one
      LOOK({
        if (ssh[0] && StrCompare(ssh, "...")) {
          Boolean sshOn = !StrNCompare(ssh, "on ", 3);
          char sub[40], pt[8]; const char *port = ssh + 3, *addr = port; UInt16 n = 0;   // "on PORT ADDRESS": the line under it is what to type on the computer
          sub[0] = 0;
          while (sshOn && *addr && *addr != ' ') addr++;
          if (sshOn && *addr == ' ' && addr[1] && addr[1] != '?') {
            while (port + n < addr && n < sizeof(pt) - 1) { pt[n] = port[n]; n++; }
            pt[n] = 0;
            StrPrintF(sub, "root@%s  port %s", addr + 1, pt);
          }
          kToggleRow(B_SSH, "SSH server", sub[0] ? sub : NULL, y, sshOn); y += kRowH;
        }
        else item(B_SSH, "SSH server", "\x85");   // asked for, not known yet
      });
      if (sshauth[0]) {
        LOOK(itemMenu(B_SSHAUTH, "SSH sign-in", authName[authNow()]));
        LOOK(itemMenu(B_SSHPORT, "SSH port", sshPort()));
        if (!StrCompare(sshauth, "open")) note("No password: anyone on this Wi-Fi gets in.");
      }
    }
    LOOK(item(B_RESET, "Reset OS", ">"));
  } else if (page == 13) {   // Connections
    LOOK(item(B_WIFI, "Wi-Fi", !wifi[0] ? "...  >" : !StrCompare(wifi, "CONNECTED") ? "connected  >" : "not connected  >"));
    if (!noBT) LOOK(item(B_BT, "Bluetooth", btOn == 0 ? "off  >" : btConn[0] ? "connected  >" : "nothing connected  >"));
    scLoad();
    LOOK(item(B_SCREEN, "Screen in browser", scOn ? "On  >" : "Off  >"));
    if (StrCompare(ssh, "none")) LOOK(item(B_G3, "SSH server", !StrNCompare(ssh, "on ", 3) ? "On  >" : !StrNCompare(ssh, "off", 3) ? "Off  >" : "\x85  >"));   // shortcut: Privacy
    LOOK({ quietText(v); StrCat(v, "  >"); item(B_G2, "Quiet hour, Wi-Fi off", v); });   // shortcut: Battery and sleep
  } else if (page == 14) {   // Typing and sound
    LOOK({ firstLine("/PALM/keyboard", k, sizeof(k));
           itemMenu(B_KBD, "Keyboard", kbdName[k[0] >= '0' && k[0] <= '4' ? k[0] - '0' : 0]); });
    LOOK(itemToggle(B_KBCLOSED, "Keyboard closed at start", !fileThere("/PALM/kbopen")));   // On: no open keyboard at the start that closes a moment later (one refresh less); takes effect at the next start
    LOOK(itemToggle(B_SHARPKBD, "Sharp keyboard", fileThere("/PALM/sharpkbd")));   // On: the keys are drawn at the screen's own resolution (round corners, letters keep their width)
    LOOK(itemMenu(B_KEYFX, "Key press", keyName[keyNow()]));   // On: no key highlight, no refresh for the key, the letter comes sooner (libpumpkin reads the file)
    LOOK(itemMenu(B_HOLD, "Long press", holdName[holdNow()]));
    LOOK(item(B_SOUNDS, "Sounds", ">"));
    if (!noBT) LOOK(item(B_BT, "Bluetooth", btOn == 0 ? "off  >" : btConn[0] ? "connected  >" : "nothing connected  >"));   // shortcut: keyboards and speakers
    note("Long press: how long a key is held for its variants.");
  } else if (page == 15) {   // Home and lock screen
    LOOK(itemMenu(B_START, "Home screen", startName[startScreen()]));
    LOOK(item(B_WIDGETS, "Widgets", ">"));
    LOOK(item(B_DOCK, "Dock buttons", ">"));
    LOOK(itemToggle(B_DEP, "Next train on Home", !fileThere("/PALM/Departures/quiet")));
    LOOK({ firstLine("/PALM/Weather/place", v, 20);
           if (v[0]) StrCat(v, "  >"); else StrCopy(v, "Off  >");
           item(B_WEATHER, "Weather", v); });
    LOOK(itemToggle(B_BEDQ, "Bedtime question when charging", !fileThere("/PALM/bedtime_off")));
    LOOK({ firstLine("/PALM/lockart", k, sizeof(k));
           itemMenu(B_ART, "Lock picture", artNo(k[0]) ? artNames[artNo(k[0]) - 1] : k[0] == 'd' ? "Daily" : "Off"); });
  } else {   // Storage and offline
    LOOK({ StrPrintF(v, "%s GB free", storage[0] ? storage : "?"); StrCat(v, "  >"); item(B_STORAGE, "Storage", storage[0] ? v : "..."); });
    LOOK(item(B_MAPS, "Offline maps", ">"));
  }
  if (lookFrom) { KButton *b = kAdd(B_PREV, "<", W - 110, H - 42, 48, 34); kDrawButton(b, boldFont); }
  if (lookFrom + lookFit < lookN) { KButton *b = kAdd(B_NEXT, ">", W - 56, H - 42, 48, 34); kDrawButton(b, boldFont); }
  bar(false, "Back");
}
// the quick center: the things you reach for often, on one screen of their own (light, volume, six switches)
// Screen in browser: screen.sh writes "off", or "on", the address and the code
static Boolean scWait, scControl, scConn;   // scConn: a browser has been at it in the last 45 s (the server writes its time to PALM/Screen/connected)
static char scAddr[40], scCode[12], scSig[80];
static Boolean scLoad(void) {   // true when it changed
  char *p = readAll("/PALM/Screen/state"), *q, *f[4], *cn = readAll("/PALM/Screen/connected");
  UInt16 i;
  Boolean changed = !p ? scSig[0] != 0 : StrNCompare(p, scSig, sizeof(scSig) - 1) != 0, was = scConn;
  { Int32 now = (Int32)ktzUtc();   // the server writes UTC, and so does TimGetSeconds (tz.h)
    scConn = cn && p && (now - (Int32)StrAToI(cn) < 45) && (now - (Int32)StrAToI(cn) > -45);
    if (cn) MemPtrFree(cn); }
  if (scConn != was) changed = true;
  scOn = false; scControl = false; scAddr[0] = 0; scCode[0] = 0; scSig[0] = 0;
  if (!p) return changed;
  StrNCopy(scSig, p, sizeof(scSig) - 1); scSig[sizeof(scSig) - 1] = 0;
  for (i = 0, q = p; i < 4; i++) { f[i] = q; if (q) { q = StrChr(q, '\n'); if (q) *q++ = 0; } }
  if (f[0] && !StrCompare(f[0], "on")) {
    scOn = true;
    if (f[1]) { StrNCopy(scAddr, f[1], sizeof(scAddr) - 1); scAddr[sizeof(scAddr) - 1] = 0; }
    if (f[2]) { StrNCopy(scCode, f[2], sizeof(scCode) - 1); scCode[sizeof(scCode) - 1] = 0; }
    scControl = f[3] && !StrCompare(f[3], "control");
  }
  MemPtrFree(p);
  if (changed) scWait = false;
  return changed;
}
static Boolean scDarkSoon;
static UInt32 scSoonAt;   // asked for: the page is drawn as it will be, since the panel stops right after
static Boolean scDark(void) {   // libkindle leaves the panel alone while PALM/Screen/headless is there
  char *p = readAll("/PALM/Screen/headless");
  Boolean d = p != NULL;
  if (p) MemPtrFree(p);
  return d;
}
static Int16 qvol = -1;
static Boolean fromDock;   // opened by the adjust icon over another app: Done goes back there
static UInt8 directPage;   // the page the quick settings card asked for
static Boolean closing;    // Done was touched: close when the finger lifts, or the app underneath gets the rest of the tap
static void quickClose(void) { EventType q; MemSet(&q, sizeof(q), 0); q.eType = appStopEvent; EvtAddEventToQueue(&q); }
static Boolean outputOwn(void) {   // which Bluetooth stack the sound goes to
  char v[8];
  firstLine("/PALM/Audio/stack.want", v, sizeof(v));
  if (v[0]) return v[0] == 'o';
  return !fileThere("/PALM/Audio/amazon");
}
static Int16 lightNow(void) {
  char k[8];
  Int16 v;
  firstLine("/PALM/light", k, sizeof(k));
  if (!k[0]) firstLine("/PALM/light_now", k, sizeof(k));
  v = StrAToI(k);
  return v < 0 ? 0 : v > 24 ? 24 : v;
}
static Int16 warmNow(void) {   // the warm light level: run.sh writes PALM/warm_now at start, the tile writes PALM/warm
  char k[8];
  Int16 v;
  firstLine("/PALM/warm", k, sizeof(k));
  if (!k[0]) firstLine("/PALM/warm_now", k, sizeof(k));
  v = StrAToI(k);
  return v < 0 ? 0 : v > 24 ? 24 : v;
}
#define QBX (12 + 44 + 8)   // the bar between - and +: from here, W - 2 * QBX wide
// where the bars of the last drawing are, for the tap (a bar step is where the pen is): the light's, the warmth's, how many steps the light has
static Coord qLx0 = QBX, qLbw = 0, qWx0 = 0, qWbw = 0;
static Int16 qLsteps = 12;
// - and +, and a bar whose steps can be tapped, in a strip wpx wide from x0 (the whole width, or half of it with the warm light next to it); y is not moved
static void qStepAt(const char *label, Int16 val, Int16 max, Int16 steps, UInt16 idMinus, UInt16 idBar, Coord x0, Coord wpx) {
  Coord x, bx = x0 + 44 + 8, bw = wpx - 2 * (44 + 8), i, by = y + 22;
  char t[16];
  KButton *b;
  kText(label, x0, y + 2, boldFont, false);
  StrPrintF(t, "%d / %d", val, max);
  kText(t, x0 + wpx - kTextW(t, boldFont), y + 2, boldFont, false);
  b = kAdd(idMinus, "-", x0, by, 44, 36); kDrawButton(b, boldFont);
  b = kAdd(idMinus + 1, "+", x0 + wpx - 44, by, 44, 36); kDrawButton(b, boldFont);
  kAdd(idBar, "", bx, by, bw, 36);   // one target for the whole bar: the step is where the pen is
  for (i = 0; i < steps; i++) {
    x = bx + (Coord)((Int32)bw * i / steps);
    kFrame(x, by + 7, (Coord)((Int32)bw * (i + 1) / steps) - (x - bx) - 3, 22, 2);
    if ((Int32)i * max < (Int32)val * steps) kFill(x + 2, by + 9, (Coord)((Int32)bw * (i + 1) / steps) - (x - bx) - 7, 18, true);
  }
}
static void qStep(const char *label, Int16 val, Int16 max, Int16 steps, UInt16 idMinus, UInt16 idBar) {   // the whole width
  qStepAt(label, val, max, steps, idMinus, idBar, 12, W - 24);
  y += 66;
}
// cut off with "..." at the tile's edge
static void qText(const char *s, Coord x, Coord y, Coord width, FontID f, Boolean on) {
  char t[64];
  UInt16 n;
  FntSetFont(f);
  if (kTextW(s, f) <= width) { kText(s, x, y, f, on); return; }
  n = StrLen(s) < 60 ? StrLen(s) : 60;
  for (; n > 1; n--) {
    MemMove(t, s, n);
    StrCopy(t + n, "...");
    if (kTextW(t, f) <= width) break;
  }
  kText(t, x, y, f, on);
}
#define QGEAR 46   // the settings section at the right end of a tile
#define QH 56      // a tile's height; QH + 6 from one row to the next (four rows fit above the bar with the dock)
// gearId: the tile gets a small section of its own with the settings icon (three sliders), which opens that page
static void qTile(UInt16 id, UInt16 gearId, Coord x, const char *name, const char *value, Boolean on) {
  Coord w = (W - 36) / 2, tw = gearId ? w - QGEAR : w;
  kAdd(id, "", x, y, tw, QH);
  if (on) kFill(x, y, w, QH, true);
  kFrame(x, y, w, QH, 2);
  qText(name, x + 10, y + 7, tw - 20, boldFont, on);
  qText(value, x + 10, y + 31, tw - 20, stdFont, on);   // a speaker's name is often longer than the tile
  if (gearId) {
    Coord gx = x + tw, k;
    kAdd(gearId, "", gx, y, QGEAR, QH);
    kFill(gx, y + 7, 2, 42, !on);   // the dividing line
    for (k = 0; k < 3; k++) {   // sliders: a line with a knob on it
      Coord ly = y + 14 + k * 12;
      kFill(gx + 10, ly + 2, 26, 2, !on);
      kFill(gx + 12 + (k == 1 ? 12 : k == 2 ? 4 : 18), ly - 1, 6, 8, !on);
    }
  }
}
static Int16 screenTurn(void) {   // how far the picture is turned (libkindle reads the same file)
  char k[8];
  Int16 deg;
  firstLine("/PALM/rotate", k, sizeof(k));
  deg = k[0] ? StrAToI(k) : 0;
  return deg == 90 || deg == 180 || deg == 270 ? deg : 0;
}
// ------------------------------------------------------------------ Play on: this Kindle or an AirPlay speaker (audio.sh)
// The search starts when the page opens. PALM/Audio/raop: AirPlay is installed; speakers: "address|port|name";
// airplay: the chosen one, as a line of speakers.
#define AIRMAX 6
static UInt32 airSum;
static void airName(char *name) {   // the chosen speaker, "" for this Kindle
  char t[112], *p;
  name[0] = 0;
  firstLine("/PALM/Audio/airplay", t, sizeof(t));
  if ((p = StrChr(t, '|')) != NULL && (p = StrChr(p + 1, '|')) != NULL) { StrNCopy(name, p + 1, 47); name[47] = 0; }
}
static UInt16 airList(char who[AIRMAX][96], char names[AIRMAX][48]) {
  char *f = readAll("/PALM/Audio/speakers"), *p, *a, *b, *e;
  UInt16 n = 0;
  if (!f) return 0;
  for (p = f; *p && n < AIRMAX; p = e) {
    if ((e = StrChr(p, '\n')) != NULL) *e++ = 0; else e = p + StrLen(p);
    if ((a = StrChr(p, '|')) == NULL || (b = StrChr(a + 1, '|')) == NULL || !b[1]) continue;
    *a = 0; *b = 0;
    StrNCopy(names[n], b + 1, 47); names[n][47] = 0;
    if (StrLen(p) + StrLen(a + 1) + StrLen(names[n]) + 3 <= 96) { StrPrintF(who[n], "%s %s %s", p, a + 1, names[n]); n++; }
  }
  MemPtrFree(f);
  return n;
}
static Boolean airSearching(void) { char t[40]; firstLine("/PALM/Audio/status", t, sizeof(t)); return !StrNCompare(t, "busy looking for speakers", 25); }
static Boolean airChanged(void) {
  static const char *file[3] = { "/PALM/Audio/speakers", "/PALM/Audio/airplay", "/PALM/Audio/status" };
  UInt32 h = 0;
  UInt16 i;
  char *f, *p;
  for (i = 0; i < 3; i++) if ((f = readAll(file[i])) != NULL) { for (p = f; *p; p++) h = h * 31 + (UInt8)*p; h = h * 31 + 7; MemPtrFree(f); }
  if (h == airSum) return false;
  airSum = h;
  return true;
}
static void drawPlayOn(void) {
  static char who[AIRMAX][96], names[AIRMAX][48];
  char air[48];
  KButton *b;
  UInt16 i, n;
  airChanged();
  n = airList(who, names);
  airName(air);
  kTitle("System", "Play on");
  y = KTITLE + 8;
  for (i = 0; i <= n; i++) {
    b = kAdd(1230 + i, i ? names[i - 1] : "This Kindle", 12, y, W - 24, 40);
    b->inv = i ? !StrCompare(air, names[i - 1]) : !air[0];
    kDrawButton(b, boldFont);
    y += 46;
  }
  if (airSearching()) kText("Looking for speakers\x85", 14, y + 4, stdFont, false);
  else if (!n) kText("No speaker found.", 14, y + 4, stdFont, false);
  kText("AirPlay speakers without password.", 14, y + 26, stdFont, false);
  back();
  b = kAdd(1239, "Search again", W - 152, H - 42, 140, 34); kDrawButton(b, boldFont);
}
static void airTap(UInt16 id) {
  static char who[AIRMAX][96], names[AIRMAX][48];
  char line[120];
  UInt16 n = airList(who, names);
  if (id == 1239) audio("airplay scan");
  else if (id == 1230) { audio("airplay off"); VFSFileDelete(vol, "/PALM/Audio/airplay"); }
  else if (id - 1230 <= n) {
    char *p;
    audio((StrPrintF(line, "airplay use %s", who[id - 1231]), line));
    StrCopy(line, who[id - 1231]);   // shown as chosen at once; audio.sh writes the same
    if ((p = StrChr(line, ' ')) != NULL) { *p = '|'; if ((p = StrChr(p + 1, ' ')) != NULL) *p = '|'; }
    writeText("/PALM/Audio", "/PALM/Audio/airplay", line);
  }
}

static void airTile(Coord x) {   // the gear opens the speakers
  char air[48];
  airName(air);
  qTile(1221, 1222, x, "Play on", air[0] ? air : "This Kindle", air[0] != 0);
}
static void drawQuick(void) {
  static Boolean airTight;
  Coord w = (W - 36) / 2;
  UInt16 n;
  char v[28];
  KButton *b;
  if (qvol < 0) { char k[8]; firstLine("/PALM/Audio/volume", k, sizeof(k)); qvol = k[0] ? StrAToI(k) : 60; if (qvol > 100) qvol = 100; }
  kTitle("Quick settings", NULL);
  y = KTITLE + 6;
  // the radio off is the Kindle's flight mode: the Wi-Fi tile says so, chosen here or not (a tap leaves it)
  qTile(1200, 1207, 12, "Wi-Fi", !StrCompare(radio, "0") ? "Flight mode" : !StrCompare(wifi, "CONNECTED") ? "Connected" : "Offline", !StrCompare(wifi, "CONNECTED"));
  if (!noBT) qTile(1201, 1208, 12 + w + 12, "Bluetooth", btOn == 0 ? "Off" : btConn[0] ? btConn : "On", btOn != 0);
  y += QH + 6;
  // the radio row: Flight mode (power.sh: Wi-Fi and Bluetooth off until tapped again, also after a restart), Quiet hour
  n = fileThere("/PALM/flightmode");
  qTile(1209, 0, 12, "Flight mode", n ? "On" : "Off", n);
  { UInt32 end = quietEnd(), now = TimGetSeconds() - 2082844800UL; n = end > now;
    StrCopy(v, n ? "On" : "Off");
    qTile(1205, 0, 12 + w + 12, "Quiet hour", v, n); }
  y += QH + 6;
  qTile(1202, 0, 12, "Dark mode", fileThere("/PALM/dark") ? "On" : "Off", fileThere("/PALM/dark"));
  // AirPlay is installed: a tile for where the sound plays. It needs a row of its own only when the last row is full,
  // and where the screen has none left it takes the place of Bold text (which is in Settings too)
  { Boolean air = fileThere("/PALM/Audio/raop"), full = hasWarm || (!noBT && fileThere("/PALM/Audio/ownstack"));
    airTight = air && full && y + 3 * (QH + 6) + (hasWarm && !noBT && fileThere("/PALM/Audio/ownstack") ? QH + 6 : 0) > H - 180; }
  if (airTight) airTile(12 + w + 12);
  else qTile(1203, 0, 12 + w + 12, "Bold text", fileThere("/PALM/boldtext") ? "On" : "Off", fileThere("/PALM/boldtext"));
  y += QH + 6;
  qTile(1204, 0, 12, "Power saving", fileThere("/PALM/powersave") ? "On" : "Off", fileThere("/PALM/powersave"));
  n = !noBT && fileThere("/PALM/Audio/ownstack");
  if (n)   // only where our own Bluetooth stack is installed: which one plays, never filled
    qTile(1206, 0, 12 + w + 12, "Sound output", outputOwn() ? "Our own" : "Kindle", false);
  if (hasWarm) {   // only on a Kindle with a warm light; the second tile of this row, or a row of its own when Sound output is there
    Int16 wl = warmNow();
    if (n) y += QH + 6;
    qTile(1217, 0, n ? 12 : 12 + w + 12, "Warm light", wl ? "On" : "Off", wl > 0);   // on or off only: the level is the Warmth bar's, so moving it redraws the tile only when it crosses 0
  }
  if (!airTight && fileThere("/PALM/Audio/raop")) {
    if (n || hasWarm) { y += QH + 6; airTile(12); }
    else airTile(12 + w + 12);   // the free place next to Power saving
  }
  // the controls at the bottom, in reach of the thumb: Light (and Warmth next to it), Volume under it, then the buttons; the tiles above are tapped now and then
  y = H - 180;
  qLx0 = QBX; qLbw = W - 2 * QBX; qLsteps = 12; qWbw = 0;
  if (!noLight && hasWarm) {   // a warm light: Light and Warmth side by side with a line between, 6 steps each (4 levels a step)
    Coord hw = (W - 36) / 2, wx = 12 + hw + 12;
    qLx0 = 12 + 44 + 8; qLbw = hw - 2 * (44 + 8); qLsteps = 6; qWx0 = wx + 44 + 8; qWbw = qLbw;
    qStepAt("Light", lightNow(), 24, 6, 1210, 1214, 12, hw);
    qStepAt("Warmth", warmNow(), 24, 6, 1218, 1220, wx, hw);
    kFill(12 + hw + 5, y + 2, 2, 62, true);
    y += 66;
  } else if (!noLight) qStep("Light", lightNow(), 24, 12, 1210, 1214);
  qStep("Volume", qvol, 100, 10, 1212, 1215);
  // Done at the left, Settings at the right (where the thumb is, and where the full Settings are expected), Turn between them: it is used rarely
  b = kAdd(B_BACK, "Done", 6, H - 42, 80, 34); kDrawButton(b, boldFont);
  { static char label[12]; StrPrintF(label, "Turn %d\260", screenTurn()); b = kAdd(1216, label, (W - 120) / 2, H - 42, 120, 34); kDrawButton(b, boldFont); }
  b = kAdd(B_BACK + 2000, "Settings", W - 126, H - 42, 120, 34); b->inv = true; kDrawButton(b, boldFont);   // the way on from here: the one filled button
}
static void toggle(const char *path, const char *not) {   // a flag file; "not": the one it can't go with
  if (fileThere(path)) VFSFileDelete(vol, path);
  else { writeText("/PALM", path, ""); if (not) VFSFileDelete(vol, not); }
}
static void inHome(const char *what) {   // these dialogs belong to Home: go there and open the one wanted
  EventType stop;
  writeText("/PALM", "/PALM/open", what);
  MemSet(&stop, sizeof(stop), 0);
  stop.eType = appStopEvent;
  EvtAddEventToQueue(&stop);
}
// ------------------------------------------------------------------ dock buttons (pages 5 and 6)
#define MAXA 64
#define AROWS 11
static struct { UInt32 creator; char name[32]; } apps[MAXA];
static UInt16 napps, atop, slot;
static void scanApps(void) {   // the apps Home shows, by name
  DmSearchStateType st;
  UInt16 card, attr, i;
  LocalID id;
  UInt32 creator;
  Boolean first = true;
  char name[dmDBNameLength];
  DmOpenRef ref;
  MemHandle h;
  char *p;
  napps = 0;
  while (napps < MAXA && DmGetNextDatabaseByTypeCreator(first, &st, sysFileTApplication, 0, false, &card, &id) == errNone) {
    first = false;
    if (DmDatabaseInfo(card, id, name, &attr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &creator) != errNone) continue;
    if ((attr & dmHdrAttrHidden) || creator == sysFileCLauncher || creator == 'Klck' || creator == 'Khom') continue;
    if ((ref = DmOpenDatabase(card, id, dmModeReadOnly)) != NULL) {
      if ((h = DmGet1Resource(ainRsc, 1000)) != NULL) {
        if ((p = MemHandleLock(h)) != NULL) { StrNCopy(name, p, 31); name[31] = 0; MemHandleUnlock(h); }
        DmReleaseResource(h);
      }
      DmCloseDatabase(ref);
    }
    for (i = napps; i && StrCaselessCompare(apps[i - 1].name, name) > 0; i--) apps[i] = apps[i - 1];
    apps[i].creator = creator; StrNCopy(apps[i].name, name, 31); apps[i].name[31] = 0;
    napps++;
  }
}
static UInt32 dockNow(UInt16 i) {
  UInt32 c = PrefGetPreference(prefHard1CharAppCreator + i);
  return c ? c : kDockDefault[i];
}
static const char *appName(UInt32 creator) {
  UInt16 i;
  for (i = 0; i < napps; i++) if (apps[i].creator == creator) return apps[i].name;
  for (i = 0; i < 4; i++) if (kDockDefault[i] == creator) return i == 0 ? "Date Book" : i == 1 ? "Contacts" : i == 2 ? "To Do List" : "Memo Pad";
  return "-";
}
static void drawDock(void) {
  UInt16 i;
  char label[12];
  kTitle("System", "Dock");
  y = KTITLE + 4;
  for (i = 0; i < 4; i++) { StrPrintF(label, "Button %d", i + 1); item(800 + i, label, appName(dockNow(i))); }
  item(B_WIDTH, "Width", fileThere("/PALM/dockrow") ? "One row" : fileThere("/PALM/dockfull") ? "Full screen" : "Compact");
  item(B_HAND, "Hand", fileThere("/PALM/lefthand") ? "Left" : "Right");
  kText("Left to right; the page keys sit between.", 14, y + 8, stdFont, false);
  kText("Left hand: Home, Menu and Find move to the", 14, y + 28, stdFont, false);
  kText("right, Settings and the keyboard to the left.", 14, y + 48, stdFont, false);
  { KButton *b = kAdd(B_STANDARD, "Standard", W - 116, H - 42, 110, 34); kDrawButton(b, boldFont); }
  back();
}
static void drawPick(void) {
  UInt16 i;
  char head[24];
  Coord x;
  StrPrintF(head, "Button %d opens", slot + 1);
  kTitle("System", head);
  y = KTITLE + 4;
  for (i = atop; i < napps && i < atop + AROWS; i++) {
    Boolean on = apps[i].creator == dockNow(slot);
    kAdd(900 + i - atop, "", 0, y, W, 32);
    if (on) kFill(6, y, W - 12, 30, true);
    kText(apps[i].name, 14, y + 6, on ? boldFont : stdFont, on);
    for (x = 10; x < W - 10; x += 4) WinDrawPixel(x, y + 30);
    y += 32;
  }
  if (atop) { KButton *b = kAdd(B_PREV, "<", W - 110, H - 42, 48, 34); kDrawButton(b, boldFont); }
  if (atop + AROWS < napps) { KButton *b = kAdd(B_NEXT, ">", W - 56, H - 42, 48, 34); kDrawButton(b, boldFont); }
  back();
}
static void dockChoose(UInt32 creator) {
  UInt32 c[4];
  UInt16 i;
  for (i = 0; i < 4; i++) c[i] = dockNow(i);
  c[slot] = creator;
  kDockSet(c);
  kDockWrite(vol, c);
}

// after a tap: only the checkboxes that changed are drawn again (Power saving and Wake by swipe turn each other off)
static void flag(UInt16 id, Boolean on) {
  KButton *b = kFind(id);
  if (b && b->on != on) kToggleSet(b, on);
}
static void flags(void) {
  flag(B_DARK, fileThere("/PALM/dark"));
  flag(B_BOLD, fileThere("/PALM/boldtext"));
  flag(B_KBCLOSED, !fileThere("/PALM/kbopen"));
  flag(B_SHARPKBD, fileThere("/PALM/sharpkbd"));
  flag(B_SAVE, fileThere("/PALM/powersave"));
  flag(B_SWIPE, fileThere("/PALM/touchwake"));
  flag(B_DEP, !fileThere("/PALM/Departures/quiet"));
  flag(B_BEDQ, !fileThere("/PALM/bedtime_off"));
}
static void setting(UInt16 id) {
  char k[8], n[2];
  switch (id) {
    case B_DARK: toggle("/PALM/dark", NULL); flags(); return;
    case B_BOLD: toggle("/PALM/boldtext", NULL); flags(); return;
    case B_KBCLOSED: toggle("/PALM/kbopen", NULL); flags(); return;
    case B_SHARPKBD: toggle("/PALM/sharpkbd", NULL); flags(); return;
    case B_WIDTH:   // Compact, Full screen, One row (dia.c: the dock in one row)
      if (fileThere("/PALM/dockrow")) { VFSFileDelete(vol, "/PALM/dockrow"); VFSFileDelete(vol, "/PALM/dockfull"); }
      else if (fileThere("/PALM/dockfull")) { VFSFileDelete(vol, "/PALM/dockfull"); writeText("/PALM", "/PALM/dockrow", ""); }
      else writeText("/PALM", "/PALM/dockfull", "");
      break;
    case B_HAND: toggle("/PALM/lefthand", NULL); break;
    case B_START: writeText("/PALM", "/PALM/launcher", startWord[(startScreen() + 1) % 4]); break;
    case B_ICONS: writeText("/PALM", "/PALM/iconset", iconWord[(iconStyle() + 1) % 4]); break;
    case B_STAND:
      firstLine("/PALM/nightstand", k, sizeof(k));
      if (k[0] == '2') VFSFileDelete(vol, "/PALM/nightstand"); else writeText("/PALM", "/PALM/nightstand", k[0] == '1' ? "2" : "1");
      break;
    case B_SWIPE: toggle("/PALM/touchwake", "/PALM/powersave"); flags(); return;   // a sleeping Kindle feels no touch
    case B_SAVE: toggle("/PALM/powersave", "/PALM/touchwake"); flags(); return;
    case B_IDLE:   // minutes without a touch until the Kindle locks (libkindle); no file: never
      firstLine("/PALM/autolock", k, sizeof(k));
      if (!StrCompare(k, "30")) VFSFileDelete(vol, "/PALM/autolock");
      else writeText("/PALM", "/PALM/autolock", !k[0] ? "1" : !StrCompare(k, "1") ? "5" : !StrCompare(k, "5") ? "10" : "30");
      break;
    case B_QHOUR: {   // Off, 30, 60, 120 minutes, Off: quiet.sh switches Wi-Fi off until the time in PALM/quiet
      UInt32 end = quietEnd(), now = TimGetSeconds() - 2082844800UL, left = end > now ? end - now : 0;
      UInt32 mins = !left ? 30 : left <= 31 * 60 ? 60 : left <= 61 * 60 ? 120 : 0;
      if (!mins) VFSFileDelete(vol, "/PALM/quiet");
      else { char q[16]; StrPrintF(q, "%lu", now + mins * 60); writeText("/PALM", "/PALM/quiet", q); }
      break; }
    case B_ART:   // none, the eight patterns of lockart.h, then a different one each day
      firstLine("/PALM/lockart", k, sizeof(k));
      if (k[0] == 'd') VFSFileDelete(vol, "/PALM/lockart");
      else { n[0] = !k[0] ? '1' : artNo(k[0]) && artNo(k[0]) < 16 ? "123456789abcefgh"[artNo(k[0])] : 'd'; n[1] = 0; writeText("/PALM", "/PALM/lockart", n); }
      break;
    case B_BEDQ: VFSDirCreate(vol, "/PALM"); toggle("/PALM/bedtime_off", NULL); flags(); return;   // a charger at night: usb.sh asks for Bedtime mode (bedtime.sh)
    case B_DEP: VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, "/PALM/Departures"); toggle("/PALM/Departures/quiet", NULL); flags(); return;
    case B_KBD:
      firstLine("/PALM/keyboard", k, sizeof(k));
      if (k[0] < '0' || k[0] > '4') k[0] = '0';   // no file yet: the first layout
      n[0] = k[0] < '4' ? k[0] + 1 : '0'; n[1] = 0;
      writeText("/PALM", "/PALM/keyboard", n);
      break;
    case B_PIN: inHome("pin"); return;
    case B_ENC: inHome("enc"); return;
    case B_WEATHER: inHome("weather"); return;
    case B_DOCK: scanApps(); openPage(5); break;
    case B_SETUP: inHome("setup"); return;
  }
  draw();
}
// the entries of the list for this setting and the one now chosen
static void openMenu(UInt16 id, Coord rowY) {
  char k[8];
  UInt16 i;
  ddFor = id; ddY = rowY; ddCur = 0;
  switch (id) {
    case B_VIEW: ddN = 2; for (i = 0; i < 2; i++) ddOpt[i] = viewOpt[i]; ddCur = page == 4 || page >= 10 ? 1 : 0; break;
    case B_START: ddN = 4; for (i = 0; i < 4; i++) ddOpt[i] = startName[i]; ddCur = startScreen(); break;
    case B_ICONS: ddN = 4; for (i = 0; i < 4; i++) ddOpt[i] = iconName[i]; ddCur = iconStyle(); break;
    case B_PIXEL: ddN = 2; for (i = 0; i < 2; i++) ddOpt[i] = pxName[i]; ddCur = pxStyle(); break;
    case B_TOUCH: ddN = 2; for (i = 0; i < 2; i++) ddOpt[i] = touchName[i]; ddCur = fileThere("/PALM/touchsize") ? 1 : 0; break;
    case B_KEYFX: ddN = 3; for (i = 0; i < 3; i++) ddOpt[i] = keyName[i]; ddCur = keyNow(); break;
    case B_HOLD: ddN = 4; for (i = 0; i < 4; i++) ddOpt[i] = holdName[i]; ddCur = holdNow(); break;
    case B_STAND:
      ddN = 3; for (i = 0; i < 3; i++) ddOpt[i] = standOpt[i];
      firstLine("/PALM/nightstand", k, sizeof(k)); ddCur = k[0] == '1' ? 1 : k[0] == '2' ? 2 : 0; break;
    case B_PMODE:
      ddN = 4; for (i = 0; i < 4; i++) ddOpt[i] = pmOpt[i];
      ddCur = pmNow(); break;
    case B_IDLE:
      ddN = 5; for (i = 0; i < 5; i++) ddOpt[i] = idleOpt[i];
      firstLine("/PALM/autolock", k, sizeof(k));
      for (i = 1; i < 5; i++) if (!StrCompare(k, idleVal[i])) ddCur = i;
      break;
    case B_QHOUR: {
      UInt32 end = quietEnd(), now = TimGetSeconds() - 2082844800UL, left = end > now ? end - now : 0;
      ddN = 4; for (i = 0; i < 4; i++) ddOpt[i] = qhOpt[i];
      ddCur = !left ? 0 : left <= 31 * 60 ? 1 : left <= 61 * 60 ? 2 : 3;
      break; }
    case B_SSHAUTH: ddN = 3; for (i = 0; i < 3; i++) ddOpt[i] = authName[i]; ddCur = authNow(); break;
    case B_SSHPORT: ddN = 2; ddOpt[0] = "2222"; ddOpt[1] = "22"; ddCur = !StrCompare(sshPort(), "22"); break;
    case B_ART:
      ddN = 18; ddOpt[0] = "Off"; for (i = 0; i < 16; i++) ddOpt[1 + i] = artNames[i]; ddOpt[17] = "Daily";
      firstLine("/PALM/lockart", k, sizeof(k)); ddCur = artNo(k[0]) ? artNo(k[0]) : k[0] == 'd' ? 17 : 0; break;
    case B_KBD:
      ddN = 5; for (i = 0; i < 5; i++) ddOpt[i] = kbdName[i];
      firstLine("/PALM/keyboard", k, sizeof(k)); ddCur = k[0] >= '0' && k[0] <= '4' ? k[0] - '0' : 0; break;
  }
  ddPage = ddN > 7 ? ddCur / 6 : 0;
}
static void takeMenu(UInt16 n) {   // entry n of the open list
  UInt16 id = ddFor;
  char v[12];
  ddFor = 0;
  switch (id) {
    case B_VIEW: if ((n == 1) != (page == 4 || page >= 10)) openPage(n == 1 ? 4 : 0); return;
    case B_START: writeText("/PALM", "/PALM/launcher", startWord[n]); break;
    case B_ICONS: writeText("/PALM", "/PALM/iconset", iconWord[n]); break;
    case B_PIXEL: writeText("/PALM", "/PALM/pixelstyle", n ? "sharp" : "retro");   // the row then says "next start"
      if ((n == 1) != (H > 480) && kAlert(PixelAlert) == 0) { closePalm(true); return; }   // the change needs a restart: ask now (closePalm(true) comes back to Palm OS when there is no update)
      break;
    case B_TOUCH: if (n) writeText("/PALM", "/PALM/touchsize", "large"); else VFSFileDelete(vol, "/PALM/touchsize"); kRowH = n ? 56 : KT_ROW; break;
    case B_KEYFX: writeText("/PALM", "/PALM/keyfx", n == 0 ? "none" : n == 1 ? "outline" : "fill"); break;
    case B_HOLD: writeText("/PALM", "/PALM/holdms", holdVal[n]); break;
    case B_STAND: if (!n) VFSFileDelete(vol, "/PALM/nightstand"); else writeText("/PALM", "/PALM/nightstand", n == 1 ? "1" : "2"); break;
    case B_PMODE:   // the mode sets "Lock after" and Power saving too; they can be changed on their own afterwards
      writeText("/PALM", "/PALM/powermode", pmVal[n]);
      if (pmLock[n][0]) writeText("/PALM", "/PALM/autolock", pmLock[n]); else VFSFileDelete(vol, "/PALM/autolock");
      if (n == 3) { writeText("/PALM", "/PALM/powersave", ""); VFSFileDelete(vol, "/PALM/touchwake"); }
      else VFSFileDelete(vol, "/PALM/powersave");
      break;
    case B_IDLE: if (!n) VFSFileDelete(vol, "/PALM/autolock"); else writeText("/PALM", "/PALM/autolock", idleVal[n]); break;
    case B_QHOUR:
      if (!n) VFSFileDelete(vol, "/PALM/quiet");
      else { UInt32 now = TimGetSeconds() - 2082844800UL; StrPrintF(v, "%lu", now + (n == 1 ? 30UL : n == 2 ? 60UL : 120UL) * 60); writeText("/PALM", "/PALM/quiet", v); }
      break;
    case B_SSHAUTH:
      if (n == authNow()) break;
      if (n == 2 && kAlert(SshOpenAlert) != 1) break;
      request(n == 2 ? "sshopen" : n == 1 ? "sshpass" : "sshkey"); StrCopy(sshauth, authWord[n]);
      break;
    case B_SSHPORT: if (n != !StrCompare(sshPort(), "22")) request(n ? "sshport22" : "sshport2222"); break;
    case B_ART:
      if (!n) VFSFileDelete(vol, "/PALM/lockart");
      else { v[0] = n == 17 ? 'd' : "123456789abcefgh"[n - 1]; v[1] = 0; writeText("/PALM", "/PALM/lockart", v); }
      break;
    case B_KBD: v[0] = '0' + n; v[1] = 0; writeText("/PALM", "/PALM/keyboard", v); break;
  }
}
// drawn over the page; from here on only its entries are buttons
// the open list: full width inside the margins, rows 48 units high with the text at the left, the chosen one filled; more than 7
// entries are shown 6 at a time with a row of arrows under them
static void ddDraw(void) {
  Coord rh = 48, w = W - 24, x = 12, top, h;
  UInt16 i, per = ddN > 7 ? 6 : ddN, from, to, pages = ddN > 7 ? (ddN + 5) / 6 : 1;
  char pg[12];
  KButton *b;
  if (!ddFor) return;
  if (ddPage >= pages) ddPage = pages - 1;
  from = ddPage * per; to = from + per; if (to > ddN) to = ddN;
  h = (per + (ddN > 7 ? 1 : 0)) * rh + 8;
  if (ddFor == B_PIXEL) {   // what the choice does, under the entries
    const char *t = pxHelp;
    UInt16 len = StrLen(t), k;
    FntSetFont(stdFont);
    while (len) { k = FntWordWrap(t, w - 28); t += k; len -= k; h += 20; while (len && *t == ' ') { t++; len--; } }
    h += 8;
  }
  top = ddFor == B_VIEW ? KTITLE : ddY + 28;
  if (ddFor == B_VIEW) { w = 200; x = W - w - 6; }   // the view switch drops from its button, as everywhere
  if (top + h > H - 4) top = H - 4 - h;
  if (top < 4) top = 4;
  kClear();
  kListFrame(x, top, w, h);
  for (i = from; i < to; i++) {
    Coord ry = top + 4 + (i - from) * rh;
    kListRow((UInt16)(B_DD + i), ddOpt[i], x, ry, w, rh, i == ddCur)->label = "";
  }
  if (ddFor == B_PIXEL) {
    const char *t = pxHelp;
    UInt16 len = StrLen(t), k;
    Coord ty = top + 4 + ddN * rh + 6;
    FntSetFont(stdFont);
    while (len) { k = FntWordWrap(t, w - 28); WinDrawChars(t, k, x + 14, ty); t += k; len -= k; ty += 20; while (len && *t == ' ') { t++; len--; } }
  }
  if (ddN > 7) {
    Coord ry = top + 4 + per * rh;
    b = kAdd(B_DD + 30, "<", x + 8, ry + 4, 72, rh - 8); kDrawButton(b, boldFont);
    b = kAdd(B_DD + 31, ">", x + w - 80, ry + 4, 72, rh - 8); kDrawButton(b, boldFont);
    StrPrintF(pg, "%u / %u", ddPage + 1, pages);
    kText(pg, x + (w - kTextW(pg, boldFont)) / 2, ry + 16, boldFont, false);
  }
}

static void drawBT(void);   // one list of sound and input devices; below the keyboard code
static void drawAdd(void) {
  KButton *b;
  UInt16 i;
  kTitle("System", "Add device");
  y = KTITLE + 8;
  { const char *t = "Put the headphones or speaker into pairing mode: usually hold the power button until a light flashes.";
    UInt16 len = StrLen(t); FntSetFont(stdFont);
    while (len) { UInt16 k = FntWordWrap(t, W - 28); WinDrawChars(t, k, 14, y); t += k; len -= k; y += 20; while (len && *t == ' ') { t++; len--; } } }
  y += 6;
  head(nfound ? "FOUND" : "LOOKING\x85");
  for (i = 0; i < nfound && y + 40 < H - 60; i++) {
    kText(found[i].name, 14, y + 8, stdFont, false);
    b = kAdd((UInt16)(600 + i), "Pair", W - 86, y + 2, 74, 32); b->inv = i == 0; kDrawButton(b, boldFont);
    y += 40;
  }
  if (btPin[0]) {   // the number to compare, over the list
    Coord bx = 14, by = 120, bw = W - 28, bh = 170;
    kFill(bx - 3, by - 3, bw + 6, bh + 6, true); kFill(bx, by, bw, bh, false); kFrame(bx, by, bw, bh, 2);
    kText("Pair?", bx + 14, by + 12, largeBoldFont, false);
    kText("If the device shows or says a number,", bx + 14, by + 44, stdFont, false);
    kText("it should be:", bx + 14, by + 64, stdFont, false);
    kText(btPin, bx + (bw - kTextW(btPin, largeBoldFont)) / 2, by + 92, largeBoldFont, false);
    b = kAdd(B_PAIROK, "Pair", bx + 14, by + bh - 44, 80, 34); b->inv = true; kDrawButton(b, boldFont);
    b = kAdd(B_PAIRNO, "Cancel", bx + 104, by + bh - 44, 90, 34); kDrawButton(b, boldFont);
  }
  b = kAdd(B_BACK, "Cancel", 6, H - 42, 90, 34); kDrawButton(b, boldFont);
  b = kAdd(B_SCANAGAIN, "Look again", W - 130, H - 42, 124, 34); kDrawButton(b, boldFont);
}
// ------------------------------------------------------------------ Bluetooth keyboard (keyboard.sh does the work)
#define MAXK 12
typedef struct { char mac[18], proto[8], name[32]; Boolean on, audio; UInt8 st; } Kbd;
static Kbd kbPaired[MAXK], kbFound[MAXK];
static UInt16 nkbPaired, nkbFound;
static UInt16 kbOther;            // devices heard that are neither headphones nor a keyboard
static Boolean kbTool, kbOn, kbScan, kbPairing, kbOne;   // kbOne: our own Bluetooth program lists sound and keyboards together
static char kbPin[12], kbMsg[48];
static UInt32 kbSum;

static char xbMac[18];                // the earbuds that told their battery, and left, right and case (-1: not told)
static Int16 xbLevel[3], xbCharge[3];
static char batMac[2][18];             // devices with one battery value (speakers, headphones): "bat|address|percent"
static Int16 batLevel[2];
static Boolean kbLoad(void) {   // PALM/BtState/state; true when it changed
  char *p = readAll("/PALM/BtState/state"), *q, *f[8];
  UInt32 sum = 0;
  UInt16 i, k;
  for (q = p; q && *q; q++) sum = sum * 31 + (UInt8)*q;
  if (sum == kbSum) { if (p) MemPtrFree(p); return false; }
  kbSum = sum;
  nkbPaired = nkbFound = 0; kbOther = 0; kbPin[0] = kbMsg[0] = xbMac[0] = batMac[0][0] = batMac[1][0] = 0; kbOn = kbScan = kbPairing = kbOne = false; kbTool = true;
  for (q = p; q && *q; ) {
    char line[96];
    for (i = 0; *q && *q != '\n'; q++) if (i < sizeof(line) - 1) line[i++] = *q;
    line[i] = 0;
    if (*q) q++;
    for (k = 0, i = 0; k < 8; k++) { f[k] = line + i; while (line[i] && line[i] != '|') i++; if (line[i]) line[i++] = 0; }
    if (!StrCompare(f[0], "tool")) kbTool = f[1][0] == '1';
    else if (!StrCompare(f[0], "on")) kbOn = f[1][0] == '1';
    else if (!StrCompare(f[0], "stack")) kbOne = !StrCompare(f[1], "kbt");
    else if (!StrCompare(f[0], "scan")) kbScan = f[1][0] == '1';
    else if (!StrCompare(f[0], "pair")) kbPairing = f[1][0] == '1';
    else if (!StrCompare(f[0], "bat")) {
      k = batMac[0][0] ? 1 : 0;
      StrNCopy(batMac[k], f[1], sizeof(batMac[k]) - 1); batLevel[k] = (Int16)StrAToI(f[2]);
    }
    else if (!StrCompare(f[0], "xb") || (!StrCompare(f[0], "ap") && (f[2][0] != '-' || f[4][0] != '-'))) {   // xb (and ap)|address|left|charging|right|charging|case|charging
      StrNCopy(xbMac, f[1], sizeof(xbMac) - 1);
      for (k = 0; k < 3; k++) { xbLevel[k] = (Int16)StrAToI(f[2 + 2 * k]); xbCharge[k] = (Int16)StrAToI(f[3 + 2 * k]); }
    }
    else if (!StrCompare(f[0], "other")) kbOther = (UInt16)StrAToI(f[1]);
    else if (!StrCompare(f[0], "pin")) StrNCopy(kbPin, f[1], sizeof(kbPin) - 1);
    else if (!StrCompare(f[0], "msg")) StrNCopy(kbMsg, f[1], sizeof(kbMsg) - 1);
    else if (((!StrCompare(f[0], "p") || !StrCompare(f[0], "a")) && nkbPaired < MAXK) || (!StrCompare(f[0], "f") && nkbFound < MAXK)) {
      Kbd *d = f[0][0] == 'f' ? &kbFound[nkbFound++] : &kbPaired[nkbPaired++];
      MemSet(d, sizeof(Kbd), 0);
      d->audio = f[0][0] == 'a' || (f[0][0] == 'f' && f[4][0] == 'a');
      StrNCopy(d->mac, f[1], sizeof(d->mac) - 1); StrNCopy(d->proto, f[2], sizeof(d->proto) - 1);
      StrNCopy(d->name, f[3], sizeof(d->name) - 1); d->st = f[0][0] != 'f' && f[4][0] >= '0' && f[4][0] <= '9' ? f[4][0] - '0' : 0; d->on = d->st == 1;
    }
  }
  if (p) MemPtrFree(p);
  return true;
}

static void kbSend(const char *line) { writeText("/PALM/BtState", "/PALM/BtState/request", line); }
static UInt32 kbAsked, kbDrawn;   // when the search was asked for, and when its progress was last drawn
static void kbSearch(void) { kbAsked = TimGetSeconds(); kbSend("scan"); }
static Boolean kbSearching(void) { return kbScan || (kbAsked && TimGetSeconds() - kbAsked < 4); }   // the answer takes a moment

static void kbText(const char *t) {   // a paragraph at y
  UInt16 len = StrLen(t);
  FntSetFont(stdFont);
  while (len && y < H - 60) { UInt16 k = FntWordWrap(t, W - 28); WinDrawChars(t, k, 14, y); t += k; len -= k; y += 20; while (len && *t == ' ') { t++; len--; } }
}

static void kbPairBox(void) {   // the number to type on the keyboard itself; nothing else to tap meanwhile
  Coord bx = 14, by = 130, bw = W - 28, bh = 150;
  kFill(bx - 3, by - 3, bw + 6, bh + 6, true); kFill(bx, by, bw, bh, false); kFrame(bx, by, bw, bh, 2);
  kText("Pairing\x85", bx + 14, by + 12, largeBoldFont, false);
  if (kbPin[0]) {
    kText("Type this on the keyboard,", bx + 14, by + 46, stdFont, false);
    kText("then press Return:", bx + 14, by + 66, stdFont, false);
    kText(kbPin, bx + (bw - kTextW(kbPin, largeBoldFont)) / 2, by + 100, largeBoldFont, false);
  } else kText("This takes a few seconds.", bx + 14, by + 50, stdFont, false);
}

static void drawKbd(void) {
  KButton *b;
  UInt16 i;
  kTitle("System", "Keyboard");
  y = KTITLE + 8;
  if (!kbSum) { kText("Looking\x85", 14, y + 8, stdFont, false); back(); return; }
  if (!kbTool) {
    kbText("A real keyboard needs the program kindle-hid-passthrough on the Kindle. It is made by others and is not part of Palm OS: install it from its page on GitHub, then come back here.");
    back();
    return;
  }
  if (kbPairing) { kbPairBox(); back(); return; }
  kText(kbOn ? "Keyboard Bluetooth: on" : "Keyboard Bluetooth: off", 14, y + 8, boldFont, false);
  b = kAdd(B_KBPOWER, kbOn ? "Turn off" : "Turn on", W - 120, y + 1, 108, 32); b->inv = !kbOn; kDrawButton(b, boldFont);
  y += 40;
  kbText("It stays on until you turn it off. No Bluetooth sound meanwhile: for sound, turn it off and restart the Kindle.");
  y += 6;
  if (kbMsg[0]) { kbText(kbMsg); y += 4; }
  if (nkbPaired) {
    head("PAIRED");
    for (i = 0; i < nkbPaired && y + 58 < H - 60; i++) {   // the state under the name: names are long
      kText(kbPaired[i].name, 14, y + 2, kbPaired[i].on ? boldFont : stdFont, false);
      kText(kbPaired[i].on ? "connected" : "not connected", 14, y + 24, stdFont, false);
      b = kAdd((UInt16)(1320 + i), "Forget", W - 92, y + 22, 82, 30); kDrawButton(b, boldFont);
      if (!kbPaired[i].on) { b = kAdd((UInt16)(1340 + i), "Connect", W - 194, y + 22, 94, 30); kDrawButton(b, boldFont); }
      y += 58;
    }
  }
  if (kbScan || nkbFound) {
    head(kbScan ? "LOOKING\x85" : "FOUND");
    if (kbScan && !nkbFound) { kbText("Put the keyboard into pairing mode now."); }
    for (i = 0; i < nkbFound && y + 40 < H - 60; i++) {
      kText(kbFound[i].name, 14, y + 8, stdFont, false);
      b = kAdd((UInt16)(1300 + i), "Pair", W - 86, y + 2, 74, 32); kDrawButton(b, boldFont);
      y += 40;
    }
  } else if (!nkbPaired) kbText("Put the keyboard into pairing mode, then tap Search.");
  back();
  b = kAdd(B_KBSCAN, "Search", W - 130, H - 42, 124, 34); b->inv = !nkbPaired; kDrawButton(b, boldFont);
}
// what kind of device a row is: a speaker for sound, a keyboard for input
static void soundIcon(Coord x, Coord ty) {
  Coord k;
  kFill(x + 2, ty + 9, 6, 10, true);
  for (k = 0; k < 9; k++) kFill(x + 8 + k, ty + 9 - k, 1, 10 + 2 * k, true);
  kFill(x + 20, ty + 10, 2, 8, true); kFill(x + 24, ty + 6, 2, 16, true);
}
static void keysIcon(Coord x, Coord ty) {
  Coord i, k;
  kFrame(x, ty + 5, 28, 19, 2);
  for (k = 0; k < 2; k++) for (i = 0; i < 5; i++) kFill(x + 4 + i * 4 + k, ty + 9 + k * 4, 2, 2, true);
  kFill(x + 7, ty + 18, 14, 2, true);
}
#define ROW 56
static Boolean btRow(const char *name, const char *state, Boolean input, Boolean on) {   // icon, name, state; false: no room
  if (y + ROW > H - 46) return false;
  if (input) keysIcon(12, y); else soundIcon(12, y);
  { char t[64]; fitInto(name, on ? boldFont : stdFont, W - 62, t);   // cut with "..." at the right edge (WinDrawTruncChars did not stop it)
    kText(t, 50, y + 2, on ? boldFont : stdFont, false); }
  kText(state, 50, y + 26, stdFont, false);
  return true;
}
static Boolean podsApp(void) {   // the Earbuds app, when it is installed
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  return DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kpod', true, &card, &id) == errNone && id;
}
static void openPods(void) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kpod', true, &card, &id) == errNone && id) SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static const char *btState(const Kbd *d) {   // the line under a device's name
  switch (d->st) {
    case 1: return d->audio ? "Sound, connected" : "Input, connected";
    case 2: return d->audio ? "Connecting\x85" : "Connecting: press a key";
    case 3: return "Not reachable";
    case 4: return "Refused: pair again";
    case 5: return "Could not connect";
    case 6: return "Disconnecting\x85";
  }
  return d->audio ? "Sound" : "Input";
}
// left, right and case as small batteries with their percentage, in a line of their own under a connected device
static void battLine(Coord x, Coord ty) {
  static const char *const who[3] = { "L", "R", "Case" };
  UInt16 k;
  for (k = 0; k < 3; k++) {
    char t[20];
    Int16 v = xbLevel[k];
    if (v < 0 || v > 100) continue;
    kText(who[k], x, ty, stdFont, false); x += kTextW(who[k], stdFont) + 5;
    kFrame(x, ty + 4, 22, 12, 1); kFill(x + 22, ty + 7, 2, 6, true);
    if (v) kFill(x + 2, ty + 6, (Coord)((18 * v + 99) / 100), 8, true);
    x += 28;
    StrPrintF(t, "%d%%%s", v, xbCharge[k] > 0 ? "+" : "");   // +: charging
    kText(t, x, ty, stdFont, false); x += kTextW(t, stdFont) + 14;
  }
}
static Int16 batOf(const char *mac) {   // the one value of this device, or -1
  UInt16 i;
  for (i = 0; i < 2; i++) if (batMac[i][0] && !StrCompare(mac, batMac[i])) return batLevel[i];
  return -1;
}
static void oneBattLine(Coord x, Coord ty, Int16 v) {
  char t[12];
  kText("Battery", x, ty, stdFont, false); x += kTextW("Battery", stdFont) + 5;
  kFrame(x, ty + 4, 22, 12, 1); kFill(x + 22, ty + 7, 2, 6, true);
  if (v) kFill(x + 2, ty + 6, (Coord)((18 * v + 99) / 100), 8, true);
  StrPrintF(t, "%d%%", v); kText(t, x + 28, ty, stdFont, false);
}
// with our own Bluetooth program: sound and keyboards in one list, one search, one way to pair
static void drawBTone(void) {
  KButton *b;
  UInt16 i, pass, rows = 0;
  kTitle("System", "Bluetooth");
  if (kbPairing) { kbPairBox(); back(); return; }
  y = KTITLE + 4;
  if (kbMsg[0]) { kText(kbMsg, 14, y + 8, boldFont, false); y += 34; }
  head("MY DEVICES");
  for (pass = 0; pass < 2; pass++) {   // the connected ones first
    Boolean want = pass == 0;
    for (i = 0; i < nkbPaired; i++) {
      Kbd *d = &kbPaired[i];
      if (d->on != want) continue;
      if (!btRow(d->name, btState(d), !d->audio, want)) break;
      if (want) {
        b = kAdd((UInt16)(1360 + i), "Disconnect", W - 132, y + 22, 122, 30); kDrawButton(b, boldFont);   // a keyboard too, to free the one keyboard slot
        if (d->audio && podsApp()) { b = kAdd(B_PODS, "Settings", W - 236, y + 22, 96, 30); kDrawButton(b, boldFont); }
      } else if (d->st == 2) {
        b = kAdd((UInt16)(1360 + i), "Cancel", W - 100, y + 22, 90, 30); kDrawButton(b, boldFont);
      } else {
        if (!want && d->st != 6) { b = kAdd((UInt16)(1340 + i), "Connect", W - 184, y + 22, 92, 30); kDrawButton(b, boldFont); }
        b = kAdd((UInt16)(1320 + i), "Forget", W - 86, y + 22, 76, 30); kDrawButton(b, boldFont);
      }
      y += ROW; rows++;
      if (want && xbMac[0] && !StrCompare(d->mac, xbMac) && y + 26 <= H - 46) { battLine(50, y - 2); y += 24; }
      else if (want && batOf(d->mac) >= 0 && y + 26 <= H - 46) { oneBattLine(50, y - 2, batOf(d->mac)); y += 24; }
    }
  }
  if (!rows) { kText("None yet.", 14, y + 8, stdFont, false); y += 36; }
  back();
  b = kAdd(B_KBSCAN, "Add device\x85", W - 160, H - 42, 154, 34); b->inv = !rows; kDrawButton(b, boldFont);
}
// Add a device, a screen of its own (our own Bluetooth program): only what is new, found while the device is in pairing mode
static void drawAddOne(void) {
  KButton *b;
  UInt16 i;
  kTitle("System", "Add a device");
  if (kbPairing) { kbPairBox(); back(); return; }
  y = KTITLE + 6;
  if (kbMsg[0]) { kText(kbMsg, 14, y + 8, boldFont, false); y += 34; }
  head(kbSearching() ? "SEARCHING\x85" : "NEW DEVICES");
  if (kbSearching()) {
    char t[64];
    UInt32 sec = kbAsked ? TimGetSeconds() - kbAsked : 0;
    RectangleType r;
    RctSetRectangle(&r, 14, y + 8, W - 28, 10);
    WinDrawRectangleFrame(simpleFrame, &r);
    kFill(14, y + 8, (Coord)((W - 28) * (sec < 12 ? sec + 1 : 12) / 12), 10, true);   // about twelve seconds, names included
    StrPrintF(t, "%lu s", sec); kText(t, 14, y + 28, boldFont, false);
    if (kbOther) { StrPrintF(t, "%u other %s nearby", kbOther, kbOther == 1 ? "device" : "devices"); kText(t, 80, y + 28, stdFont, false); }
    y += 56;
    if (!nkbFound) kbText("Put the headphones, speaker, keyboard, mouse or Switch controller into pairing mode now.");
  } else if (!nkbFound) {
    char t[64];
    kText("Nothing new found.", 14, y + 8, boldFont, false); y += 34;
    if (kbOther) { StrPrintF(t, "Heard %u other %s.", kbOther, kbOther == 1 ? "device" : "devices"); kText(t, 14, y + 4, stdFont, false); y += 28; }
    kbText("Put the device into pairing mode, then tap Search again. A device that is connected to a phone or computer does not show up: switch its Bluetooth off there first.");
  }
  for (i = 0; i < nkbFound; i++) {
    if (!btRow(kbFound[i].name, kbFound[i].audio ? "Sound" : !StrCompare(kbFound[i].proto, "le") ? "Mouse" : "Keyboard", !kbFound[i].audio, false)) break;
    b = kAdd((UInt16)(1300 + i), "Pair", W - 86, y + 22, 76, 30); kDrawButton(b, boldFont);
    y += ROW;
  }
  back();
  b = kAdd(B_KBSCAN, kbSearching() ? "Searching\x85" : "Search again", W - 160, H - 42, 154, 34); b->inv = !nkbFound; kDrawButton(b, boldFont);
}
static void drawAddPage(void) { if (kbOne) drawAddOne(); else drawAdd(); }
static void drawBT(void) {
  KButton *b;
  UInt16 i, pass, rows = 0;
  if (kbOne) { drawBTone(); return; }
  kTitle("System", "Bluetooth");
  y = KTITLE + 4;
  kText("Sound", 14, y + 10, boldFont, false);
  b = kAdd(B_BTON, btOn == 0 ? "Turn on" : "Turn off", W - 120, y + 3, 108, 32); b->inv = btOn == 0; kDrawButton(b, boldFont);
  y += 44; kFill(0, y - 4, W, 2, true);
  head("MY DEVICES");
  for (pass = 0; pass < 2; pass++) {   // the connected ones first
    Boolean want = pass == 0;
    for (i = 0; i < npaired && btOn != 0; i++) {
      Boolean on = btConn[0] && !StrCompare(paired[i].name, btConn);
      if (on != want) continue;
      if (!btRow(paired[i].name, on ? "Sound, connected" : "Sound", false, on)) break;
      if (on) { b = kAdd((UInt16)(400 + i), "Disconnect", W - 132, y + 22, 122, 30); kDrawButton(b, boldFont); }
      else {
        b = kAdd((UInt16)(300 + i), "Connect", W - 184, y + 22, 92, 30); kDrawButton(b, boldFont);
        b = kAdd((UInt16)(500 + i), "Forget", W - 86, y + 22, 76, 30); kDrawButton(b, boldFont);
      }
      y += ROW; rows++;
    }
    for (i = 0; i < nkbPaired; i++) {
      if (kbPaired[i].on != want) continue;
      if (!btRow(kbPaired[i].name, want ? "Input, connected" : "Input", true, want)) break;
      if (!want) { b = kAdd((UInt16)(1340 + i), "Connect", W - 184, y + 22, 92, 30); kDrawButton(b, boldFont); }
      b = kAdd((UInt16)(1320 + i), "Forget", W - 86, y + 22, 76, 30); kDrawButton(b, boldFont);
      y += ROW; rows++;
    }
  }
  if (!rows) { kText("None yet.", 14, y + 8, stdFont, false); y += 36; }
  back();
  b = kAdd(B_KBPAGE, "Keyboard", 94, H - 42, 110, 34); kDrawButton(b, boldFont);
  if (btOn != 0) { b = kAdd(B_ADD, "Add sound\x85", W - 146, H - 42, 140, 34); b->inv = true; kDrawButton(b, boldFont); }
}
static void drawSounds(void) {
  KButton *b;
  UInt16 i;
  kTitle("System", "Sounds");
  y = KTITLE + 8;
  kText("Light and volume: tap the adjust icon in the dock.", 14, y + 8, stdFont, false);
  y += 40; kFill(0, y - 4, W, 2, true);
  head("PLAY A SOUND FOR");
  for (i = 0; i < 5; i++) {
    kCheck(12, y + 4, evOn[i]);   // Palm's checkbox at the left: picking items of a list
    kText(evName[i], 52, y + 8, stdFont, false);
    kAdd((UInt16)(700 + i), "", 0, y, W - 90, 36);
    b = kAdd((UInt16)(710 + i), "Play", W - 80, y + 2, 68, 30); kDrawButton(b, boldFont);
    { Coord x; for (x = 10; x < W - 10; x += 4) WinDrawPixel(x, y + 36); }
    y += 38;
  }
  y += 4;
  kToggleRow(B_QUIET, "Quiet 22:00 to 7:00", "Only alarms sound then", y, quiet);
  back();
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

static void audio(const char *line) {   // a request for audio.sh (Bluetooth, sounds)
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Audio");
  if (VFSFileOpen(vol, "/PALM/Audio/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, "/PALM/Audio/request") != errNone || VFSFileOpen(vol, "/PALM/Audio/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static void saveSounds(void) {
  char t[96];
  UInt16 i;
  t[0] = 0;
  for (i = 0; i < 5; i++) { char l[16]; StrPrintF(l, "%s %d\n", evKey[i], evOn[i] ? 1 : 0); StrCat(t, l); }
  writeText("/PALM/Audio", "/PALM/Audio/sounds", t);
  writeText("/PALM/Audio", "/PALM/Audio/quiet", quiet ? "on 22:00 07:00\n" : "off 22:00 07:00\n");
}
// ------------------------------------------------------------------ Wi-Fi (wifi.sh does the work)
#define MAXW 40
typedef struct { UInt16 n; Boolean in; char name[34]; } Net;
static Net nets[MAXW];
static UInt16 nnets, wtop, wrows;
static char wnow[34], wip[20], wsig[4], wpick[34], wsigOld[600];
static void wifiLoad(void) {   // "now|name|address|signal", then "n|number|in range|name"
  char *p = readAll("/PALM/Wifi/state"), *q, *f[4];
  UInt16 pass, i, k;
  Net got;
  nnets = 0; wnow[0] = wip[0] = wsig[0] = 0;
  if (!p) return;
  for (pass = 1; pass <= 2; pass++) {   // the ones in range first
    for (q = p; *q; ) {
      char line[80];
      for (i = 0; *q && *q != '\n'; q++) if (i < sizeof(line) - 1) line[i++] = *q;
      line[i] = 0;
      if (*q) q++;
      for (k = 0, i = 0; k < 4; k++) { f[k] = line + i; while (line[i] && line[i] != '|') i++; if (line[i]) line[i++] = 0; }
      if (!StrCompare(f[0], "now")) {
        StrNCopy(wnow, f[1], sizeof(wnow) - 1); StrNCopy(wip, f[2], sizeof(wip) - 1); StrNCopy(wsig, f[3], sizeof(wsig) - 1);
      } else if (!StrCompare(f[0], "n") && nnets < MAXW) {
        got.n = (UInt16)StrAToI(f[1]); got.in = f[2][0] == '1';
        MemSet(got.name, sizeof(got.name), 0); StrNCopy(got.name, f[3], sizeof(got.name) - 1);
        if (got.in == (pass == 1)) nets[nnets++] = got;
      }
    }
  }
  MemPtrFree(p);
}
static Boolean wifiChanged(void) {
  char *p = readAll("/PALM/Wifi/state");
  Boolean diff = StrNCompare(p ? p : "", wsigOld, sizeof(wsigOld) - 1) != 0;
  if (p) { StrNCopy(wsigOld, p, sizeof(wsigOld) - 1); MemPtrFree(p); } else wsigOld[0] = 0;
  return diff;
}
static void drawWifi(void) {
  UInt16 i;
  char v[24];
  Coord x;
  wifiLoad();
  kTitle("System", "Wi-Fi");
  y = KTITLE + 4;
  row("Network", wnow[0] ? wnow : wpick[0] ? "connecting..." : "none");
  row("Address", wip[0] ? wip : "-");
  StrPrintF(v, "%s of 5", wsig[0] ? wsig : "0");
  row("Signal", v);
  head("SAVED NETWORKS");
  wrows = (H - 46 - y) / 32;
  if (wtop >= nnets) wtop = 0;
  if (!nnets) kText("Looking...", 14, y + 6, stdFont, false);
  for (i = wtop; i < nnets && i < wtop + wrows; i++) {
    Boolean on = wnow[0] && !StrCompare(nets[i].name, wnow);
    const char *state = on ? "connected" : !StrCompare(nets[i].name, wpick) ? "connecting..." : nets[i].in ? "in range" : "";
    kAdd(1000 + i - wtop, "", 0, y, W - 64, 32);
    kText(nets[i].name, 14, y + 6, on || nets[i].in ? boldFont : stdFont, false);
    kText(state, W - 70 - kTextW(state, stdFont), y + 6, stdFont, false);
    { KButton *fb = kAdd(1100 + i - wtop, "x", W - 54, y + 1, 44, 30); kDrawButton(fb, boldFont); }
    for (x = 10; x < W - 10; x += 4) WinDrawPixel(x, y + 30);
    y += 32;
  }
  if (wtop) { KButton *b = kAdd(B_PREV, "<", W - 110, H - 42, 48, 34); kDrawButton(b, boldFont); }
  if (wtop + wrows < nnets) { KButton *b = kAdd(B_NEXT, ">", W - 56, H - 42, 48, 34); kDrawButton(b, boldFont); }
  back();
  { KButton *b = kAdd(B_SHARE, "Share", 94, H - 42, 100, 34); kDrawButton(b, boldFont); }
  { KButton *b = kAdd(B_WRESTART, "Restart Wi-Fi", 202, H - 42, 160, 34); kDrawButton(b, boldFont); }
}
static void wifiConnect(UInt16 i) {
  char n[8];
  if (i >= nnets || (wnow[0] && !StrCompare(nets[i].name, wnow))) return;
  StrCopy(wpick, nets[i].name);
  StrPrintF(n, "%u", nets[i].n);
  writeText("/PALM/Wifi", "/PALM/Wifi/connect", n);
  wnow[0] = 0;
}

static void wifiForget(UInt16 i) {   // the Kindle's own list numbers its networks differently from wpa_cli: forgetting is left to Kindle OS
  if (i >= nnets) return;
  kCustomAlert(WifiForgetAlert, nets[i].name, NULL, NULL);
}

// ------------------------------------------------------------------ Wi-Fi sharing (share.sh drives the kindle-repeater extension)
static char shareOld[700];
static UInt8 shareFreq;               // 0 auto (the other band than the router), 1 2.4 GHz, 2 5 GHz
static Boolean shareInit;
static const char *const shareArg[3] = { "auto", "2437", "5180" };
static const char *const shareName[3] = { "auto", "2.4 GHz", "5 GHz" };
static Boolean shareChanged(void) {
  char *p = readAll("/PALM/Share/status");
  Boolean diff = StrNCompare(p ? p : "", shareOld, sizeof(shareOld) - 1) != 0;
  if (p) { StrNCopy(shareOld, p, sizeof(shareOld) - 1); MemPtrFree(p); } else shareOld[0] = 0;
  return diff;
}
static void shareSend(const char *cmd, const char *arg) {
  char line[24];
  StrPrintF(line, "%s %s\n", cmd, arg);
  writeText("/PALM/Share", "/PALM/Share/request", line);
}
static const char *bandOf(const char *mhz) { return !mhz[0] ? "" : StrAToI(mhz) < 3000 ? "2.4 GHz" : "5 GHz"; }
static void qrEscape(char *out, const char *in, UInt16 room) {   // WIFI:...; the characters \ ; , : " need a backslash
  UInt16 n = 0;
  for (; *in && n + 2 < room; in++) { if (*in == '\\' || *in == ';' || *in == ',' || *in == ':' || *in == '"') out[n++] = '\\'; out[n++] = *in; }
  out[n] = 0;
}
static void drawShare(void) {
  char *p = readAll("/PALM/Share/status"), *q;
  char ext[12], st[16], err[40], ssid[36], pass[68], gf[8], uf[8], us[36], v[48];
  UInt16 clients = 0, i;
  Boolean running, busy;
  KButton *b;
  kTitle("System", "Wi-Fi sharing");
  y = KTITLE + 4;
  keyValue(p ? p : "", "ext", ext, sizeof(ext));
  if (!p || !ext[0]) { kText("Looking...", 14, y + 10, stdFont, false); if (p) MemPtrFree(p); back(); return; }
  if (!StrCompare(ext, "absent")) {
    kText("Needs the Wi-Fi repeater extension.", 14, y + 10, boldFont, false);
    kText("Install kindle-repeater (KUAL) on this", 14, y + 44, stdFont, false);
    kText("Kindle, then open this page again.", 14, y + 66, stdFont, false);
    MemPtrFree(p); back(); return;
  }
  keyValue(p, "state", st, sizeof(st)); keyValue(p, "error", err, sizeof(err));
  keyValue(p, "go_ssid", ssid, sizeof(ssid)); keyValue(p, "go_pass", pass, sizeof(pass));
  keyValue(p, "go_freq", gf, sizeof(gf)); keyValue(p, "up_freq", uf, sizeof(uf)); keyValue(p, "up_ssid", us, sizeof(us));
  running = !StrCompare(st, "running");
  busy = !StrCompare(st, "starting");
  if (!running) { keyValue(p, "conf_ssid", ssid, sizeof(ssid)); keyValue(p, "conf_pass", pass, sizeof(pass)); }
  if (!shareInit) {
    char f[8]; keyValue(p, "conf_freq", f, sizeof(f));
    shareFreq = !StrCompare(f, "2437") ? 1 : !StrCompare(f, "5180") ? 2 : 0;
    shareInit = true;
  }
  for (q = p; *q; ) { if (!StrNCompare(q, "client ", 7)) clients++; while (*q && *q != '\n') q++; if (*q) q++; }
  row("State", running ? "Sharing" : busy ? "Starting..." : !StrCompare(st, "failed") ? "Failed" : "Off");
  if (!StrCompare(st, "failed") && err[0]) { kText(err, 14, y - 8, stdFont, false); y += 18; }
  row("Hotspot", ssid);
  row("Password", pass);
  row("Band", running ? bandOf(gf) : shareName[shareFreq]);
  if (running) {
    StrPrintF(v, "%s %s", us[0] ? us : "?", bandOf(uf));
    row("Upstream", v);
    StrPrintF(v, "%u", clients);
    row("Devices", v);
    if (ssid[0] && pass[0]) {   // scan to join
      static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(7)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(7)];
      char es[80], ep[140], text[260];
      qrEscape(es, ssid, sizeof(es)); qrEscape(ep, pass, sizeof(ep));
      StrPrintF(text, "WIFI:T:WPA;S:%s;P:%s;;", es, ep);
      if (qrcodegen_encodeText(text, tmp, code, qrcodegen_Ecc_LOW, 1, 7, qrcodegen_Mask_AUTO, true)) {
        UInt16 size = qrcodegen_getSize(code), cx, cy, m = 2;
        RectangleType r;
        Coord room = H - 48 - y - 6;
        if (size * 3 <= room) m = 3;
        if (size * m <= room) {
          Coord ox = (W - size * m) / 2, oy = y + 4;
          for (cy = 0; cy < size; cy++) for (cx = 0; cx < size; cx++)
            if (qrcodegen_getModule(code, cx, cy)) { RctSetRectangle(&r, ox + cx * m, oy + cy * m, m, m); WinDrawRectangle(&r, 0); }
        }
      }
    }
  }
  MemPtrFree(p);
  back();
  b = kAdd(B_SSTART, running || busy ? "Stop" : "Start", 94, H - 42, 90, 34); kDrawButton(b, boldFont);
  { char l[24]; StrPrintF(l, "Band: %s", shareName[shareFreq]); b = kAdd(B_SBAND, l, 192, H - 42, 130, 34); kDrawButton(b, boldFont); }
  (void)i;
}

static void drawScreen(void) {
  KButton *b;
  kTitle("System", "Screen in browser");
  y = KTITLE + 8;
  scLoad();
  kText(scOn ? "On" : "Off", 14, y + 8, boldFont, false);
  b = kAdd(B_SCPOWER, scWait ? "\x85" : scOn ? "Turn off" : "Turn on", W - 120, y + 1, 108, 32); b->inv = !scOn; kDrawButton(b, boldFont);
  y += 44;
  if (scOn && scConn) {   // nobody nearby gets to read the code once someone is in
    kText("Browser connected", (W - kTextW("Browser connected", largeBoldFont)) / 2, y + 10, largeBoldFont, false); y += 60;
    kText("The address and the code are hidden.", 14, y, stdFont, false); y += 24;
    kText("Turn off and on for a new code.", 14, y, stdFont, false); y += 34;
  } else if (scOn && scAddr[0]) {
    kText("Open in a browser on this network:", 14, y, stdFont, false); y += 24;
    kText(scAddr, (W - kTextW(scAddr, largeBoldFont)) / 2, y, largeBoldFont, false); y += 34;
    kText("and type this code:", 14, y, stdFont, false); y += 24;
    kText(scCode, (W - kTextW(scCode, largeBoldFont)) / 2, y, largeBoldFont, false); y += 38;
  } else if (scOn) { kbText("Waiting for Wi-Fi."); y += 6; }
  if (scOn) {
    kText("Control from the browser", 14, y + 8, boldFont, false);
    b = kAdd(B_SCCONTROL, scControl ? "Turn off" : "Turn on", W - 120, y + 1, 108, 32); b->inv = !scControl; kDrawButton(b, boldFont);
    y += 42;
    { Boolean dark = (scDarkSoon && TimGetTicks() - scSoonAt < 3 * SysTicksPerSecond()) || scDark();   // the Kindle's own screen: off while you work in the browser (needs the power button to come back)
      kText("Kindle screen", 14, y + 8, boldFont, false);
      b = kAdd(B_SCDISP, dark ? "Turn on" : "Turn off", W - 120, y + 1, 108, 32); b->inv = dark; kDrawButton(b, boldFont);
      y += 34;
      kText(dark ? "The screen is off. Press the power button." : "Off: it stops updating until you press power.", 14, y, stdFont, false); y += 28; }
  }
  { Boolean keep = fileThere("/PALM/Screen/keep");   // after Palm OS restarts, the same code and the Chromecast again (control stays off)
    kText("Keep sharing after restart", 14, y + 8, boldFont, false);
    b = kAdd(B_SCKEEP, keep ? "On" : "Off", W - 120, y + 1, 108, 32); b->inv = keep; kDrawButton(b, boldFont);
    y += 42; }
  kbText(scControl ? "Clicks and typing there work here. Not encrypted: who watches this network could take the code and use this Kindle. Locking ends it." : "Shows this screen on a computer, phone or TV. Not encrypted: others on the network could read along. It ends when you lock, with Palm OS, or after 30 minutes unused.");
  if (scOn && scAddr[0]) { b = kAdd(B_CAST, "Chromecast\x85", W - 160, H - 42, 148, 34); kDrawButton(b, boldFont); }
  back();
}

// Widgets: which one-line facts the session screen (the panel while the Kindle screen is off) shows, in which order, and how
// often it is brought up to date. PALM/Widgets/config, lines "<surface> <minutes> <id> <id> ...": libkindle (widgets.h) reads it.
// Other surfaces' lines (lock, home) are kept as they are.
#define WDN 10
static const char *const wdId[WDN] = { "clock", "battery", "weather", "transit", "agenda", "mesh", "music", "claude", "node", "timer" };
static const char *const wdName[WDN] = { "Clock and date", "Battery", "Weather", "Transit", "Next appointment", "Mesh messages", "Now playing", "Agents", "Node (pressure, temp)", "Session timer" };
static UInt8 wdOrder[WDN];   // wdId index, in the order shown
static Boolean wdOn[WDN];
static Int16 wdEvery = 15;
// Styles: how a widget puts its facts into its line. The config token is "<id>:<style>" (the first look has no suffix).
// wdSty is indexed like wdId, not like the order on the screen. Which looks there are: widgets.h in libkindle.
static const UInt8 wdNsty[WDN] = { 3, 1, 4, 3, 1, 1, 1, 4, 1, 1 };
static const char *const wdStyId[WDN][4] = { { "", "words", "part", "" }, { "", "", "", "" }, { "", "today", "number", "matters" }, { "", "one", "matters", "" }, { "", "", "", "" },
  { "", "", "", "" }, { "", "", "", "" }, { "", "dots", "number", "needs" }, { "", "", "", "" }, { "", "", "", "" } };
static const char *const wdStyName[WDN][4] = { { "Exact", "Words", "Part of the day", "" }, { "", "", "", "" }, { "Line", "Today", "Number", "Only when it matters" }, { "Full", "One line", "Only when it matters", "" }, { "", "", "", "" },
  { "", "", "", "" }, { "", "", "", "" }, { "Compact", "Dots", "Number", "Only when it needs me" }, { "", "", "", "" }, { "", "", "", "" } };
static const char *const wdStyHelp[WDN][4] = { { "07:12 MON 21 DEC", "About a quarter past seven", "Early morning, noon, evening", "" }, { "", "", "", "" },
  { "Now, what comes next", "Now, high, low", "Only the temperature", "Rain, frost or heat only" }, { "Line, time, delay, there", "Without the arrival", "Late or cancelled only" , "" }, { "", "", "", "" },
  { "", "", "", "" }, { "", "", "", "" }, { "Counts of agents waiting, running", "One mark per agent: * waits, o runs", "How many wait for you", "Hidden until one waits" }, { "", "", "", "" }, { "", "", "", "" } };
static UInt8 wdSty[WDN];
static UInt8 wdStyOf;   // the widget (wdId index) whose Style page is open
// "Clock and date" > Style. The clock of the lock screen is one word in PALM/Widgets/lockclock (Lock reads it): exact, words, arc, hand, bar, part, none.
#define LCN 7
static const char *const lcId[LCN] = { "exact", "words", "arc", "hand", "bar", "part", "none" };
static const char *const lcName[LCN] = { "Exact digits", "Words", "Sun arc", "One hand", "Day bar", "Part of the day", "No clock" };
static const char *const lcHelp[LCN] = { "07:12, every minute", "About a quarter past 7", "The sun on the day", "Hour hand, 3 dots", "24 blocks, one per hour", "Early morning, noon", "The date only" };
static UInt8 lcSel;
static char wdRest[400];   // the lines of the other surfaces
static void wdLoad(void) {
  char *p = readAll("/PALM/Widgets/config"), *q, tok[16];
  UInt16 i, n = 0;
  Boolean seen[WDN];
  wdRest[0] = 0; wdEvery = 15;
  for (i = 0; i < WDN; i++) { seen[i] = false; wdOn[i] = false; wdSty[i] = 0; }
  if (p) {
    for (q = p; *q; ) {
      char *e = StrChr(q, '\n');
      UInt16 len = e ? (UInt16)(e - q) : StrLen(q);
      if (len >= 8 && !StrNCompare(q, "session ", 8)) {
        char *r = q + 8;
        wdEvery = (Int16)StrAToI(r);
        while (r < q + len && *r != ' ') r++;
        while (r < q + len) {
          UInt16 t = 0;
          while (r < q + len && *r == ' ') r++;
          while (r < q + len && *r != ' ' && t < 15) tok[t++] = *r++;
          tok[t] = 0;
          { char *cs = StrChr(tok, ':'), *style = NULL; UInt16 j;
            if (cs) { *cs = 0; style = cs + 1; }
            for (i = 0; i < WDN; i++) if (!seen[i] && !StrCompare(tok, wdId[i])) {
              seen[i] = true; wdOrder[n] = (UInt8)i; wdOn[n] = true; n++;
              if (style) for (j = 1; j < wdNsty[i]; j++) if (!StrCompare(style, wdStyId[i][j])) wdSty[i] = (UInt8)j;
              break; } }
        }
      } else if (len && StrLen(wdRest) + len + 2 < sizeof(wdRest)) { UInt16 at = StrLen(wdRest); MemMove(wdRest + at, q, len); wdRest[at + len] = '\n'; wdRest[at + len + 1] = 0; }
      q += len; if (*q) q++;
    }
    MemPtrFree(p);
  }
  if (!n) { for (i = 0; i < WDN; i++) { wdOrder[n] = (UInt8)i; wdOn[n] = true; n++; seen[i] = true; } }   // no configuration: all of them
  for (i = 0; i < WDN; i++) if (!seen[i]) { wdOrder[n] = (UInt8)i; wdOn[n] = false; n++; }
}
static void wdSave(void) {
  char out[520], num[8];
  UInt16 i;
  StrCopy(out, wdRest);
  StrCat(out, "session "); StrPrintF(num, "%d", wdEvery); StrCat(out, num);
  for (i = 0; i < WDN; i++) if (wdOn[i]) {
    UInt8 w = wdOrder[i];
    StrCat(out, " "); StrCat(out, wdId[w]);
    if (wdSty[w] > 0 && wdSty[w] < wdNsty[w]) { StrCat(out, ":"); StrCat(out, wdStyId[w][wdSty[w]]); }
  }
  StrCat(out, "\n");
  writeText("/PALM/Widgets", "/PALM/Widgets/config", out);
}
static void drawWidgets(void) {
  UInt16 i;
  Coord ry = KTITLE + 4;
  KButton *b;
  char t[24];
  kTitle("Widgets", "Session screen");
  kText("Update every", 12, ry + 8, stdFont, false);
  if (wdEvery == 0) StrCopy(t, "Never"); else StrPrintF(t, "%d min", wdEvery);
  b = kAdd(B_WDEVERY, t, W - 120, ry, 108, 30); kDrawButton(b, boldFont);
  ry += 36;
  for (i = 0; i < WDN; i++, ry += 32) {
    kCheck(12, ry + 2, wdOn[i]);   // Palm's checkbox at the left: picking items of a list
    kAdd((UInt16)(B_WDON + i), "", 0, ry, W - (wdNsty[wdOrder[i]] > 1 ? 180 : 100), 32);
    kText(wdName[wdOrder[i]], 52, ry + 8, stdFont, false);
    if (wdNsty[wdOrder[i]] > 1) { b = kAdd((UInt16)(B_WDSTY + i), "Style", W - 172, ry + 1, 72, 30); kDrawButton(b, boldFont); }   // the looks of this one
    b = kAdd((UInt16)(B_WDON + 100 + i), "^", W - 92, ry + 1, 38, 30); kDrawButton(b, boldFont);
    b = kAdd((UInt16)(B_WDON + 200 + i), "v", W - 48, ry + 1, 38, 30); kDrawButton(b, boldFont);
  }
  back();
}

// The Style page of one widget: its looks, the chosen one in black. A pick is written at once and the page goes back to the list.
static void drawWdStyle(void) {
  UInt16 j;
  Coord ry = KTITLE + 8;
  kTitle(wdName[wdStyOf], "Style");
  for (j = 0; j < wdNsty[wdStyOf]; j++, ry += 58) {
    Boolean on = wdSty[wdStyOf] == j;
    kFill(8, ry, W - 16, 54, on);
    kFrame(8, ry, W - 16, 54, 1);
    kText(wdStyName[wdStyOf][j], 18, ry + 6, boldFont, on);
    kText(wdStyHelp[wdStyOf][j], 18, ry + 26, stdFont, on);
    kAdd((UInt16)(B_WDPICK + j), "", 8, ry, W - 16, 54);
  }
  kText("Quiet looks leave the line empty.", 12, ry + 4, stdFont, false);
  back();
}

static void lcLoad(void) {
  char *p = readAll("/PALM/Widgets/lockclock");
  UInt16 j;
  lcSel = 0;
  if (p) { for (j = 0; j < LCN; j++) if (!StrNCompare(p, lcId[j], StrLen(lcId[j]))) lcSel = (UInt8)j; MemPtrFree(p); }
}
static void drawWdLock(void) {
  UInt16 j;
  Coord ry = KTITLE + 8;
  kTitle("Clock and date", "Style");
  for (j = 0; j < LCN; j++, ry += 36) {
    Boolean on = lcSel == j;
    kFill(8, ry, W - 16, 34, on);
    kFrame(8, ry, W - 16, 34, 1);
    kText(lcName[j], 16, ry + 9, boldFont, on);
    kText(lcHelp[j], 172, ry + 9, stdFont, on);
    kAdd((UInt16)(B_WDLK + j), "", 8, ry, W - 16, 34);
  }
  kText("The session line: words, part of day or digits.", 10, ry + 4, stdFont, false);
  back();
}

// Chromecast: screen.sh writes "s|what it is doing" and "c|address|name" for each one found
#define NCAST 6
static char castState[12], castAddr[NCAST][16], castName[NCAST][32], castSig[400];
static UInt16 ncast;
static Boolean castLoad(void) {   // true when it changed
  char *p = readAll("/PALM/Screen/casts"), *q, *next, *bar;
  Boolean changed = !p ? castSig[0] != 0 : StrNCompare(p, castSig, sizeof(castSig) - 1) != 0;
  ncast = 0; castState[0] = 0; castSig[0] = 0;
  if (!p) return changed;
  StrNCopy(castSig, p, sizeof(castSig) - 1); castSig[sizeof(castSig) - 1] = 0;
  for (q = p; q && *q; q = next) {
    if ((next = StrChr(q, '\n')) != NULL) *next++ = 0;
    if (q[0] == 's' && q[1] == '|') { StrNCopy(castState, q + 2, sizeof(castState) - 1); castState[sizeof(castState) - 1] = 0; }
    else if (q[0] == 'c' && q[1] == '|' && ncast < NCAST && (bar = StrChr(q + 2, '|')) != NULL) {
      *bar = 0;
      StrNCopy(castAddr[ncast], q + 2, 15); castAddr[ncast][15] = 0;
      StrNCopy(castName[ncast], bar + 1, 31); castName[ncast][31] = 0;
      ncast++;
    }
  }
  MemPtrFree(p);
  return changed;
}
static void scSend(const char *line) { writeText("/PALM/Screen", "/PALM/Screen/request", line); }
static void drawCast(void) {
  KButton *b;
  UInt16 i;
  kTitle("System", "Chromecast");
  y = KTITLE + 8;
  castLoad();
  if (!StrCompare(castState, "looking")) kText("Looking, about 20 s\x85", 14, y, boldFont, false);
  else if (!StrCompare(castState, "sending")) kText("Sending\x85", 14, y, boldFont, false);
  else if (!StrCompare(castState, "sent")) kText("Sent. It may take a moment there.", 14, y, boldFont, false);
  else if (!StrCompare(castState, "failed")) kText("That did not work.", 14, y, boldFont, false);
  else if (castState[0] && !ncast) kText("None found on this network.", 14, y, boldFont, false);
  else kText("Tap the one to show this screen on:", 14, y, boldFont, false);
  y += 28;
  for (i = 0; i < ncast; i++) {
    b = kAdd(B_CASTTO + i, castName[i], 12, y, W - 24, 32); kDrawButton(b, boldFont); y += 38;
  }
  y += 4;
  { Boolean shown = fileThere("/PALM/Screen/tvpanel");   // the buttons at the bottom of the web page (display, visuals, sound), on a television
    kToggleRow(B_TVPANEL, "Buttons on the TV", NULL, y, shown);
    y += 48; }
  kbText("It is shown by DashCast, a receiver app made by others: it is told this Kindle's address and the code.");
  b = kAdd(B_CASTFIND, "Search again", W - 160, H - 42, 148, 34); kDrawButton(b, boldFont);
  back();
}

static void openPage(UInt8 p) {
  restartSure = false;
  if (p != page) lookFrom = 0;   // a page opens at its first part
  page = p;
  PINSetInputAreaState(p == 31 ? pinInputAreaOpen : pinInputAreaClosed);   // Reset: the word is typed
  if (p == 7) { VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, "/PALM/Wifi"); VFSFileCreate(vol, "/PALM/Wifi/active"); wtop = 0; wpick[0] = 0; }
  else VFSFileDelete(vol, "/PALM/Wifi/active");
  if (p == 8) { VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, "/PALM/Share"); VFSFileCreate(vol, "/PALM/Share/active"); shareInit = false; shareOld[0] = 0; }
  else VFSFileDelete(vol, "/PALM/Share/active");
  if (p == 33) { VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, "/PALM/Audio"); audio("airplay scan"); }   // search at once
  if (p == 1 || p == 2) { VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, "/PALM/Audio"); VFSFileCreate(vol, "/PALM/Audio/active"); audio("bt refresh"); }
  else VFSFileDelete(vol, "/PALM/Audio/active");
  if (p == 17 || p == 1 || (p == 2 && kbOne)) { VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, "/PALM/BtState"); VFSFileCreate(vol, "/PALM/BtState/active"); kbSum = 0; kbLoad(); }
  else VFSFileDelete(vol, "/PALM/BtState/active");
  if (p == 2) { if (kbOne) kbSearch(); else audio("bt scan"); }
  sig[0] = 0;
}

static void quickTap(UInt16 id, Coord x) {
  char t[8];
  Int16 v;
  switch (id) {
    case 1200:   // the radio; the gear opens the page. In flight mode a tap leaves it (power.sh gives Bluetooth back if you chose it)
      if (!StrCompare(radio, "0")) { VFSFileDelete(vol, "/PALM/flightmode"); audio("wifi on"); StrCopy(radio, "1"); }
      else audio(!StrCompare(wifi, "CONNECTED") ? "wifi off" : "wifi on");
      qInfo = 6; return;
    case 1209: toggle("/PALM/flightmode", NULL); qInfo = 6; return;
    case 1207: ret = 16; openPage(7); return;
    case 1221:   // on: back to this Kindle; off: choose a speaker
      if (fileThere("/PALM/Audio/airplay")) { audio("airplay off"); VFSFileDelete(vol, "/PALM/Audio/airplay"); return; }
      ret = 16; openPage(33); return;
    case 1222: ret = 16; openPage(33); return;
    case 1208: ret = 16; openPage(1); return;
    case 1201: audio(btOn == 0 ? "bt on" : "bt off"); btOn = btOn == 0; return;
    case 1202: toggle("/PALM/dark", NULL); return;
    case 1203: toggle("/PALM/boldtext", NULL); return;
    case 1204: toggle("/PALM/powersave", "/PALM/touchwake"); return;
    case 1205: setting(B_QHOUR); return;
    case 1206: writeText("/PALM/Audio", "/PALM/Audio/stack.want", outputOwn() ? "kindle\n" : "own\n"); return;
    case 1217:   // Warm light: off, or back to the level it had (12 the first time); the level is kept in PALM/warm_was (the bar keeps it too)
      v = warmNow();
      if (v > 0) { StrPrintF(t, "%d", v); writeText("/PALM", "/PALM/warm_was", t); writeText("/PALM", "/PALM/warm", "0"); }
      else { char k[8]; firstLine("/PALM/warm_was", k, sizeof(k)); v = k[0] ? StrAToI(k) : 12; v = v < 1 ? 12 : v > 24 ? 24 : v;
             StrPrintF(t, "%d", v); writeText("/PALM", "/PALM/warm", t); }
      return;
    case 1218: case 1219:   // Warmth - and +: two levels
      v = warmNow() + (id == 1219 ? 2 : -2); v = v < 0 ? 0 : v > 24 ? 24 : v;
      StrPrintF(t, "%d", v); writeText("/PALM", "/PALM/warm", t); if (v > 0) writeText("/PALM", "/PALM/warm_was", t); return;
    case 1220: {   // a step of the warmth bar: 4, 8 ... 24
      Int16 step = qWbw > 0 ? (Int16)((Int32)(x - qWx0) * 6 / qWbw) + 1 : 1;
      step = step < 1 ? 1 : step > 6 ? 6 : step;
      StrPrintF(t, "%d", step * 4); writeText("/PALM", "/PALM/warm", t); writeText("/PALM", "/PALM/warm_was", t); return; }
    case 1216: { char deg[8]; StrPrintF(deg, "%d\n", (screenTurn() + 90) % 360); writeText("/PALM", "/PALM/rotate", deg); return; }
    case 1210: case 1211:
      v = lightNow() + (id == 1211 ? 2 : -2); v = v < 0 ? 0 : v > 24 ? 24 : v;
      StrPrintF(t, "%d", v); writeText("/PALM", "/PALM/light", t); return;
    case 1212: case 1213:
      v = qvol + (id == 1213 ? 10 : -10); v = v < 0 ? 0 : v > 100 ? 100 : v; qvol = v;
      StrPrintF(t, "volume %d", v); audio(t); return;
    case 1214: case 1215: {   // a step of a bar: 2, 4 ... 24 for the light (4, 8 ... with a warm light next to it), 10, 20 ... 100 for the volume
      Int16 steps = id == 1214 ? qLsteps : 10, step = (Int16)((Int32)(x - (id == 1214 ? qLx0 : QBX)) * steps / (id == 1214 ? qLbw : W - 2 * QBX)) + 1;
      step = step < 1 ? 1 : step > steps ? steps : step;
      if (id == 1214) { StrPrintF(t, "%d", step * (24 / steps)); writeText("/PALM", "/PALM/light", t); }
      else { qvol = step * 10; StrPrintF(t, "volume %d", qvol); audio(t); }
      return; }
  }
}
// ------------------------------------------------------------------ Maps (page 23)
// The packs are Offgrid's (PALM/Offgrid/maps/<id>, made by maps.sh in pumpkinos-kindle) and every app that draws a map reads them:
// Offgrid, Departures, Mesh. Here they are got and removed once. A request is a line appended to PALM/Offgrid/mapreq ("list",
// "get <id>", "area <lat> <lon>", "remove <id>", "stop"); maps.sh answers in PALM/Offgrid/mapstatus (one line) and maplist ("id|Name|bytes|state").
#define MPMAX 8
static char mpId[MPMAX][32], mpName[MPMAX][40], mpState[MPMAX][8], mpStatus[160];
static UInt32 mpBytes[MPMAX], mpSum;
static UInt16 mpN, mpTop;
static Int16 mpSure = -1;   // the Remove that was tapped once
static void mpAsk(const char *line) { mapRequest(line); }
static char *mpField(char *p, char *out, UInt16 max) {   // up to a | or the end of the line; past it
  UInt16 n = 0;
  while (*p && *p != '|' && *p != '\n' && *p != '\r') { if (n < max - 1) out[n++] = *p; p++; }
  out[n] = 0;
  if (*p == '|') p++;
  return p;
}
static Boolean mpPoll(void) {   // reads the two files; true when they changed
  char *st = readAll("/PALM/Offgrid/mapstatus"), *l = readAll("/PALM/Offgrid/maplist"), *p;
  UInt32 sum = 5381;
  mpStatus[0] = 0;
  if (st) { for (p = st; *p && *p != '\n' && *p != '\r' && p - st < (Int32)sizeof(mpStatus) - 1; p++) mpStatus[p - st] = *p; mpStatus[p - st] = 0; MemPtrFree(st); }
  mpN = 0;
  for (p = l; p && *p && mpN < MPMAX; ) {
    char b[16];
    p = mpField(p, mpId[mpN], sizeof(mpId[0])); p = mpField(p, mpName[mpN], sizeof(mpName[0]));
    p = mpField(p, b, sizeof(b)); p = mpField(p, mpState[mpN], sizeof(mpState[0]));
    mpBytes[mpN] = (UInt32)StrAToI(b);
    if (mpId[mpN][0] && mpName[mpN][0]) mpN++;
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  if (l) { for (p = l; *p; p++) sum = sum * 33 + (UInt8)*p; MemPtrFree(l); }
  for (p = mpStatus; *p; p++) sum = sum * 33 + (UInt8)*p;
  if (mpTop >= mpN) mpTop = 0;
  if (sum == mpSum) return false;
  mpSum = sum;
  return true;
}
static void mpEnter(void) {
  mpTop = 0; mpSure = -1; mpSum = 0; mpPoll();
  if (StrNCompare(mpStatus, "busy", 4)) mpAsk("list\n");
}
static UInt16 mpRows(void) { return (UInt16)((H - 100 - (KTITLE + 44)) / 50); }
static const char *mpNameOf(const char *id) { UInt16 i; for (i = 0; i < mpN; i++) if (!StrCompare(mpId[i], id)) return mpName[i]; return id; }
static void drawMaps(void) {
  KButton *bt;
  Coord yy = KTITLE + 10, ey = 0;
  UInt16 i, rows = mpRows();
  Boolean busy = !StrNCompare(mpStatus, "busy", 4), getting = !StrNCompare(mpStatus, "busy get ", 9), here = fileThere("/PALM/Offgrid/last");
  char t[96];
  kTitle("Maps", "offline");
  if (getting) {   // "busy get <id> <percent> [build]"
    char id[32], *p = mpStatus + 9;
    UInt16 k = 0, pc;
    while (*p && *p != ' ' && k < sizeof(id) - 1) id[k++] = *p++;
    id[k] = 0;
    pc = (UInt16)StrAToI(p); if (pc > 100) pc = 100;
    StrPrintF(t, "Getting %s: %u%%", mpNameOf(id), pc);
    kText(t, 12, yy, stdFont, false);
    kFrame(12, yy + 24, W - 24, 14, 2); kFill(14, yy + 26, (Coord)((Int32)(W - 28) * pc / 100), 10, true);
    ey = yy + 44;
  } else {
    const char *m = mpStatus;
    if (!m[0]) m = "Waiting for the map helper. If this stays, start Palm OS again.";
    else if (!StrCompare(m, "idle")) m = "A map is fetched when an app needs one, and kept.";
    else if (!StrCompare(m, "busy list")) m = "Fetching the list of maps ...";
    else if (!StrNCompare(m, "ok ", 3)) m += 3;
    else if (!StrNCompare(m, "error: ", 7)) m += 7;
    kText(m, 12, yy, stdFont, false);
    ey = yy + 30;
  }
  yy = ey;
  if (!mpN) kText("No list yet. Connect to Wi-Fi, then tap Refresh.", 12, yy, stdFont, false);
  for (i = mpTop; i < mpN && i < mpTop + rows; i++, yy += 50) {
    Boolean have = mpState[i][0] == 'h' || mpState[i][0] == 'u' || mpState[i][0] == 'l';
    UInt32 by = mpBytes[i];
    kFill(12, yy - 4, W - 24, 1, true);
    kText(mpName[i], 12, yy, boldFont, false);
    if (!by) StrCopy(t, "size unknown"); else if (by >= 1048576) StrPrintF(t, "%lu.%lu MB", by / 1048576, by % 1048576 * 10 / 1048576); else StrPrintF(t, "%lu KB", (by + 1023) / 1024);
    StrCat(t, mpState[i][0] == 'u' ? "   Installed, newer in the list" : have ? "   On the Kindle" : "");
    kText(t, 12, yy + 22, stdFont, false);
    if (have) { bt = kAdd((UInt16)(B_MPDEL + i), mpSure == (Int16)i ? "Sure?" : "Remove", W - 112, yy + 2, 100, 36); bt->off = busy; bt->inv = mpSure == (Int16)i; kDrawButton(bt, boldFont); }
    if (!have || mpState[i][0] == 'u') { bt = kAdd((UInt16)(B_MPGET + i), have ? "Update" : "Get", have ? W - 220 : W - 112, yy + 2, 100, 36); bt->off = busy; kDrawButton(bt, boldFont); }
  }
  kText("Map data \xA9 OpenStreetMap contributors, ODbL", 12, H - 86, stdFont, false);
  bt = kAdd(B_BACK, "Done", 12, H - 42, 90, 34); kDrawButton(bt, boldFont);
  if (here) { bt = kAdd(B_MPHERE, "Around me", 110, H - 42, 120, 34); bt->off = busy; kDrawButton(bt, boldFont); }
  if (mpN > rows) { bt = kAdd(B_MPMORE, "More", 238, H - 42, 70, 34); kDrawButton(bt, boldFont); }
  if (getting) bt = kAdd(B_MPSTOP, "Stop", W - 110, H - 42, 98, 34);
  else { bt = kAdd(B_MPREF, "Refresh", W - 110, H - 42, 98, 34); bt->off = busy; }
  kDrawButton(bt, boldFont);
}
static Boolean mapsTap(UInt16 id) {
  char line[64];
  if (page != 23) return false;
  if (id >= B_MPGET && id < B_MPGET + MPMAX) { StrPrintF(line, "get %s\n", mpId[id - B_MPGET]); mpAsk(line); mpSure = -1; }
  else if (id >= B_MPDEL && id < B_MPDEL + MPMAX) {
    Int16 k = id - B_MPDEL;
    if (mpSure == k) { StrPrintF(line, "remove %s\n", mpId[k]); mpAsk(line); mpSure = -1; } else mpSure = k;
  }
  else if (id == B_MPREF) mpAsk("list\n");
  else if (id == B_MPSTOP) mpAsk("stop\n");
  else if (id == B_MPMORE) mpTop = mpTop + mpRows() < mpN ? mpTop + mpRows() : 0;
  else if (id == B_MPHERE) {   // PALM/Offgrid/last: "lat lon altitude time"; only digits, dot and minus go to the helper
    char *d = readAll("/PALM/Offgrid/last"), la[24], lo[24];
    UInt16 n = 0, m = 0;
    if (d) {
      char *p = d;
      while (*p && *p != ' ' && n < 23) { if ((*p >= '0' && *p <= '9') || *p == '.' || *p == '-') la[n++] = *p; p++; }
      la[n] = 0; while (*p == ' ') p++;
      while (*p && *p != ' ' && *p != '\n' && m < 23) { if ((*p >= '0' && *p <= '9') || *p == '.' || *p == '-') lo[m++] = *p; p++; }
      lo[m] = 0;
      if (n && m) { StrPrintF(line, "area %s %s\n", la, lo); mpAsk(line); }
      MemPtrFree(d);
    }
  }
  else return false;
  return true;
}
// ------------------------------------------------------------------ Storage (page 24)
// What takes the room: each app's folder in PALM, the map packs of Offgrid/maps and the dictionaries of Dict one by one, and the music kept
// offline (audio.sh's PALM/Audio/space). Maps and dictionaries are fetched from the net, so they can be removed here (the same requests as in
// Maps and in Dict: PALM/Offgrid/mapreq and PALM/Dict/req) and got again; the rest is your own data, listed so you can see it, not deleted here.
#define STMAX 24
#define STALL 48
static char stName[STALL][30], stId[STALL][32], stKind[STALL];   // kind: m a map pack, d a dictionary, a an app's data, r read only
static UInt32 stBytes[STALL], stTotal;
static UInt16 stN, stTop, stCount;
static Int16 stSure = -1;
static UInt32 stAgain;   // when to look again after a removal (seconds)
static UInt8 stFrom = 4;
static UInt32 stDir(const char *dir, UInt16 depth, UInt16 *budget) {   // the bytes in a folder and below it (a cap on how many entries are looked at)
  FileRef d;
  FileInfoType info;
  UInt32 it = vfsIteratorStart, sum = 0;
  char fn[48], path[150];
  if (depth > 5 || !*budget) return 0;
  if (VFSFileOpen(vol, dir, vfsModeRead, &d) != errNone) return 0;
  info.nameP = fn; info.nameBufLen = sizeof(fn);
  while (it != vfsIteratorStop && *budget && VFSDirEntryEnumerate(d, &it, &info) == errNone) {
    (*budget)--;
    fn[sizeof(fn) - 1] = 0;
    if (StrLen(dir) + StrLen(fn) + 2 > sizeof(path)) continue;
    StrPrintF(path, "%s/%s", dir, fn);
    if (info.attributes & vfsFileAttrDirectory) sum += stDir(path, depth + 1, budget);
    else { FileRef f; UInt32 sz = 0; if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) { VFSFileSize(f, &sz); VFSFileClose(f); } sum += sz; }
  }
  VFSFileClose(d);
  return sum;
}
static void stAdd(const char *label, const char *id, char kind, UInt32 bytes) {
  UInt16 i, j;
  if (!bytes || stCount >= STALL) return;
  for (i = 0; i < stCount && stBytes[i] >= bytes; i++) ;   // the biggest first
  for (j = stCount; j > i; j--) { StrCopy(stName[j], stName[j - 1]); StrCopy(stId[j], stId[j - 1]); stKind[j] = stKind[j - 1]; stBytes[j] = stBytes[j - 1]; }
  StrNCopy(stName[i], label, sizeof(stName[0]) - 1); stName[i][sizeof(stName[0]) - 1] = 0;
  StrNCopy(stId[i], id, sizeof(stId[0]) - 1); stId[i][sizeof(stId[0]) - 1] = 0;
  stKind[i] = kind; stBytes[i] = bytes;
  stCount++;
}
static UInt32 stSubs(const char *dir, const char *prefix, char kind, UInt16 *budget) {   // each folder of dir as its own row (maps, dictionaries); their sum
  FileRef d;
  FileInfoType info;
  UInt32 it = vfsIteratorStart, sum = 0;
  char fn[40], path[100], label[48];
  if (VFSFileOpen(vol, dir, vfsModeRead, &d) != errNone) return 0;
  info.nameP = fn; info.nameBufLen = sizeof(fn);
  while (it != vfsIteratorStop && VFSDirEntryEnumerate(d, &it, &info) == errNone) {
    UInt32 b;
    fn[sizeof(fn) - 1] = 0;
    if (!(info.attributes & vfsFileAttrDirectory) || fn[0] == '.' || StrLen(fn) > 31 || StrLen(dir) + StrLen(fn) + 8 > sizeof(path)) continue;
    if (kind == 'd') {   // only a dictionary pack has an info file; anything else in Dict gets no Remove
      StrPrintF(path, "%s/%s/info", dir, fn);
      if (!fileThere(path)) continue;
    }
    StrPrintF(path, "%s/%s", dir, fn);
    b = stDir(path, 0, budget);
    StrPrintF(label, "%s%s", prefix, fn);
    stAdd(label, fn, kind, b);
    sum += b;
  }
  VFSFileClose(d);
  return sum;
}
static void stScan(void) {
  FileRef d;
  FileInfoType info;
  UInt32 it = vfsIteratorStart, mapsSum = 0, dictSum = 0, b;
  char fn[40], path[64], *sp;
  UInt16 budget = 6000;
  stCount = 0; stTotal = 0; stTop = 0; stSure = -1;
  if (VFSFileOpen(vol, "/PALM", vfsModeRead, &d) != errNone) { stN = 0; return; }
  info.nameP = fn; info.nameBufLen = sizeof(fn);
  while (it != vfsIteratorStop && VFSDirEntryEnumerate(d, &it, &info) == errNone) {
    fn[sizeof(fn) - 1] = 0;
    if (!(info.attributes & vfsFileAttrDirectory) || fn[0] == '.' || StrLen(fn) > 24) continue;
    StrPrintF(path, "/PALM/%s", fn);
    b = stDir(path, 0, &budget);
    if (!StrCompare(fn, "Offgrid")) { mapsSum = stSubs("/PALM/Offgrid/maps", "Map: ", 'm', &budget); if (b > mapsSum) stAdd("Offgrid (points, tracks)", "", 'a', b - mapsSum); stTotal += b; continue; }
    if (!StrCompare(fn, "Dict")) {
      dictSum = stSubs("/PALM/Dict", "Dictionary: ", 'd', &budget);   // each folder with an info file is a pack; the rest is history and words
      if (b > dictSum) stAdd("Dict (words, history)", "", 'a', b - dictSum);
      stTotal += b; continue;
    }
    stAdd(fn, "", 'a', b); stTotal += b;
  }
  VFSFileClose(d);
  { char *m = readAll("/PALM/Audio/space");   // "used free kept", in MB: the music kept offline lives outside PALM
    if (m) { UInt32 mb = (UInt32)StrAToI(m); if (mb) { stAdd("Music offline (Listen)", "", 'r', mb * 1048576UL); stTotal += mb * 1048576UL; } MemPtrFree(m); } }
  (void)sp;
  stN = stCount > STMAX ? STMAX : stCount;
}
static void stAsk(const char *dir, const char *path, const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, dir);
  if (VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
static UInt16 stRows(void) { return (UInt16)((H - 104 - (KTITLE + 52)) / 50); }
static void stSize(UInt32 by, char *t) {
  if (by >= 1073741824UL) StrPrintF(t, "%lu.%lu GB", by / 1073741824UL, by % 1073741824UL / 107374183UL);
  else if (by >= 1048576) StrPrintF(t, "%lu.%lu MB", by / 1048576, by % 1048576 * 10 / 1048576);
  else StrPrintF(t, "%lu KB", (by + 1023) / 1024);
}
static void drawStorage(void) {
  KButton *bt;
  Coord yy = KTITLE + 10;
  UInt16 i, rows = stRows();
  char t[96], u[24];
  kTitle("Storage", NULL);
  StrPrintF(t, "%s GB free on the Kindle", storage[0] ? storage : "?");
  kText(t, 12, yy, boldFont, false);
  stSize(stTotal, u);
  StrPrintF(t, "%s in Palm OS and the music kept offline", u);
  kText(t, 12, yy + 22, stdFont, false);
  yy += 56;
  if (!stN) kText("Nothing is kept yet.", 12, yy, stdFont, false);
  for (i = stTop; i < stN && i < stTop + rows; i++, yy += 50) {
    kFill(12, yy - 4, W - 24, 1, true);
    kText(stName[i], 12, yy, boldFont, false);
    stSize(stBytes[i], u);
    StrCopy(t, u);
    if (stKind[i] == 'm' || stKind[i] == 'd') StrCat(t, "   fetched again when needed");
    else if (stKind[i] == 'r') StrCat(t, "   remove it in Listen, Library > Offline");
    else StrCat(t, "   your data");
    kText(t, 12, yy + 22, stdFont, false);
    if (stKind[i] == 'm' || stKind[i] == 'd') { bt = kAdd((UInt16)(B_STDEL + i), stSure == (Int16)i ? "Sure?" : "Remove", W - 112, yy + 2, 100, 36); bt->inv = stSure == (Int16)i; kDrawButton(bt, boldFont); }
  }
  kText("Maps: Settings > Connections > Maps. Dictionaries: the Dict app.", 12, H - 86, stdFont, false);
  bt = kAdd(B_BACK, "Done", 12, H - 42, 90, 34); kDrawButton(bt, boldFont);
  if (stN > rows) { bt = kAdd(B_STMORE, "More", 110, H - 42, 90, 34); kDrawButton(bt, boldFont); }
}
static Boolean storageTap(UInt16 id) {
  char line[64];
  if (page != 24) return false;
  if (id >= B_STDEL && id < B_STDEL + STMAX) {
    UInt16 k = id - B_STDEL;
    if (k >= stN) return true;
    if (stSure == (Int16)k) {
      StrPrintF(line, "remove %s\n", stId[k]);
      if (stKind[k] == 'm') stAsk("/PALM/Offgrid", "/PALM/Offgrid/mapreq", line);
      else if (stKind[k] == 'd') stAsk("/PALM/Dict", "/PALM/Dict/req", line);
      stSure = -1; stAgain = TimGetSeconds() + 4;
    } else stSure = k;
  }
  else if (id == B_STMORE) stTop = stTop + stRows() < stN ? stTop + stRows() : 0;
  else return false;
  return true;
}
static void goBack(void) {   // Done, the Esc key, a swipe to the right and a tap on the title all come here
  if (directPage && page == directPage) { closing = true; return; }
  if (page == 16) { if (fromDock) closing = true; else { openPage(4); draw(); } return; }
  if (page == 1 && callerCr) { goCaller(); return; }
  if (page == 23 && callerCr) { goCaller(); return; }
  if (page == 24) { openPage(stFrom); load(); draw(); return; }
  if (page == 2) { audio("bt done"); openPage(1); }
  else if (page == 17) openPage(1);
  else if (page == 18) openPage(13);
  else if (page == 23 && !callerCr) openPage(25);
  else if (page == 30) openPage(12);
  else if (page == 19) openPage(18);
  else if (page == 20) openPage(15);
  else if (page == 21 || page == 22) openPage(20);
  else if (grpFrom && (page == 0 || (page >= 10 && page <= 15))) { UInt8 p = grpFrom; grpFrom = 0; lookFrom = 0; openPage(p); }
  else if (page == 4) { EventType q; MemSet(&q, sizeof(q), 0); q.eType = appStopEvent; EvtAddEventToQueue(&q); return; }
  else openPage(page == 0 || page == 16 ? 4 : page == 8 ? 7 : page == 6 ? 5 : page == 5 ? 15 : page >= 10 ? 4 : page == 4 ? 0 : (page == 1 || page == 3 || page == 7 || page == 33) ? ret : 0);   // the dock pages sit under Settings
  load(); draw(); return;
}
static void tap(Coord x, Coord yy) {
  KButton *b = kHit(x, yy);
  char line[40];
  if (yy < KTITLE && !b && !ddFor && page != 4 && page != 16 && page != 31 && page != 32) { goBack(); return; }   // a tap on the title bar goes back, like Done
  if (ddFor) {   // the list is open: an entry, or anywhere else to close it
    if (b && b->id == B_DD + 30) { if (ddPage) ddPage--; }
    else if (b && b->id == B_DD + 31) ddPage++;
    else if (b && b->id >= B_DD && b->id < B_DD + 20) takeMenu(b->id - B_DD);
    else ddFor = 0;
    draw(); return; }
  if (!b) return;
  if (mapsTap(b->id)) { draw(); return; }
  if (storageTap(b->id)) { draw(); return; }
  if (page == 16 && b->id >= 1200 && b->id < 1230) { quickTap(b->id, x); draw(); return; }
  if (page == 33 && b->id >= 1230 && b->id <= 1239) { airTap(b->id); draw(); return; }
  if (page == 16 && b->id == B_BACK + 2000) { fromDock = false; openPage(4); draw(); return; }
  if (b->id == B_VIEW || isMenu(b->id)) { openMenu(b->id, b->r.topLeft.y); draw(); return; }
  if (b->id >= 300 && b->id < 300 + MAXD) { StrPrintF(line, "bt connect %s", paired[b->id - 300].mac); audio(line); draw(); return; }
  if (b->id >= 400 && b->id < 400 + MAXD) { StrPrintF(line, "bt disconnect %s", paired[b->id - 400].mac); audio(line); btConn[0] = 0; draw(); return; }
  if (b->id >= 500 && b->id < 500 + MAXD) {
    if (kCustomAlert(ForgetAlert, paired[b->id - 500].name, NULL, NULL) == 0) { StrPrintF(line, "bt forget %s", paired[b->id - 500].mac); audio(line); }
    draw(); return; }
  if (b->id >= 600 && b->id < 600 + MAXD) { StrPrintF(line, "bt pair %s", found[b->id - 600].mac); audio(line); draw(); return; }
  if (b->id >= 1300 && b->id < 1300 + MAXK) {
    Kbd *d = &kbFound[b->id - 1300];
    char pl[72];
    StrPrintF(pl, "pair %s %s %s", d->mac, d->proto, d->name); kbSend(pl); return; }
  if (b->id >= 1340 && b->id < 1340 + MAXK) { StrPrintF(line, "connect %s", kbPaired[b->id - 1340].mac); kbSend(line); kbPaired[b->id - 1340].st = 2; kbMsg[0] = 0; draw(); return; }   // said at once; kbt's own word follows
  if (b->id >= 1360 && b->id < 1360 + MAXK) { StrPrintF(line, "disconnect %s", kbPaired[b->id - 1360].mac); kbSend(line); kbPaired[b->id - 1360].st = 6; draw(); return; }
  if (b->id >= 1320 && b->id < 1320 + MAXK) {
    if (kCustomAlert(ForgetAlert, kbPaired[b->id - 1320].name, NULL, NULL) == 0) { StrPrintF(line, "remove %s", kbPaired[b->id - 1320].mac); kbSend(line); }
    draw(); return; }
  if (b->id >= 700 && b->id < 705) { evOn[b->id - 700] = !evOn[b->id - 700]; saveSounds(); draw(); return; }
  if (b->id >= 710 && b->id < 715) { StrPrintF(line, "sound %s", evSound[b->id - 710]); audio(line); return; }
  if ((b->id >= B_DARK && b->id <= B_SETUP) || b->id == B_IDLE || b->id == B_PMODE || b->id == B_ART || b->id == B_QHOUR || b->id == B_BOLD || b->id == B_KEYFX || b->id == B_KBCLOSED || b->id == B_SHARPKBD || b->id == B_WIDTH || b->id == B_HAND || b->id == B_START || b->id == B_ICONS) { setting(b->id); return; }
  if (b->id >= 800 && b->id < 804) { slot = b->id - 800; atop = 0; openPage(6); draw(); return; }
  if (b->id == B_WRESTART) { writeText("/PALM/Wifi", "/PALM/Wifi/restart", "1\n"); return; }
  if (b->id == B_WIFI) { ret = page >= 10 ? page : 4; openPage(7); draw(); return; }
  if (b->id == B_RESTART) {   // no passphrase is asked; a downloaded update is installed on the way
    if (!restartSure) { restartSure = true; draw(); return; }
    closePalm(true);   // the update path: run.sh starts Palm OS again, also one that has been running since before this button
    return;
  }
  restartSure = false;   // any other tap
  if (b->id == B_RESET) { rAll = false; openPage(30); draw(); return; }
  if (b->id == B_RKEEP || b->id == B_RDEL) { rAll = b->id == B_RDEL; draw(); return; }
  if (b->id == B_RCANCEL) { openPage(12); draw(); return; }
  if (b->id == B_RDONE) { VFSFileDelete(vol, "/PALM/Reset/done"); { EventType stop; MemSet(&stop, sizeof(stop), 0); stop.eType = appStopEvent; EvtAddEventToQueue(&stop); } return; }   // back to Home, which goes on with the wizard
  if (b->id == B_REXIT) { VFSFileDelete(vol, "/PALM/Reset/done"); closePalm(false); return; }
  if (b->id == B_RNEXT) { rN = 0; rWord[0] = 0; openPage(31); draw(); return; }
  if (b->id == B_RGO) {
    if (rN == 5 && !StrCompare(rWord, "RESET")) { writeText("/PALM/Kindle", "/PALM/Kindle/launch", rAll ? "reset-all" : "reset"); closePalm(false); }
    return; }
  if (b->id == B_SHARE) { openPage(8); draw(); return; }
  if (b->id == B_SSTART) {
    char *sp = readAll("/PALM/Share/status"); char st[16];
    keyValue(sp ? sp : "", "state", st, sizeof(st)); if (sp) MemPtrFree(sp);
    if (!StrCompare(st, "running") || !StrCompare(st, "starting")) shareSend("stop", "now"); else shareSend("start", shareArg[shareFreq]);
    draw(); return; }
  if (b->id == B_SBAND) {
    char *sp = readAll("/PALM/Share/status"); char st[16];
    keyValue(sp ? sp : "", "state", st, sizeof(st)); if (sp) MemPtrFree(sp);
    shareFreq = (shareFreq + 1) % 3;
    if (!StrCompare(st, "running")) shareSend("band", shareArg[shareFreq]);
    draw(); return; }
  if (b->id >= 1100 && b->id < 1100 + MAXW) { wifiForget(wtop + b->id - 1100); draw(); return; }
  if (b->id >= 1000 && b->id < 1000 + MAXW) { wifiConnect(wtop + b->id - 1000); draw(); return; }
  if (b->id >= B_WDON && b->id < B_WDON + 300 && page == 20) {   // a widget: switch, up, down
    UInt16 i = (UInt16)(b->id % 100), k = (UInt16)((b->id - B_WDON) / 100);
    if (i < WDN) {
      if (k == 0) wdOn[i] = !wdOn[i];
      else { UInt16 j = k == 1 ? i - 1 : i + 1; if ((k == 1 && i > 0) || (k == 2 && i + 1 < WDN)) { UInt8 t = wdOrder[i]; Boolean o = wdOn[i]; wdOrder[i] = wdOrder[j]; wdOn[i] = wdOn[j]; wdOrder[j] = t; wdOn[j] = o; } }
      wdSave(); draw();
    }
    return;
  }
  if (b->id >= B_WDSTY && b->id < B_WDSTY + WDN && page == 20) { wdStyOf = wdOrder[b->id - B_WDSTY]; if (wdStyOf == 0) { lcLoad(); openPage(22); } else openPage(21); draw(); return; }   // a widget's Style button; the clock's has the looks of both screens
  if (b->id >= B_WDPICK && b->id < B_WDPICK + 4 && page == 21) { wdSty[wdStyOf] = (UInt8)(b->id - B_WDPICK); wdSave(); openPage(20); draw(); return; }
  if (b->id >= B_WDLK && b->id < B_WDLK + LCN && page == 22) { lcSel = (UInt8)(b->id - B_WDLK); writeText("/PALM/Widgets", "/PALM/Widgets/lockclock", lcId[lcSel]);
    wdSty[0] = !StrCompare(lcId[lcSel], "words") ? 1 : !StrCompare(lcId[lcSel], "part") ? 2 : 0; wdSave();   // the session screen says the time the same way, where it can
    openPage(20); draw(); return; }
  if (b->id >= B_CASTTO && b->id < B_CASTTO + NCAST) {   // a Chromecast: show this screen there
    if (b->id - B_CASTTO < ncast) { char line[32]; StrPrintF(line, "cast show %s", castAddr[b->id - B_CASTTO]); scSend(line); }
    return;
  }
  if (b->id == B_MORE) { lookFrom = lookFrom ? 0 : (UInt8)lookFit; draw(); return; }
  if (((page >= 10 && page <= 15) || page == 25) && (b->id == B_PREV || b->id == B_NEXT)) {   // a group's two parts
    lookFrom = b->id == B_NEXT ? lookFrom + lookFit : 0; draw(); return; }
  if (page == 7 && (b->id == B_PREV || b->id == B_NEXT)) {
    wtop = b->id == B_NEXT ? wtop + wrows : wtop > wrows ? wtop - wrows : 0; draw(); return; }
  if (b->id >= 900 && b->id < 900 + AROWS) { dockChoose(apps[atop + b->id - 900].creator); openPage(5); draw(); return; }
  switch (b->id) {
    case B_BT: ret = page >= 10 ? page : 4; openPage(1); draw(); break;
    case B_SOUNDS: ret = page >= 10 ? page : 4; openPage(3); draw(); break;
    case B_SET: openPage(4); draw(); break;
    case B_NEWS: openPage(9); draw(); break;
    case B_G1: case B_G2: case B_G3: case B_G4: case B_G5: case B_G6: case B_G7: case B_G8:
      grpFrom = page >= 10 && page != 16 ? page : 0;   // from a group page it is a shortcut
      lookFrom = 0;
      openPage(b->id == B_G1 ? 10 : b->id == B_G2 ? 11 : b->id == B_G3 ? 12 : b->id == B_G4 ? 13 : b->id == B_G5 ? 14 : b->id == B_G6 ? 0 : b->id == B_G7 ? 15 : 25);
      draw(); break;
    case B_QUICK: openPage(16); draw(); break;
    case B_SYS: openPage(0); draw(); break;
    case B_BACK:
      goBack(); break;
    case B_STANDARD: kDockSet(kDockDefault); kDockWrite(vol, kDockDefault); draw(); break;
    case B_PREV: atop = atop > AROWS ? atop - AROWS : 0; draw(); break;
    case B_NEXT: atop += AROWS; draw(); break;
    case B_ADD: openPage(2); draw(); break;
    case B_KBPAGE: openPage(17); draw(); break;
    case B_SCREEN: openPage(18); draw(); break;
    case B_WIDGETS: wdLoad(); openPage(20); draw(); break;
    case B_MAPS: ret = 25; openPage(23); mpEnter(); draw(); break;
    case B_STORAGE: stFrom = page; openPage(24); stScan(); draw(); break;
    case B_WDEVERY: wdEvery = wdEvery == 0 ? 5 : wdEvery == 5 ? 15 : wdEvery == 15 ? 60 : 0; wdSave(); draw(); break;
    case B_CAST: scSend("cast find"); openPage(19); draw(); break;
    case B_CASTFIND: scSend("cast find"); break;
    case B_SCKEEP: writeText("/PALM/Screen", "/PALM/Screen/request", fileThere("/PALM/Screen/keep") ? "keep off" : "keep on"); SysTaskDelay(SysTicksPerSecond()); draw(); break;
    case B_TVPANEL: if (fileThere("/PALM/Screen/tvpanel")) VFSFileDelete(vol, "/PALM/Screen/tvpanel"); else writeText("/PALM/Screen", "/PALM/Screen/tvpanel", "1"); kToggleSet(b, fileThere("/PALM/Screen/tvpanel")); break;
    case B_SCPOWER: if (!scWait) { scWait = true; writeText("/PALM/Screen", "/PALM/Screen/request", scOn ? "off" : "on"); draw(); } break;
    case B_SCCONTROL: writeText("/PALM/Screen", "/PALM/Screen/request", scControl ? "control off" : "control on"); break;
    case B_SCDISP: { Boolean dark = (scDarkSoon && TimGetTicks() - scSoonAt < 3 * SysTicksPerSecond()) || scDark(); scDarkSoon = !dark; scSoonAt = TimGetTicks(); writeText("/PALM/Screen", "/PALM/Screen/request", dark ? "display on" : "display off"); break; }
    case B_KBPOWER: kbSend(kbOn ? "off" : "on"); break;
    case B_PODS: openPods(); break;
    case B_KBSCAN: if (kbOne && page == 1) { openPage(2); draw(); } else if (kbOne) { kbSearch(); draw(); } else kbSend("scan"); break;
    case B_SCANAGAIN: audio("bt scan"); break;
    case B_BTON: audio(btOn == 0 ? "bt on" : "bt off"); btOn = btOn == 0; draw(); break;
    case B_PAIROK: audio("bt confirm"); btPin[0] = 0; openPage(1); draw(); break;
    case B_PAIRNO: audio("bt cancel"); btPin[0] = 0; draw(); break;
    case B_QUIET: quiet = !quiet; saveSounds(); kToggleSet(b, quiet); break;
    case B_SSH:
      if (!StrNCompare(ssh, "on ", 3)) { if (kAlert(SshOffAlert) == 0) { request("sshoff"); StrCopy(ssh, "..."); } }
      else if (kAlert(SshOnAlert) == 0) { request("sshon"); StrCopy(ssh, "..."); }
      sig[0] = 0; draw(); break;
    case B_UPDATE:
      if (!StrNCompare(state, "ready ", 6)) { askRestart(); return; }
      if (!StrNCompare(state, "available ", 10)) {   // the page of what is new opens and the package loads meanwhile; Install is the second tap
        request("install"); StrCopy(state, "downloading 0");
        if (nnotes) { sig[0] = 0; openPage(9); draw(); break; }
      }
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

// Home's update card leaves PALM/Update/open: the page of what is new, and for an update that is only available the load starts here
static void fromHome(void) {
  char v[8];
  firstLine("/PALM/Update/open", v, sizeof(v));
  if (!v[0]) return;
  VFSFileDelete(vol, "/PALM/Update/open");
  if (!StrNCompare(state, "available ", 10)) { request("install"); StrCopy(state, "downloading 0"); }
  if (nnotes && (!StrNCompare(state, "downloading ", 12) || !StrNCompare(state, "ready ", 6))) { sig[0] = 0; openPage(9); }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  request("info");
  load();
  qvol = -1;
  closing = false;
  fromDock = fileThere("/PALM/quick");
  if (fromDock) {   // the card's gear buttons and "Settings" name a page here; Done there goes straight back to the app
    char where[8];
    firstLine("/PALM/quick", where, sizeof(where));
    VFSFileDelete(vol, "/PALM/quick");
    directPage = where[0] == 'w' ? 7 : where[0] == 'b' ? 1 : where[0] == 's' ? 4 : where[0] == 'a' ? 33 : 0;
    openPage(directPage ? directPage : 16);
  }
  else if (fileThere("/PALM/Reset/done")) openPage(32);
  else if (fileThere("/PALM/mapsopen")) {   // a link from an app (Departures): the Maps page, and Done goes back to it
    char c[8];
    firstLine("/PALM/mapsopen", c, sizeof(c));
    VFSFileDelete(vol, "/PALM/mapsopen");
    callerCr = StrLen(c) >= 4 ? ((UInt32)(UInt8)c[0] << 24) | ((UInt32)(UInt8)c[1] << 16) | ((UInt32)(UInt8)c[2] << 8) | (UInt8)c[3] : 0;
    ret = 4; openPage(23); mpEnter();
  }
  else if (fileThere("/PALM/bluetooth")) {   // a link from an app (Listen): the Bluetooth page, and Done goes back to it
    char c[8];
    firstLine("/PALM/bluetooth", c, sizeof(c));
    VFSFileDelete(vol, "/PALM/bluetooth");
    callerCr = StrLen(c) >= 4 ? ((UInt32)(UInt8)c[0] << 24) | ((UInt32)(UInt8)c[1] << 16) | ((UInt32)(UInt8)c[2] << 8) | (UInt8)c[3] : 0;
    ret = 4; openPage(1);
  }
  else { openPage(4); fromHome(); }
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (page || !StrNCompare(state, "downloading", 11) || !StrCompare(state, "checking") || !StrCompare(ssh, "...") ? 2 : 5) * SysTicksPerSecond());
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
      if (page == 7 && wifiChanged()) draw();
      if (page == 8 && shareChanged()) draw();
      if ((page == 17 || page == 1) && kbLoad()) draw();
      if (page == 2 && kbOne) {   // what is found must appear, and the search must be seen to run
        Boolean changed = kbLoad(), tick = kbSearching() && TimGetSeconds() >= kbDrawn + 2;
        if (changed || tick || (kbDrawn && !kbSearching())) { kbDrawn = kbSearching() ? TimGetSeconds() : 0; draw(); }
      }
      if ((page == 18 || page == 13) && scLoad()) draw();
      if (page == 19 && castLoad()) draw();
      if (page == 23 && mpPoll()) draw();
      if (page == 33 && airChanged()) draw();
      if (page == 24 && stAgain && TimGetSeconds() >= stAgain) { stAgain = 0; stScan(); draw(); }
      if (page == 16 && qInfo) { qInfo--; request("info"); }   // the radio after a tap on Wi-Fi or Flight mode
      if (page != 7 && page != 8 && page != 17 && page != 18 && page != 19 && page != 23 && page != 24 && load()) {
        draw();
        // the download just finished while this screen is open: offer the restart once
        if (!StrNCompare(state, "ready ", 6) && !askedRestart && page != 9) askRestart();   // on the page of what is new the Install button is there
      }
      continue;
    }
    if (e.eType == penDownEvent) {
      // a swipe to the right on bare screen goes back, like Done (not on the main page, where it would close, nor while a word is typed)
      if (page != 4 && page != 16 && page != 31 && page != 32 && e.screenY >= KTITLE && !kHit(e.screenX, e.screenY) && kSwipe(e.screenX, e.screenY) < 0) { goBack(); continue; }
      tap(e.screenX, e.screenY); continue;
    }
    if (e.eType == keyDownEvent && e.data.keyDown.chr == 0x1F81 && !(e.data.keyDown.modifiers & commandKeyMask) && page != 31 && page != 32 && !kMenuOpen()) { goBack(); continue; }   // Esc
    if (e.eType == penUpEvent && closing) { quickClose(); continue; }
    if (e.eType == keyDownEvent && e.data.keyDown.chr == vchrHard6 && (e.data.keyDown.modifiers & commandKeyMask)) {
      if (page == 16 && fromDock) quickClose();   // the adjust icon again closes it
      else { openPage(page == 16 ? 4 : 16); draw(); }
      continue;
    }
    if (page == 31 && e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {   // the word is typed on the system keyboard, drawn here
      WChar c = e.data.keyDown.chr;
      if (c == chrBackspace) { if (rN) rWord[--rN] = 0; draw(); }
      else if (c >= 'a' && c <= 'z') { if (rN < 6) { rWord[rN++] = c - 32; rWord[rN] = 0; } draw(); }
      else if (c >= 'A' && c <= 'Z') { if (rN < 6) { rWord[rN++] = c; rWord[rN] = 0; } draw(); }
      continue;
    }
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
  VFSFileDelete(vol, "/PALM/Audio/active");
  VFSFileDelete(vol, "/PALM/BtState/active");
  VFSFileDelete(vol, "/PALM/Share/active");
  VFSFileDelete(vol, "/PALM/Wifi/active");
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
