// agenda.h: the next Date Book events (today's still to come and the next 7 days), sorted; and the open
// To Do items. Shared by the lock screen (Lock) and Today. Include after DateDB.h (Date Book's record code).
#ifndef AGENDA_H
#define AGENDA_H
#define MAXNEXT 5

typedef struct { DateType date; TimeType start; char title[48]; } NextEvent;

static UInt16 nextEvents(NextEvent *out) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadOnly);
  DateTimeType now;
  DateType today;
  UInt32 todayDays;
  UInt16 i, n = 0;
  if (!db) return 0;
  TimSecondsToDateTime(TimGetSeconds(), &now);
  today.year = now.year - firstYear; today.month = now.month; today.day = now.day;
  todayDays = DateToDays(today);
  for (i = 0; i < DmNumRecords(db); i++) {
    ApptDBRecordType r;
    MemHandle h;
    UInt32 days;
    Boolean timed;
    UInt16 j;
    if (ApptGetRecord(db, i, &r, &h) != errNone) continue;
    days = DateToDays(r.when->date);
    timed = r.when->startTime.hours != 0xff;
    // today's events still to come (or running), and the next 7 days
    if (days >= todayDays && days <= todayDays + 7 &&
        !(days == todayDays && timed && (r.when->endTime.hours < now.hour ||
          (r.when->endTime.hours == now.hour && r.when->endTime.minutes < now.minute)))) {
      NextEvent e;
      e.date = r.when->date;
      e.start = r.when->startTime;
      StrNCopy(e.title, r.description ? r.description : "", sizeof(e.title) - 1);
      e.title[sizeof(e.title) - 1] = 0;
      // insert sorted by date and time (untimed first on their day)
      for (j = n; j > 0; j--) {
        NextEvent *p = &out[j - 1];
        UInt32 pd = DateToDays(p->date);
        UInt16 pt = p->start.hours == 0xff ? 0 : p->start.hours * 60 + p->start.minutes + 1;
        UInt16 et = timed ? e.start.hours * 60 + e.start.minutes + 1 : 0;
        if (pd < days || (pd == days && pt <= et)) break;
        if (j < MAXNEXT) out[j] = *p;
      }
      if (j < MAXNEXT) { out[j] = e; if (n < MAXNEXT) n++; }
    }
    MemHandleUnlock(h);
  }
  DmCloseDatabase(db);
  return n;
}

// open To Do items, due first (by date, then priority), items without a date last
typedef struct { DateType due; UInt8 prio; char text[48]; } OpenTodo;

static UInt16 openTodos(OpenTodo *out, UInt16 max, UInt16 *total) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'todo', dmModeReadOnly);
  UInt16 i, j, n = 0;
  *total = 0;
  if (!db) return 0;
  for (i = 0; i < DmNumRecords(db); i++) {
    MemHandle h = DmQueryRecord(db, i);
    UInt16 attr;
    const UInt8 *r;
    OpenTodo t;
    UInt32 key, pk;
    if (!h || DmRecordInfo(db, i, &attr, NULL, NULL) != errNone || (attr & dmRecAttrDelete)) continue;
    r = MemHandleLock(h);
    if (MemHandleSize(h) >= 4 && !(r[2] & 0x80)) {   // dueDate (2 bytes), priority with the complete flag, text
      (*total)++;
      MemMove(&t.due, r, sizeof(DateType));
      t.prio = r[2] & 0x7f;
      StrNCopy(t.text, (const char *)r + 3, sizeof(t.text) - 1);
      t.text[sizeof(t.text) - 1] = 0;
      key = (*(UInt16 *)&t.due == 0xffff ? 0xffff : DateToDays(t.due)) * 16 + t.prio;
      for (j = n; j > 0; j--) {
        pk = (*(UInt16 *)&out[j - 1].due == 0xffff ? 0xffff : DateToDays(out[j - 1].due)) * 16 + out[j - 1].prio;
        if (pk <= key) break;
        if (j < max) out[j] = out[j - 1];
      }
      if (j < max) { out[j] = t; if (n < max) n++; }
    }
    MemHandleUnlock(h);
  }
  DmCloseDatabase(db);
  return n;
}
#endif
