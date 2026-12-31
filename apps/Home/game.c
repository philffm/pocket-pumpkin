// Home: classic Palm-style launcher for PumpkinOS on Kindle.
// Time in the title tab, a category picker (All / Apps / Games / Nextcloud), a 4-column icon grid with paging.
// The dock is the Palm hard-button row in the Graffiti strip (Calendar, Contacts, To Do, Memos).
#include "resource.h"
#include "common.h"
#include <VFSMgr.h>
#include "sections.h"
#include "DateDB.h"
#include "pin.h"
#include "../ncpush.h"
#include "iconsets.h"
#include "shapeicon.h"
#include "../depline.h"
#include "../dock.h"
#include "../nowline.h"
#define KUI_NO_FOCUS   // Home moves through its icons itself
#include "../kui.h"
#include "../wxquote.h"
#include "../agenda.h"

#define CREATOR   'Khom'
#define MAX_APPS  128   // Palm programs and Kindle programs; what does not fit is left out (there were more than 64)
#define NCAT      5
#define NDOCK     4

typedef struct { UInt8 cat; UInt8 page; } State;
static State s;

typedef struct { LocalID dbID; UInt32 creator; char name[32]; UInt8 cat; char kind[12]; } App;   // dbID 0: a Kindle program
static App apps[MAX_APPS];
static UInt16 napps;
static UInt16 shown[MAX_APPS], nshown;

static char *catName[NCAT] = { "All", "Apps", "Games", "Sync", "Kindle" };
static const UInt32 games[] = { 'F4Rw', 'LtOt', 'T48k', 'mine', 'SGTp', 'Vexd', 'FfmW', 'SnrG', 0 };
static const UInt32 cloud[] = { 'date', 'addr', 'todo', 'memo', 'NCdk', 'NCsy', 0 };

static char title[16];
static Coord gridY, cellW, cellH = 38, rows, dockY;
// a real keyboard: Tab and the arrows walk the icons, Return opens. -1: no frame (a tap takes it away)
static Int16 focus = -1;
static Boolean nowOnHome;   // the footer shows what plays (audio.sh, for Listen)
static Int16 lastMinute = -1;

static Boolean inList(const UInt32 *l, UInt32 c) {
  for (; *l; l++) if (*l == c) return true;
  return false;
}

static void forgetIcons(void);
static void scanApps(void) {
  DmSearchStateType st;
  UInt16 card, attr;
  LocalID id;
  UInt32 type, creator;
  Boolean first = true;
  DmOpenRef ref;
  MemHandle h;
  char *p;
  forgetIcons();
  napps = 0;
  while (napps < MAX_APPS && DmGetNextDatabaseByTypeCreator(first, &st, sysFileTApplication, 0, false, &card, &id) == errNone) {
    first = false;
    if (DmDatabaseInfo(card, id, apps[napps].name, &attr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &type, &creator) != errNone) continue;
    if ((attr & dmHdrAttrHidden) || creator == CREATOR || creator == sysFileCLauncher || creator == 'Klck') continue;
    apps[napps].dbID = id;
    apps[napps].creator = creator;
    if ((ref = DmOpenDatabase(card, id, dmModeReadOnly)) != NULL) {
      if ((h = DmGet1Resource(ainRsc, 1000)) != NULL) {
        if ((p = MemHandleLock(h)) != NULL) { StrNCopy(apps[napps].name, p, 31); apps[napps].name[31] = 0; MemHandleUnlock(h); }
        DmReleaseResource(h);
      }
      DmCloseDatabase(ref);
    }
    if (creator == 'NCsy') StrCopy(apps[napps].name, "Sync");   // the database keeps its name Nextcloud (other apps look it up); the launcher says Sync
    apps[napps].cat = inList(games, creator) ? 2 : inList(cloud, creator) ? 3 : 1;
    napps++;
  }
  // Kindle programs found by run.sh (PALM/Kindle/programs: "Name|kind" lines): KOReader, KUAL, the Kindle home
  { UInt16 vol;
    UInt32 it = vfsIteratorStart, got = 0;
    FileRef f;
    char buf[512], *l, *e, *bar;
    if (VFSVolumeEnumerate(&vol, &it) == errNone && VFSFileOpen(vol, "/PALM/Kindle/programs", vfsModeRead, &f) == errNone) {
      VFSFileRead(f, sizeof(buf) - 1, buf, &got);
      VFSFileClose(f);
      buf[got] = 0;
      for (l = buf; *l && napps < MAX_APPS; l = e) {
        for (e = l; *e && *e != '\n'; e++) ;
        if (*e) *e++ = 0;
        for (bar = l; *bar && *bar != '|'; bar++) ;
        if (!*bar || bar == l) continue;
        *bar = 0;
        MemSet(&apps[napps], sizeof(App), 0);
        StrNCopy(apps[napps].name, l, 31);
        StrNCopy(apps[napps].kind, bar + 1, 11);
        apps[napps].cat = 4;
        napps++;
      }
    }
  }
  // sort by name
  { UInt16 i, j; App t;
    for (i = 1; i < napps; i++) for (j = i; j > 0 && StrCaselessCompare(apps[j - 1].name, apps[j].name) > 0; j--) { t = apps[j]; apps[j] = apps[j - 1]; apps[j - 1] = t; } }
}

static Boolean allApps;              // the grid opened from another start screen
static void filter(void) {
  UInt16 i;
  nshown = 0;
  UInt16 cat = allApps ? 0 : s.cat;
  for (i = 0; i < napps; i++) if (cat == 0 || apps[i].cat == cat) shown[nshown++] = i;
}

// Kindle programs have no Palm icon: a small drawing, 22 high like the others
static void kindleIcon(const char *kind, Coord cx, Coord y) {
  RectangleType r;
  Coord x = cx - 11, k;
  if (StrCompare(kind, "koreader") == 0) {          // an open book
    WinDrawLine(x, y + 4, x + 10, y + 6);   WinDrawLine(x + 10, y + 6, x + 21, y + 4);
    WinDrawLine(x, y + 4, x, y + 18);       WinDrawLine(x + 21, y + 4, x + 21, y + 18);
    WinDrawLine(x, y + 18, x + 10, y + 20); WinDrawLine(x + 10, y + 20, x + 21, y + 18);
    WinDrawLine(x + 10, y + 6, x + 10, y + 20);
    for (k = 0; k < 3; k++) { WinDrawLine(x + 3, y + 9 + 3 * k, x + 7, y + 10 + 3 * k); WinDrawLine(x + 13, y + 10 + 3 * k, x + 18, y + 9 + 3 * k); }
  } else if (StrCompare(kind, "kual") == 0) {       // a menu list
    RctSetRectangle(&r, x, y + 2, 22, 19); WinDrawRectangleFrame(roundFrame, &r);
    for (k = 0; k < 4; k++) { RctSetRectangle(&r, x + 4, y + 5 + 4 * k, 2, 2); WinDrawRectangle(&r, 0); WinDrawLine(x + 8, y + 5 + 4 * k, x + 17, y + 5 + 4 * k); }
  } else if (StrCompare(kind, "mac") == 0) {        // a compact Mac: screen, disk slot, foot
    RctSetRectangle(&r, x + 3, y + 1, 16, 18); WinDrawRectangleFrame(roundFrame, &r);
    RctSetRectangle(&r, x + 6, y + 4, 10, 8); WinDrawRectangleFrame(simpleFrame, &r);
    WinDrawLine(x + 11, y + 15, x + 16, y + 15);
    RctSetRectangle(&r, x + 5, y + 20, 12, 2); WinDrawRectangle(&r, 0);
  } else if (StrCompare(kind, "gameboy") == 0) {    // a handheld: screen, cross and two buttons
    RctSetRectangle(&r, x + 4, y + 1, 14, 21); WinDrawRectangleFrame(roundFrame, &r);
    RctSetRectangle(&r, x + 7, y + 4, 8, 7); WinDrawRectangleFrame(simpleFrame, &r);
    WinDrawLine(x + 6, y + 16, x + 10, y + 16); WinDrawLine(x + 8, y + 14, x + 8, y + 18);
    RctSetRectangle(&r, x + 13, y + 14, 2, 2); WinDrawRectangle(&r, 0);
    RctSetRectangle(&r, x + 15, y + 17, 2, 2); WinDrawRectangle(&r, 0);
  } else {                                          // the Kindle: a reader with a screen
    RctSetRectangle(&r, x + 3, y + 1, 16, 21); WinDrawRectangleFrame(roundFrame, &r);
    RctSetRectangle(&r, x + 6, y + 4, 10, 12); WinDrawRectangleFrame(simpleFrame, &r);
    WinDrawLine(x + 9, y + 19, x + 13, y + 19);
  }
}

static void kindleLaunch(UInt16 i) {   // run.sh starts the program once Palm OS has closed
  UInt16 vol;
  UInt32 it = vfsIteratorStart, n;
  FileRef f;
  EventType stop;
  if (FrmCustomAlert(KindleAlert, apps[i].name, "", "") != 0) return;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  VFSFileDelete(vol, "/PALM/Kindle/launch");
  VFSFileCreate(vol, "/PALM/Kindle/launch");
  if (VFSFileOpen(vol, "/PALM/Kindle/launch", vfsModeWrite, &f) != errNone) return;
  VFSFileWrite(f, StrLen(apps[i].kind), apps[i].kind, &n);
  VFSFileClose(f);
  MemSet(&stop, sizeof(stop), 0);
  stop.eType = appStopEvent;   // Home returning ends PumpkinOS
  EvtAddEventToQueue(&stop);
}

// An icon is read from its application's database once and kept (a copy in memory): opening the database again
// for every icon, on every draw, was most of what turning a page of icons cost. scanApps forgets them.
static UInt8 iconSet;   // 0 the apps' own icons, 1 line, 2 tile, 3 two-tone
static MemPtr iconBmp[MAX_APPS];
static UInt8 iconTried[MAX_APPS];
static UInt8 *iconShape[MAX_APPS];   // a drawn icon (tISH) rendered in the current style, 44 x 44, 2 bits
static void forgetIcons(void) {
  UInt16 k;
  for (k = 0; k < MAX_APPS; k++) { if (iconBmp[k]) MemPtrFree(iconBmp[k]); iconBmp[k] = NULL; if (iconShape[k]) MemPtrFree(iconShape[k]); iconShape[k] = NULL; iconTried[k] = 0; }
}
static void loadIcon(UInt16 i) {
  DmOpenRef ref;
  MemHandle h;
  BitmapType *bmp;
  iconTried[i] = 1;
  if ((ref = DmOpenDatabase(0, apps[i].dbID, dmModeReadOnly)) == NULL) return;
  if ((h = DmGet1Resource('tISH', 1000)) != NULL) {   // a drawn icon: in every style, classic shows its line drawing
    char *text = MemHandleLock(h);
    UInt8 *hi = MemPtrNew((UInt32)SH_HI * SH_HI);
    if (text && hi && (iconShape[i] = MemPtrNew(SH_BITS)) != NULL && !shapeIcon(text, MemHandleSize(h), iconSet, hi, iconShape[i])) {
      MemPtrFree(iconShape[i]); iconShape[i] = NULL;
    }
    if (hi) MemPtrFree(hi);
    if (text) MemHandleUnlock(h);
    DmReleaseResource(h);
  }
  if (!iconShape[i] && (h = DmGet1Resource(iconType, 1000)) != NULL) {
    if ((bmp = MemHandleLock(h)) != NULL) {
      UInt16 n = BmpSize(bmp);
      if (n > 0 && n < 20000 && (iconBmp[i] = MemPtrNew(n)) != NULL) MemMove(iconBmp[i], bmp, n);
      MemHandleUnlock(h);
    }
    DmReleaseResource(h);
  }
  DmCloseDatabase(ref);
}

