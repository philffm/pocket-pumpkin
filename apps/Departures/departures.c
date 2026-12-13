// Departures: trains and buses from where you are (kindle-palmos).
// Start: where your calendar sends you, then your places; only the place you open is fetched. The top right
// says where you are and changes it. Places keeps your stops by category (Home, Work, Friend, Travel, Other),
// Map shows them. departures.sh does the network: it takes the lines in PALM/Departures/request and writes the
// files read here. The calendar is Date Book, read with its own record code (DateDB.c).
#include <PalmOS.h>
#include "sections.h"
#include "DateDB.h"
#include "Datebook.h"
#include "resource.h"
#include "../kui.h"
#include "map.h"

#define CREATOR 'Kdep'
#define BASE "/PALM/Departures"
#define UNIX_1904 2082844800UL
#define MAXFAV 10
#define MAXROW 8

#define MAXSUG 3

typedef struct { char *cat, *stop, *nick, *key; float lat, lon; Boolean placed; } Fav;
typedef struct { UInt32 leaves, arrives; Int16 delay; char line[8], to[41], flag; } Dep;
typedef struct { Dep d[MAXROW]; UInt16 n; Boolean live; UInt32 fetched; char label[30], from[26], to[26]; } List;
// an event that names a place: "Workshop in Chiva", or with a location
typedef struct { char word[28], title[40]; UInt32 when; DateType date; TimeType start; Int16 place; } Sug;

static UInt16 vol;
static Fav fav[MAXFAV];
static UInt16 nfav;
static char favText[2400], foundText[700], statusText[64], hereKey[16];
static char *found[6];
static UInt16 nfound;
static Sug sug[MAXSUG];
static UInt16 nsug;
static List trip, board;              // the place opened on the start page; a board or an arrive-by trip
static Int16 open_ = -1;              // that place (-1: the one the line on Home shows)
static UInt16 view, back, sel;        // sel: the place shown (board, place and trip views)
static UInt16 addCat, bySug;
static UInt32 asked, sent, scanned;   // when data was last asked for, a request sent, the calendar read
static UInt32 shownHash;

enum { V_MAIN, V_BOARD, V_PLACES, V_PLACE, V_ADD, V_FOUND, V_HERE, V_MAP, V_TRIP };
enum { B_PLACES = 1, B_REFRESH, B_OFFLINE, B_MAP, B_HERE, B_BACK, B_ADD, B_DEPS, B_FROMHERE, B_IAMHERE, B_MAIN, B_NICK,
  B_REMOVE, B_AUTO, B_ALL, B_SUG = 40, B_CAT = 50, B_ROW = 60 };
static const char *cats[5] = { "Home", "Work", "Friend", "Travel", "Other" };
static UInt32 now(void) { return TimGetSeconds() - UNIX_1904; }   // UTC, as the helper writes it

