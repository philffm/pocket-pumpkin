// Deck: Nextcloud Deck on the Kindle, in the style of Palm's To Do list (design "Deck, again" A).
// A board's stacks as tabs with their card counts; one stack at a time, every card, paged (◀ 1/2 ▶ or the
// hard buttons): a check box (done), the title and the due date. The board is picked in the title.
// The data is NCDeckDB, which the Nextcloud app rebuilds from the server on every sync. Changes made here go
// into that database at once and, as Deck API calls, into /PALM/Nextcloud/out/deck_*.api for the next sync:
//   deck_a<id>_mv.api  move to another stack     deck_c<id>.api  title, description, done
//   deck_d<id>.api     delete                    deck_n<n>.api   new card (POST), rewritten while not sent
#include "resource.h"
#include "common.h"
#include <VFSMgr.h>
#include "deckdb.h"

#define CREATOR  'NCdk'
#define API      "/index.php/apps/deck/api/v1.0"
#define OUTDIR      "/PALM/Nextcloud/out/"
#define ROWH     14
#define TABH     14
#define MAXROWS  400
#define MAXB     32
#define MAXS     32

typedef struct { UInt32 board, stack; } Prefs;   // the board and the stack (tab) shown last
static Prefs prefs;

static DmOpenRef db;
static UInt32 boardIds[MAXB];
static char boardNames[MAXB][48];
static char *boardPtrs[MAXB];
static UInt16 nBoards, curBoard;

// rows of the current board: stack headers and cards (record indexes)
typedef struct { UInt16 rec; UInt8 type; } Row;
static Row rows[MAXROWS];
static UInt16 nRows, top, sel = 0xffff;
static UInt32 stackIds[MAXS];
static char stackNames[MAXS][40];
static char *stackPtrs[MAXS];
static UInt16 nStacks, curStack, stackCount[MAXS];
static Coord listY, listH, perPage;

// ------------------------------------------------------------------ text helpers
static const UInt16 cp1252hi[32] = {
  0x20ac, 0x81, 0x201a, 0x192, 0x201e, 0x2026, 0x2020, 0x2021, 0x2c6, 0x2030, 0x160, 0x2039, 0x152, 0x8d, 0x17d, 0x8f,
  0x90, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2013, 0x2014, 0x2dc, 0x2122, 0x161, 0x203a, 0x153, 0x9d, 0x17e, 0x178 };

static UInt32 slen(const char *s) { const char *p = s; while (*p) p++; return (UInt32)(p - s); }

static void jsonText(char *dst, UInt32 max, const char *src) {   // Palm text -> escaped UTF-8, appended
  UInt32 n = slen(dst);
  const UInt8 *s = (const UInt8 *)(src ? src : "");
  for (; *s && n + 8 < max; s++) {
    UInt16 c = *s;
    if (c >= 0x80 && c < 0xa0) c = cp1252hi[c - 0x80];
    if (c == '"' || c == '\\') { dst[n++] = '\\'; dst[n++] = (char)c; }
    else if (c == '\n') { dst[n++] = '\\'; dst[n++] = 'n'; }
    else if (c < 0x20) continue;
    else if (c < 0x80) dst[n++] = (char)c;
    else if (c < 0x800) { dst[n++] = (char)(0xc0 | (c >> 6)); dst[n++] = (char)(0x80 | (c & 0x3f)); }
    else { dst[n++] = (char)(0xe0 | (c >> 12)); dst[n++] = (char)(0x80 | ((c >> 6) & 0x3f)); dst[n++] = (char)(0x80 | (c & 0x3f)); }
  }
  dst[n] = 0;
}

static void jsonIso(char *dst, const char *iso) {   // a date string, or null
  if (iso && iso[0]) { StrCat(dst, "\""); StrCat(dst, iso); StrCat(dst, "\""); }
  else StrCat(dst, "null");
}

// ------------------------------------------------------------------ database
static DeckHdr *rec(UInt16 i, MemHandle *h) {
  *h = DmQueryRecord(db, i);
  return *h ? (DeckHdr *)MemHandleLock(*h) : NULL;
}
static const char *recTitle(DeckHdr *d) { return (const char *)(d + 1); }
static const char *recDesc(DeckHdr *d) { const char *t = recTitle(d); return t + StrLen(t) + 1; }