// The icon style (System > Settings > Display): PALM/iconset says line, tile or two (anything else: the icons of the apps).
static Boolean readLine(const char *path, char *buf, UInt16 max);
static void readIconSet(void) {
  char w[12];
  iconSet = 0;
  if (!readLine("/PALM/iconset", w, sizeof(w))) return;
  if (!StrCompare(w, "line")) iconSet = 1; else if (!StrCompare(w, "tile")) iconSet = 2; else if (!StrCompare(w, "two")) iconSet = 3;
}
static Int16 glyphOf(UInt32 creator) {
  Int16 g;
  for (g = 0; g < ISET_N; g++) if (isetInfo[g].creator[0] == creator || isetInfo[g].creator[1] == creator) return g;
  return -1;
}
// 44 x 44 device pixels (the double of the 22 high icons), drawn as runs of one color
static void drawGlyph(const unsigned char *d, Coord cx, Coord y) {
  static const UInt8 gray[4] = { 255, 205, 110, 0 };
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
  RGBColorType c, old;
  RectangleType r;
  Coord px, py, x0 = cx * 2 - ISET_SIZE / 2, yy = y * 2;
  UInt8 lv, run;
  for (py = 0; py < ISET_SIZE; py++) {
    for (px = 0; px < ISET_SIZE; px += run) {
      lv = (d[(py * ISET_SIZE + px) >> 2] >> (6 - 2 * (px & 3))) & 3;
      for (run = 1; px + run < ISET_SIZE && ((d[(py * ISET_SIZE + px + run) >> 2] >> (6 - 2 * ((px + run) & 3))) & 3) == lv; run++) ;
      if (lv == 0) continue;
      c.index = 0; c.r = c.g = c.b = gray[lv];
      WinSetForeColorRGB(&c, &old);
      RctSetRectangle(&r, x0 + px, yy + py, run, 1);
      WinDrawRectangle(&r, 0);
      WinSetForeColorRGB(&old, NULL);
    }
  }
  WinSetCoordinateSystem(prev);
}

static void drawAppIcon(UInt16 i, Coord cx, Coord y, Boolean label) {
  Coord bw, bh, w;
  char name[32];
  FontID old;
  Int16 g = apps[i].dbID && iconSet ? glyphOf(apps[i].creator) : -1;
  if (g < 0 && apps[i].dbID && !iconTried[i]) loadIcon(i);
  if (g >= 0) drawGlyph(isetData[iconSet - 1][g], cx, y);
  else if (apps[i].dbID == 0) kindleIcon(apps[i].kind, cx, y);
  else {
    if (iconShape[i]) drawGlyph(iconShape[i], cx, y);
    else if (iconBmp[i]) {
      BmpGetDimensions((BitmapType *)iconBmp[i], &bw, &bh, NULL);
      WinDrawBitmap((BitmapType *)iconBmp[i], cx - bw / 2, y + (22 - bh) / 2);
    }
  }
  if (!label) return;
  StrCopy(name, apps[i].name);
  old = FntSetFont(stdFont);
  w = cellW - 2;
  if (FntCharsWidth(name, StrLen(name)) > w) {
    UInt16 n = StrLen(name);
    while (n > 1 && FntCharsWidth(name, n) + FntCharsWidth("...", 3) > w) n--;
    StrCopy(name + n, "...");
  }
  WinDrawChars(name, StrLen(name), cx - FntCharsWidth(name, StrLen(name)) / 2, y + 24);
  FntSetFont(old);
}

static Int16 findCreator(UInt32 c) {
  UInt16 i;
  for (i = 0; i < napps; i++) if (apps[i].creator == c) return i;
  return -1;
}

static void drawBattery(void);
static void drawNetIcon(void);
static Boolean readLine(const char *path, char *buf, UInt16 max);
static void writeLine(const char *dir, const char *path, const char *text);
static void launchCreator(UInt32 creator);
static Boolean haveApp(UInt32 creator);

// Software update (the System app; shelf.sh checks): a card above the page bar while one is available,
// downloading or ready. PALM/Update/state: "available 0.29", "downloading 45", "ready 0.29", ...
static char updState[32];
static Coord cardY = -1;
static char meshN[8];            // PALM/Mesh/unread: new messages while Mesh was closed (meshd, with "Stay connected")
static Boolean cardIsMesh;
static Boolean updCard(void) {
  if (!readLine("/PALM/Update/state", updState, sizeof(updState))) updState[0] = 0;
  cardIsMesh = false;
  if (!StrNCompare(updState, "available ", 10) || !StrNCompare(updState, "ready ", 6) || !StrNCompare(updState, "downloading ", 12)) return true;
  if (!readLine("/PALM/Mesh/unread", meshN, sizeof(meshN))) meshN[0] = 0;
  cardIsMesh = meshN[0] && StrAToI(meshN) > 0;
  return cardIsMesh;
}
// System's Restart or Exit to Kindle: it leaves PALM/Update/go and returns here; Home returning ends Palm OS
static void updGo(void) {
  char buf[4];
  UInt16 vol;
  UInt32 it = vfsIteratorStart;
  if (!readLine("/PALM/Update/go", buf, sizeof(buf))) return;
  if (VFSVolumeEnumerate(&vol, &it) == errNone) VFSFileDelete(vol, "/PALM/Update/go");
  { EventType stop; MemSet(&stop, sizeof(stop), 0); stop.eType = appStopEvent; EvtAddEventToQueue(&stop); }
}
static void updTap(void) {
  if (cardIsMesh) { launchCreator(haveApp('Kcht') ? 'Kcht' : 'Kmsh'); return; }
  if (!StrNCompare(updState, "ready ", 6)) {
    if (FrmCustomAlert(UpdateAlert, updState + 6, "", "") == 0) {
      writeLine("/PALM/Kindle", "/PALM/Kindle/launch", "update");
      { EventType stop; MemSet(&stop, sizeof(stop), 0); stop.eType = appStopEvent; EvtAddEventToQueue(&stop); }
    }
    return;
  }
  // System opens the page of what is new; for an available update it starts the download there (Install is the second tap)
  writeLine("/PALM/Update", "/PALM/Update/open", "news");
  launchCreator('Ksys');
  updGo();
}
static void drawUpdCard(Coord y) {   // a rounded box: arrow, text, and a black button on the right
  RectangleType r;
  char t[48];
  const char *btn = cardIsMesh ? "Open" : !StrNCompare(updState, "ready ", 6) ? "Restart" : !StrNCompare(updState, "available ", 10) ? "Details" : NULL;
  Coord bw = btn ? G_TextW(btn, boldFont) + 12 : 0, x = 6;
  RctSetRectangle(&r, 2, y, gW - 4, 19);
  WinEraseRectangle(&r, 0);
  WinDrawRectangleFrame(roundFrame, &r);
  if (cardIsMesh) {   // a speech bubble
    RectangleType b;
    RctSetRectangle(&b, x, y + 3, 10, 8);
    WinDrawRectangleFrame(simpleFrame, &b);
    WinDrawLine(x + 2, y + 11, x + 2, y + 14); WinDrawLine(x + 2, y + 14, x + 5, y + 11);
  } else {
  WinDrawLine(x + 4, y + 4, x + 4, y + 12); WinDrawLine(x + 1, y + 9, x + 4, y + 12); WinDrawLine(x + 7, y + 9, x + 4, y + 12);
  WinDrawLine(x, y + 15, x + 8, y + 15);
  }
  if (cardIsMesh) StrPrintF(t, "Mesh: %s new", meshN);
  else if (!StrNCompare(updState, "available ", 10)) StrPrintF(t, "Update %s", updState + 10);
  else if (!StrNCompare(updState, "ready ", 6)) StrPrintF(t, "Update %s is ready", updState + 6);
  else StrPrintF(t, "Downloading update %s%%", updState + 12);
  G_Text(t, x + 14, y + 4, boldFont, false);
  if (btn) {
    RctSetRectangle(&r, gW - 6 - bw, y + 3, bw, 13);
    WinDrawRectangle(&r, 4);
    G_Text(btn, gW - 6 - bw + 6, y + 3, boldFont, true);
  }
}
static Coord batX0 = -1, batX1 = -1;   // battery in the title bar: tap it for Monitor's Battery page

static void setTitle(void) {
  DateTimeType dt;
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  lastMinute = dt.minute;
  TimeToAscii(dt.hour, dt.minute, (TimeFormatType)PrefGetPreference(prefTimeFormat), title);
  FrmSetTitle(FrmGetActiveForm(), title);
  if (FrmVisible(FrmGetActiveForm())) { drawBattery(); drawNetIcon(); }
}

// Battery level, written by run.sh to /PALM/battery as "<percent> <charging 0|1>" every minute
static Boolean readBattery(Int16 *pct, Boolean *charging) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  char buf[16];
  Int16 v = 0, i = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, "/PALM/battery", vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  while (buf[i] >= '0' && buf[i] <= '9') v = v * 10 + (buf[i++] - '0');
  if (i == 0 || v > 100) return false;
  *pct = v;
  *charging = buf[i] == ' ' && buf[i + 1] == '1';
  return true;
}

