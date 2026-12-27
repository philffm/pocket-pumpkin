// Family: the household on one page, with no account and no network (kindle-palmos).
// Today shows each person's day; a tap opens that person (a day at a time, Add takes "15:30 Piano");
// two lists for everyone (Shopping, Chores) with a tick; one pinned note. Everything is in FamilyDB on the
// Kindle. Design: canvas page "Family, sleep screen, Alt-Tab". Nextcloud as an optional source comes later.
#include "resource.h"
#include "../kui.h"
#include "famsync.h"

#define CREATOR 'Kfam'
#define DBNAME  "FamilyDB"
#define MAXP 6
#define NOTIME 0xffff
#define MAXROWS 200
enum { K_EVENT, K_ITEM };
typedef struct { UInt8 kind, who, done, list; UInt32 day; UInt16 mins, pad; } Rec;   // + the text, NUL-terminated
typedef struct { char names[MAXP][14]; UInt8 n; char pin[60]; } Fam;
static Fam fam;
static DmOpenRef db;
static void writeToday(void);

enum { M_TODAY, M_PERSON, M_LIST };
static UInt16 mode = M_TODAY, who, list;
static Int16 off;                          // the day shown for a person: 0 today
static UInt32 shownDay;                    // today when the screen was drawn: a new day redraws it
static UInt16 fpage;                        // the page of a long list
static Boolean jumpNew;                    // after Add: turn to the page with the new row
static UInt16 idx[MAXROWS], nidx;          // the rows on screen, as record numbers
static const char *listName[2] = { "Shopping", "Chores" };
static const char *dayName[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
static const char *monName[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

// ------------------------------------------------------------------ dates
static UInt32 todayDays(void) {
  DateTimeType dt;
  DateType d;
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  d.year = dt.year - 1904; d.month = dt.month; d.day = dt.day;
  return DateToDays(d);
}
static void dayLabel(UInt32 days, char *out) {   // "Wed 23 Dec"
  DateType d;
  DateDaysToDate(days, &d);
  StrPrintF(out, "%s %d %s", dayName[DayOfWeek(d.month, d.day, d.year + 1904)], d.day, monName[(d.month + 11) % 12]);
}
static UInt8 dowOf(UInt32 days) {   // 0 Sunday ... 6 Saturday
  DateType d;
  DateDaysToDate(days, &d);
  return (UInt8)DayOfWeek(d.month, d.day, d.year + 1904);
}
// A weekly event: the days come first, "Tue Thu 15:30 Piano", "Mon-Fri 8:00 School", "daily", "weekdays", "weekends".
// The days are bits of Rec.pad (bit 0 Sunday ... bit 6 Saturday); 0 is an event of one day. The start day (Rec.day) is today.
static Int16 dayWord(const char *p, UInt16 *len) {   // the weekday a word names (0 Sunday ...), -1 none; the length of the word
  UInt16 i, k;
  for (i = 0; i < 7; i++) {
    for (k = 0; k < 3 && p[k] && (p[k] | 0x20) == (dayName[i][k] | 0x20); k++) ;
    if (k == 3) {   // "Tue", or the whole name ("Tuesday"); "Sunny" is no Sunday
      static const char *tail[7] = { "day", "day", "sday", "nesday", "rsday", "day", "urday" };
      UInt16 tl = StrLen(tail[i]);
      if (!StrNCaselessCompare(p + 3, tail[i], tl) && !(((p[3 + tl]) | 0x20) >= 'a' && ((p[3 + tl]) | 0x20) <= 'z')) { *len = 3 + tl; return (Int16)i; }
      if (!(((p[3]) | 0x20) >= 'a' && ((p[3]) | 0x20) <= 'z')) { *len = 3; return (Int16)i; }
    }
  }
  return -1;
}
static UInt16 parseDays(char *t) {
  char *p = t;
  UInt16 mask = 0, len;
  for (;;) {
    Int16 a;
    while (*p == ' ' || *p == ',') p++;
    if (!StrNCaselessCompare(p, "daily", 5)) { mask |= 0x7F; p += 5; continue; }
    if (!StrNCaselessCompare(p, "weekdays", 8)) { mask |= 0x3E; p += 8; continue; }
    if (!StrNCaselessCompare(p, "weekends", 8)) { mask |= 0x41; p += 8; continue; }
    if ((a = dayWord(p, &len)) < 0) break;
    p += len;
    if (*p == '-' && dayWord(p + 1, &len) >= 0) {   // Mon-Fri: from a to b, round the week
      Int16 b = dayWord(p + 1, &len), k;
      p += 1 + len;
      for (k = a; ; k = (k + 1) % 7) { mask |= 1 << k; if (k == b) break; }
    } else mask |= 1 << a;
  }
  if (mask) MemMove(t, p, StrLen(p) + 1);
  return mask;
}
static void daysText(UInt16 mask, char *out) {   // "daily", "Mon-Fri", "Tue Thu"
  UInt16 i;
  out[0] = 0;
  if (mask == 0x7F) { StrCopy(out, "daily"); return; }
  if (mask == 0x3E) { StrCopy(out, "Mon-Fri"); return; }
  for (i = 0; i < 7; i++) { UInt16 d = (i + 1) % 7; if (mask & (1 << d)) { if (out[0]) StrCat(out, " "); StrCat(out, dayName[d]); } }   // Monday first
}
static void timeText(UInt16 m, char *out) { if (m == NOTIME) out[0] = 0; else StrPrintF(out, "%u:%02u", m / 60, m % 60); }

// ------------------------------------------------------------------ data
static void openDB(void) {
  db = DmOpenDatabaseByTypeCreator('DATA', CREATOR, dmModeReadWrite);
  if (!db) { DmCreateDatabase(0, DBNAME, CREATOR, 'DATA', false); db = DmOpenDatabaseByTypeCreator('DATA', CREATOR, dmModeReadWrite); }
}
static void loadFam(void) {
  UInt16 size = sizeof(fam);
  MemSet(&fam, sizeof(fam), 0);
  if (PrefGetAppPreferences(CREATOR, 1, &fam, &size, true) == noPreferenceFound || size != sizeof(fam)) MemSet(&fam, sizeof(fam), 0);
  if (fam.n > MAXP) fam.n = 0;
}
static void saveFam(void) { PrefSetAppPreferences(CREATOR, 1, 1, &fam, sizeof(fam), true); writeToday(); }

// ------------------------------------------------------------------ sync with the other Kindles (famsync.h)
// Every change is also a line in /PALM/Family/ops-<id>.log; ncsync copies it to Nextcloud Files ("Palm Family") and puts the
// other Kindles' logs together as /PALM/Family/remote.txt. reconcile() makes the entries here what the newest lines say.
#define FSBUF 48000
static char devId[9];
static UInt32 remoteSeen = 0xffffffffUL;   // size of remote.txt at the last merge
static Boolean fsVol(UInt16 *vol) { UInt32 it = vfsIteratorStart; return VFSVolumeEnumerate(vol, &it) == errNone; }
static void hex8(UInt32 v, char *out) { static const char *d = "0123456789abcdef"; Int16 i; for (i = 7; i >= 0; i--) { out[i] = d[v & 15]; v >>= 4; } out[8] = 0; }
static Boolean readAll(const char *path, char *buf, UInt32 max, UInt32 *len) {
  UInt16 vol;
  FileRef f;
  UInt32 got = 0;
  *len = 0;
  if (!fsVol(&vol) || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileRead(f, max, buf, &got);
  VFSFileClose(f);
  *len = got;
  return true;
}
static UInt32 fileSize(const char *path) {
  UInt16 vol;
  FileRef f;
  UInt32 size = 0;
  if (!fsVol(&vol) || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileSize(f, &size);
  VFSFileClose(f);
  return size;
}
static void ownPath(char *out) { StrPrintF(out, "/PALM/Family/ops-%s.log", devId); }
static void appendLine(const char *line) {
  UInt16 vol;
  FileRef f;
  UInt32 size = 0;
  char path[48];
  if (!devId[0] || !fsVol(&vol)) return;
  ownPath(path);
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Family");
  if (VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
static void devInit(void) {
  char buf[16];
  UInt32 len;
  if (readAll("/PALM/Family/dev", buf, 8, &len) && len == 8) { MemMove(devId, buf, 8); devId[8] = 0; return; }
  hex8(TimGetSeconds() * 2654435761UL ^ TimGetTicks(), devId);
  kWriteFile("/PALM/Family", "/PALM/Family/dev", devId, 8);
}
static void recKey(const Rec *r, const char *text, char *name, char *clean) {   // the cleaned name (events only) and text that make the identity
  name[0] = 0;
  if (r->kind == K_EVENT && r->who < fam.n) { StrNCopy(name, fam.names[r->who], 13); name[13] = 0; fsClean(name); }
  StrNCopy(clean, text, 63); clean[63] = 0; fsClean(clean);
}
static void logOp(char op, const Rec *r, const char *text) {   // a: it exists, d: it is gone, c: its tick as it is in r
  char name[14], clean[64], line[200], hx[9];
  UInt32 hash;
  recKey(r, text, name, clean);
  hash = fsHash(r->kind, name, r->list, r->kind == K_EVENT ? r->day : 0, r->kind == K_EVENT ? r->mins : 0, r->kind == K_EVENT ? r->pad : 0, clean);
  hex8(hash, hx);
  if (op == 'a') StrPrintF(line, "%lu a %s %s|%u|%u|%lu|%u|%u|%s\n", TimGetSeconds(), hx, name, r->kind, r->list, r->kind == K_EVENT ? r->day : 0UL, r->kind == K_EVENT ? r->mins : 0, r->kind == K_EVENT ? r->pad : 0, clean);
  else if (op == 'c') StrPrintF(line, "%lu c %s %u\n", TimGetSeconds(), hx, r->done ? 1 : 0);
  else StrPrintF(line, "%lu d %s\n", TimGetSeconds(), hx);
  appendLine(line);
}
static UInt32 recHash(const Rec *r, const char *text) {
  char name[14], clean[64];
  recKey(r, text, name, clean);
  return fsHash(r->kind, name, r->list, r->kind == K_EVENT ? r->day : 0, r->kind == K_EVENT ? r->mins : 0, r->kind == K_EVENT ? r->pad : 0, clean);
}
static Boolean get(UInt16 i, Rec *r, char *t, UInt16 max) {
  MemHandle h = DmQueryRecord(db, i);
  UInt8 *p;
  if (!h) return false;
  p = MemHandleLock(h);
  MemMove(r, p, sizeof(Rec));
  if (t) { StrNCopy(t, (char *)p + sizeof(Rec), max - 1); t[max - 1] = 0; }
  MemHandleUnlock(h);
  return true;
}
static Boolean addRaw(const Rec *r, const char *t) {
  UInt16 at = dmMaxRecordIndex, len = StrLen(t) + 1;
  MemHandle h;
  if ((h = DmNewRecord(db, &at, sizeof(Rec) + len)) == NULL) return false;
  { UInt8 *p = MemHandleLock(h); DmWrite(p, 0, r, sizeof(Rec)); DmWrite(p, sizeof(Rec), t, len); MemHandleUnlock(h); }
  DmReleaseRecord(db, at, true);
  return true;
}
static void add(const Rec *r, const char *t) {
  if (!addRaw(r, t)) return;
  logOp('a', r, t);
  if (r->done) logOp('c', r, t);
  writeToday();
}
static void setDoneRaw(UInt16 i, UInt8 v) {
  MemHandle h = DmGetRecord(db, i);
  if (!h) return;
  { UInt8 *p = MemHandleLock(h); DmWrite(p, 2, &v, 1); MemHandleUnlock(h); }   // Rec.done is the third byte
  DmReleaseRecord(db, i, true);
}
static void setDone(UInt16 i, UInt8 v) {
  Rec r;
  char t[64];
  setDoneRaw(i, v);
  if (get(i, &r, t, sizeof(t))) logOp('c', &r, t);
  writeToday();
}
static void removeLogged(UInt16 i) {   // a deletion the other Kindles must hear of
  Rec r;
  char t[64];
  if (get(i, &r, t, sizeof(t))) logOp('d', &r, t);
  DmRemoveRecord(db, i);
}
// A long own log is written again from what is known (every entry's newest lines, the others' too): nothing is lost, it is shorter.
static void compactLog(const FsEnt *t, UInt16 n) {
  UInt16 vol, i;
  FileRef f;
  char path[48], line[200], hx[9];
  if (!devId[0] || !fsVol(&vol)) return;
  ownPath(path);
  VFSFileDelete(vol, path);
  for (i = 0; i < n; i++) {
    const FsEnt *e = &t[i];
    hex8(e->hash, hx);
    if (e->stampE) {
      if (e->exist) StrPrintF(line, "%lu a %s %s|%u|%u|%lu|%u|%u|%s\n", e->stampE, hx, e->name, e->kind, e->list, e->day, e->mins, e->pad, e->text);
      else StrPrintF(line, "%lu d %s\n", e->stampE, hx);
      appendLine(line);
    }
    if (e->stampC) { StrPrintF(line, "%lu c %s %u\n", e->stampC, hx, e->done ? 1 : 0); appendLine(line); }
  }
  (void)f;
}
// Makes the entries here what the newest lines of all logs say: gone ones go, new ones come, ticks follow; what is here and
// in no log yet is written to the own log (the first time, or after an older version).
static void reconcile(void) {
  FsEnt *t = (FsEnt *)MemPtrNew(sizeof(FsEnt) * FS_MAX);
  char *buf = (char *)MemPtrNew(FSBUF + 1), path[48];
  UInt16 n = 0, i;
  UInt32 len, ownLen = 0;
  Rec r;
  char text[64];
  Boolean changed = false;
  if (!t || !buf) { if (t) MemPtrFree(t); if (buf) MemPtrFree(buf); return; }
  remoteSeen = fileSize("/PALM/Family/remote.txt");
  ownPath(path);
  if (readAll(path, buf, FSBUF, &len)) { ownLen = len; fsParse(t, &n, buf, len); }
  if (readAll("/PALM/Family/remote.txt", buf, FSBUF, &len)) fsParse(t, &n, buf, len);
  for (i = DmNumRecords(db); i > 0; i--) {
    FsEnt *e;
    UInt32 hash;
    if (!get(i - 1, &r, text, sizeof(text))) continue;
    hash = recHash(&r, text);
    e = fsFind(t, &n, hash, false);
    if (!e || !e->stampE) {   // in no log yet
      logOp('a', &r, text);
      if (r.done) logOp('c', &r, text);
      if ((e = fsFind(t, &n, hash, true)) != NULL) { e->stampE = TimGetSeconds(); e->exist = 1; e->inDb = 1; }
    } else if (!e->exist) {
      DmRemoveRecord(db, i - 1); changed = true;
    } else {
      e->inDb = 1;
      if (e->stampC && e->done != r.done) { setDoneRaw(i - 1, e->done); changed = true; }
    }
  }
  for (i = 0; i < n; i++) {   // what the others have and this one has not
    FsEnt *e = &t[i];
    UInt16 p;
    if (!e->exist || e->inDb) continue;
    MemSet(&r, sizeof(r), 0);
    r.kind = e->kind; r.list = e->list; r.done = e->done;
    if (e->kind == K_EVENT) {
      for (p = 0; p < fam.n && StrCompare(fam.names[p], e->name); p++) ;
      if (p >= fam.n) continue;   // a person this one does not have
      r.who = (UInt8)p; r.day = e->day; r.mins = e->mins; r.pad = e->pad;
    }
    if (addRaw(&r, e->text)) changed = true;
  }
  if (ownLen > 40000) compactLog(t, n);
  MemPtrFree(buf);
  MemPtrFree(t);
  if (changed) writeToday();
}

// the events of one person on one day, by time (without a time last); the list items of one list, open first
static void collectEvents(UInt16 p, UInt32 day) {
  UInt16 i, n = DmNumRecords(db), j;
  Rec r, o;
  UInt8 dow = dowOf(day);
  nidx = 0;
  for (i = 0; i < n && nidx < MAXROWS; i++) {
    if (!get(i, &r, NULL, 0) || r.kind != K_EVENT || r.who != p) continue;
    if (r.pad ? (day < r.day || !((r.pad >> dow) & 1)) : r.day != day) continue;   // weekly: on its days from the start day on
    for (j = nidx; j > 0; j--) { if (get(idx[j - 1], &o, NULL, 0) && o.mins <= r.mins) break; idx[j] = idx[j - 1]; }
    idx[j] = i; nidx++;
  }
}
static void collectItems(UInt16 l) {
  UInt16 i, n = DmNumRecords(db), pass;
  Rec r;
  nidx = 0;
  for (pass = 0; pass < 2; pass++)
    for (i = 0; i < n && nidx < MAXROWS; i++)
      if (get(i, &r, NULL, 0) && r.kind == K_ITEM && r.list == l && r.done == pass) idx[nidx++] = i;
}
static UInt16 openCount(UInt16 l) {
  UInt16 i, n = DmNumRecords(db), c = 0;
  Rec r;
  for (i = 0; i < n; i++) if (get(i, &r, NULL, 0) && r.kind == K_ITEM && r.list == l && !r.done) c++;
  return c;
}
static void eventsLine(UInt16 p, UInt32 day, char *out, Coord maxw) {   // "8:00 School · 15:30 Piano"
  UInt16 k;
  char t[40], tm[8], one[56];
  Rec r;
  out[0] = 0;
  collectEvents(p, day);
  for (k = 0; k < nidx; k++) {
    if (!get(idx[k], &r, t, sizeof(t))) continue;
    timeText(r.mins, tm);
    StrPrintF(one, "%s%s%s", tm, tm[0] ? " " : "", t);
    if (out[0]) StrCat(out, "  \xB7  ");
    if (StrLen(out) + StrLen(one) > 90 || kTextW(out, stdFont) + kTextW(one, stdFont) > maxw) { StrCat(out, "..."); return; }
    StrCat(out, one);
  }
  if (!out[0]) StrCopy(out, "Nothing today");
}
// /PALM/Family/today: what the lock screen shows on the charger (apps/Lock). One line each: day <days>, asof HH:MM,
// p|name|events, open|Shopping 4 . Chores 2, pin|note. Written at every change and when the app opens; Lock ignores it
// when the day is not today. The rows on screen (idx, nidx) are kept: eventsLine uses them.
// One calendar file per person, /PALM/Family/<Name>.ics, for Nextcloud Files (ncsync copies *.ics from there to "Palm Family"):
// every event with its time, a weekly one with RRULE:FREQ=WEEKLY;BYDAY=... Times are floating (no time zone), as typed.
static char icsBuf[6000];
static void writeIcs(void) {
  UInt16 p, i, nrec = DmNumRecords(db);
  for (p = 0; p < fam.n; p++) {
    char fn[40], path[64], t[60], *q;
    UInt32 n = 0;
    UInt16 k = 0;
    Rec r;
    for (q = fam.names[p]; *q && k < 14; q++) if ((*q >= '0' && *q <= '9') || ((*q | 0x20) >= 'a' && (*q | 0x20) <= 'z')) fn[k++] = *q;
    if (!k) StrPrintF(fn, "person%u", p + 1); else fn[k] = 0;
    StrPrintF(path, "/PALM/Family/%s.ics", fn);
    n += StrPrintF(icsBuf + n, "BEGIN:VCALENDAR\r\nVERSION:2.0\r\nPRODID:-//Pocket Pumpkin//Family//EN\r\nX-WR-CALNAME:%s\r\n", fam.names[p]);
    for (i = 0; i < nrec; i++) {
      DateType d;
      char days[40], dt[24];
      static const char *by[7] = { "SU", "MO", "TU", "WE", "TH", "FR", "SA" };
      UInt16 b;
      if (!get(i, &r, t, sizeof(t)) || r.kind != K_EVENT || r.who != p) continue;
      if (n + 300 > sizeof(icsBuf) - 40) break;
      DateDaysToDate(r.day, &d);
      if (r.mins == NOTIME) StrPrintF(dt, ";VALUE=DATE:%04d%02d%02d", d.year + 1904, d.month, d.day);
      else StrPrintF(dt, ":%04d%02d%02dT%02u%02u00", d.year + 1904, d.month, d.day, r.mins / 60, r.mins % 60);
      n += StrPrintF(icsBuf + n, "BEGIN:VEVENT\r\nUID:fam-%s-%u@pocket-pumpkin\r\nDTSTAMP:20260101T000000Z\r\nDTSTART%s\r\n", fn, i, dt);
      if (r.mins != NOTIME) n += StrPrintF(icsBuf + n, "DURATION:PT1H\r\n");
      if (r.pad) {
        days[0] = 0;
        for (b = 0; b < 7; b++) if ((r.pad >> b) & 1) { if (days[0]) StrCat(days, ","); StrCat(days, by[b]); }
        n += StrPrintF(icsBuf + n, "RRULE:FREQ=WEEKLY;BYDAY=%s\r\n", days);
      }
      n += StrPrintF(icsBuf + n, "SUMMARY:%s\r\nEND:VEVENT\r\n", t);
    }
    n += StrPrintF(icsBuf + n, "END:VCALENDAR\r\n");
    kWriteFile("/PALM/Family", path, icsBuf, n);
  }
}
static void writeToday(void) {
  char out[700], line[140], ev[100], tm[8];
  UInt16 p, keep[MAXROWS], keepn = nidx, o0 = openCount(0), o1 = openCount(1);
  DateTimeType dt;
  UInt32 n = 0;
  MemMove(keep, idx, sizeof(keep));
  TimSecondsToDateTime(TimGetSeconds(), &dt);
  StrPrintF(tm, "%u:%02u", dt.hour, dt.minute);
  n += StrPrintF(out + n, "day %lu\nasof %s\n", todayDays(), tm);
  for (p = 0; p < fam.n; p++) {
    eventsLine(p, todayDays(), ev, 4000);
    StrPrintF(line, "p|%s|%s\n", fam.names[p], ev);
    if (n + StrLen(line) < sizeof(out) - 120) n += StrPrintF(out + n, "%s", line);
  }
  n += StrPrintF(out + n, "open|Shopping %u  \xB7  Chores %u\n", o0, o1);
  if (fam.pin[0]) n += StrPrintF(out + n, "pin|%s\n", fam.pin);
  kWriteFile("/PALM/Family", "/PALM/Family/today", out, n);
  writeIcs();
  MemMove(idx, keep, sizeof(keep)); nidx = keepn;
}
static UInt16 parseTime(char *t) {   // "15:30 Piano" -> 930, and the time is taken off the text; no time: NOTIME
  char *p = t;
  UInt16 h = 0, m = 0, nd = 0, md = 0;
  while (*p >= '0' && *p <= '9' && nd < 2) { h = h * 10 + (*p - '0'); p++; nd++; }
  if (!nd || h > 23) return NOTIME;
  if (*p == ':') {
    p++;
    while (*p >= '0' && *p <= '9' && md < 2) { m = m * 10 + (*p - '0'); p++; md++; }
    if (md != 2 || m > 59) return NOTIME;
  }
  if (*p != ' ' && *p) return NOTIME;
  while (*p == ' ') p++;
  MemMove(t, p, StrLen(p) + 1);
  return h * 60 + m;
}

// ------------------------------------------------------------------ dialogs
static Boolean dialogText(const char *title, char *text, UInt16 max) {   // the one small form with one field
  UInt16 prev, area = PINGetInputAreaState(), r;
  static char ttl[40];
  FormType *frm;
  FieldType *fld;
  MemHandle h;
  StrNCopy(ttl, title, sizeof(ttl) - 1); ttl[sizeof(ttl) - 1] = 0;
  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(TextForm);
  FrmSetTitle(frm, ttl);
  fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(max + 1);
  StrCopy(MemHandleLock(h), text); MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  if (r == TextOK) { char *t = FldGetTextPtr(fld); StrNCopy(text, t ? t : "", max); text[max] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == TextOK;
}
static void trim(char *t) {
  UInt16 n = StrLen(t);
  while (n && (t[n - 1] == ' ' || t[n - 1] == '\n' || t[n - 1] == '\r')) t[--n] = 0;
  while (*t == ' ') MemMove(t, t + 1, StrLen(t));
}
static void editPeople(void) {
  char t[80], *p, *q;
  UInt16 k;
  t[0] = 0;
  for (k = 0; k < fam.n; k++) { StrCat(t, fam.names[k]); if (k + 1 < fam.n) StrCat(t, "\n"); }
  if (!dialogText("Who is in the family?", t, 79)) return;
  fam.n = 0;
  for (p = t; *p && fam.n < MAXP; p = q) {
    char name[16];
    UInt16 n = 0;
    for (q = p; *q && *q != '\n' && *q != '\r' && *q != ','; q++) if (n < 13) name[n++] = *q;   // a line or a comma
    name[n] = 0;
    while (*q == '\n' || *q == '\r' || *q == ',') q++;
    trim(name);
    if (name[0]) { StrCopy(fam.names[fam.n], name); fam.n++; }
  }
  saveFam();
}
static void editNote(void) {
  char t[60];
  StrCopy(t, fam.pin);
  if (!dialogText("Pinned note", t, 59)) return;
  trim(t);
  StrCopy(fam.pin, t);
  saveFam();
}
static void addEvent(void) {
  char t[60], title[40];
  Rec r;
  StrPrintF(title, "%s: 15:30 Piano, or Tue Thu 15:30 Piano", fam.names[who]);
  t[0] = 0;
  if (!dialogText(title, t, 59)) return;
  trim(t);
  if (!t[0]) return;
  MemSet(&r, sizeof(r), 0);
  r.kind = K_EVENT; r.who = (UInt8)who; r.day = todayDays() + off; r.pad = parseDays(t); r.mins = parseTime(t);
  if (!t[0]) StrCopy(t, "Event");   // only a time was typed
  add(&r, t);
}
static void addItem(void) {
  char t[60], title[40];
  Rec r;
  StrPrintF(title, "Add to %s", listName[list]);
  t[0] = 0;
  if (!dialogText(title, t, 59)) return;
  trim(t);
  if (!t[0]) return;
  MemSet(&r, sizeof(r), 0);
  r.kind = K_ITEM; r.list = (UInt8)list; r.mins = NOTIME;
  add(&r, t);
}
static void clearTicked(UInt16 l) {
  UInt16 i;
  Rec r;
  for (i = DmNumRecords(db); i > 0; i--) if (get(i - 1, &r, NULL, 0) && r.kind == K_ITEM && (l == 0xffff || r.list == l) && r.done) removeLogged(i - 1);
}

// ------------------------------------------------------------------ screens
static void chip(UInt16 p, Coord x, Coord y, Coord d) {   // a round chip with the first letter
  char c[2];
  c[0] = fam.names[p][0]; c[1] = 0;
  kBar(x, y, d, d);
  kText(c, x + (d - kTextW(c, boldFont)) / 2, y + (d - 24) / 2, boldFont, true);
}
static void bottom(const char *left, UInt16 leftId, const char *mid, UInt16 midId, const char *right, UInt16 rightId) {
  KButton *b;
  Coord bw = (W - 2 * 16 - 2 * 12) / 3;   // three buttons, the same width, a gap between
  if (left) { b = kAdd(leftId, left, 16, H - 46, bw, 38); kDrawButton(b, boldFont); }
  if (mid) { b = kAdd(midId, mid, 16 + bw + 12, H - 46, bw, 38); kDrawButton(b, boldFont); }
  if (right) { b = kAdd(rightId, right, W - 16 - bw, H - 46, bw, 38); kDrawButton(b, boldFont); }
}
static void drawToday(void) {
  UInt16 i, l;
  Coord y = KTITLE + 10, ph = 68, lh = 50;
  char line[100], day[20], cnt[20];
  UInt32 t = todayDays();
  dayLabel(t, day);
  kTitle("Family", day);
  if (fam.n > 0) {   // the people take what the lists, the note and the buttons leave, between 52 and 68
    Coord left = H - 56 - y - 8 - 2 * lh - 56;
    ph = left / fam.n;
    if (ph > 68) ph = 68;
    if (ph < 52) ph = 52;
  }
  if (fam.n == 0) {
    kText("Who is in the family?", 16, y + 10, boldFont, false);
    kText("Tap People and type names, with a comma between.", 16, y + 44, stdFont, false);
    y += 80;   // the lists start below the hint
  }
  for (i = 0; i < fam.n; i++, y += ph) {
    eventsLine(i, t, line, W - 100);
    kAdd(100 + i, "", 0, y, W, ph - 2);
    {
      Boolean tight = ph < 64;   // a small screen: a smaller chip, the two lines closer
      Coord d = tight ? 38 : 48, ty = tight ? y + 1 : y + (ph - 64) / 2;
      chip(i, 16, y + (ph - 2 - d) / 2, d);
      kText(fam.names[i], tight ? 70 : 80, ty, boldFont, false);
      kText(line, tight ? 70 : 80, ty + (tight ? 24 : 30), stdFont, false);
    }
    kDotRule(y + ph - 2);
  }
  if (fam.n) y += 8;
  for (l = 0; l < 2; l++, y += lh) {
    UInt16 n = openCount(l);
    StrPrintF(cnt, n ? "%u open" : "all done", n);
    kAdd(200 + l, "", 0, y, W, lh - 2);
    kText(listName[l], 16, y + 10, boldFont, false);
    kText(cnt, W - 16 - kTextW(cnt, stdFont), y + 12, stdFont, false);
    kDotRule(y + lh - 2);
  }
  kAdd(300, "", 0, y, W, 56);
  if (fam.pin[0]) { kText("Pinned", 16, y + 2, stdFont, false); kText(fam.pin, 16, y + 24, boldFont, false); }
  else kText("Pinned note: tap to write one", 16, y + 14, stdFont, false);
  bottom("People", 400, NULL, 0, NULL, 0);
}
// rows of h points from y down, above the bar: what fits on a page, and < 1/3 > when there is more than one
static UInt16 famPages(Coord y, Coord h, UInt16 *first) {
  UInt16 per = (UInt16)((H - 60 - y) / h), pages;
  if (nidx > per) per = (UInt16)((H - 110 - y) / h);
  if (!per) per = 1;
  pages = nidx ? (nidx + per - 1) / per : 1;
  if (fpage >= pages) fpage = pages - 1;
  *first = fpage * per;
  if (pages > 1) {
    char t[16];
    KButton *b;
    b = kAdd(5, "<", W / 2 - 110, H - 104, 60, 44); b->off = !fpage; kDrawButton(b, boldFont);
    StrPrintF(t, "%u / %u", fpage + 1, pages); kTextC(t, W / 2, H - 94, boldFont);
    b = kAdd(6, ">", W / 2 + 50, H - 104, 60, 44); b->off = fpage + 1 >= pages; kDrawButton(b, boldFont);
  }
  return per;
}
static void drawPerson(void) {
  UInt16 k;
  Coord y;
  KButton *b;
  char line[24], tm[8], t[40];
  UInt32 d = todayDays() + off;
  Rec r;
  if (who >= fam.n) { mode = M_TODAY; return; }
  if (off == 0) StrCopy(line, "Today"); else if (off == 1) StrCopy(line, "Tomorrow"); else dayLabel(d, line);
  kTitle(fam.names[who], "");
  y = KTITLE + 10;
  b = kAdd(10, "<", 16, y, 70, 44); kDrawButton(b, boldFont);
  kTextC(line, W / 2, y + 10, boldFont);
  b = kAdd(11, ">", W - 86, y, 70, 44); kDrawButton(b, boldFont);
  y += 62;
  collectEvents(who, d);
  if (nidx == 0) kText("Nothing planned.", 16, y + 10, stdFont, false);
  { UInt16 first, per = famPages(y, 52, &first);
  for (k = first; k < nidx && k < first + per; k++, y += 52) {
    if (!get(idx[k], &r, t, sizeof(t))) continue;
    timeText(r.mins, tm);
    kAdd(100 + k, "", 0, y, W, 50);
    kText(tm[0] ? tm : "all day", 16, y + 12, boldFont, false);
    kText(t, 150, y + 12, stdFont, false);
    if (r.pad) { char dt[40]; daysText(r.pad, dt); kText(dt, 150, y + 30, stdFont, false); }   // a weekly event says which days
    kDotRule(y + 50);
  } }
  bottom("Back", 1, NULL, 0, "Add", 2);
}
static void drawList(void) {
  UInt16 k, n = openCount(list);
  Coord y = KTITLE + 6;
  char t[40], cnt[16];
  Rec r;
  StrPrintF(cnt, "%u open", n);
  kTitle(listName[list], cnt);
  collectItems(list);
  if (nidx == 0) kText("Nothing here yet. Tap Add.", 16, y + 14, stdFont, false);
  if (jumpNew && n) {   // the new row is the last of the open ones
    UInt16 per = (UInt16)((H - (nidx > (H - 60 - y) / 54 ? 110 : 60) - y) / 54);
    fpage = (n - 1) / (per ? per : 1);
  }
  jumpNew = false;
  { UInt16 first, per = famPages(y, 54, &first);
  for (k = first; k < nidx && k < first + per; k++, y += 54) {
    if (!get(idx[k], &r, t, sizeof(t))) continue;
    kAdd(100 + k, "", 0, y, W, 52);
    kCheck(16, y + 8, r.done != 0);
    kText(t, 80, y + 12, r.done ? stdFont : boldFont, false);
    kDotRule(y + 52);
  } }
  bottom("Back", 1, "Clear ticked", 3, "Add", 2);
}
static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  shownDay = todayDays();
  if (mode == M_PERSON) drawPerson();
  if (mode == M_LIST) drawList();
  if (mode == M_TODAY) drawToday();
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  UInt16 id;
  Rec r;
  char t[40];
  if (!b) return;
  id = b->id;
  if (mode == M_TODAY) {
    if (id >= 100 && id < 100 + MAXP) { who = id - 100; off = 0; fpage = 0; mode = M_PERSON; }
    else if (id == 200 || id == 201) { list = id - 200; fpage = 0; mode = M_LIST; }
    else if (id == 300) editNote();
    else if (id == 400) editPeople();
  } else if (mode == M_PERSON) {
    if (id == 1) mode = M_TODAY;
    else if (id == 2) addEvent();
    else if (id == 10) { off--; fpage = 0; }
    else if (id == 11) { off++; fpage = 0; }
    else if (id == 5) { if (fpage) fpage--; }
    else if (id == 6) fpage++;
    else if (id >= 100 && id < 100 + nidx && get(idx[id - 100], &r, t, sizeof(t))) {
      if (kCustomAlert(DeleteAlert, t, NULL, NULL) == 0) removeLogged(idx[id - 100]);
    }
  } else {
    if (id == 1) mode = M_TODAY;
    else if (id == 2) { addItem(); jumpNew = true; }
    else if (id == 5) { if (fpage) fpage--; }
    else if (id == 6) fpage++;
    else if (id == 3) clearTicked(list);
    else if (id >= 100 && id < 100 + nidx && get(idx[id - 100], &r, NULL, 0)) setDone(idx[id - 100], r.done ? 0 : 1);
  }
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  openDB();
  loadFam();
  devInit();
  reconcile();
  writeToday();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 30 * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == nilEvent) {
      if (fileSize("/PALM/Family/remote.txt") != remoteSeen) { reconcile(); draw(); continue; }   // the other Kindles wrote something
      if (todayDays() != shownDay) draw();
      continue;
    }   // a new day on e-ink: only then
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == peopleCmd) editPeople();
      if (e.data.menu.itemID == noteCmd) editNote();
      if (e.data.menu.itemID == clearCmd) clearTicked(0xffff);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  if (db) DmCloseDatabase(db);
  WinSetCoordinateSystem(prev);
  return 0;
}
