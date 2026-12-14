// Nextcloud: two-way sync of Nextcloud Calendar (CalDAV) with Date Book and Nextcloud Contacts (CardDAV) with
// Address Book, for PumpkinOS on Kindle.
//
// The network side runs on the Kindle as ncsync.sh (curl). The two exchange files in /PALM/Nextcloud on the
// card volume (vfs/app_card on the Kindle):
//   out/<calendar>__<uid>.ics  .del     events to upload / delete
//   out/<book>__<uid>.vcf      .vdel    contacts to upload / delete
//   in/<calendar>.xml                   CalDAV REPORT answers (repeating events expanded, times in UTC)
//   in/ab_<book>.vcf                    address book exports
//   orig/<k><hash>.txt                  last version of each item seen from Nextcloud, so edits made here only
//                                       replace the fields Palm knows and keep everything else (photos, alarms...)
//   request / done / status / account / server / defaultcal / defaultab
//
// Mapping between Palm records and Nextcloud items is kept in NextcloudMapDB (creator 'NCsy').
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "sections.h"
#include "DateDB.h"
#include "sec.h"
#include "AddressDB.h"
#include "qrcodegen.h"
#include "AddrTools.h"
#include "MemoDB.h"
#include "MemoMain.h"
#include "deckdb.h"
#include "../kui.h"
Err ApptAppInfoInit(DmOpenRef dbP);

#define CREATOR   'NCsy'
#define MAPDB     "NextcloudMapDB"
#define BASE      "/PALM/Nextcloud"
#define KEYLEN    120
#define KIND_EVENT   0
#define KIND_CONTACT 1
#define KIND_NOTE    2

typedef struct {
  UInt32 palmUID;      // Palm record unique ID
  UInt32 hash;         // hash of the item last imported (0 = created on the Kindle, not yet seen back)
  UInt8  readonly;     // never pushed back (instance of a repeating event, or a contact Palm cannot hold whole)
  UInt8  kind;         // KIND_EVENT, KIND_CONTACT or KIND_NOTE
  UInt16 local;        // hash of the Palm record as last sent or received (0 = not known yet)
  char   cal[40];      // calendar / address book id (last part of its URL); for notes the note's category
  char   key[KEYLEN];  // UID, or UID|RECURRENCE-ID for event instances; note id, or n<palm uid> before upload
} MapRec;

static void xmlUnescape(char *s);
static void unfold(char *s);
static Boolean prop(const char *blk, const char *name, char *val, UInt16 max, char *params, UInt16 pmax);
static void origFree(void);
static void pullNotes(const char *path);
static void pullDeck(void);
static void notesCreated(void);
static DmOpenRef memoDB;

static UInt16 vol = 0xffff;
static DmOpenRef apptDB, addrDB, mapDB;
static char statusLine[80] = "Not synced yet";
static char defaultCal[40] = "personal", defaultAB[40] = "contacts";
static UInt16 nIn, nOut, nDel, nCIn, nCOut;
static char pulled[512];   // "|cal|cal|" of the collections downloaded in this sync

// ---------------------------------------------------------------- small helpers
static UInt32 fnv(const char *s, UInt32 n) {
  UInt32 h = 2166136261UL, i;
  for (i = 0; i < n; i++) { h ^= (UInt8)s[i]; h *= 16777619UL; }
  return h ? h : 1;
}

static Boolean findVolume(void) {
  UInt32 it = vfsIteratorStart;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return false;
  return true;
}

static char *readFile(const char *path, UInt32 *size) {
  FileRef f;
  UInt32 n, got = 0;
  char *buf;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &n);
  if ((buf = MemPtrNew(n + 1)) != NULL) {
    VFSFileRead(f, n, buf, &got);
    buf[got] = 0;
    if (size) *size = got;
  }
  VFSFileClose(f);
  return buf;
}

static void writeFile(const char *path, const char *data, UInt32 n) {
  FileRef f;
  UInt32 put;
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) != errNone) return;
  if (VFSFileOpen(vol, path, vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, n, data, &put);
    VFSFileClose(f);
  }
}

static Boolean exists(const char *path) {
  FileRef f;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

static void firstLine(const char *path, char *out, UInt16 max) {
  char *s = readFile(path, NULL), *nl;
  if (!s) return;
  if ((nl = StrChr(s, '\n')) != NULL) *nl = 0;
  if (s[0]) { StrNCopy(out, s, max - 1); out[max - 1] = 0; }
  MemPtrFree(s);
}

// ---------------------------------------------------------------- UI
static Boolean quiet;   // running in the background for Home (ncPushCmd): draw nothing
// The main screen is Palm's HotSync screen: a welcome, a switch, one big button with the two arrows, what goes
// below it, and Log and Help at the bottom. It is drawn in double coordinates; the forms stay in standard ones.
static char msg1[80], msg2[80];                 // the two lines under the button
static Boolean syncing, synced, logView;
static Coord btnY, btnSize, segY, popY;

static void middle(const char *t, Coord y, FontID f) {   // centred, cut to the screen
  char buf[80];
  UInt16 n;
  FontID old = FntSetFont(f);
  StrNCopy(buf, t, sizeof(buf) - 1); buf[sizeof(buf) - 1] = 0;
  for (n = StrLen(buf); n && FntCharsWidth(buf, n) > W - 16; n--) ;
  WinDrawChars(buf, n, (W - FntCharsWidth(buf, n)) / 2, y);
  FntSetFont(old);
}
static void segment(const char *t, Coord x, Coord w, Boolean on) {   // Palm's push buttons, square and joined
  if (on) kFill(x, segY, w, 30, true); else kFrame(x, segY, w, 30, 2);
  kText(t, x + (w - kTextW(t, boldFont)) / 2, segY + 6, boldFont, on);
}
static void footButton(UInt16 id, const char *t, Coord x) {
  KButton *b = kAdd(id, t, x, H - 40, 76, 32);
  kDrawButton(b, boldFont);
}

static void drawLog(void) {
  char *t, *p, *nl;
  Coord y = KTITLE + 40;
  UInt16 i;
  const char *file[2] = { BASE "/log", BASE "/failed" };
  kText("Sync log", 10, KTITLE + 8, largeBoldFont, false);
  FntSetFont(stdFont);
  WinDrawChars(statusLine, StrLen(statusLine), 10, y);
  y += 26;
  for (i = 0; i < 2 && vol != 0xffff; i++) {
    if ((t = readFile(file[i], NULL)) == NULL) continue;
    if (i == 1 && *t) { kText("Not synced:", 10, y + 8, boldFont, false); y += 34; }
    FntSetFont(stdFont);
    for (p = t; *p && y < H - 70; y += 22) {
      UInt16 n;
      if ((nl = StrChr(p, '\n')) != NULL) *nl = 0;
      for (n = StrLen(p); n && FntCharsWidth(p, n) > W - 20; n--) ;
      WinDrawChars(p, n, 10, y);
      if (!nl) { y += 22; break; }
      p = nl + 1;
    }
    MemPtrFree(t);
  }
  footButton(B_DONE, "Done", 8);
}

static void drawMessages(void) {
  Boolean small = H < 420;
  if (msg1[0]) middle(msg1, popY + (small ? 22 : 34), stdFont);
  if (msg2[0] && !small) middle(msg2, popY + 58, stdFont);
  if (!syncing && vol != 0xffff) {                // what the last sync could not do (ncsync.sh)
    char *bad = readFile(BASE "/failed", NULL);
    if (bad && *bad) middle("Not everything synced: see Log", popY + (small ? 44 : 82), boldFont);
    if (bad) MemPtrFree(bad);
  }
}

static void drawMain(void) {
  Boolean small = H < 420;                      // the Graffiti area is open
  char *acc = vol != 0xffff ? readFile(BASE "/account", NULL) : NULL;
  Boolean set = acc != NULL;
  Coord x, i;
  MemHandle bm;
  kText(syncing ? "Synchronizing..." : synced ? "Sync complete." : "Welcome.", 10, KTITLE + 6, largeBoldFont, false);
  segY = KTITLE + (small ? 36 : 70);
  if (!small) {
    if (acc) { char *nl = StrChr(acc, '\n'); if (nl) *nl = 0; }
    FntSetFont(stdFont);
    WinDrawChars(set ? acc : "Not set up yet.", StrLen(set ? acc : "Not set up yet."), 10, KTITLE + 36);
  }
  if (acc) MemPtrFree(acc);
  segment("Sync", W / 2 - 100, 100, set);
  segment("Set up", W / 2, 100, !set);
  btnSize = small ? 108 : 136;
  btnY = segY + (small ? 36 : 48);
  x = (W - btnSize) / 2;
  { UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard);
    RectangleType r;
    RctSetRectangle(&r, x / 2 + 1, btnY / 2 + 1, btnSize / 2 - 2, btnSize / 2 - 2);
    WinDrawRectangleFrame(roundFrame, &r);
    if (syncing) { RctInsetRectangle(&r, 2); WinDrawRectangleFrame(roundFrame, &r); }
    WinSetCoordinateSystem(prev);
  }
  if ((bm = DmGetResource(bitmapRsc, SyncBitmap)) != NULL) {
    WinDrawBitmap(MemHandleLock(bm), x + (btnSize - 96) / 2, btnY + (btnSize - 96) / 2);
    MemHandleUnlock(bm);
    DmReleaseResource(bm);
  }
  popY = btnY + btnSize + (small ? 4 : 12);
  { const char *t = "What to sync";
    Coord tw = kTextW(t, boldFont), left = (W - tw - 24) / 2;
    for (i = 0; i < 7; i++) kFill(left + i, popY + 7 + i, 15 - 2 * i, 1, true);   // the popup triangle
    kText(t, left + 24, popY, boldFont, false);
  }
  drawMessages();
  footButton(B_LOG, "Log", 8);
  footButton(B_HELP, "Help", 92);
}

static void draw(void) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Nextcloud", NULL);
  if (logView) drawLog(); else drawMain();
  WinSetCoordinateSystem(prev);
}

static Boolean onlyMessages;                    // while a sync runs: repaint just the lines that change
static void show(const char *a, const char *b) {
  if (quiet) return;
  StrNCopy(msg1, a, sizeof(msg1) - 1); msg1[sizeof(msg1) - 1] = 0;
  if (b) { StrNCopy(msg2, b, sizeof(msg2) - 1); msg2[sizeof(msg2) - 1] = 0; } else msg2[0] = 0;
  if (onlyMessages && !logView) {
    UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
    Coord top = popY + (H < 420 ? 20 : 28);
    kFill(0, top, W, H - 44 - top, false);
    drawMessages();
    WinSetCoordinateSystem(prev);
  } else draw();
}

// redraw the status at most every 2 seconds while a long step runs (e-ink: each redraw costs a refresh)
static UInt32 lastProgress;
static void progress(const char *a, const char *b) {
  UInt32 now = TimGetTicks();
  if (lastProgress && now - lastProgress < 2 * SysTicksPerSecond()) return;
  lastProgress = now;
  onlyMessages = syncing;
  show(a, b);
  onlyMessages = false;
  SysTaskDelay(1);   // let PumpkinOS put the new status on the e-ink screen before the work goes on
}

static void loadStatus(void) {
  firstLine(BASE "/status", statusLine, sizeof(statusLine));
  firstLine(BASE "/defaultcal", defaultCal, sizeof(defaultCal));
  firstLine(BASE "/defaultab", defaultAB, sizeof(defaultAB));
}

// ---------------------------------------------------------------- mapping DB
static Boolean openMap(void) {
  LocalID id;
  if ((id = DmFindDatabase(0, MAPDB)) == 0) {
    if (DmCreateDatabase(0, MAPDB, CREATOR, 'DATA', false) != errNone) return false;
    id = DmFindDatabase(0, MAPDB);
  }
  mapDB = DmOpenDatabase(0, id, dmModeReadWrite);
  return mapDB != NULL;
}

static void closeDBs(void) {
  if (apptDB) DmCloseDatabase(apptDB);
  if (addrDB) DmCloseDatabase(addrDB);
  if (mapDB) DmCloseDatabase(mapDB);
  if (memoDB) DmCloseDatabase(memoDB);
  apptDB = addrDB = mapDB = memoDB = NULL;
}

// In-memory index of NextcloudMapDB: one pass to build, then lookups without touching the records.
typedef struct { UInt32 palmUID, keyHash; UInt16 idx; UInt8 kind; } MapIx;
static MapIx *ix;
static UInt16 ixN, ixMax;

static UInt32 keyHash(UInt8 kind, const char *key) { return fnv(key, StrLen(key)) ^ kind; }