static Boolean openDB(void) {
  LocalID id = DmFindDatabase(0, DECKDB);
  if (!id) {
    if (DmCreateDatabase(0, DECKDB, DECKCREATOR, 'DATA', false) != errNone) return false;
    id = DmFindDatabase(0, DECKDB);
  }
  db = id ? DmOpenDatabase(0, id, dmModeReadWrite) : NULL;
  return db != NULL;
}

static void loadBoards(void) {
  UInt16 i, n = DmNumRecords(db);
  MemHandle h;
  DeckHdr *d;
  nBoards = 0;
  for (i = 0; i < n && nBoards < MAXB; i++) {
    if ((d = rec(i, &h)) == NULL) continue;
    if (d->type == DECK_BOARD) {
      boardIds[nBoards] = d->id;
      StrNCopy(boardNames[nBoards], recTitle(d), 47);
      boardNames[nBoards][47] = 0;
      boardPtrs[nBoards] = boardNames[nBoards];
      nBoards++;
    }
    MemHandleUnlock(h);
  }
  curBoard = 0;
  for (i = 0; i < nBoards; i++) if (boardIds[i] == prefs.board) curBoard = i;
}

static void loadRows(void) {
  UInt16 i, n = DmNumRecords(db), s;
  MemHandle h;
  DeckHdr *d;
  UInt32 b = nBoards ? boardIds[curBoard] : 0;
  nRows = nStacks = 0;
  for (i = 0; i < n && nStacks < MAXS; i++) {   // the board's stacks in their order: the tabs
    if ((d = rec(i, &h)) == NULL) continue;
    if (d->type == DECK_STACK && d->board == b) {
      stackIds[nStacks] = d->id;
      StrNCopy(stackNames[nStacks], recTitle(d), 39);
      stackNames[nStacks][39] = 0;
      stackPtrs[nStacks] = stackNames[nStacks];
      stackCount[nStacks] = 0;
      nStacks++;
    }
    MemHandleUnlock(h);
  }
  curStack = 0;
  for (s = 0; s < nStacks; s++) if (stackIds[s] == prefs.stack) curStack = s;
  // the cards of every stack counted, those of the shown stack listed (a card moved here sits in another
  // stack's run of records, so look at all of them)
  for (i = 0; i < n; i++) {
    if ((d = rec(i, &h)) == NULL) continue;
    if (d->type == DECK_CARD && d->board == b) {
      for (s = 0; s < nStacks; s++) if (stackIds[s] == d->stack) { stackCount[s]++; break; }
      if (nStacks && d->stack == stackIds[curStack] && nRows < MAXROWS) { rows[nRows].rec = i; rows[nRows].type = DECK_CARD; nRows++; }
    }
    MemHandleUnlock(h);
  }
}

// replace a record's header and texts
static void recWrite(UInt16 i, DeckHdr *hd, const char *title, const char *desc) {
  UInt32 tl = StrLen(title), dl = StrLen(desc), size = sizeof(DeckHdr) + tl + dl + 2;
  MemHandle h = DmResizeRecord(db, i, size);
  char *p;
  if (!h) return;
  h = DmGetRecord(db, i);
  p = MemHandleLock(h);
  DmWrite(p, 0, hd, sizeof(DeckHdr));
  DmWrite(p, sizeof(DeckHdr), title, tl + 1);
  DmWrite(p, sizeof(DeckHdr) + tl + 1, desc, dl + 1);
  MemHandleUnlock(h);
  DmReleaseRecord(db, i, true);
}

// ------------------------------------------------------------------ API calls for the next sync
static UInt16 vol = 0xffff;

static Boolean findVolume(void) {
  UInt32 it = vfsIteratorStart;
  if (vol != 0xffff) return true;
  return VFSVolumeEnumerate(&vol, &it) == errNone;
}

