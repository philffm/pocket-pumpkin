// mapui.h: what the maps of the apps (Transit, Mesh, Offgrid) share on top of map.h: moving (arrow buttons or a drag, never
// a tap), the arrows at the map's bottom left and the zoom buttons stacked at its bottom right, and "Get map" (the helper maps.sh fetches the map of a place as an offline pack). Include after kui.h and map.h.
#ifndef KMAPUI_H
#define KMAPUI_H
#include "mapreq.h"

// "+" over "-", their lower edge at bottom
static void mapZoomButtons(UInt16 in, UInt16 out, Coord bottom, Boolean offIn, Boolean offOut) {
  KButton *b;
  kFill(W - 58, bottom - 94, 52, 94, false);
  b = kAdd(in, "+", W - 54, bottom - 92, 44, 42); b->off = offIn; kDrawButton(b, boldFont);
  b = kAdd(out, "-", W - 54, bottom - 46, 44, 42); b->off = offOut; kDrawButton(b, boldFont);
}

// where the arrows sit: a cross at the map's bottom left, level with the zoom buttons at the right; one row of them
// when a panel or a low screen leaves no room for the cross
static Boolean mapPadAt(Coord bottom, RectangleType *r) {
  Boolean row = bottom - 128 < mT + 28;
  if (row) RctSetRectangle(r, 8, bottom - 44, 228, 40);
  else RctSetRectangle(r, 8, bottom - 128, 136, 124);
  return row;
}
// The arrows: ids base + 0 left, 1 right, 2 up, 3 down, and 4 "back to the place" when centre is true
static void mapPanButtons(UInt16 base, Coord bottom, Boolean off, Boolean centre) {
  static const UInt8 col[5] = { 0, 2, 1, 1, 1 }, row[5] = { 1, 1, 0, 2, 1 }, line[5] = { 0, 3, 1, 2, 4 };
  UInt16 i;
  RectangleType r;
  Boolean flat = mapPadAt(bottom, &r);
  for (i = 0; i < (centre ? 5 : 4); i++) {
    Coord x = r.topLeft.x + (flat ? line[i] : col[i]) * 46, y = r.topLeft.y + (flat ? 0 : row[i] * 42), cx = x + 22, cy = y + 20, k;
    KButton *b;
    kFill(x - 2, y - 1, 48, 42, false);
    b = kAdd((UInt16)(base + i), " ", x, y, 44, 40); b->off = off; kDrawButton(b, boldFont);
    if (i == 4) { kFill(cx - 4, cy - 4, 9, 9, true); if (off) kFill(cx - 2, cy - 2, 5, 5, false); continue; }
    for (k = 0; k < 9; k += off ? 3 : 1) {   // unusable: only stripes, which reads as grey   // a triangle, its tip towards the way it moves
      if (i == 0) kFill(cx - 5 + k, cy - k, 1, 2 * k + 1, true);
      else if (i == 1) kFill(cx + 5 - k, cy - k, 1, 2 * k + 1, true);
      else if (i == 2) kFill(cx - k, cy - 5 + k, 2 * k + 1, 1, true);
      else kFill(cx - k, cy + 5 - k, 2 * k + 1, 1, true);
    }
  }
}
// the boxes of both, so no label is drawn under them: after mapBegin, before mapDrawTiles
static void mapControlsAvoid(Coord bottom) {
  RectangleType r;
  mapPadAt(bottom, &r);
  mapAvoid(r.topLeft.x - 2, r.topLeft.y - 2, r.extent.x + 4, r.extent.y + 4);
  mapAvoid(W - 58, bottom - 94, 58, 94);
}
// how far an arrow (0 to 3, as above) moves the view, in screen pixels: a third of the map
static void mapPanStep(UInt16 dir, Coord *dx, Coord *dy) {
  *dx = dir == 0 ? -(mR - mL) / 3 : dir == 1 ? (mR - mL) / 3 : 0;
  *dy = dir == 2 ? -(mB - mT) / 3 : dir == 3 ? (mB - mT) / 3 : 0;
}
// after a pen down on bare map: waits for the pen up. True when it was dragged (to px, py), false for a tap
static Boolean mapDragWait(Coord x, Coord y, Coord *px, Coord *py) {
  EventType e;
  *px = x; *py = y;
  for (;;) {
    EvtGetEvent(&e, 20);
    if (e.eType == penUpEvent) { *px = e.screenX; *py = e.screenY; break; }
    if (e.eType == penMoveEvent) { *px = e.screenX; *py = e.screenY; }
    else if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); return false; }
    else if (e.eType != nilEvent) SysHandleEvent(&e);
  }
  return (*px - x) * (*px - x) + (*py - y) * (*py - y) > 64;
}