static void ixAdd(UInt16 idx, MapRec *m) {
  if (ixN == ixMax) {
    MapIx *n = MemPtrNew((ixMax + 256) * sizeof(MapIx));
    if (!n) return;
    if (ix) { MemMove(n, ix, ixN * sizeof(MapIx)); MemPtrFree(ix); }
    ix = n;
    ixMax += 256;
  }
  ix[ixN].palmUID = m->palmUID;
  ix[ixN].keyHash = keyHash(m->kind, m->key);
  ix[ixN].idx = idx;
  ix[ixN].kind = m->kind;
  ixN++;
}

static void mapIndex(void) {
  UInt16 i, n = DmNumRecords(mapDB);
  MemHandle h;
  ixN = 0;
  for (i = 0; i < n; i++) {
    if ((h = DmQueryRecord(mapDB, i)) == NULL) continue;
    ixAdd(i, MemHandleLock(h));
    MemHandleUnlock(h);
  }
}

static void ixFree(void) {
  if (ix) MemPtrFree(ix);
  ix = NULL;
  ixN = ixMax = 0;
}

static Int16 mapFind(UInt8 kind, UInt32 palmUID, const char *key, MapRec *out) {
  UInt32 kh = key ? keyHash(kind, key) : 0;
  UInt16 i;
  MemHandle h;
  MapRec *m;
  for (i = 0; i < ixN; i++) {
    if (ix[i].kind != kind || (key ? ix[i].keyHash != kh : ix[i].palmUID != palmUID)) continue;
    if ((h = DmQueryRecord(mapDB, ix[i].idx)) == NULL) continue;
    m = MemHandleLock(h);
    if (!key || !StrCompare(m->key, key)) {
      if (out) *out = *m;
      MemHandleUnlock(h);
      return ix[i].idx;
    }
    MemHandleUnlock(h);
  }
  return -1;
}

static void mapPut(Int16 idx, MapRec *m) {
  MemHandle h;
  UInt16 at = dmMaxRecordIndex, i;
  if (idx >= 0) h = DmGetRecord(mapDB, idx);
  else h = DmNewRecord(mapDB, &at, sizeof(MapRec));
  if (!h) return;
  DmWrite(MemHandleLock(h), 0, m, sizeof(MapRec));
  MemHandleUnlock(h);
  DmReleaseRecord(mapDB, idx >= 0 ? idx : at, true);
  if (idx < 0) ixAdd(at, m);
  else for (i = 0; i < ixN; i++) if (ix[i].idx == idx) { ix[i].palmUID = m->palmUID; ix[i].keyHash = keyHash(m->kind, m->key); }
}

// sorted unique IDs of a Palm database, to tell quickly whether a record still exists
static UInt32 *uids;
static UInt16 nUids;

static void loadUids(DmOpenRef db) {
  UInt16 i, j, n = DmNumRecords(db);
  if (uids) MemPtrFree(uids);
  uids = MemPtrNew((n + 1) * sizeof(UInt32));
  nUids = 0;
  if (!uids) return;
  for (i = 0; i < n; i++) DmRecordInfo(db, i, NULL, &uids[nUids++], NULL);
  for (i = 1; i < nUids; i++) {   // insertion sort: IDs are mostly in order already
    UInt32 v = uids[i];
    for (j = i; j > 0 && uids[j - 1] > v; j--) uids[j] = uids[j - 1];
    uids[j] = v;
  }
}

static Boolean hasUid(UInt32 uid) {
  Int32 lo = 0, hi = (Int32)nUids - 1;
  while (lo <= hi) {
    Int32 mid = (lo + hi) / 2;
    if (uids[mid] == uid) return true;
    if (uids[mid] < uid) lo = mid + 1; else hi = mid - 1;
  }
  return false;
}

// The last download of each collection stays in in/o_<file>: edits made on the Kindle are merged into the
// item found there, so fields Palm doesn't hold are kept.
static char cachePath[80], *cacheData;
typedef struct { UInt32 hash, start, len; } OrigIx;   // one per item that isn't an event instance
static OrigIx *oix;
static UInt32 nOix;

static void origIndex(UInt8 kind) {
  const char *begin = kind == KIND_EVENT ? "BEGIN:VEVENT" : "BEGIN:VCARD";
  const char *fin = kind == KIND_EVENT ? "END:VEVENT" : "END:VCARD";
  char *p = cacheData, *e, save, uid[KEYLEN];
  UInt32 max = 64, i, j;
  nOix = 0;
  oix = MemPtrNew(max * sizeof(OrigIx));
  while (oix && (p = StrStr(p, begin)) != NULL && (e = StrStr(p, fin)) != NULL) {
    save = *e;
    *e = 0;
    if (prop(p, "UID", uid, sizeof(uid), NULL, 0) && !(kind == KIND_EVENT && StrStr(p, "\nRECURRENCE-ID"))) {
      if (nOix == max) {
        OrigIx *n = MemPtrNew(max * 2 * sizeof(OrigIx));
        if (!n) { *e = save; break; }
        MemMove(n, oix, nOix * sizeof(OrigIx));
        MemPtrFree(oix);
        oix = n;
        max *= 2;
      }
      oix[nOix].hash = fnv(uid, StrLen(uid));
      oix[nOix].start = (UInt32)(p - cacheData);
      oix[nOix].len = (UInt32)(e - p);
      nOix++;
    }
    *e = save;
    p = e + 1;
  }
  for (i = 1; i < nOix; i++) {   // sort by hash
    OrigIx v = oix[i];
    for (j = i; j > 0 && oix[j - 1].hash > v.hash; j--) oix[j] = oix[j - 1];
    oix[j] = v;
  }
}

static char *origItem(UInt8 kind, const char *cal, const char *key) {
  char path[80], uid[KEYLEN], *copy;
  UInt32 h = fnv(key, StrLen(key));
  Int32 lo, hi, mid;
  if (kind == KIND_EVENT) StrPrintF(path, BASE "/in/o_%s.xml", cal);
  else StrPrintF(path, BASE "/in/o_ab_%s.vcf", cal);
  if (StrCompare(path, cachePath)) {
    origFree();
    cacheData = readFile(path, NULL);
    StrCopy(cachePath, path);
    if (cacheData) {
      if (kind == KIND_EVENT) xmlUnescape(cacheData);
      unfold(cacheData);
      origIndex(kind);
    }
  }
  if (!cacheData || !oix) return NULL;
  lo = 0; hi = (Int32)nOix - 1;
  while (lo <= hi) {   // first entry with this hash
    mid = (lo + hi) / 2;
    if (oix[mid].hash < h) lo = mid + 1; else hi = mid - 1;
  }
  for (; lo < (Int32)nOix && oix[lo].hash == h; lo++) {
    char *blk = cacheData + oix[lo].start, save = blk[oix[lo].len];
    Boolean match;
    blk[oix[lo].len] = 0;
    match = prop(blk, "UID", uid, sizeof(uid), NULL, 0) && !StrCompare(uid, key);
    blk[oix[lo].len] = save;
    if (!match) continue;
    if ((copy = MemPtrNew(oix[lo].len + 1)) == NULL) return NULL;
    MemMove(copy, blk, oix[lo].len);
    copy[oix[lo].len] = 0;
    return copy;
  }
  return NULL;
}

static void origFree(void) {
  if (cacheData) MemPtrFree(cacheData);
  if (oix) MemPtrFree(oix);
  cacheData = NULL;
  oix = NULL;
  nOix = 0;
  cachePath[0] = 0;
}

static Boolean wasPulled(const char *cal) {
  char k[44];
  StrPrintF(k, "|%s|", cal);
  return StrStr(pulled, k) != NULL;
}

// ---------------------------------------------------------------- text helpers (iCalendar / vCard)
static void icsUnescape(char *s) {   // \n \, \; \\ in place
  char *o = s;
  for (; *s; s++) {
    if (*s == '\\' && s[1]) { s++; *o++ = (*s == 'n' || *s == 'N') ? '\n' : *s; }
    else *o++ = *s;
  }
  *o = 0;
}

// Item text can be large (contact photos), past what Palm's 16-bit StrLen counts: use 32-bit lengths here.
static UInt32 slen(const char *s) { const char *p = s; while (*p) p++; return (UInt32)(p - s); }

// Palm text is Windows-1252; Nextcloud sends and expects UTF-8.
static const UInt16 cp1252hi[32] = {
  0x20AC, 0, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021, 0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0, 0x017D, 0,
  0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0, 0x017E, 0x0178 };

// in place; returns how many characters Palm can't show (emoji and the like), which are left out
static UInt32 utf8ToPalm(char *s) {
  UInt8 *in = (UInt8 *)s, *out = (UInt8 *)s;
  UInt32 lost = 0;
  while (*in) {
    UInt8 c = *in;
    UInt32 cp, n, i;
    if (c < 0x80) { *out++ = *in++; continue; }
    if (c >= 0xC2 && c <= 0xDF) { cp = c & 0x1F; n = 1; }
    else if (c >= 0xE0 && c <= 0xEF) { cp = c & 0x0F; n = 2; }
    else if (c >= 0xF0 && c <= 0xF4) { cp = c & 0x07; n = 3; }
    else { *out++ = *in++; continue; }   // not UTF-8: keep the byte as it is
    for (i = 1; i <= n; i++) if ((in[i] & 0xC0) != 0x80) break;
    if (i <= n) { *out++ = *in++; continue; }
    for (i = 1; i <= n; i++) cp = (cp << 6) | (in[i] & 0x3F);
    in += n + 1;
    if (cp >= 0xA0 && cp <= 0xFF) { *out++ = (UInt8)cp; continue; }
    for (i = 0; i < 32; i++) if (cp1252hi[i] == cp) break;
    if (i < 32) { *out++ = (UInt8)(0x80 + i); continue; }
    lost++;
  }
  *out = 0;
  return lost;
}

static void appendEscaped(char *dst, UInt32 max, const char *src) {   // Palm text -> escaped UTF-8
  UInt32 n = slen(dst);
  for (; src && *src && n + 5 < max; src++) {
    UInt8 c = (UInt8)*src;
    if (c == '\n') { dst[n++] = '\\'; dst[n++] = 'n'; }
    else if (c == ',' || c == ';' || c == '\\') { dst[n++] = '\\'; dst[n++] = c; }
    else if (c == '\r') continue;
    else if (c < 0x80) dst[n++] = c;
    else {
      UInt16 cp = c >= 0xA0 ? c : cp1252hi[c - 0x80];
      if (!cp) cp = '?';
      if (cp < 0x800) { dst[n++] = 0xC0 | (cp >> 6); dst[n++] = 0x80 | (cp & 0x3F); }
      else { dst[n++] = 0xE0 | (cp >> 12); dst[n++] = 0x80 | ((cp >> 6) & 0x3F); dst[n++] = 0x80 | (cp & 0x3F); }
    }
  }
  dst[n] = 0;
}

static void addLine(char *buf, UInt32 max, const char *name, const char *rawValue) {   // value already escaped
  UInt32 n = slen(buf), a = slen(name), v = slen(rawValue);
  if (n + a + v + 4 >= max) return;
  MemMove(buf + n, name, a); n += a;
  buf[n++] = ':';
  MemMove(buf + n, rawValue, v); n += v;
  buf[n++] = '\r'; buf[n++] = '\n'; buf[n] = 0;
}

static void addText(char *buf, UInt32 max, const char *name, const char *text) {   // escapes text
  static char v[2048];
  v[0] = 0;
  appendEscaped(v, sizeof(v), text);
  addLine(buf, max, name, v);
}

static void xmlUnescape(char *s) {
  char *o = s;
  while (*s) {
    if (*s == '&') {
      if (!StrNCompare(s, "&amp;", 5)) { *o++ = '&'; s += 5; continue; }
      if (!StrNCompare(s, "&lt;", 4)) { *o++ = '<'; s += 4; continue; }
      if (!StrNCompare(s, "&gt;", 4)) { *o++ = '>'; s += 4; continue; }
      if (!StrNCompare(s, "&quot;", 6)) { *o++ = '"'; s += 6; continue; }
      if (!StrNCompare(s, "&#13;", 5)) { s += 5; continue; }
      if (!StrNCompare(s, "&#10;", 5)) { *o++ = '\n'; s += 5; continue; }
    }
    *o++ = *s++;
  }
  *o = 0;
}

static void unfold(char *s) {   // drop CRs, join continuation lines
  char *o = s;
  while (*s) {
    if (*s == '\r') { s++; continue; }
    if (*s == '\n' && (s[1] == ' ' || s[1] == '\t')) { s += 2; continue; }
    *o++ = *s++;
  }
  *o = 0;
}