static void apiFile(const char *name, const char *method, const char *path, const char *body) {
  char fp[80];
  FileRef f;
  UInt32 put;
  if (!findVolume()) return;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Nextcloud");
  VFSDirCreate(vol, "/PALM/Nextcloud/out");
  StrPrintF(fp, OUTDIR "%s.api", name);
  VFSFileDelete(vol, fp);
  if (VFSFileCreate(vol, fp) != errNone || VFSFileOpen(vol, fp, vfsModeWrite, &f) != errNone) return;
  VFSFileWrite(f, StrLen(method), method, &put);
  VFSFileWrite(f, 1, " ", &put);
  VFSFileWrite(f, StrLen(path), path, &put);
  VFSFileWrite(f, 1, "\n", &put);
  if (body) VFSFileWrite(f, StrLen(body), body, &put);
  VFSFileClose(f);
}

static void apiDrop(const char *name) {
  char fp[80];
  if (!findVolume()) return;
  StrPrintF(fp, OUTDIR "%s.api", name);
  VFSFileDelete(vol, fp);
}

static char *cardBody(DeckHdr *d, const char *title, const char *desc, Boolean create) {
  UInt32 max = (StrLen(title) + StrLen(desc)) * 3 + 400;
  char *b = MemPtrNew(max), num[16];
  if (!b) return NULL;
  StrCopy(b, "{\"title\":\"");
  jsonText(b, max - 300, title);
  StrCat(b, "\",\"type\":\"plain\",\"description\":\"");
  jsonText(b, max - 200, desc);
  StrCat(b, "\",\"order\":");
  StrPrintF(num, "%ld", create ? 999L : (long)d->order);
  StrCat(b, num);
  StrCat(b, ",\"duedate\":");
  jsonIso(b, d->due);
  if (!create) {
    StrCat(b, ",\"owner\":\"");
    jsonText(b, max - 20, d->owner);
    StrCat(b, "\",\"done\":");
    jsonIso(b, d->done);
  }
  StrCat(b, "}");
  return b;
}

static void sendCard(DeckHdr *d, const char *title, const char *desc) {
  char name[24], path[96], *body;
  if (d->flags & DECK_LOCAL) {   // still to be created: (re)write the creation with the current stack and text
    StrPrintF(name, "deck_n%lu", d->id);
    StrPrintF(path, API "/boards/%lu/stacks/%lu/cards", d->board, d->stack);
    if ((body = cardBody(d, title, desc, true)) != NULL) { apiFile(name, "POST", path, body); MemPtrFree(body); }
    return;
  }
  StrPrintF(name, "deck_c%lu", d->id);
  StrPrintF(path, API "/boards/%lu/stacks/%lu/cards/%lu", d->board, d->stack, d->id);
  if ((body = cardBody(d, title, desc, false)) != NULL) { apiFile(name, "PUT", path, body); MemPtrFree(body); }
}

static void sendMove(DeckHdr *d) {
  char name[24], path[110], body[60];
  StrPrintF(name, "deck_a%lu_mv", d->id);
  StrPrintF(path, API "/boards/%lu/stacks/%lu/cards/%lu/reorder", d->board, d->srvStack, d->id);
  StrPrintF(body, "{\"order\":999,\"stackId\":%lu}", d->stack);
  if (d->stack == d->srvStack) apiDrop(name);
  else apiFile(name, "PUT", path, body);
}

static void sendDelete(DeckHdr *d) {
  char name[24], path[110];
  if (d->flags & DECK_LOCAL) { StrPrintF(name, "deck_n%lu", d->id); apiDrop(name); return; }
  StrPrintF(name, "deck_c%lu", d->id); apiDrop(name);
  StrPrintF(name, "deck_a%lu_mv", d->id); apiDrop(name);
  StrPrintF(name, "deck_d%lu", d->id);
  StrPrintF(path, API "/boards/%lu/stacks/%lu/cards/%lu", d->board, d->srvStack, d->id);
  apiFile(name, "DELETE", path, NULL);
}