// ------------------------------------------------------------------ files
static UInt32 readFile(const char *path, char *buf, UInt32 max) {
  FileRef f;
  UInt32 got = 0;
  buf[0] = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, max - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got;
}
static Boolean exists(const char *path) {
  FileRef f;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
static void request(const char *line) {
  FileRef f;
  UInt32 size = 0;
  if (VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
  sent = now();
}
static void requestN(const char *verb, UInt16 n) { char s[32]; StrPrintF(s, "%s %u", verb, n); request(s); }

// the next field of a line: cuts at the tab or newline, moves p behind it
static char *field(char **p) {
  char *s = *p, *q = s;
  while (*q && *q != '\t' && *q != '\n') q++;
  if (*q == '\t') { *q = 0; q++; }
  *p = q;
  return s;
}
static char *nextLine(char **p) {
  char *s = *p, *q = s;
  if (!*s) return NULL;
  while (*q && *q != '\n') q++;
  if (*q) *q++ = 0;
  *p = q;
  return s;
}

// "50.1234,8.6601"
static float number(const char **p) {
  float v = 0, f = 0.1f, sign = 1;
  const char *s = *p;
  if (*s == '-') { sign = -1; s++; }
  while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0');
  if (*s == '.') for (s++; *s >= '0' && *s <= '9'; s++, f /= 10) v += (*s - '0') * f;
  *p = s;
  return v * sign;
}
static void loadPlaces(void) {
  char *p = favText, *line;
  MemSet(favText, sizeof(favText), 0);
  readFile(BASE "/favs", favText, sizeof(favText));
  for (nfav = 0; nfav < MAXFAV && (line = nextLine(&p)); nfav++) {
    Fav *f = &fav[nfav];
    const char *c;
    f->cat = field(&line); field(&line); f->stop = field(&line); f->nick = field(&line); f->key = field(&line);
    c = field(&line);
    f->placed = StrChr(c, ',') != NULL;
    if (f->placed) { f->lat = number(&c); if (*c == ',') c++; f->lon = number(&c); }
  }
  { char t[16], *q = t; MemSet(t, sizeof(t), 0); readFile(BASE "/here", t, sizeof(t));
    StrNCopy(hereKey, field(&q), sizeof(hereKey) - 1); }
}
static const char *name(Fav *f) { return f->nick[0] ? f->nick : f->stop; }
static Int16 mainOf(const char *cat) { UInt16 i; for (i = 0; i < nfav; i++) if (!StrCompare(fav[i].cat, cat)) return i; return -1; }
static Int16 here(void) {
  UInt16 i;
  if (hereKey[0]) for (i = 0; i < nfav; i++) if (!StrCompare(fav[i].key, hereKey)) return i;
  return mainOf("Home");
}

// ------------------------------------------------------------------ the calendar
static char low(char c) { return (c >= 'A' && c <= 'Z') || ((UInt8)c >= 0xC0 && (UInt8)c <= 0xDE) ? c + 32 : c; }
static Boolean contains(const char *s, const char *word) {
  UInt16 i;
  for (; *s; s++) {
    for (i = 0; word[i] && low(s[i]) == low(word[i]); i++) ;
    if (!word[i]) return true;
  }
  return false;
}
static Boolean upper(char c) { return (c >= 'A' && c <= 'Z') || ((UInt8)c >= 0xC0 && (UInt8)c <= 0xDE); }
// the place an event names: its location (the first line of the note, as Nextcloud keeps it, when that line
// reads like a place), else the capitalised words after "in" in the title
static void placeWord(const char *title, const char *note, char *out, UInt16 max) {
  UInt16 n = 0;
  out[0] = 0;
  if (note) {
    while (note[n] && note[n] != '\n' && n < 48) n++;
    if (n > 2 && n < 48) {
      UInt16 i;
      Boolean plain = upper(note[0]);
      for (i = 0; i < n; i++) if (note[i] == '?' || note[i] == '!' || note[i] == ':' || note[i] == '/' || (note[i] == '.' && note[i + 1] == ' ' && note[i + 2] > '9')) plain = false;
      if (plain) {
        for (n = 0; note[n] && note[n] != '\n' && note[n] != ',' && n < max - 1; n++) out[n] = note[n];
        out[n] = 0;
        return;
      }
    }
  }
  for (; title[0]; title++) {
    const char *w;
    if (!(low(title[0]) == 'i' && title[1] == 'n' && title[2] == ' ' && upper(title[3]))) continue;
    n = 0;
    for (w = title + 3; *w && n < max - 1; w++) {
      if (*w == ',' || *w == '(' || *w == '-' || *w == '.') break;
      if (*w == ' ' && !upper(w[1])) break;
      out[n++] = *w;
    }
    out[n] = 0;
    return;
  }
}
static Int16 placeOf(const char *word) {
  UInt16 i;
  for (i = 0; i < nfav; i++) if (contains(fav[i].stop, word) || (fav[i].nick[0] && contains(fav[i].nick, word))) return i;
  return -1;
}
// the next 7 days of Date Book; the soonest place within 12 hours goes to the helper as where you go next
static void scanCalendar(void) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadOnly);
  DateTimeType n;
  UInt16 i, j;
  UInt32 t = now();
  nsug = 0;
  scanned = t;
  if (!db) return;
  TimSecondsToDateTime(t + UNIX_1904, &n);
  for (i = 0; i < DmNumRecords(db); i++) {
    ApptDBRecordType r;
    MemHandle h;
    DateTimeType d;
    Sug s;
    if (ApptGetRecord(db, i, &r, &h) != errNone) continue;
    MemSet(&s, sizeof(s), 0);
    MemSet(&d, sizeof(d), 0);
    s.date = r.when->date;
    s.start = r.when->startTime;
    d.year = r.when->date.year + firstYear; d.month = r.when->date.month; d.day = r.when->date.day;
    d.hour = s.start.hours == 0xff ? 23 : s.start.hours;
    d.minute = s.start.hours == 0xff ? 59 : s.start.minutes;
    s.when = TimDateTimeToSeconds(&d) - UNIX_1904;
    if (s.when > t && s.when < t + 7 * 86400UL && r.description) {
      placeWord(r.description, r.note, s.word, sizeof(s.word));
      if (StrLen(s.word) > 2) {
        StrNCopy(s.title, r.description, sizeof(s.title) - 1);
        for (j = 0; s.title[j]; j++) if (s.title[j] == '\n') { s.title[j] = 0; break; }
        for (j = 0; j < nsug && StrCompare(sug[j].word, s.word); j++) ;
        if (j < nsug) {   // the same place again: keep the sooner one
          if (sug[j].when <= s.when) { MemHandleUnlock(h); continue; }
          for (; j + 1 < nsug; j++) sug[j] = sug[j + 1];
          nsug--;
        }
        for (j = nsug; j > 0 && sug[j - 1].when > s.when; j--) if (j < MAXSUG) sug[j] = sug[j - 1];
        if (j < MAXSUG) { sug[j] = s; if (nsug < MAXSUG) nsug++; }
      }
    }
    MemHandleUnlock(h);
  }
  DmCloseDatabase(db);
}
static void matchCalendar(void) {
  char want[40], have[40], *q = have;
  UInt16 i;
  FileRef f;
  want[0] = 0;
  for (i = 0; i < nsug; i++) {
    sug[i].place = placeOf(sug[i].word);
    if (!want[0] && sug[i].place >= 0 && sug[i].when < now() + 12 * 3600UL)
      StrPrintF(want, "%s\t%lu\n", fav[sug[i].place].key, sug[i].when);
  }
  MemSet(have, sizeof(have), 0);
  readFile(BASE "/next", have, sizeof(have));
  if (!StrCompare(want, q)) return;
  VFSFileDelete(vol, BASE "/next");
  if (want[0] && VFSFileCreate(vol, BASE "/next") == errNone && VFSFileOpen(vol, BASE "/next", vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, StrLen(want), want, NULL);
    VFSFileClose(f);
  }
  request("refresh");
}
static void whenText(const Sug *s, char *out) {
  DateTimeType n;
  DateType today;
  Int32 days;
  TimSecondsToDateTime(now() + UNIX_1904, &n);
  today.year = n.year - firstYear; today.month = n.month; today.day = n.day;
  days = (Int32)DateToDays(s->date) - (Int32)DateToDays(today);
  if (days == 0) StrCopy(out, "Today");
  else if (days == 1) StrCopy(out, "Tomorrow");
  else StrPrintF(out, "%s %d %s", kDay[DayOfWeek(s->date.month, s->date.day, s->date.year + firstYear)], s->date.day, kMon[s->date.month]);
  if (s->start.hours != 0xff) StrPrintF(out + StrLen(out), " %d:%02d", s->start.hours, s->start.minutes);
}

