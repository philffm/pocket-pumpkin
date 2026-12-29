// Search: one place to find apps, settings, memos, contacts, appointments and notes. Tap a result to open its app.
// Typed on the screen itself. The results fill in source by source after a short pause, so that a big calendar never
// looks like a freeze. No helper script: everything is read in place (the databases with the Dm calls, notes from /PALM/Knowledge).
// Private records are skipped. Settings and apps are listed by name only.
#include <PalmOS.h>
#include "sections.h"
#include "DateDB.h"
#include "Datebook.h"
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define MAXR 120
#define PERGROUP 6
#define ROWH 48
#define QMAX 36

enum { G_APPS, G_SET, G_MEMO, G_ADDR, G_DATE, G_NOTE, NGROUP, G_BOOK = NGROUP, NNAME };   // books come from a helper, last
static const char *gname[NNAME] = { "Apps", "Settings", "Memo Pad", "Address Book", "Date Book", "Knowledge", "In your books" };

typedef struct {
  Boolean head;
  UInt8 grp;
  char text[44], sub[36];
  UInt32 creator;      // the app to open
  UInt16 more;         // head rows: how many more matches than shown
  char key[12];        // a book: what Reader opens it by
  UInt16 rec;          // an appointment: its record, so Date Book opens on its day
} Row;
static Row rows[MAXR];
static UInt16 nrows, page, pages, found;
static UInt16 hit = 0xFFFF;   // the result that Return opens: the first one, until the arrow keys move it
static Boolean moved, enterWait;   // moved: chosen with the arrows; enterWait: Return was pressed, the search is still under way
static char query[QMAX + 1];
static UInt16 vol = 0xffff;
static Boolean first = true;
static UInt8 step = NGROUP + 1;   // the source searched next; past NGROUP: not searching
static UInt32 typedAt;            // ticks of the last change still to be searched for (0: none)
static UInt8 openSoon;            // half seconds in which the keyboard is (re)opened: the system closes it once as an app comes up

// ------------------------------------------------------------------ matching
static Boolean has(const char *hay, const char *needle) {
  UInt16 n = StrLen(needle), l = StrLen(hay);
  for (; l >= n; hay++, l--) if (!StrNCaselessCompare(hay, needle, n)) return true;
  return false;
}
// a record is raw bytes: look at the printable runs (2+ characters) in it
static Boolean hasInBytes(const UInt8 *p, UInt32 len, UInt32 from, const char *needle) {
  char run[64];
  UInt16 n = 0;
  UInt32 i;
  for (i = from; i <= len; i++) {
    UInt8 c = i < len ? p[i] : 0;
    if (c >= 0x20 && c != 0x7f && (c < 0x80 || c >= 0xa0) && n < sizeof(run) - 1) run[n++] = (char)c;
    else {
      if (n >= 2) { run[n] = 0; if (has(run, needle)) return true; }
      n = 0;
    }
  }
  return false;
}
// the next printable run of 3+ characters at or after *pos; *pos moves past it
static Boolean nextRun(const UInt8 *p, UInt32 len, UInt32 *pos, char *out, UInt16 room) {
  UInt16 n = 0;
  UInt32 i;
  for (i = *pos; i <= len; i++) {
    UInt8 c = i < len ? p[i] : 0;
    if (c >= 0x20 && c != 0x7f && (c < 0x80 || c >= 0xa0) && n < room - 1) out[n++] = (char)c;
    else { if (n >= 3) { out[n] = 0; *pos = i + 1; return true; } n = 0; }
  }
  out[0] = 0;
  *pos = len;
  return false;
}

