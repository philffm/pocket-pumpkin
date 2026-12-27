// Home Control: Home Assistant room by room (design "Home Assistant A"). Lights, switches, fans and covers
// with an On/Off button, temperature, humidity and power sensors with their value, scenes and scripts to run.
// The network side is ha.sh (started by run.sh); the token stays in /mnt/us/homeassistant.conf.
// Files in /PALM/HomeAssistant:
//   active    exists while this app is open: ha.sh then refreshes every 30 s
//   states    area|entity_id|name|state|unit lines (written by ha.sh)
//   status    "ok HH:MM", "setup" or "error ..."
//   request   "toggle <entity>" / "on <entity>" lines, appended here
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#define KMAXB 120   // a page of scene rows is more than 48 buttons
#include "../kui.h"

#define BASE "/PALM/HomeAssistant"
#define MAXE 96

typedef struct { char area[24], id[48], name[32], state[16], unit[8]; Boolean pending; } Ent;
static Ent ents[MAXE];
static UInt16 nents, page, pages;
static UInt16 vol = 0xffff;
static char status[64], shownStates[40];
static Coord rowH = 46;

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
static void touchActive(Boolean on) {
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (on) VFSFileCreate(vol, BASE "/active"); else VFSFileDelete(vol, BASE "/active");
}
static void appendRequest(const char *line) {
  FileRef f;
  UInt32 size = 0;
  if (VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
static char *field(char *p, char *out, UInt16 max) {
  UInt16 i = 0;
  while (*p && *p != '|' && *p != '\n' && *p != '\r') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '|') p++;
  return p;
}
static void loadStates(void) {
  char *data, *p, *st;
  nents = 0;
  if ((data = readAll(BASE "/states")) != NULL) {
    for (p = data; *p && nents < MAXE; ) {
      Ent *e = &ents[nents];
      p = field(p, e->area, sizeof(e->area)); p = field(p, e->id, sizeof(e->id)); p = field(p, e->name, sizeof(e->name));
      p = field(p, e->state, sizeof(e->state)); p = field(p, e->unit, sizeof(e->unit));
      while (*p && *p != '\n') p++;
      if (*p) p++;
      e->pending = false;
      if (e->id[0]) nents++;
    }
    MemPtrFree(data);
  }
  status[0] = 0;
  if ((st = readAll(BASE "/status")) != NULL) {
    Char *nl = StrChr(st, '\n');
    if (nl) *nl = 0;
    StrNCopy(status, st, sizeof(status) - 1); status[sizeof(status) - 1] = 0;
    MemPtrFree(st);
  }
}

// ------------------------------------------------------------------ entities
static Boolean domainIs(const Ent *e, const char *d) { UInt16 n = StrLen(d); return !StrNCompare(e->id, d, n) && e->id[n] == '.'; }
static Boolean switchable(const Ent *e) { return domainIs(e, "light") || domainIs(e, "switch") || domainIs(e, "fan") || domainIs(e, "cover"); }
static Boolean runnable(const Ent *e) { return domainIs(e, "scene") || domainIs(e, "script"); }
static Boolean isOn(const Ent *e) { return !StrCompare(e->state, "on") || !StrCompare(e->state, "open"); }

// ------------------------------------------------------------------ screen
// The list is laid out as lines: an area heading, then its entities; scenes and scripts as a row of buttons.
typedef struct { UInt8 kind; UInt16 i; } Line;   // kind 0 heading (i = first entity of the area), 1 entity, 2 scene row
static Line lines[MAXE * 2];
static UInt16 nlines;

static Coord sceneW(const Ent *e) { Coord w = kTextW(e->name, boldFont) + 28; return w > W - 28 ? W - 28 : w; }
static void layout(void) {   // scenes and scripts of an area take as many rows as they need
  UInt16 i;
  Coord sx = 0;
  nlines = 0;
  for (i = 0; i < nents; i++) {
    if (i == 0 || StrCompare(ents[i].area, ents[i - 1].area)) { lines[nlines].kind = 0; lines[nlines++].i = i; }
    if (runnable(&ents[i])) {
      Coord w = sceneW(&ents[i]);
      if (nlines > 0 && lines[nlines - 1].kind == 2 && !StrCompare(ents[lines[nlines - 1].i].area, ents[i].area) && sx + w <= W - 14) { sx += w + 8; continue; }
      lines[nlines].kind = 2; lines[nlines++].i = i;
      sx = 14 + w + 8;
    } else { lines[nlines].kind = 1; lines[nlines++].i = i; }
  }
}

static UInt16 perPage(void) { return (UInt16)((H - KTITLE - 8 - 48) / rowH); }   // room for the page buttons

static void drawSceneRow(UInt16 first, Coord y) {
  UInt16 i;
  Coord x = 14;
  for (i = first; i < nents && !StrCompare(ents[i].area, ents[first].area) && runnable(&ents[i]); i++) {
    Coord w = sceneW(&ents[i]);
    KButton *b;
    if (x + w > W - 14 && i > first) break;
    b = kAdd(1000 + i, ents[i].name, x, y + 6, w, 34);
    b->inv = ents[i].pending;
    kDrawButton(b, boldFont);
    x += w + 8;
  }
}

static void draw(void) {
  UInt16 l, pp;
  Coord y, x;
  char right[24], val[32];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (!StrNCompare(status, "ok ", 3)) StrPrintF(right, "updated %s", status + 3); else right[0] = 0;
  kTitle("Home", right);
  layout();
  pp = perPage();   // after kScreen: H is the screen now
  pages = nlines ? (nlines + pp - 1) / pp : 1;
  if (page >= pages) page = pages - 1;
  y = KTITLE + 8;
  if (nents == 0) {
    if (!StrCompare(status, "setup")) {
      kText("Not set up yet.", 16, y + 10, boldFont, false);
      kText("Menu > Set up... says how.", 16, y + 40, stdFont, false);
    } else if (!StrNCompare(status, "error", 5)) {
      kText("Home Assistant didn't answer.", 16, y + 10, boldFont, false);
      kText(kStatusText(status), 16, y + 40, stdFont, false);
    } else kText("Asking Home Assistant...", 16, y + 10, boldFont, false);
  }
  for (l = page * pp; l < nlines && l < (page + 1) * pp; l++) {
    Ent *e = &ents[lines[l].i];
    if (lines[l].kind == 0) {
      kText(e->area, 12, y + 14, boldFont, false);
      kFill(12, y + rowH - 6, kTextW(e->area, boldFont), 2, true);
    } else if (lines[l].kind == 2) {
      drawSceneRow(lines[l].i, y);
    } else {
      FntSetFont(stdFont);
      kText(e->name, 24, y + 12, stdFont, false);
      if (switchable(e)) {
        KButton *b = kAdd(lines[l].i, e->pending ? "..." : isOn(e) ? (domainIs(e, "cover") ? "Open" : "On") : (domainIs(e, "cover") ? "Closed" : "Off"), W - 96, y + 6, 84, 34);
        b->inv = isOn(e) && !e->pending;
        kDrawButton(b, boldFont);
      } else {
        StrPrintF(val, "%s%s%s", e->state, e->unit[0] && e->unit[0] != '%' ? " " : "", e->unit);
        kText(val, W - 16 - kTextW(val, boldFont), y + 12, boldFont, false);
      }
      for (x = 20; x < W - 12; x += 6) WinDrawPixel(x, y + rowH - 2);
    }
    y += rowH;
  }
  if (pages > 1) {   // page buttons at the bottom right
    char pg[12];
    KButton *b = kAdd(2001, "<", W - 170, H - 42, 40, 34); kDrawButton(b, boldFont);
    StrPrintF(pg, "%u/%u", page + 1, pages);
    kText(pg, W - 122, H - 36, boldFont, false);
    b = kAdd(2002, ">", W - 56, H - 42, 40, 34); kDrawButton(b, boldFont);
  }
  if (!StrNCompare(status, "error", 5) && nents) kText("Not answering right now", 12, H - 36, stdFont, false);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char req[64];
  if (!b) return;
  if (b->id == 2001) { if (page) page--; draw(); return; }
  if (b->id == 2002) { if (page + 1 < pages) page++; draw(); return; }
  if (b->id >= 1000 && b->id < 1000 + MAXE) {   // a scene or script
    Ent *e = &ents[b->id - 1000];
    StrPrintF(req, "on %s\n", e->id);
    appendRequest(req);
    e->pending = true;
    draw();
    return;
  }
  if (b->id < MAXE) {   // On / Off
    Ent *e = &ents[b->id];
    StrPrintF(req, "toggle %s\n", e->id);
    appendRequest(req);
    e->pending = true;
    draw();
  }
}

// the states file changed? (cheap: its size and the status line)
static Boolean changed(void) {
  FileRef f;
  UInt32 size = 0;
  char sig[40], *st, *sd;
  UInt32 h = 0, k;
  if (VFSFileOpen(vol, BASE "/states", vfsModeRead, &f) == errNone) { VFSFileSize(f, &size); VFSFileClose(f); }
  if ((sd = readAll(BASE "/states")) != NULL) { for (k = 0; sd[k]; k++) h = h * 31 + (UInt8)sd[k]; MemPtrFree(sd); }   // the content, not only the size: a value can change and keep the size
  st = readAll(BASE "/status");
  if (st) for (k = 0; st[k]; k++) h = h * 31 + (UInt8)st[k];
  StrPrintF(sig, "%lu|%lu", size, h);
  if (st) MemPtrFree(st);
  if (!StrCompare(sig, shownStates)) return false;
  StrCopy(shownStates, sig);
  return true;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  touchActive(true);
  loadStates();
  changed();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 3 * SysTicksPerSecond());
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
    if (e.eType == nilEvent) { if (changed()) { loadStates(); draw(); } continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == setupCmd) kAlert(SetupAlert);
      if (e.data.menu.itemID == refreshCmd) { touchActive(false); touchActive(true); appendRequest(""); }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  touchActive(false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
