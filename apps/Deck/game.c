// Deck: Nextcloud Deck on the Kindle (design "Deck, again" B and C). Two views, switched with the button
// in the bottom row:
//   Columns (B): the board's lists side by side, two at a time, cards as boxes with their whole title (three
//                lines) and due date; ‹ › or the hard buttons page across. "+ n more" opens that list in
//   List (C):    every list under its heading with the count; a tap on a heading folds it; cards with a check
//                box (done), the title and the due date; paged.
// A card: tap to pick it, tap again for its details. The board is picked in the title.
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

typedef struct { UInt32 board, stack; UInt8 list, pad[3]; } Prefs;   // board, list (column) and view shown last
static Prefs prefs;

static DmOpenRef db;
static UInt32 boardIds[MAXB];
static char boardNames[MAXB][48];
static char *boardPtrs[MAXB];
static UInt16 nBoards, curBoard;

// the current board: its cards grouped by list (record indexes), and the rows of the list view
typedef struct { UInt16 rec; UInt8 type, stack; } Row;
static UInt16 cards[MAXROWS], cstart[MAXS];
static Row rows[MAXROWS + MAXS];
static UInt16 nCards, nRows, top, sel = 0xffff;   // sel: a record index
static UInt32 folded;                              // list view: folded lists (bit per list)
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

static void buildRows(void) {   // list view: headings, and the cards of lists that are open
  UInt16 st, k;
  nRows = 0;
  for (st = 0; st < nStacks; st++) {
    rows[nRows].type = DECK_STACK; rows[nRows].stack = (UInt8)st; rows[nRows].rec = 0; nRows++;
    if (folded & (1UL << st)) continue;
    for (k = 0; k < stackCount[st]; k++) { rows[nRows].type = DECK_CARD; rows[nRows].stack = (UInt8)st; rows[nRows].rec = cards[cstart[st] + k]; nRows++; }
  }
}