// ------------------------------------------------------------------ results
static Row *addHead(UInt8 g) {
  Row *r;
  if (nrows >= MAXR) return NULL;
  r = &rows[nrows++];
  MemSet(r, sizeof(Row), 0);
  r->head = true; r->grp = g;
  StrCopy(r->text, gname[g]);
  return r;
}
static Boolean addHit(Row *head, UInt8 g, const char *text, const char *sub, UInt32 creator) {
  Row *r;
  found++;
  if ((UInt16)(&rows[nrows] - head) - 1 >= PERGROUP || nrows >= MAXR) { head->more++; return false; }
  r = &rows[nrows++];
  MemSet(r, sizeof(Row), 0);
  r->grp = g; r->creator = creator;
  StrNCopy(r->text, text, sizeof(r->text) - 1);
  if (sub) StrNCopy(r->sub, sub, sizeof(r->sub) - 1);
  return true;
}
static void finishGroup(UInt16 headAt) {   // no hits: drop the empty heading
  if (headAt == nrows - 1) nrows = headAt;
}

static void searchApps(void) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  Boolean fresh = true;
  UInt16 at = nrows;
  Row *h = addHead(G_APPS);
  if (!h) return;
  while (DmGetNextDatabaseByTypeCreator(fresh, &st, sysFileTApplication, 0, true, &card, &id) == errNone) {
    char name[dmDBNameLength];
    UInt32 cr = 0;
    fresh = false;
    if (DmDatabaseInfo(card, id, name, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &cr) != errNone) continue;
    if (cr == 'Ksrc' || !StrCompare(name, "BOOT") || !StrCompare(name, "Launcher") || !StrCompare(name, "Lock")) continue;
    if (has(name, query)) addHit(h, G_APPS, name, NULL, cr);
  }
  finishGroup(at);
}

static const char *setNames[] = { "Display", "Dark mode", "Bold text", "Icon style", "Home and lock screen", "Home screen", "Battery and sleep", "Power saving", "Quiet hour",
  "Night stand", "Privacy and security", "PIN", "Encryption", "Connections", "Wi-Fi", "Bluetooth", "Typing and sound", "Sounds", "Keyboard", "Light", "Volume",
  "Updates", "Storage and offline", "Offline maps", "Reset OS", "About", "Quick settings", "Weather", "Lock screen" };
static void searchSettings(void) {
  UInt16 i, at = nrows;
  Row *h = addHead(G_SET);
  if (!h) return;
  for (i = 0; i < sizeof(setNames) / sizeof(setNames[0]); i++)
    if (has(setNames[i], query)) addHit(h, G_SET, setNames[i], "System", 'Ksys');
  finishGroup(at);
}

static DmOpenRef openDb(const char *name) {
  LocalID id = DmFindDatabase(0, name);
  return id ? DmOpenDatabase(0, id, dmModeReadOnly) : NULL;
}
static Boolean skipRec(DmOpenRef db, UInt16 i) {
  UInt16 attr = 0;   // DmRecordInfo writes 16 bits: with 8 it broke the caller's frame and Search crashed on ARM
  if (DmRecordInfo(db, i, &attr, NULL, NULL) != errNone) return true;
  return (attr & (dmRecAttrDelete | dmRecAttrSecret)) != 0;
}

static void searchMemo(void) {
  DmOpenRef db = openDb("MemoDB");
  UInt16 i, n, at = nrows;
  Row *h;
  if (!db) return;
  h = addHead(G_MEMO);
  if (!h) { DmCloseDatabase(db); return; }
  n = DmNumRecords(db);
  for (i = 0; i < n && i < DmNumRecords(db); i++) {   // a database that went bad counts 0: stop, do not run on
    MemHandle mh;
    const char *t;
    if (skipRec(db, i)) continue;
    mh = DmQueryRecord(db, i);
    if (mh == NULL) continue;
    t = (const char *)MemHandleLock(mh);
    if (t && has(t, query)) {
      char first[44];
      UInt16 k = 0;
      while (t[k] && t[k] != '\n' && k < sizeof(first) - 1) { first[k] = t[k]; k++; }
      first[k] = 0;
      addHit(h, G_MEMO, first, NULL, 'memo');
    }
    MemHandleUnlock(mh);
  }
  DmCloseDatabase(db);
  finishGroup(at);
}

