// Note Pad: draw and write with your finger (kindle-palmos). Variant A of the design canvas: one page
// with the whole screen for drawing, tools below (Pen, Thick, Eraser, Clear, page back/forward, New).
// Pages live in the database NotePadDB on the Kindle. Each page is also written as a picture,
// PALM/Sketches/sketch-<date>.svg; when Nextcloud is set up, ncsync.sh copies those to Files.
// Graffiti is hidden while Note Pad is open (strokes in the box would otherwise be read as letters).
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Knpd'
#define DBNAME  "NotePadDB"
#define MAXPTS  12000            // Int16 pairs per page (48 KB)
#define MARK    (-1)             // a pair (MARK, tool) starts a stroke
enum { T_PEN = 1, T_THICK, T_ERASE };
enum { B_PEN = 1, B_THICK, B_ERASE, B_CLEAR, B_PREV, B_NEXT, B_NEW };

typedef struct { UInt32 created; UInt16 n; } PageHdr;   // followed by n pairs of Int16 (x, y), canvas coordinates

static DmOpenRef db;
static UInt16 page, pages;
static Int16 *pts;
static UInt16 npts;
static UInt32 created;
static Boolean dirty;
static UInt16 tool = T_PEN;
static RectangleType canvas;
static Coord lastX = -1, lastY = -1;
static Boolean drawing;

// ------------------------------------------------------------------ storage
static void openDB(void) {
  db = DmOpenDatabaseByTypeCreator('DATA', CREATOR, dmModeReadWrite);
  if (!db) {
    DmCreateDatabase(0, DBNAME, CREATOR, 'DATA', false);
    db = DmOpenDatabaseByTypeCreator('DATA', CREATOR, dmModeReadWrite);
  }
  pages = db ? DmNumRecords(db) : 0;
}

static void loadPage(UInt16 i) {
  MemHandle h;
  npts = 0; created = TimGetSeconds(); dirty = false;
  if (!db || i >= DmNumRecords(db) || (h = DmQueryRecord(db, i)) == NULL) return;
  {
    PageHdr *p = MemHandleLock(h);
    created = p->created;
    npts = p->n <= MAXPTS ? p->n : MAXPTS;
    MemMove(pts, (UInt8 *)p + sizeof(PageHdr), (UInt32)npts * 4);
    MemHandleUnlock(h);
  }
}

static void exportSvg(void);

static void savePage(void) {
  UInt32 size = sizeof(PageHdr) + (UInt32)npts * 4;
  UInt16 at = page;
  MemHandle h;
  PageHdr hdr;
  Boolean isNew = false;
  if (!dirty || !db) return;
  if (page >= DmNumRecords(db)) { at = dmMaxRecordIndex; h = DmNewRecord(db, &at, size); pages = DmNumRecords(db); page = at; isNew = true; }
  else h = DmResizeRecord(db, at, size);
  if (!h) return;
  {
    UInt8 *p = MemHandleLock(h);
    hdr.created = created; hdr.n = npts;
    DmWrite(p, 0, &hdr, sizeof(hdr));
    if (npts) DmWrite(p, sizeof(hdr), pts, (UInt32)npts * 4);
    MemHandleUnlock(h);
  }
  if (isNew) DmReleaseRecord(db, at, true);
  dirty = false;
  exportSvg();
}

