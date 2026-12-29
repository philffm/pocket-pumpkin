// Transit (the database is still called Departures): trains and buses from where you are (kindle-palmos).
// Start: where to? A chip each for your calendar and your places, and Search to type it; only what you tap is
// fetched; tap a connection for its changes, platforms and stops. The top right says where you are and changes it. Places keeps your stops, each with any labels you
// like (Home and Work are where the automatic choices come from),
// Map shows them. departures.sh does the network: it takes the lines in PALM/Departures/request and writes the
// files read here. The calendar is Date Book, read with its own record code (DateDB.c).
#include <PalmOS.h>
#include "sections.h"
#include "DateDB.h"
#include "Datebook.h"
#include "resource.h"
#define KMAXB 64   // a map with every place on it
#include "../kui.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed
#include "map.h"

#define CREATOR 'Kdep'
#define BASE "/PALM/Departures"
// with the Unicode plug-in the helper keeps names as UTF-8: a name cut to a buffer must not end inside a character
// (only a name that was in fact cut is touched: a Windows-1252 name may well end in a byte like \xfc)
static void u8Trim(char *s, const char *from) {
  Int16 n = StrLen(s), k = n - 1;
  if ((Int16)StrLen(from) <= n) return;
  while (k >= 0 && ((UInt8)s[k] & 0xC0) == 0x80) k--;
  if (k >= 0 && (UInt8)s[k] >= 0xC0 && n - k < ((UInt8)s[k] >= 0xF0 ? 4 : (UInt8)s[k] >= 0xE0 ? 3 : 2)) s[k] = 0;
}
#define UNIX_1904 2082844800UL
#define MAXFAV 40
#define MAXROW 100
#define GONE 600   // the board keeps what has left in the last ten minutes, in gray

#define MAXSUG 3
#define MAXCHIP 5   // under "Where to?": the calendar ones first, then places; the rest are under Places

typedef struct { char *cat, *stop, *nick, *key; float lat, lon; Boolean placed; } Fav;
typedef struct { UInt32 leaves, arrives; Int16 delay; char line[8], to[41], flag; } Dep;
typedef struct { Dep d[MAXROW]; UInt16 n; Boolean live; UInt32 fetched; char label[30], from[26], to[26], file[32]; } List;
#define MAXLEG 14
typedef struct { char type, flag, line[8], head[41], from[41], to[41], track[8]; UInt32 dep, arr; UInt16 stops; Int16 delay; } Leg;
#define MAXSTOP 70
typedef struct { char name[41], track[8], flag; UInt32 arr, dep; Int16 delay; } Stop;
static Stop stops[MAXSTOP];          // the service tapped on the board, stop by stop (the file "route")
static UInt16 nstops, routeTop;   // routeTop: the first stop shown (0xFFFF: not yet set: the stop you tap from, one before it)
static UInt32 routeLeaves, routeFetched; // which board row it is for (when it leaves), when it was fetched
static char routeLine[8];
static Leg leg[MAXLEG];              // the connection tapped, step by step
static UInt16 nleg, legPage, legPages;
static UInt32 conLeaves, conArrives;
// an event that names a place: "Workshop in Chiva", or with a location
typedef struct { char word[28], title[40]; UInt32 when; DateType date; TimeType start; Int16 place; } Sug;

static UInt16 vol;
#include "../map.h"   // the offline map (Offgrid's packs): the live view puts the vehicles on it
#include "../mapui.h" // the zoom buttons and Get map, as in Mesh
static Fav fav[MAXFAV];
static UInt16 nfav;
static char favText[8000], foundText[700], statusText[64], hereKey[16];
static char *found[6];
static UInt16 nfound;
static Sug sug[MAXSUG];
static UInt16 nsug;
static UInt16 boardTop = 0xFFFF, boardShown, boardPer = 1;   // boardTop 0xFFFF: not paged, the top follows the time   // the board: first row shown, rows that fit (the dock arrows page)
static List trip, board;              // the place opened on the start page; a board or an arrive-by trip
enum { P_NONE, P_FAV, P_SUG, P_GO };  // the chip tapped: a place, a calendar entry, something typed
static UInt16 pick, pickN;
static Boolean going;                 // the search is for a way there, not for a new place
static UInt32 goBy;                   // ... arriving by then (a calendar entry)
static char goLine[120];
static UInt16 view, back, sel;        // sel: the place shown (board, place and trip views)
static UInt16 addN;                    // the thing found being added (0: the labels of place sel are changed)
static Boolean nearest;                // waiting for the stops near a chosen address
static char editLabels[64], filter[20];
static UInt16 bySug;
static UInt32 asked, sent, scanned, lastTap;   // when data was last asked for, a request sent, the calendar read
static UInt32 shownHash;

enum { V_MAIN, V_BOARD, V_PLACES, V_PLACE, V_LABELS, V_FOUND, V_HERE, V_MAP, V_LEGS, V_ROUTE, V_LIVE, V_VIS, V_NET };
enum { B_VISITED = 600, B_VADD, B_VFAV, B_VDEL, B_VPREV, B_VNEXT, B_VROW = 620 };
enum { B_PLACES = 1, B_REFRESH, B_OFFLINE, B_MAP, B_HERE, B_BACK, B_ADD, B_DEPS, B_FROMHERE, B_IAMHERE, B_MAIN, B_NICK,
  B_REMOVE, B_AUTO, B_OTHER, B_KEEP, B_LABELS, B_NEW, B_SAVE, B_LIVE, B_ZIN, B_ZOUT, B_GETMAP, B_STOPS, B_NET, B_NLIVE, B_TLINES, B_TMAP, B_SUG = 30, B_CHIP = 40, B_LABEL = 100, B_FILTER = 130, B_ROW = 160,
  B_PAN = 80, B_PLPREV = 90,   // B_PAN + 0..4: the map arrows
   B_PLNEXT, B_EARLIER = 260, B_LATER, B_CAL, B_CONN = 270 };