static void loadRows(void) {
  UInt16 i, n = DmNumRecords(db), st;
  MemHandle h;
  DeckHdr *d;
  UInt32 b = nBoards ? boardIds[curBoard] : 0;
  nCards = nStacks = 0;
  for (i = 0; i < n && nStacks < MAXS; i++) {   // the board's lists in their order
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
  for (st = 0; st < nStacks; st++) if (stackIds[st] == prefs.stack) curStack = st;
  // the cards, list by list (a card moved here sits in another list's run of records, so look at all of them)
  for (st = 0; st < nStacks; st++) {
    cstart[st] = nCards;
    for (i = 0; i < n && nCards < MAXROWS; i++) {
      if ((d = rec(i, &h)) == NULL) continue;
      if (d->type == DECK_CARD && d->board == b && d->stack == stackIds[st]) { cards[nCards++] = i; stackCount[st]++; }
      MemHandleUnlock(h);
    }
  }
  buildRows();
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

static void check(Coord x, Coord y) {   // a check mark in a 9 x 9 box at x, y
  WinDrawLine(x + 1, y + 4, x + 3, y + 7); WinDrawLine(x + 3, y + 7, x + 8, y);
  WinDrawLine(x + 1, y + 5, x + 3, y + 8); WinDrawLine(x + 3, y + 8, x + 8, y + 1);
}

static void fitText(char *t, Coord w, FontID f) {   // cut to the width, with an ellipsis
  Int16 len = StrLen(t), ww = w;
  Boolean fits;
  FntSetFont(f);
  if (FntCharsWidth(t, len) <= w) return;
  ww = w - FntCharWidth('\x85');
  FntCharsInWidth(t, &ww, &len, &fits);
  t[len] = '\x85'; t[len + 1] = 0;
}

// ---- list view (C)
static void drawRow(UInt16 r, Coord y) {
  MemHandle h;
  DeckHdr *d;
  RectangleType box;
  char date[12], t[72];
  Coord x;
  if (rows[r].type == DECK_STACK) {
    UInt16 st = rows[r].stack;
    Boolean shut = (folded & (1UL << st)) != 0;
    StrPrintF(t, "%u", stackCount[st]);
    G_Text(t, gW - 3 - G_TextW(t, stdFont), y + 2, stdFont, false);
    { Coord i;   // a small triangle: pointing right when folded, down when open
      for (i = 0; i < 4; i++) {
        if (shut) WinDrawLine(3 + i, y + 3 + i, 3 + i, y + 9 - i);
        else WinDrawLine(2 + i, y + 4 + i, 8 - i, y + 4 + i);
      } }
    StrNCopy(t, stackNames[st], 60); t[60] = 0;
    fitText(t, gW - 34, boldFont);
    G_Text(t, 12, y + 2, boldFont, false);
    RctSetRectangle(&box, 2, y + ROWH - 2, gW - 4, 2);
    WinDrawRectangle(&box, 0);
    return;
  }
  if ((d = rec(rows[r].rec, &h)) == NULL) return;
  RctSetRectangle(&box, 4, y + 2, 9, 9);
  WinDrawRectangleFrame(simpleFrame, &box);
  if (d->done[0]) check(4, y + 2);
  shortDate(d->due, date);
  StrNCopy(t, recTitle(d), 63); t[63] = 0;
  fitText(t, gW - 22 - (date[0] ? G_TextW(date, stdFont) + 6 : 0), stdFont);
  G_Text(t, 18, y + 1, stdFont, false);
  if (date[0]) G_Text(date, gW - 3 - G_TextW(date, stdFont), y + 1, stdFont, false);
  for (x = 18; x < gW - 3; x += 2) WinDrawPixel(x, y + ROWH - 1);
  if (rows[r].rec == sel) { RctSetRectangle(&box, 16, y, gW - 18, ROWH - 1); WinInvertRectangle(&box, 0); }
  MemHandleUnlock(h);
}

// ---- columns (B)
#define PEEK 22                          // on its side: three lists, and this much of the next one
static UInt16 cols = 2;                  // lists side by side: 2 upright, 3 when the screen is on its side
static Coord colW, colY;
static UInt16 colFirst;                  // the first list shown
static UInt16 hitRec[40], nHit;          // what was drawn where, for taps
static RectangleType hitBox[40];
static UInt16 moreStack[4];              // by column; the fourth is the one only peeking in
static Coord moreY[4];

static UInt16 wrapLines(const char *t, Coord w, UInt16 maxLines, UInt16 *starts, UInt16 *lens) {
  UInt16 n = 0, off = 0, len = StrLen(t);
  FntSetFont(stdFont);
  while (off < len && n < maxLines) {
    UInt16 k = FntWordWrap(t + off, w);
    if (!k) break;
    starts[n] = off; lens[n] = k;
    while (lens[n] && (t[off + lens[n] - 1] == ' ' || t[off + lens[n] - 1] == '\n')) lens[n]--;
    off += k; n++;
  }
  if (off < len && n) lens[n - 1] = 0xffff;   // more: the last line ends with an ellipsis
  return n;
}

static void drawColumn(UInt16 col, UInt16 st) {
  Coord x = 2 + col * (colW + 4), y = colY, bottom = gH - 16;
  RectangleType box;
  char t[48];
  UInt16 k;
  StrPrintF(t, "%u", stackCount[st]);
  G_Text(t, x + colW - G_TextW(t, stdFont), 15, stdFont, false);
  StrNCopy(t, stackNames[st], 40); t[40] = 0;
  fitText(t, colW - G_TextW("000", stdFont), boldFont);
  G_Text(t, x, 15, boldFont, false);
  RctSetRectangle(&box, x, 27, colW, 2);
  WinDrawRectangle(&box, 0);
  moreStack[col] = 0xffff;
  for (k = 0; k < stackCount[st]; k++) {
    MemHandle h;
    DeckHdr *d = rec(cards[cstart[st] + k], &h);
    UInt16 starts[3], lens[3], n, i;
    char date[12];
    Coord hgt;
    if (!d) continue;
    n = wrapLines(recTitle(d), colW - 8 - (d->done[0] ? 11 : 0), 3, starts, lens);
    shortDate(d->due, date);
    hgt = 4 + (n ? n : 1) * 11 + (date[0] ? 10 : 0);
    if (y + hgt > bottom - (k + 1 < stackCount[st] ? 12 : 0)) {   // no room: say how many are left
      MemHandleUnlock(h);
      StrPrintF(t, "+ %u more \xbb", stackCount[st] - k);
      G_Text(t, x + 2, y, boldFont, false);
      moreStack[col] = st; moreY[col] = y;
      break;
    }
    RctSetRectangle(&box, x, y, colW, hgt);
    WinDrawRectangleFrame(roundFrame, &box);
    if (d->done[0]) { RctSetRectangle(&box, x + colW - 12, y + 3, 9, 9); WinDrawRectangleFrame(simpleFrame, &box); check(x + colW - 12, y + 3); }
    for (i = 0; i < n; i++) {
      char line[80];
      UInt16 L = lens[i] == 0xffff ? StrLen(recTitle(d)) - starts[i] : lens[i];
      if (L > 78) L = 78;
      MemMove(line, recTitle(d) + starts[i], L); line[L] = 0;
      if (lens[i] == 0xffff) fitText(line, colW - 8 - (d->done[0] ? 11 : 0), stdFont);
      G_Text(line, x + 3, y + 2 + i * 11, stdFont, false);
    }
    if (date[0]) { StrPrintF(t, "bis %s", date); G_Text(t, x + 3, y + 2 + n * 11, stdFont, false); }
    if (cards[cstart[st] + k] == sel) { RctSetRectangle(&box, x + 1, y + 1, colW - 2, hgt - 2); WinInvertRectangle(&box, 3); }
    if (nHit < 40) { hitRec[nHit] = cards[cstart[st] + k]; RctSetRectangle(&hitBox[nHit], x, y, colW, hgt); nHit++; }
    MemHandleUnlock(h);
    y += hgt + 3;
  }
  if (!stackCount[st]) G_Text("No cards", x + 2, y, stdFont, false);
}

static UInt16 pages(void) {
  if (!prefs.list) return nStacks ? (nStacks + cols - 1) / cols : 1;
  return nRows ? (nRows + perPage - 1) / perPage : 1;
}
static UInt16 pageNow(void) { return prefs.list ? top / perPage : colFirst / cols; }

static void draw(void) {
  UInt16 r;
  char pg[16];
  FormType *frm = FrmGetActiveForm();
  G_FitForm();
  setTrigger();
  placeButtons();
  CtlSetLabel(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, DetailsButton)), prefs.list ? "Columns" : "List");
  G_Clear();
  if (!nBoards) {
    G_Text("No Deck boards yet.", 6, 30, boldFont, false);
    G_Text("Sync in the Nextcloud app first", 6, 44, stdFont, false);
    G_Text("(menu: Sync with Nextcloud).", 6, 56, stdFont, false);
    return;
  }
  if (!nStacks) { G_Text("This board has no lists yet.", 6, 30, stdFont, false); return; }
  if (prefs.list) {
    listY = 15;
    listH = gH - 15 - listY;
    perPage = listH / ROWH;
    if (perPage < 1) perPage = 1;
    if (top >= nRows) top = 0;
    for (r = top; r < nRows && r < top + perPage; r++) drawRow(r, listY + (r - top) * ROWH);
  } else {
    cols = gW > 300 ? 3 : 2;
    colW = cols == 3 ? (gW - 4 - cols * 4 - PEEK) / cols : (gW - 4 - (cols - 1) * 4) / cols;
    colFirst -= colFirst % cols;
    colY = 31;
    if (colFirst >= nStacks) colFirst = 0;
    nHit = 0;
    for (r = 0; r < cols + (cols == 3) && colFirst + r < nStacks; r++) drawColumn(r, colFirst + r);   // the one past the edge is cut off
    for (; r < 4; r++) moreStack[r] = 0xffff;
  }
  // the pager in the button row
  StrPrintF(pg, "%u/%u", pageNow() + 1, pages());
  { Coord w = G_TextW(pg, boldFont), x = gW - 14 - w;
    G_Text("\x8b", x - 10, gH - 12, boldFont, false);
    G_Text(pg, x, gH - 12, boldFont, false);
    G_Text("\x9b", gW - 8, gH - 12, boldFont, false); }
}

