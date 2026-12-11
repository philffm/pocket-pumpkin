// Nextcloud: two-way sync between Nextcloud Calendar (CalDAV) and the Palm Date Book, for PumpkinOS on Kindle.
//
// The network side runs on the Kindle as ncsync.sh (curl). The two exchange files in /PALM/Nextcloud on the
// card volume (vfs/app_card on the Kindle):
//   out/<calendar>__<uid>.ics   events to upload (PUT)        out/<calendar>__<uid>.del   events to delete
//   in/<calendar>.xml           CalDAV REPORT answers (instances expanded, times in UTC)
//   request                     written by this app to start a sync; done: written by ncsync.sh when finished
//   status                      one line from ncsync.sh: "ok ..." or "error ..."
//
// Mapping between Palm records and Nextcloud events is kept in NextcloudMapDB (creator 'NCsy').
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "sections.h"
#include "DateDB.h"
#include "qrcodegen.h"

#define CREATOR   'NCsy'
#define MAPDB     "NextcloudMapDB"
#define BASE      "/PALM/Nextcloud"
#define KEYLEN    120

typedef struct {
  UInt32 palmUID;      // Palm record unique ID
  UInt32 hash;         // hash of the VEVENT last imported (0 = created on the Kindle, not yet seen back)
  UInt8  readonly;     // instance of a repeating Nextcloud event: never pushed back
  UInt8  pad[3];
  char   cal[40];      // calendar id (last part of its URL)
  char   key[KEYLEN];  // UID, or UID|RECURRENCE-ID for instances
} MapRec;

static UInt16 vol = 0xffff;
static DmOpenRef apptDB, mapDB;
static char statusLine[80] = "Not synced yet";
static char defaultCal[40] = "personal";
static UInt16 nIn, nOut, nDel, nLocalDel;

// ---------------------------------------------------------------- small helpers
static UInt32 fnv(const char *s, UInt32 n) {
  UInt32 h = 2166136261UL, i;
  for (i = 0; i < n; i++) { h ^= (UInt8)s[i]; h *= 16777619UL; }
  return h ? h : 1;
}

static Boolean findVolume(void) {
  UInt32 it = vfsIteratorStart;
  while (it != vfsIteratorStop) {
    if (VFSVolumeEnumerate(&vol, &it) != errNone) return false;
    return true;
  }
  return false;
}