// property NAME at the top level of a block (not inside nested BEGIN/END such as VALARM)
static Boolean prop(const char *blk, const char *name, char *val, UInt16 max, char *params, UInt16 pmax) {
  const char *p = blk;
  UInt16 nl = StrLen(name), depth = 0;
  Boolean first = true;
  while (p && *p) {
    if (!StrNCompare(p, "BEGIN:", 6)) { if (!first) depth++; }
    else if (!StrNCompare(p, "END:", 4)) { if (depth) depth--; }
    else if (depth == 0 && !StrNCompare(p, name, nl) && (p[nl] == ':' || p[nl] == ';')) {
      const char *e = StrChr(p, '\n'), *colon = StrChr(p + nl, ':');
      if (colon && (!e || colon < e)) {
        UInt16 n;
        if (params) {
          n = (UInt16)(colon - (p + nl));
          if (n >= pmax) n = pmax - 1;
          MemMove(params, p + nl, n);
          params[n] = 0;
        }
        colon++;
        n = e ? (UInt16)(e - colon) : StrLen(colon);
        if (n >= max) n = max - 1;
        MemMove(val, colon, n);
        val[n] = 0;
        return true;
      }
    }
    first = false;
    p = StrChr(p, '\n');
    if (p) p++;
  }
  return false;
}

static UInt16 countProp(const char *blk, const char *name) {
  const char *p = blk;
  UInt16 nl = StrLen(name), n = 0;
  while (p && *p) {
    if (!StrNCompare(p, name, nl) && (p[nl] == ':' || p[nl] == ';')) n++;
    p = StrChr(p, '\n');
    if (p) p++;
  }
  return n;
}

// copy the top-level lines of orig whose property is not in managed ("|NAME|NAME|"), plus nested components
static void keepUnmanaged(char *buf, UInt32 max, const char *orig, const char *managed) {
  const char *p = orig;
  UInt16 depth = 0;
  UInt32 n = slen(buf);
  Boolean first = true;
  char name[40];
  while (p && *p) {
    const char *e = StrChr(p, '\n');
    UInt32 len = e ? (UInt32)(e - p) : slen(p), i;
    Boolean keep;
    for (i = 0; i < len && i < 38 && p[i] != ':' && p[i] != ';'; i++) name[i + 1] = p[i];
    name[0] = '|'; name[i + 1] = '|'; name[i + 2] = 0;
    if (first) keep = false;                                 // the BEGIN line of the block itself
    else if (!StrNCompare(p, "BEGIN:", 6)) { depth++; keep = true; }
    else if (!StrNCompare(p, "END:", 4)) { keep = depth > 0; if (depth) depth--; }
    else keep = depth > 0 || StrStr(managed, name) == NULL;
    if (keep && len && n + len + 3 < max) {
      MemMove(buf + n, p, len);
      n += len;
      buf[n++] = '\r'; buf[n++] = '\n'; buf[n] = 0;
    }
    first = false;
    p = e ? e + 1 : NULL;
  }
}

// split value on unescaped ';' into parts (unescaped)
static UInt16 splitSemi(char *v, char **parts, UInt16 max) {
  UInt16 n = 0;
  char *p = v, *start = v;
  while (n < max) {
    if (*p == '\\' && p[1]) { p += 2; continue; }
    if (*p == ';' || *p == 0) {
      Boolean end = (*p == 0);
      *p = 0;
      icsUnescape(start);
      parts[n++] = start;
      if (end) break;
      start = p + 1;
    }
    p++;
  }
  return n;
}

static Boolean hasType(const char *params, const char *t) {   // case-insensitive search in TYPE params
  char lp[80], lt[16];
  UInt16 i;
  for (i = 0; params[i] && i < 79; i++) lp[i] = (params[i] >= 'A' && params[i] <= 'Z') ? params[i] + 32 : params[i];
  lp[i] = 0;
  for (i = 0; t[i] && i < 15; i++) lt[i] = t[i];
  lt[i] = 0;
  return StrStr(lp, lt) != NULL;
}

// ---------------------------------------------------------------- time conversion
// PumpkinOS keeps TimGetSeconds() in UTC and applies the time zone in TimSecondsToDateTime.
static UInt32 utcSeconds(UInt16 y, UInt16 mo, UInt16 d, UInt16 h, UInt16 mi, UInt16 s) {
  DateType dt;
  dt.year = y - firstYear; dt.month = mo; dt.day = d;
  return DateToDays(dt) * 86400UL + h * 3600UL + mi * 60UL + s;
}

static void utcFields(UInt32 secs, char *out) {   // -> 20261211T130000Z
  DateType d;
  UInt32 r = secs % 86400UL;
  DateDaysToDate(secs / 86400UL, &d);
  StrPrintF(out, "%04u%02u%02uT%02u%02u%02uZ", d.year + firstYear, d.month, d.day, (UInt16)(r / 3600), (UInt16)((r / 60) % 60), (UInt16)(r % 60));
}

static UInt16 num(const char *s, UInt16 n) {
  UInt16 v = 0;
  while (n--) { if (*s < '0' || *s > '9') return v; v = v * 10 + (*s++ - '0'); }
  return v;
}

// value like 20261211T130000Z, 20261211T130000 (floating: treated as local) or 20261211 (all day)
static void parseWhen(const char *v, Boolean *allDay, DateTimeType *local) {
  UInt16 y = num(v, 4), mo = num(v + 4, 2), d = num(v + 6, 2);
  MemSet(local, sizeof(*local), 0);
  if (StrLen(v) < 15) {
    *allDay = true;
    local->year = y; local->month = mo; local->day = d;
    return;
  }
  *allDay = false;
  if (v[15] == 'Z') {
    TimSecondsToDateTime(utcSeconds(y, mo, d, num(v + 9, 2), num(v + 11, 2), num(v + 13, 2)), local);
  } else {
    local->year = y; local->month = mo; local->day = d;
    local->hour = num(v + 9, 2); local->minute = num(v + 11, 2);
  }
}

static void makeUID(UInt32 palmUID, char *uid) {
  StrPrintF(uid, "kindle-%lx-%lx", palmUID, TimGetSeconds());
}

static void writeDelete(UInt8 kind, const char *cal, const char *key) {
  char path[200];
  if (StrChr(key, '|')) return;   // never delete a whole series from a single instance
  StrPrintF(path, BASE "/out/%s__%s.%s", cal, key, kind == KIND_EVENT ? "del" : "vdel");
  writeFile(path, "", 0);
  nDel++;
}

// ---------------------------------------------------------------- events: Palm -> Nextcloud
#define EVENT_MANAGED "|DTSTART|DTEND|DURATION|SUMMARY|DESCRIPTION|DTSTAMP|LAST-MODIFIED|"

static void exportEvent(ApptDBRecordType *r, MapRec *m) {
  char *buf;
  UInt32 bufMax;
  char t1[20], t2[20], path[200], *orig, loc[200];
  const char *note = r->note;
  DateTimeType dt;

  orig = origItem(KIND_EVENT, m->cal, m->key);
  bufMax = (orig ? slen(orig) : 0) + 8192;
  if ((buf = MemPtrNew(bufMax)) == NULL) { if (orig) MemPtrFree(orig); return; }
  StrCopy(buf, "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//kindle-palmos//Date Book//EN\r\nBEGIN:VEVENT\r\n");
  if (orig) {
    keepUnmanaged(buf, bufMax - 600, orig, EVENT_MANAGED);
    // the location was shown as the first note line: take it off again
    if (note && prop(orig, "LOCATION", loc, sizeof(loc), NULL, 0)) {
      icsUnescape(loc);
      if (!StrNCompare(note, loc, StrLen(loc)) && note[StrLen(loc)] == '\n') note += StrLen(loc) + 1;
    }
  } else {
    addLine(buf, bufMax, "UID", m->key);
  }
  utcFields(TimGetSeconds(), t1);
  addLine(buf, bufMax, "DTSTAMP", t1);
  if (r->when->startTime.hours == 0xff) {   // untimed (apptNoTime)
    DateType next = r->when->date;
    DateAdjust(&next, 1);
    StrPrintF(t1, "%04u%02u%02u", r->when->date.year + firstYear, r->when->date.month, r->when->date.day);
    StrPrintF(t2, "%04u%02u%02u", next.year + firstYear, next.month, next.day);
    addLine(buf, bufMax, "DTSTART;VALUE=DATE", t1);
    addLine(buf, bufMax, "DTEND;VALUE=DATE", t2);
  } else {
    MemSet(&dt, sizeof(dt), 0);
    dt.year = r->when->date.year + firstYear; dt.month = r->when->date.month; dt.day = r->when->date.day;
    dt.hour = r->when->startTime.hours; dt.minute = r->when->startTime.minutes;
    utcFields(TimDateTimeToSeconds(&dt), t1);
    dt.hour = r->when->endTime.hours; dt.minute = r->when->endTime.minutes;
    utcFields(TimDateTimeToSeconds(&dt), t2);
    addLine(buf, bufMax, "DTSTART", t1);
    addLine(buf, bufMax, "DTEND", t2);
  }
  if (!orig && r->repeat && r->repeat->repeatType != repeatNone) {
    static const char *freq[] = { "", "DAILY", "WEEKLY", "MONTHLY", "MONTHLY", "YEARLY" };
    char rr[80];
    StrPrintF(rr, "FREQ=%s;INTERVAL=%u", freq[r->repeat->repeatType], r->repeat->repeatFrequency ? r->repeat->repeatFrequency : 1);
    if (DateToInt(r->repeat->repeatEndDate) != apptNoEndDate) {
      char u[20];
      StrPrintF(u, ";UNTIL=%04u%02u%02u", r->repeat->repeatEndDate.year + firstYear, r->repeat->repeatEndDate.month, r->repeat->repeatEndDate.day);
      StrCat(rr, u);
    }
    addLine(buf, bufMax, "RRULE", rr);
  }
  addText(buf, bufMax, "SUMMARY", r->description ? r->description : "");
  if (note && note[0]) addText(buf, bufMax, "DESCRIPTION", note);
  { UInt32 n = slen(buf); MemMove(buf + n, "END:VEVENT\r\nEND:VCALENDAR\r\n", 28); }
  if (orig) MemPtrFree(orig);
  StrPrintF(path, BASE "/out/%s__%s.ics", m->cal, m->key);
  writeFile(path, buf, slen(buf));
  MemPtrFree(buf);
  nOut++;
}

// ---------------------------------------------------------------- contacts: Palm -> Nextcloud
#define CONTACT_MANAGED "|FN|N|ORG|TITLE|TEL|EMAIL|NOTE|ADR|REV|"

static void exportContact(AddrDBRecordType *r, MapRec *m) {
  char *buf;
  UInt32 bufMax;
  char path[200], *orig, fn[200], v[600];
  UInt16 i;
  static const char *telType[] = { "WORK", "HOME", "FAX", "OTHER", "", "MAIN", "PAGER", "CELL" };
  Char **f = r->fields;

  orig = origItem(KIND_CONTACT, m->cal, m->key);
  bufMax = (orig ? slen(orig) : 0) + 8192;
  if ((buf = MemPtrNew(bufMax)) == NULL) { if (orig) MemPtrFree(orig); return; }
  StrCopy(buf, "BEGIN:VCARD\r\nVERSION:3.0\r\n");
  if (orig) {
    keepUnmanaged(buf, bufMax - 1500, orig, "|VERSION|FN|N|ORG|TITLE|TEL|EMAIL|NOTE|ADR|REV|");
  } else {
    addLine(buf, bufMax, "UID", m->key);
  }
  fn[0] = 0;
  if (f[ad_firstName]) StrCat(fn, f[ad_firstName]);
  if (f[ad_name]) { if (fn[0]) StrCat(fn, " "); StrCat(fn, f[ad_name]); }
  if (!fn[0] && f[ad_company]) StrCopy(fn, f[ad_company]);
  addText(buf, bufMax, "FN", fn);
  v[0] = 0;
  appendEscaped(v, sizeof(v), f[ad_name]); StrCat(v, ";");
  appendEscaped(v, sizeof(v), f[ad_firstName]); StrCat(v, ";;;");
  addLine(buf, bufMax, "N", v);
  if (f[ad_company] && f[ad_company][0]) addText(buf, bufMax, "ORG", f[ad_company]);
  if (f[ad_title] && f[ad_title][0]) addText(buf, bufMax, "TITLE", f[ad_title]);
  for (i = 0; i < 5; i++) {
    UInt32 lbl;
    char name[30];
    if (!f[ad_phone1 + i] || !f[ad_phone1 + i][0]) continue;
    switch (i) {
      case 0: lbl = r->options.phones.phone1; break;
      case 1: lbl = r->options.phones.phone2; break;
      case 2: lbl = r->options.phones.phone3; break;
      case 3: lbl = r->options.phones.phone4; break;
      default: lbl = r->options.phones.phone5; break;
    }
    if (lbl == emailLabel) StrCopy(name, "EMAIL;TYPE=INTERNET");
    else StrPrintF(name, "TEL;TYPE=%s", telType[lbl & 7]);
    addText(buf, bufMax, name, f[ad_phone1 + i]);
  }
  if ((f[ad_address] && f[ad_address][0]) || (f[ad_city] && f[ad_city][0])) {
    v[0] = 0;
    StrCat(v, ";;"); appendEscaped(v, sizeof(v), f[ad_address]);
    StrCat(v, ";"); appendEscaped(v, sizeof(v), f[ad_city]);
    StrCat(v, ";"); appendEscaped(v, sizeof(v), f[ad_state]);
    StrCat(v, ";"); appendEscaped(v, sizeof(v), f[ad_zipCode]);
    StrCat(v, ";"); appendEscaped(v, sizeof(v), f[ad_country]);
    { char adrName[64], tmp[300], params[50];
      StrCopy(adrName, "ADR");
      if (orig && prop(orig, "ADR", tmp, sizeof(tmp), params, sizeof(params))) StrCat(adrName, params);
      addLine(buf, bufMax, adrName, v); }
  }
  if (f[ad_note] && f[ad_note][0]) addText(buf, bufMax, "NOTE", f[ad_note]);
  { UInt32 n = slen(buf); MemMove(buf + n, "END:VCARD\r\n", 12); }
  if (orig) MemPtrFree(orig);
  StrPrintF(path, BASE "/out/%s__%s.vcf", m->cal, m->key);
  writeFile(path, buf, slen(buf));
  MemPtrFree(buf);
  nCOut++;
}