// ------------------------------------------------------------------ actions
static void toggleDone(UInt16 r) {   // r: record index
  MemHandle h;
  DeckHdr *d = rec(r, &h), hd;
  char *title, *desc;
  if (!d) return;
  hd = *d;
  title = MemPtrNew(StrLen(recTitle(d)) + 1); StrCopy(title, recTitle(d));
  desc = MemPtrNew(StrLen(recDesc(d)) + 1); StrCopy(desc, recDesc(d));
  MemHandleUnlock(h);
  if (hd.flags & DECK_LOCAL) { MemPtrFree(title); MemPtrFree(desc); return; }   // not on the server yet
  if (hd.done[0]) hd.done[0] = 0; else nowIso(hd.done);
  recWrite(r, &hd, title, desc);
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

static void moveCard(UInt16 r) {   // r: record index
  MemHandle h;
  DeckHdr *d = rec(r, &h), hd;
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
    recWrite(r, &hd, title, desc);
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

// the card form over the whole screen: title and description as wide as it, the description down to the
// buttons, which sit on the bottom edge
static void fitCard(FormType *frm) {
  RectangleType r;
  FieldType *f;
  UInt16 i;
  Coord bottom = gH - 16;
  f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardTitle));
  FldGetBounds(f, &r); r.extent.x = gW - r.topLeft.x - 2; FldSetBounds(f, &r);
  f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardDesc));
  FldGetBounds(f, &r); r.extent.x = gW - r.topLeft.x - 11;
  if (bottom - r.topLeft.y > 40) r.extent.y = (bottom - r.topLeft.y) / 11 * 11;
  FldSetBounds(f, &r);
  i = FrmGetObjectIndex(frm, CardDescBar);
  r.topLeft.x = gW - 8; r.extent.x = 7;
  FrmSetObjectBounds(frm, i, &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, CardOK), 1, gH - 13);
  FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, CardOK), &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, CardCancel), r.topLeft.x + r.extent.x + 5, gH - 13);
  FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, CardCancel), &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, CardDelete), r.topLeft.x + r.extent.x + 5, gH - 13);
  FrmGetObjectBounds(frm, FrmGetObjectIndex(frm, CardDelete), &r);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, CardEdit), r.topLeft.x + r.extent.x + 5, gH - 13);
}