static char *readFile(const char *path, UInt32 *size) {
  FileRef f;
  UInt32 n, got;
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

// ---------------------------------------------------------------- UI
static void show(const char *a, const char *b) {
  RectangleType r;
  Coord w, h;
  FormType *frm = FrmGetActiveForm();
  WinGetDisplayExtent(&w, &h);
  RctSetRectangle(&r, 0, 16, w, h - 34);
  if (frm) WinSetBounds(FrmGetWindowHandle(frm), (RctSetRectangle(&r, 0, 0, w, h), &r));
  RctSetRectangle(&r, 0, 16, w, h - 34);
  WinEraseRectangle(&r, 0);
  FntSetFont(boldFont);
  WinDrawChars("Calendar", 8, 4, 22);
  FntSetFont(stdFont);
  WinDrawChars("Nextcloud Calendar <-> Date Book", 32, 4, 36);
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

static void loadStatus(void) {
  char *s = readFile(BASE "/status", NULL);
  if (s) {
    char *nl = StrChr(s, '\n');
    if (nl) *nl = 0;
    StrNCopy(statusLine, s, sizeof(statusLine) - 1);
    statusLine[sizeof(statusLine) - 1] = 0;
    MemPtrFree(s);
  }
  s = readFile(BASE "/defaultcal", NULL);
  if (s) {
    char *nl = StrChr(s, '\n');
    if (nl) *nl = 0;
    if (s[0]) StrNCopy(defaultCal, s, sizeof(defaultCal) - 1);
    MemPtrFree(s);
  }
}

// ---------------------------------------------------------------- mapping DB
static Boolean openDBs(void) {
  LocalID id;
  apptDB = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadWrite);
  if (!apptDB) return false;
  if ((id = DmFindDatabase(0, MAPDB)) == 0) {
    if (DmCreateDatabase(0, MAPDB, CREATOR, 'DATA', false) != errNone) return false;
    id = DmFindDatabase(0, MAPDB);
  }
  mapDB = DmOpenDatabase(0, id, dmModeReadWrite);
  return mapDB != NULL;
}

static void closeDBs(void) {
  if (apptDB) DmCloseDatabase(apptDB);
  if (mapDB) DmCloseDatabase(mapDB);
  apptDB = mapDB = NULL;
}

static Int16 mapFind(UInt32 palmUID, const char *key, MapRec *out) {
  UInt16 i, n = DmNumRecords(mapDB);
  MemHandle h;
  MapRec *m;
  for (i = 0; i < n; i++) {
    if ((h = DmQueryRecord(mapDB, i)) == NULL) continue;
    m = MemHandleLock(h);
    if ((key && !StrCompare(m->key, key)) || (!key && m->palmUID == palmUID)) {
      if (out) *out = *m;
      MemHandleUnlock(h);
      return i;
    }
    MemHandleUnlock(h);
  }
  return -1;
}

static void mapPut(Int16 idx, MapRec *m) {
  MemHandle h;
  UInt16 at = dmMaxRecordIndex;
  if (idx >= 0) h = DmGetRecord(mapDB, idx);
  else h = DmNewRecord(mapDB, &at, sizeof(MapRec));
  if (!h) return;
  DmWrite(MemHandleLock(h), 0, m, sizeof(MapRec));
  MemHandleUnlock(h);
  DmReleaseRecord(mapDB, idx >= 0 ? idx : at, true);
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

// ---------------------------------------------------------------- iCalendar text
// unescape \n \, \; \\ in place
static void icsUnescape(char *s) {
  char *o = s;
  for (; *s; s++) {
    if (*s == '\\' && s[1]) {
      s++;
      *o++ = (*s == 'n' || *s == 'N') ? '\n' : *s;
    } else *o++ = *s;
  }
  *o = 0;
}

static void icsAppendEscaped(char *dst, UInt16 max, const char *src) {
  UInt16 n = StrLen(dst);
  for (; *src && n < max - 3; src++) {
    if (*src == '\n') { dst[n++] = '\\'; dst[n++] = 'n'; }
    else if (*src == ',' || *src == ';' || *src == '\\') { dst[n++] = '\\'; dst[n++] = *src; }
    else dst[n++] = *src;
  }
  dst[n] = 0;
}

// XML entities in calendar-data: &amp; &lt; &gt; &quot; &#13; &#10;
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
    if (*s == '\r') { s++; continue; }
    *o++ = *s++;
  }
  *o = 0;
}

// unfold continuation lines (CRLF/LF followed by space or tab) in place
static void icsUnfold(char *s) {
  char *o = s;
  while (*s) {
    if (*s == '\n' && (s[1] == ' ' || s[1] == '\t')) { s += 2; continue; }
    *o++ = *s++;
  }
  *o = 0;
}

// find property NAME (with optional ;params) in a VEVENT block; copies its value; sets *dateOnly for VALUE=DATE
static Boolean prop(const char *ev, const char *name, char *val, UInt16 max, Boolean *dateOnly) {
  const char *p = ev;
  UInt16 nl = StrLen(name);
  while (p && *p) {
    if (!StrNCompare(p, name, nl) && (p[nl] == ':' || p[nl] == ';')) {
      const char *c = p + nl, *e;
      const char *colon = StrChr(c, ':');
      e = StrChr(c, '\n');
      if (!colon || (e && colon > e)) return false;
      if (dateOnly) {
        const char *q = c;
        *dateOnly = false;
        while (q < colon) { if (!StrNCompare(q, "VALUE=DATE", 10) && q[10] != '-') *dateOnly = true; q++; }
      }
      colon++;
      { UInt16 n = e ? (UInt16)(e - colon) : StrLen(colon);
        if (n >= max) n = max - 1;
        MemMove(val, colon, n);
        val[n] = 0; }
      return true;
    }
    p = StrChr(p, '\n');
    if (p) p++;
  }
  return false;
}

// ---------------------------------------------------------------- push: Palm -> Nextcloud
static void makeUID(UInt32 palmUID, char *uid) {
  StrPrintF(uid, "kindle-%lx-%lx", palmUID, TimGetSeconds());
}