// battery in the title bar, left of the category picker: an outlined cell filled to the level, and the percent
static void drawBattery(void) {
  FormType *frm = FrmGetActiveForm();
  RectangleType r, b;
  Int16 pct;
  Boolean charging;
  char txt[8];
  Coord x, w;
  FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, CatTrigger), &r);
  x = r.topLeft.x - 4;
  batX0 = x - 50; batX1 = x;
  RctSetRectangle(&b, x - 50, 0, 50, 12);
  WinEraseRectangle(&b, 0);
  if (!readBattery(&pct, &charging)) return;
  StrPrintF(txt, "%d%%", pct);
  FntSetFont(stdFont);
  w = FntCharsWidth(txt, StrLen(txt));
  x -= w;
  WinDrawChars(txt, StrLen(txt), x, 1);
  x -= 3 + 16;
  RctSetRectangle(&b, x, 3, 14, 7);
  WinDrawRectangleFrame(simpleFrame, &b);
  RctSetRectangle(&b, x + 14, 5, 2, 3);             // nub
  WinDrawRectangle(&b, 0);
  RctSetRectangle(&b, x + 1, 4, (12 * pct + 50) / 100, 5);
  if (b.extent.x > 0) WinDrawRectangle(&b, 0);
  if (charging) {                                    // a small bolt in front of the cell
    WinDrawLine(x - 5, 2, x - 7, 6);
    WinDrawLine(x - 7, 6, x - 4, 6);
    WinDrawLine(x - 4, 6, x - 6, 10);
  }
}

// ------------------------------------------------------------------ the connections: title bar icon, and a modem panel
// run.sh writes /PALM/net: "state online|wifi|off", "signal 0-100", "ssid", "ip", "ping ms|-", "rx", "tx" (bytes),
// "answer ssh phone" (what listens for calls in), "radio 0" in the Kindle's flight mode; audio.sh writes /PALM/Audio/bt: "enabled 0|1", "connected <name>",
// "p|mac|name" per paired device. The icon shows Bluetooth and Wi-Fi together. Tap it for the panel: a small modem
// with three lights and the rest in plain words; there Bluetooth is turned on and off. While it is open, Home
// leaves /PALM/netwatch: run.sh then checks every 2 s.
typedef struct { char state[8], ssid[34], ip[16], ping[8], answer[16]; Int16 sig; UInt32 rx, tx; Boolean flight; } NetInfo;
static NetInfo net;
static Boolean netSwallow = false, netOpen = false;
static Coord netX0 = -1, netX1 = -1;
typedef struct { Boolean on; char name[32], mac[20]; } BtInfo;   // connected: name; mac: the first paired device
static BtInfo bt;
static UInt32 btAsked;      // a Bluetooth button was tapped: "one moment" until the state changes (at most 10 s)
static Boolean btWas, btHad;
static RectangleType btBtn, conBtn, wfBtn;
static UInt32 wfAsked; static Boolean wfWas;   // the Wi-Fi button was tapped: "one moment" until the state changes (at most 10 s)
static UInt32 netRead = 0;
static UInt32 btSoon;       // until then the Bluetooth icon is looked at every second, 0: only with the rest