// ---------------------------------------------------------------- push: both kinds
// Changes made here are found by comparing the record with its hash from the last sync: PumpkinOS uses
// dmRecAttrDirty for its own writing to disk and clears it at once, so Date Book's edits never show as dirty.
static UInt16 recHash(DmOpenRef db, UInt16 i) {
  MemHandle h = DmQueryRecord(db, i);
  UInt32 v;
  if (!h) return 1;
  v = fnv((const char *)MemHandleLock(h), MemHandleSize(h));
  MemHandleUnlock(h);
  v = (v ^ (v >> 16)) & 0xffff;
  return v ? (UInt16)v : 1;
}

// new here, or changed since the last sync? (a map record from before hashes were kept learns its hash)
static Boolean changedHere(DmOpenRef db, UInt16 i, UInt16 attr, Int16 mi, MapRec *m) {
  UInt16 cur;
  if (mi < 0) return true;
  if (m->readonly) return false;
  cur = recHash(db, i);
  if (attr & dmRecAttrDirty) return true;
  if (m->local == 0) { m->local = cur; mapPut(mi, m); return false; }
  return m->local != cur;
}

static void pushDB(UInt8 kind, DmOpenRef db, const char *defColl) {
  UInt16 i, attr, n;
  UInt32 uid;
  MemHandle h;
  MapRec m;
  Int16 mi;

  mapIndex();
  for (i = 0; i < DmNumRecords(db); ) {
    char line[60];
    StrPrintF(line, "%s %u of %u", kind == KIND_EVENT ? "Events" : "Contacts", i + 1, DmNumRecords(db));
    progress("Looking for changes made here...", line);
    if (DmRecordInfo(db, i, &attr, &uid, NULL) != errNone) { i++; continue; }
    mi = mapFind(kind, uid, NULL, &m);
    if (attr & dmRecAttrDelete) {
      if (mi >= 0) { if (!m.readonly) writeDelete(kind, m.cal, m.key); DmRemoveRecord(mapDB, mi); mapIndex(); }
      DmRemoveRecord(db, i);
      continue;
    }
    if (changedHere(db, i, attr, mi, &m)) {
      if (mi < 0) {
        MemSet(&m, sizeof(m), 0);
        m.kind = kind;
        m.palmUID = uid;
        StrCopy(m.cal, defColl);
        makeUID(uid, m.key);
      }
      if (kind == KIND_EVENT) {
        ApptDBRecordType r;
        if (ApptGetRecord(db, i, &r, &h) == errNone) { exportEvent(&r, &m); MemHandleUnlock(h); m.local = recHash(db, i); mapPut(mi, &m); }
      } else {
        AddrDBRecordType r;
        if (AddrDBGetRecord(db, i, &r, &h) == errNone) { exportContact(&r, &m); MemHandleUnlock(h); m.local = recHash(db, i); mapPut(mi, &m); }
      }
    }
    attr &= ~dmRecAttrDirty;
    DmSetRecordInfo(db, i, &attr, NULL);
    i++;
  }

  // mapped items whose Palm record is gone
  loadUids(db);
  n = DmNumRecords(mapDB);
  for (i = 0; i < n; ) {
    h = DmQueryRecord(mapDB, i);
    if (!h) { i++; continue; }
    m = *(MapRec *)MemHandleLock(h);
    MemHandleUnlock(h);
    if (m.kind == kind && !hasUid(m.palmUID)) {
      if (!m.readonly) writeDelete(kind, m.cal, m.key);
      DmRemoveRecord(mapDB, i);
      n--;
    } else i++;
  }
  mapIndex();
  origFree();
}

// ---------------------------------------------------------------- pull bookkeeping
static UInt32 *seen;
static UInt32 nSeen, seenMax;
static Boolean seenSorted;

static void markSeen(UInt8 kind, const char *key) {
  if (nSeen == seenMax) {
    UInt32 *n = MemPtrNew((seenMax + 1024) * sizeof(UInt32));
    if (!n) return;
    if (seen) { MemMove(n, seen, nSeen * sizeof(UInt32)); MemPtrFree(seen); }
    seen = n;
    seenMax += 1024;
  }
  seen[nSeen++] = keyHash(kind, key);
  seenSorted = false;
}

static Boolean wasSeen(UInt8 kind, const char *key) {
  UInt32 h = keyHash(kind, key), i, j;
  Int32 lo = 0, hi = (Int32)nSeen - 1;
  if (!seenSorted) {
    for (i = 1; i < nSeen; i++) {
      UInt32 v = seen[i];
      for (j = i; j > 0 && seen[j - 1] > v; j--) seen[j] = seen[j - 1];
      seen[j] = v;
    }
    seenSorted = true;
  }
  while (lo <= hi) {
    Int32 mid = (lo + hi) / 2;
    if (seen[mid] == h) return true;
    if (seen[mid] < h) lo = mid + 1; else hi = mid - 1;
  }
  return false;
}

// remove records of collections that were downloaded but no longer hold the item
static void dropVanished(UInt8 kind, DmOpenRef db) {
  UInt16 i, n = DmNumRecords(mapDB), idx;
  MemHandle h;
  MapRec m;
  progress("Removing items deleted in Nextcloud...", NULL);
  for (i = 0; i < n; ) {
    h = DmQueryRecord(mapDB, i);
    if (!h) { i++; continue; }
    m = *(MapRec *)MemHandleLock(h);
    MemHandleUnlock(h);
    if (m.kind == kind && m.hash != 0 && wasPulled(kind == KIND_NOTE ? "notes" : m.cal) && !wasSeen(kind, m.key)) {
      if (DmFindRecordByID(db, m.palmUID, &idx) == errNone) DmRemoveRecord(db, idx);
      DmRemoveRecord(mapDB, i);
      n--;
    } else i++;
  }
  mapIndex();
}

static void clearDirty(DmOpenRef db, UInt16 idx, UInt32 *uid) {
  UInt16 attr;
  DmRecordInfo(db, idx, &attr, uid, NULL);
  attr &= ~dmRecAttrDirty;
  DmSetRecordInfo(db, idx, &attr, NULL);
}

// ---------------------------------------------------------------- events: Nextcloud -> Palm
static void importEvent(const char *cal, char *ev, UInt32 evLen) {
  char uid[KEYLEN], rid[24], key[KEYLEN], start[24], end[24], summary[256], descr[1024], params[60];
  Boolean allDay = false, dOnly = false;
  DateTimeType s, e;
  ApptDateTimeType when;
  ApptDBRecordType r;
  MapRec m;
  Int16 mi;
  UInt16 idx;
  UInt32 lost = utf8ToPalm(ev), h, newUID;

  evLen = slen(ev);
  h = fnv(ev, evLen);
  rid[0] = 0;
  if (!prop(ev, "UID", uid, sizeof(uid) - 26, NULL, 0)) return;
  StrCopy(key, uid);
  if (prop(ev, "RECURRENCE-ID", rid, sizeof(rid), NULL, 0)) { StrCat(key, "|"); StrCat(key, rid); }
  markSeen(KIND_EVENT, key);
  mi = mapFind(KIND_EVENT, 0, key, &m);
  if (mi >= 0 && m.hash == h) return;   // unchanged

  if (!prop(ev, "DTSTART", start, sizeof(start), params, sizeof(params))) return;
  parseWhen(start, &allDay, &s);
  if (StrStr(params, "VALUE=DATE") && !StrStr(params, "VALUE=DATE-")) allDay = true;
  if (!prop(ev, "DTEND", end, sizeof(end), NULL, 0)) StrCopy(end, start);
  parseWhen(end, &dOnly, &e);
  if (!prop(ev, "SUMMARY", summary, sizeof(summary), NULL, 0)) summary[0] = 0;
  icsUnescape(summary);
  if (!summary[0]) StrCopy(summary, "(no title)");
  descr[0] = 0;
  if (prop(ev, "LOCATION", descr, 200, NULL, 0)) { icsUnescape(descr); StrCat(descr, "\n"); }
  { char d2[800];
    if (prop(ev, "DESCRIPTION", d2, sizeof(d2), NULL, 0)) { icsUnescape(d2); StrCat(descr, d2); } }

  MemSet(&r, sizeof(r), 0);
  MemSet(&when, sizeof(when), 0);
  when.date.year = s.year - firstYear; when.date.month = s.month; when.date.day = s.day;
  if (allDay) {
    when.startTime.hours = when.startTime.minutes = 0xff;   // apptNoTime
    when.endTime.hours = when.endTime.minutes = 0xff;
  } else {
    when.startTime.hours = s.hour; when.startTime.minutes = s.minute;
    if (e.year == s.year && e.month == s.month && e.day == s.day && (e.hour > s.hour || (e.hour == s.hour && e.minute >= s.minute))) {
      when.endTime.hours = e.hour; when.endTime.minutes = e.minute;
    } else {   // ends on a later day: Date Book entries end the same day
      when.endTime.hours = 23; when.endTime.minutes = 55;
    }
  }
  r.when = &when;
  r.description = summary;
  r.note = descr[0] ? descr : NULL;

  if (mi >= 0 && DmFindRecordByID(apptDB, m.palmUID, &idx) == errNone) DmRemoveRecord(apptDB, idx);
  if (ApptNewRecord(apptDB, &r, &idx) == errNone) {
    clearDirty(apptDB, idx, &newUID);
    if (mi < 0) { MemSet(&m, sizeof(m), 0); StrCopy(m.key, key); m.kind = KIND_EVENT; }
    m.palmUID = newUID;
    m.hash = h;
    m.local = recHash(apptDB, idx);
    m.readonly = rid[0] != 0 || prop(ev, "RRULE", start, sizeof(start), NULL, 0) || lost > 0;
    StrNCopy(m.cal, cal, sizeof(m.cal) - 1);
    mapPut(mi, &m);
    nIn++;
  }
}

static UInt16 countBlocks(const char *data, const char *begin) {
  UInt16 n = 0;
  const char *p = data;
  while ((p = StrStr(p, begin)) != NULL) { n++; p++; }
  return n;
}

static void pullCalendar(const char *cal, const char *path) {
  char *data, *p, *e, line[80];
  UInt16 n = 0, total;
  if ((data = readFile(path, NULL)) == NULL) return;
  xmlUnescape(data);
  unfold(data);
  total = countBlocks(data, "BEGIN:VEVENT");
  p = data;
  while ((p = StrStr(p, "BEGIN:VEVENT")) != NULL) {
    if ((e = StrStr(p, "END:VEVENT")) == NULL) break;
    *e = 0;
    StrPrintF(line, "%s: event %u of %u", cal, ++n, total);
    progress("Updating Date Book...", line);
    importEvent(cal, p, (UInt32)(e - p));
    p = e + 1;
  }
  MemPtrFree(data);
}