// ------------------------------------------------------------------ the description as Markdown (Deck stores Markdown)
// A card opens with its description drawn: headings, **bold**, lists, numbered lists, check boxes (tap to tick,
// saved at once), quotes, rules, `code`, [links](...) as underlined text, ~~struck~~. Edit shows the plain text.
static Boolean mdRead;          // the description is shown drawn, not as a field
static Int16 mdTop;             // scrolled this far (double-density points)
static Coord mdTotal;
#define MAXCB 32
static struct { RectangleType r; UInt16 line; } cbs[MAXCB];
static UInt16 ncb;
#define S_BOLD 1
#define S_UNDER 2
#define S_STRIKE 4

static void mdArea(FormType *frm, RectangleType *r) {   // the description's place, in double-density points
  FldGetBounds(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardDesc)), r);
  r->topLeft.x *= 2; r->topLeft.y *= 2; r->extent.x *= 2; r->extent.y *= 2;
}
// inline Markdown of one line: the text without the marks, and a style for each character
static UInt16 mdInline(const char *s, UInt16 n, char *out, UInt8 *sty, UInt16 max) {
  UInt16 i = 0, k = 0;
  UInt8 st = 0;
  Boolean code = false;
  while (i < n && k < max - 1) {
    char c = s[i];
    if (c == '`') { code = !code; i++; continue; }
    if (!code) {
      if ((c == '*' || c == '_') && i + 1 < n && s[i + 1] == c) { st ^= S_BOLD; i += 2; continue; }
      if (c == '~' && i + 1 < n && s[i + 1] == '~') { st ^= S_STRIKE; i += 2; continue; }
      if ((c == '*' || c == '_') && (i == 0 || s[i - 1] == ' ' || (i + 1 < n && s[i + 1] != ' '))) {   // *italic*: no italic font, the marks go
        UInt16 j = i + 1;
        while (j < n && s[j] != c) j++;
        if (j < n && j > i + 1) { i++; continue; }
      }
      if (c == '*' || c == '_') {   // the closing mark of an italic
        UInt16 j = i;
        Boolean open = false;
        while (j > 0) { j--; if (s[j] == c) { open = true; break; } }
        if (open && i > 0 && s[i - 1] != ' ') { i++; continue; }
      }
      if (c == '[') {   // [text](address): the text, underlined
        UInt16 j = i + 1;
        while (j < n && s[j] != ']') j++;
        if (j + 1 < n && s[j + 1] == '(') {
          UInt16 e = j + 2;
          while (e < n && s[e] != ')') e++;
          if (e < n) {
            UInt16 t;
            for (t = i + 1; t < j && k < max - 1; t++) { out[k] = s[t]; sty[k++] = st | S_UNDER; }
            i = e + 1;
            continue;
          }
        }
      }
    }
    out[k] = c; sty[k++] = st;
    i++;
  }
  out[k] = 0;
  return k;
}
// lays out (and draws, when draw is true) the text from x to right, starting at y; returns the height
static Coord mdFlow(const char *t, const UInt8 *sty, UInt16 n, Coord x0, Coord right, Coord y, FontID base, Boolean draw, Coord top, Coord bottom) {
  Coord x = x0, lh = 22, yy = y;
  UInt16 i = 0;
  FntSetFont(base);
  lh = FntLineHeight();
  while (i < n) {
    UInt16 j = i, w0;
    Coord ww = 0;
    while (j < n && t[j] == ' ') j++;
    w0 = j;
    while (j < n && t[j] != ' ') j++;
    { UInt16 q; for (q = i; q < j; q++) { FntSetFont((sty[q] & S_BOLD) ? (base == stdFont ? boldFont : base) : base); ww += FntCharWidth(t[q]); } }
    if (x + ww > right && x > x0) {   // the word goes to the next line, without its leading spaces
      x = x0; yy += lh; i = w0;
      ww = 0;
      { UInt16 q; for (q = i; q < j; q++) { FntSetFont((sty[q] & S_BOLD) ? (base == stdFont ? boldFont : base) : base); ww += FntCharWidth(t[q]); } }
    }
    if (draw && yy + lh > top && yy < bottom) {
      UInt16 q = i;
      Coord cx = x;
      while (q < j) {   // runs of one style
        UInt16 e = q;
        Coord rw;
        FontID f = (sty[q] & S_BOLD) ? (base == stdFont ? boldFont : base) : base;
        while (e < j && sty[e] == sty[q]) e++;
        FntSetFont(f);
        rw = FntCharsWidth(t + q, e - q);
        WinDrawChars(t + q, e - q, cx, yy);
        if (sty[q] & S_UNDER) { RectangleType u; RctSetRectangle(&u, cx, yy + lh - 3, rw, 1); WinDrawRectangle(&u, 0); }
        if (sty[q] & S_STRIKE) { RectangleType u; RctSetRectangle(&u, cx, yy + lh / 2, rw, 2); WinDrawRectangle(&u, 0); }
        cx += rw;
        q = e;
      }
    }
    x += ww;
    i = j;
  }
  return yy - y + lh;
}
static Coord mdRender(const char *d, RectangleType *a, Boolean draw) {
  Coord y = a->topLeft.y - mdTop, left = a->topLeft.x + 4, right = a->topLeft.x + a->extent.x - 6;
  Coord top = a->topLeft.y, bottom = a->topLeft.y + a->extent.y;
  UInt16 line = 0;
  Boolean code = false;
  static char out[520];
  static UInt8 sty[520];
  ncb = 0;
  while (*d) {
    const char *e = StrChr(d, '\n'), *p = d;
    UInt16 n = e ? (UInt16)(e - d) : StrLen(d), ind = 0, k;
    Coord x = left, h;
    FontID f = stdFont;
    while (ind < n && p[ind] == ' ') ind++;
    p += ind; n -= ind;
    x += (ind / 2) * 14;
    if (n >= 3 && !StrNCompare(p, "```", 3)) { code = !code; y += 4; goto next; }
    if (code) {   // a code block: as it is, a bar on the left
      UInt16 c;
      for (c = 0; c < n && c < 519; c++) { out[c] = p[c]; sty[c] = 0; }
      h = mdFlow(out, sty, n, x + 10, right, y, stdFont, draw, top, bottom);
      if (draw && y + h > top && y < bottom) { RectangleType r; RctSetRectangle(&r, x + 2, y, 3, h); WinDrawRectangle(&r, 0); }
      y += h;
      goto next;
    }
    if (n == 0) { y += 10; goto next; }
    if (n >= 3 && (p[0] == '-' || p[0] == '*' || p[0] == '_') && p[1] == p[0] && p[2] == p[0]) {   // ---
      Boolean rule = true; UInt16 c;
      for (c = 0; c < n; c++) if (p[c] != p[0] && p[c] != ' ') rule = false;
      if (rule) { if (draw && y + 12 > top && y < bottom) { RectangleType r; RctSetRectangle(&r, left, y + 8, right - left, 2); WinDrawRectangle(&r, 0); } y += 18; goto next; }
    }
    if (p[0] == '#') {   // # heading
      UInt16 lv = 0;
      while (lv < n && p[lv] == '#') lv++;
      if (lv < n && p[lv] == ' ') { f = lv <= 2 ? largeBoldFont : boldFont; p += lv + 1; n -= lv + 1; y += 6; }
    }
    if (n >= 2 && p[0] == '>' ) {   // > quote
      Coord h2;
      p += (n > 1 && p[1] == ' ') ? 2 : 1; n -= (n > 1 && p[-1] == ' ') ? 2 : 1;
      k = mdInline(p, n, out, sty, 520);
      h2 = mdFlow(out, sty, k, x + 14, right, y, stdFont, draw, top, bottom);
      if (draw && y + h2 > top && y < bottom) { RectangleType r; RctSetRectangle(&r, x + 2, y, 4, h2); WinDrawRectangle(&r, 0); }
      y += h2;
      goto next;
    }
    if (n >= 2 && (p[0] == '-' || p[0] == '*' || p[0] == '+') && p[1] == ' ') {   // a list, maybe with a check box
      p += 2; n -= 2;
      if (n >= 3 && p[0] == '[' && (p[1] == ' ' || p[1] == 'x' || p[1] == 'X') && p[2] == ']') {
        Boolean on = p[1] != ' ';
        Coord bx = x, by = y + 2;
        p += 3; n -= 3;
        if (n && p[0] == ' ') { p++; n--; }
        if (draw && y + 20 > top && y < bottom) {
          RectangleType r;
          RctSetRectangle(&r, bx, by, 16, 16); WinDrawRectangleFrame(simpleFrame, &r);
          if (on) { RctSetRectangle(&r, bx + 3, by + 3, 10, 10); WinDrawRectangle(&r, 0); }
        }
        if (ncb < MAXCB && y + 20 > top && y < bottom) { RctSetRectangle(&cbs[ncb].r, bx - 6, y - 4, right - bx + 6, 28); cbs[ncb].line = line; ncb++; }
        k = mdInline(p, n, out, sty, 520);
        if (on) { UInt16 c; for (c = 0; c < k; c++) sty[c] |= S_STRIKE; }   // done: struck through
        y += mdFlow(out, sty, k, x + 24, right, y, stdFont, draw, top, bottom);
        goto next;
      }
      if (draw && y + 20 > top && y < bottom) { RectangleType r; RctSetRectangle(&r, x + 4, y + 8, 6, 6); WinDrawRectangle(&r, 3); }
      k = mdInline(p, n, out, sty, 520);
      y += mdFlow(out, sty, k, x + 18, right, y, stdFont, draw, top, bottom);
      goto next;
    }
    { UInt16 c = 0;   // 1. numbered
      while (c < n && c < 3 && p[c] >= '0' && p[c] <= '9') c++;
      if (c && c + 1 < n && p[c] == '.' && p[c + 1] == ' ') {
        if (draw && y + 20 > top && y < bottom) { FntSetFont(stdFont); WinDrawChars(p, c + 1, x, y); }
        p += c + 2; n -= c + 2;
        k = mdInline(p, n, out, sty, 520);
        y += mdFlow(out, sty, k, x + 26, right, y, stdFont, draw, top, bottom);
        goto next;
      } }
    k = mdInline(p, n, out, sty, 520);
    y += mdFlow(out, sty, k, x, right, y, f, draw, top, bottom) + (f != stdFont ? 4 : 0);
  next:
    line++;
    if (!e) break;
    d = e + 1;
  }
  return y + mdTop - a->topLeft.y;
}
static void mdBar(FormType *frm, RectangleType *a) {   // the scroll bar in lines of 22 points
  Int16 max = mdTotal > a->extent.y ? (mdTotal - a->extent.y + 21) / 22 : 0;
  SclSetScrollBar(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardDescBar)), mdTop / 22, 0, max, a->extent.y / 22 - 1);
}
static void mdDraw(FormType *frm) {
  RectangleType a;
  UInt16 prev;
  const char *d;
  if (!mdRead) return;
  mdArea(frm, &a);
  d = fieldText(frm, CardDesc);
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  WinEraseRectangle(&a, 0);
  mdTotal = mdRender(d, &a, false);
  if (mdTop > 0 && mdTop > mdTotal - a.extent.y) mdTop = mdTotal > a.extent.y ? mdTotal - a.extent.y : 0;
  WinSetClip(&a);
  if (!d[0]) { FntSetFont(stdFont); WinDrawChars("No description. Tap Edit to write one.", 38, a.topLeft.x + 4, a.topLeft.y + 4); }
  else mdRender(d, &a, true);
  WinResetClip();
  WinSetCoordinateSystem(prev);
  mdBar(frm, &a);
}
// tick or untick the check box on line `line`, keep it in the field and save the card at once
static void mdToggle(FormType *frm, UInt16 line) {
  const char *d = fieldText(frm, CardDesc);
  UInt16 n = StrLen(d), l = 0, i = 0;
  char *c = MemPtrNew(n + 1);
  if (!c) return;
  StrCopy(c, d);
  while (i < n && l < line) { if (c[i] == '\n') l++; i++; }
  while (i < n && c[i] != '\n' && c[i] != '[') i++;
  if (i + 2 < n && c[i] == '[' && c[i + 2] == ']') {
    c[i + 1] = c[i + 1] == ' ' ? 'x' : ' ';
    setField(frm, CardDesc, c);
    if (editRec >= 0) {
      MemHandle h;
      DeckHdr *dh = rec(editRec, &h), hd;
      if (dh) {
        char *title = MemPtrNew(StrLen(recTitle(dh)) + 1);
        hd = *dh;
        if (title) StrCopy(title, recTitle(dh));
        MemHandleUnlock(h);
        if (title) { recWrite(editRec, &hd, title, c); sendCard(&hd, title, c); MemPtrFree(title); }
      }
    }
  }
  MemPtrFree(c);
  mdDraw(frm);
}
static void mdEdit(FormType *frm) {   // from the drawn text to the field, to type
  RectangleType a;
  UInt16 prev;
  mdRead = false;
  mdArea(frm, &a);
  prev = WinSetCoordinateSystem(kCoordinatesDouble); WinEraseRectangle(&a, 0); WinSetCoordinateSystem(prev);
  FrmHideObject(frm, FrmGetObjectIndex(frm, CardEdit));
  FrmShowObject(frm, FrmGetObjectIndex(frm, CardDesc));
  FrmSetFocus(frm, FrmGetObjectIndex(frm, CardDesc));
  updateBar(frm);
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
        mdRead = true; mdTop = 0;   // an existing card: its description drawn, Edit for the text
        FrmHideObject(frm, FrmGetObjectIndex(frm, CardDesc));
      } else {
        FrmSetTitle(frm, "New card");
        FrmHideObject(frm, FrmGetObjectIndex(frm, CardDelete));
        FrmHideObject(frm, FrmGetObjectIndex(frm, CardEdit));
        mdRead = false;
      }
      FrmCopyLabel(frm, CardInfo, info);
      setStackLabel(frm);