static UInt32 numOf(const char *p) { UInt32 v = 0; while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0'); return v; }
static Boolean readNet(NetInfo *n) {
  UInt16 vol = pinVol();
  UInt32 got = 0;
  FileRef f;
  char buf[256], *p, *e;
  MemSet(n, sizeof(*n), 0);
  StrCopy(n->state, "off");
  if (vol == 0xffff || VFSFileOpen(vol, "/PALM/net", vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  for (p = buf; *p; p = e) {
    char *v;
    e = StrChr(p, '\n');
    if (e) *e++ = 0; else e = p + StrLen(p);
    v = StrChr(p, ' ');
    if (!v) continue;
    *v++ = 0;
    if (!StrCompare(p, "state")) StrNCopy(n->state, v, sizeof(n->state) - 1);
    else if (!StrCompare(p, "ssid")) StrNCopy(n->ssid, v, sizeof(n->ssid) - 1);
    else if (!StrCompare(p, "ip")) StrNCopy(n->ip, v, sizeof(n->ip) - 1);
    else if (!StrCompare(p, "ping")) StrNCopy(n->ping, v, sizeof(n->ping) - 1);
    else if (!StrCompare(p, "answer")) StrNCopy(n->answer, v, sizeof(n->answer) - 1);
    else if (!StrCompare(p, "signal")) n->sig = (Int16)numOf(v);
    else if (!StrCompare(p, "rx")) n->rx = numOf(v);
    else if (!StrCompare(p, "tx")) n->tx = numOf(v);
    else if (!StrCompare(p, "radio")) n->flight = v[0] == '0';
  }
  return true;
}
static Int16 netBars(const NetInfo *n) { Int16 b = (n->sig + 12) / 25; return StrCompare(n->state, "off") ? (b < 1 ? 1 : b > 4 ? 4 : b) : 0; }

static void readBt(void) {
  UInt16 vol = pinVol();
  UInt32 got = 0;
  FileRef f;
  char buf[400], *p, *e;
  MemSet(&bt, sizeof(bt), 0);
  if (vol == 0xffff || VFSFileOpen(vol, "/PALM/Audio/bt", vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  for (p = buf; *p; p = e) {
    e = StrChr(p, '\n');
    if (e) *e++ = 0; else e = p + StrLen(p);
    if (!StrNCompare(p, "enabled ", 8)) bt.on = p[8] == '1';
    else if (!StrNCompare(p, "connected ", 10)) StrNCopy(bt.name, p + 10, sizeof(bt.name) - 1);
    else if (!StrNCompare(p, "p|", 2) && !bt.mac[0]) {
      char *bar = StrChr(p + 2, '|');
      if (bar && bar - p - 2 < (Int16)sizeof(bt.mac)) StrNCopy(bt.mac, p + 2, bar - p - 2);
    }
  }
}
// [Bluetooth rune: dots beside it when something is connected] [four bars of Wi-Fi: "!" no internet, "x" off]
static void drawNetIcon(void) {
  RectangleType r;
  Coord x, i, bars;
  if (batX0 < 0) return;
  netX1 = batX0 - 2; netX0 = netX1 - 31;
  RctSetRectangle(&r, netX0, 0, 32, 12);
  WinEraseRectangle(&r, 0);
  if (bt.on) {
    x = netX0 + 3;
    WinDrawLine(x, 1, x, 11); WinDrawLine(x, 1, x + 3, 4); WinDrawLine(x + 3, 4, x - 3, 9);
    WinDrawLine(x, 11, x + 3, 8); WinDrawLine(x + 3, 8, x - 3, 3);
    if (bt.name[0]) { RctSetRectangle(&r, x - 3, 5, 2, 2); WinDrawRectangle(&r, 0); RctSetRectangle(&r, x + 4, 5, 2, 2); WinDrawRectangle(&r, 0); }
  }
  bars = netBars(&net);
  x = netX0 + 13;
  for (i = 0; i < 4; i++) {
    Coord h = 3 + i * 2, bx = x + i * 3;
    if (i < bars) { RctSetRectangle(&r, bx, 10 - h, 2, h); WinDrawRectangle(&r, 0); }
    else WinDrawPixel(bx, 9);   // an empty bar: a dot at its foot
  }
  x += 13;
  if (!StrCompare(net.state, "off")) {           // radio off: a small x
    WinDrawLine(x, 3, x + 4, 7); WinDrawLine(x + 4, 3, x, 7);
  } else if (StrCompare(net.state, "online")) {  // Wi-Fi without the internet
    WinDrawLine(x + 2, 1, x + 2, 6); WinDrawPixel(x + 2, 8);
  }
}

static void bytesText(UInt32 b, char *out) {   // "812 KB", "12.4 MB", "1.03 GB"
  if (b < 1024UL * 1024) StrPrintF(out, "%lu KB", (b + 512) / 1024);
  else if (b < 1024UL * 1024 * 1024) { UInt32 t = b / (1024UL * 1024 / 10); StrPrintF(out, "%lu.%lu MB", t / 10, t % 10); }
  else { UInt32 t = b / (1024UL * 1024 * 1024 / 100); StrPrintF(out, "%lu.%02lu GB", t / 100, t % 100); }
}

// a button of the panel
static RectangleType setBtn;   // the panel's way to System
static Boolean setWanted;
static void panelButton(RectangleType *r, const char *label, Coord x, Coord y) {
  Coord w = G_TextW(label, boldFont) + 14;
  RctSetRectangle(r, x, y, w, 13);
  WinDrawRectangleFrame(roundFrame, r);
  G_Text(label, x + 7, y + 1, boldFont, false);
}
static void panelRow(const char *name, const char *value, Coord y) {
  G_Text(name, 14, y, boldFont, false);
  { FontID old = FntSetFont(stdFont); WinDrawTruncChars(value, StrLen(value), 70, y, gW - 82); FntSetFont(old); }
}

// the connections in plain words, under a small modem with three lights
static void drawNetPanel(void) {
  static const char *lbl[3] = { "Wi-Fi", "Internet", "Sound" };
  Boolean lit[3];
  RectangleType r;
  Coord x0 = 8, w = gW - 16, y0 = 18, h = 188, y, i, cell;
  char t[80], a[16], b[16];
  Boolean on = StrCompare(net.state, "off") != 0, online = !StrCompare(net.state, "online");
  lit[0] = on && net.ssid[0]; lit[1] = online; lit[2] = bt.on && bt.name[0];
  RctSetRectangle(&r, x0, y0, w, h);
  WinEraseRectangle(&r, 0);
  WinDrawRectangleFrame(popupFrame, &r);
  RctSetRectangle(&r, x0, y0, w, 13);
  WinDrawRectangle(&r, 0);
  G_Text("Connections", x0 + 4, y0 + 1, boldFont, true);
  G_TextC(online ? "You are online" : on ? (net.ssid[0] ? "Wi-Fi, but no internet" : "Looking for Wi-Fi...") : net.flight ? "Flight mode" : "Wi-Fi is off",
          gW / 2, y0 + 23, largeBoldFont, false);
  // the modem: a flat case with a light for each thing that works
  y = y0 + 34;
  RctSetRectangle(&r, x0 + 8, y, w - 16, 26);
  WinDrawRectangleFrame(popupFrame, &r);
  cell = (w - 16) / 3;
  for (i = 0; i < 3; i++) {
    Coord cx = x0 + 8 + i * cell + cell / 2;
    RctSetRectangle(&r, cx - 9, y + 5, 18, 5);
    if (lit[i]) WinDrawRectangle(&r, 2); else WinDrawRectangleFrame(roundFrame, &r);
    G_TextC(lbl[i], cx, y + 17, stdFont, false);
  }
  y += 32;
  if (on && net.ssid[0]) StrPrintF(t, "%s, %d%%", net.ssid, net.sig); else StrCopy(t, on ? "searching" : net.flight ? "off, flight mode" : "off");
  panelRow("Wi-Fi", t, y); y += 13;
  panelRow("Bluetooth", !bt.on ? "off" : bt.name[0] ? bt.name : "on, nothing connected", y); y += 13;
  bytesText(net.rx, a); bytesText(net.tx, b);
  StrPrintF(t, "%s down, %s up", a, b);
  panelRow("Used", on ? t : "-", y); y += 13;
  StrPrintF(t, "%s%s", net.ip[0] ? net.ip : "-", StrStr(net.answer, "ssh") ? "  (SSH)" : "");
  panelRow("Address", t, y); y += 16;
  RctSetRectangle(&conBtn, 0, 0, 0, 0);
  RctSetRectangle(&wfBtn, 0, 0, 0, 0);
  if (btAsked && (bt.on != btWas || (bt.name[0] != 0) != btHad || TimGetTicks() - btAsked > SysTicksPerSecond() * 10)) btAsked = 0;
  if (wfAsked && (on != wfWas || TimGetTicks() - wfAsked > SysTicksPerSecond() * 10)) wfAsked = 0;
  panelButton(&wfBtn, wfAsked ? "One moment..." : on ? "Wi-Fi off" : "Wi-Fi on", 14, y);
  y += 16;
  panelButton(&btBtn, btAsked ? "One moment..." : bt.on ? "Bluetooth off" : "Bluetooth on", 14, y);
  if (!btAsked && bt.on && !bt.name[0] && bt.mac[0]) panelButton(&conBtn, "Connect", btBtn.topLeft.x + btBtn.extent.x + 6, y);
  G_Text("Tap elsewhere to close", 14, y0 + h - 15, stdFont, false);
  panelButton(&setBtn, "Settings", x0 + w - G_TextW("Settings", boldFont) - 20, y0 + h - 17);
}

// read /PALM/net again; true when what the title bar shows changed (RD/SD: the counters moved)
static Boolean netRefresh(void) {
  Int16 bars = netBars(&net);
  Boolean on = bt.on, has = bt.name[0] != 0, flight = net.flight;
  char st[8];
  StrCopy(st, net.state);
  readNet(&net);
  readBt();
  netRead = TimGetTicks();
  return bars != netBars(&net) || StrCompare(st, net.state) || on != bt.on || has != (bt.name[0] != 0) || flight != net.flight;
}
static void netShow(Boolean open) {
  UInt16 vol = pinVol();
  netOpen = open;
  btAsked = 0; wfAsked = 0;
  if (open) {
    writeLine(NULL, "/PALM/netwatch", "1");
    writeLine("/PALM/Audio", "/PALM/Audio/request", "sound modem modem\nbt refresh");   // the handshake (with headphones), fresh Bluetooth
    netRefresh();
    drawNetPanel();
  } else if (vol != 0xffff) VFSFileDelete(vol, "/PALM/netwatch");
}

#include "launchers.h"

static RectangleType topBtn;   // the other start screens: "All apps" / "Back" where the category picker is
static UInt16 footPages;
static const char *topWord(void) { return allApps || (mode == L_DAILY && mpage) ? "Back" : "All apps"; }
static void placeTrigger(void) {
  FormType *frm = FrmGetActiveForm();
  UInt16 t = FrmGetObjectIndex(frm, CatTrigger), l = FrmGetObjectIndex(frm, CatList);
  RectangleType r;
  ControlType *ctl = FrmGetObjectPtr(frm, t);
  CtlSetLabel(ctl, catName[s.cat]);
  FrmGetObjectBounds(frm, t, &r);
  FrmSetObjectPosition(frm, t, gW - r.extent.x - 2, 1);
  FrmSetObjectPosition(frm, l, gW - 52, 1);
  LstSetSelection(FrmGetObjectPtr(frm, l), s.cat);
  if (mode == L_CLASSIC) { FrmShowObject(frm, t); return; }
  FrmHideObject(frm, t);   // our own button there, sized to its word
  { Coord w = G_TextW(topWord(), boldFont) + 8;
    RctSetRectangle(&topBtn, gW - w - 2, 0, w, 12);
    FrmSetObjectPosition(frm, t, topBtn.topLeft.x, 1); }
}

// the write screen's line is a Palm field: it takes the keys, and Graffiti opens with it
static Boolean lineOpen;
static UInt16 openSoon;   // half seconds in which Graffiti is (re)opened: the system closes it once while an app comes up
static void placeLine(Boolean on) {
  FormType *frm = FrmGetActiveForm();
  UInt16 q = FrmGetObjectIndex(frm, QueryField);
  RectangleType r;
  if (on) {
    RctSetRectangle(&r, 6, 33, gW - 12, 16);
    FrmSetObjectBounds(frm, q, &r);
    FrmShowObject(frm, q);
    if (FrmGetFocus(frm) != q) { FrmSetFocus(frm, q); openSoon = 4; }
  } else {
    if (FrmGetFocus(frm) == q) FrmSetFocus(frm, noFocus);
    FrmHideObject(frm, q);
    openSoon = 0;
    lineOpen = false;   // the keyboard stays as it is (a swipe, the Home key, closing the search): only the dock's last key closes it
  }
}
static void lineText(char *out, UInt16 max) {
  FormType *frm = FrmGetActiveForm();
  const char *t = FldGetTextPtr(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QueryField)));
  StrNCopy(out, t ? t : "", max - 1); out[max - 1] = 0;
}
static void clearLine(void) {
  FormType *frm = FrmGetActiveForm();
  FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QueryField));
  if (FldGetTextLength(f)) FldDelete(f, 0, FldGetTextLength(f));
  typed[0] = 0;
}

static void draw(void) {
  Coord i, r, c, per, pages, footY, dep = 0;
  char buf[12];
  readLauncher();
  readIconSet();
  G_FitForm();
  setTitle();
  placeTrigger();
  placeLine(mode == L_WRITE && !allApps);
  G_Clear();
  drawBattery();
  if (!netRead) readNet(&net);
  readBt();   // Bluetooth may just have been switched in the quick settings; the switch takes a few seconds, so look again soon
  btSoon = TimGetTicks() + 8 * SysTicksPerSecond();
  drawNetIcon();
  if (mode != L_CLASSIC) {
    G_Frame(topBtn.topLeft.x, topBtn.topLeft.y, topBtn.extent.x, 12);
    G_Text(topWord(), topBtn.topLeft.x + 4, 1, boldFont, false);
  }
  filter();
  gridY = 20;
  footY = gH - 24;
  { char t[96]; dep = (!ownScreen() || mode != L_DAILY) && depLine(t) ? 15 : 0; }   // a line for the next connection above the status
  cellW = gW / 4;
  cardY = updCard() ? footY - dep - 23 : -1;   // the update card takes a row off the grid
  rows = ((cardY >= 0 ? cardY : footY - dep) - gridY) / cellH;
  if (rows < 1) rows = 1;
  per = rows * 4;
  pages = (nshown + per - 1) / per;
  if (ownScreen()) {
    typed[0] = 0;
    if (mode == L_WRITE) lineText(typed, sizeof(typed));
    drawMode(cardY >= 0 ? cardY : footY - dep);
    if (mode == L_WRITE) { FormType *frm = FrmGetActiveForm(); FldDrawField(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QueryField))); }
    pages = mpages;
  } else {
    if (s.page >= pages) s.page = 0;
    for (i = 0; i < per && s.page * per + i < nshown; i++) {
      r = i / 4; c = i % 4;
      drawAppIcon(shown[s.page * per + i], c * cellW + cellW / 2, gridY + r * cellH, true);
    }
    if (focus >= (Int16)nshown) focus = nshown - 1;
    if (focus >= 0 && (UInt16)focus / per == s.page) {   // two lines thick, so that it shows on e-ink
      RectangleType fr;
      RctSetRectangle(&fr, (focus % 4) * cellW + 3, gridY + ((focus % per) / 4) * cellH, cellW - 6, 35);
      WinDrawRectangleFrame(roundFrame, &fr);
      RctInsetRectangle(&fr, 1);
      WinDrawRectangleFrame(rectangleFrame, &fr);
    }
  }
  footPages = pages;
  if (cardY >= 0) drawUpdCard(cardY);
  // status line under a dotted rule
  { Coord x;
    for (x = 4; x < gW - 4; x += 2) WinDrawPixel(x, footY); }
  if (dep) {
    char t[96];
    FontID old = FntSetFont(stdFont);
    if (depLine(t)) WinDrawTruncChars(t, StrLen(t), 4, footY - 14, gW - 8);
    FntSetFont(old);
  }
  { // sync state written by ncsync.sh: "ok 12:05: ..." or "error ..."
    char line[160], *p;
    UInt16 vol;
    UInt32 it = vfsIteratorStart, got = 0;
    FileRef f;
    StrCopy(line, "Nextcloud: not connected yet");
    if (VFSVolumeEnumerate(&vol, &it) == errNone && VFSFileOpen(vol, "/PALM/Nextcloud/status", vfsModeRead, &f) == errNone) {
      char buf[48];
      VFSFileRead(f, sizeof(buf) - 1, buf, &got);
      VFSFileClose(f);
      buf[got] = 0;
      if ((p = StrChr(buf, '\n')) != NULL) *p = 0;
      if (!StrNCompare(buf, "ok ", 3)) {
        if ((p = StrStr(buf + 3, ": ")) != NULL) *p = 0;   // "ok 12:05: 2 calendars" -> "12:05"
        StrPrintF(line, "Nextcloud synced %s", buf + 3);
      } else if (!StrNCompare(buf, "error at ", 9)) {   // "error at 18:02: 1 steps failed ..." -> short
        buf[14] = 0;
        StrPrintF(line, "Nextcloud: sync error %s", buf + 9);
      } else if (buf[0]) {
        StrPrintF(line, "Nextcloud: %s", buf);
      }
    }
    { char song[140];   // what plays takes the line (a sync error keeps it); a tap opens Listen
      UInt16 playing = nowLine(song, 128);
      nowOnHome = playing && !StrStr(line, "error");
      if (nowOnHome) { StrCopy(line, playing == 1 ? "Playing: " : "Paused: "); StrCat(line, song); } }
    { Coord room = gW - 8 - (pages > 1 ? 60 : 0);   // never into the page number
      FontID old = FntSetFont(stdFont);
      nowFit(line, room);
      WinDrawChars(line, StrLen(line), 4, footY + 3);
      FntSetFont(old); }
  }
  if (pages > 1) {   // < 1/2 >: tap an arrow, swipe across the icons, or use the dock's up/down
    Coord nx = gW - 22 - G_TextW("1/2", boldFont) / 2, cy = footY + 8;
    StrPrintF(buf, "%u/%u", (ownScreen() ? mpage : s.page) + 1, pages);
    G_Text(buf, nx - G_TextW(buf, boldFont) / 2, footY + 3, boldFont, false);
    { Coord k; for (k = 0; k < 5; k++) {   // filled triangles
        WinDrawLine(gW - 52 + k, cy - k, gW - 52 + k, cy + k);
        WinDrawLine(gW - 4 - k, cy - k, gW - 4 - k, cy + k); } }
  }
  dockY = footY;
}