// ---------------------------------------------------------------- contacts: Nextcloud -> Palm
static void importContact(const char *book, char *vc, UInt32 vcLen) {
  static char buf[3000];
  char uid[KEYLEN], params[80], v[600], *parts[8], *line;
  char *store[ad_addressFieldsCount];
  AddrDBRecordType r;
  MapRec m;
  Int16 mi;
  UInt16 idx, i, nphone = 0, used = 0;
  UInt32 lost = utf8ToPalm(vc), h, newUID;

  vcLen = slen(vc);
  h = fnv(vc, vcLen);

  if (!prop(vc, "UID", uid, sizeof(uid), NULL, 0)) return;
  markSeen(KIND_CONTACT, uid);
  mi = mapFind(KIND_CONTACT, 0, uid, &m);
  if (mi >= 0 && m.hash == h) return;

  MemSet(&r, sizeof(r), 0);
  MemSet(store, sizeof(store), 0);
  buf[0] = 0;
#define KEEP(field, text) do { UInt16 L = StrLen(text); if (L && used + L + 1 < sizeof(buf)) { StrCopy(buf + used, text); store[field] = buf + used; used += L + 1; } } while (0)

  if (prop(vc, "N", v, sizeof(v), NULL, 0)) {
    UInt16 n = splitSemi(v, parts, 5);
    if (n > 0 && parts[0][0]) KEEP(ad_name, parts[0]);
    if (n > 1 && parts[1][0]) KEEP(ad_firstName, parts[1]);
  }
  if (!store[ad_name] && !store[ad_firstName] && prop(vc, "FN", v, sizeof(v), NULL, 0)) { icsUnescape(v); KEEP(ad_name, v); }
  if (prop(vc, "ORG", v, sizeof(v), NULL, 0)) { UInt16 n = splitSemi(v, parts, 3); if (n && parts[0][0]) KEEP(ad_company, parts[0]); }
  if (prop(vc, "TITLE", v, sizeof(v), NULL, 0)) { icsUnescape(v); KEEP(ad_title, v); }
  if (prop(vc, "NOTE", v, sizeof(v), NULL, 0)) { icsUnescape(v); KEEP(ad_note, v); }
  if (prop(vc, "ADR", v, sizeof(v), NULL, 0)) {
    UInt16 n = splitSemi(v, parts, 7);
    if (n > 2 && parts[2][0]) KEEP(ad_address, parts[2]);
    if (n > 3 && parts[3][0]) KEEP(ad_city, parts[3]);
    if (n > 4 && parts[4][0]) KEEP(ad_state, parts[4]);
    if (n > 5 && parts[5][0]) KEEP(ad_zipCode, parts[5]);
    if (n > 6 && parts[6][0]) KEEP(ad_country, parts[6]);
  }
  // phones and e-mails, in order, into the five phone slots
  for (line = vc; line && *line && nphone < 5; ) {
    Boolean isTel = !StrNCompare(line, "TEL", 3) && (line[3] == ':' || line[3] == ';');
    Boolean isMail = !StrNCompare(line, "EMAIL", 5) && (line[5] == ':' || line[5] == ';');
    if (isTel || isMail) {
      char *colon = StrChr(line, ':'), *nl = StrChr(line, '\n');
      if (colon && (!nl || colon < nl)) {
        UInt16 pl = (UInt16)(colon - line), vl = nl ? (UInt16)(nl - colon - 1) : StrLen(colon + 1);
        UInt32 lbl;
        if (pl > 79) pl = 79;
        MemMove(params, line, pl); params[pl] = 0;
        if (vl > sizeof(v) - 1) vl = sizeof(v) - 1;
        MemMove(v, colon + 1, vl); v[vl] = 0;
        icsUnescape(v);
        if (StrNCompare(v, "tel:", 4) == 0) MemMove(v, v + 4, StrLen(v + 4) + 1);
        { char *t = v; while (*t == ' ') t++; if (t != v) MemMove(v, t, StrLen(t) + 1); }
        if (!v[0]) { line = StrChr(line, '\n'); if (line) line++; continue; }   // empty number: Address Book can't store it
        if (isMail) lbl = emailLabel;
        else if (hasType(params, "cell")) lbl = mobileLabel;
        else if (hasType(params, "fax")) lbl = faxLabel;
        else if (hasType(params, "pager")) lbl = pagerLabel;
        else if (hasType(params, "work")) lbl = workLabel;
        else if (hasType(params, "home")) lbl = homeLabel;
        else lbl = otherLabel;
        KEEP(ad_phone1 + nphone, v);
        switch (nphone) {
          case 0: r.options.phones.phone1 = lbl; break;
          case 1: r.options.phones.phone2 = lbl; break;
          case 2: r.options.phones.phone3 = lbl; break;
          case 3: r.options.phones.phone4 = lbl; break;
          default: r.options.phones.phone5 = lbl; break;
        }
        nphone++;
      }
    }
    line = StrChr(line, '\n');
    if (line) line++;
  }
  // default labels for empty slots, as Address Book does
  if (nphone < 2) r.options.phones.phone2 = homeLabel;
  if (nphone < 3) r.options.phones.phone3 = faxLabel;
  if (nphone < 4) r.options.phones.phone4 = otherLabel;
  if (nphone < 5) r.options.phones.phone5 = emailLabel;
  if (nphone < 1) r.options.phones.phone1 = workLabel;
  { Boolean any = false;
    for (i = 0; i < ad_addressFieldsCount; i++) if (store[i]) any = true;
    if (!any) KEEP(ad_name, "(no name)"); }
  for (i = 0; i < ad_addressFieldsCount; i++) r.fields[i] = store[i];

  if (mi >= 0 && DmFindRecordByID(addrDB, m.palmUID, &idx) == errNone) DmRemoveRecord(addrDB, idx);
  if (AddrDBNewRecord(addrDB, &r, &idx) == errNone) {
    clearDirty(addrDB, idx, &newUID);
    if (mi < 0) { MemSet(&m, sizeof(m), 0); StrCopy(m.key, uid); m.kind = KIND_CONTACT; }
    m.palmUID = newUID;
    m.hash = h;
    m.local = recHash(addrDB, idx);
    // edits are only sent back when Palm holds every phone, e-mail and address of the contact
    // and when it has characters Palm can't show (emoji), which an edit here would drop
    m.readonly = (countProp(vc, "TEL") + countProp(vc, "EMAIL") > 5) || countProp(vc, "ADR") > 1 || lost > 0;
    StrNCopy(m.cal, book, sizeof(m.cal) - 1);
    mapPut(mi, &m);
    nCIn++;
  }
#undef KEEP
}

static void pullContacts(const char *book, const char *path) {
  char *data, *p, *e, line[80];
  UInt16 n = 0, total;
  if ((data = readFile(path, NULL)) == NULL) return;
  unfold(data);
  total = countBlocks(data, "BEGIN:VCARD");
  p = data;
  while ((p = StrStr(p, "BEGIN:VCARD")) != NULL) {
    if ((e = StrStr(p, "END:VCARD")) == NULL) break;
    *e = 0;
    StrPrintF(line, "%s: contact %u of %u", book, ++n, total);
    progress("Updating Address Book...", line);
    importContact(book, p, (UInt32)(e - p));
    p = e + 1;
  }
  MemPtrFree(data);
}

// ---------------------------------------------------------------- pull: every downloaded collection
static void pull(void) {
  FileRef dir;
  UInt32 it = vfsIteratorStart;
  FileInfoType info;
  char names[24][48], name[64], path[96], keep[64], coll[40], *dot;
  UInt16 n, k, count = 0;

  nSeen = 0;
  pulled[0] = '|'; pulled[1] = 0;
  mapIndex();

  // list first: the files are renamed while being processed
  if (VFSFileOpen(vol, BASE "/in", vfsModeRead, &dir) == errNone) {
    info.nameP = name;
    info.nameBufLen = sizeof(name);
    while (it != vfsIteratorStop && count < 24 && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
      if (!StrNCompare(name, "o_", 2) || StrLen(name) >= 48) continue;   // o_ = kept from the last sync
      if (!StrNCompare(name, "r_", 2) || !StrNCompare(name, "deck_", 5)) continue;   // API answers, Deck: below
      StrCopy(names[count++], name);
    }
    VFSFileClose(dir);
  }

  for (k = 0; k < count; k++) {
    Boolean isAB = !StrNCompare(names[k], "ab_", 3);
    const char *base = isAB ? names[k] + 3 : names[k];
    if ((dot = StrChr(base, '.')) == NULL) continue;
    n = (UInt16)(dot - base);
    if (n > 39) n = 39;
    MemMove(coll, base, n);
    coll[n] = 0;
    StrPrintF(path, BASE "/in/%s", names[k]);
    if (!StrCompare(names[k], "notes.json")) { if (memoDB) { notesCreated(); pullNotes(path); StrCopy(coll, "notes"); n = 5; } else continue; }
    else if (isAB && addrDB) pullContacts(coll, path);
    else if (!isAB && apptDB && StrStr(names[k], ".xml")) pullCalendar(coll, path);
    else continue;
    if (StrLen(pulled) + n + 2 < sizeof(pulled)) { StrCat(pulled, coll); StrCat(pulled, "|"); }
    StrPrintF(keep, BASE "/in/o_%s", names[k]);
    VFSFileDelete(vol, keep);
    if (VFSFileRename(vol, path, keep) != errNone) {   // PumpkinOS takes a full path; Palm OS takes a name
      StrPrintF(keep, "o_%s", names[k]);
      if (VFSFileRename(vol, path, keep) != errNone) VFSFileDelete(vol, path);
    }
  }

  if (apptDB) dropVanished(KIND_EVENT, apptDB);
  if (addrDB) dropVanished(KIND_CONTACT, addrDB);
  if (memoDB) dropVanished(KIND_NOTE, memoDB);
  pullDeck();
  if (addrDB && !exists(BASE "/sorted-v2")) {
    // once: records imported before the collation fix are out of order, which breaks Look Up. New records
    // go in at their sorted place, so later syncs don't need this.
    AddrAppInfoPtr ai = AddrDBAppInfoGetPtr(addrDB);
    Boolean byCompany = ai ? ai->misc.sortByCompany : false;
    if (ai) MemPtrUnlock(ai);
    lastProgress = 0;
    progress("Sorting Address Book (once)...", NULL);
    AddrDBChangeSortOrder(addrDB, byCompany);
    writeFile(BASE "/sorted-v2", "", 0);
  }
  if (seen) MemPtrFree(seen);
  seen = NULL;
  nSeen = seenMax = 0;
  ixFree();
}


// ---------------------------------------------------------------- JSON (Notes and Deck answers)
// A small parser into an array of nodes; strings are unescaped in place (\uXXXX becomes UTF-8).
#define J_OBJ 1
#define J_ARR 2
#define J_STR 3
#define J_NUM 4
#define J_TRUE 5
#define J_FALSE 6
#define J_NULL 7
typedef struct { UInt8 type; char *key, *str; Int32 num, child, next; } JNode;
static JNode *jn;
static Int32 jnN, jnMax;
static char *jp;

static Int32 jnew(UInt8 type) {
  if (jnN == jnMax) {
    JNode *n = MemPtrNew((jnMax + 1024) * sizeof(JNode));
    if (!n) return -1;
    if (jn) { MemMove(n, jn, jnN * sizeof(JNode)); MemPtrFree(jn); }
    jn = n;
    jnMax += 1024;
  }
  MemSet(&jn[jnN], sizeof(JNode), 0);
  jn[jnN].type = type;
  jn[jnN].child = jn[jnN].next = -1;
  return jnN++;
}

static void jws(void) { while (*jp == ' ' || *jp == '\n' || *jp == '\r' || *jp == '\t') jp++; }

static UInt16 jhex(const char *s) {
  UInt16 v = 0, i;
  for (i = 0; i < 4; i++) {
    char c = s[i];
    v <<= 4;
    if (c >= '0' && c <= '9') v |= c - '0';
    else if (c >= 'a' && c <= 'f') v |= c - 'a' + 10;
    else if (c >= 'A' && c <= 'F') v |= c - 'A' + 10;
  }
  return v;
}

static char *jstring(void) {   // jp at the opening quote
  char *out = ++jp, *w = out, c;
  while ((c = *jp) != 0) {
    jp++;
    if (c == '"') break;
    if (c != '\\') { *w++ = c; continue; }
    c = *jp++;
    switch (c) {
      case 'n': *w++ = '\n'; break;
      case 't': *w++ = '\t'; break;
      case 'r': break;
      case 'b': case 'f': break;
      case 'u': {
        UInt32 u = jhex(jp);
        jp += 4;
        if (u >= 0xd800 && u < 0xdc00 && jp[0] == '\\' && jp[1] == 'u') {
          UInt32 lo = jhex(jp + 2);
          jp += 6;
          u = 0x10000 + ((u - 0xd800) << 10) + (lo - 0xdc00);
        }
        if (u < 0x80) *w++ = (char)u;
        else if (u < 0x800) { *w++ = (char)(0xc0 | (u >> 6)); *w++ = (char)(0x80 | (u & 0x3f)); }
        else if (u < 0x10000) { *w++ = (char)(0xe0 | (u >> 12)); *w++ = (char)(0x80 | ((u >> 6) & 0x3f)); *w++ = (char)(0x80 | (u & 0x3f)); }
        else { *w++ = (char)(0xf0 | (u >> 18)); *w++ = (char)(0x80 | ((u >> 12) & 0x3f)); *w++ = (char)(0x80 | ((u >> 6) & 0x3f)); *w++ = (char)(0x80 | (u & 0x3f)); }
        break;
      }
      case 0: jp--; break;
      default: *w++ = c; break;   // \" \\ \/
    }
  }
  *w = 0;
  return out;
}