static void searchAddress(void) {
  DmOpenRef db = openDb("AddressDB");
  UInt16 i, n, at = nrows;
  Row *h;
  if (!db) return;
  h = addHead(G_ADDR);
  if (!h) { DmCloseDatabase(db); return; }
  n = DmNumRecords(db);
  for (i = 0; i < n && i < DmNumRecords(db); i++) {   // a database that went bad counts 0: stop, do not run on
    MemHandle mh;
    const UInt8 *p;
    UInt32 len;
    if (skipRec(db, i) || (mh = DmQueryRecord(db, i)) == NULL) continue;
    p = (const UInt8 *)MemHandleLock(mh);
    len = MemHandleSize(mh);
    // after the 4 flag bytes and the company offset byte come the fields, each ended by a zero
    if (len > 6 && hasInBytes(p, len, 5, query)) {
      char name[44], second[20];
      UInt32 k = 5;
      name[0] = 0; second[0] = 0;
      if (nextRun(p, len, &k, name, sizeof(name))) nextRun(p, len, &k, second, sizeof(second));
      if (second[0] && StrLen(name) + StrLen(second) + 2 < sizeof(name)) { StrCat(name, ", "); StrCat(name, second); }
      addHit(h, G_ADDR, name, NULL, 'addr');
    }
    MemHandleUnlock(mh);
  }
  DmCloseDatabase(db);
  finishGroup(at);
}

static void searchDates(void) {
  DmOpenRef db = openDb("DatebookDB");
  UInt16 i, n, at = nrows;
  Row *h;
  if (!db) return;
  h = addHead(G_DATE);
  if (!h) { DmCloseDatabase(db); return; }
  n = DmNumRecords(db);
  for (i = 0; i < n && i < DmNumRecords(db); i++) {   // a database that went bad counts 0: stop, do not run on
    MemHandle mh;
    const UInt8 *p;
    UInt32 len;
    if (skipRec(db, i) || (mh = DmQueryRecord(db, i)) == NULL) continue;
    p = (const UInt8 *)MemHandleLock(mh);
    len = MemHandleSize(mh);
    // 4 bytes of times, 2 of date, 2 of flags, then the optional blocks and the description
    if (len > 9 && hasInBytes(p, len, 8, query)) {
      char title[44], sub[36];
      ApptDBRecordType ap;
      MemHandle ah;
      Boolean repeats = false;
      // PumpkinOS keeps records little-endian: start (minute, hour), end, date (year since 1904 : 7, month : 4, day : 5)
      UInt16 d = (UInt16)(p[4] | (p[5] << 8)), mon, day = d & 31, year = 1904 + (d >> 9);
      mon = (d >> 5) & 15;
      // a repeating one is listed with the date Date Book opens it on: its next time, else its last
      if (ApptGetRecord(db, i, &ap, &ah) == errNone) {
        if (ap.repeat) {
          DateTimeType now;
          DateType next;
          TimSecondsToDateTime(TimGetSeconds(), &now);
          next.year = now.year - firstYear; next.month = now.month; next.day = now.day;
          repeats = ApptNextRepeat(&ap, &next, true);
          if (!repeats) { next = ap.repeat->repeatEndDate; repeats = ApptNextRepeat(&ap, &next, false); }
          if (repeats) { day = next.day; mon = next.month; year = next.year + firstYear; }
        }
        MemHandleUnlock(ah);
      }
      UInt32 k = 8;
      title[0] = 0; nextRun(p, len, &k, title, sizeof(title));
      sub[0] = 0;
      if (mon >= 1 && mon <= 12) {
        if (p[0] != 0xff && p[1] < 24 && p[0] < 60) StrPrintF(sub, "%u %s %u, %u:%02u", day, kMon[mon], year, p[1], p[0]);
        else StrPrintF(sub, "%u %s %u", day, kMon[mon], year);
      }
      if (repeats && StrLen(sub) + 10 < sizeof(sub)) StrCat(sub, ", repeats");
      UInt16 had = nrows;
      addHit(h, G_DATE, title[0] ? title : "(appointment)", sub, 'date');
      if (nrows > had) rows[nrows - 1].rec = i;
    }
    MemHandleUnlock(mh);
  }
  DmCloseDatabase(db);
  finishGroup(at);
}