static void exportEvent(ApptDBRecordType *r, const char *cal, const char *uid) {
  static char buf[4096];
  char t1[20], t2[20], path[200];
  DateTimeType dt;
  StrCopy(buf, "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//kindle-palmos//Date Book//EN\r\nBEGIN:VEVENT\r\nUID:");
  StrCat(buf, uid);
  StrCat(buf, "\r\n");
  utcFields(TimGetSeconds(), t1);
  StrCat(buf, "DTSTAMP:"); StrCat(buf, t1); StrCat(buf, "\r\n");
  if (r->when->startTime.hours == 0xff) {   // untimed (apptNoTime)
    DateType next = r->when->date;
    DateAdjust(&next, 1);
    StrPrintF(t1, "%04u%02u%02u", r->when->date.year + firstYear, r->when->date.month, r->when->date.day);
    StrPrintF(t2, "%04u%02u%02u", next.year + firstYear, next.month, next.day);
    StrCat(buf, "DTSTART;VALUE=DATE:"); StrCat(buf, t1); StrCat(buf, "\r\n");
    StrCat(buf, "DTEND;VALUE=DATE:"); StrCat(buf, t2); StrCat(buf, "\r\n");
  } else {
    MemSet(&dt, sizeof(dt), 0);
    dt.year = r->when->date.year + firstYear; dt.month = r->when->date.month; dt.day = r->when->date.day;
    dt.hour = r->when->startTime.hours; dt.minute = r->when->startTime.minutes;
    utcFields(TimDateTimeToSeconds(&dt), t1);
    dt.hour = r->when->endTime.hours; dt.minute = r->when->endTime.minutes;
    utcFields(TimDateTimeToSeconds(&dt), t2);
    StrCat(buf, "DTSTART:"); StrCat(buf, t1); StrCat(buf, "\r\n");
    StrCat(buf, "DTEND:"); StrCat(buf, t2); StrCat(buf, "\r\n");
  }
  if (r->repeat && r->repeat->repeatType != repeatNone) {
    static const char *freq[] = { "", "DAILY", "WEEKLY", "MONTHLY", "MONTHLY", "YEARLY" };
    char rr[80];
    StrPrintF(rr, "RRULE:FREQ=%s;INTERVAL=%u", freq[r->repeat->repeatType], r->repeat->repeatFrequency ? r->repeat->repeatFrequency : 1);
    StrCat(buf, rr);
    if (DateToInt(r->repeat->repeatEndDate) != apptNoEndDate) {
      StrPrintF(rr, ";UNTIL=%04u%02u%02u", r->repeat->repeatEndDate.year + firstYear, r->repeat->repeatEndDate.month, r->repeat->repeatEndDate.day);
      StrCat(buf, rr);
    }
    StrCat(buf, "\r\n");
  }
  StrCat(buf, "SUMMARY:");
  icsAppendEscaped(buf, sizeof(buf) - 200, r->description ? r->description : "");
  StrCat(buf, "\r\n");
  if (r->note && r->note[0]) {
    StrCat(buf, "DESCRIPTION:");
    icsAppendEscaped(buf, sizeof(buf) - 60, r->note);
    StrCat(buf, "\r\n");
  }
  StrCat(buf, "END:VEVENT\r\nEND:VCALENDAR\r\n");
  StrPrintF(path, BASE "/out/%s__%s.ics", cal, uid);
  writeFile(path, buf, StrLen(buf));
  nOut++;
}

static void writeDelete(const char *cal, const char *key) {
  char path[200], uid[KEYLEN];
  char *bar;
  StrCopy(uid, key);
  if ((bar = StrChr(uid, '|')) != NULL) return;   // never delete a whole series from a single instance
  StrPrintF(path, BASE "/out/%s__%s.del", cal, uid);
  writeFile(path, "", 0);
  nDel++;
}

