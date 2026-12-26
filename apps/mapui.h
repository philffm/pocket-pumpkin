// mapui.h: what the maps of the apps (Transit, Mesh) share on top of map.h: the zoom buttons, stacked at the map's bottom
// right, and "Get map" (the helper maps.sh fetches the map of a place as an offline pack). Include after kui.h and map.h.
#ifndef KMAPUI_H
#define KMAPUI_H

// "+" over "-", their lower edge at bottom
static void mapZoomButtons(UInt16 in, UInt16 out, Coord bottom, Boolean offIn, Boolean offOut) {
  KButton *b;
  kFill(W - 58, bottom - 94, 52, 94, false);
  b = kAdd(in, "+", W - 54, bottom - 92, 44, 42); b->off = offIn; kDrawButton(b, boldFont);
  b = kAdd(out, "-", W - 54, bottom - 46, 44, 42); b->off = offOut; kDrawButton(b, boldFont);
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
  FileRef f;
  UInt32 size = 0;
  char line[64], a[16], b[16];
  mapDegrees(la, a); mapDegrees(lo, b);
  StrPrintF(line, "area %s %s\n", a, b);
  VFSDirCreate(vol, "/PALM/Offgrid");
  mapStatusLine(mapOld, sizeof mapOld);
  if (VFSFileOpen(vol, "/PALM/Offgrid/mapreq", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, "/PALM/Offgrid/mapreq") != errNone || VFSFileOpen(vol, "/PALM/Offgrid/mapreq", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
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