// a list of departures from one file: the entries still ahead
static void parseList(const char *path, List *l) {
  UInt32 size = 0;
  FileRef f;
  char *buf, *p, *line, *h;
  MemSet(l, sizeof(List), 0);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if (size > 60000) size = 60000;
  if ((buf = MemPtrNew(size + 1)) != NULL) {
    UInt32 got = 0;
    VFSFileRead(f, size, buf, &got);
    buf[got] = 0;
    p = buf;
    if ((h = nextLine(&p)) && h[0] == '#') {
      h++;
      l->fetched = StrAToI(field(&h));
      StrNCopy(l->label, field(&h), sizeof(l->label) - 1);
      StrNCopy(l->from, field(&h), sizeof(l->from) - 1);
      StrNCopy(l->to, field(&h), sizeof(l->to) - 1);
    }
    while (l->n < MAXROW && (line = nextLine(&p))) {
      Dep *d = &l->d[l->n];
      d->leaves = StrAToI(field(&line));
      if (d->leaves + 30 < now()) continue;
      d->delay = StrAToI(field(&line));
      StrNCopy(d->line, field(&line), sizeof(d->line) - 1);
      StrNCopy(d->to, field(&line), sizeof(d->to) - 1);
      d->arrives = StrAToI(field(&line));
      field(&line);
      d->flag = field(&line)[0];
      l->n++;
    }
    MemPtrFree(buf);
  }
  VFSFileClose(f);
}
// live data while it is fresh, else the saved timetable
static void loadList(const char *file, List *l) {
  char path[80];
  StrPrintF(path, BASE "/%s", file);
  parseList(path, l);
  l->live = l->n && now() - l->fetched < 600;
  if (!l->live) {
    List *off = MemPtrNew(sizeof(List));
    if (!off) return;
    StrPrintF(path, BASE "/%s.off", file);
    parseList(path, off);
    if (off->n) MemMove(l, off, sizeof(List));
    MemPtrFree(off);
  }
}
// the place opened on the start page: the one tapped, else the one the line on Home leads to
static void loadOpen(void) {
  char file[32];
  UInt16 i;
  List *next = MemPtrNew(sizeof(List));
  MemSet(&trip, sizeof(trip), 0);
  if (!next) return;
  loadList("trip_next", next);
  if (open_ < 0 && next->to[0])
    for (i = 0; i < nfav; i++) if (!StrNCompare(next->to, name(&fav[i]), sizeof(next->to) - 1)) { open_ = i; break; }
  if (open_ >= 0 && open_ < (Int16)nfav) {
    StrPrintF(file, "trip_%s", fav[open_].key);
    loadList(file, &trip);
    if (!trip.n && !StrNCompare(next->to, name(&fav[open_]), sizeof(next->to) - 1)) MemMove(&trip, next, sizeof(List));
  }
  MemPtrFree(next);
}
static void load(void) {
  char *p = foundText, *line;
  loadPlaces();
  MemSet(statusText, sizeof(statusText), 0);
  readFile(BASE "/status", statusText, sizeof(statusText));
  { char *q = statusText; nextLine(&q); }
  MemSet(foundText, sizeof(foundText), 0);
  readFile(BASE "/found", foundText, sizeof(foundText));
  for (nfound = 0; nfound < 6 && (line = nextLine(&p)); ) found[nfound++] = line;
  matchCalendar();
  if (view == V_MAIN) loadOpen();
  if (sel < nfav && (view == V_BOARD || view == V_TRIP)) {
    char file[32];
    if (view == V_BOARD) StrPrintF(file, "board_%s", fav[sel].key); else StrPrintF(file, "trip_%s_by", fav[sel].key);
    loadList(file, &board);
  }
}