static void searchNotes(void) {
  FileRef dir;
  UInt32 it = vfsIteratorStart;
  FileInfoType info;
  char fn[48];
  UInt16 at = nrows, seen = 0;
  Row *h;
  if (vol == 0xffff) return;
  h = addHead(G_NOTE);
  if (!h) return;
  if (VFSFileOpen(vol, "/PALM/Knowledge", vfsModeRead, &dir) == errNone) {
    info.nameP = fn; info.nameBufLen = sizeof(fn);
    while (it != vfsIteratorStop && seen < 200 && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
      UInt16 l = StrLen(fn);
      Boolean hit;
      seen++;
      if (l < 5 || l - 4 >= 40 || StrCompare(fn + l - 4, ".txt")) continue;
      fn[l - 4] = 0;
      hit = has(fn, query);
      if (!hit) {   // the first 4 KB of the text
        FileRef f;
        char path[72];
        StrPrintF(path, "/PALM/Knowledge/%s.txt", fn);
        if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) {
          char *buf = MemPtrNew(4097);
          if (buf) {
            UInt32 got = 0;
            VFSFileRead(f, 4096, buf, &got);
            buf[got] = 0;
            hit = has(buf, query);
            MemPtrFree(buf);
          }
          VFSFileClose(f);
        }
      }
      if (hit) addHit(h, G_NOTE, fn, NULL, 'Kknw');
    }
    VFSFileClose(dir);
  }
  finishGroup(at);
}