static void openWanted(void);
// Collecting what changed for Nextcloud starts that app and takes a moment: not before Home is on the screen
static Boolean pushDue = true;
static UInt32 startTicks, lastInput;   // when Home started, and the last pen or key event
static void launch(UInt16 i) {
  remember(apps[i].creator);
  allApps = false; closeTown();
  if (apps[i].dbID == 0) { kindleLaunch(i); return; }
  if (mode == L_WRITE) { clearLine(); placeLine(false); }
  SysUIAppSwitch(0, apps[i].dbID, sysAppLaunchCmdNormalLaunch, NULL);
  openWanted();        // System > Settings asked for one of Home's dialogs
  scanApps();          // the app may have installed, updated or removed apps (Shelf): their databases are new
  pushDue = true;      // back home: send a new or changed event or contact, once Home is drawn
  readIconSet();
  { UInt16 was = mode; readLauncher();   // System may have changed the start screen
    if (was != L_CLASSIC || mode != L_CLASSIC) draw(); }
  updGo();             // System asked to close Palm OS
}

static Coord downX = -1, downY = -1;

static void turn(Int16 by) {
  if (ownScreen()) {
    if (mpages > 1) { mpage = (mpage + mpages + by) % mpages; draw(); }
    return;
  }
  Coord per = rows * 4, pages = (nshown + per - 1) / per;
  if (pages > 1) { s.page = (s.page + pages + by) % pages; draw(); }
}

// a tap on the other start screens, in double coordinates
static void modeTap(Coord x, Coord y) {
  UInt16 i;
  for (i = 0; i < nhit; i++) if (RctPtInRectangle(x, y, &hits[i].r)) break;
  if (i == nhit) { if (house >= 0 || mover >= 0) { closeTown(); draw(); } return; }
  switch (hits[i].act) {
    case H_APP: launch(hits[i].arg); break;
    case H_PAGE: mpage = hits[i].arg; draw(); break;
    case H_HOUSE:
      if (hits[i].arg == T_MARKET && findCreator('Kshf') >= 0) { launch(findCreator('Kshf')); break; }
      closeTown(); house = hits[i].arg; draw(); break;
    case H_CLOSE: closeTown(); draw(); break;
    case H_MOVE: moving = true; draw(); break;
    case H_PICK: mover = hits[i].arg; draw(); break;
    case H_TO: moveTo(mover, hits[i].arg); closeTown(); draw(); break;
    case H_VAN: closeTown(); mover = newcomer(); draw(); break;
  }
}

static void tap(Coord x, Coord y) {
  Coord per = rows * 4, i;
  // a swipe (left/up: next page, right/down: back) instead of a tap
  if (downX >= 0) {
    Coord dx = x - downX, dy = y - downY;
    downX = -1;
    if ((dx > 24 || dx < -24) && (dx > dy * 2 || -dx > dy * 2 || dx > -dy * 2 || -dx > -dy * 2)) { turn(dx < 0 ? 1 : -1); return; }
    if (dy > 24 || dy < -24) { turn(dy < 0 ? 1 : -1); return; }
  }
  if (cardY >= 0 && y >= cardY && y < cardY + 20) { updTap(); return; }
  if (y >= dockY) {   // the footer: the arrows next to the page number, elsewhere next page
    if (nowOnHome && x < (footPages > 1 ? gW - 70 : gW)) { if (haveApp('Klis')) launchCreator('Klis'); return; }   // what audio.sh plays (PALM/Audio/now)
    if (x >= gW - 58 && x < gW - 38) turn(-1); else turn(1);
  } else if (ownScreen()) {
    modeTap(x * 2, y * 2);
  } else if (y >= gridY) {
    i = ((y - gridY) / cellH) * 4 + x / cellW;
    if ((y - gridY) / cellH < rows && s.page * per + i < nshown) launch(shown[s.page * per + i]);
  }
}

static void loadPrefs(void) {
  UInt16 size = sizeof(s);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s)) MemSet(&s, sizeof(s), 0);
  scanApps();
}

// ---- brightness: the level goes to /PALM/light; the Kindle display driver (libkindle) sets the front light.
// run.sh writes the current level to /PALM/light_now at start.
#define LMAX 24
static Int16 light = -1;

static Int16 readLevel(const char *path) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  char buf[8];
  Int16 v = 0, i = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return -1;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  while (buf[i] >= '0' && buf[i] <= '9') v = v * 10 + (buf[i++] - '0');
  return i ? (v > LMAX ? LMAX : v) : -1;
}

static void writeLevel(Int16 v) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, put;
  FileRef f;
  char buf[8];
  StrPrintF(buf, "%d\n", v);
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return;
  VFSFileDelete(vol, "/PALM/light");
  if (VFSFileCreate(vol, "/PALM/light") != errNone) return;
  if (VFSFileOpen(vol, "/PALM/light", vfsModeWrite, &f) == errNone) { VFSFileWrite(f, StrLen(buf), buf, &put); VFSFileClose(f); }
}

#define BARX 8
#define BARY 22
#define BARW 140
#define BARH 18

static void drawLight(void) {
  RectangleType r;
  char txt[16];
  Coord w = (BARW - 4) * light / LMAX;
  RctSetRectangle(&r, BARX - 1, BARY - 1, BARW + 2, BARH + 16);
  WinEraseRectangle(&r, 0);
  RctSetRectangle(&r, BARX, BARY, BARW, BARH);
  WinDrawRectangleFrame(roundFrame, &r);
  if (w > 0) { RctSetRectangle(&r, BARX + 2, BARY + 2, w, BARH - 4); WinDrawRectangle(&r, 0); }
  if (light == 0) StrCopy(txt, "Off");
  else StrPrintF(txt, "%d of %d", light, LMAX);
  FntSetFont(stdFont);
  WinDrawChars(txt, StrLen(txt), BARX + (BARW - FntCharsWidth(txt, StrLen(txt))) / 2, BARY + BARH + 3);
}

static void setLight(Int16 v, Boolean save) {
  if (v < 0) v = 0;
  if (v > LMAX) v = LMAX;
  light = v;
  drawLight();
  if (save) writeLevel(v);
}

static Boolean LightHandler(EventType *e) {
  Coord x, y;
  Boolean down;
  switch (e->eType) {
    case frmOpenEvent:
      light = readLevel("/PALM/light");   // the dock's light bar writes it too
      if (light < 0) light = readLevel("/PALM/light_now");
      if (light < 0) light = LMAX / 2;
      FrmDrawForm(FrmGetActiveForm());
      drawLight();
      return true;
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case LightMinus: setLight(light - 2, true); return true;
        case LightPlus:  setLight(light + 2, true); return true;
        case LightOff:   setLight(0, true); return true;
        case LightDone:
          FrmReturnToForm(MainForm);
          FrmUpdateForm(MainForm, frmRedrawUpdateCode);
          return true;
      }
      break;
    case penDownEvent: {
      // tap or drag along the bar; the light changes when the pen lifts
      WinHandle wh = FrmGetWindowHandle(FrmGetActiveForm());
      RectangleType b;
      WinGetBounds(wh, &b);
      x = e->screenX - b.topLeft.x; y = e->screenY - b.topLeft.y;
      if (y < BARY - 4 || y > BARY + BARH + 4 || x < BARX - 6 || x > BARX + BARW + 6) return false;
      do {
        setLight((Int16)(((Int32)(x - BARX) * LMAX + BARW / 2) / BARW), false);
        EvtGetPen(&x, &y, &down);
        x -= b.topLeft.x;
      } while (down);
      writeLevel(light);
      return true;
    }
    default: break;
  }
  return false;
}

// ---- PIN lock: a keypad screen; the Lock app asks for the PIN at start and after sleep
static Boolean askPin(const char *title, char *out) {
  FormType *prev = FrmGetActiveForm(), *frm = FrmInitForm(PinForm);
  RectangleType r;
  EventType e;
  Pad p;
  Boolean ok = false, done = false;
  MemSet(&p, sizeof(p), 0);
  FrmSetActiveForm(frm);
  G_FitForm();
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, PinCancel), 1, gH - 13);
  RctSetRectangle(&r, 0, 0, gW, gH);
  WinEraseRectangle(&r, 0);
  FrmDrawForm(frm);
  p.x = (gW - padWidth()) / 2;
  p.y = 16;
  padDraw(&p, title, "");
  while (!done) {
    EvtGetEvent(&e, evtWaitForever);
    if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); break; }
    if (e.eType == penDownEvent) {
      UInt16 t = padTap(&p, e.screenX, e.screenY);
      if (t == 2) { StrCopy(out, p.entered); ok = done = true; continue; }
      if (t == 1) { padDraw(&p, title, ""); continue; }
    }
    if (e.eType == ctlSelectEvent && e.data.ctlSelect.controlID == PinCancel) { done = true; continue; }
    if (e.eType == keyDownEvent) continue;   // dock keys don't leave the PIN screen
    if (SysHandleEvent(&e)) continue;
    FrmHandleEvent(frm, &e);
  }
  FrmEraseForm(frm);
  FrmDeleteForm(frm);
  FrmSetActiveForm(prev);
  return ok;
}

static void newPin(void) {
  char a[PIN_MAX + 1], b[PIN_MAX + 1];
  if (!askPin("New PIN", a)) return;
  if (!askPin("Repeat the new PIN", b)) return;
  if (StrCompare(a, b)) { FrmCustomAlert(PinInfo, "The two PINs were different. Nothing changed.", "", ""); return; }
  if (pinSave(a)) FrmCustomAlert(PinInfo, "PIN lock is on. Palm OS asks for it when it starts and when the Kindle wakes up.", "", "");
  else FrmCustomAlert(PinInfo, "Could not save the PIN.", "", "");
}

static void pinMenu(void) {
  char cur[PIN_MAX + 1];
  UInt16 c;
  if (!pinIsSet()) { newPin(); return; }
  c = FrmAlert(PinAlert);
  if (c == 2) return;
  if (!askPin("Current PIN", cur)) return;
  if (!pinCheck(cur)) { FrmCustomAlert(PinInfo, "Wrong PIN.", "", ""); return; }
  if (c == 0) newPin();
  else { pinRemove(); FrmCustomAlert(PinInfo, "PIN lock is off.", "", ""); }
}

// at the first start of Home after Palm OS starts: the Lock app asks for the PIN
static void pinAtStart(void) {
  UInt32 v;
  DmSearchStateType st;
  UInt16 card;
  LocalID id = 0;
  if (FtrGet(CREATOR, 7, &v) == errNone) return;
  FtrSet(CREATOR, 7, 1);
  if (!pinIsSet()) return;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Klck', true, &card, &id) == errNone && id)
    SysUIAppSwitch(0, id, sysAppLaunchCmdCustomBase, NULL);   // Lock: ask for the PIN at once
}