#ifdef SIMTEST
      if (editRec < 0) setField(frm, CardTitle, "Kindle video");
#endif
      G_FitForm();
      fitCard(frm);
      G_Clear();
      if (!mdRead) FrmSetFocus(frm, FrmGetObjectIndex(frm, CardTitle));
      if (mdRead) mdDraw(frm); else updateBar(frm);
      return true;
    }
    case winDisplayChangedEvent:   // Graffiti or the keyboard opened or closed
      G_FitForm();
      fitCard(frm);
      G_Clear();
      if (mdRead) mdDraw(frm); else updateBar(frm);
      return true;
    case penDownEvent:
      if (mdRead) {   // a check box in the drawn description
        UInt16 i;
        Coord x = e->screenX * 2, y = e->screenY * 2;
        for (i = 0; i < ncb; i++) if (RctPtInRectangle(x, y, &cbs[i].r)) { mdToggle(frm, cbs[i].line); return true; }
      }
      break;
    case popSelectEvent:
      if (e->data.popSelect.controlID == CardStackTrig) {
        editStack = e->data.popSelect.selection;
        setStackLabel(frm);
        return false;   // let the trigger show the new label
      }
      break;
    case fldChangedEvent:
      if (!mdRead) updateBar(frm);
      break;
    case sclRepeatEvent: {
      FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, CardDesc));
      Int16 d = e->data.sclRepeat.newValue - e->data.sclRepeat.value;
      if (mdRead) { mdTop = e->data.sclRepeat.newValue * 22; mdDraw(frm); return false; }
      if (d > 0) FldScrollField(f, d, winDown); else if (d < 0) FldScrollField(f, -d, winUp);
      return false;
    }
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case CardOK: saveCard(frm); FrmGotoForm(MainForm); return true;
        case CardCancel: FrmGotoForm(MainForm); return true;
        case CardEdit: mdEdit(frm); return true;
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
  if (recIdx < 0) {   // a new card goes into the picked card's list, or the first one shown
    MemHandle h;
    DeckHdr *d = sel != 0xffff ? rec(sel, &h) : NULL;
    if (d) { editStack = stackIndex(d->stack); MemHandleUnlock(h); }
    else editStack = prefs.list ? (top < nRows ? rows[top].stack : 0) : colFirst;
  }
  FrmGotoForm(CardForm);
}