// another app or the dock can hand over a query: it writes /PALM/Search/query, Search takes it and deletes the file
static Boolean takeQuery(void) {
  FileRef f;
  UInt32 got = 0;
  char buf[QMAX + 1];
  UInt16 i;
  if (vol == 0xffff || VFSFileOpen(vol, "/PALM/Search/query", vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, QMAX, buf, &got);
  VFSFileClose(f);
  VFSFileDelete(vol, "/PALM/Search/query");
  buf[got] = 0;
  for (i = 0; buf[i]; i++) if (buf[i] == '\n' || buf[i] == '\r') { buf[i] = 0; break; }
  if (!buf[0]) return false;
  StrCopy(query, buf);
  return true;
}

// ------------------------------------------------------------------ the books: booktext.sh looks through their text
static UInt32 bookSince;   // ticks of the question still unanswered (0: none)
static void askBooks(void) {
  bookSince = 0;
  if (vol == 0xffff || StrLen(query) < 3) return;
  VFSFileDelete(vol, "/PALM/Search/books");
  kWriteFile("/PALM/Search", "/PALM/Search/request", query, StrLen(query));
  bookSince = TimGetTicks();
  if (!bookSince) bookSince = 1;
}
static Boolean takeBooks(void) {   // true: rows were added, or it is over
  FileRef f;
  UInt32 got = 0;
  static char buf[1400];
  char *p, *end;
  Row *h;
  if (!bookSince) return false;
  if (TimGetTicks() - bookSince > 20 * SysTicksPerSecond()) { bookSince = 0; return true; }
  if (VFSFileOpen(vol, "/PALM/Search/books", vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  end = StrChr(buf, '\n');
  if (buf[0] != '?' || !end) return false;
  *end = 0;
  if (StrCompare(buf + 1, query)) return false;   // an answer to what was typed before
  bookSince = 0;
  h = addHead(G_BOOK);
  if (!h) return true;
  for (p = end + 1; *p && (end = StrChr(p, '\n')) != NULL; p = end + 1) {
    char *title, *sub;
    UInt16 before = nrows;
    *end = 0;
    if ((title = StrChr(p, '|')) == NULL) continue;
    *title++ = 0;
    if ((sub = StrChr(title, '|')) == NULL) continue;
    *sub++ = 0;
    addHit(h, G_BOOK, title, sub, 'Kbks');
    if (nrows > before) StrNCopy(rows[before].key, p, sizeof(rows[0].key) - 1);
  }
  finishGroup((UInt16)(h - rows));
  return true;
}

// ------------------------------------------------------------------ searching, a source at a time
static void (*const source[NGROUP])(void) = { searchApps, searchSettings, searchMemo, searchAddress, searchDates, searchNotes };
static void startSearch(void) {
  nrows = 0; page = 0; found = 0; typedAt = 0; hit = 0xFFFF; moved = false;
  askBooks();
  step = query[0] ? 0 : NGROUP + 1;
}
static Boolean searching(void) { return step < NGROUP; }

// ------------------------------------------------------------------ the field
static FieldType *field(void) {
  FormType *frm = FrmGetActiveForm();
  return FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QueryField));
}
static void setField(const char *text) {
  FieldType *f = field();
  if (FldGetTextLength(f)) FldDelete(f, 0, FldGetTextLength(f));
  if (text[0]) FldInsert(f, text, StrLen(text));
}
static void type(void) {   // the field has the keys and the keyboard is up
  FormType *frm = FrmGetActiveForm();
  FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField));
  kFill(0, KTITLE + 14 + 52, W, H - KTITLE - 14 - 52, false);   // the keyboard is narrower than the screen: leave nothing beside it
  PINSetInputAreaState(pinInputAreaOpen);
  openSoon = 4;
}
static UInt16 hideSoon;   // nil events until the keyboard goes
static void closeKeyboard(void) { openSoon = 0; PINSetInputAreaState(pinInputAreaClosed); }
// the field's text as the query, without the spaces around it; true when it changed
static Boolean readQuery(void) {
  const char *t = FldGetTextPtr(field());
  char q[QMAX + 1];
  UInt16 n;
  while (t && *t == ' ') t++;
  StrNCopy(q, t ? t : "", QMAX); q[QMAX] = 0;
  for (n = StrLen(q); n && q[n - 1] == ' '; n--) q[n - 1] = 0;
  if (!StrCompare(q, query)) return false;
  StrCopy(query, q);
  return true;
}

// ------------------------------------------------------------------ the chosen result
static Boolean pickable(UInt16 i) { return i < nrows && !rows[i].head && rows[i].creator; }
static void chooseFirst(void) {   // the first result, as long as nobody chose another with the arrows
  UInt16 i;
  if (moved && pickable(hit)) return;
  moved = false; hit = 0xFFFF;
  for (i = 0; i < nrows; i++) if (pickable(i)) { hit = i; break; }
}

// ------------------------------------------------------------------ screen
static UInt16 perPage(void) { Int16 n = (H - KTITLE - 14 - 52 - 12 - 56) / ROWH; return n > 1 ? (UInt16)n : 1; }
static void dotted(Coord y) { Coord x; for (x = 12; x < W - 12; x += 6) kFill(x, y, 2, 2, true); }