// ---- encryption: run.sh does the work before Palm OS starts; Home writes the request and closes Palm OS
static void encMenu(void) {
  UInt16 vol = pinVol(), c;
  FileRef f;
  UInt32 put;
  Boolean on = false;
  const char *req = NULL;
  if (vol == 0xffff) return;
  if (VFSFileOpen(vol, "/PALM/Security/encrypted", vfsModeRead, &f) == errNone) { VFSFileClose(f); on = true; }
  if (!on) { if (FrmAlert(EncOffAlert) == 0) req = "on"; }
  else { c = FrmAlert(EncOnAlert); if (c == 0) req = "change"; else if (c == 1) req = "off"; }
  if (!req) return;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Security");
  VFSFileDelete(vol, "/PALM/Security/request");
  if (VFSFileCreate(vol, "/PALM/Security/request") != errNone || VFSFileOpen(vol, "/PALM/Security/request", vfsModeWrite, &f) != errNone) return;
  VFSFileWrite(f, StrLen(req), req, &put);
  VFSFileClose(f);
  { EventType stop; MemSet(&stop, sizeof(stop), 0); stop.eType = appStopEvent; EvtAddEventToQueue(&stop); }   // Palm OS closes; run.sh takes over
}

// ---- small text files on the card (the shell side and the lock screen read them)
static Boolean readLine(const char *path, char *buf, UInt16 max) {
  UInt16 vol = pinVol();
  UInt32 got = 0;
  FileRef f;
  buf[0] = 0;
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  { Char *nl = StrChr(buf, '\n'); if (nl) *nl = 0; }
  return buf[0] != 0;
}

static void writeLine(const char *dir, const char *path, const char *text) {
  UInt16 vol = pinVol();
  FileRef f;
  if (vol == 0xffff) return;
  VFSDirCreate(vol, "/PALM");
  if (dir) VFSDirCreate(vol, dir);
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) == errNone && VFSFileOpen(vol, path, vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, StrLen(text), text, NULL);
    VFSFileWrite(f, 1, "\n", NULL);
    VFSFileClose(f);
  }
}

// weather.sh (started by run.sh) reads the place, looks it up once and fetches the weather every 30 min
static void weatherDialog(void) {
  char place[48], typed[48];
  UInt16 vol = pinVol(), b;
  typed[0] = 0;
  if (vol == 0xffff) return;
  if (!readLine("/PALM/Weather/place", place, sizeof(place))) StrCopy(place, "none (off)");
  b = FrmCustomResponseAlert(WeatherAlert, place, "", "", typed, sizeof(typed) - 1, NULL);
  if (b == 0 && typed[0]) writeLine("/PALM/Weather", "/PALM/Weather/place", typed);
  if (b == 1) { VFSFileDelete(vol, "/PALM/Weather/place"); VFSFileDelete(vol, "/PALM/Weather/now"); }
}

// ---- Set up: one checklist, any order (shown once after the intro at the first start; Home menu > Set up)
// The checklist has two pages of at most six lines (the screen has room for no more). Line numbers: 0 name, 1 weather, 2 PIN,
// 3 encryption, 4 sync, 5 intro, 6 keyboard, 7 look (light or dark), 8 Family and Games, 9 the other page.
#define NSETUP 9
static const UInt8 setupIds[2][6] = { { 0, 1, 2, 3, 4, 9 }, { 6, 7, 8, 5, 9, 255 } };
static UInt16 setupPage;
static UInt16 setupLines(void) { return setupPage ? 5 : 6; }
static Coord setupTop;
static Boolean flagThere(const char *path) {
  UInt16 vol = pinVol();
  FileRef f;
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

static Boolean haveApp(UInt32 creator) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id = 0;
  return DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creator, true, &card, &id) == errNone && id;
}
static void launchCreator(UInt32 creator) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id = 0;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creator, true, &card, &id) == errNone && id)
    SysUIAppSwitch(0, id, sysAppLaunchCmdNormalLaunch, NULL);   // runs nested, comes back here
  scanApps();
}

static Boolean setupRow(UInt16 i, char *name, char *sub, char *state) {   // true: done
  char buf[64];
  UInt16 vol = pinVol();
  FileRef f;
  Boolean done = false;
  switch (i) {
    case 0: StrCopy(name, "Your name"); StrCopy(sub, "The owner, on the lock screen");
            if ((done = readLine("/PALM/owner", buf, 20))) StrCopy(state, buf); else StrCopy(state, "Set up"); break;
    case 1: StrCopy(name, "Weather"); StrCopy(sub, "Today's weather on the lock screen");
            if ((done = readLine("/PALM/Weather/place", buf, 20))) StrCopy(state, buf); else StrCopy(state, "Set up"); break;
    case 2: StrCopy(name, "PIN lock"); StrCopy(sub, "Asked when the Kindle wakes");
            done = pinIsSet(); StrCopy(state, done ? "On" : "Set up"); break;
    case 3: StrCopy(name, "Encryption"); StrCopy(sub, "Experimental \xB7 passphrase at start");
            done = vol != 0xffff && VFSFileOpen(vol, "/PALM/Security/encrypted", vfsModeRead, &f) == errNone;
            if (done) VFSFileClose(f);
            StrCopy(state, done ? "On" : "Set up"); break;
    case 4: StrCopy(name, "Sync"); StrCopy(sub, "Nextcloud: calendar, contacts, notes, Deck, files");
            done = readLine("/PALM/Nextcloud/account", buf, 40); StrCopy(state, done ? "On" : "Set up"); break;
    case 6: StrCopy(name, "Keyboard"); StrCopy(sub, "Key press, long press, closed at start");
            done = flagThere("/PALM/setup_keyboard"); StrCopy(state, "Open"); break;
    case 7: StrCopy(name, "Look"); StrCopy(sub, "Light or dark, a tap switches");
            done = flagThere("/PALM/setup_look"); StrCopy(state, flagThere("/PALM/dark") ? "Dark" : "Light"); break;
    case 8: StrCopy(name, "Family and Games"); StrCopy(sub, "Calendars per person; games with phones");
            done = flagThere("/PALM/setup_family"); StrCopy(state, haveApp('Kfam') ? "Open" : "Get"); break;
    case 9: if (setupPage) { StrCopy(name, "Back"); StrCopy(sub, "The first steps"); StrCopy(state, "<"); }
            else { StrCopy(name, "More"); StrCopy(sub, "Keyboard, look, Family and Games, intro"); StrCopy(state, ">"); }
            break;
    default: StrCopy(name, "Intro"); StrCopy(sub, "One minute: how it all works");
            done = readLine("/PALM/intro_seen", buf, 8); StrCopy(state, "Watch"); break;
  }
  return done;
}

static Coord setupRowH(void) { return 27; }   // standard coordinates

// the text cut off with "..." so it ends within w (the line under a heading must not run into the button at its right)
static void drawFit(const char *s, Coord x, Coord y, Coord w) {
  char t[64];
  UInt16 n = StrLen(s);
  if (n > 60) n = 60;
  if (FntCharsWidth(s, n) <= w) { WinDrawChars(s, n, x, y); return; }
  while (n > 1 && FntCharsWidth(s, n) + FntCharsWidth("...", 3) > w) n--;
  MemMove(t, s, n);
  StrCopy(t + n, "...");
  WinDrawChars(t, n + 3, x, y);
}

static void setupDraw(FormType *frm) {
  RectangleType r;
  char name[40], sub[64], state[24], top[40];   // sub: the longest line (Sync) is 49 characters; 48 let its end run into name and show only "s"
  UInt16 i, done = 0;
  Coord y, x, w;
  G_FitForm();
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, SetupDone), gW - 38, gH - 14);
  RctSetRectangle(&r, 0, 0, gW, gH);
  WinEraseRectangle(&r, 0);
  FrmDrawForm(frm);
  for (i = 0; i < NSETUP; i++) if (setupRow(i, name, sub, state)) done++;   // lines 0 to 8 count; line 9 never is done
  StrPrintF(top, "%u of %u done", done, NSETUP);
  FntSetFont(stdFont);
  WinDrawChars(top, StrLen(top), gW - FntCharsWidth(top, StrLen(top)) - 3, 1);
  y = 17;
  { const char *t1 = "Tap a line to set it up. Everything is", *t2 = "optional; Home menu > Set up brings this back.";
    WinDrawChars(t1, StrLen(t1), 4, y); WinDrawChars(t2, StrLen(t2), 4, y + 11); }
  y += 26;
  setupTop = y;
  for (i = 0; i < setupLines(); i++) {
    UInt16 id = setupIds[setupPage][i];
    Boolean ok = setupRow(id, name, sub, state);
    RectangleType c;
    FntSetFont(boldFont);
    WinDrawChars(name, StrLen(name), 6, y + 2);
    FntSetFont(stdFont);
    drawFit(sub, 6, y + 13, gW - 82);
    w = FntCharsWidth(state, StrLen(state)) + 12;
    if (w > 62) w = 62;
    x = gW - w - 4;
    RctSetRectangle(&c, x, y + 7, w, 12);
    if (ok && id != 5 && id != 8) {   // done: black chip, white text
      WinDrawRectangle(&c, 5);
      WinDrawInvertedChars(state, StrLen(state), x + 6, y + 8);
    } else {
      WinDrawRectangleFrame(roundFrame, &c);
      WinDrawTruncChars(state, StrLen(state), x + 6, y + 8, w - 10);
    }
    { Coord k; for (k = 4; k < gW - 4; k += 3) WinDrawPixel(k, y + setupRowH() - 1); }
    y += setupRowH();
  }
}

static void setupAction(UInt16 i) {
  char buf[48], cur[24];
  switch (i) {
    case 0:
      buf[0] = 0;
      if (!readLine("/PALM/owner", cur, sizeof(cur))) StrCopy(cur, "not set");
      if (FrmCustomResponseAlert(NameAlert, cur, "", "", buf, 20, NULL) == 0 && buf[0]) writeLine(NULL, "/PALM/owner", buf);
      break;
    case 1: weatherDialog(); break;
    case 2: pinMenu(); break;
    case 3: encMenu(); break;
    case 4: {   // Nextcloud is a Shelf app now: when it isn't there yet, Shelf gets it
      DmSearchStateType st; UInt16 card; LocalID id = 0;
      if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'NCsy', true, &card, &id) == errNone && id) launchCreator('NCsy');
      else { writeLine("/PALM/Shelf", "/PALM/Shelf/request", "get nextcloud"); launchCreator('Kshf'); }
      break; }
    case 5: writeLine(NULL, "/PALM/intro_seen", "1"); launchCreator('Kint'); break;
    case 6: writeLine(NULL, "/PALM/setup_keyboard", "1"); launchCreator('Ksys'); break;   // System: Settings > Accessibility has the keyboard lines
    case 7: {   // the same switch as the Home menu's dark mode
      UInt16 vol = pinVol();
      if (vol != 0xffff) {
        if (flagThere("/PALM/dark")) VFSFileDelete(vol, "/PALM/dark"); else { VFSDirCreate(vol, "/PALM"); VFSFileCreate(vol, "/PALM/dark"); }
      }
      writeLine(NULL, "/PALM/setup_look", "1");
      break; }
    case 8:
      writeLine(NULL, "/PALM/setup_family", "1");
      if (haveApp('Kfam')) launchCreator('Kfam'); else { writeLine("/PALM/Shelf", "/PALM/Shelf/request", "get family"); launchCreator('Kshf'); }
      break;
    case 9: setupPage = setupPage ? 0 : 1; break;
  }
}