// ------------------------------------------------------------------ main form
static void page(Int16 dir) {
  if (prefs.list) {
    if (dir > 0 && top + perPage < nRows) top += perPage;
    else if (dir < 0 && top) top = top > perPage ? top - perPage : 0;
    else return;
  } else {
    if (dir > 0 && colFirst + cols < nStacks) colFirst += cols;
    else if (dir < 0 && colFirst) colFirst = colFirst > cols ? colFirst - cols : 0;
    else return;
    prefs.stack = stackIds[colFirst];
  }
  draw();
}

static void setView(Boolean list, UInt16 openStack) {   // openStack: in the list, that list alone open and on top
  prefs.list = list;
  if (list && openStack != 0xffff) {
    UInt16 r;
    folded = 0xffffffffUL & ~(1UL << openStack);
    buildRows();
    for (r = 0, top = 0; r < nRows; r++) if (rows[r].type == DECK_STACK && rows[r].stack == openStack) { top = r; break; }
  } else if (list) { buildRows(); top = 0; }
  else { if (openStack != 0xffff) colFirst = openStack - openStack % cols; }
  draw();
}

static void pick(UInt16 recIdx, Coord x, Boolean boxHit) {
  if (boxHit) { toggleDone(recIdx); loadRows(); sel = recIdx; draw(); return; }
  if (sel == recIdx) { openCard(recIdx); return; }   // second tap opens it
  sel = recIdx;
  draw();
}

