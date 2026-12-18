// Template: the smallest app that follows the helper pattern of Mail, Home Control and Ride (docs/NEW-APP.md).
// The app draws and asks; a helper script (pumpkinos-kindle/<name>.sh, started by run.sh) talks to the network.
// Files in /PALM/Template (in the VFS: vfs/app_card/PALM/Template on the Kindle):
//   active    exists while this app is open: the helper then works (it sleeps when the file is gone)
//   model     one line per row: id|title|value  (Windows-1252; written by the helper, replaced as a whole)
//   status    "ok HH:MM", "setup" or "error ..." (written by the helper)
//   request   lines "open <id>", appended by the app, taken and cleared by the helper
// Copy this folder, rename Template (folder, PROGRAM, APPNAME, BASE, the strings), pick a new APPID (4 letters).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Template"
#define MAXR 64

typedef struct { char id[32], title[40], value[24]; } Row;
static Row rows[MAXR];
static UInt16 nrows, page, pages;
static UInt16 vol = 0xffff;
static char status[64], shown[16];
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
static void setActive(Boolean on) {
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (on) VFSFileCreate(vol, BASE "/active"); else VFSFileDelete(vol, BASE "/active");
}
static void ask(const char *line) {   // one request line, appended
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
static char *field(char *p, char *out, UInt16 max) {   // the next |-separated field
  UInt16 i = 0;
  while (*p && *p != '|' && *p != '\n' && *p != '\r') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '|') p++;
  return p;
}
static void load(void) {
  char *data, *p, *st;
  nrows = 0;
  if ((data = readAll(BASE "/model")) != NULL) {
    for (p = data; *p && nrows < MAXR; ) {
      Row *r = &rows[nrows];
      p = field(p, r->id, sizeof(r->id)); p = field(p, r->title, sizeof(r->title)); p = field(p, r->value, sizeof(r->value));
      while (*p && *p != '\n') p++;
      if (*p) p++;
      if (r->id[0]) nrows++;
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

// ------------------------------------------------------------------ screen
static UInt16 perPage(void) { return (UInt16)((H - KTITLE - 8 - 48) / rowH); }

static void draw(void) {
  UInt16 i, pp;
  Coord y;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Template", !StrNCompare(status, "ok ", 3) ? status + 3 : "");
  pp = perPage();   // after kScreen: H is the screen now
  pages = nrows ? (nrows + pp - 1) / pp : 1;
  if (page >= pages) page = pages - 1;
  y = KTITLE + 8;
  if (nrows == 0) {
    if (!StrCompare(status, "setup")) kText("Not set up yet.", 16, y + 10, boldFont, false);
    else if (!StrNCompare(status, "error", 5)) { kText("The helper reports a problem:", 16, y + 10, boldFont, false); kText(kStatusText(status), 16, y + 40, stdFont, false); }
    else kText("Waiting for the helper...", 16, y + 10, boldFont, false);
  }
  for (i = page * pp; i < nrows && i < (page + 1) * pp; i++, y += rowH) {
    KButton *b = kAdd(i, rows[i].value, W - 120, y + 6, 108, 34);   // a button per row: its tap sends "open <id>"
    kText(rows[i].title, 14, y + 12, stdFont, false);
    kDrawButton(b, boldFont);
  }
  if (pages > 1) {
    char pg[12];
    KButton *b = kAdd(2001, "<", W - 170, H - 42, 40, 34); kDrawButton(b, boldFont);
    StrPrintF(pg, "%u/%u", page + 1, pages);
    kText(pg, W - 122, H - 36, boldFont, false);
    b = kAdd(2002, ">", W - 56, H - 42, 40, 34); kDrawButton(b, boldFont);
  }
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char req[64];
  if (!b) return;
  if (b->id == 2001) { if (page) page--; draw(); return; }
  if (b->id == 2002) { if (page + 1 < pages) page++; draw(); return; }
  if (b->id < MAXR) { StrPrintF(req, "open %s\n", rows[b->id].id); ask(req); }
}

// e-ink: draw only when the model or the status changed (its size and the status line are enough to tell)
static Boolean changed(void) {
  FileRef f;
  UInt32 size = 0;
  char sig[16], *st;
  if (VFSFileOpen(vol, BASE "/model", vfsModeRead, &f) == errNone) { VFSFileSize(f, &size); VFSFileClose(f); }
  st = readAll(BASE "/status");
  StrPrintF(sig, "%lu%c%c", size, st && st[0] ? st[0] : '-', st && st[0] && st[1] ? st[1] : '-');
  if (st) MemPtrFree(st);
  if (!StrCompare(sig, shown)) return false;
  StrCopy(shown, sig);
  return true;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  setActive(true);
  load();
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
    if (e.eType == nilEvent) { if (changed()) { load(); draw(); } continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == refreshCmd) ask("refresh\n");
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  setActive(false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