static Int32 jvalue(void) {
  Int32 n, last = -1, c;
  jws();
  switch (*jp) {
    case '{': case '[': {
      Boolean obj = *jp == '{';
      char close = obj ? '}' : ']';
      if ((n = jnew(obj ? J_OBJ : J_ARR)) < 0) return -1;
      jp++;
      for (;;) {
        char *key = NULL;
        jws();
        if (*jp == close) { jp++; break; }
        if (!*jp) break;
        if (obj) {
          if (*jp != '"') return -1;
          key = jstring();
          jws();
          if (*jp == ':') jp++;
        }
        if ((c = jvalue()) < 0) return -1;
        jn[c].key = key;
        if (last < 0) jn[n].child = c; else jn[last].next = c;
        last = c;
        jws();
        if (*jp == ',') jp++;
      }
      return n;
    }
    case '"':
      if ((n = jnew(J_STR)) < 0) return -1;
      jn[n].str = jstring();
      return n;
    case 't': jp += 4; return jnew(J_TRUE);
    case 'f': jp += 5; return jnew(J_FALSE);
    case 'n': jp += 4; return jnew(J_NULL);
    default: {
      Boolean neg = false;
      Int32 v = 0;
      if ((n = jnew(J_NUM)) < 0) return -1;
      if (*jp == '-') { neg = true; jp++; }
      while (*jp >= '0' && *jp <= '9') v = v * 10 + (*jp++ - '0');
      while ((*jp >= '0' && *jp <= '9') || *jp == '.' || *jp == 'e' || *jp == 'E' || *jp == '+' || *jp == '-') jp++;
      jn[n].num = neg ? -v : v;
      return n;
    }
  }
}

static Int32 jparse(char *text) { jnN = 0; jp = text; return jvalue(); }
static void jfree(void) { if (jn) MemPtrFree(jn); jn = NULL; jnN = jnMax = 0; }

static Int32 jget(Int32 obj, const char *key) {
  Int32 c;
  if (obj < 0) return -1;
  for (c = jn[obj].child; c >= 0; c = jn[c].next) if (jn[c].key && !StrCompare(jn[c].key, key)) return c;
  return -1;
}
static Int32 jint(Int32 obj, const char *key) { Int32 c = jget(obj, key); return c >= 0 && jn[c].type == J_NUM ? jn[c].num : 0; }
static char *jstr(Int32 obj, const char *key) { Int32 c = jget(obj, key); return c >= 0 && jn[c].type == J_STR ? jn[c].str : NULL; }
static Boolean jtrue(Int32 obj, const char *key) { Int32 c = jget(obj, key); return c >= 0 && jn[c].type == J_TRUE; }

// Palm text -> JSON string body (UTF-8, escaped), appended
static void jsonText(char *dst, UInt32 max, const char *src) {
  UInt32 n = slen(dst);
  const UInt8 *s = (const UInt8 *)(src ? src : "");
  for (; *s && n + 8 < max; s++) {
    UInt16 c = *s;
    if (c >= 0x80 && c < 0xa0) c = cp1252hi[c - 0x80];
    if (c == '"' || c == '\\') { dst[n++] = '\\'; dst[n++] = (char)c; }
    else if (c == '\n') { dst[n++] = '\\'; dst[n++] = 'n'; }
    else if (c == '\t') { dst[n++] = '\\'; dst[n++] = 't'; }
    else if (c < 0x20) continue;
    else if (c < 0x80) dst[n++] = (char)c;
    else if (c < 0x800) { dst[n++] = (char)(0xc0 | (c >> 6)); dst[n++] = (char)(0x80 | (c & 0x3f)); }
    else { dst[n++] = (char)(0xe0 | (c >> 12)); dst[n++] = (char)(0x80 | ((c >> 6) & 0x3f)); dst[n++] = (char)(0x80 | (c & 0x3f)); }
  }
  dst[n] = 0;
}

// ---------------------------------------------------------------- notes: Memo Pad <-> Nextcloud Notes
// A memo is the note's whole text (Nextcloud takes the first line as the title, as Memo Pad does). The note's
// category becomes a Memo Pad category when there is room (15 at most, 15 characters each); the full name is
// kept in MapRec.cal. Notes Memo Pad can't hold whole (over 4000 characters) come read-only.
#define NOTES_API "/index.php/apps/notes/api/v1/notes"
#define NOTE_MAX  4000
static UInt16 nNIn, nNOut;

static void apiCall(const char *file, const char *method, const char *path, const char *body) {
  char *buf, fp[96];
  UInt32 n = (body ? slen(body) : 0) + 200;
  if ((buf = MemPtrNew(n)) == NULL) return;
  StrPrintF(buf, "%s %s\n", method, path);
  if (body) StrCat(buf, body);
  StrPrintF(fp, BASE "/out/%s.api", file);
  writeFile(fp, buf, slen(buf));
  MemPtrFree(buf);
}

static void exportNote(DmOpenRef db, UInt16 idx, MapRec *m) {
  MemHandle h = DmQueryRecord(db, idx);
  UInt16 attr, cat;
  char *text, *body, catName[dmCategoryLength], path[80], file[60];
  UInt32 n;
  if (!h) return;
  text = MemHandleLock(h);
  if (!text[0] && m->key[0] != 'n') { MemHandleUnlock(h); return; }   // an empty memo never blanks a note
  n = slen(text) * 3 + 400;
  if ((body = MemPtrNew(n)) == NULL) { MemHandleUnlock(h); return; }
  DmRecordInfo(db, idx, &attr, NULL, NULL);
  cat = attr & dmRecAttrCategoryMask;
  catName[0] = 0;
  if (cat != dmUnfiledCategory) CategoryGetName(db, cat, catName);
  // keep the full Nextcloud category name when Memo Pad shows its first 15 characters
  if (catName[0] && StrNCompare(m->cal, catName, StrLen(catName)) == 0) StrCopy(catName, "");
  StrCopy(body, "{\"content\":\"");
  jsonText(body, n - 100, text);
  StrCat(body, "\",\"category\":\"");
  if (catName[0]) jsonText(body, n - 10, catName);
  else if (cat != dmUnfiledCategory) jsonText(body, n - 10, m->cal);
  StrCat(body, "\"}");
  MemHandleUnlock(h);
  if (m->key[0] == 'n') {   // not on the server yet: create it; the answer gives its id (see notesCreated)
    StrPrintF(file, "note_%s", m->key);
    apiCall(file, "POST", NOTES_API, body);
  } else {
    StrPrintF(file, "note_%s", m->key);
    StrPrintF(path, NOTES_API "/%s", m->key);
    apiCall(file, "PUT", path, body);
  }
  MemPtrFree(body);
  nNOut++;
}

static void deleteNote(MapRec *m) {
  char file[60], path[80];
  StrPrintF(file, "note_%s", m->key);
  if (m->key[0] == 'n') {   // never sent: drop the pending creation
    StrPrintF(path, BASE "/out/%s.api", file);
    VFSFileDelete(vol, path);
    return;
  }
  StrPrintF(file, "note_%s_del", m->key);
  StrPrintF(path, NOTES_API "/%s", m->key);
  apiCall(file, "DELETE", path, NULL);
  nDel++;
}

static void pushNotes(void) {
  UInt16 i, attr, n;
  UInt32 uid;
  MemHandle h;
  MapRec m;
  Int16 mi;
  mapIndex();
  for (i = 0; i < DmNumRecords(memoDB); ) {
    char line[40];
    StrPrintF(line, "Memos %u of %u", i + 1, DmNumRecords(memoDB));
    progress("Looking for changes made here...", line);
    if (DmRecordInfo(memoDB, i, &attr, &uid, NULL) != errNone) { i++; continue; }
    mi = mapFind(KIND_NOTE, uid, NULL, &m);
    if (attr & dmRecAttrDelete) {
      if (mi >= 0) { if (!m.readonly) deleteNote(&m); DmRemoveRecord(mapDB, mi); mapIndex(); }
      DmRemoveRecord(memoDB, i);
      continue;
    }
    if (changedHere(memoDB, i, attr, mi, &m)) {
      if (mi < 0) {
        MemSet(&m, sizeof(m), 0);
        m.kind = KIND_NOTE;
        m.palmUID = uid;
        StrPrintF(m.key, "n%lx", uid);
      }
      exportNote(memoDB, i, &m);
      m.local = recHash(memoDB, i);
      mapPut(mi, &m);
    }
    attr &= ~dmRecAttrDirty;
    DmSetRecordInfo(memoDB, i, &attr, NULL);
    i++;
  }
  loadUids(memoDB);
  n = DmNumRecords(mapDB);
  for (i = 0; i < n; ) {
    h = DmQueryRecord(mapDB, i);
    if (!h) { i++; continue; }
    m = *(MapRec *)MemHandleLock(h);
    MemHandleUnlock(h);
    if (m.kind == KIND_NOTE && !hasUid(m.palmUID)) {
      if (!m.readonly) deleteNote(&m);
      DmRemoveRecord(mapDB, i);
      n--;
    } else i++;
  }
  mapIndex();
}

// notes created here: ncsync.sh kept Nextcloud's answer in in/r_note_n<uid>.json; take the new id from it
static void notesCreated(void) {
  UInt16 i, n = DmNumRecords(mapDB);
  MemHandle h;
  MapRec m;
  for (i = 0; i < n; i++) {
    char path[96], *data;
    Int32 root, id;
    if ((h = DmQueryRecord(mapDB, i)) == NULL) continue;
    m = *(MapRec *)MemHandleLock(h);
    MemHandleUnlock(h);
    if (m.kind != KIND_NOTE || m.key[0] != 'n') continue;
    StrPrintF(path, BASE "/in/r_note_%s.json", m.key);
    if ((data = readFile(path, NULL)) == NULL) continue;
    root = jparse(data);
    id = root >= 0 ? jint(root, "id") : 0;
    jfree();
    MemPtrFree(data);
    VFSFileDelete(vol, path);
    if (id > 0) { StrPrintF(m.key, "%ld", id); mapPut(i, &m); }
  }
  mapIndex();
}

static UInt16 memoCategory(const char *name) {   // Memo Pad category for a Nextcloud category, made if there is room
  char palm[dmCategoryLength];
  UInt16 c, free = dmAllCategories;
  if (!name || !name[0]) return dmUnfiledCategory;
  StrNCopy(palm, name, dmCategoryLength - 1);
  palm[dmCategoryLength - 1] = 0;
  c = CategoryFind(memoDB, palm);
  if (c != dmAllCategories) return c;
  for (c = 1; c < dmRecNumCategories; c++) {
    char cur[dmCategoryLength];
    CategoryGetName(memoDB, c, cur);
    if (!cur[0]) { free = c; break; }
  }
  if (free == dmAllCategories) return dmUnfiledCategory;
  CategorySetName(memoDB, free, palm);
  return free;
}

static Boolean memoAdd(const char *text, UInt16 *idx) {   // new memo record at its sorted place
  UInt32 n = slen(text) + 1;
  MemHandle h = DmNewRecord(memoDB, idx, n);
  if (!h) return false;
  DmWrite(MemHandleLock(h), 0, text, n);
  MemHandleUnlock(h);
  DmReleaseRecord(memoDB, *idx, false);
  MemoSortRecord(memoDB, idx);
  return true;
}