static void push(void) {
  UInt16 i, attr, n;
  UInt32 uid;
  MemHandle h;
  ApptDBRecordType r;
  MapRec m;
  Int16 mi;

  // deleted or changed Palm records
  for (i = 0; i < DmNumRecords(apptDB); ) {
    if (DmRecordInfo(apptDB, i, &attr, &uid, NULL) != errNone) { i++; continue; }
    mi = mapFind(uid, NULL, &m);
    if (attr & dmRecAttrDelete) {
      if (mi >= 0) { if (!m.readonly) writeDelete(m.cal, m.key); DmRemoveRecord(mapDB, mi); }
      DmRemoveRecord(apptDB, i);
      continue;
    }
    if (mi < 0 || ((attr & dmRecAttrDirty) && !m.readonly)) {
      if (ApptGetRecord(apptDB, i, &r, &h) == errNone) {
        if (mi < 0) {
          MemSet(&m, sizeof(m), 0);
          m.palmUID = uid;
          StrCopy(m.cal, defaultCal);
          makeUID(uid, m.key);
        }
        exportEvent(&r, m.cal, m.key);
        MemHandleUnlock(h);
        mapPut(mi, &m);
      }
    }
    attr &= ~dmRecAttrDirty;
    DmSetRecordInfo(apptDB, i, &attr, NULL);
    i++;
  }

  // mapped events whose Palm record is gone
  n = DmNumRecords(mapDB);
  for (i = 0; i < n; ) {
    UInt16 idx;
    h = DmQueryRecord(mapDB, i);
    if (!h) { i++; continue; }
    m = *(MapRec *)MemHandleLock(h);
    MemHandleUnlock(h);
    if (DmFindRecordByID(apptDB, m.palmUID, &idx) != errNone) {
      if (!m.readonly) writeDelete(m.cal, m.key);
      DmRemoveRecord(mapDB, i);
      n--;
      nLocalDel++;
    } else i++;
  }
}

// ---------------------------------------------------------------- pull: Nextcloud -> Palm
static char *seenKeys;     // newline-separated keys seen in this pull
static UInt32 seenLen, seenMax;

static void markSeen(const char *key) {
  UInt32 n = StrLen(key) + 1;
  if (seenLen + n + 1 > seenMax) {
    char *nb = MemPtrNew(seenMax * 2 + n);
    if (!nb) return;
    MemMove(nb, seenKeys, seenLen);
    MemPtrFree(seenKeys);
    seenKeys = nb;
    seenMax = seenMax * 2 + n;
  }
  MemMove(seenKeys + seenLen, key, n - 1);
  seenLen += n;
  seenKeys[seenLen - 1] = '\n';
  seenKeys[seenLen] = 0;
}

static Boolean wasSeen(const char *key) {
  char *p = seenKeys;
  UInt16 n = StrLen(key);
  while (p && *p) {
    if (!StrNCompare(p, key, n) && p[n] == '\n') return true;
    p = StrChr(p, '\n');
    if (p) p++;
  }
  return false;
}

static void importEvent(const char *cal, char *ev, UInt32 evLen) {
  char uid[KEYLEN], rid[24], key[KEYLEN], start[24], end[24], summary[256], descr[1024];
  Boolean allDay = false, dOnly = false;
  DateTimeType s, e;
  ApptDateTimeType when;
  ApptDBRecordType r;
  MapRec m;
  Int16 mi;
  UInt16 idx;
  UInt32 h = fnv(ev, evLen);

  rid[0] = 0;

  if (!prop(ev, "UID", uid, sizeof(uid) - 26, NULL)) return;
  StrCopy(key, uid);
  if (prop(ev, "RECURRENCE-ID", rid, sizeof(rid), NULL)) { StrCat(key, "|"); StrCat(key, rid); }
  markSeen(key);
  mi = mapFind(0, key, &m);
  if (mi >= 0 && m.hash == h) return;   // unchanged

  if (!prop(ev, "DTSTART", start, sizeof(start), &dOnly)) return;
  parseWhen(start, &allDay, &s);
  allDay = allDay || dOnly;
  if (!prop(ev, "DTEND", end, sizeof(end), NULL)) StrCopy(end, start);
  parseWhen(end, &dOnly, &e);
  if (!prop(ev, "SUMMARY", summary, sizeof(summary), NULL)) StrCopy(summary, "(no title)");
  icsUnescape(summary);
  descr[0] = 0;
  if (prop(ev, "LOCATION", descr, 200, NULL)) { icsUnescape(descr); StrCat(descr, "\n"); }
  { char d2[800];
    if (prop(ev, "DESCRIPTION", d2, sizeof(d2), NULL)) { icsUnescape(d2); StrCat(descr, d2); } }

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

  // replace the old record, if any
  if (mi >= 0 && DmFindRecordByID(apptDB, m.palmUID, &idx) == errNone) DmRemoveRecord(apptDB, idx);
  if (ApptNewRecord(apptDB, &r, &idx) == errNone) {
    UInt16 attr;
    UInt32 newUID;
    DmRecordInfo(apptDB, idx, &attr, &newUID, NULL);
    attr &= ~dmRecAttrDirty;
    DmSetRecordInfo(apptDB, idx, &attr, NULL);
    if (mi < 0) { MemSet(&m, sizeof(m), 0); StrCopy(m.key, key); }
    m.palmUID = newUID;
    m.hash = h;
    m.readonly = (rid[0] != 0 && StrChr(key, '|') != NULL) || prop(ev, "RRULE", start, sizeof(start), NULL);
    StrNCopy(m.cal, cal, sizeof(m.cal) - 1);
    mapPut(mi, &m);
    nIn++;
  }
}