static void nowIso(char *out) {
  DateTimeType t;
  Int32 off = (Int32)PrefGetPreference(prefTimeZone) + (Int32)PrefGetPreference(prefDaylightSavingAdjustment);
  TimSecondsToDateTime(TimGetSeconds() - off * 60, &t);   // Palm keeps local time; Deck wants UTC
  StrPrintF(out, "%04u-%02u-%02uT%02u:%02u:%02u+00:00", t.year, t.month, t.day, t.hour, t.minute, t.second);
}

// ------------------------------------------------------------------ drawing
static void setTrigger(void) {
  FormType *frm = FrmGetActiveForm();
  ControlType *c = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, BoardTrigger));
  static char label[24];
  RectangleType r;
  StrNCopy(label, nBoards ? boardNames[curBoard] : "No boards", 20);
  label[20] = 0;
  CtlSetLabel(c, label);
  FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, BoardTrigger), &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, BoardTrigger), gW - r.extent.x - 4, r.topLeft.y);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, BoardList), gW - 100, 1);
}

static void placeButtons(void) {
  FormType *frm = FrmGetActiveForm();
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, DetailsButton), 36, gH - 13);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, MoveButton), 81, gH - 13);
}

static void shortDate(const char *iso, char *out) {   // "2026-12-14T..." -> 12/14 or 14.12.
  DateFormatType f = (DateFormatType)PrefGetPreference(prefDateFormat);
  UInt16 m, d;
  out[0] = 0;
  if (!iso || StrLen(iso) < 10) return;
  m = (iso[5] - '0') * 10 + (iso[6] - '0');
  d = (iso[8] - '0') * 10 + (iso[9] - '0');
  if (f == dfDMYWithDots || f == dfDMYWithSlashes || f == dfDMYWithDashes || f == dfDMYLong || f == dfDMYLongWithDot || f == dfDMYLongNoDay || f == dfDMYLongWithComma)
    StrPrintF(out, "%u.%u.", d, m);
  else StrPrintF(out, "%u/%u", m, d);
}

static void drawRow(UInt16 r, Coord y) {
  MemHandle h;
  DeckHdr *d = rec(rows[r].rec, &h);
  RectangleType box;
  char date[12], t[64];
  Coord x;
  if (!d) return;
  if (rows[r].type == DECK_STACK) {
    G_Text(recTitle(d), 2, y + 1, boldFont, false);
    RctSetRectangle(&box, 2, y + ROWH - 1, gW - 4, 1);
    WinDrawRectangle(&box, 0);
  } else {
    RctSetRectangle(&box, 4, y + 2, 9, 9);
    WinDrawRectangleFrame(simpleFrame, &box);
    if (d->done[0]) {   // check mark
      WinDrawLine(5, y + 6, 7, y + 9); WinDrawLine(7, y + 9, 12, y + 2);
      WinDrawLine(5, y + 7, 7, y + 10); WinDrawLine(7, y + 10, 12, y + 3);
    }
    shortDate(d->due, date);
    StrNCopy(t, recTitle(d), 63);
    t[63] = 0;
    { Int16 w = gW - 20 - (date[0] ? G_TextW(date, stdFont) + 6 : 0);
      Int16 len = StrLen(t);
      Boolean fits;
      FntSetFont(stdFont);
      FntCharsInWidth(t, &w, &len, &fits);
      t[len] = 0; }
    G_Text(t, 18, y + 1, stdFont, false);
    if (date[0]) G_Text(date, gW - 3 - G_TextW(date, stdFont), y + 1, stdFont, false);
    for (x = 18; x < gW - 3; x += 2) WinDrawPixel(x, y + ROWH - 1);
    if (r == sel) { RctSetRectangle(&box, 16, y, gW - 18, ROWH - 1); WinInvertRectangle(&box, 0); }
  }
  MemHandleUnlock(h);
}