// ------------------------------------------------------------------ drawing
static void trunc(const char *s, Coord x, Coord y, Coord w, FontID f) {
  FontID old = FntSetFont(f);
  WinDrawTruncChars(s, StrLen(s), x, y, w);
  FntSetFont(old);
}
static void rule(Coord y) { Coord x; for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y); }
static void hhmm(UInt32 t, char *out) {   // local time
  DateTimeType d;
  TimSecondsToDateTime(t + UNIX_1904, &d);
  StrPrintF(out, "%d:%02d", d.hour, d.minute);
}
static void button(UInt16 id, const char *label, Coord x, Coord y, Coord w, Coord h) { kDrawButton(kAdd(id, label, x, y, w, h), boldFont); }
static void rowTap(UInt16 id, Coord y, Coord h) { kAdd(id, "", 0, y, W, h); }
static Boolean busy(void) { return !StrNCompare(statusText, "busy", 4) || exists(BASE "/request") || exists(BASE "/request.run"); }

static void footer(Boolean live, UInt32 fetched) {   // where the times come from
  char s[64], t[8];
  if (busy()) StrCopy(s, !StrNCompare(statusText, "busy ", 5) ? statusText + 5 : "asking...");
  else if (live) { hhmm(fetched, t); StrPrintF(s, "Live, %s", t); }
  else if (fetched) StrCopy(s, "Saved timetable, not live");
  else if (!StrNCompare(statusText, "offline", 7)) StrCopy(s, "No connection");
  else s[0] = 0;
  trunc(s, 10, H - 66, W - 20, stdFont);
}

static void label(const char *s, Coord y) { kText(s, 8, y, boldFont, false); }
static void ring(Coord x, Coord y) {   // you are here
  kBar(x - 7, y - 7, 14, 14);
  { RectangleType r; RctSetRectangle(&r, x - 4, y - 4, 8, 8); WinEraseRectangle(&r, 4); }
  kBar(x - 2, y - 2, 4, 4);
}
static void hereTitle(const char *t) {   // the title, with where you are on the right: tap to change it
  Int16 h = here();
  Coord w = kTextW(t, largeBoldFont) + 56, tw;
  const char *s = h < 0 ? "where?" : name(&fav[h]);
  kTitle(t, NULL);
  tw = kTextW(s, boldFont);
  if (tw > W - w - 20) tw = W - w - 20;
  trunc(s, W - 26 - tw, 8, tw, boldFont);
  ring(W - 38 - tw, 15);
  kText("v", W - 16, 7, boldFont, false);
  kAdd(B_HERE, "", W - 40 - tw, 0, 40 + tw, KTITLE);
}
// one row: a name, a line under it, and what a tap does
static void placeRow(UInt16 id, const char *n, const char *sub, const char *right, Coord y) {
  Coord rw = kTextW(right, boldFont);
  rowTap(id, y, 44);
  trunc(n, 10, y + 2, W - 30 - rw, boldFont);
  trunc(sub, 10, y + 22, W - 30 - rw, stdFont);
  kText(right, W - 8 - rw, y + 11, boldFont, false);
  rule(y + 43);
}

static void drawMain(void) {
  Int16 h = here();
  Coord y = KTITLE + 2, last = H - 68;
  char s[80], t[8], a[8];
  UInt16 i, c, k;
  hereTitle("Departures");
  for (i = 0; i < nsug && i < 2; i++) {
    if (!i) { label("From your calendar", y); y += 18; }
    whenText(&sug[i], s);
    StrPrintF(s + StrLen(s), "  \xB7  %s", sug[i].title);
    placeRow(B_SUG + i, sug[i].place >= 0 ? name(&fav[sug[i].place]) : sug[i].word, s, sug[i].place >= 0 ? "Show >" : "Search >", y);
    y += 44;
  }
  if (nfav < 2) {
    kTextC("Add your Home and another", W / 2, y + 40, boldFont);
    kTextC("place under Places.", W / 2, y + 64, boldFont);
  } else {
    label("From here", y + 2); y += 22;
    for (c = 0; c < 5; c++)
      for (i = 0; i < nfav; i++) {
        if (StrCompare(fav[i].cat, cats[c]) || (Int16)i == h) continue;
        if ((Int16)i != open_) {
          if (y + 44 > last) continue;
          placeRow(B_ROW + i, name(&fav[i]), fav[i].nick[0] ? fav[i].stop : fav[i].cat, "Show >", y);
          y += 44;
          continue;
        }
        if (y + 26 > last) continue;
        rowTap(B_ALL, y, 26 + (trip.n ? (trip.n > 1 ? 2 : 1) * 26 : 24));
        kFill(0, y, W, 26, true);
        StrPrintF(s, "%s  \xB7  %s", cats[c], name(&fav[i]));
        { FontID old = FntSetFont(boldFont); UInt16 len = StrLen(s); Int16 wd = W - 20, fit = len; Boolean all;
          FntCharsInWidth(s, &wd, &fit, &all); WinDrawInvertedChars(s, fit, 10, y + 4); FntSetFont(old); }
        y += 26;
        for (k = 0; k < trip.n && k < 2 && y + 26 <= last + 20; k++, y += 26) {
          Dep *d = &trip.d[k];
          hhmm(d->leaves, t);
          kText(t, 10, y + 4, boldFont, false);
          kFrame(64, y + 3, 56, 21, 2);
          trunc(d->line, 68, y + 4, 50, boldFont);
          if (d->arrives) { hhmm(d->arrives, a); StrPrintF(s, "there %s", a); } else StrCopy(s, d->to);
          if (d->flag == 'C') StrCopy(s, "cancelled");
          else if (d->delay > 0) StrPrintF(s + StrLen(s), "  (+%d)", d->delay);
          trunc(s, 130, y + 4, W - 138, stdFont);
          rule(y + 25);
        }
        if (!trip.n) { trunc(busy() ? "asking..." : "No connection known", 10, y + 4, W - 20, stdFont); y += 24; }
      }
    footer(trip.live, trip.fetched);
  }
  button(B_PLACES, "Places", 8, H - 40, 92, 34);
  button(B_MAP, "Map", 108, H - 40, 76, 34);
  button(B_REFRESH, "Refresh", W - 108, H - 40, 100, 34);
}