static void draw(void) {
  UInt16 i, pp;
  Coord y;
  char t[48];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Search", "");
  chooseFirst();
  pp = perPage();
  pages = nrows ? (nrows + pp - 1) / pp : 1;
  if (page >= pages) page = pages - 1;
  // the query box: a round frame around the field
  { KButton *b = kAdd(2000, "", 12, KTITLE + 14, W - 24, 44); kDrawButton(b, stdFont); }
  { FormType *frm = FrmGetActiveForm();
    RectangleType r;
    RctSetRectangle(&r, 24, KTITLE + 23, W - 48, 28);
    FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, QueryField), &r);
    FldDrawField(field()); }
  y = KTITLE + 14 + 52 + 12;
  if (!query[0]) kText("Apps, settings, memos, contacts,", 16, y + 6, stdFont, false);
  if (!query[0]) kText("dates, notes and books.", 16, y + 30, stdFont, false);
  else if (nrows == 0) kText(searching() || typedAt || bookSince ? "Searching..." : "Nothing found.", 16, y + 10, boldFont, false);
  for (i = page * pp; i < nrows && i < (page + 1) * pp; i++, y += ROWH) {
    Row *r = &rows[i];
    if (r->head) {
      kText(r->text, 12, y + 14, boldFont, false);
      if (r->more) { StrPrintF(t, "+%u more", r->more); kText(t, W - 12 - kTextW(t, stdFont), y + 16, stdFont, false); }
      dotted(y + ROWH - 4);
    } else {
      KButton *b = kAdd(i, "", 0, y, W, ROWH);
      (void)b;
      if (i == hit) kFrame(6, y + 1, W - 12, ROWH - 4, 2);   // Return opens this one
      kText(r->text, 20, r->sub[0] ? y + 4 : y + 14, stdFont, false);
      if (r->sub[0]) kText(r->sub, 20, y + 26, stdFont, false);
    }
  }
  if (nrows && (searching() || bookSince)) kText("Searching...", 118, H - 42, stdFont, false);
  // bottom bar: Done, and the pager when there is more than a page
  { KButton *b = kAdd(2003, "Done", 12, H - 50, 90, 40); kDrawButton(b, boldFont);
    if (pages > 1) {
      StrPrintF(t, "%u / %u", page + 1, pages);
      b = kAdd(2001, "<", W - 190, H - 50, 44, 40); kDrawButton(b, boldFont);
      kText(t, W - 138, H - 42, boldFont, false);
      b = kAdd(2002, ">", W - 56, H - 50, 44, 40); kDrawButton(b, boldFont);
    } }
}

static void openApp(UInt32 creator) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creator, true, &card, &id) == errNone)
    SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}

// Date Book opened on the appointment: its day (for a repeating one, the next time), with it selected
static void openAppointment(UInt16 rec) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id, data;
  GoToParamsType *go;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'date', true, &card, &id) != errNone) return;
  data = DmFindDatabase(0, "DatebookDB");
  if ((go = (GoToParamsType *)MemPtrNew(sizeof(GoToParamsType))) == NULL) return;
  MemSet(go, sizeof(GoToParamsType), 0);
  go->dbID = data;
  go->recordNum = rec;   // matchFieldNum 0: the description, so the day view and not the note
  MemPtrSetOwner(go, 0);
  SysUIAppSwitch(card, id, sysAppLaunchCmdGoTo, go);
}

static void openRow(UInt16 i) {
  if (rows[i].key[0]) kWriteFile("/PALM/Reader", "/PALM/Reader/goto", rows[i].key, StrLen(rows[i].key));
  closeKeyboard();
  if (rows[i].grp == G_DATE && rows[i].creator == 'date') openAppointment(rows[i].rec);
  else openApp(rows[i].creator);
  draw();
}

static Boolean armed;   // a pen down of our own (not one left over from another app)
static Boolean tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return false;
  if (b->id == 2000) { type(); return false; }
  if (b->id == 2001) { if (page) page--; draw(); return false; }
  if (b->id == 2002) { if (page + 1 < pages) page++; draw(); return false; }
  if (b->id == 2003) return true;
  if (pickable(b->id)) openRow(b->id);
  return false;
}