static void setupScreen(void) {
  FormType *prev = FrmGetActiveForm(), *frm = FrmInitForm(SetupForm);
  EventType e;
  Boolean done = false;
  FrmSetActiveForm(frm);
  PINSetInputAreaState(pinInputAreaClosed);   // a list to tap, nothing to type yet
  setupDraw(frm);
  while (!done) {
    Coord dw, dh;
    EvtGetEvent(&e, SysTicksPerSecond());
    if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); break; }   // encryption closes Palm OS
    WinGetDisplayExtent(&dw, &dh);
    if (dw != gW || dh != gH) { setupDraw(frm); continue; }   // Graffiti opened or closed
    if (e.eType == penUpEvent && e.screenY >= setupTop && e.screenY < setupTop + setupLines() * setupRowH() && e.screenY < gH - 15) {
      setupAction(setupIds[setupPage][(e.screenY - setupTop) / setupRowH()]);
      if (EvtEventAvail()) { EventType n; EvtGetEvent(&n, 0); if (n.eType == appStopEvent) { EvtAddEventToQueue(&n); break; } EvtAddEventToQueue(&n); }
      FrmSetActiveForm(frm);
      setupDraw(frm);
      continue;
    }
    if (e.eType == ctlSelectEvent && e.data.ctlSelect.controlID == SetupDone) { done = true; continue; }
    if (e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { setupDraw(frm); continue; }
    if (SysHandleEvent(&e)) continue;
    FrmHandleEvent(frm, &e);
  }
  FrmEraseForm(frm);
  FrmDeleteForm(frm);
  if (prev) FrmSetActiveForm(prev);
}

// System > Settings leaves the name of the dialog in /PALM/open
static void openWanted(void) {
  char w[12];
  UInt16 vol = pinVol();
  if (vol == 0xffff || !readLine("/PALM/open", w, sizeof(w))) return;
  VFSFileDelete(vol, "/PALM/open");
  if (!StrCompare(w, "pin")) pinMenu();
  else if (!StrCompare(w, "enc")) encMenu();
  else if (!StrCompare(w, "weather")) weatherDialog();
  else if (!StrCompare(w, "setup")) setupScreen();
  draw();
}

// Desk: a Mac says when someone has sat down at it ("near|<when>" in PALM/Desk/devices/<name>/status). Asked once per
// visit, and not again that day after "Not today" (PALM/Desk/asked: the visit, or "day <day of the month>").
// The newest visit among the Macs heard lately; false: none is heard.
static Boolean deskHeard(UInt16 vol, char *line, UInt16 max, char *who) {
  static char s[2900];
  char name[64], path[80], near[16];
  FileInfoType info;
  FileRef dir, f;
  UInt32 it = vfsIteratorStart, got, when;
  Boolean any = false;
  line[0] = who[0] = 0;
  if (VFSFileOpen(vol, "/PALM/Desk/devices", vfsModeRead, &dir) != errNone) return false;
  info.nameP = name; info.nameBufLen = sizeof(name);
  while (it != vfsIteratorStop && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
    const char *p;
    UInt16 n = 0;
    if (!(info.attributes & vfsFileAttrDirectory) || name[0] == '.' || StrLen(name) > 20) continue;
    StrPrintF(path, "/PALM/Desk/devices/%s/status", name);
    if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) continue;
    got = 0; when = 0;
    VFSFileGetDate(f, vfsFileDateModified, &when);
    VFSFileRead(f, sizeof(s) - 1, s, &got);
    VFSFileClose(f);
    s[got] = 0;
    if (TimGetSeconds() - when > 180) continue;   // old news
    any = true;
    if (!who[0]) StrCopy(who, name);
    if ((p = StrStr(s, "near|"))) for (p += 5; *p >= '0' && *p <= '9' && n < sizeof(near) - 1; p++) near[n++] = *p;
    near[n] = 0;
    if (n && n < max && (n > StrLen(line) || (n == StrLen(line) && StrCompare(near, line) > 0))) { StrCopy(line, near); StrCopy(who, name); }
  }
  VFSFileClose(dir);
  return any;
}
static void askDesk(void) {
  char asked[16], line[16], who[24];
  UInt16 vol = pinVol(), n, c;
  DateTimeType dt;
  Int16 i;
  if (vol == 0xffff || FrmGetActiveFormID() != MainForm || (i = findCreator('KDsk')) < 0) return;
  if (!deskHeard(vol, line, sizeof(line), who)) return;
  n = StrLen(line);
  // being plugged in while the Mac is heard counts too (a Mac without keyboard has no other sign of you)
  { char bat[16], was[4];
    const char *c2;
    if (readLine("/PALM/battery", bat, sizeof(bat)) && (c2 = StrChr(bat, ' '))) {
      if (!readLine("/PALM/Desk/power", was, sizeof(was))) was[0] = 0;
      if (was[0] != c2[1]) {
        char now[2] = { c2[1], 0 };
        writeLine("/PALM/Desk", "/PALM/Desk/power", now);
        if (was[0] == '0' && c2[1] == '1') { StrPrintF(line, "p%lu", TimGetSeconds()); n = StrLen(line); }
      }
    }
  }
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  if (!readLine("/PALM/Desk/asked", asked, sizeof(asked))) asked[0] = 0;
  if (!n || !StrCompare(asked, line)) return;
  if (!StrNCompare(asked, "day ", 4) && StrAToI(asked + 4) == dt.day) return;
  writeLine("/PALM/Desk", "/PALM/Desk/asked", line);   // first: a crash must not ask again and again
  c = FrmAlert(DeskAlert);
  if (c == 2) { StrPrintF(line, "day %d", dt.day); writeLine("/PALM/Desk", "/PALM/Desk/asked", line); }
  if (c == 0) { writeLine("/PALM/Desk", "/PALM/Desk/show", who); launch(i); } else draw();
}

// the very first start: the intro, then the checklist (once; /PALM/setup_done remembers)
static void firstStart(void) {
  char buf[8];
  if (readLine("/PALM/setup_done", buf, sizeof(buf))) return;
  writeLine(NULL, "/PALM/setup_done", "1");
  writeLine(NULL, "/PALM/intro_seen", "1");
  if (readLine("/PALM/Reset/done", buf, sizeof(buf))) launchCreator('Ksys');   // after a Reset: what is still to do outside Palm OS, once
  launchCreator('Kint');
  setupScreen();
}