static void drawBoard(Boolean toThere) {
  UInt16 i;
  Coord y = KTITLE + 4;
  char s[80], t[8], a[8];
  if (sel >= nfav) return;
  if (toThere) {
    kTitle("Get there", NULL);
    trunc(name(&fav[sel]), 10, y, W - 20, largeBoldFont); y += 26;
    if (bySug < nsug) { whenText(&sug[bySug], s); StrPrintF(s + StrLen(s), "  \xB7  %s", sug[bySug].title); trunc(s, 10, y, W - 20, stdFont); }
    y += 24;
    for (i = 0; i < board.n && y + 46 < H - 68; i++, y += 48) {
      Dep *d = &board.d[i];
      kFrame(8, y, W - 16, 44, 2);
      hhmm(d->leaves, t); hhmm(d->arrives, a);
      StrPrintF(s, "%s  -  %s", t, a);
      kText(s, 16, y + 2, largeBoldFont, false);
      StrPrintF(s, "%s %s", d->line, d->to);
      if (d->delay > 0) StrPrintF(s + StrLen(s), "  (+%d)", d->delay);
      trunc(s, 16, y + 23, W - 32, stdFont);
    }
  } else {
    kTitle("Board", NULL);
    trunc(name(&fav[sel]), 100, 9, W - 108, boldFont);
    for (i = 0; i < board.n && y + 40 < H - 68; i++, y += 40) {
      Dep *d = &board.d[i];
      hhmm(d->leaves, t);
      kText(t, 8, y + 8, largeBoldFont, false);
      kFrame(86, y + 6, 62, 28, 2);
      trunc(d->line, 91, y + 9, 54, boldFont);
      trunc(d->to, 156, y + 9, W - 204, stdFont);
      s[0] = 0;
      if (d->flag == 'C') StrCopy(s, "X");
      else if (d->delay > 0) StrPrintF(s, "+%d", d->delay);
      kText(s, W - 8 - kTextW(s, boldFont), y + 9, boldFont, false);
      rule(y + 39);
    }
  }
  if (!board.n) kTextC(busy() ? "asking..." : "Nothing known", W / 2, 140, boldFont);
  footer(board.live, board.fetched);
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  button(B_REFRESH, "Refresh", 108, H - 40, 100, 34);
}

// all your places by category (also: where are you?)
static void drawPlaces(Boolean pick) {
  UInt16 c, i, k;
  Coord y = KTITLE + 2, h = 32, last = H - 46;
  Int16 at = here();
  char s[40];
  if (pick) { kTitle("Where?", "you are at"); rowTap(B_AUTO, y, h); kText("Automatic (home)", 96, y + 6, boldFont, false); if (!hereKey[0]) ring(W - 20, y + 15); rule(y + h - 1); y += h; }
  else hereTitle("Places");
  for (c = 0; c < 5; c++)
    for (i = 0; i < nfav; i++) {
      if (StrCompare(fav[i].cat, cats[c]) || y + h > last) continue;
      rowTap(B_ROW + i, y, h);
      kText(cats[c], 8, y + 6, stdFont, false);
      s[0] = 0;
      for (k = 0; k < nsug; k++) if (sug[k].place == (Int16)i) { whenText(&sug[k], s); break; }
      trunc(name(&fav[i]), 96, y + 6, W - 120 - (s[0] ? kTextW(s, stdFont) + 8 : 0), boldFont);
      if (s[0]) kText(s, W - 30 - kTextW(s, stdFont), y + 6, stdFont, false);
      if ((Int16)i == at && (!pick || hereKey[0])) ring(W - 20, y + 15);
      rule(y + h - 1);
      y += h;
    }
  if (!nfav) kTextC("No places yet: tap Add", W / 2, 120, boldFont);
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  if (!pick) {
    if (nfav < MAXFAV) button(B_ADD, "Add", 108, H - 40, 76, 34);
    button(B_OFFLINE, "Save offline", W - 158, H - 40, 150, 34);
  }
}