// the stacks as tabs: at most five at a time, the shown one black; with more, the window follows it
static UInt16 tabFirst, tabN;
static Coord tabW;
static void drawTabs(void) {
  RectangleType r;
  UInt16 i;
  char t[48];
  tabN = nStacks < 5 ? nStacks : 5;
  if (curStack < tabFirst) tabFirst = curStack;
  if (curStack >= tabFirst + tabN) tabFirst = curStack - tabN + 1;
  if (tabFirst + tabN > nStacks) tabFirst = nStacks - tabN;
  tabW = tabN ? (gW - 4) / tabN : gW;
  for (i = 0; i < tabN; i++) {
    UInt16 s = tabFirst + i;
    Coord x = 2 + i * tabW, w;
    Boolean on = s == curStack;
    FontID f = on ? boldFont : stdFont;
    Int16 len, room = tabW - 4;
    Boolean fits;
    StrPrintF(t, "%s %u", stackNames[s], stackCount[s]);
    if (G_TextW(t, f) > room) {   // a long name: shorten the name, keep the count
      char c[8];
      StrPrintF(c, " %u", stackCount[s]);
      StrCopy(t, stackNames[s]);
      len = StrLen(t);
      room -= G_TextW(c, f) + G_TextW("\x85", f);
      FntSetFont(f);
      FntCharsInWidth(t, &room, &len, &fits);
      t[len] = 0;
      StrCat(t, "\x85");
      StrCat(t, c);
    }
    w = G_TextW(t, f);
    if (on) { RctSetRectangle(&r, x, 15, tabW - 1, TABH); WinDrawRectangle(&r, 3); RctSetRectangle(&r, x, 15 + TABH - 4, tabW - 1, 4); WinDrawRectangle(&r, 0); }
    G_Text(t, x + (tabW - w) / 2, 16, f, on);
  }
  if (tabFirst > 0) G_Text("\x8b", 0, 16, boldFont, false);                            // more to the left
  if (tabFirst + tabN < nStacks) G_Text("\x9b", gW - 4, 16, boldFont, false);          // more to the right
  RctSetRectangle(&r, 0, 15 + TABH, gW, 2);
  WinDrawRectangle(&r, 0);
}

static UInt16 pages(void) { return nRows ? (nRows + perPage - 1) / perPage : 1; }

static void draw(void) {
  UInt16 r;
  char pg[16];
  G_FitForm();
  setTrigger();
  placeButtons();
  G_Clear();
  listY = 15 + TABH + 3;
  listH = gH - 15 - listY;
  perPage = listH / ROWH;
  if (perPage < 1) perPage = 1;
  if (top >= nRows) top = 0;
  if (!nBoards) {
    G_Text("No Deck boards yet.", 6, 30, boldFont, false);
    G_Text("Sync in the Nextcloud app first", 6, 44, stdFont, false);
    G_Text("(menu: Sync with Nextcloud).", 6, 56, stdFont, false);
    return;
  }
  drawTabs();
  if (!nRows) G_Text(nStacks ? "No cards here. New adds one." : "This board has no lists yet.", 6, listY + 6, stdFont, false);
  for (r = top; r < nRows && r < top + perPage; r++) drawRow(r, listY + (r - top) * ROWH);
  // the pager in the button row: arrows either side of the page number
  StrPrintF(pg, "%u/%u", top / perPage + 1, pages());
  { Coord w = G_TextW(pg, boldFont), x = gW - 14 - w;
    G_Text("\x8b", x - 10, gH - 12, boldFont, false);
    G_Text(pg, x, gH - 12, boldFont, false);
    G_Text("\x9b", gW - 8, gH - 12, boldFont, false); }
}

// ------------------------------------------------------------------ actions
static void toggleDone(UInt16 r) {
  MemHandle h;
  DeckHdr *d = rec(rows[r].rec, &h), hd;
  char *title, *desc;
  if (!d) return;
  hd = *d;
  title = MemPtrNew(StrLen(recTitle(d)) + 1); StrCopy(title, recTitle(d));
  desc = MemPtrNew(StrLen(recDesc(d)) + 1); StrCopy(desc, recDesc(d));
  MemHandleUnlock(h);
  if (hd.flags & DECK_LOCAL) { MemPtrFree(title); MemPtrFree(desc); return; }   // not on the server yet
  if (hd.done[0]) hd.done[0] = 0; else nowIso(hd.done);
  recWrite(rows[r].rec, &hd, title, desc);
  sendCard(&hd, title, desc);
  MemPtrFree(title); MemPtrFree(desc);
}