// Get map: "area <lat> <lon>" in PALM/Offgrid/mapreq asks maps.sh for a map around the place, fetched once and kept as a
// pack that every app's map uses. mapMsg says how far it is; the app calls mapFetchPoll while nothing else happens.
static UInt32 mapWait;   // when the map was asked for, 0 when nothing is asked
static char mapMsg[80], mapOld[160];
static void mapStatusLine(char *st, UInt16 max) {
  char *d = mapReadMax("/PALM/Offgrid/mapstatus", 1000), *p;
  st[0] = 0;
  if (!d) return;
  for (p = d; *p && *p != '\n' && *p != '\r'; p++) ;
  *p = 0;
  StrNCopy(st, d, max - 1); st[max - 1] = 0;
  MemPtrFree(d);
}
static void mapDegrees(double v, char *out) {   // -12.3456: Palm's StrPrintF has no floating point
  Int32 n = (Int32)(v * 10000.0 + (v < 0 ? -0.5 : 0.5)), a = n < 0 ? -n : n;
  StrPrintF(out, "%s%ld.%04ld", n < 0 ? "-" : "", a / 10000, a % 10000);
}
static void mapAsk(double la, double lo) {
  char line[64], a[16], b[16];
  mapDegrees(la, a); mapDegrees(lo, b);
  StrPrintF(line, "area %s %s\n", a, b);
  mapStatusLine(mapOld, sizeof mapOld);
  mapRequest(line);
  mapWait = TimGetSeconds(); if (!mapWait) mapWait = 1;
  StrCopy(mapMsg, "Asking for the map ...");
}
// while a map is shown or asked for; enter() loads the pack for the app's place and says whether one holds it.
// True when the screen should be drawn again. onMap: the map is on the screen.
static Boolean mapFetchPoll(Boolean onMap, Boolean (*enter)(void)) {
  char st[160], old[80];
  if (onMap && mapHave && StrLen(mapPack) > 2 && !StrCompare(mapPack + StrLen(mapPack) - 2, "-s")) {   // the small map is up: take the large one once it is there
    char path[80];
    FileRef f;
    StrPrintF(path, MAPS "/%s", mapPack);
    path[StrLen(path) - 2] = 0; StrCat(path, "/info");
    if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) { VFSFileClose(f); mapWait = 0; mapMsg[0] = 0; enter(); return true; }
  }
  if (!mapWait) return false;
  StrCopy(old, mapMsg);
  mapStatusLine(st, sizeof st);
  if (mapOld[0] && !StrCompare(st, mapOld)) {
    if (TimGetSeconds() - mapWait > 30) { mapWait = 0; StrCopy(mapMsg, "No answer from the map helper."); }
    return StrCompare(old, mapMsg) != 0;
  }
  mapOld[0] = 0;
  if (!StrNCompare(st, "busy get ", 9)) {
    char *q = st + 9; UInt16 pc;
    while (*q && *q != ' ') q++;
    pc = (UInt16)StrAToI(q); if (pc > 100) pc = 100;
    StrPrintF(mapMsg, "Getting the map: %u%%", pc);
  } else if (!StrNCompare(st, "ok ", 3)) {   // done only when a pack holds the place now (another app's request also answers "ok")
    if (enter()) { mapWait = 0; mapMsg[0] = 0; return true; }
    if (TimGetSeconds() - mapWait > 60) { mapWait = 0; StrNCopy(mapMsg, st + 3, sizeof mapMsg - 1); mapMsg[sizeof mapMsg - 1] = 0; }
  }
  else if (!StrNCompare(st, "error: ", 7)) { mapWait = 0; StrNCopy(mapMsg, st + 7, sizeof mapMsg - 1); mapMsg[sizeof mapMsg - 1] = 0; }
  else if (TimGetSeconds() - mapWait > 30 && !StrNCompare(st, "idle", 4)) { mapWait = 0; StrCopy(mapMsg, "No answer from the map helper."); }
  else if (!StrNCompare(st, "busy", 4)) StrCopy(mapMsg, "Getting the map ...");
  return StrCompare(old, mapMsg) != 0;
}
#endif