// ------------------------------------------------------------------ the map
typedef struct { RectangleType r; float lon, lat, kx, ky; } Proj;   // lon, lat of the top left corner
static float cosDeg(float d) { float x = d * 0.0174533f, x2 = x * x; return 1 - x2 / 2 + x2 * x2 / 24; }
static void project(const Proj *p, float lon, float lat, Int32 *x, Int32 *y) {
  *x = p->r.topLeft.x + (Int32)((lon - p->lon) * p->kx);
  *y = p->r.topLeft.y + (Int32)((p->lat - lat) * p->ky);
}
static void outline(const Proj *p, const Int16 *t, Boolean gray) {
  Int32 x0 = p->r.topLeft.x, y0 = p->r.topLeft.y, x1 = x0 + p->r.extent.x, y1 = y0 + p->r.extent.y;
  while (*t) {
    Int16 n = *t++, i;
    Int32 ax = 0, ay = 0, bx, by;
    for (i = 0; i < n; i++, t += 2, ax = bx, ay = by) {
      project(p, t[0] / 100.0f, t[1] / 100.0f, &bx, &by);
      if (!i || (ax < x0 && bx < x0) || (ax > x1 && bx > x1) || (ay < y0 && by < y0) || (ay > y1 && by > y1)) continue;
      if (ax < -16000 || ax > 16000 || bx < -16000 || bx > 16000 || ay < -16000 || ay > 16000 || by < -16000 || by > 16000) continue;
      if (gray) WinDrawGrayLine(ax, ay, bx, by); else WinDrawLine(ax, ay, bx, by);
    }
  }
}
static void mark(const Proj *p, Int16 i) {
  Int32 x, y;
  UInt16 k;
  Boolean next = false;
  project(p, fav[i].lon, fav[i].lat, &x, &y);
  for (k = 0; k < nsug; k++) if (sug[k].place == i) next = true;
  if (i == here()) ring(x, y);
  else if (next) kFrame(x - 7, y - 7, 14, 14, 3);
  else kBar(x - 4, y - 4, 9, 9);
}
// a short name beside each dot, where it covers no other dot or name (else none: Places has them all)
static void names(const Proj *p) {
  RectangleType used[2 * MAXFAV], r, x2;
  UInt16 i, n = 0, side, k;
  Int32 x, y;
  for (i = 0; i < nfav; i++) if (fav[i].placed) {
    project(p, fav[i].lon, fav[i].lat, &x, &y);
    RctSetRectangle(&used[n++], x - 6, y - 6, 12, 12);
    kAdd(B_ROW + i, "", x - 16, y - 16, 32, 32);
  }
  for (i = 0; i < nfav; i++) if (fav[i].placed) {
    const char *s = fav[i].nick[0] ? fav[i].nick : fav[i].cat;
    Coord w = kTextW(s, stdFont) + 2;
    project(p, fav[i].lon, fav[i].lat, &x, &y);
    for (side = 0; side < 4; side++) {
      RctSetRectangle(&r, side == 0 ? x + 9 : side == 1 ? x - 9 - w : x - w / 2,
                      side < 2 ? y - 9 : side == 2 ? y - 24 : y + 7, w, 17);
      if (r.topLeft.x < p->r.topLeft.x || r.topLeft.x + w > p->r.topLeft.x + p->r.extent.x ||
          r.topLeft.y < p->r.topLeft.y || r.topLeft.y + 17 > p->r.topLeft.y + p->r.extent.y) continue;
      for (k = 0; k < n; k++) { RctGetIntersection(&r, &used[k], &x2); if (x2.extent.x > 0 && x2.extent.y > 0) break; }
      if (k < n) continue;
      used[n++] = r;
      WinEraseRectangle(&r, 0);
      kText(s, r.topLeft.x + 1, r.topLeft.y, stdFont, false);
      break;
    }
  }
}
static void panel(Proj *p, Coord x, Coord y, Coord w, Coord h) { RctSetRectangle(&p->r, x, y, w, h); kFrame(x - 2, y - 2, w + 4, h + 4, 2); }
static void drawMap(void) {
  Proj world, near_;
  float a = 180, b = -180, c = 90, d = -90, lonSpan, latSpan, shrink, k;
  Coord y = KTITLE + 6, w = W - 16, wh = (Coord)(w * 136L / 360), zh;
  UInt16 i, n = 0;
  hereTitle("Map");
  for (i = 0; i < nfav; i++) if (fav[i].placed) {
    if (fav[i].lon < a) a = fav[i].lon; if (fav[i].lon > b) b = fav[i].lon;
    if (fav[i].lat < c) c = fav[i].lat; if (fav[i].lat > d) d = fav[i].lat;
    n++;
  }
  panel(&world, 8, y, w, wh);
  world.lon = -180; world.lat = 80; world.kx = w / 360.0f; world.ky = wh / 136.0f;
  WinSetClip(&world.r);
  outline(&world, mapWorld, false);
  for (i = 0; i < nfav; i++) if (fav[i].placed) { Int32 px, py; project(&world, fav[i].lon, fav[i].lat, &px, &py); kBar(px - 2, py - 2, 5, 5); }
  WinResetClip();
  y += wh + 8;
  zh = H - 68 - y;
  if (n && zh > 60) {
    // the area around your places, at least a country wide
    latSpan = (d - c) * 1.3f; lonSpan = (b - a) * 1.3f;
    if (latSpan < 7) latSpan = 7;
    if (lonSpan < 9) lonSpan = 9;
    shrink = cosDeg((c + d) / 2);
    if (shrink < 0.3f) shrink = 0.3f;
    k = w / (lonSpan * shrink);
    if (zh / latSpan < k) k = zh / latSpan;
    panel(&near_, 8, y, w, zh);
    near_.kx = k * shrink; near_.ky = k;
    near_.lon = (a + b) / 2 - w / near_.kx / 2;
    near_.lat = (c + d) / 2 + zh / near_.ky / 2;
    WinSetClip(&near_.r);
    if (a > -25 && b < 45 && c > 30 && d < 72) { outline(&near_, mapBorder, true); outline(&near_, mapCoast, false); }
    else outline(&near_, mapWorld, false);
    for (i = 0; i < nfav; i++) if (fav[i].placed) mark(&near_, i);
    names(&near_);
    WinResetClip();
  }
  if (!n) kTextC(busy() ? "asking..." : "No places with a position yet", W / 2, y + 40, boldFont);
  { Coord fy = H - 64; ring(16, fy + 8); kText("here", 28, fy, stdFont, false);
    kFrame(74, fy + 1, 14, 14, 3); kText("in your calendar", 94, fy, stdFont, false); }
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  button(B_PLACES, "Places", W - 100, H - 40, 92, 34);
}