static void pullNotes(const char *path) {
  char *data, key[16], line[60];
  Int32 root, it;
  UInt16 total = 0, k = 0;
  if ((data = readFile(path, NULL)) == NULL) return;
  root = jparse(data);
  if (root < 0 || jn[root].type != J_ARR) { jfree(); MemPtrFree(data); return; }
  for (it = jn[root].child; it >= 0; it = jn[it].next) total++;
  for (it = jn[root].child; it >= 0; it = jn[it].next) {
    char *content = jstr(it, "content"), *cat = jstr(it, "category"), *text;
    Int32 id = jint(it, "id");
    UInt32 h, lost, len;
    MapRec m;
    Int16 mi;
    UInt16 idx, attr, palmCat;
    StrPrintF(line, "note %u of %u", ++k, total);
    progress("Updating Memo Pad...", line);
    if (id <= 0 || !content) continue;
    StrPrintF(key, "%ld", id);
    markSeen(KIND_NOTE, key);
    h = fnv(content, slen(content)) ^ (cat ? fnv(cat, slen(cat)) : 0);
    mi = mapFind(KIND_NOTE, 0, key, &m);
    if (mi >= 0 && m.hash == h) continue;
    lost = utf8ToPalm(content);
    if (cat) lost += utf8ToPalm(cat);
    len = slen(content);
    if ((text = MemPtrNew((len > NOTE_MAX ? NOTE_MAX : len) + 80)) == NULL) continue;
    if (len > NOTE_MAX) {
      MemMove(text, content, NOTE_MAX - 60);
      text[NOTE_MAX - 60] = 0;
      StrCat(text, "\n\n[Shortened here. Edit this note on Nextcloud.]");
    } else StrCopy(text, content);
    if (!text[0]) StrCopy(text, "(empty note)");
    if (mi >= 0 && DmFindRecordByID(memoDB, m.palmUID, &idx) == errNone) DmRemoveRecord(memoDB, idx);
    idx = 0;
    if (memoAdd(text, &idx)) {
      palmCat = memoCategory(cat);
      if (mi < 0) { MemSet(&m, sizeof(m), 0); m.kind = KIND_NOTE; }
      DmRecordInfo(memoDB, idx, &attr, &m.palmUID, NULL);
      attr = (attr & ~(dmRecAttrCategoryMask | dmRecAttrDirty)) | palmCat;
      DmSetRecordInfo(memoDB, idx, &attr, NULL);
      StrCopy(m.key, key);
      m.hash = h;
      m.local = recHash(memoDB, idx);
      m.readonly = len > NOTE_MAX || lost > 0 || jtrue(it, "readonly");
      StrNCopy(m.cal, cat ? cat : "", sizeof(m.cal) - 1);
      m.cal[sizeof(m.cal) - 1] = 0;
      mapPut(mi, &m);
      nNIn++;
    }
    MemPtrFree(text);
  }
  jfree();
  MemPtrFree(data);
}

// Memo Pad's database, made the way Memo Pad makes it (its category names are a resource of the app)
static DmOpenRef openMemo(void) {
  DmOpenRef db = NULL, app = DmOpenDatabaseByTypeCreator(sysFileTApplication, sysFileCMemo, dmModeReadOnly);
  MemoGetDatabase(&db, dmModeReadWrite);
  if (app) DmCloseDatabase(app);
  return db;
}
void SetDBBackupBit(DmOpenRef dbP) { ToolsSetDBAttrBits(dbP, dmHdrAttrBackup); }

// ---------------------------------------------------------------- Deck: rebuilt from the server each sync
// in/deck_boards.json is GET /boards, in/deck_<id>.json is GET /boards/<id>/stacks (stacks with their cards).
static UInt16 nDeck;

static void deckAdd(DmOpenRef db, DeckHdr *hd, const char *title, const char *desc) {
  UInt16 at = dmMaxRecordIndex;
  UInt32 tl = slen(title ? title : ""), dl = slen(desc ? desc : "");
  MemHandle h = DmNewRecord(db, &at, sizeof(DeckHdr) + tl + dl + 2);
  char *p;
  if (!h) return;
  p = MemHandleLock(h);
  DmWrite(p, 0, hd, sizeof(DeckHdr));
  DmWrite(p, sizeof(DeckHdr), title ? title : "", tl + 1);
  DmWrite(p, sizeof(DeckHdr) + tl + 1, desc ? desc : "", dl + 1);
  MemHandleUnlock(h);
  DmReleaseRecord(db, at, false);
}

static void sortByOrder(Int32 *a, UInt16 n) {
  UInt16 i, j;
  for (i = 1; i < n; i++) {
    Int32 v = a[i];
    for (j = i; j > 0 && jint(a[j - 1], "order") > jint(v, "order"); j--) a[j] = a[j - 1];
    a[j] = v;
  }
}

static void copyIso(char *dst, const char *src) {   // "" for none; Palm text is plain ASCII here
  dst[0] = 0;
  if (src) { StrNCopy(dst, src, 27); dst[27] = 0; }
}

static void pullDeck(void) {
  char *boards, *data, path[96], line[60];
  Int32 broot, b;
  UInt16 nb = 0, kb = 0;
  LocalID id;
  DmOpenRef db;
  if ((boards = readFile(BASE "/in/deck_boards.json", NULL)) == NULL) return;
  if ((id = DmFindDatabase(0, DECKDB)) != 0) DmDeleteDatabase(0, id);
  if (DmCreateDatabase(0, DECKDB, DECKCREATOR, 'DATA', false) != errNone || (id = DmFindDatabase(0, DECKDB)) == 0 ||
      (db = DmOpenDatabase(0, id, dmModeReadWrite)) == NULL) { MemPtrFree(boards); return; }
  broot = jparse(boards);
  if (broot >= 0) for (b = jn[broot].child; b >= 0; b = jn[b].next) nb++;
  // board ids and titles first: the stacks files are parsed into the same node array
  {
    Int32 bids[32];
    char btitles[32][48];
    UInt16 k, nkeep = 0;
    if (broot >= 0) for (b = jn[broot].child; b >= 0 && nkeep < 32; b = jn[b].next) {
      char *t = jstr(b, "title");
      if (jtrue(b, "archived") || jint(b, "deletedAt") != 0) continue;
      bids[nkeep] = jint(b, "id");
      if (t) utf8ToPalm(t);
      StrNCopy(btitles[nkeep], t ? t : "Board", 47);
      btitles[nkeep][47] = 0;
      nkeep++;
    }
    jfree();
    for (k = 0; k < nkeep; k++) {
      DeckHdr hd;
      Int32 root, s, c, stacks[64], cards[256];
      UInt16 ns = 0, nc, i, j;
      StrPrintF(line, "board %u of %u", ++kb, nkeep);
      progress("Updating Deck...", line);
      MemSet(&hd, sizeof(hd), 0);
      hd.type = DECK_BOARD; hd.id = bids[k]; hd.board = bids[k];
      deckAdd(db, &hd, btitles[k], NULL);
      StrPrintF(path, BASE "/in/deck_%ld.json", bids[k]);
      if ((data = readFile(path, NULL)) == NULL) continue;
      root = jparse(data);
      if (root >= 0 && jn[root].type == J_ARR) for (s = jn[root].child; s >= 0 && ns < 64; s = jn[s].next) if (jint(s, "deletedAt") == 0) stacks[ns++] = s;
      sortByOrder(stacks, ns);
      for (i = 0; i < ns; i++) {
        char *t = jstr(stacks[i], "title");
        Int32 cl = jget(stacks[i], "cards");
        if (t) utf8ToPalm(t);
        MemSet(&hd, sizeof(hd), 0);
        hd.type = DECK_STACK; hd.id = jint(stacks[i], "id"); hd.board = bids[k]; hd.stack = hd.id; hd.order = jint(stacks[i], "order");
        deckAdd(db, &hd, t ? t : "Stack", NULL);
        nc = 0;
        if (cl >= 0 && jn[cl].type == J_ARR) for (c = jn[cl].child; c >= 0 && nc < 256; c = jn[c].next)
          if (!jtrue(c, "archived") && jint(c, "deletedAt") == 0) cards[nc++] = c;
        sortByOrder(cards, nc);
        for (j = 0; j < nc; j++) {
          char *ct = jstr(cards[j], "title"), *cd = jstr(cards[j], "description");
          Int32 ow = jget(cards[j], "owner");
          MemSet(&hd, sizeof(hd), 0);
          hd.type = DECK_CARD; hd.id = jint(cards[j], "id"); hd.board = bids[k]; hd.stack = hd.srvStack = jint(stacks[i], "id");
          hd.order = jint(cards[j], "order");
          copyIso(hd.due, jstr(cards[j], "duedate"));
          copyIso(hd.done, jstr(cards[j], "done"));
          if (ow >= 0 && jn[ow].type == J_OBJ) { char *u = jstr(ow, "uid"); if (u) StrNCopy(hd.owner, u, 39); }
          else if (ow >= 0 && jn[ow].type == J_STR) StrNCopy(hd.owner, jn[ow].str, 39);
          if (ct) utf8ToPalm(ct);
          if (cd) { utf8ToPalm(cd); if (slen(cd) > 2000) cd[2000] = 0; }
          deckAdd(db, &hd, ct ? ct : "", cd);
          nDeck++;
        }
      }
      jfree();
      MemPtrFree(data);
      VFSFileDelete(vol, path);
    }
  }
  DmCloseDatabase(db);
  MemPtrFree(boards);
  VFSFileDelete(vol, BASE "/in/deck_boards.json");
}

// open Date Book's and Address Book's databases, creating them the way the apps do if they don't exist yet
static DmOpenRef openAppt(void) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadWrite);
  if (!db && DmCreateDatabase(0, "DatebookDB", 'date', 'DATA', false) == errNone) {
    db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadWrite);
    if (db) { ToolsSetDBAttrBits(db, dmHdrAttrBackup); ApptAppInfoInit(db); }
  }
  return db;
}

// Address Book keeps its field labels ("Last name", "Mobile"...) as a resource of the app; it has to be
// open while its database is set up here, or the labels stay empty.
static DmOpenRef openAddr(void) {
  DmOpenRef db = NULL, app = DmOpenDatabaseByTypeCreator(sysFileTApplication, 'addr', dmModeReadOnly);
  AddrAppInfoPtr ai;
  AddrDBGetDatabase(&db, dmModeReadWrite);
  if (db && app && (ai = AddrDBAppInfoGetPtr(db)) != NULL) {
    Boolean empty = ai->fieldLabels[0][0] == 0;   // set up by an earlier version without the labels
    MemPtrUnlock(ai);
    if (empty) AddrDBAppInfoInit(db);
  }
  if (app) DmCloseDatabase(app);
  return db;
}

// ---------------------------------------------------------------- sync
static void syncNow(void) {
  UInt32 t0;
  char line[80];
  nIn = nOut = nDel = nCIn = nCOut = nNIn = nNOut = nDeck = 0;
  if (vol == 0xffff && !findVolume()) { show("No card volume", NULL); return; }
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSDirCreate(vol, BASE "/out");
  VFSDirCreate(vol, BASE "/in");
  loadStatus();
  apptDB = openAppt();
  addrDB = openAddr();
  memoDB = openMemo();
  if ((!apptDB && !addrDB) || !openMap()) { closeDBs(); show("Could not open Date Book", "or Address Book data."); return; }

  lastProgress = 0;
  progress("Looking for changes made here...", NULL);
  if (exists(BASE "/test_dirty")) {
    UInt16 i, attr;
    DmOpenRef dbs[3];
    dbs[0] = apptDB; dbs[1] = addrDB; dbs[2] = memoDB;
    for (attr = 0; attr < 3; attr++) if (dbs[attr]) for (i = 0; i < DmNumRecords(dbs[attr]); i++) {
      UInt16 a;
      DmRecordInfo(dbs[attr], i, &a, NULL, NULL);
      a |= dmRecAttrDirty;
      DmSetRecordInfo(dbs[attr], i, &a, NULL);
    }
    VFSFileDelete(vol, BASE "/test_dirty");
  }
  if (apptDB) pushDB(KIND_EVENT, apptDB, defaultCal);
  if (addrDB) pushDB(KIND_CONTACT, addrDB, defaultAB);
  if (memoDB) pushNotes();
  closeDBs();

  StrPrintF(line, "Talking to Nextcloud... (%u to send)", nOut + nCOut + nNOut + nDel);
  show(line, NULL);
  VFSFileDelete(vol, BASE "/done");
  writeFile(BASE "/request", "sync\n", 5);
  t0 = TimGetSeconds();
  lastProgress = 0;
  while (!exists(BASE "/done")) {
    char step[60] = "waiting for ncsync.sh";
    SysTaskDelay(SysTicksPerSecond() / 2);
    firstLine(BASE "/progress", step, sizeof(step));
    StrPrintF(line, "%s (%lu s)", step, TimGetSeconds() - t0);
    progress("Talking to Nextcloud...", line);
    if (TimGetSeconds() - t0 > 600) { show("No answer from ncsync.sh", "Is run.sh starting it?"); return; }
  }
  VFSFileDelete(vol, BASE "/done");
  loadStatus();

  lastProgress = 0;
  progress("Updating Date Book, Address Book and Memo Pad...", NULL);
  apptDB = openAppt();
  addrDB = openAddr();
  memoDB = openMemo();
  if (openMap()) pull();
  closeDBs();
  StrPrintF(line, "In: %u events, %u contacts, %u notes, %u cards.\nOut: %u.", nIn, nCIn, nNIn, nDeck, nOut + nCOut + nNOut);
  writeFile(BASE "/log", line, StrLen(line));
  StrPrintF(line, "In: %u, out: %u.", nIn + nCIn + nNIn + nDeck, nOut + nCOut + nNOut);   // the Log has it by kind
  syncing = false;
  synced = StrNCompare(statusLine, "error", 5) != 0;
  show(statusLine, line);
}

