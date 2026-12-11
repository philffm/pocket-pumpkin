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
Err ApptAppInfoInit(DmOpenRef dbP);

#define CREATOR   'NCsy'
#define MAPDB     "NextcloudMapDB"
#define BASE      "/PALM/Nextcloud"
#define KEYLEN    120
#define KIND_EVENT   0
#define KIND_CONTACT 1

typedef struct {
  UInt32 palmUID;      // Palm record unique ID
  UInt32 hash;         // hash of the item last imported (0 = created on the Kindle, not yet seen back)
  UInt8  readonly;     // never pushed back (instance of a repeating event, or a contact Palm cannot hold whole)
  UInt8  kind;         // KIND_EVENT or KIND_CONTACT
  UInt8  pad[2];
  char   cal[40];      // calendar / address book id (last part of its URL)
  char   key[KEYLEN];  // UID, or UID|RECURRENCE-ID for event instances
} MapRec;

static void xmlUnescape(char *s);
static void unfold(char *s);
static Boolean prop(const char *blk, const char *name, char *val, UInt16 max, char *params, UInt16 pmax);
static void origFree(void);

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
static void show(const char *a, const char *b) {
  RectangleType r;
  Coord w, h;
  FormType *frm = FrmGetActiveForm();
  WinGetDisplayExtent(&w, &h);
  RctSetRectangle(&r, 0, 0, w, h);
  if (frm) WinSetBounds(FrmGetWindowHandle(frm), &r);
  RctSetRectangle(&r, 0, 16, w, h - 34);
  WinEraseRectangle(&r, 0);
  FntSetFont(boldFont);
  WinDrawChars("Calendar and Contacts", 21, 4, 22);
  FntSetFont(stdFont);
  WinDrawChars("Date Book and Address Book, both ways", 37, 4, 36);
  WinDrawChars("Status:", 7, 4, 56);
  WinDrawChars(a, StrLen(a), 44, 56);
  if (b) WinDrawChars(b, StrLen(b), 44, 68);
  { char *acc = readFile(BASE "/account", NULL);
    WinDrawChars("Account:", 8, 4, 88);
    if (acc) {
      char *nl = StrChr(acc, '\n');
      if (nl) *nl = 0;
      WinDrawChars(acc, StrLen(acc), 44, 88);
      MemPtrFree(acc);
    } else {
      WinDrawChars("not set up: tap Set up", 22, 44, 88);
    }
  }
}

// redraw the status at most every 2 seconds while a long step runs (e-ink: each redraw costs a refresh)
static UInt32 lastProgress;
static void progress(const char *a, const char *b) {
  UInt32 now = TimGetTicks();
  if (lastProgress && now - lastProgress < 2 * SysTicksPerSecond()) return;
  lastProgress = now;
  show(a, b);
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
  apptDB = addrDB = mapDB = NULL;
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
    if (mi < 0 || ((attr & dmRecAttrDirty) && !m.readonly)) {
      if (mi < 0) {
        MemSet(&m, sizeof(m), 0);
        m.kind = kind;
        m.palmUID = uid;
        StrCopy(m.cal, defColl);
        makeUID(uid, m.key);
      }
      if (kind == KIND_EVENT) {
        ApptDBRecordType r;
        if (ApptGetRecord(db, i, &r, &h) == errNone) { exportEvent(&r, &m); MemHandleUnlock(h); mapPut(mi, &m); }
      } else {
        AddrDBRecordType r;
        if (AddrDBGetRecord(db, i, &r, &h) == errNone) { exportContact(&r, &m); MemHandleUnlock(h); mapPut(mi, &m); }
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
    if (m.kind == kind && m.hash != 0 && wasPulled(m.cal) && !wasSeen(kind, m.key)) {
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
    if (isAB && addrDB) pullContacts(coll, path);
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
  nIn = nOut = nDel = nCIn = nCOut = 0;
  if (vol == 0xffff && !findVolume()) { show("No card volume", NULL); return; }
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSDirCreate(vol, BASE "/out");
  VFSDirCreate(vol, BASE "/in");
  loadStatus();
  apptDB = openAppt();
  addrDB = openAddr();
  if ((!apptDB && !addrDB) || !openMap()) { closeDBs(); show("Could not open Date Book", "or Address Book data."); return; }

  lastProgress = 0;
  progress("Looking for changes made here...", NULL);
  if (exists(BASE "/test_dirty")) {
    UInt16 i, attr;
    DmOpenRef dbs[2];
    dbs[0] = apptDB; dbs[1] = addrDB;
    for (attr = 0; attr < 2; attr++) if (dbs[attr]) for (i = 0; i < DmNumRecords(dbs[attr]); i++) {
      UInt16 a;
      DmRecordInfo(dbs[attr], i, &a, NULL, NULL);
      a |= dmRecAttrDirty;
      DmSetRecordInfo(dbs[attr], i, &a, NULL);
    }
    VFSFileDelete(vol, BASE "/test_dirty");
  }
  if (apptDB) pushDB(KIND_EVENT, apptDB, defaultCal);
  if (addrDB) pushDB(KIND_CONTACT, addrDB, defaultAB);
  closeDBs();

  StrPrintF(line, "Talking to Nextcloud... (%u to send)", nOut + nCOut + nDel);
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
  progress("Updating Date Book and Address Book...", NULL);
  apptDB = openAppt();
  addrDB = openAddr();
  if (openMap()) pull();
  closeDBs();
  StrPrintF(line, "Events %u in, %u out. Contacts %u in, %u out.", nIn, nOut, nCIn, nCOut);
  show(statusLine, line);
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

// ---------------------------------------------------------------- app
static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent:
      FrmDrawForm(FrmGetActiveForm());
      if (findVolume()) loadStatus();
      show(statusLine, NULL);
      return true;
    case ctlSelectEvent:
      if (e->data.ctlSelect.controlID == SyncButton) { syncNow(); return true; }
      if (e->data.ctlSelect.controlID == SetupButton) { FrmGotoForm(SetupForm); return true; }
      if (e->data.ctlSelect.controlID == DoneButton) {
        EventType q;
        MemSet(&q, sizeof(q), 0);
        q.eType = keyDownEvent;
        q.data.keyDown.chr = vchrLaunch;
        q.data.keyDown.modifiers = commandKeyMask;
        EvtAddEventToQueue(&q);
        return true;
      }
      break;
    case menuEvent:
      if (e->data.menu.itemID == aboutCmd) FrmAlert(AboutAlert);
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