static void drawPlace(void) {
  Fav *f;
  if (sel >= nfav) return;
  f = &fav[sel];
  kTitle("Place", f->cat);
  trunc(name(f), 10, KTITLE + 8, W - 20, largeBoldFont);
  trunc(f->stop, 10, KTITLE + 36, W - 20, stdFont);
  button(B_FROMHERE, "From here to there", 40, 104, W - 80, 36);
  button(B_DEPS, "Departure board", 40, 148, W - 80, 36);
  button(B_IAMHERE, "I am here", 40, 192, W - 80, 36);
  button(B_MAIN, "Make it the main one", 40, 236, W - 80, 36);
  button(B_NICK, "Nickname...", 40, 280, W - 80, 36);
  button(B_REMOVE, "Remove", 40, 324, W - 80, 36);
  button(B_BACK, "Back", 8, H - 40, 92, 34);
}

static void drawAdd(void) {
  UInt16 i;
  kTitle("Add", "which kind?");
  for (i = 0; i < 5; i++) button(B_CAT + i, cats[i], 70, KTITLE + 14 + i * 48, W - 140, 38);
  button(B_BACK, "Back", 8, H - 40, 92, 34);
}

static void drawFound(void) {
  UInt16 i;
  Coord y = KTITLE + 4;
  kTitle("Found", cats[addCat]);
  if (busy()) kTextC("searching...", W / 2, 120, boldFont);
  else {
    for (i = 0; i < nfound; i++, y += 46) {
      char t[48], *tab = StrChr(found[i], '\t'), *end;
      if (!tab) continue;
      StrNCopy(t, tab + 1, sizeof(t) - 1); t[sizeof(t) - 1] = 0;
      if ((end = StrChr(t, '\t')) != NULL) *end = 0;
      rowTap(B_ROW + i, y, 46);
      trunc(t, 10, y + 4, W - 20, boldFont);
      kText(found[i][0] == '@' ? "address: show stops near it" : "stop", 10, y + 23, stdFont, false);
      rule(y + 45);
    }
    if (!nfound) kTextC(!StrNCompare(statusText, "offline", 7) ? "No connection" : "Nothing found", W / 2, 120, boldFont);
  }
  button(B_BACK, "Back", 8, H - 40, 92, 34);
}

static void draw(void) {
  RectangleType r;
  WinScreenLock(winLockCopy);
  kScreen();
  RctSetRectangle(&r, 0, 0, W, H);
  WinEraseRectangle(&r, 0);
  kClear();
  switch (view) {
    case V_MAIN: drawMain(); break;
    case V_BOARD: drawBoard(false); break;
    case V_TRIP: drawBoard(true); break;
    case V_PLACES: drawPlaces(false); break;
    case V_HERE: drawPlaces(true); break;
    case V_MAP: drawMap(); break;
    case V_PLACE: drawPlace(); break;
    case V_ADD: drawAdd(); break;
    case V_FOUND: drawFound(); break;
  }
  WinScreenUnlock();
}

// e-ink: draw only when something that shows has changed
static UInt32 hash(const void *data, UInt32 len, UInt32 h) {
  const UInt8 *p = data;
  while (len--) h = (h ^ *p++) * 16777619UL;
  return h;
}
static void refreshScreen(Boolean always) {
  UInt32 h = 2166136261UL, minute;
  Boolean b;
  if (now() - scanned >= 300) scanCalendar();
  load();
  minute = view == V_MAP ? 0 : now() / 60; b = busy();
  h = hash(&minute, 4, h); h = hash(&b, sizeof(b), h); h = hash(&view, 2, h);
  h = hash(&nfav, 2, h); h = hash(favText, sizeof(favText), h); h = hash(foundText, sizeof(foundText), h);
  h = hash(statusText, StrLen(statusText), h); h = hash(hereKey, StrLen(hereKey), h);
  h = hash(&open_, sizeof(open_), h); h = hash(sug, sizeof(sug), h);
  h = hash(&trip, sizeof(trip), h); h = hash(&board, sizeof(board), h);
  if (always || h != shownHash) { shownHash = h; draw(); }
}