// the page as SVG (canvas coordinates, white strokes for the eraser), for PALM/Sketches and Nextcloud Files
static void exportSvg(void) {
  DateTimeType d;
  char path[64], num[48];
  UInt32 cap, len = 0, marks = 0;
  char *s;
  UInt16 i;
  if (npts == 0) return;
  for (i = 0; i < npts; i++) if (pts[2 * i] == MARK) marks++;
  cap = 512 + (UInt32)npts * 14 + marks * 150;   // ~14 bytes a point, ~130 a stroke head
  if ((s = MemPtrNew(cap)) == NULL) return;
  TimSecondsToDateTime(created, &d);
  StrPrintF(s, "<?xml version=\"1.0\"?>\n<svg xmlns=\"http://www.w3.org/2000/svg\" viewBox=\"0 0 %d %d\" width=\"%d\" height=\"%d\">\n"
               "<rect width=\"100%%\" height=\"100%%\" fill=\"#fff\"/>\n", canvas.extent.x, canvas.extent.y, canvas.extent.x * 2, canvas.extent.y * 2);
  len = StrLen(s);
  for (i = 0; i < npts && len + 64 < cap; i++) {
    Int16 x = pts[2 * i], y = pts[2 * i + 1];
    if (x == MARK) {
      if (i) { StrCopy(s + len, "\"/>\n"); len += 4; }
      StrPrintF(s + len, "<polyline fill=\"none\" stroke=\"%s\" stroke-width=\"%d\" stroke-linecap=\"round\" stroke-linejoin=\"round\" points=\"",
                y == T_ERASE ? "#fff" : "#000", y == T_ERASE ? 12 : y == T_THICK ? 4 : 2);
      len += StrLen(s + len);
      continue;
    }
    StrPrintF(num, "%d,%d ", x, y);
    StrCopy(s + len, num); len += StrLen(num);
  }
  StrCopy(s + len, "\"/>\n</svg>\n"); len += StrLen(s + len);
  StrPrintF(path, "/PALM/Sketches/sketch-%04d%02d%02d-%02d%02d%02d.svg", d.year, d.month, d.day, d.hour, d.minute, d.second);
  kWriteFile("/PALM/Sketches", path, s, len);
  MemPtrFree(s);
}

// ------------------------------------------------------------------ drawing
static void segment(UInt16 t, Coord x1, Coord y1, Coord x2, Coord y2) {
  Coord dx, dy;
  RectangleType clip;
  WinGetClip(&clip);
  WinSetClip(&canvas);
  x1 += canvas.topLeft.x; x2 += canvas.topLeft.x; y1 += canvas.topLeft.y; y2 += canvas.topLeft.y;
  if (t == T_ERASE) {
    for (dy = -6; dy <= 6; dy++) WinEraseLine(x1 - 6, y1 + dy, x1 + 6, y1 + dy);
    for (dy = -6; dy <= 6; dy++) WinEraseLine(x1, y1 + dy, x2, y2 + dy);
  } else {
    Coord r = t == T_THICK ? 2 : 1;
    for (dx = -r + 1; dx <= r - 1 + (r == 1); dx++) for (dy = -r + 1; dy <= r - 1 + (r == 1); dy++) WinDrawLine(x1 + dx, y1 + dy, x2 + dx, y2 + dy);
  }
  WinSetClip(&clip);
}

static void drawInk(void) {
  UInt16 i, t = T_PEN;
  Coord px = -1, py = -1;
  for (i = 0; i < npts; i++) {
    Int16 x = pts[2 * i], y = pts[2 * i + 1];
    if (x == MARK) { t = y; px = -1; continue; }
    segment(t, px < 0 ? x : px, px < 0 ? y : py, x, y);
    px = x; py = y;
  }
}

static void drawTitle(void) {
  DateTimeType d;
  char right[40];
  TimSecondsToDateTime(created, &d);
  StrPrintF(right, "%s %d %s  \xB7  %d/%d", kDay[DayOfWeek(d.month, d.day, d.year)], d.day, kMon[d.month], page + 1, pages > page ? pages : page + 1);
  kTitle("Note Pad", right);
}

static void layout(void) {
  Coord bh = 36, by;
  kScreen();
  by = H - bh - 8;
  kClear();
  { // one row of seven equal buttons
    static const UInt16 ids[] = { B_PEN, B_THICK, B_ERASE, B_CLEAR, B_PREV, B_NEXT, B_NEW };
    static const char *labs[] = { "Pen", "Thick", "Erase", "Clear", "<", ">", "New" };
    UInt16 i; Coord gap = 5, w = (W - 12 - 6 * gap) / 7;
    for (i = 0; i < 7; i++) kAdd(ids[i], labs[i], 6 + i * (w + gap), by, w, bh);
  }
  RctSetRectangle(&canvas, 8, KTITLE + 8, W - 16, by - KTITLE - 16);
}