static void tap(Coord x, Coord y) {
  UInt16 r;
  if (y >= gH - 14) {   // the pager: left half back, right half on
    if (x > gW - 44) page(x < gW - 24 ? -1 : 1);
    return;
  }
  if (!prefs.list) {
    if (cols == 3 && colFirst + cols < nStacks && x >= 2 + cols * (colW + 4)) { page(1); return; }   // the peeking list
    for (r = 0; r < cols; r++)   // "+ n more": that list in the list view
      if (moreStack[r] != 0xffff && x >= 2 + r * (colW + 4) && x < 2 + r * (colW + 4) + colW && y >= moreY[r] && y < moreY[r] + 12) { setView(true, moreStack[r]); return; }
    if (y < 29) {   // a column heading: that list in the list view
      r = (x - 2) / (colW + 4);
      if (colFirst + r < nStacks) setView(true, colFirst + r);
      return;
    }
    for (r = 0; r < nHit; r++) if (RctPtInRectangle(x, y, &hitBox[r])) { pick(hitRec[r], x, false); return; }
    return;
  }
  if (y < listY || y >= listY + perPage * ROWH) return;
  r = top + (y - listY) / ROWH;
  if (r >= nRows) return;
  if (rows[r].type == DECK_STACK) {   // a heading folds or opens its list
    folded ^= 1UL << rows[r].stack;
    buildRows();
    if (top >= nRows) top = 0;
    draw();
    return;
  }
  pick(rows[r].rec, x, x < 16);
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
        colFirst = 0; folded = 0;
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
        case DetailsButton:   // the view toggle: the list with everything open, or the columns where the list was
          if (!prefs.list) folded = 0;
          setView(!prefs.list, prefs.list ? (top < nRows ? rows[top].stack : 0xffff) : 0xffff);
          return true;
        case MoveButton: if (sel != 0xffff) { moveCard(sel); loadRows(); draw(); } else FrmAlert(NoCardAlert); return true;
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
    if (PrefGetAppPreferences(CREATOR, 0, &prefs, &size, true) == noPreferenceFound || size != sizeof(prefs)) MemSet(&prefs, sizeof(prefs), 0);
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