static void ask(void) {   // fresh data for what is on the screen
  if (view == V_BOARD && sel < nfav) requestN("board", sel + 1);
  else if (view == V_TRIP && sel < nfav && bySug < nsug) {
    char s[32];
    StrPrintF(s, "trip %u %lu", sel + 1, sug[bySug].when);
    request(s);
  } else if (view == V_MAIN && here() >= 0 && nfav > 1) {
    if (open_ >= 0 && open_ < (Int16)nfav && open_ != here()) requestN("trip", open_ + 1);
    else request("refresh");
  }
  asked = now();
}
static void show(UInt16 v) { view = v; load(); ask(); refreshScreen(true); }
static void open(UInt16 v) { view = v; refreshScreen(true); }   // nothing to fetch

static Boolean askText(const char *label, char *out, UInt16 max) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(TextForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  FrmCopyLabel(frm, TextLabel, label);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  out[0] = 0;
  if (r == TextOK) { const char *s = FldGetTextPtr(fld); StrNCopy(out, s ? s : "", max - 1); out[max - 1] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == TextOK && out[0];
}

static void search(const char *text) {
  char line[96];
  VFSFileDelete(vol, BASE "/found");
  StrPrintF(line, "find %s", text);
  request(line);
  back = V_MAIN;
  open(V_FOUND);
}

static void tap(Coord x, Coord y) {
  KButton *k = kHit(x, y);
  char text[64], line[96];
  if (!k) return;
  if (k->id >= B_SUG && k->id < B_CAT) {   // a calendar entry: the way there in time, or find the place first
    UInt16 i = k->id - B_SUG;
    if (i >= nsug) return;
    if (sug[i].place < 0) { addCat = 3; search(sug[i].word); }
    else if (sug[i].place != here()) { sel = sug[i].place; bySug = i; MemSet(&board, sizeof(board), 0); show(V_TRIP); }
    return;
  }
  if (k->id >= B_CAT && k->id < B_ROW) {
    addCat = k->id - B_CAT;
    if (askText("Stop or address:", text, sizeof(text))) search(text);
    else refreshScreen(true);
    back = V_ADD;
    return;
  }
  if (k->id >= B_ROW) {
    UInt16 i = k->id - B_ROW;
    if (view == V_MAIN) { open_ = i; show(V_MAIN); }
    else if (view == V_PLACES || view == V_MAP) { back = view; sel = i; open(V_PLACE); }
    else if (view == V_HERE) { requestN("here", i + 1); open_ = -1; open(back); }
    else if (view == V_FOUND && i < nfound) {
      if (found[i][0] == '@') { requestN("near", i + 1); VFSFileDelete(vol, BASE "/found"); refreshScreen(true); }
      else { StrPrintF(line, "add %s %u", cats[addCat], i + 1); request(line); scanned = 0; open(V_PLACES); }
    }
    return;
  }
  switch (k->id) {
    case B_HERE: back = view; open(V_HERE); break;
    case B_AUTO: requestN("here", 0); open_ = -1; open(back); break;
    case B_ALL: if (open_ >= 0) { sel = open_; back = V_MAIN; open(V_PLACE); } break;
    case B_PLACES: open(V_PLACES); break;
    case B_MAP: open(V_MAP); break;
    case B_REFRESH: ask(); refreshScreen(true); break;
    case B_OFFLINE: request("offline"); refreshScreen(true); break;
    case B_ADD: open(V_ADD); break;
    case B_BACK:
      if (view == V_PLACE || view == V_HERE) { if (back == V_MAIN) show(V_MAIN); else open(back); }
      else if (view == V_ADD) open(V_PLACES);
      else if (view == V_FOUND) { if (back == V_MAIN) show(V_MAIN); else open(V_ADD); }
      else if (view == V_BOARD) open(V_PLACE);
      else show(V_MAIN);
      break;
    case B_FROMHERE: if ((Int16)sel != here()) { open_ = sel; show(V_MAIN); } break;
    case B_DEPS: MemSet(&board, sizeof(board), 0); show(V_BOARD); break;
    case B_IAMHERE: requestN("here", sel + 1); open_ = -1; open(V_MAIN); break;
    case B_MAIN: requestN("top", sel + 1); open_ = -1; open(V_PLACES); break;
    case B_NICK:
      if (sel < nfav && askText("Nickname:", text, 25)) { StrPrintF(line, "nick %u %s", sel + 1, text); request(line); }
      open(V_PLACES);
      break;
    case B_REMOVE:
      if (sel < nfav && kCustomAlert(RemoveAlert, name(&fav[sel]), NULL, NULL) == 0) { requestN("remove", sel + 1); open_ = -1; open(V_PLACES); }
      else refreshScreen(true);
      break;
  }
}
UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  view = V_MAIN;
  open_ = -1;
  scanned = 0;
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (busy() ? 1 : 10) * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent) { scanCalendar(); load(); ask(); refreshScreen(true); continue; }
    if (e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { refreshScreen(true); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == nilEvent) {
      if (now() - asked >= 60) ask();
      refreshScreen(false);
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      else if (e.data.menu.itemID == lineCmd) {
        FileRef f;
        if (exists(BASE "/quiet")) VFSFileDelete(vol, BASE "/quiet");
        else if (VFSFileCreate(vol, BASE "/quiet") == errNone && VFSFileOpen(vol, BASE "/quiet", vfsModeWrite, &f) == errNone) VFSFileClose(f);
      }
      refreshScreen(true);
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return 0;
}

// DateDB.c references the Date Book preferences; this app only reads records
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}
