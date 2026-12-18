// Search: one place to find apps, settings, memos, contacts, appointments and notes. Tap a result to open its app.
// No helper script: everything is read in place (the databases with the Dm calls, notes from /PALM/Knowledge).
// Private records are skipped. Settings and apps are listed by name only.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define MAXR 120
#define PERGROUP 6
#define ROWH 48
#define QMAX 36

enum { G_APPS, G_SET, G_MEMO, G_ADDR, G_DATE, G_NOTE, NGROUP };
static const char *gname[NGROUP] = { "Apps", "Settings", "Memo Pad", "Address Book", "Date Book", "Knowledge" };

typedef struct {
  Boolean head;
  UInt8 grp;
  char text[44], sub[36];
  UInt32 creator;      // the app to open
  UInt16 more;         // head rows: how many more matches than shown
} Row;
static Row rows[MAXR];
static UInt16 nrows, page, pages, found;
static char query[QMAX + 1];
static UInt16 vol = 0xffff;
static Boolean askNow = true;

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

static const char *setNames[] = { "Look", "Dark mode", "Bold text", "Icon style", "Home screen", "Battery and sleep", "Power saving", "Quiet hour",
  "Night stand", "Privacy", "PIN", "Encryption", "Connections", "Wi-Fi", "Bluetooth", "Sound and typing", "Sounds", "Keyboard", "Light", "Volume",
  "Updates", "Storage", "About this device", "Quick settings", "Weather", "Lock screen" };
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
  UInt8 attr = 0;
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
  for (i = 0; i < n; i++) {
    MemHandle mh;
    const char *t;
    if (skipRec(db, i) || (mh = DmQueryRecord(db, i)) == NULL) continue;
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
  for (i = 0; i < n; i++) {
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
  for (i = 0; i < n; i++) {
    MemHandle mh;
    const UInt8 *p;
    UInt32 len;
    if (skipRec(db, i) || (mh = DmQueryRecord(db, i)) == NULL) continue;
    p = (const UInt8 *)MemHandleLock(mh);
    len = MemHandleSize(mh);
    // 4 bytes of times, 2 of date, 2 of flags, then the optional blocks and the description
    if (len > 9 && hasInBytes(p, len, 8, query)) {
      char title[44], sub[28];
      // PumpkinOS keeps records little-endian: start (minute, hour), end, date (year since 1904 : 7, month : 4, day : 5)
      UInt16 d = (UInt16)(p[4] | (p[5] << 8)), mon = (d >> 5) & 15;
      UInt32 k = 8;
      title[0] = 0; nextRun(p, len, &k, title, sizeof(title));
      sub[0] = 0;
      if (mon >= 1 && mon <= 12) {
        if (p[0] != 0xff && p[1] < 24 && p[0] < 60) StrPrintF(sub, "%u %s %u, %u:%02u", d & 31, kMon[mon], 1904 + (d >> 9), p[1], p[0]);
        else StrPrintF(sub, "%u %s %u", d & 31, kMon[mon], 1904 + (d >> 9));
      }
      addHit(h, G_DATE, title[0] ? title : "(appointment)", sub, 'date');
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

static void runSearch(void) {
  nrows = 0; page = 0; found = 0;
  if (!query[0]) return;
  searchApps(); searchSettings(); searchMemo(); searchAddress(); searchDates(); searchNotes();
}

// ------------------------------------------------------------------ text dialog
static Boolean askText(const char *label, const char *start, char *out, UInt16 room) {
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  Boolean ok;
  UInt16 button, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(TextForm);
  FrmSetActiveForm(frm);
  FrmCopyLabel(frm, TextLabel, label);
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(room);
  { char *p = (char *)MemHandleLock(h);
    StrNCopy(p, start, room - 1); p[room - 1] = 0;
    MemHandleUnlock(h); }
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  button = FrmDoDialog(frm);
  ok = button == TextOK;
  if (ok) {
    const char *s = FldGetTextPtr(fld);
    UInt16 n = 0;
    for (; s && *s && n < room - 1; s++) out[n++] = (*s == '\n') ? ' ' : *s;
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  return ok;
}
static void newSearch(void) {
  char q[QMAX + 1];
  if (askText("Find anything", query, q, sizeof(q))) {
    StrCopy(query, q);
    runSearch();
  }
}

// ------------------------------------------------------------------ screen
static UInt16 perPage(void) { return (UInt16)((H - KTITLE - 14 - 52 - 12 - 56) / ROWH); }
static void dotted(Coord y) { Coord x; for (x = 12; x < W - 12; x += 6) kFill(x, y, 2, 2, true); }

static void draw(void) {
  UInt16 i, pp;
  Coord y;
  char t[48];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Search", "");
  pp = perPage();
  pages = nrows ? (nrows + pp - 1) / pp : 1;
  if (page >= pages) page = pages - 1;
  // the query box: a round frame; tap it to type
  { KButton *b = kAdd(2000, query[0] ? query : "Tap to search", 12, KTITLE + 14, W - 24, 44);
    kDrawButton(b, query[0] ? boldFont : stdFont); }
  y = KTITLE + 14 + 52 + 12;
  if (!query[0]) kText("Apps, settings, memos, contacts,", 16, y + 6, stdFont, false);
  if (!query[0]) kText("dates and notes in one place.", 16, y + 30, stdFont, false);
  else if (nrows == 0) kText("Nothing found.", 16, y + 10, boldFont, false);
  for (i = page * pp; i < nrows && i < (page + 1) * pp; i++, y += ROWH) {
    Row *r = &rows[i];
    if (r->head) {
      kText(r->text, 12, y + 14, boldFont, false);
      if (r->more) { StrPrintF(t, "+%u more", r->more); kText(t, W - 12 - kTextW(t, stdFont), y + 16, stdFont, false); }
      dotted(y + ROWH - 4);
    } else {
      KButton *b = kAdd(i, "", 0, y, W, ROWH);
      (void)b;
      kText(r->text, 20, r->sub[0] ? y + 4 : y + 14, stdFont, false);
      if (r->sub[0]) kText(r->sub, 20, y + 26, stdFont, false);
    }
  }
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

static Boolean armed;   // a pen down of our own (not one left over from a dialog)
static Boolean tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return false;
  if (b->id == 2000) { newSearch(); draw(); return false; }
  if (b->id == 2001) { if (page) page--; draw(); return false; }
  if (b->id == 2002) { if (page + 1 < pages) page++; draw(); return false; }
  if (b->id == 2003) return true;
  if (b->id < nrows && !rows[b->id].head && rows[b->id].creator) { openApp(rows[b->id].creator); }
  return false;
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
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) {
      draw();
      if (askNow && e.eType == frmOpenEvent) {
        askNow = false;
        if (takeQuery()) runSearch(); else newSearch();
        draw();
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
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == newCmd) newSearch();
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