// DateDB.c references the Date Book preferences; this app only reads records
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) vol = 0xffff;
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, searching() ? 2 :   // not 0: PumpkinOS would neither show the screen nor read input
               typedAt || openSoon || hideSoon || bookSince ? SysTicksPerSecond() / 4 : 3 * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) {
      if (e.eType == frmOpenEvent) FrmDrawForm(FrmGetActiveForm());
      draw();   // on the first open with the whole screen, so that nothing of the app before stays beside the keyboard
      if (first && e.eType == frmOpenEvent) {
        first = false;
        if (takeQuery()) { setField(query); startSearch(); draw(); } else type();
      }
      continue;
    }
    // act when the pen lifts: acting on pen down leaves the pen up to whatever comes next (Done opened an app on Home)
    if (e.eType == penDownEvent) { armed = true; continue; }
    if (e.eType == penUpEvent && armed) {
      armed = false;
      if (tap(e.screenX, e.screenY)) { EventType q; MemSet(&q, sizeof(q), 0); q.eType = appStopEvent; EvtAddEventToQueue(&q); }
      continue;
    }
    // design/LANGUAGE.md, keyboard: Tab leaves the field for the results (the ring), typing comes back to the field
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {
      FormType *frm = FrmGetActiveForm();
      WChar c = e.data.keyDown.chr;
      if (c == '\t' && FrmGetFocus(frm) != noFocus) {
        if (readQuery()) startSearch();
        FrmSetFocus(frm, noFocus);
        hideSoon = 2;   // not here: closing the on-screen keyboard with a pen still down crashes PumpkinOS
        draw();
        kFocus = 2000;   // the query box: this Tab goes on to what follows it
        kFocusKey(&e);
        continue;
      }
      if (FrmGetFocus(frm) == noFocus && ((c >= ' ' && c < 0x100) || c == '\b'))
        FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField));
    }
    // Return: search now. The keyboard stays: it types on pen down, and closing it before the pen lifts crashes PumpkinOS
    // the arrows move the choice and leave the keyboard where it is; Return opens the chosen result (the first, if no arrow was pressed):
    // when the search is not done yet it opens it as soon as it is
    if (e.eType == keyDownEvent && (e.data.keyDown.chr == chrDownArrow || e.data.keyDown.chr == chrUpArrow)) {
      UInt16 i = hit, pp = perPage();
      Boolean down = e.data.keyDown.chr == chrDownArrow;
      if (i >= nrows) continue;
      for (;;) {
        if (down) { if (++i >= nrows) { i = nrows; break; } } else { if (i == 0) { i = nrows; break; } i--; }
        if (pickable(i)) break;
      }
      if (i < nrows) { hit = i; moved = true; page = hit / pp; draw(); }
      continue;
    }
    if (e.eType == keyDownEvent && (e.data.keyDown.chr == '\n' || e.data.keyDown.chr == '\r')) {
      readQuery();
      if (typedAt || searching() || bookSince || !query[0]) { if (typedAt || !searching()) startSearch(); enterWait = query[0] != 0; draw(); }
      else if (pickable(hit)) openRow(hit);
      else { startSearch(); draw(); }
      continue;
    }
    if (e.eType == nilEvent) {
      if (openSoon) { openSoon--; PINSetInputAreaState(pinInputAreaOpen); }
      if (hideSoon && !armed && !--hideSoon) { closeKeyboard(); draw(); }
      if (typedAt && TimGetTicks() - typedAt >= SysTicksPerSecond() * 3 / 5) { startSearch(); if (!query[0]) draw(); }
      else if (searching()) {   // one source; the screen is redrawn only when it brought something, and at the end
        UInt16 before = nrows;
        source[step++]();
        if (nrows != before || !searching()) draw();
      }
      else if (takeBooks()) draw();   // after the others, so that its rows come last
      if (enterWait && !typedAt && !searching()) {   // Return was pressed while it searched: now the first result
        enterWait = false;
        chooseFirst();
        if (pickable(hit)) openRow(hit);
      }
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == newCmd) { setField(""); query[0] = 0; startSearch(); type(); }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
    if (readQuery()) { typedAt = TimGetTicks(); if (!typedAt) typedAt = 1; step = NGROUP + 1; bookSince = 0; enterWait = false; }   // typing stops a search under way
  }
  closeKeyboard();
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