static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent:
      draw();
      return true;
    case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent:
      if (focus >= 0) { focus = -1; draw(); }
      if (netOpen) {   // its buttons; a tap elsewhere closes the panel (and only that)
        char line[40];
        if (RctPtInRectangle(e->screenX, e->screenY, &wfBtn)) {
          Boolean wOn = StrCompare(net.state, "off") != 0;
          if (!wOn && pinVol() != 0xffff) VFSFileDelete(pinVol(), "/PALM/flightmode");   // Wi-Fi on also leaves flight mode (power.sh)
          writeLine("/PALM/Audio", "/PALM/Audio/request", wOn ? "wifi off" : "wifi on");
          wfAsked = TimGetTicks(); wfWas = wOn;
          drawNetPanel();
          downX = -1; netSwallow = true; return true; }
        if (RctPtInRectangle(e->screenX, e->screenY, &btBtn)) { StrCopy(line, bt.on ? "bt off" : "bt on"); }
        else if (conBtn.extent.x && RctPtInRectangle(e->screenX, e->screenY, &conBtn)) StrPrintF(line, "bt connect %s", bt.mac);
        else if (RctPtInRectangle(e->screenX, e->screenY, &setBtn)) {   // opened on pen up, or System gets the pen
          netShow(false); setWanted = true; downX = -1; netSwallow = true; return true; }
        else { netShow(false); draw(); downX = -1; netSwallow = true; return true; }
        writeLine("/PALM/Audio", "/PALM/Audio/request", line);
        btAsked = TimGetTicks(); btWas = bt.on; btHad = bt.name[0] != 0;
        drawNetPanel();
        downX = -1; netSwallow = true; return true; }
      if (mode != L_CLASSIC && e->screenY < 13 && e->screenX >= topBtn.topLeft.x) {
        if (mode == L_DAILY) mpage = mpage ? 0 : 1; else { allApps = !allApps; s.page = 0; }
        draw(); downX = -1; netSwallow = true; return true; }
      if (e->screenY < 13 && netX0 >= 0 && e->screenX >= netX0 && e->screenX <= netX1) { netShow(true); return true; }
      if (e->screenY < 13 && batX0 >= 0 && e->screenX >= batX0 && e->screenX <= batX1) {
        // the battery opens Monitor on its Battery page (time since the charge, use per day and night, the last 7 days); the brightness is in Quick settings
        if (findCreator('Kbtm') >= 0) { writeLine("/PALM/Monitor", "/PALM/Monitor/start", "batt"); launchCreator('Kbtm'); }
        else FrmPopupForm(LightForm);
        return true; }
      if (mode == L_WRITE && !allApps && e->screenY >= 30 && e->screenY < 50) return false;   // the field itself
      if (e->screenY > 15) { downX = e->screenX; downY = e->screenY; }
      return e->screenY > 15;
    case popSelectEvent:
      if (e->data.popSelect.listID == CatList) { s.cat = e->data.popSelect.selection; s.page = 0; draw(); }
      return true;
    case penUpEvent: if (netSwallow) {
        netSwallow = false;
        if (setWanted) {
          Int16 i = findCreator('Ksys');
          setWanted = false;
          draw();
          if (i >= 0) launch(i);
        }
        return true; }
      if (e->screenY > 15) { tap(e->screenX, e->screenY); return true; } break;
    case nilEvent: {
      DateTimeType dt;
      openWanted();
      askDesk();
      if (openSoon) { openSoon--; lineOpen = true; PINSetInputAreaState(pinInputAreaOpen); }
      TimSecondsToDateTime(TimGetSeconds(), &dt);
      if (dt.minute != lastMinute) {
        setTitle();
        // the town's clock moves; the daily sheet turns to its evening edition
        if (ownScreen() && house < 0 && mover < 0 && ((mode == L_TOWN && dt.minute % 8 == 0) || (mode == L_DAILY && dt.minute == 0))) draw();
      }
      if (netOpen) { if (TimGetTicks() - netRead >= SysTicksPerSecond()) { netRefresh(); drawNetIcon(); drawNetPanel(); } }
      else if (TimGetTicks() - netRead >= SysTicksPerSecond() * 15 && netRefresh()) drawNetIcon();
      else if (btSoon) {
        Boolean on = bt.on, had = bt.name[0] != 0;
        if (TimGetTicks() >= btSoon) btSoon = 0;
        readBt();
        if (bt.on != on || (bt.name[0] != 0) != had) drawNetIcon();
      }
      { Boolean was = cardY >= 0; char old[32], oldN[8]; StrCopy(old, updState); StrCopy(oldN, meshN);   // shelf.sh found an update, or got further; Mesh counted new messages
        if (updCard() != was || StrCompare(old, updState) || StrCompare(oldN, meshN)) draw(); }
      { static char shownDep[96]; char t[96];   // the next connection moved on
        if (!depLine(t)) t[0] = 0;
        if (StrCompare(t, shownDep)) { StrCopy(shownDep, t); draw(); } }
      { static char shownSong[140]; static UInt16 shownState; char t[140];   // another song, or stopped
        UInt16 playing = nowLine(t, 128);
        if (playing != shownState || StrCompare(t, shownSong)) { shownState = playing; StrCopy(shownSong, t); draw(); } }
      return true;
    }
    case keyDownEvent:
      if (!ownScreen() && nshown && !(e->data.keyDown.modifiers & commandKeyMask)) {
        WChar k = e->data.keyDown.chr;
        Int16 step = k == '\t' || k == chrRightArrow ? 1 : k == chrLeftArrow ? -1 : 0;
        if (focus >= 0 && k == vchrPageDown) step = 4;
        if (focus >= 0 && k == vchrPageUp) step = -4;
        if (step) {
          Int16 per = rows * 4;
          if (focus < 0) focus = s.page * per;   // the first icon of the page on screen
          else if (k == '\t') focus = (focus + 1) % nshown;
          else if (focus + step >= 0 && focus + step < (Int16)nshown) focus += step;
          s.page = focus / per;
          draw();
          return true;
        }
        if (focus >= 0 && k == chrLineFeed && focus < (Int16)nshown) { UInt16 i = shown[focus]; focus = -1; launch(i); return true; }
      }
      if (mode == L_WRITE && !allApps && e->data.keyDown.chr == chrLineFeed) {   // return: the first hit
        lineText(typed, sizeof(typed));
        search();
        if (typed[0] && nfound) launch(found[0]);
        return true;
      }
      if (e->data.keyDown.chr == vchrPageDown || e->data.keyDown.chr == vchrPageUp) {
        turn(e->data.keyDown.chr == vchrPageDown ? 1 : -1);
        return true;
      }
      break;
    case menuEvent:
      if (e->data.menu.itemID == aboutCmd) FrmAlert(AboutAlert);
      if (e->data.menu.itemID == brightCmd) FrmPopupForm(LightForm);
      if (e->data.menu.itemID == settingsCmd) { launchCreator('Ksys'); openWanted(); draw(); }
      if (e->data.menu.itemID == pinCmd) { pinMenu(); draw(); }
      if (e->data.menu.itemID == encCmd) { encMenu(); draw(); }
      if (e->data.menu.itemID == wakeCmd) {
        // libkindle keeps the touchscreen on while locked when this file exists; the Lock app reads it too
        UInt16 vol, b;
        UInt32 it = vfsIteratorStart;
        FileRef f;
        if (VFSVolumeEnumerate(&vol, &it) == errNone) {
          Boolean on = VFSFileOpen(vol, "/PALM/touchwake", vfsModeRead, &f) == errNone;
          if (on) VFSFileClose(f);
          b = FrmCustomAlert(WakeAlert, on ? "on" : "off", "", "");
          if (b == 0 && !on) { VFSDirCreate(vol, "/PALM"); VFSFileCreate(vol, "/PALM/touchwake"); VFSFileDelete(vol, "/PALM/powersave"); }
          if (b == 1 && on) VFSFileDelete(vol, "/PALM/touchwake");
        }
        draw();
      }
      if (e->data.menu.itemID == saveCmd) {
        // the Lock app and run.sh read this file; it can't go together with wake by swipe (a sleeping Kindle feels no touch)
        UInt16 vol, b;
        UInt32 it = vfsIteratorStart;
        FileRef f;
        if (VFSVolumeEnumerate(&vol, &it) == errNone) {
          Boolean on = VFSFileOpen(vol, "/PALM/powersave", vfsModeRead, &f) == errNone;
          if (on) VFSFileClose(f);
          b = FrmCustomAlert(SaveAlert, on ? "on" : "off", "", "");
          if (b == 0 && !on) { VFSDirCreate(vol, "/PALM"); VFSFileCreate(vol, "/PALM/powersave"); VFSFileDelete(vol, "/PALM/touchwake"); }
          if (b == 1 && on) VFSFileDelete(vol, "/PALM/powersave");
        }
        draw();
      }
      if (e->data.menu.itemID == weatherCmd) { weatherDialog(); draw(); }
      if (e->data.menu.itemID == setupCmd) { setupScreen(); draw(); }
      if (e->data.menu.itemID == kbdCmd) {   // the on-screen keyboard's layout; libpumpkin reads PALM/keyboard
        FormType *frm = FrmGetActiveForm();
        ListType *l = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, LayoutList));
        char cur[4];
        Int16 sel;
        if (!readLine("/PALM/keyboard", cur, sizeof(cur))) cur[0] = '0';
        LstSetSelection(l, cur[0] >= '0' && cur[0] <= '4' ? cur[0] - '0' : 0);
        sel = LstPopupList(l);
        if (sel >= 0) { cur[0] = (char)('0' + sel); cur[1] = 0; writeLine(NULL, "/PALM/keyboard", cur); }
        draw();
      }
      if (e->data.menu.itemID == darkCmd) {
        // the Kindle display driver (libkindle) watches for this file and inverts the screen
        UInt16 vol;
        UInt32 it = vfsIteratorStart;
        FileRef f;
        if (VFSVolumeEnumerate(&vol, &it) == errNone) {
          if (VFSFileOpen(vol, "/PALM/dark", vfsModeRead, &f) == errNone) {
            VFSFileClose(f);
            VFSFileDelete(vol, "/PALM/dark");
          } else {
            VFSDirCreate(vol, "/PALM");
            VFSFileCreate(vol, "/PALM/dark");
          }
        }
      }
      if (e->data.menu.itemID == exitCmd && FrmAlert(ExitAlert) == 0) {
        // Home returning ends PumpkinOS; run.sh then gives the screen back to the Kindle
        EventType stop;
        MemSet(&stop, sizeof(stop), 0);
        stop.eType = appStopEvent;
        EvtAddEventToQueue(&stop);
      }
      return true;
    default: break;
  }
  return false;
}

static Boolean AppHandleEvent(EventType *e) {
  if (e->eType == frmLoadEvent) {
    FormType *frm = FrmInitForm(e->data.frmLoad.formID);
    FrmSetActiveForm(frm);
    FrmSetEventHandler(frm, e->data.frmLoad.formID == LightForm ? LightHandler : MainHandler);
    return true;
  }
  return false;
}

#include "Datebook.h"
// DateDB.c references the Date Book preferences; Today only reads records
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}

#define HOME_KEY_STOP 0x4B48   // screenX of an appStopEvent that came from the Home key (homekey.patch)

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  Err err;
  if (cmd == sysAppLaunchCmdNormalLaunch) {
    loadPrefs();
    { UInt16 vol; UInt32 it = vfsIteratorStart; if (VFSVolumeEnumerate(&vol, &it) == errNone) kDockApply(vol); }   // System > Settings > Dock
    pinAtStart();
    startTicks = lastInput = TimGetTicks();
    firstStart();
    FrmGotoForm(MainForm);
    do {
      // the clock in the title, the modem panel; a short wait when changes are still to be collected
      EvtGetEvent(&e, pushDue || openSoon ? SysTicksPerSecond() / 2 : netOpen || btSoon ? SysTicksPerSecond() : SysTicksPerSecond() * 20);
      // A stop made by the Home key (marked by SysHandleEvent, homekey.patch) is never Home's: several presses while another app was
      // busy leave spare ones behind, and obeying one here ended Palm OS
      if (e.eType == appStopEvent && e.screenX == HOME_KEY_STOP) { MemSet(&e, sizeof(e), 0); e.eType = nilEvent; continue; }   // cleared whole: a shutdown stop only sets eType
      // the Home icon while already home: nothing to do (stopping Home would end PumpkinOS)
      // on another start screen it closes "All apps", the register or a house
      if (e.eType == keyDownEvent && e.data.keyDown.chr == vchrLaunch) {
        if (mode != L_CLASSIC && (allApps || mpage || house >= 0 || mover >= 0)) { allApps = false; closeTown(); draw(); }
        continue;
      }
      { // a hard button may run an app: it gets no Graffiti area and no line of ours
        Boolean hard = mode == L_WRITE && !allApps && e.eType == keyDownEvent && e.data.keyDown.chr >= vchrHard1 && e.data.keyDown.chr <= vchrHard4;
        Boolean handled;
        if (hard) { clearLine(); placeLine(false); }
        handled = SysHandleEvent(&e);
        if (hard) draw();
        // System opened from the dock runs inside SysHandleEvent: its Restart or Exit to Kindle is acted on at once
        if (handled) { pushDue = true; updGo(); continue; } }
      if (e.eType != nilEvent) lastInput = TimGetTicks();
      // The check for Nextcloud opens three databases (one is large) and holds the file system for several seconds: not in the
      // first 40 seconds after the start and not while someone is using the device (nothing touched for 4 seconds).
      if (e.eType == nilEvent) {
        UInt32 now = TimGetTicks(), sec = SysTicksPerSecond();
        if (now - startTicks < 40 * sec || now - lastInput < 4 * sec) pushDue = true;   // later
        else { pushDue = false; ncPushIfChanged(); }
      }
      if (MenuHandleEvent(NULL, &e, &err)) continue;
      if (AppHandleEvent(&e)) continue;
      FrmDispatchEvent(&e);
      if (mode == L_WRITE && !allApps && e.eType != nilEvent && FrmGetActiveFormID() == MainForm) {   // what was written
        char t[sizeof(typed)];
        lineText(t, sizeof(t));
        if (StrCompare(t, typed)) {
          UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
          StrCopy(typed, t);
          results(modeBottom * 2 - 4);
          WinSetCoordinateSystem(prev);
        }
      }
    } while (e.eType != appStopEvent);
    if (netOpen) netShow(false);
    PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(s), true);
    FrmCloseAllForms();
  }
  return 0;
}