static void drawTools(void) {
  UInt16 i;
  for (i = 0; i < nkb; i++) {
    kb[i].on = (kb[i].id == B_PEN && tool == T_PEN) || (kb[i].id == B_THICK && tool == T_THICK) || (kb[i].id == B_ERASE && tool == T_ERASE);
    kDrawButton(&kb[i], stdFont);
  }
}

static void drawAll(void) {
  layout();
  kFill(0, 0, W, H, false);
  drawTitle();
  kFrame(canvas.topLeft.x - 3, canvas.topLeft.y - 3, canvas.extent.x + 6, canvas.extent.y + 6, 3);
  drawInk();
  drawTools();
}

// ------------------------------------------------------------------ input
static Boolean addPt(Int16 x, Int16 y) {
  if (npts >= MAXPTS) return false;
  pts[2 * npts] = x; pts[2 * npts + 1] = y; npts++;
  dirty = true;
  return true;
}

static void goPage(Int16 to) {
  savePage();
  if (to < 0) return;
  page = to;
  loadPage(page);
  drawAll();
}

static void penDown(Coord x, Coord y) {
  KButton *b;
  if (RctPtInRectangle(x, y, &canvas)) {
    x -= canvas.topLeft.x; y -= canvas.topLeft.y;
    if (npts + 2 >= MAXPTS) { kAlert(FullAlert); return; }
    addPt(MARK, tool); addPt(x, y);
    segment(tool, x, y, x, y);
    lastX = x; lastY = y; drawing = true;
    return;
  }
  if ((b = kHit(x, y)) == NULL) return;
  switch (b->id) {
    case B_PEN: tool = T_PEN; drawTools(); break;
    case B_THICK: tool = T_THICK; drawTools(); break;
    case B_ERASE: tool = T_ERASE; drawTools(); break;
    case B_CLEAR:
      if (npts && kAlert(ClearAlert) == 0) { npts = 0; dirty = true; drawAll(); }
      else drawAll();
      break;
    case B_PREV: if (page > 0) goPage(page - 1); break;
    case B_NEXT: if (page + 1 < pages) goPage(page + 1); break;
    case B_NEW:
      if (npts == 0 && page >= pages) break;   // already on a new, empty page
      savePage();
      page = pages; npts = 0; created = TimGetSeconds(); dirty = false;
      drawAll();
      break;
  }
}

static void penMove(Coord x, Coord y) {
  if (!drawing) return;
  x -= canvas.topLeft.x; y -= canvas.topLeft.y;
  if (x < 0) x = 0;
  if (y < 0) y = 0;
  if (x >= canvas.extent.x) x = canvas.extent.x - 1;
  if (y >= canvas.extent.y) y = canvas.extent.y - 1;
  if (x == lastX && y == lastY) return;
  if (!addPt(x, y)) { drawing = false; return; }
  segment(tool, lastX, lastY, x, y);
  lastX = x; lastY = y;
}

static void deletePage(void) {
  if (kAlert(DeleteAlert) != 0) { drawAll(); return; }
  if (page < pages) { DmRemoveRecord(db, page); pages = DmNumRecords(db); }
  if (page >= pages && page > 0) page = pages ? pages - 1 : 0;
  loadPage(page);
  drawAll();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, err, prev;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if ((pts = MemPtrNew((UInt32)MAXPTS * 4)) == NULL) return 0;
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  openDB();
  page = pages ? pages - 1 : 0;   // open at the last page
  loadPage(page);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // the whole screen for drawing
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { drawAll(); continue; }
    if (e.eType == penDownEvent) { penDown(e.screenX, e.screenY); continue; }
    if (e.eType == penMoveEvent) { penMove(e.screenX, e.screenY); continue; }
    if (e.eType == penUpEvent) { if (drawing) penMove(e.screenX, e.screenY); drawing = false; continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) { kAlert(AboutAlert); drawAll(); }
      if (e.data.menu.itemID == clearCmd) { if (npts && kAlert(ClearAlert) == 0) { npts = 0; dirty = true; } drawAll(); }
      if (e.data.menu.itemID == deleteCmd) deletePage();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  savePage();
  if (db) DmCloseDatabase(db);
  MemPtrFree(pts);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return 0;
}