// Background push for Home (../ncpush.h): only what changed in Date Book and Address Book goes out, no download.
// Notes stay with the full sync (a new note's Nextcloud id only comes back with it).
static void pushOnly(void) {
  quiet = true;
  nOut = nDel = nCOut = 0;
  if ((vol != 0xffff || findVolume()) && exists(BASE "/account")) {
    loadStatus();
    apptDB = openAppt();
    addrDB = openAddr();
    if ((apptDB || addrDB) && openMap()) {
      if (apptDB) pushDB(KIND_EVENT, apptDB, defaultCal);
      if (addrDB) pushDB(KIND_CONTACT, addrDB, defaultAB);
    }
    closeDBs();
    if (nOut + nDel + nCOut) writeFile(BASE "/push", "push\n", 5);
  }
  quiet = false;
}

// ---------------------------------------------------------------- setup (Nextcloud Login Flow v2)
// The Kindle shows a QR code; the phone signs in and grants access; Nextcloud hands ncsync.sh an app password.
static UInt8 setupStage;   // 0 idle, 1 waiting for the login link, 2 showing QR and waiting for approval
static UInt32 setupT0;

static void setupMessage(const char *a, const char *b) {
  RectangleType r;
  Coord w, h;
  WinGetDisplayExtent(&w, &h);
  RctSetRectangle(&r, 0, 46, w, h - 46 - 16);
  WinEraseRectangle(&r, 0);
  FntSetFont(stdFont);
  if (a) WinDrawChars(a, StrLen(a), 4, 50);
  if (b) WinDrawChars(b, StrLen(b), 4, 62);
}

static void drawQR(const char *text) {
  static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(15)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(15)];
  Coord w, h, size, mod, x0, y0, x, y, top, bottom, side;
  RectangleType r;
  UInt16 prev;
  FontID old;
  if (!qrcodegen_encodeText(text, tmp, qr, qrcodegen_Ecc_LOW, 1, 15, qrcodegen_Mask_AUTO, true)) {
    setupMessage("Link too long for a QR code:", text);
    return;
  }
  setupMessage(NULL, NULL);
  // QR on the left, as large as the space allows; instructions on the right
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  WinGetDisplayExtent(&w, &h);
  size = qrcodegen_getSize(qr);
  top = 48 * 2;
  bottom = h - 16 * 2;
  mod = (bottom - top) / (size + 4);
  if (mod < 1) mod = 1;
  side = (size + 4) * mod;
  x0 = 2 * mod + 4;
  y0 = top + 2 * mod;
  for (y = 0; y < size; y++)
    for (x = 0; x < size; x++)
      if (qrcodegen_getModule(qr, x, y)) {
        RctSetRectangle(&r, x0 + x * mod, y0 + y * mod, mod, mod);
        WinDrawRectangle(&r, 0);
      }
  WinSetCoordinateSystem(prev);
  old = FntSetFont(stdFont);
  x = (side + 8) / 2 + 4;
  WinDrawChars("Scan with your phone,", 21, x, 52);
  WinDrawChars("sign in to Nextcloud", 20, x, 64);
  WinDrawChars("and tap Grant access.", 21, x, 76);
  FntSetFont(boldFont);
  WinDrawChars("Waiting...", 10, x, 96);
  FntSetFont(old);
}

static void setupConnect(void) {
  FormType *frm = FrmGetActiveForm();
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, ServerField));
  char *server = FldGetTextPtr(fld), req[200];
  if (!server || !server[0]) { setupMessage("Enter your Nextcloud address first,", "e.g. cloud.example.com"); return; }
  if (vol == 0xffff && !findVolume()) { setupMessage("No card volume", NULL); return; }
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/done");
  VFSFileDelete(vol, BASE "/loginurl");
  VFSFileDelete(vol, BASE "/login_result");
  VFSFileDelete(vol, BASE "/cancel");
  writeFile(BASE "/server", server, StrLen(server));
  StrPrintF(req, "login %s\n", server);
  writeFile(BASE "/request", req, StrLen(req));
  setupStage = 1;
  setupT0 = TimGetSeconds();
  setupMessage("Contacting your Nextcloud...", NULL);
}

static void setupCancel(void) {
  if (setupStage && vol != 0xffff) writeFile(BASE "/cancel", "", 0);
  setupStage = 0;
}

// called on nilEvent while the setup form is open
static void setupPoll(void) {
  char *s;
  if (setupStage == 1) {
    if (exists(BASE "/done")) {
      VFSFileDelete(vol, BASE "/done");
      if ((s = readFile(BASE "/loginurl", NULL)) != NULL) {
        char *nl = StrChr(s, '\n');
        if (nl) *nl = 0;
        drawQR(s);
        MemPtrFree(s);
        setupStage = 2;
      } else {
        loadStatus();
        setupMessage(statusLine, "Check the address and try again.");
        setupStage = 0;
      }
    } else if (TimGetSeconds() - setupT0 > 60) {
      setupMessage("No answer from ncsync.sh.", "Is run.sh starting it?");
      setupStage = 0;
    }
  } else if (setupStage == 2) {
    if ((s = readFile(BASE "/login_result", NULL)) != NULL) {
      char *nl = StrChr(s, '\n');
      if (nl) *nl = 0;
      setupMessage(s, "Tap Back, then Sync now.");
      MemPtrFree(s);
      VFSFileDelete(vol, BASE "/login_result");
      setupStage = 0;
    }
  }
}

static Boolean SetupHandler(EventType *e) {
  FormType *frm = FrmGetActiveForm();
  switch (e->eType) {
    case frmOpenEvent: {
      Coord w, h;
      RectangleType r;
      WinGetDisplayExtent(&w, &h);
      RctSetRectangle(&r, 0, 0, w, h);
      WinSetBounds(FrmGetWindowHandle(frm), &r);
      FrmDrawForm(frm);
      FntSetFont(stdFont);
      WinDrawChars("Enter your Nextcloud address, then Connect.", 43, 4, 34);
      { // prefill the last address used (written by this form and by ncsync.sh)
        char *srv;
        if ((vol != 0xffff || findVolume()) && (srv = readFile(BASE "/server", NULL)) != NULL) {
          FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, ServerField));
          char *nl = StrChr(srv, '\n');
          if (nl) *nl = 0;
          FldInsert(fld, srv, StrLen(srv));
          MemPtrFree(srv);
        }
      }
      FrmSetFocus(frm, FrmGetObjectIndex(frm, ServerField));
      setupStage = 0;
      return true;
    }
    case nilEvent:
      setupPoll();
      return true;
    case ctlSelectEvent:
      if (e->data.ctlSelect.controlID == ConnectButton) { setupConnect(); return true; }
      if (e->data.ctlSelect.controlID == CancelButton) { setupCancel(); FrmGotoForm(MainForm); return true; }
      break;
    default: break;
  }
  return false;
}

// ---------------------------------------------------------------- what to sync
// BASE/settings: one line per kind, NC_CAL=1 ... NC_FILES=0; ncsync.sh reads it after nextcloud.conf.
static const char *whatKey[5] = { "NC_CAL", "NC_CONTACTS", "NC_NOTES", "NC_DECK", "NC_FILES" };
static const UInt16 whatId[5] = { WhatCal, WhatContacts, WhatNotes, WhatDeck, WhatFiles };

static Boolean whatOn(const char *all, const char *key) {   // default on
  const char *p;
  UInt16 n = StrLen(key);
  for (p = all; p && *p; ) {
    if (!StrNCompare(p, key, n) && p[n] == '=') return p[n + 1] != '0';
    p = StrChr(p, '\n'); if (p) p++;
  }
  return true;
}

static void whatToSync(void) {
  FormType *frm = FrmInitForm(WhatForm);
  char *cur = (vol != 0xffff || findVolume()) ? readFile(BASE "/settings", NULL) : NULL;
  UInt16 i;
  for (i = 0; i < 5; i++) CtlSetValue(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, whatId[i])), whatOn(cur, whatKey[i]));
  if (FrmDoDialog(frm) == WhatOK && (vol != 0xffff || findVolume())) {
    char out[128], line[24];
    out[0] = 0;
    for (i = 0; i < 5; i++) {
      StrPrintF(line, "%s=%d\n", whatKey[i], CtlGetValue(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, whatId[i]))) ? 1 : 0);
      StrCat(out, line);
    }
    writeFile(BASE "/settings", out, StrLen(out));
  }
  if (cur) MemPtrFree(cur);
  FrmDeleteForm(frm);
}

// ---------------------------------------------------------------- app
static void redraw(void) { FrmDrawForm(FrmGetActiveForm()); draw(); }

static void startSync(void) {
  if (vol == 0xffff && !findVolume()) { show("No card volume", NULL); return; }
  if (!exists(BASE "/account")) { show("Set up your Nextcloud first.", NULL); return; }
  syncing = true; synced = false;
  draw();
  syncNow();
  if (syncing) { syncing = false; draw(); }       // it gave up on the way
}

static void tap(Coord x, Coord y) {
  KButton *b;
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
  b = kHit(x, y);
  WinSetCoordinateSystem(prev);
  if (b) {
    if (b->id == B_LOG) { logView = true; draw(); }
    else if (b->id == B_DONE) { logView = false; draw(); }
    else if (b->id == B_HELP) { FrmAlert(HelpAlert); redraw(); }
    return;
  }
  if (logView) return;
  if (y >= segY && y < segY + 30 && x >= W / 2 - 100 && x < W / 2 + 100) {
    if (x < W / 2) startSync(); else FrmGotoForm(SetupForm);
  } else if (y >= btnY && y < btnY + btnSize && x >= (W - btnSize) / 2 && x < (W + btnSize) / 2) {
    if (exists(BASE "/account")) startSync(); else FrmGotoForm(SetupForm);
  } else if (y >= popY - 4 && y < popY + 28 && x >= W / 2 - 100 && x < W / 2 + 100) {
    whatToSync();
    redraw();
  }
}

static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent:
      logView = syncing = synced = false;
      if (findVolume()) loadStatus();
      FrmDrawForm(FrmGetActiveForm());
      show(statusLine, NULL);
      return true;
    case frmUpdateEvent: case winDisplayChangedEvent:
      redraw();
      return true;
    case penDownEvent:
      if (e->screenY * 2 < KTITLE) break;
      tap(e->screenX * 2, e->screenY * 2);
      return true;
    case menuEvent:
      if (e->data.menu.itemID == aboutCmd) { FrmAlert(AboutAlert); redraw(); }
      if (e->data.menu.itemID == whatCmd) { whatToSync(); redraw(); }
      return true;
    default: break;
  }
  return false;
}

static Boolean AppHandleEvent(EventType *e) {
  if (e->eType == frmLoadEvent) {
    FormType *frm = FrmInitForm(e->data.frmLoad.formID);
    FrmSetActiveForm(frm);
    FrmSetEventHandler(frm, e->data.frmLoad.formID == SetupForm ? SetupHandler : MainHandler);
    return true;
  }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  Err err;
  if (cmd == sysAppLaunchCmdNormalLaunch) {
    FrmGotoForm(MainForm);
    do {
      EvtGetEvent(&e, setupStage ? SysTicksPerSecond() : evtWaitForever);
      if (SysHandleEvent(&e)) continue;
      if (MenuHandleEvent(NULL, &e, &err)) continue;
      if (AppHandleEvent(&e)) continue;
      FrmDispatchEvent(&e);
    } while (e.eType != appStopEvent);
    FrmCloseAllForms();
  } else if (cmd == sysAppLaunchCmdCustomBase + 1) {   // ncPushCmd, from Home
    pushOnly();
  }
  return 0;
}

// DateDB.c references this for alarm posting, which the sync never uses.
#include "Datebook.h"
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}

// AddressDB.c references this when it creates the database, which the sync never does (Address Book does).
#include "AddrTools.h"
void ToolsSetDBAttrBits(DmOpenRef dbP, UInt16 attrBits) {
  UInt16 attr, cardNo;
  LocalID dbID;
  if (DmOpenDatabaseInfo(dbP, &dbID, NULL, NULL, &cardNo, NULL) != errNone) return;
  DmDatabaseInfo(cardNo, dbID, NULL, &attr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
  attr |= attrBits;
  DmSetDatabaseInfo(cardNo, dbID, NULL, &attr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL);
}