static UInt16 pickStack(UInt16 current) {   // popup list of the board's stacks; returns index or 0xffff
  FormType *frm = FrmGetActiveForm();
  ListType *l = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, StackList));
  Int16 i;
  if (!nStacks) return 0xffff;
  LstSetListChoices(l, stackPtrs, nStacks);
  LstSetHeight(l, nStacks < 8 ? nStacks : 8);
  LstSetSelection(l, current < nStacks ? current : 0);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, StackList), gW / 2 - 45, 40);
  i = LstPopupList(l);
  return i < 0 ? 0xffff : (UInt16)i;
}

static UInt16 stackIndex(UInt32 id) {
  UInt16 i;
  for (i = 0; i < nStacks; i++) if (stackIds[i] == id) return i;
  return 0;
}

static void moveCard(UInt16 r) {
  MemHandle h;
  DeckHdr *d = rec(rows[r].rec, &h), hd;
  char *title, *desc;
  UInt16 s;
  if (!d) return;
  hd = *d;
  title = MemPtrNew(StrLen(recTitle(d)) + 1); StrCopy(title, recTitle(d));
  desc = MemPtrNew(StrLen(recDesc(d)) + 1); StrCopy(desc, recDesc(d));
  MemHandleUnlock(h);
  s = pickStack(stackIndex(hd.stack));
  if (s != 0xffff && stackIds[s] != hd.stack) {
    hd.stack = stackIds[s];
    recWrite(rows[r].rec, &hd, title, desc);
    if (hd.flags & DECK_LOCAL) sendCard(&hd, title, desc);
    else sendMove(&hd);
  }
  MemPtrFree(title); MemPtrFree(desc);
}

// ------------------------------------------------------------------ card form (new and details)
static Int16 editRec = -1;    // record being edited, -1 for a new card
static UInt16 editStack;

static void setField(FormType *frm, UInt16 id, const char *text) {
  FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, id));
  MemHandle h = MemHandleNew(StrLen(text) + 1), old = FldGetTextHandle(f);
  StrCopy(MemHandleLock(h), text);
  MemHandleUnlock(h);
  FldSetTextHandle(f, h);
  if (old) MemHandleFree(old);
}

static const char *fieldText(FormType *frm, UInt16 id) {
  const char *t = FldGetTextPtr(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, id)));
  return t ? t : "";
}

static void updateBar(FormType *frm) {
  FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardDesc));
  UInt16 pos, h, fh;
  FldGetScrollValues(f, &pos, &h, &fh);
  SclSetScrollBar(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardDescBar)), pos, 0, h > fh ? h - fh : 0, fh - 1);
}

static void setStackLabel(FormType *frm) {
  ListType *l = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardStackList));
  LstSetListChoices(l, stackPtrs, nStacks);
  LstSetHeight(l, nStacks < 6 ? nStacks : 6);
  LstSetSelection(l, editStack);
  CtlSetLabel(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardStackTrig)), nStacks ? stackNames[editStack] : "-");
}

static void saveCard(FormType *frm) {
  const char *title = fieldText(frm, CardTitle), *desc = fieldText(frm, CardDesc);
  DeckHdr hd;
  if (!title[0]) return;
  if (editRec < 0) {
    UInt16 at = dmMaxRecordIndex;
    MemHandle h;
    MemSet(&hd, sizeof(hd), 0);
    hd.type = DECK_CARD;
    hd.flags = DECK_LOCAL;
    hd.id = TimGetSeconds();
    hd.board = boardIds[curBoard];
    hd.stack = hd.srvStack = stackIds[editStack];
    hd.order = 999;
    if ((h = DmNewRecord(db, &at, sizeof(DeckHdr) + 2)) == NULL) return;
    DmReleaseRecord(db, at, true);
    recWrite(at, &hd, title, desc);
    sendCard(&hd, title, desc);
  } else {
    MemHandle h;
    DeckHdr *d = rec(editRec, &h);
    UInt32 oldStack;
    if (!d) return;
    hd = *d;
    MemHandleUnlock(h);
    oldStack = hd.stack;
    hd.stack = stackIds[editStack];
    recWrite(editRec, &hd, title, desc);
    sendCard(&hd, title, desc);
    if (!(hd.flags & DECK_LOCAL) && hd.stack != oldStack) sendMove(&hd);
  }
}