static void pullFile(const char *cal, const char *path) {
  char *data, *p, *e;
  data = readFile(path, NULL);
  if (!data) return;
  xmlUnescape(data);
  icsUnfold(data);
  p = data;
  while ((p = StrStr(p, "BEGIN:VEVENT")) != NULL) {
    if ((e = StrStr(p, "END:VEVENT")) == NULL) break;
    *e = 0;
    importEvent(cal, p, (UInt32)(e - p));
    p = e + 1;
  }
  MemPtrFree(data);
}

static void pull(void) {
  FileRef dir;
  UInt32 it = vfsIteratorStart;
  FileInfoType info;
  char name[64], path[160], cal[40], *dot;
  UInt16 i, n;
  MemHandle h;
  MapRec m;

  seenMax = 4096; seenLen = 0;
  seenKeys = MemPtrNew(seenMax);
  seenKeys[0] = 0;

  if (VFSFileOpen(vol, BASE "/in", vfsModeRead, &dir) != errNone) return;
  info.nameP = name;
  info.nameBufLen = sizeof(name);
  while (it != vfsIteratorStop && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
    if ((dot = StrStr(name, ".xml")) == NULL) continue;
    StrNCopy(cal, name, dot - name < 39 ? dot - name : 39);
    cal[dot - name < 39 ? dot - name : 39] = 0;
    StrPrintF(path, BASE "/in/%s", name);
    pullFile(cal, path);
    VFSFileDelete(vol, path);
  }
  VFSFileClose(dir);

  // Nextcloud events that are gone: remove them here too (only those that came from Nextcloud)
  n = DmNumRecords(mapDB);
  for (i = 0; i < n; ) {
    UInt16 idx;
    h = DmQueryRecord(mapDB, i);
    if (!h) { i++; continue; }
    m = *(MapRec *)MemHandleLock(h);
    MemHandleUnlock(h);
    if (m.hash != 0 && !wasSeen(m.key)) {
      if (DmFindRecordByID(apptDB, m.palmUID, &idx) == errNone) DmRemoveRecord(apptDB, idx);
      DmRemoveRecord(mapDB, i);
      n--;
    } else i++;
  }

  MemPtrFree(seenKeys);
  seenKeys = NULL;
}

// ---------------------------------------------------------------- sync
static void syncNow(void) {
  UInt32 t0;
  char line[60];
  nIn = nOut = nDel = nLocalDel = 0;
  if (vol == 0xffff && !findVolume()) { show("No card volume", NULL); return; }
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSDirCreate(vol, BASE "/out");
  VFSDirCreate(vol, BASE "/in");
  loadStatus();
  if (!openDBs()) { show("Open Date Book once first", "(it creates its database)"); return; }

  show("Preparing changes...", NULL);
  push();
  DmCloseDatabase(apptDB); apptDB = NULL;

  StrPrintF(line, "Talking to Nextcloud... (%u up, %u deleted)", nOut, nDel);
  show(line, NULL);
  VFSFileDelete(vol, BASE "/done");
  writeFile(BASE "/request", "sync\n", 5);
  t0 = TimGetSeconds();
  while (!exists(BASE "/done")) {
    SysTaskDelay(SysTicksPerSecond() / 2);
    if (TimGetSeconds() - t0 > 180) { closeDBs(); show("No answer from ncsync.sh", "Is run.sh starting it?"); return; }
  }
  VFSFileDelete(vol, BASE "/done");
  loadStatus();

  show("Updating Date Book...", NULL);
  apptDB = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadWrite);
  if (apptDB) pull();
  closeDBs();
  StrPrintF(line, "%u in, %u out, %u deleted", nIn, nOut, nDel + nLocalDel);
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