static const char *calMsg;   // what became of "Add to calendar" for the connection shown
// every label there is: the common ones, then yours
#define MAXLABEL 14
static char labels[MAXLABEL][20];
static UInt16 nlabels;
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
  { char t[16], *q = t, *l; MemSet(t, sizeof(t), 0); readFile(BASE "/here", t, sizeof(t));
    l = nextLine(&q);   // without its newline
    MemSet(hereKey, sizeof(hereKey), 0);
    if (l) StrNCopy(hereKey, l, sizeof(hereKey) - 1); }
}
static void fmtDeg(double v, char *out) {   // -12.3456: Palm's StrPrintF has no floating point
  Int32 n = (Int32)(v * 10000.0 + (v < 0 ? -0.5 : 0.5)), a = n < 0 ? -n : n;
  StrPrintF(out, "%s%ld.%04ld", n < 0 ? "-" : "", a / 10000, a % 10000);
}
// ------------------------------------------------------------------ visited
// Every place you have been to or looked at, not only the favourites: PALM/Departures/visited, "lat<TAB>lon<TAB>name" per line, the newest
// last, up to MAXVIS (the oldest go first). The big map shows them as small dots; the small map on the main screen only the favourites.
// Other apps append lines to PALM/Departures/visited.in ("lat<TAB>lon<TAB>name"); a text file import.txt ("lat,lon,name" per line) is taken
// in once and renamed import.done; the last position of Offgrid is taken in too. A place found by a search is kept when you tap it.
#define MAXVIS 300
typedef struct { float lat, lon; char name[26]; } Vis;
static Vis vis[MAXVIS];
static UInt16 nvis, visTop;
static Int16 visSel = -1;   // the row marked in the Visited list
static Boolean visMode;     // the search that runs adds to Visited, not to the favourites
static float absf(float v) { return v < 0 ? -v : v; }
static void visSave(void) {
  char *buf = MemPtrNew(nvis * 56 + 8);
  UInt16 i;
  if (!buf) return;
  buf[0] = 0;
  for (i = 0; i < nvis; i++) {
    char a[16], b[16], l[64];
    fmtDeg(vis[i].lat, a); fmtDeg(vis[i].lon, b);
    StrPrintF(l, "%s\t%s\t%s\n", a, b, vis[i].name);
    StrCat(buf, l);
  }
  kWriteFile(BASE, BASE "/visited", buf, StrLen(buf));
  MemPtrFree(buf);
}
static Boolean visAdd(double la, double lo, const char *nm) {   // false when the place was there already (a name it lacked is filled in)
  UInt16 i, n;
  Vis *v;
  for (i = 0; i < nvis; i++) if (absf(vis[i].lat - (float)la) < 0.003f && absf(vis[i].lon - (float)lo) < 0.004f) {
    if (!vis[i].name[0] && nm[0]) { StrNCopy(vis[i].name, nm, sizeof(vis[i].name) - 1); return true; }
    return false;
  }
  if (nvis == MAXVIS) {   // full: the oldest "Last position" goes first, so that places you put in yourself stay
    for (i = 0; i + 1 < MAXVIS && StrCompare(vis[i].name, "Last position"); i++) ;
    if (i + 1 >= MAXVIS) i = 0;
    MemMove(&vis[i], &vis[i + 1], (MAXVIS - 1 - i) * sizeof(Vis)); nvis--;
  }
  v = &vis[nvis++];
  MemSet(v, sizeof(Vis), 0);
  v->lat = (float)la; v->lon = (float)lo;
  StrNCopy(v->name, nm, sizeof(v->name) - 1);
  u8Trim(v->name, nm);
  for (n = 0; v->name[n]; n++) if ((UInt8)v->name[n] < 32) v->name[n] = ' ';
  return true;
}
static void visLoad(void) {
  UInt32 size = 0, got = 0;
  FileRef f;
  char *buf, *p, *line;
  nvis = 0;
  if (VFSFileOpen(vol, BASE "/visited", vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if (size > 30000) size = 30000;
  if ((buf = MemPtrNew(size + 1)) != NULL) {
    VFSFileRead(f, size, buf, &got);
    buf[got] = 0;
    for (p = buf; nvis < MAXVIS && (line = nextLine(&p)); ) {
      const char *c1 = field(&line), *c2 = field(&line);
      const char *nm = field(&line);
      Vis *v = &vis[nvis];
      MemSet(v, sizeof(Vis), 0);
      v->lat = number(&c1); v->lon = number(&c2);
      StrNCopy(v->name, nm, sizeof(v->name) - 1);
      nvis++;
    }
    MemPtrFree(buf);
  }
  VFSFileClose(f);
}
static Boolean visLine(char *s, double *la, double *lo, char **nm) {   // "lat,lon,name" (or ; | tab or blanks between)
  const char *c = s;
  while (*c == ' ') c++;
  if (!(*c == '-' || (*c >= '0' && *c <= '9'))) return false;
  *la = number(&c);
  while (*c == ',' || *c == ';' || *c == '|' || *c == '\t' || *c == ' ') c++;
  if (!(*c == '-' || (*c >= '0' && *c <= '9'))) return false;
  *lo = number(&c);
  while (*c == ',' || *c == ';' || *c == '|' || *c == '\t' || *c == ' ') c++;
  *nm = (char *)c;
  return !(*la < -90 || *la > 90 || *lo < -180 || *lo > 180 || (*la == 0 && *lo == 0));
}
// Removed places (PALM/Departures/removed, "lat<TAB>lon" lines): Offgrid, Mesh and the last position do not bring them back.
static Boolean visRemoved(double la, double lo) {
  static char buf[4000];
  char *p, *line;
  readFile(BASE "/removed", buf, sizeof buf);
  for (p = buf; (line = nextLine(&p)); ) {
    const char *a = field(&line), *b = field(&line);
    if (absf((float)number(&a) - (float)la) < 0.003f && absf((float)number(&b) - (float)lo) < 0.004f) return true;
  }
  return false;
}
static void visForget(float la, float lo) {   // remember the removal; the list keeps its newest ~150
  static char buf[4000];
  char a[16], b[16], l[40], *p = buf;
  UInt32 n;
  readFile(BASE "/removed", buf, sizeof buf);
  fmtDeg(la, a); fmtDeg(lo, b);
  StrPrintF(l, "%s\t%s\n", a, b);
  n = StrLen(buf);
  while (n + StrLen(l) >= sizeof buf - 1 && (p = StrChr(buf, '\n')) != NULL) { MemMove(buf, p + 1, StrLen(p + 1) + 1); n = StrLen(buf); }
  StrCat(buf, l);
  kWriteFile(BASE, BASE "/removed", buf, StrLen(buf));
}
static Boolean visTake(const char *path, Boolean keepAsDone) {   // the lines of a file into the list; the file is renamed import.done or deleted
  UInt32 size = 0, got = 0;
  FileRef f;
  char *buf, *p, *line;
  Boolean any = false;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileSize(f, &size);
  if (size > 30000) size = 30000;
  if ((buf = MemPtrNew(size + 1)) != NULL) {
    VFSFileRead(f, size, buf, &got);
    buf[got] = 0;
    for (p = buf; (line = nextLine(&p)); ) {
      double la, lo;
      char *nm;
      if (visLine(line, &la, &lo, &nm) && visAdd(la, lo, nm)) any = true;
    }
    MemPtrFree(buf);
  }
  VFSFileClose(f);
  if (keepAsDone) { VFSFileDelete(vol, BASE "/import.done"); VFSFileRename(vol, path, BASE "/import.done"); }
  else VFSFileDelete(vol, path);
  return any;
}
static Boolean visPoints(void) {   // Offgrid's marked points "name|lat|lon|alt" and your own Mesh node "me|lat|lon"
  static char buf[4000];
  Boolean any = false;
  char *p, *line;
  UInt16 pass;
  for (pass = 0; pass < 2; pass++) {
    readFile(pass ? "/PALM/Mesh/positions" : "/PALM/Offgrid/points", buf, sizeof buf);
    for (p = buf; (line = nextLine(&p)); ) {
      char *nm = line, *a = StrChr(line, '|'), *b, *e;
      double la, lo;
      const char *c;
      if (!a) continue;
      *a++ = 0;
      if (pass && StrCompare(nm, "me")) continue;   // the others' positions are not places you have been to
      b = StrChr(a, '|');
      if (b) *b++ = 0; else continue;
      if ((e = StrChr(b, '|')) != NULL) *e = 0;
      c = a; la = number(&c); c = b; lo = number(&c);
      if (la < -90 || la > 90 || lo < -180 || lo > 180 || (la == 0 && lo == 0)) continue;
      if (!visRemoved(la, lo) && visAdd(la, lo, pass ? "My node" : nm)) any = true;
    }
  }
  return any;
}
static void visSources(void) {   // what other apps and you have put in since the last look
  char t[48];
  double la, lo;
  char *nm;
  Boolean any = visTake(BASE "/visited.in", false);
  if (visPoints()) any = true;
  if (visTake(BASE "/import.txt", true)) any = true;
  readFile("/PALM/Offgrid/last", t, sizeof t);
  if (visLine(t, &la, &lo, &nm) && !visRemoved(la, lo) && visAdd(la, lo, "Last position")) any = true;
  if (any) visSave();
}
static void visFromFound(const char *line) {   // a place from a search that was tapped: "id<TAB>name<TAB>lat,lon"
  char t[96], *p = t, *nm, *ll;
  const char *c;
  float la, lo;
  StrNCopy(t, line, sizeof(t) - 1); t[sizeof(t) - 1] = 0;
  field(&p); nm = field(&p); ll = field(&p);
  if (!StrChr(ll, ',')) return;
  c = ll; la = number(&c); if (*c == ',') c++; lo = number(&c);
  if (visAdd(la, lo, nm)) visSave();
}
static const char *name(Fav *f) { return f->nick[0] ? f->nick : f->stop; }
// labels are a comma separated list
static Boolean sameLabel(const char *list, const char *label, UInt16 len) {
  UInt16 i;
  for (i = 0; i < len; i++) if (list[i] != label[i]) return false;
  return !list[len] || list[len] == ',';
}
static Boolean hasLabel(const char *list, const char *label) {
  UInt16 len = StrLen(label);
  while (*list) {
    if (sameLabel(list, label, len)) return true;
    while (*list && *list != ',') list++;
    if (*list) list++;
  }
  return false;
}
static void toggleLabel(char *list, UInt16 max, const char *label) {
  char out[64];
  const char *p = list;
  Boolean had = hasLabel(list, label);
  out[0] = 0;
  while (*p) {
    char one[20];
    UInt16 n = 0;
    while (*p && *p != ',') { if (n < sizeof(one) - 1) one[n++] = *p; p++; }
    if (*p) p++;
    one[n] = 0;
    if (!n || !StrCompare(one, label)) continue;
    if (StrLen(out) + n + 2 < sizeof(out)) { if (out[0]) StrCat(out, ","); StrCat(out, one); }
  }
  if (!had && StrLen(out) + StrLen(label) + 2 < sizeof(out)) { if (out[0]) StrCat(out, ","); StrCat(out, label); }
  StrNCopy(list, out, max - 1);
  list[max - 1] = 0;
}
static void addLabel(const char *label) {
  UInt16 i;
  for (i = 0; i < nlabels; i++) if (!StrCompare(labels[i], label)) return;
  if (nlabels < MAXLABEL && label[0]) { StrNCopy(labels[nlabels], label, 19); labels[nlabels++][19] = 0; }
}
static void collectLabels(const char *also) {
  static const char *common[5] = { "Home", "Work", "Friend", "Family", "Travel" };
  UInt16 i;
  nlabels = 0;
  for (i = 0; i < 5; i++) addLabel(common[i]);
  for (i = 0; i <= nfav; i++) {
    const char *p = i < nfav ? fav[i].cat : also;
    while (*p) {
      char one[20];
      UInt16 n = 0;
      while (*p && *p != ',') { if (n < sizeof(one) - 1) one[n++] = *p; p++; }
      if (*p) p++;
      one[n] = 0;
      addLabel(one);
    }
  }
}
static Int16 mainOf(const char *label) { UInt16 i; for (i = 0; i < nfav; i++) if (hasLabel(fav[i].cat, label)) return i; return -1; }
static float cosDeg(float d);
// your places in the order they are offered: home, work, then the rest
static UInt16 inOrder(UInt16 *out) {
  UInt16 i, n = 0;
  Int16 h = mainOf("Home"), w = mainOf("Work");
  if (h >= 0) out[n++] = h;
  if (w >= 0 && w != h) out[n++] = w;
  for (i = 0; i < nfav; i++) if ((Int16)i != h && (Int16)i != w) out[n++] = i;
  return n;
}
static Int16 here(void);
// you are at your i-th place (-1: automatic): written here so that the screen shows it at once; the helper then
// fetches the line on Home from there
static void setHere(Int16 i) {
  FileRef f;
  VFSFileDelete(vol, BASE "/here");
  if (i >= 0 && VFSFileCreate(vol, BASE "/here") == errNone && VFSFileOpen(vol, BASE "/here", vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, StrLen(fav[i].key), fav[i].key, NULL);
    VFSFileClose(f);
  }
  requestN("here", i + 1);
}
static Int16 here(void) {
  UInt16 i;
  if (hereKey[0]) for (i = 0; i < nfav; i++) if (!StrCompare(fav[i].key, hereKey)) return i;
  return mainOf("Home");
}

// travelling: you are at a place labelled Travel, or more than about 150 km from Work (departures.sh has the same
// rule for the line on Home)
static Boolean away(void) {
  Int16 h = here(), w = mainOf("Work");
  float x, y;
  if (h < 0 || w == h) return false;
  if (hasLabel(fav[h].cat, "Travel")) return true;
  if (w < 0 || !fav[h].placed || !fav[w].placed) return false;
  y = (fav[h].lat - fav[w].lat) * 111;
  x = (fav[h].lon - fav[w].lon) * 111 * cosDeg((fav[h].lat + fav[w].lat) / 2);
  return x * x + y * y > 22500;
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
// reads like a place), else the word after "in", "@" or "travel (to)" in the title, written either way ("BBQ in chiva"), or a
// capitalised one after "to", "at" or "nach" ("Flight to Berlin"; not "call to ask")
static Boolean noPlace(const char *w) {   // what else follows "in"
  static const char *not_[] = { "a", "an", "the", "der", "die", "das", "den", "dem", "einem", "einer", "my", "our", "your",
    "min", "mins", "minute", "minutes", "minuten", "hour", "hours", "stunde", "stunden", "day", "days", "tagen", "week",
    "weeks", "woche", "wochen", "month", "months", "time", "person", "english", "german", "spanish", "do", "be", "go", "home",
    "work", "noon", "night", "to", NULL };
  UInt16 i, k;
  for (i = 0; not_[i]; i++) {
    for (k = 0; not_[i][k] && low(w[k]) == not_[i][k]; k++) ;
    if (!not_[i][k] && (!w[k] || w[k] == ' ')) return true;
  }
  return false;
}
// is the word at t (lower case) followed by a space? Returns where the next one starts
static const char *after(const char *t, const char *word) {
  for (; *word; t++, word++) if (low(*t) != *word) return NULL;
  if (*t != ' ') return NULL;
  while (*t == ' ') t++;
  return t;
}
// an online meeting is nowhere to go
static Boolean online(const char *w, UInt16 len) {
  static const char *not_[] = { "teams", "zoom", "webex", "skype", "google meet", "besprechung", "meeting", "online",
    "remote", "virtual", "telefon", "http", "www.", "___", NULL };
  UInt16 i, j, k;
  for (i = 0; not_[i]; i++)
    for (j = 0; j < len; j++) {
      for (k = 0; not_[i][k] && j + k < len && low(w[j + k]) == not_[i][k]; k++) ;
      if (!not_[i][k]) return true;
    }
  return false;
}
static void placeWord(const char *title, const char *note, char *out, UInt16 max) {
  UInt16 n = 0;
  out[0] = 0;
  if (note) {
    while (note[n] && note[n] != '\n' && n < 48) n++;
    if (n > 2 && n < 48 && note[n - 1] != '.' && !online(note, n)) {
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
  { const char *t;
    for (t = title; *t; t++) {
      const char *w, *to;
      Boolean cap = false;   // the next word has to be written like a name
      if (t != title && t[-1] != ' ') continue;   // a word of its own: not the end of "Berlin"
      if ((w = after(t, "in")) != NULL) ;
      else if (t[0] == '@') w = t + 1;
      else if ((w = after(t, "travel")) != NULL) { if ((to = after(w, "to")) != NULL) w = to; }
      else if ((w = after(t, "to")) != NULL || (w = after(t, "at")) != NULL || (w = after(t, "nach")) != NULL) cap = true;
      else continue;
      while (*w == ' ') w++;
      if (cap && !upper(*w)) continue;
      if (!(upper(*w) || (low(*w) >= 'a' && low(*w) <= 'z') || (UInt8)*w >= 0xDF) || noPlace(w)) continue;
      for (n = 0; *w && n < max - 1; w++) {
        if (*w == ',' || *w == '(' || *w == '-' || *w == '.' || *w == '\n') break;
        if (*w == ' ' && !upper(w[1])) break;
        out[n++] = *w;
      }
      out[n] = 0;
      if (online(out, n)) { out[0] = 0; continue; }
      if (out[0] >= 'a' && out[0] <= 'z') out[0] -= 32;
      return;
    }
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
      if (d->leaves + (l == &board ? GONE : 30) < now()) continue;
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
  StrNCopy(l->file, file, sizeof(l->file) - 1);
  l->live = l->n && now() - l->fetched < 600;
  if (!l->live) {
    List *off = MemPtrNew(sizeof(List));
    if (!off) return;
    StrPrintF(path, BASE "/%s.off", file);
    parseList(path, off);
    if (off->n) { MemMove(l, off, sizeof(List)); StrNCopy(l->file, file, sizeof(l->file) - 1); }
    MemPtrFree(off);
  }
}
// the connections of the chip tapped
static void loadPick(void) {
  char file[32], *q = goLine;
  MemSet(&trip, sizeof(trip), 0);
  MemSet(goLine, sizeof(goLine), 0);
  readFile(BASE "/go", goLine, sizeof(goLine));
  nextLine(&q);
  if (pick == P_FAV && pickN < nfav) { StrPrintF(file, "trip_%s", fav[pickN].key); loadList(file, &trip); }
  else if (pick == P_SUG && pickN < nsug && sug[pickN].place >= 0) { StrPrintF(file, "trip_%s_by", fav[sug[pickN].place].key); loadList(file, &trip); }
  else if (pick == P_GO) loadList("trip_go", &trip);
  { Int16 h = here(); if (trip.from[0] && h >= 0 && StrNCompare(trip.from, name(&fav[h]), sizeof(trip.from) - 1)) MemSet(&trip, sizeof(trip), 0); }   // saved from elsewhere
}
// the stops of the service tapped on the board: "#fetched<TAB>leaves<TAB>line", then "name arrives leaves track delay flag"
static void loadRoute(void) {
  UInt32 size = 0, got = 0;
  FileRef f;
  char *buf, *p, *line, *h;
  nstops = 0; routeFetched = 0;
  if (VFSFileOpen(vol, BASE "/route", vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if (size > 8000) size = 8000;
  if ((buf = MemPtrNew(size + 1)) != NULL) {
    VFSFileRead(f, size, buf, &got);
    buf[got] = 0;
    p = buf;
    if ((h = nextLine(&p)) && h[0] == '#') {
      UInt32 at, leaves;
      char ln[8];
      h++;
      at = StrAToI(field(&h));
      leaves = StrAToI(field(&h));
      StrNCopy(ln, field(&h), sizeof(ln) - 1); ln[sizeof(ln) - 1] = 0;
      if (leaves == routeLeaves && !StrCompare(ln, routeLine)) {   // the one asked for, not an earlier one
        routeFetched = at;
        while (nstops < MAXSTOP && (line = nextLine(&p))) {
          Stop *t = &stops[nstops];
          MemSet(t, sizeof(Stop), 0);
          StrNCopy(t->name, field(&line), sizeof(t->name) - 1);
          t->arr = StrAToI(field(&line));
          t->dep = StrAToI(field(&line));
          StrNCopy(t->track, field(&line), sizeof(t->track) - 1);
          t->delay = StrAToI(field(&line));
          t->flag = field(&line)[0];
          nstops++;
        }
      }
    }
    MemPtrFree(buf);
  }
  VFSFileClose(f);
}
// the vehicles moving around the place now: "#fetched<TAB>lat<TAB>lon", then "lat lon line kind flag" (departures.sh: live)
#define MAXVEH 80
typedef struct { float lat, lon; char line[8], kind, flag; Int16 late, kmh; UInt32 dep, arr; char from[22], to[22], mine; Int16 ux, uy; } Veh;   // late: minutes behind the timetable (negative: ahead); kmh: average of this stretch
static Veh veh[MAXVEH];
static void unit(Int32 dx, Int32 dy, Int16 *ux, Int16 *uy) {   // the direction, 256 long
  Int32 q = dx * dx + dy * dy, r = q, n = (q + 1) / 2;
  while (n < r) { r = n; n = (r + q / r) / 2; }
  *ux = r ? (Int16)(dx * 256 / r) : 0; *uy = r ? (Int16)(dy * 256 / r) : 0;
}
// the helper tells the way a vehicle heads in 32 steps, 'A' east, clockwise
static Boolean stepWay(char step, Int16 *ux, Int16 *uy) {
  static const Int16 q[9] = { 256, 251, 237, 213, 181, 142, 98, 50, 0 };
  Int16 k = step - 'A', a, c, s;
  if (k < 0 || k > 31) return false;
  a = k % 8; c = q[a]; s = q[8 - a];
  switch (k / 8) {
    case 0: *ux = c; *uy = s; break;
    case 1: *ux = -s; *uy = c; break;
    case 2: *ux = -c; *uy = -s; break;
    default: *ux = s; *uy = -c;
  }
  return true;
}
static UInt16 liveFrom = V_BOARD;   // the view the live map was opened from: Back goes there
static Coord vsx[MAXVEH], vsy[MAXVEH];   // where each vehicle was drawn (kept out of veh: that is hashed to see what changed)
static Int16 vsel = -1;   // the vehicle whose card is open
static float liveOx, liveOy;   // how far the live map is moved from the place or the followed vehicle: metres east and south
static UInt16 nveh, liveLvl = 1;   // liveLvl: 0 close, 1, 2 far (the map's levels, or 1.2, 2.5 and 5 km without a map)
static UInt32 liveFetched;
// following one departure of the board (routeLine, routeLeaves): the map is around where it is, not around the place
static Boolean follow, fknown, fcard;   // fknown: its position has come; fcard: its card was opened once
static float flat, flon;
static char fstate;   // 'R' under way, 'W' still at its first stop, 'E' arrived
static Boolean fpart;   // the position is there, the vehicles are still on their way: the stops are shown meanwhile
static const char *routeNote;   // in place of the stops' count while the map is loading
static Boolean liveCentre(float *la, float *lo) {
  if (sel >= nfav) return false;
  if (follow) { *la = flat; *lo = flon; return fknown; }
  *la = fav[sel].lat; *lo = fav[sel].lon;
  return fav[sel].placed;
}
static void liveEnter(void);
static void netLoad(void);   // net.h
static void netLoadLive(void);
static void netLoadDest(void);
static Boolean liveInPack(double la, double lo);
// The answer says where each vehicle will be every ten seconds for a minute and a half ("dlat:dlon:way;..." or, on the
// plan, "dx:dy;..."), so it is moved here between two answers. The steps at "age" seconds after the answer's time:
static UInt32 ageNow(UInt32 at) {   // in fives, so the screen is not drawn more often than that
  UInt32 t = now(), age = t > at ? t - at : 0;
  return age > 90 ? 90 : age - age % 5;
}
static void ahead(const char *s, UInt32 age, Int32 *a, Int32 *b, char *way) {
  Int32 pa = 0, pb = 0, na, nb;
  char w;
  UInt32 k;
  *a = *b = 0;
  for (k = 1; s && *s && (k - 1) * 10 < age; k++) {
    na = StrAToI(s); while (*s && *s != ':') s++; if (*s) s++;
    nb = StrAToI(s); while (*s && *s != ':' && *s != ';') s++;
    w = 0; if (*s == ':') { s++; if (*s >= 'A') w = *s; }
    while (*s && *s != ';') s++;
    if (*s) s++;
    if (k * 10 <= age) { *a = na; *b = nb; } else { *a = pa + (na - pa) * (Int32)(age - (k - 1) * 10) / 10; *b = pb + (nb - pb) * (Int32)(age - (k - 1) * 10) / 10; }
    if (way && w) *way = w;
    pa = na; pb = nb;
  }
}
static void loadLive(void) {
  UInt32 size = 0, got = 0;
  FileRef f;
  char *buf, *p, *line, *h;
  Veh was;
  Boolean open = vsel >= 0 && vsel < (Int16)nveh;
  UInt16 k;
  if (open) was = veh[vsel];
  vsel = -1;
  nveh = 0; liveFetched = 0;
  if (VFSFileOpen(vol, BASE "/live", vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if (size > 24000) size = 24000;
  if ((buf = MemPtrNew(size + 1)) != NULL) {
    VFSFileRead(f, size, buf, &got);
    while (got && buf[got - 1] != '\n') got--;   // only whole lines
    buf[got] = 0;
    p = buf;
    if ((h = nextLine(&p)) && h[0] == '#') {
      UInt32 at;
      double la, lo;
      h++;
      at = StrAToI(field(&h));
      la = mapParseD(field(&h)); lo = mapParseD(field(&h));
      char st = field(&h)[0];   // only a "follow" answer has it
      if (follow ? st != 0 : !st && sel < nfav && fav[sel].placed && mapAbs(la - fav[sel].lat) < 0.01 && mapAbs(lo - fav[sel].lon) < 0.01) {   // this place, not an earlier one
        if (follow) { fpart = st >= 'a'; flat = (float)la; flon = (float)lo; fstate = fpart ? st - 32 : st; fknown = true; }
        liveFetched = at;
        while (nveh < MAXVEH && (line = nextLine(&p))) {
          Veh *v = &veh[nveh];
          MemSet(v, sizeof(Veh), 0);
          v->lat = (float)mapParseD(field(&line)); v->lon = (float)mapParseD(field(&line));
          StrNCopy(v->line, field(&line), sizeof(v->line) - 1);
          { const char *kh = field(&line);   // kind, then the step it is heading
            v->kind = kh[0];
            if (!kh[0] || !stepWay(kh[1], &v->ux, &v->uy)) v->ux = v->uy = 0; }
          v->flag = field(&line)[0];
          v->late = (Int16)StrAToI(field(&line)); v->kmh = (Int16)StrAToI(field(&line));
          v->dep = (UInt32)StrAToI(field(&line)); v->arr = (UInt32)StrAToI(field(&line));
          StrNCopy(v->from, field(&line), sizeof(v->from) - 1); StrNCopy(v->to, field(&line), sizeof(v->to) - 1);
          v->mine = field(&line)[0] == '*';
          { Int32 dla, dlo; char way = 0;
            ahead(field(&line), ageNow(at), &dla, &dlo, &way);
            v->lat += (float)dla / 100000.0f; v->lon += (float)dlo / 100000.0f;
            if (way) stepWay(way, &v->ux, &v->uy); }
          if (follow && v->mine) { flat = v->lat; flon = v->lon; }
          nveh++;
        }
      }
    }
    MemPtrFree(buf);
  }
  VFSFileClose(f);
  for (k = 0; open && k < nveh; k++)   // the same line on the same stretch, wherever it is in the list now
    if (!StrCompare(veh[k].line, was.line) && !StrCompare(veh[k].to, was.to) && !StrCompare(veh[k].from, was.from)) { vsel = k; break; }
  for (k = 0; follow && !fcard && k < nveh; k++) if (veh[k].mine) { vsel = k; fcard = true; }
  if (follow && fknown && !(mapHave && liveInPack(flat, flon))) liveEnter();   // only when it has left the pack
}
static void load(void) {
  char *p = foundText, *line;
  loadPlaces();
  MemSet(statusText, sizeof(statusText), 0);
  readFile(BASE "/status", statusText, sizeof(statusText));
  { char *q = statusText; nextLine(&q); }   // without its newline
  MemSet(foundText, sizeof(foundText), 0);
  readFile(BASE "/found", foundText, sizeof(foundText));
  for (nfound = 0; nfound < 6 && (line = nextLine(&p)); ) found[nfound++] = line;
  matchCalendar();
  if (view == V_MAIN) loadPick();
  if (sel < nfav && view == V_BOARD) {
    char file[32];
    StrPrintF(file, "board_%s", fav[sel].key);
    loadList(file, &board);
  }
  if (view == V_ROUTE || (view == V_LIVE && follow)) loadRoute();
  if (view == V_LIVE) loadLive();
  if (view == V_NET) { netLoad(); netLoadLive(); netLoadDest(); }
}

// ------------------------------------------------------------------ drawing
// text cut to fit w, with ".." (WinDrawTruncChars does not cut in double density)
static void trunc(const char *s, Coord x, Coord y, Coord w, FontID f) {
  FontID old = FntSetFont(f);
  char cut[104];
  UInt16 len = StrLen(s);
  if (FntCharsWidth(s, len) > w) {
    if (len > sizeof(cut) - 3) len = sizeof(cut) - 3;
    while (len && FntCharsWidth(s, len) + FntCharsWidth("..", 2) > w)
      do len--; while (len && ((UInt8)s[len] & 0xC0) == 0x80);   // a whole character at a time
    MemMove(cut, s, len); StrCopy(cut + len, "..");
    s = cut; len = StrLen(cut);
  }
  WinDrawChars(s, len, x, y);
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

static void sectionLabel(const char *s, Coord y) { kText(s, 8, y, boldFont, false); }
static void ring(Coord x, Coord y) {   // you are here
  kBar(x - 7, y - 7, 14, 14);
  { RectangleType r; RctSetRectangle(&r, x - 4, y - 4, 8, 8); WinEraseRectangle(&r, 4); }
  kBar(x - 2, y - 2, 4, 4);
}
// the two faces of the map, as tabs in the title bar: the plan of the lines (first) and the map. Gives their width.
static Coord tabs(Boolean map) {
  Coord a = kTextW("Lines", largeBoldFont) + 2 * KPAD, b = kTextW("Map", largeBoldFont) + 2 * KPAD;
  kFill(0, 0, W, KTITLE, false);
  kFill(map ? a : 0, 0, map ? b : a, KTITLE - KRULE, true);
  kFrame(map ? 0 : a, 0, map ? a : b, KTITLE - KRULE + 1, 1);
  kText("Lines", KPAD, KRULE, largeBoldFont, !map);
  kText("Map", a + KPAD, KRULE, largeBoldFont, map);
  kFill(0, KTITLE - KRULE, W, KRULE, true);
  kAdd(B_TLINES, "", 0, 0, a, KTITLE);
  kAdd(B_TMAP, "", a, 0, b, KTITLE);
  return a + b;
}
static void hereTitle(const char *t) {   // t NULL: the Map tab of the two, instead of a title   // the title, with where you are on the right: tap to change it
  static char cut[64];
  Int16 h = here();
  Coord room = W - (t ? kTextW(t, largeBoldFont) + 2 * KPAD : 140) - (t ? 96 : 56);   // beside the tab: the ring and the button
  UInt16 len;
  StrNCopy(cut, h < 0 ? "where?" : name(&fav[h]), sizeof(cut) - 3);
  cut[sizeof(cut) - 3] = 0;
  if (t) kTitle(t, NULL); else tabs(true);
  len = StrLen(cut);
  if (kTextW(cut, boldFont) > room) {
    do {
      do len--; while (len && ((UInt8)cut[len] & 0xC0) == 0x80);   // a whole character at a time
      StrCopy(cut + len, "..");
    } while (len && kTextW(cut, boldFont) > room);
  }
  ring(kViewButton(B_HERE, cut)->r.topLeft.x - 12, 16);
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

static char chipText[MAXSUG + MAXFAV][32];

// a chip: flows to the next line when the row is full
static void chip(UInt16 id, const char *s, Boolean on, Coord *x, Coord *y) {
  Coord w = kTextW(s, boldFont) + 22;
  KButton *b;
  if (w > W - 16) w = W - 16;
  if (*x + w > W - 8) { *x = 8; *y += 38; }
  b = kAdd(id, s, *x, *y, w, 32);
  b->on = on;
  kDrawButton(b, boldFont);
  *x += w + 8;
}
static void miniMap(Coord y, Coord last);
static void drawMain(void) {
  Int16 h = here();
  Coord x = 8, y = KTITLE + 28, last = H - 70;
  char s[80], t[8], a[8];
  UInt16 i, k, n = 0;
  Boolean byEvent = pick == P_SUG && pickN < nsug;
  hereTitle("Transit");
  if (!nfav) {
    kTextC("Add your Home under Places.", W / 2, 120, boldFont);
  } else {
    sectionLabel("Where to?", KTITLE + 4);
    for (i = 0; i < nsug; i++) {   // from the calendar first, marked with its day
      if (sug[i].place >= 0 && sug[i].place == h) continue;
      whenText(&sug[i], s);
      { char *sp = StrChr(s, ' '); if (sp && (s[0] == 'T')) *sp = 0; else if (sp) sp[0] = 0; }
      StrNCopy(chipText[n], sug[i].place >= 0 ? name(&fav[sug[i].place]) : sug[i].word, 18);
      chipText[n][18] = 0; u8Trim(chipText[n], sug[i].place >= 0 ? name(&fav[sug[i].place]) : sug[i].word);
      StrCat(chipText[n], " \xB7 "); StrNCat(chipText[n], s, 32);
      chip(B_SUG + i, chipText[n], byEvent && pickN == i, &x, &y);
      n++;
    }
    { UInt16 ord[MAXFAV], m = inOrder(ord);
      for (k = 0; k < m && n < MAXCHIP; k++) {
        char *comma;
        const char *t = name(&fav[ord[k]]);
        i = ord[k];
        if ((Int16)i == h || (away() && ((Int16)i == mainOf("Work") || (Int16)i == mainOf("Home")))) continue;   // travelling
        if (!fav[i].nick[0]) { if ((Int16)i == mainOf("Home")) t = "Home"; else if ((Int16)i == mainOf("Work")) t = "Work"; }
        StrNCopy(chipText[n], t, 22); chipText[n][22] = 0; u8Trim(chipText[n], t);
        if ((comma = StrChr(chipText[n], ',')) != NULL) *comma = 0;
        if ((comma = StrStr(chipText[n], " (")) != NULL) *comma = 0;
        chip(B_CHIP + i, chipText[n], pick == P_FAV && pickN == i, &x, &y);
        n++;
      }
    }
    y += 40;
    rule(y); y += 6;
    if (pick == P_NONE) miniMap(y, last);
    else {
      if (byEvent) { whenText(&sug[pickN], s); StrPrintF(s + StrLen(s), "  \xB7  %s", sug[pickN].title); trunc(s, 10, y, W - 20, stdFont); y += 20; }
      else if (pick == P_GO) {
        char *p = StrChr(goLine, '\t');
        if (p) { char *e = StrChr(p + 1, '\t'); trunc(p + 1, 10, y, W - 120, boldFont);
          (void)e; if (goLine[0] != '@') button(B_KEEP, "Save place", W - 108, y - 2, 100, 26); y += 30; }
      }
      for (k = 0; k < trip.n && y + 40 <= last; k++, y += 40) {
        Dep *d = &trip.d[k];
        hhmm(d->leaves, t);
        kText(t, 8, y + 7, largeBoldFont, false);
        kFrame(84, y + 6, 62, 26, 2);
        trunc(d->line, 89, y + 8, 54, boldFont);
        if (d->arrives) { hhmm(d->arrives, a); StrPrintF(s, "there %s", a); } else StrCopy(s, d->to);
        if (d->flag == 'C') StrCopy(s, "cancelled");
        else if (d->delay > 0) StrPrintF(s + StrLen(s), "  (+%d)", d->delay);
        trunc(s, 156, y + 9, W - 164, stdFont);
        rule(y + 39);
        rowTap(B_CONN + k, y, 40);
      }
      if (!trip.n) kTextC(busy() ? "asking..." : !StrNCompare(statusText, "offline", 7) ? "No connection" : "Nothing found", W / 2, y + 30, boldFont);
    }
    footer(trip.live, trip.fetched);
  }
  button(B_PLACES, "Places", 8, H - 40, 92, 34);
  button(B_MAP, "Map", 106, H - 40, 68, 34);
  if (nfav) button(B_OTHER, "Search", 180, H - 40, 96, 34);
  if (pick != P_NONE) button(B_REFRESH, "Refresh", W - 108, H - 40, 100, 34);
}

// the legs of the connection tapped, from the file beside its list
static void loadLegs(void) {
  char path[80], *buf, *p, *line;
  FileRef f;
  UInt32 size = 0, got = 0;
  nleg = 0; legPage = 0; legPages = 1;
  calMsg = NULL;
  StrPrintF(path, BASE "/%s.legs", trip.file);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return;
  VFSFileSize(f, &size);
  if (size < 60000 && (buf = MemPtrNew(size + 1)) != NULL) {
    VFSFileRead(f, size, buf, &got);
    buf[got] = 0;
    for (p = buf; nleg < MAXLEG && (line = nextLine(&p)); ) {
      Leg *l = &leg[nleg];
      UInt32 leaves = StrAToI(field(&line)), arrives = StrAToI(field(&line));
      if (leaves != conLeaves || arrives != conArrives) continue;
      MemSet(l, sizeof(Leg), 0);
      l->type = field(&line)[0];
      l->dep = StrAToI(field(&line));
      l->arr = StrAToI(field(&line));
      StrNCopy(l->line, field(&line), sizeof(l->line) - 1);
      StrNCopy(l->head, field(&line), sizeof(l->head) - 1);
      StrNCopy(l->from, field(&line), sizeof(l->from) - 1);
      StrNCopy(l->to, field(&line), sizeof(l->to) - 1);
      StrNCopy(l->track, field(&line), sizeof(l->track) - 1);
      l->stops = StrAToI(field(&line));
      l->delay = StrAToI(field(&line));
      l->flag = field(&line)[0];
      nleg++;
    }
    MemPtrFree(buf);
  }
  VFSFileClose(f);
}
static void span(UInt32 secs, char *out) {
  UInt32 m = (secs + 30) / 60;
  if (m >= 60) StrPrintF(out, "%lu h %lu min", m / 60, m % 60); else StrPrintF(out, "%lu min", m);
}
static void stopLine(UInt32 t, const char *name, const char *track, Coord y) {
  char s[16];
  Coord rw = 0;
  hhmm(t, s);
  kText(s, 8, y, boldFont, false);
  if (track[0]) { StrPrintF(s, "Pl. %s", track); rw = kTextW(s, boldFont) + 6; kText(s, W - 2 - rw, y, boldFont, false); }
  trunc(name, 72, y, W - 80 - rw, boldFont);
}
// the connection shown, as an appointment: "Frankfurt - Mainz", the times as on screen, the legs in the note
static void addToCalendar(void) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadWrite);
  ApptDBRecordType r;
  ApptDateTimeType when;
  DateTimeType a, b;
  static char title[90], note[600];
  char t[8];
  UInt16 i, idx;
  UInt32 leaves = nleg ? leg[0].dep : conLeaves;
  if (!db) { calMsg = "Open Date Book once"; return; }
  TimSecondsToDateTime(leaves + UNIX_1904, &a);
  TimSecondsToDateTime(conArrives + UNIX_1904, &b);
  MemSet(&r, sizeof(r), 0); MemSet(&when, sizeof(when), 0);
  when.date.year = a.year - firstYear; when.date.month = a.month; when.date.day = a.day;
  when.startTime.hours = a.hour; when.startTime.minutes = a.minute;
  if (b.day == a.day && b.month == a.month) { when.endTime.hours = b.hour; when.endTime.minutes = b.minute; }
  else { when.endTime.hours = 23; when.endTime.minutes = 55; }   // arrives the next day
  StrPrintF(title, "%s - %s", trip.from, trip.to);
  note[0] = 0;
  for (i = 0; i < nleg; i++) {   // "14:05 S8 Frankfurt Hbf, Pl. 4": a time first, so it is not taken for a place
    Leg *l = &leg[i];
    char line[140];
    if (l->type != 'T') continue;
    hhmm(l->dep, t);
    StrPrintF(line, "%s %s %s%s%s\n", t, l->line, l->from[0] ? l->from : trip.from, l->track[0] ? ", Pl. " : "", l->track);
    if (StrLen(note) + StrLen(line) + 60 < sizeof(note)) StrCat(note, line);
  }
  hhmm(conArrives, t);
  StrPrintF(note + StrLen(note), "%s arrive %s", t, trip.to);
  r.when = &when; r.description = title; r.note = note;
  calMsg = ApptNewRecord(db, &r, &idx) == errNone ? "In Date Book" : "Could not add it";
  DmCloseDatabase(db);
  scanned = 0;   // the calendar is read again
}
static void drawLegs(void) {
  Coord y = KTITLE + 30, last = H - 46;
  char s[96], d[24];
  UInt16 i, page = 0, changes = 0;
  kTitle("Connection", NULL);
  for (i = 0; i < nleg; i++) if (leg[i].type == 'T') changes++;
  span(conArrives - conLeaves, d);
  { char a[8], b[8]; hhmm(nleg ? leg[0].dep : conLeaves, a); hhmm(conArrives, b);
    StrPrintF(s, "%s - %s", a, b); }
  if (nleg) { span(conArrives - leg[0].dep, d); StrPrintF(s + StrLen(s), ", %s", d); }
  if (changes > 1) StrPrintF(s + StrLen(s), ", %u change%s", changes - 1, changes > 2 ? "s" : "");
  trunc(s, 8, KTITLE + 4, W - 16, boldFont);
  rule(KTITLE + 25);
  if (!nleg) {
    kTextC("No details saved for this one.", W / 2, 130, boldFont);
    kTextC("They come with live times: tap Refresh.", W / 2, 154, stdFont);
  }
  for (i = 0; i < nleg; i++) {
    Leg *l = &leg[i];
    Boolean walk = l->type == 'W';
    Coord need = walk ? 32 : 106;
    if (y + need > last) { page++; y = KTITLE + 30; }
    if (page == legPage) {
      if (walk) {
        span(l->arr - l->dep, d);
        if (!StrCompare(l->from, l->to)) StrPrintF(s, "Change, %s walk", d);
        else {
          StrPrintF(s, "Walk %s", d);
          if (l->to[0]) { StrNCat(s, " to ", sizeof(s)); StrNCat(s, l->to, sizeof(s)); }
        }
        trunc(s, 72, y + 4, W - 80, stdFont);
      } else {
        stopLine(l->dep, l->from[0] ? l->from : trip.from, l->track, y + 2);
        kFrame(72, y + 27, 58, 24, 2);
        trunc(l->line, 76, y + 29, 52, boldFont);
        trunc(l->head, 138, y + 29, W - 146, stdFont);
        span(l->arr - l->dep, d);
        if (l->flag == 'C') StrCopy(s, "Cancelled");
        else {
          StrCopy(s, d);
          if (l->stops) StrPrintF(s + StrLen(s), ", %u stop%s", l->stops, l->stops > 1 ? "s" : "");
          if (l->delay > 0) StrPrintF(s + StrLen(s), ", %d min late", l->delay);
        }
        trunc(s, 72, y + 55, W - 80, stdFont);
        stopLine(l->arr, l->to[0] ? l->to : trip.to, "", y + 79);
      }
      rule(y + need - 1);
    }
    y += need;
  }
  legPages = page + 1;
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  if (calMsg) kText(calMsg, 112, H - 30, boldFont, false);
  else button(B_CAL, "Add to calendar", 108, H - 40, W - 232, 34);
  if (legPages > 1) { button(B_EARLIER, "<", W - 116, H - 40, 50, 34); button(B_LATER, ">", W - 58, H - 40, 50, 34); }
}

static void drawBoard(void) {
  UInt16 i;
  Coord y = KTITLE + 4;
  char s[48], t[8];
  if (sel >= nfav) return;
  kTitle("Board", NULL);
  trunc(name(&fav[sel]), 100, 9, W - 108, boldFont);
  boardPer = (H - 68 - y - 1) / 40; if (!boardPer) boardPer = 1;
  if (boardTop == 0xFFFF) {   // the two that left last above the coming ones
    UInt16 next = 0;
    while (next < board.n && board.d[next].leaves + 30 < now()) next++;
    boardShown = next > 2 ? next - 2 : 0;
  } else boardShown = boardTop < board.n ? boardTop : 0;
  for (i = boardShown; i < board.n && i < boardShown + boardPer; i++, y += 40) {
    Dep *d = &board.d[i];
    Boolean gone = d->leaves + 30 < now();
    RGBColorType gray = { 0, 0x90, 0x90, 0x90 }, oldf, oldt;
    rowTap(B_ROW + i - boardShown, y, 40);   // the id counts from the top row shown
    if (gone) { WinSetForeColorRGB(&gray, &oldf); WinSetTextColorRGB(&gray, &oldt); }
    hhmm(d->leaves, t);
    kText(t, 8, y + 8, largeBoldFont, false);
    kFrame(86, y + 6, 62, 28, 2);
    trunc(d->line, 91, y + 9, 54, kTextW(d->line, boldFont) > 54 ? stdFont : boldFont);   // "ICE1652" in the lighter face
    trunc(d->to, 156, y + 9, W - 204, stdFont);
    s[0] = 0;
    if (d->flag == 'C') StrCopy(s, "X");
    else if (d->delay > 0) StrPrintF(s, "+%d", d->delay);
    kText(s, W - 8 - kTextW(s, boldFont), y + 9, boldFont, false);
    if (gone) { WinSetForeColorRGB(&oldf, NULL); WinSetTextColorRGB(&oldt, NULL); }
    rule(y + 39);
  }
  if (!board.n) kTextC(busy() ? "asking..." : "Nothing known", W / 2, 140, boldFont);
  footer(board.live, board.fetched);
  if (board.n > boardPer) {
    StrPrintF(s, "%u-%u of %u", boardShown + 1, i, board.n);
    kText(s, W - 8 - kTextW(s, stdFont), H - 66, stdFont, false);
  }
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  button(B_REFRESH, "Refresh", 108, H - 40, 100, 34);
  if (board.live) button(B_LIVE, "Live map", W - 108, H - 40, 100, 34);
}

// every stop of the service tapped on the board, with when it is there; the stops already passed are lighter
static void drawRoute(void) {
  Coord y = KTITLE + 34, last = H - 46;
  UInt16 i, per, shown = 0, at = 0;
  UInt32 t = now();
  char s[48], tm[8];
  kTitle("Route", NULL);
  kFrame(8, KTITLE + 5, 62, 28, 2);
  trunc(routeLine, 13, KTITLE + 8, 54, boldFont);
  for (i = 0; i < board.n; i++) if (board.d[i].leaves == routeLeaves && !StrCompare(board.d[i].line, routeLine)) { trunc(board.d[i].to, 80, KTITLE + 8, W - 88, boldFont); break; }
  rule(KTITLE + 31);
  if (!nstops) {
    kTextC(busy() ? "asking..." : "No route known for this one", W / 2, 150, boldFont);
    if (!busy()) kTextC("Only live boards know the stops.", W / 2, 174, stdFont);
  }
  per = (last - y) / 34;
  if (!per) per = 1;
  for (i = 0; i < nstops; i++) if (stops[i].dep == routeLeaves) { at = i; break; }   // the stop of the board you came from
  if (routeTop == 0xFFFF) routeTop = at > 0 ? at - 1 : 0;
  if (routeTop >= nstops) routeTop = nstops ? nstops - 1 : 0;
  for (i = routeTop; i < nstops && shown < per; i++, shown++, y += 34) {
    Stop *p = &stops[i];
    UInt32 when = p->arr ? p->arr : p->dep;
    Boolean passed = when && when + 60 < t;
    hhmm(when, tm);
    if (i == at && nstops > 1) kFrame(3, y + 1, W - 6, 31, 2);
    kText(tm, 8, y + 6, passed ? stdFont : boldFont, false);
    s[0] = 0;
    if (p->flag == 'C') StrCopy(s, "X");
    else if (p->delay > 0) StrPrintF(s, "+%d", p->delay);
    { Coord rw = 0;
      if (p->track[0]) { char tr[16]; StrPrintF(tr, "Pl. %s", p->track); rw = kTextW(tr, stdFont) + 6; kText(tr, W - 8 - rw, y + 6, stdFont, false); }
      if (s[0]) { Coord w = kTextW(s, boldFont) + 6; kText(s, W - 8 - rw - w, y + 6, boldFont, false); rw += w; }
      trunc(p->name, 68, y + 6, W - 80 - rw, passed ? stdFont : boldFont); }
    rule(y + 33);
  }
  if (routeNote) kTextC(routeNote, W / 2, H - 36, stdFont);
  if (nstops > per) {
    StrPrintF(s, "%u-%u of %u", routeTop + 1, routeTop + shown, nstops);
    if (!routeNote) kTextC(s, W / 2, H - 36, stdFont);
    if (routeTop) button(B_EARLIER, "Up", 108, H - 40, 70, 34);
    if (routeTop + shown < nstops) button(B_LATER, "More", W - 78, H - 40, 70, 34);
  }
  button(B_BACK, "Back", 8, H - 40, 92, 34);
}

// all your places with their labels (also: where are you?); in Places a label at the top narrows the list
static UInt16 plTop, plPer, plCount;   // the places list, a page at a time
static void drawPlaces(Boolean pickHere) {
  UInt16 i, k, m, ord[MAXFAV];
  Coord x = 8, y = KTITLE + 4, h = 40, last = H - 46;
  Int16 at = here();
  char s[64], *c;
  if (pickHere) {
    kTitle("Where?", "you are at");
    rowTap(B_AUTO, y, 32); kText("Automatic (home)", 10, y + 6, boldFont, false); if (!hereKey[0]) ring(W - 20, y + 15); rule(y + 31); y += 32;
  } else {
    hereTitle("Places");
    collectLabels("");
    chip(B_FILTER, "All", !filter[0], &x, &y);
    for (k = 0; k < nlabels; k++) if (mainOf(labels[k]) >= 0) chip(B_FILTER + 1 + k, labels[k], !StrCompare(filter, labels[k]), &x, &y);
    y += 38;
  }
  m = inOrder(ord);
  if (!pickHere && filter[0]) { UInt16 n = 0; for (k = 0; k < m; k++) if (hasLabel(fav[ord[k]].cat, filter)) ord[n++] = ord[k]; m = n; }
  plCount = m;
  if (!pickHere && nfav >= MAXFAV) last = H - 68;   // a line that says the list is full
  plPer = (last - y) / h;
  if (m > plPer) plPer = (last - 38 - y) / h;   // a line for turning the pages
  if (!plPer) plPer = 1;
  if (plTop >= m) plTop = 0;
  for (k = plTop; k < m && k < plTop + plPer; k++) {
    i = ord[k];
    rowTap(B_ROW + i, y, h);
    StrNCopy(s, fav[i].cat, sizeof(s) - 1); s[sizeof(s) - 1] = 0;
    for (c = s; *c; c++) if (*c == ',') *c = ' ';
    trunc(name(&fav[i]), 10, y + 1, W - 44, boldFont);
    { UInt16 j; for (j = 0; j < nsug; j++) if (sug[j].place == (Int16)i) { char w[32]; whenText(&sug[j], w);
        if (StrLen(s) + StrLen(w) + 4 < sizeof(s)) { if (s[0]) StrCat(s, "  \xB7  "); StrCat(s, w); } break; } }
    trunc(s[0] ? s : fav[i].stop, 10, y + 20, W - 44, stdFont);
    if ((Int16)i == at && (!pickHere || hereKey[0])) ring(W - 20, y + 18);
    rule(y + h - 1);
    y += h;
  }
  if (!nfav) kTextC("No places yet: tap Add", W / 2, 120, boldFont);
  if (m > plPer) {
    StrPrintF(s, "%u-%u of %u", plTop + 1, k, m);
    kText(s, 10, last - 30, stdFont, false);
    button(B_PLPREV, "<", W - 108, last - 34, 46, 32);
    button(B_PLNEXT, ">", W - 56, last - 34, 46, 32);
  }
  if (!pickHere && nfav >= MAXFAV) { StrPrintF(s, "%u of %u places. Remove one to add another.", nfav, (UInt16)MAXFAV); trunc(s, 10, H - 62, W - 20, stdFont); }
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  if (!pickHere) {
    button(B_ADD, "Add", 108, H - 40, 76, 34);
    button(B_VISITED, "Visited", 190, H - 40, 100, 34);
    button(B_OFFLINE, "Save offline", W - 158, H - 40, 150, 34);
  }
}

static void drawLabels(void) {
  Coord x = 8, y = KTITLE + 46;
  UInt16 k;
  kTitle("Labels", NULL);
  trunc("Tap all that fit. Home and Work", 10, KTITLE + 2, W - 20, stdFont);
  trunc("are used for automatic choices.", 10, KTITLE + 22, W - 20, stdFont);
  collectLabels(editLabels);
  for (k = 0; k < nlabels; k++) chip(B_LABEL + k, labels[k], hasLabel(editLabels, labels[k]), &x, &y);
  chip(B_NEW, "New...", false, &x, &y);
  if (addN && addN <= nfound) {   // what is being saved: after an address, the stop that was picked for it
    char t[48], *tab = StrChr(found[addN - 1], '\t'), *end;
    if (tab) {
      StrNCopy(t, tab + 1, sizeof(t) - 1); t[sizeof(t) - 1] = 0;
      if ((end = StrChr(t, '\t')) != NULL) *end = 0;
      kText("Saving this stop:", 10, H - 100, stdFont, false);
      trunc(t, 10, H - 80, W - 20, boldFont);
    }
  }
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  button(B_SAVE, "Save", W - 100, H - 40, 92, 34);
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
// a place you have been to: the same square as a favourite, but in gray
static void visDot(const Proj *p, float lon, float lat, Coord d) {
  RGBColorType gray = { 0, 0x80, 0x80, 0x80 }, old;
  Int32 x, y;
  project(p, lon, lat, &x, &y);
  WinSetForeColorRGB(&gray, &old); kBar(x - d / 2, y - d / 2, d, d); WinSetForeColorRGB(&old, NULL);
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
// under the chips, while nothing is picked: the favourites in black on a small map, visited places in gray; a tap on it opens the big map
static void miniMap(Coord y, Coord last) {
  Proj p;
  float a = 180, b = -180, c = 90, d = -90, latSpan, lonSpan, shrink, k;
  UInt16 i, n = 0;
  Coord w = W - 16, zh;
  kTextC("Tap where you want to go.", W / 2, y + 2, stdFont);
  y += 28; zh = last - y - 4;
  for (i = 0; i < nfav; i++) if (fav[i].placed) {
    if (fav[i].lon < a) a = fav[i].lon; if (fav[i].lon > b) b = fav[i].lon;
    if (fav[i].lat < c) c = fav[i].lat; if (fav[i].lat > d) d = fav[i].lat;
    n++;
  }
  if (!n || zh < 80) return;
  latSpan = (d - c) * 1.5f; lonSpan = (b - a) * 1.5f;
  if (latSpan < 7) latSpan = 7;
  if (lonSpan < 9) lonSpan = 9;
  shrink = cosDeg((c + d) / 2);
  if (shrink < 0.3f) shrink = 0.3f;
  k = w / (lonSpan * shrink);
  if (zh / latSpan < k) k = zh / latSpan;
  panel(&p, 8, y, w, zh);
  p.kx = k * shrink; p.ky = k;
  p.lon = (a + b) / 2 - w / p.kx / 2;
  p.lat = (c + d) / 2 + zh / p.ky / 2;
  WinSetClip(&p.r);
  if (a > -25 && b < 45 && c > 30 && d < 72) { outline(&p, mapBorder, true); outline(&p, mapCoast, false); }
  else outline(&p, mapWorld, false);
  for (i = 0; i < nvis; i++) visDot(&p, vis[i].lon, vis[i].lat, 8);   // within the favourites' area
  for (i = 0; i < nfav; i++) if (fav[i].placed) mark(&p, i);
  WinResetClip();
  kAdd(B_MAP, "", 8, y, w, zh);
}
static void drawMap(void) {
  Proj world, near_;
  float a = 180, b = -180, c = 90, d = -90, lonSpan, latSpan, shrink, k;
  Coord y = KTITLE + 6, w = W - 16, wh = (Coord)(w * 136L / 360), zh;
  UInt16 i, n = 0;
  hereTitle(NULL);
  for (i = 0; i < nfav; i++) if (fav[i].placed) {
    if (fav[i].lon < a) a = fav[i].lon; if (fav[i].lon > b) b = fav[i].lon;
    if (fav[i].lat < c) c = fav[i].lat; if (fav[i].lat > d) d = fav[i].lat;
    n++;
  }
  for (i = 0; i < nvis; i++) {   // the places you have been to count for the area too
    if (vis[i].lon < a) a = vis[i].lon; if (vis[i].lon > b) b = vis[i].lon;
    if (vis[i].lat < c) c = vis[i].lat; if (vis[i].lat > d) d = vis[i].lat;
  }
  panel(&world, 8, y, w, wh);
  world.lon = -180; world.lat = 80; world.kx = w / 360.0f; world.ky = wh / 136.0f;
  WinSetClip(&world.r);
  outline(&world, mapWorld, false);
  for (i = 0; i < nvis; i++) visDot(&world, vis[i].lon, vis[i].lat, 5);
  for (i = 0; i < nfav; i++) if (fav[i].placed) { Int32 px, py; project(&world, fav[i].lon, fav[i].lat, &px, &py); kBar(px - 2, py - 2, 5, 5); }
  WinResetClip();
  y += wh + 8;
  zh = H - 68 - y;
  if ((n || nvis) && zh > 60) {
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
    for (i = 0; i < nvis; i++) visDot(&near_, vis[i].lon, vis[i].lat, 9);
    for (i = 0; i < nfav; i++) if (fav[i].placed) mark(&near_, i);
    names(&near_);
    WinResetClip();
  }
  if (!n && !nvis) kTextC(busy() ? "asking..." : "No places with a position yet", W / 2, y + 40, boldFont);
  { Coord fy = H - 64; ring(16, fy + 8); kText("here", 28, fy, stdFont, false);
    kFrame(74, fy + 1, 14, 14, 3); kText("in your calendar", 94, fy, stdFont, false);
    { RGBColorType gray = { 0, 0x80, 0x80, 0x80 }, old; WinSetForeColorRGB(&gray, &old); kBar(234, fy + 4, 9, 9); WinSetForeColorRGB(&old, NULL); }
    kText("visited", 248, fy, stdFont, false); }
  button(B_BACK, "Back", 8, H - 40, 60, 34);
  if (n) button(B_LIVE, "Live", 74, H - 40, 66, 34);   // what moves around the place you are at
  button(B_PLACES, "Places", W - 100, H - 40, 92, 34);
}

// Visited: everything you have been to or looked at, newest first. Tap a row, then Favourite (the usual way to keep a stop, with labels) or Remove.
static void drawVisited(void) {
  UInt16 per = (H - 46 - (KTITLE + 6)) / 46, i;
  Coord y = KTITLE + 4;
  char s[48], a[16], b[16];
  kTitle("Visited", NULL);
  if (!nvis) {
    kTextC("Nothing yet.", W / 2, 110, boldFont);
    kTextC("Add a place, or put a file import.txt", W / 2, 140, stdFont);
    kTextC("(lat,lon,name per line) in PALM/Departures.", W / 2, 160, stdFont);
  }
  for (i = 0; i < per && visTop + i < nvis; i++, y += 46) {
    UInt16 k = nvis - 1 - (visTop + i);
    rowTap(B_VROW + i, y, 46);
    if ((Int16)k == visSel) kFrame(4, y + 1, W - 8, 43, 2);
    trunc(vis[k].name[0] ? vis[k].name : "(no name)", 12, y + 4, W - 24, boldFont);
    fmtDeg(vis[k].lat, a); fmtDeg(vis[k].lon, b);
    StrPrintF(s, "%s, %s", a, b);
    trunc(s, 12, y + 25, W - 24, stdFont);
    rule(y + 45);
  }
  button(B_BACK, "Back", 8, H - 40, 76, 34);
  button(B_VADD, "Add", 90, H - 40, 66, 34);
  if (visSel >= 0) { button(B_VFAV, "Favourite", 162, H - 40, 114, 34); button(B_VDEL, "Remove", 282, H - 40, 94, 34); }
  if (nvis > per) {
    if (visTop) button(B_VPREV, "<", W - 100, H - 40, 44, 34);
    if (visTop + per < nvis) button(B_VNEXT, ">", W - 50, H - 40, 44, 34);
  }
}

#include "net.h"

// the vehicles moving around the place, on the offline map when a pack covers it, else on a plain sheet with the place in the middle
static Boolean liveInPack(double la, double lo) {
  Int32 x, y;
  toMap(la, lo, &x, &y);
  return x >= 0 && y >= 0 && x <= (Int32)mapNx[0] * mapT[0] * 10 && y <= (Int32)mapNy[0] * mapT[0] * 10;
}
static Boolean liveMapEnter(void) { liveEnter(); return mapHave; }   // for mapFetchPoll
static void liveEnter(void) {   // the pack that holds the place, if there is one
  UInt16 i;
  float la, lo;
  mapFind();
  mapHave = false;
  if (!liveCentre(&la, &lo)) return;
  for (i = 0; i < npacks; i++) {
    if (!mapLoad(packs[i])) continue;
    if (liveInPack(la, lo)) return;
  }
  mapHave = false;
}
static void vehMark(Coord x, Coord y, Veh *v) {   // the line in a box: black when its position is live, a frame when it is the timetable's
  char s[8];
  Coord w;
  vsx[v - veh] = x; vsy[v - veh] = y;
  StrCopy(s, v->line[0] ? v->line : "?");
  w = kTextW(s, boldFont) + 10;
  if ((vsel >= 0 && v == &veh[vsel]) || v->mine) { Coord r = w / 2 + 16; kFrame(x - r, y - r, 2 * r, 2 * r, 2); }
  carriage(x, y, w, 21, v->ux, v->uy, v->flag == 'L', s, boldFont);
}
static const char *kindName(char k) {
  switch (k) { case 'T': return "tram"; case 'U': return "underground"; case 'B': return "bus"; case 'S': return "suburban train"; case 'R': return "regional train"; case 'F': return "fast train"; case 'C': return "coach"; case 'W': return "boat"; }
  return "vehicle";
}
static void refreshScreen(Boolean always);
static void selectVeh(Coord x, Coord y) {   // a tap on the map: the nearest vehicle within a finger's width opens its card, else the card closes
  Int16 i, best = -1; Int32 bd = 40L * 40L;
  for (i = 0; i < (Int16)nveh; i++) {
    Int32 dx = x - vsx[i], dy = y - vsy[i], d = dx * dx + dy * dy;
    if (d < bd) { bd = d; best = i; }
  }
  if (best == vsel) best = -1;
  vsel = best;
  refreshScreen(true);
}
static void drawVehCard(void) {   // what the answer knows about the vehicle: the line, how fast on this stretch, how late, where to
  const Veh *v = &veh[vsel];
  char t[96], hm[8];
  Coord y = mB - 104;
  kFill(mL, y - 2, mR - mL, 106, true); kFill(mL, y, mR - mL, 104, false);
  StrPrintF(t, "%s  %s", v->line[0] ? v->line : "?", kindName(v->kind));
  kText(t, 10, y + 4, boldFont, false);
  if (v->kmh > 0) StrPrintF(t, "about %d km/h on this stretch", v->kmh); else StrCopy(t, "speed not known");
  if (v->flag == 'L') {
    if (v->late > 0) StrPrintF(t + StrLen(t), ", %d min late", v->late);
    else if (v->late < 0) StrPrintF(t + StrLen(t), ", %d min early", -v->late);
    else StrCat(t, ", on time");
  } else StrCat(t, " (timetable)");
  trunc(t, 10, y + 28, W - 20, stdFont);
  hhmm(v->arr, hm);
  StrPrintF(t, "next stop %s, %s", v->to, hm);
  trunc(t, 10, y + 52, W - 20, stdFont);
  hhmm(v->dep, hm);
  StrPrintF(t, "from %s, %s", v->from, hm);
  trunc(t, 10, y + 76, W - 20, stdFont);
}
static void drawLive(void) {
  char t[48], hm[8];
  Coord top = KTITLE + 2, bottom = H - 70;
  UInt16 i;
  Fav *f;
  RectangleType clip, old;
  if (sel >= nfav) return;
  if (follow && nstops && (!fknown || fpart)) {   // the stops come first (little data), the map when the vehicles are there
    routeNote = !StrNCompare(statusText, "offline", 7) ? "No connection" : "Map next...";
    drawRoute(); routeNote = NULL;
    return;
  }
  f = &fav[sel];
  float la = 0, lo = 0;
  Boolean have = liveCentre(&la, &lo), found = false;
  for (i = 0; i < nveh; i++) if (veh[i].mine) found = true;
  Boolean tabbed = liveFrom == V_MAP && !follow;
  if (tabbed) { Coord tw = tabs(true); trunc(name(f), tw + 8, 9, W - tw - 16, boldFont); }
  else {
    kTitle(follow ? routeLine : "Live", NULL);
    trunc(follow ? "" : name(f), 80, 9, W - 88, boldFont);
  }
  if (follow) for (i = 0; i < board.n; i++) if (board.d[i].leaves == routeLeaves && !StrCompare(board.d[i].line, routeLine)) { trunc(board.d[i].to, 80, 9, W - 88, boldFont); break; }
  mL = 0; mT = top; mR = W; mB = bottom;
  WinGetClip(&old);
  RctSetRectangle(&clip, mL, mT, mR - mL, mB - mT);
  for (i = 0; i < MAXVEH; i++) vsx[i] = vsy[i] = -1000;   // only what is drawn now can be tapped
  if (have && mapHave) {
    Int32 cx, cy;
    toMap(la - liveOy / 111200.0f, lo + liveOx / (111200.0f * cosDeg(la)), &cx, &cy);
    mapCx = cx; mapCy = cy; mapLvl = (UInt8)liveLvl;
    mapBegin();
    mapControlsAvoid(vsel >= 0 ? mB - 112 : mB - 44);
    mapAvoid(W - 150, mB - 28, 150, 28);
    mapAvoid(0, mT, W, 28);
    WinSetClip(&clip);
    mapDrawTiles();
    for (i = nveh; i-- > 0;) { Int32 x, y; toMap(veh[i].lat, veh[i].lon, &x, &y); vehMark(mapSX(x), mapSY(y), &veh[i]); }
    if (!found) { Int32 px, py; toMap(la, lo, &px, &py); ring(mapSX(px), mapSY(py)); }
  } else if (have) {
    static const float km[3] = { 1.2f, 2.5f, 5.0f };
    float pxKm = (W / 2) / km[liveLvl], c = cosDeg(la);
    Coord cx = W / 2, cy = (mT + mB) / 2;
    WinSetClip(&clip);
    kFill(mL, mT, mR - mL, mB - mT, false);
    for (i = nveh; i-- > 0;) {
      Coord x = cx + (Coord)(((veh[i].lon - lo) * 111.2f * c - liveOx / 1000) * pxKm), y = cy - (Coord)(((veh[i].lat - la) * 111.2f + liveOy / 1000) * pxKm);
      if (x < 12 || x > W - 12 || y < mT + 30 || y > mB - 12) continue;
      vehMark(x, y, &veh[i]);
    }
    if (!found) ring(cx - (Coord)(liveOx / 1000 * pxKm), cy - (Coord)(liveOy / 1000 * pxKm));
    StrPrintF(t, "%s km across", liveLvl == 0 ? "2.4" : liveLvl == 1 ? "5" : "10");
    kText(t, W - 8 - kTextW(t, stdFont), mB - 18, stdFont, false);
  }
  // the line on top
  hhmm(liveFetched, hm);
  if (follow && !have) StrCopy(t, !StrNCompare(statusText, "error: ", 7) ? statusText + 7 : !StrNCompare(statusText, "offline", 7) ? "No connection" : "looking for it...");
  else if (!follow && !f->placed) StrCopy(t, "This place has no position yet.");
  else if (mapMsg[0]) StrCopy(t, mapMsg);
  else if (follow && fstate == 'W') StrCopy(t, "Not under way yet: at its first stop");
  else if (follow && fstate == 'E') StrCopy(t, "It has arrived");
  else if (follow && liveFetched) StrPrintF(t, found ? "Following, live %s" : "Where the timetable puts it, %s", hm);
  else if (busy() && !nveh) StrCopy(t, "asking...");
  else if (!liveFetched) StrCopy(t, !StrNCompare(statusText, "offline", 7) ? "No connection" : "No answer yet");
  else if (!nveh) StrPrintF(t, "Nothing moving here, %s", hm);
  else StrPrintF(t, "%u moving, live %s", nveh, hm);
  kFill(mL, mT, mR - mL, 26, false); kFill(mL, mT + 26, mR - mL, 2, true);
  trunc(t, 8, mT + 3, W - 16, stdFont);
  if (vsel >= (Int16)nveh) vsel = -1;
  if (vsel >= 0) drawVehCard();
  if (have && mapHave && vsel < 0) scaleBar(H - 68);
  WinSetClip(&old);
  button(B_BACK, "Back", 8, H - 40, tabbed ? 60 : 92, 34);
  if (tabbed) { KButton *b = kAdd(B_LIVE, "Live", 74, H - 40, 66, 34); b->inv = true; kDrawButton(b, boldFont); }
  { Coord zb = vsel >= 0 ? mB - 112 : mB - 44;   // zoom: stacked at the map's bottom right, above the card when one is open
    mapPanButtons(B_PAN, have && !mapHave && !mapWait && vsel < 0 ? mB - (follow ? 50 : 30) : zb, !have, true);   // above the map offer
    mapZoomButtons(B_ZIN, B_ZOUT, zb, liveLvl == 0, liveLvl == 2);
    if (follow) { kFill(W - 76, zb - 140, 72, 40, false); button(B_STOPS, "Stops", W - 72, zb - 138, 64, 36); } }
  button(B_REFRESH, "Refresh", W - 108, H - 40, 100, 34);
  if (have && !mapHave && !mapWait && vsel < 0) {   // the map is an offer: what it costs, and that it is not needed
    Coord by = mB - (follow ? 50 : 30);
    kFill(4, by, W - 92, mB - by - 2, false); kFrame(4, by, W - 92, mB - by - 2, 1);
    trunc("No map here yet: a few hundred KB.", 10, by + 4, W - 104, stdFont);
    if (follow) trunc("The stops work without it.", 10, by + 24, W - 104, stdFont);
  }
  if (have && !mapHave && !mapWait) button(B_GETMAP, "Get map", tabbed ? 146 : 106, H - 40, W - 112 - (tabbed ? 146 : 106), 34);   // no pack covers the place: fetch it, once, and keep it
}

static void drawPlace(void) {
  Fav *f;
  if (sel >= nfav) return;
  f = &fav[sel];
  kTitle("Place", NULL);
  trunc(name(f), 10, KTITLE + 8, W - 20, largeBoldFont);
  trunc(f->stop, 10, KTITLE + 36, W - 20, stdFont);
  button(B_FROMHERE, "From here to there", 40, 104, W - 80, 36);
  button(B_DEPS, "Departure board", 40, 148, W - 80, 36);
  button(B_IAMHERE, "I am here", 40, 192, W - 80, 36);
  button(B_MAIN, "Make it the main one", 40, 236, W - 80, 36);
  button(B_LABELS, "Labels...", 40, 280, W - 80, 36);
  button(B_NICK, "Nickname...", 40, 324, (W - 88) / 2, 36);
  button(B_REMOVE, "Remove", 48 + (W - 88) / 2, 324, (W - 88) / 2, 36);
  button(B_BACK, "Back", 8, H - 40, 92, 34);
}

static void drawFound(void) {
  UInt16 i;
  Coord y = KTITLE + 4;
  kTitle("Found", going ? "go to" : "add");
  if (busy()) kTextC("searching...", W / 2, 120, boldFont);
  else {
    for (i = 0; i < nfound; i++, y += 46) {
      char t[48], *tab = StrChr(found[i], '\t'), *end;
      if (!tab) continue;
      StrNCopy(t, tab + 1, sizeof(t) - 1); t[sizeof(t) - 1] = 0;
      if ((end = StrChr(t, '\t')) != NULL) *end = 0;
      rowTap(B_ROW + i, y, 46);
      trunc(t, 10, y + 4, W - 20, boldFont);
      kText(found[i][0] != '@' ? "stop" : going ? "address" : "address: save its nearest stop", 10, y + 23, stdFont, false);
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
    case V_BOARD: drawBoard(); break;
    case V_PLACES: drawPlaces(false); break;
    case V_HERE: drawPlaces(true); break;
    case V_MAP: drawMap(); break;
    case V_PLACE: drawPlace(); break;
    case V_LABELS: drawLabels(); break;
    case V_FOUND: drawFound(); break;
    case V_LEGS: drawLegs(); break;
    case V_ROUTE: drawRoute(); break;
    case V_LIVE: drawLive(); break;
    case V_NET: drawNet(); break;
    case V_VIS: drawVisited(); break;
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
  // an address to keep: its stops have come, nearest first; take that one and ask for its labels
  if (nearest && view == V_FOUND && !busy() && !(nfound && found[0][0] == '@')) {
    nearest = false;
    if (nfound) { addN = 1; editLabels[0] = 0; view = V_LABELS; always = true; }
  }
  minute = view == V_MAP || view == V_LIVE || view == V_NET ? 0 : now() / 60; b = busy();
  h = hash(&minute, 4, h); h = hash(&b, sizeof(b), h); h = hash(&view, 2, h);
  h = hash(&nfav, 2, h); h = hash(favText, sizeof(favText), h); h = hash(foundText, sizeof(foundText), h);
  h = hash(statusText, StrLen(statusText), h); h = hash(hereKey, StrLen(hereKey), h);
  h = hash(&pick, sizeof(pick), h); h = hash(&pickN, sizeof(pickN), h); h = hash(goLine, StrLen(goLine), h); h = hash(editLabels, StrLen(editLabels), h); h = hash(filter, StrLen(filter), h); h = hash(sug, sizeof(sug), h);
  h = hash(&plTop, 2, h); h = hash(&nvis, 2, h); h = hash(&visSel, 2, h); h = hash(&visTop, 2, h); h = hash(&boardTop, 2, h); h = hash(&flat, 4, h); h = hash(&flon, 4, h); h = hash(&fstate, 1, h); h = hash(&trip, sizeof(trip), h); h = hash(&board, sizeof(board), h); h = hash(stops, sizeof(stops), h); h = hash(&routeTop, 2, h); h = hash(veh, sizeof(veh), h); h = hash(&nveh, 2, h); h = hash(&liveLvl, 2, h); h = hash(&vsel, 2, h); h = hash(&netSum, 4, h); h = hash(&netCarSum, 4, h); h = hash(&netPick, 1, h); h = hash(netDestName, sizeof(netDestName), h); h = hash(&netLive, 1, h); h = hash(&netLvl, 1, h); h = hash(&netSel, 2, h); h = hash(&netCx, 4, h); h = hash(&netCy, 4, h);
  if (always || h != shownHash) { shownHash = h; draw(); }
}

// fresh data for what is on the screen: only what was tapped
static void ask(void) {
  char s[40];
  if (view == V_BOARD && sel < nfav) requestN("board", sel + 1);
  else if (view == V_LIVE && sel < nfav && follow) { char r[48]; StrPrintF(r, "follow %u %lu %s", sel + 1, routeLeaves, routeLine); request(r); }
  else if (view == V_LIVE && sel < nfav) requestN("live", sel + 1);
  else if (view == V_NET && sel < nfav) { char path[48]; netPath(path); if (!exists(path)) requestN("net", sel + 1); else if (netLive) requestN("netlive", sel + 1); }   // kept: Reload fetches it again
  else if (view == V_MAIN) {
    if (pick == P_FAV && pickN < nfav) requestN("trip", pickN + 1);
    else if (pick == P_SUG && pickN < nsug && sug[pickN].place >= 0) {
      StrPrintF(s, "trip %u %lu", sug[pickN].place + 1, sug[pickN].when);
      request(s);
    } else if (pick == P_GO) request("again");
  }
  asked = now();
}
static void show(UInt16 v) { if (v == V_BOARD) boardTop = 0xFFFF; if (v == V_LIVE) liveOx = liveOy = 0; view = v; load(); ask(); refreshScreen(true); }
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

static void search(const char *text, Boolean toGo) {
  char line[96];
  nearest = false;
  VFSFileDelete(vol, BASE "/found");
  StrPrintF(line, "find %s", text);
  request(line);
  going = toGo;
  back = V_MAIN;
  open(V_FOUND);
}

static void livePan(Coord dx, Coord dy) {   // screen pixels to metres at the level shown
  static const float km[3] = { 1.2f, 2.5f, 5.0f };
  float m = mapHave ? (float)mapT[liveLvl] / 256.0f : 1000.0f * km[liveLvl] / (W / 2);
  liveOx += dx * m; liveOy += dy * m;
}
// the place the map is about: the one you are at, else the last one looked at, else the first with a position
static Boolean mapPlace(void) {
  Int16 h = here(); UInt16 i;
  if (h >= 0 && fav[h].placed) sel = h;
  else if (sel >= nfav || !fav[sel].placed) for (i = 0; i < nfav; i++) if (fav[i].placed) { sel = i; break; }
  return sel < nfav && fav[sel].placed;
}
static void mapTab(void) { netLive = false; visSources(); open(V_MAP); }
static void linesTab(void) {   // without a place that has a position there are no lines: the map says so
  if (!mapPlace()) { mapTab(); return; }
  netSum = 0; netN = netNE = 0; netLive = false; netNV = 0; netPick = false; statusText[0] = 0; show(V_NET);
}
static void tap(Coord x, Coord y) {
  KButton *k = kHit(x, y);
  char text[64], line[96];
  if (!k) {   // on the maps: a drag moves, a tap picks what is under it
    Coord px, py;
    if (view == V_LIVE) {
      if (y >= mT && y < mB && !(vsel >= 0 && y >= mB - 104) && mapDragWait(x, y, &px, &py)) { livePan(x - px, y - py); refreshScreen(true); }
      else selectVeh(x, y);
    } else if (view == V_NET && y > KTITLE && y < H - 46) {
      if (mapDragWait(x, y, &px, &py)) netPan(x - px, y - py); else netTap(x, y);
      refreshScreen(true);
    }
    return;
  }
  if (k->id >= B_PAN && k->id < B_PAN + 5) {
    Coord dx, dy;
    if (k->id == B_PAN + 4) { if (view == V_NET) netCentre(); else liveOx = liveOy = 0; }
    else { mapPanStep(k->id - B_PAN, &dx, &dy); if (view == V_NET) netPan(dx, dy); else livePan(dx, dy); }
    refreshScreen(true);
    return;
  }
  if (k->id == B_CAL) { addToCalendar(); refreshScreen(true); return; }
  if (k->id >= B_VISITED) {   // the Visited list
    UInt16 per = (H - 46 - (KTITLE + 6)) / 46;
    if (k->id >= B_VROW) {
      UInt16 r = visTop + (k->id - B_VROW);
      if (r < nvis) { Int16 row = (Int16)(nvis - 1 - r); visSel = visSel == row ? -1 : row; }
      refreshScreen(true);
      return;
    }
    switch (k->id) {
      case B_VISITED: visSources(); visTop = 0; visSel = -1; open(V_VIS); break;
      case B_VADD: if (askText("Stop or address:", text, sizeof(text))) { visMode = true; search(text, false); } break;
      case B_VFAV:   // the usual way to keep a place: as an address it finds its nearest stop, then the labels
        if (visSel >= 0 && visSel < (Int16)nvis) {
          char f[96], a[16], b[16];
          fmtDeg(vis[visSel].lat, a); fmtDeg(vis[visSel].lon, b);
          StrPrintF(f, "@%s,%s\t%s\t%s,%s\n", a, b, vis[visSel].name[0] ? vis[visSel].name : "Visited", a, b);
          kWriteFile(BASE, BASE "/found", f, StrLen(f));
          going = false; nearest = false; visMode = false; back = V_VIS;
          open(V_FOUND);
        }
        break;
      case B_VDEL:
        if (visSel >= 0 && visSel < (Int16)nvis) { visForget(vis[visSel].lat, vis[visSel].lon); MemMove(&vis[visSel], &vis[visSel + 1], (nvis - visSel - 1) * sizeof(Vis)); nvis--; visSave(); }
        visSel = -1; refreshScreen(true);
        break;
      case B_VPREV: visTop = visTop > per ? visTop - per : 0; refreshScreen(true); break;
      case B_VNEXT: if (visTop + per < nvis) visTop += per; refreshScreen(true); break;
    }
    return;
  }
  if (k->id >= B_CONN) {
    UInt16 i = k->id - B_CONN;
    if (i >= trip.n) return;
    conLeaves = trip.d[i].leaves; conArrives = trip.d[i].arrives;
    loadLegs();
    open(V_LEGS);
    return;
  }
  if (k->id >= B_CHIP && k->id < B_CHIP + MAXFAV) { pick = P_FAV; pickN = k->id - B_CHIP; show(V_MAIN); return; }
  if (k->id >= B_SUG && k->id < B_SUG + MAXSUG) {   // a calendar entry: the way there in time, or find the place first
    UInt16 i = k->id - B_SUG;
    if (i >= nsug) return;
    if (sug[i].place < 0) { goBy = sug[i].when; search(sug[i].word, true); }
    else { pick = P_SUG; pickN = i; show(V_MAIN); }
    return;
  }
  if (k->id >= B_LABEL && k->id < B_FILTER) { toggleLabel(editLabels, sizeof(editLabels), labels[k->id - B_LABEL]); refreshScreen(true); return; }
  if (k->id >= B_FILTER && k->id < B_ROW) {
    plTop = 0;
    if (k->id == B_FILTER) filter[0] = 0; else StrCopy(filter, labels[k->id - B_FILTER - 1]);
    refreshScreen(true);
    return;
  }
  if (k->id >= B_ROW) {
    UInt16 i = k->id - B_ROW;
    if (view == V_BOARD) {   // a departure: on the map, or all its stops
      i += boardShown;
      if (i < board.n) {
        routeLeaves = board.d[i].leaves; StrNCopy(routeLine, board.d[i].line, sizeof(routeLine) - 1); routeLine[sizeof(routeLine) - 1] = 0;
        nstops = 0; routeTop = 0xFFFF;
        if (board.live) {   // a live board: to the map, where it is now ("Stops" there lists its stops)
          follow = true; fknown = fcard = fpart = false; VFSFileDelete(vol, BASE "/route"); liveFrom = V_BOARD; liveLvl = 0;
          MemSet(veh, sizeof(veh), 0); nveh = 0; liveFetched = 0; mapMsg[0] = 0; vsel = -1; mapHave = false; VFSFileDelete(vol, BASE "/live");
          show(V_LIVE); return;
        }
        VFSFileDelete(vol, BASE "/route");
        StrPrintF(line, "route %u %lu %s", sel + 1, routeLeaves, routeLine);
        request(line);
        open(V_ROUTE);
      }
    }
    else if (view == V_PLACES || view == V_MAP) { back = view; sel = i; open(V_PLACE); }
    else if (view == V_HERE) { setHere(i); pick = P_NONE; open(back); }
    else if (view == V_FOUND && i < nfound && visMode) { visFromFound(found[i]); visMode = false; visSel = -1; open(V_VIS); }
    else if (view == V_FOUND && i < nfound && going) {
      visFromFound(found[i]);
      StrPrintF(line, "go %u %lu", i + 1, goBy);
      VFSFileDelete(vol, BASE "/trip_go");
      request(line);
      pick = P_GO;
      open(V_MAIN);
    } else if (view == V_FOUND && i < nfound) {
      visFromFound(found[i]);
      if (found[i][0] == '@') { requestN("near", i + 1); nearest = true; refreshScreen(true); }   // the helper reads "found": leave it
      else { addN = i + 1; editLabels[0] = 0; open(V_LABELS); }
    }
    return;
  }
  switch (k->id) {
    case B_HERE: back = view; open(V_HERE); break;
    case B_EARLIER:
      if (view == V_ROUTE) { UInt16 per = (H - 46 - (KTITLE + 34)) / 34; routeTop = routeTop > per ? routeTop - per : 0; refreshScreen(true); }
      else if (legPage) { legPage--; refreshScreen(true); }
      break;
    case B_LATER:
      if (view == V_ROUTE) { UInt16 per = (H - 46 - (KTITLE + 34)) / 34; if (routeTop + per < nstops) routeTop += per; refreshScreen(true); }
      else if (legPage + 1 < legPages) { legPage++; refreshScreen(true); }
      break;
    case B_AUTO: setHere(-1); pick = P_NONE; open(back); break;
    case B_OTHER:
      if (askText("Where to?", text, sizeof(text))) { goBy = 0; search(text, true); }
      else refreshScreen(true);
      break;
    case B_KEEP: request("keep"); scanned = 0; refreshScreen(true); break;
    case B_PLACES: open(V_PLACES); break;
    case B_MAP: if (view == V_MAP) mapTab(); else linesTab(); break;
    case B_TLINES: if (view != V_NET) linesTab(); break;
    case B_TMAP: if (view == V_NET) mapTab(); break;
    case B_REFRESH: ask(); refreshScreen(true); break;
    case B_OFFLINE: request("offline"); refreshScreen(true); break;
    case B_PLPREV: plTop = plTop >= plPer ? plTop - plPer : 0; refreshScreen(true); break;
    case B_PLNEXT: if (plTop + plPer < plCount) plTop += plPer; refreshScreen(true); break;
    case B_ADD:
      if (nfav >= MAXFAV) { kTitle("Places", "the list is full"); break; }
      if (askText("Stop or address:", text, sizeof(text))) search(text, false);
      else refreshScreen(true);
      back = V_PLACES;
      break;
    case B_LABELS: if (sel < nfav) { addN = 0; StrNCopy(editLabels, fav[sel].cat, sizeof(editLabels) - 1); open(V_LABELS); } break;
    case B_NEW:
      if (askText("New label:", text, 19)) { UInt16 i; for (i = 0; text[i]; i++) if (text[i] == ',' || text[i] == '\t') text[i] = ' '; if (!hasLabel(editLabels, text)) toggleLabel(editLabels, sizeof(editLabels), text); }
      refreshScreen(true);
      break;
    case B_SAVE:
      StrPrintF(line, "%s %u %s", addN ? "add" : "labels", addN ? addN : sel + 1, editLabels);
      request(line);
      filter[0] = 0;
      scanned = 0;
      open(V_PLACES);
      break;
    case B_BACK:
      if (view == V_PLACE || view == V_HERE) { if (back == V_MAIN) show(V_MAIN); else open(back); }
      else if (view == V_LABELS) open(addN ? V_FOUND : V_PLACE);
      else if (view == V_FOUND) { if (visMode || back == V_VIS) { visMode = false; back = V_MAIN; open(V_VIS); } else if (going) show(V_MAIN); else open(V_PLACES); }
      else if (view == V_VIS) open(V_PLACES);
      else if (view == V_BOARD) open(V_PLACE);
      else if (view == V_ROUTE) open(V_BOARD);
      else if (view == V_LIVE) { if (liveFrom == V_MAP && !follow) show(V_MAIN); else open(liveFrom); }
      else if (view == V_NET) show(V_MAIN);
      else show(V_MAIN);
      break;
    case B_FROMHERE: if ((Int16)sel != here()) { pick = P_FAV; pickN = sel; show(V_MAIN); } break;
    case B_DEPS: MemSet(&board, sizeof(board), 0); show(V_BOARD); break;
    case B_LIVE:
      if (view == V_LIVE) { mapTab(); break; }   // the switch on the Map tab: off again
      if (view == V_MAP) { mapPlace(); liveFrom = V_MAP; }
      else liveFrom = V_BOARD;
      follow = false;
      MemSet(veh, sizeof(veh), 0); nveh = 0; liveFetched = 0; mapMsg[0] = 0; vsel = -1; VFSFileDelete(vol, BASE "/live"); liveEnter(); show(V_LIVE); break;
    case B_NET: if (sel < nfav) { requestN("net", sel + 1); refreshScreen(true); } break;
    case B_NLIVE:
      netLive = !netLive; netNV = 0; netPick = false; VFSFileDelete(vol, BASE "/net_live");
      if (netLive) ask();
      refreshScreen(true); break;
    case B_GETMAP: { float la, lo; if (liveCentre(&la, &lo)) { mapAsk(la, lo); refreshScreen(true); } } break;
    case B_STOPS:
      VFSFileDelete(vol, BASE "/route");
      StrPrintF(line, "route %u %lu %s", sel + 1, routeLeaves, routeLine);
      request(line);
      open(V_ROUTE); break;
    case B_ZIN: if (view == V_NET) { if (netLvl < 2) netLvl++; } else if (liveLvl > 0) liveLvl--; refreshScreen(true); break;
    case B_ZOUT: if (view == V_NET) { netOut(); } else if (liveLvl < 2) liveLvl++; refreshScreen(true); break;
    case B_IAMHERE: setHere(sel); pick = P_NONE; open(V_MAIN); break;
    case B_MAIN: requestN("top", sel + 1); pick = P_NONE; open(V_PLACES); break;
    case B_NICK:
      if (sel < nfav && askText("Nickname:", text, 25)) { StrPrintF(line, "nick %u %s", sel + 1, text); request(line); }
      open(V_PLACES);
      break;
    case B_REMOVE:
      if (sel < nfav && kCustomAlert(RemoveAlert, name(&fav[sel]), NULL, NULL) == 0) { requestN("remove", sel + 1); pick = P_NONE; open(V_PLACES); }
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
  { language_t *ul = LanguageInit(langUTF8);   // with the Unicode plug-in other scripts show; the helper follows the flag
    if (ul) { LanguageSelect(ul); kWriteFile(BASE, BASE "/utf8", "1", 1); } else VFSFileDelete(vol, BASE "/utf8"); }
  view = V_MAIN;
  pick = P_NONE;
  filter[0] = 0;
  scanned = 0;
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (busy() || mapWait ? 1 : view == V_LIVE || (view == V_NET && netLive) ? 5 : 10) * SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent) { scanCalendar(); load(); visLoad(); visSources(); ask(); refreshScreen(true); continue; }
    if (e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { refreshScreen(true); continue; }
    if (e.eType == penDownEvent) { lastTap = now(); tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && (view == V_PLACES || view == V_HERE) && (e.data.keyDown.chr == vchrPageDown || e.data.keyDown.chr == vchrPageUp)) {
      if (e.data.keyDown.chr == vchrPageDown) { if (plTop + plPer < plCount) plTop += plPer; } else plTop = plTop >= plPer ? plTop - plPer : 0;
      refreshScreen(true); continue;
    }
    if (e.eType == keyDownEvent && view == V_BOARD && (e.data.keyDown.chr == vchrPageDown || e.data.keyDown.chr == vchrPageUp)) {
      if (e.data.keyDown.chr == vchrPageDown) boardTop = boardShown + boardPer < board.n ? boardShown + boardPer : boardShown;
      else boardTop = boardShown > boardPer ? boardShown - boardPer : 0;
      refreshScreen(true); continue;
    }
    if (e.eType == nilEvent) {
      if (view == V_BOARD && now() - asked >= 120) ask();
      if (mapFetchPoll(view == V_LIVE, liveMapEnter)) refreshScreen(true);
      if (view == V_NET && netLive && now() - asked >= 75 && now() - lastTap < 600) ask();   // as the live map, a little slower: a whole town
      if (view == V_LIVE && now() - asked >= 60 && now() - lastTap < 600) ask();   // once a minute while the map is looked at (in between the vehicles are moved on here); ten minutes after the last tap it stops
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