static Boolean CardHandler(EventType *e) {
  FormType *frm = FrmGetActiveForm();
  switch (e->eType) {
    case frmOpenEvent: {
      char info[40] = "";
      if (editRec >= 0) {
        MemHandle h;
        DeckHdr *d = rec(editRec, &h);
        if (d) {
          char date[12];
          setField(frm, CardTitle, recTitle(d));
          setField(frm, CardDesc, recDesc(d));
          editStack = stackIndex(d->stack);
          shortDate(d->due, date);
          if (date[0]) { StrCopy(info, "Due "); StrCat(info, date); }
          if (d->done[0]) StrCat(info, info[0] ? "  Done" : "Done");
          if (d->flags & DECK_LOCAL) StrCat(info, info[0] ? "  (not sent yet)" : "(not sent yet)");
          MemHandleUnlock(h);
        }
        FrmSetTitle(frm, "Card");
      } else {
        FrmSetTitle(frm, "New card");
        FrmHideObject(frm, FrmGetObjectIndex(frm, CardDelete));
      }
      FrmCopyLabel(frm, CardInfo, info);
      setStackLabel(frm);
#ifdef SIMTEST
      if (editRec < 0) setField(frm, CardTitle, "Kindle video");
#endif
      G_FitForm();
      G_Clear();
      FrmSetFocus(frm, FrmGetObjectIndex(frm, CardTitle));
      updateBar(frm);
      return true;
    }
    case popSelectEvent:
      if (e->data.popSelect.controlID == CardStackTrig) {
        editStack = e->data.popSelect.selection;
        setStackLabel(frm);
        return false;   // let the trigger show the new label
      }
      break;
    case fldChangedEvent:
      updateBar(frm);
      break;
    case sclRepeatEvent: {
      FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardDesc));
      Int16 d = e->data.sclRepeat.newValue - e->data.sclRepeat.value;
      if (d > 0) FldScrollField(f, d, winDown); else if (d < 0) FldScrollField(f, -d, winUp);
      return false;
    }
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case CardOK: saveCard(frm); FrmGotoForm(MainForm); return true;
        case CardCancel: FrmGotoForm(MainForm); return true;
        case CardDelete:
          if (editRec >= 0 && FrmAlert(DeleteAlert) == 0) {
            MemHandle h;
            DeckHdr *d = rec(editRec, &h);
            if (d) { DeckHdr hd = *d; MemHandleUnlock(h); sendDelete(&hd); DmRemoveRecord(db, editRec); }
            sel = 0xffff;
            FrmGotoForm(MainForm);
          }
          return true;
      }
      break;
    default:
      break;
  }
  return false;
}

static void openCard(Int16 recIdx) {
  editRec = recIdx;
  editStack = 0;
  if (recIdx < 0) editStack = curStack;   // a new card goes into the stack shown
  FrmGotoForm(CardForm);
}

// ------------------------------------------------------------------ main form
static void showStack(UInt16 s) {
  if (s >= nStacks) return;
  prefs.stack = stackIds[s];
  top = 0; sel = 0xffff;
  loadRows();
  draw();
}

static void page(Int16 dir) {   // dir -1 back, 1 on; past the last page comes the next stack
  if (dir > 0) {
    if (top + perPage < nRows) { top += perPage; draw(); }
    else if (curStack + 1 < nStacks) showStack(curStack + 1);
  } else {
    if (top) { top = top > perPage ? top - perPage : 0; draw(); }
    else if (curStack > 0) { showStack(curStack - 1); while (top + perPage < nRows) top += perPage; draw(); }
  }
}

static void tap(Coord x, Coord y) {
  UInt16 r;
  if (y >= gH - 14) {   // the pager: left half back, right half on
    if (x > gW - 44) page(x < gW - 24 ? -1 : 1);
    return;
  }
  if (y >= 15 && y < 15 + TABH + 2) {   // a tab; the edges scroll when there are more stacks
    if (tabFirst > 0 && x < 5) { showStack(tabFirst - 1); return; }
    if (tabFirst + tabN < nStacks && x >= gW - 5) { showStack(tabFirst + tabN); return; }
    if (tabW > 0) showStack(tabFirst + (x - 2) / tabW);
    return;
  }
  if (y < listY || y >= listY + perPage * ROWH) return;
  r = top + (y - listY) / ROWH;
  if (r >= nRows) return;
  if (x < 16) { toggleDone(r); sel = r; draw(); return; }
  if (sel == r) { openCard(rows[r].rec); return; }   // second tap opens it
  sel = r;
  draw();
}

static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent:
      loadBoards();
      loadRows();
      draw();
      return true;
    case frmUpdateEvent:
      draw();
      return true;
    case winDisplayChangedEvent:
      draw();
      return true;
    case penDownEvent:
      if (e->screenY >= 14) { tap(e->screenX, e->screenY); return e->screenY < gH - 14; }
      break;
    case popSelectEvent:
      if (e->data.popSelect.listID == BoardList) {
        curBoard = e->data.popSelect.selection;
        prefs.board = boardIds[curBoard];
        prefs.stack = 0;   // the board's first list
        top = 0; sel = 0xffff;
        loadRows();
        draw();
        return true;
      }
      break;
    case ctlEnterEvent:
      if (e->data.ctlEnter.controlID == BoardTrigger) {
        FormType *frm = FrmGetActiveForm();
        ListType *l = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, BoardList));
        LstSetListChoices(l, boardPtrs, nBoards);
        LstSetHeight(l, nBoards < 8 ? nBoards : 8);
        LstSetSelection(l, curBoard);
      }
      break;
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case NewButton: if (nBoards && nStacks) openCard(-1); return true;
        case DetailsButton: if (sel < nRows) openCard(rows[sel].rec); else FrmAlert(NoCardAlert); return true;
        case MoveButton: if (sel < nRows) { moveCard(sel); loadRows(); draw(); } else FrmAlert(NoCardAlert); return true;
      }
      break;
    case keyDownEvent:
      if (e->data.keyDown.chr == vchrPageDown || e->data.keyDown.chr == vchrNextField) { page(1); return true; }
      if (e->data.keyDown.chr == vchrPageUp || e->data.keyDown.chr == vchrPrevField) { page(-1); return true; }
      break;
    case menuEvent:
      if (e->data.menu.itemID == aboutCmd) { FrmAlert(AboutAlert); return true; }
      if (e->data.menu.itemID == syncCmd) {   // the Nextcloud app syncs and returns to its own screen
        LocalID id = DmFindDatabase(0, "Nextcloud");
        if (id) SysUIAppSwitch(0, id, sysAppLaunchCmdNormalLaunch, NULL);
        return true;
      }
      break;
    default:
      break;
  }
  return false;
}

static Boolean AppHandleEvent(EventType *e) {
  if (e->eType == frmLoadEvent) {
    UInt16 id = e->data.frmLoad.formID;
    FormType *frm = FrmInitForm(id);
    FrmSetActiveForm(frm);
    FrmSetEventHandler(frm, id == MainForm ? MainHandler : CardHandler);
    return true;
  }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  Err err;
  UInt16 size = sizeof(prefs);
  if (cmd == sysAppLaunchCmdNormalLaunch) {
    if (PrefGetAppPreferences(CREATOR, 0, &prefs, &size, true) == noPreferenceFound || size != sizeof(prefs)) { prefs.board = 0; prefs.stack = 0; }
    if (!openDB()) return 0;
    FrmGotoForm(MainForm);
    do {
      EvtGetEvent(&e, evtWaitForever);
      if (SysHandleEvent(&e)) continue;
      if (MenuHandleEvent(NULL, &e, &err)) continue;
      if (AppHandleEvent(&e)) continue;
      FrmDispatchEvent(&e);
    } while (e.eType != appStopEvent);
    PrefSetAppPreferences(CREATOR, 0, 1, &prefs, sizeof(prefs), true);
    FrmCloseAllForms();
    DmCloseDatabase(db);
  }
  return 0;
}
