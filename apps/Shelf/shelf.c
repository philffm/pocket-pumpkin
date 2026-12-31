// Shelf: more apps for Palm OS on Kindle, from the kindle-palmos repository (store/ on GitHub).
// The network side is shelf.sh (started by run.sh). They talk through files in /PALM/Shelf:
//   request   written here: "index" (fetch the list) or "get <id>" (download an app's files)
//   done      written by shelf.sh when a request is finished; status: "ok ..." or "error ..."
//   index.txt the list: id|Name|Category|KB|files|sha256s|creator|description|changed|needs|news
//             (files and sums: comma lists; news: "0.41: text" entries with ~ between them)
//   dl/       downloaded and checked files; imported here with VFSImportDatabaseFromFile, then deleted
//   installed "id sha" lines: what Shelf installed, to offer updates when the repository has a newer file
// The start page is a board of tiles: highlights, the categories, and what is installed with its updates. A category
// or Installed opens its list; there, apps with an update stand in a box above it. Tapping an app opens its page.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kshf'
#define BASE "/PALM/Shelf"
#define MAXAPPS 96
#define NCAT 6

typedef struct { char id[16], name[24], category[12], kb[8], files[96], shas[336], creator[5], desc[100], changed[12], needs[10], news[260], source[20]; } App;
static App apps[MAXAPPS];
static UInt16 napps, nstore, page;   // nstore: the apps of the store's list; after them, on the Installed tab, the other apps on this Kindle
// the list on screen: heads (Installed, More to get) and apps, paged by height
typedef struct { UInt16 app; UInt8 head; UInt16 n; } Item;   // head 0: an app, 1: Installed, 2: More to get, 3: Matches
static Item items[MAXAPPS + 3];
static UInt16 nitems, pageFirst[MAXAPPS + 4], npages;
static char query[34];
static Boolean typing;   // the search field has the keys and the keyboard is up
#define HEADH 30
static char status[64];
static struct { UInt16 cat; char checked[8]; } prefs;
#define cat prefs.cat
#define checked prefs.checked
static UInt16 vol = 0xffff;
static const char *cats[NCAT] = { "Discover", "Games", "Tools", "Cloud", "Installed", "Community" };   // "Community": community/ in the repository
static Coord listTop, rowH = 64;
static UInt16 upd[MAXAPPS], nupd;      // the apps with an update
static char sysVersion[12];            // from PALM/System/info (shelf.sh writes it)
static App *detail;                    // the app whose page is open
static Boolean allUpd;                 // the page with every update
static Coord boxY, boxH;               // the bar of updates on the list, boxH 0: none
enum { B_UPDALL = 204, B_MORE, B_BACK, B_REMOVE, B_MAIN, B_SYSTEM = 300, B_CAT = 400, B_TILE = 500 };

// ------------------------------------------------------------------ files
static Boolean findVol(void) {
  UInt32 it = vfsIteratorStart;
  return VFSVolumeEnumerate(&vol, &it) == errNone;
}
static char *readAll(const char *path, UInt32 *n) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  if (n) *n = got;
  return p;
}
static void writeText(const char *path, const char *t) {
  FileRef f;
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) == errNone && VFSFileOpen(vol, path, vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, StrLen(t), t, NULL);
    VFSFileClose(f);
  }
}
static Boolean exists(const char *path) {
  FileRef f;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}

// one field of a '|' line into out, returns the rest
static char *field(char *p, char *out, UInt16 max) {
  UInt16 i = 0;
  while (*p && *p != '|' && *p != '\n' && *p != '\r') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '|') p++;
  return p;
}

static void loadIndex(void) {
  char *data, *p;
  UInt32 n;
  napps = 0;
  if ((data = readAll(BASE "/index.txt", &n)) == NULL) return;
  for (p = data; *p && napps < MAXAPPS; ) {
    App *a = &apps[napps];
    if (*p == '#' || *p == '\n' || *p == '\r') { while (*p && *p != '\n') p++; if (*p) p++; continue; }
    p = field(p, a->id, sizeof(a->id)); p = field(p, a->name, sizeof(a->name)); p = field(p, a->category, sizeof(a->category));
    p = field(p, a->kb, sizeof(a->kb)); p = field(p, a->files, sizeof(a->files)); p = field(p, a->shas, sizeof(a->shas));
    p = field(p, a->creator, sizeof(a->creator)); p = field(p, a->desc, sizeof(a->desc));
    a->changed[0] = a->needs[0] = a->news[0] = a->source[0] = 0;
    if (*p && *p != '\n' && *p != '\r') p = field(p, a->changed, sizeof(a->changed));   // newer index: when the files changed
    if (*p && *p != '\n' && *p != '\r') p = field(p, a->needs, sizeof(a->needs));       // the system release it needs
    if (*p && *p != '\n' && *p != '\r') p = field(p, a->news, sizeof(a->news));         // what is new
    if (*p && *p != '\n' && *p != '\r') p = field(p, a->source, sizeof(a->source));   // where it comes from
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (a->id[0] && a->files[0]) napps++;
  }
  MemPtrFree(data);
  nstore = napps;
}

// the Installed tab also lists the apps that are not in the store's list (created, from USB, Palm's own), so any of them can be removed.
// Home, Shelf, System, the launcher, Lock, Preferences, Palm's four PIM apps and the boot app are left out: the Kindle needs them.
static const char *const keep[] = { "Khom", "Kshf", "Ksys", "lnch", "Klck", "psys", "date", "addr", "memo", "todo", "BOOT", "boot", "pref", NULL };
static UInt32 creatorOf(const App *a);
static void addOthers(void) {
  DmSearchStateType st;
  UInt16 card, i;
  LocalID id;
  Boolean first = true;
  napps = nstore;
  while (napps < MAXAPPS && DmGetNextDatabaseByTypeCreator(first, &st, sysFileTApplication, 0, true, &card, &id) == errNone && id) {
    char name[dmDBNameLength], cr[5];
    UInt32 c = 0;
    App *a;
    Boolean skip = false;
    first = false;
    if (DmDatabaseInfo(card, id, name, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &c) != errNone) continue;
    cr[0] = (char)(c >> 24); cr[1] = (char)(c >> 16); cr[2] = (char)(c >> 8); cr[3] = (char)c; cr[4] = 0;
    for (i = 0; keep[i]; i++) if (!StrNCompare(cr, keep[i], 4)) skip = true;
    for (i = 0; !skip && i < napps; i++) if (creatorOf(&apps[i]) == c) skip = true;   // in the store's list, or listed already
    if (skip) continue;
    a = &apps[napps];
    MemSet(a, sizeof(App), 0);
    StrPrintF(a->id, "x%u", napps);
    StrNCopy(a->name, name, sizeof(a->name) - 1);
    StrCopy(a->category, "Installed");
    MemMove(a->creator, cr, 5);
    StrCopy(a->desc, "On this Kindle, not from the store.");
    napps++;
  }
}

static UInt32 creatorOf(const App *a) {
  return ((UInt32)(UInt8)a->creator[0] << 24) | ((UInt32)(UInt8)a->creator[1] << 16) | ((UInt32)(UInt8)a->creator[2] << 8) | (UInt8)a->creator[3];
}
static LocalID installedApp(const App *a) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id = 0;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creatorOf(a), true, &card, &id) != errNone) return 0;
  return id;
}

// a plug-in (Unicode) is a resource database of another type than "appl": it counts as installed too, but has nothing to open
static LocalID installedPlugin(const App *a) {
  DmSearchStateType st;
  UInt16 card, attr;
  LocalID id = 0;
  Boolean first = true;
  while (DmGetNextDatabaseByTypeCreator(first, &st, 0, creatorOf(a), false, &card, &id) == errNone && id) {
    first = false;
    if (DmDatabaseInfo(card, id, NULL, &attr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL) == errNone && (attr & dmHdrAttrResDB)) return id;
  }
  return 0;
}
static LocalID installedAny(const App *a) { LocalID id = installedApp(a); return id ? id : installedPlugin(a); }

// "id sha" lines of what Shelf installed; an app that came with the base package has no line: for it, the
// store's file is newer when it changed (index, Unix time) after the app was put on the Kindle (its database date)
static Boolean installedSha(const App *a, char *sha, UInt16 max) {
  char *data, *p, line[400];
  UInt16 i;
  Boolean found = false;
  sha[0] = 0;
  if ((data = readAll(BASE "/installed", NULL)) == NULL) return false;
  for (p = data; *p && !found; ) {
    for (i = 0; *p && *p != '\n' && i < sizeof(line) - 1; ) line[i++] = *p++;
    line[i] = 0;
    if (*p) p++;
    i = StrLen(a->id);
    if (!StrNCompare(line, a->id, i) && line[i] == ' ') { StrNCopy(sha, line + i + 1, max - 1); sha[max - 1] = 0; found = true; }
  }
  MemPtrFree(data);
  return found;
}
static void rememberSha(const App *a) {
  char *data, *p, *out, line[400];
  UInt32 n = 0, o = 0;
  UInt16 i, k = StrLen(a->id);
  data = readAll(BASE "/installed", &n);
  if ((out = MemPtrNew(n + 420)) == NULL) { if (data) MemPtrFree(data); return; }
  if (data) {
    for (p = data; *p; ) {   // keep the other apps' lines
      for (i = 0; *p && *p != '\n' && i < sizeof(line) - 1; ) line[i++] = *p++;
      line[i] = 0;
      if (*p) p++;
      if (line[0] && !(!StrNCompare(line, a->id, k) && line[k] == ' ')) { StrCopy(out + o, line); o += StrLen(line); out[o++] = '\n'; }
    }
    MemPtrFree(data);
  }
  if (a->shas[0]) { StrPrintF(out + o, "%s %s\n", a->id, a->shas); o += StrLen(out + o); }
  out[o] = 0;
  writeText(BASE "/installed", out);
  MemPtrFree(out);
}

typedef enum { stGet, stOpen, stUpdate } State;
static State stateOf(const App *a) {
  char sha[336];
  if (!installedAny(a)) return stGet;
  if (installedSha(a, sha, sizeof(sha))) return StrCompare(sha, a->shas) ? stUpdate : stOpen;
  if (a->changed[0]) {
    UInt32 mod = 0, changed = (UInt32)StrAToI(a->changed) + 2082844800UL;   // Unix time to Palm time (1904)
    LocalID id = installedAny(a);
    if (id && DmDatabaseInfo(0, id, NULL, NULL, NULL, NULL, &mod, NULL, NULL, NULL, NULL, NULL, NULL) == errNone &&
        changed > mod + 2 * 3600UL) return stUpdate;   // two hours of slack for the time zone
  }
  return stOpen;
}

// ------------------------------------------------------------------ what needs a newer system
static void loadSystem(void) {   // "version 0.43" in PALM/System/info
  char *data = readAll("/PALM/System/info", NULL), *p;
  UInt16 i = 0;
  sysVersion[0] = 0;
  if (!data) return;
  if ((p = StrStr(data, "version ")) != NULL)
    for (p += 8; *p && *p != '\n' && i < sizeof(sysVersion) - 1; ) sysVersion[i++] = *p++;
  sysVersion[i] = 0;
  MemPtrFree(data);
}
static Boolean newerThan(const char *a, const char *b) {   // "0.40" is newer than "0.38.13"
  while (*a || *b) {
    UInt32 x = 0, y = 0;
    while (*a >= '0' && *a <= '9') x = x * 10 + (*a++ - '0');
    while (*b >= '0' && *b <= '9') y = y * 10 + (*b++ - '0');
    if (x != y) return x > y;
    if (*a) a++;
    if (*b) b++;
  }
  return false;
}
static Boolean needsSystem(const App *a) { return a->needs[0] && sysVersion[0] && newerThan(a->needs, sysVersion); }

// what can be installed now comes first, then the newest change
static Boolean comesBefore(const App *a, const App *b) {
  Boolean x = needsSystem(a), y = needsSystem(b);
  return x != y ? y : StrAToI(a->changed) > StrAToI(b->changed);
}
static void findUpdates(void) {
  UInt16 i, j;
  nupd = 0;
  for (i = 0; i < napps; i++) {
    if (stateOf(&apps[i]) != stUpdate) continue;
    for (j = nupd; j > 0 && comesBefore(&apps[i], &apps[upd[j - 1]]); j--) upd[j] = upd[j - 1];
    upd[j] = i;
    nupd++;
  }
}

// ------------------------------------------------------------------ progress on the app's own button
static App *dlApp;              // the app that loads in the background while its page is read (shelf.sh works on it)
static UInt8 dlPhase;           // 0 nothing, 1 loading, 2 loaded: Install is next
static App *busyApp;            // the app being fetched: its button shows a filling circle
static UInt32 fileBytes(const char *file) {   // what has arrived of one file (.part while it loads)
  char path[96];
  FileRef f;
  UInt32 n = 0;
  StrPrintF(path, BASE "/dl/%s.part", file);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) { StrPrintF(path, BASE "/dl/%s", file); if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0; }
  VFSFileSize(f, &n);
  VFSFileClose(f);
  return n;
}
static UInt16 progressOf(const App *a) {   // 0..100 from the bytes on the card and the size in the index
  char file[40];
  const char *p = a->files;
  UInt32 got = 0, total = (UInt32)StrAToI(a->kb) * 1024UL;
  UInt16 i;
  while (*p) {
    for (i = 0; *p && *p != ',' && i < sizeof(file) - 1; ) file[i++] = *p++;
    file[i] = 0;
    if (*p == ',') p++;
    got += fileBytes(file);
  }
  if (!total) return 0;
  return got >= total ? 100 : (UInt16)(got * 100 / total);
}
// a pie from 12 o'clock, clockwise, filled to pct (no trigonometry: a "diamond" angle, monotonic, 0..4)
static Int32 diamond(Int32 x, Int32 y) {
  if (y >= 0) return x >= 0 ? y * 1000 / (x + y) : 1000 - x * 1000 / (-x + y);
  return x < 0 ? 2000 - y * 1000 / (-x - y) : 3000 + x * 1000 / (x - y);
}
static void pie(Coord cx, Coord cy, Coord r, UInt16 pct) {
  Coord dx, dy;
  Int32 limit = (Int32)pct * 4000 / 100;
  for (dy = -r; dy <= r; dy++) for (dx = -r; dx <= r; dx++) {
    Int32 d2 = (Int32)dx * dx + (Int32)dy * dy;
    if (d2 > (Int32)r * r) continue;
    if (d2 >= (Int32)(r - 2) * (r - 2)) { WinDrawPixel(cx + dx, cy + dy); continue; }   // the ring
    if (dx == 0 && dy == 0) continue;
    { Int32 a = (diamond(dx, dy) + 1000) % 4000; if (a < limit) WinDrawPixel(cx + dx, cy + dy); }
  }
}
static void drawBusyButton(UInt16 pct, Boolean installing) {
  KButton *b;
  char t[12];
  RectangleType r;
  Coord cy;
  if (!busyApp || (b = kFind((UInt16)(busyApp - apps))) == NULL) return;
  r = b->r;
  WinEraseRectangle(&r, 0);
  cy = r.topLeft.y + r.extent.y / 2;
  pie(r.topLeft.x + 16, cy, 13, pct);
  if (installing) StrCopy(t, "Install"); else StrPrintF(t, "%u%%", pct);
  kText(t, r.topLeft.x + 34, cy - 9, boldFont, false);
}

// ------------------------------------------------------------------ talking to shelf.sh
static Boolean request(const char *req, const char *what) {
  UInt32 t0 = TimGetSeconds();
  char msg[64];
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/done");
  writeText(BASE "/request", req);
  while (!exists(BASE "/done")) {
    UInt32 s = TimGetSeconds() - t0;
    static UInt32 drawn;
    if (busyApp) drawBusyButton(progressOf(busyApp), false);   // on the app's own button
    else if (drawn != t0) {   // looking at the shelf: in the title, once per request
      drawn = t0;
      StrPrintF(msg, "%s", what);
      { KButton *v = kFind(121);   // left of the category's drop-down, not over it
        Coord end = v ? v->r.topLeft.x - 8 : W - 8, from = kTextW("App Shelf", largeBoldFont) + 2 * KPAD + 4;
        kFill(from, 2, end - from, KTITLE - 8, false);
        kText(msg, end - kTextW(msg, boldFont), 9, boldFont, false); }
    }
    if (s > (busyApp ? 900UL : 45UL)) { StrCopy(status, "No answer from shelf.sh. Is Wi-Fi on?"); return false; }
    if (busyApp) SysTaskDelay(SysTicksPerSecond() / 2);   // an install is seen through
    else if (!kPump()) { status[0] = 0; return false; }   // else the dock and Home work while it waits
  }
  VFSFileDelete(vol, BASE "/done");
  { char *st = readAll(BASE "/status", NULL);
    if (st) { Char *nl = StrChr(st, '\n'); if (nl) *nl = 0; StrNCopy(status, st, sizeof(status) - 1); status[sizeof(status) - 1] = 0; MemPtrFree(st); } }
  if (!StrNCompare(status, "ok", 2)) { status[0] = 0; return true; }   // shown only when something went wrong
  if (!StrNCompare(status, "error: ", 7)) MemMove(status, status + 7, StrLen(status + 7) + 1);
  return false;
}

static void checkNow(void) {
  DateTimeType dt;
  if (dlPhase == 1) { StrCopy(status, "Wait until the app has loaded."); return; }
  if (request("index\n", "checking\x85")) {
    TimSecondsToDateTime(TimGetSeconds(), &dt);
    StrPrintF(checked, "%02u:%02u", dt.hour % 100, dt.minute % 100);
    loadIndex();
    loadSystem();
    detail = NULL;
  }
}

// ------------------------------------------------------------------ left-over database folders
// A database is the folder vfs/app_storage/<Name>_<HEX> (PumpkinOS StoEscapeName: each byte that isn't a letter or
// digit becomes '_', then '_' and two hex digits for every byte). One left behind that Palm OS doesn't know any more
// blocks creating the database again (mkdir: File exists). This app can't see app_storage (VFS is the card), so
// shelf.sh moves such folders aside ("unstale", never deletes); only names DmFindDatabase doesn't find are sent.
static void escName(const char *name, char *out) {   // out: at least 3 * dmDBNameLength + 2
  UInt16 i, j = 0;
  static const char hx[] = "0123456789ABCDEF";
  for (i = 0; name[i] && i < dmDBNameLength - 1; i++) {
    char c = name[i];
    out[j++] = ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) ? c : '_';
  }
  out[j++] = '_';
  for (i = 0; name[i] && i < dmDBNameLength - 1; i++) { out[j++] = hx[((UInt8)name[i]) >> 4]; out[j++] = hx[((UInt8)name[i]) & 15]; }
  out[j] = 0;
}
static Boolean addStale(char *list, UInt16 max, const char *name) {   // to a space-separated list, if Palm OS doesn't know it
  char e[3 * dmDBNameLength + 2];
  if (!name[0] || DmFindDatabase(0, name)) return false;
  escName(name, e);
  if (StrLen(list) + StrLen(e) + 2 >= max) return false;
  if (list[0]) StrCat(list, " ");
  StrCat(list, e);
  return true;
}
static UInt16 unstale(const char *list) {   // how many folders shelf.sh moved aside (status "ok unstale N")
  char req[320], *st;   // "unstale " and a list of at most 300
  UInt16 n = 0;
  if (!list[0] || dlPhase == 1 || StrLen(list) > 300) return 0;   // a "get" is pending: its request must not be overwritten
  StrPrintF(req, "unstale %s\n", list);
  if (!request(req, "Tidying up...")) return 0;   // status says why
  if ((st = readAll(BASE "/status", NULL)) != NULL) {
    if (!StrNCompare(st, "ok unstale ", 11)) n = (UInt16)StrAToI(st + 11);
    MemPtrFree(st);
  }
  return n;
}
static void dbNameOf(const char *path, char *name) {   // the name in a .prc/.pdb header (its first 32 bytes)
  FileRef f;
  UInt32 got = 0;
  name[0] = 0;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, dmDBNameLength, name, &got);
  VFSFileClose(f);
  name[got == dmDBNameLength ? dmDBNameLength - 1 : 0] = 0;
}

static void installFiles(App *a) {   // the files shelf.sh has loaded into dl/ become the app
  char file[40], path[80], name[dmDBNameLength], list[120], *p;
  UInt16 i, n = 0, fails = 0, moved = 0, card;
  LocalID db;
  status[0] = 0;
  for (p = a->files; *p; ) {   // install each file of the app (an app may bring a database of levels)
    for (i = 0; *p && *p != ',' && i < sizeof(file) - 1; ) file[i++] = *p++;
    file[i] = 0;
    if (*p == ',') p++;
    StrPrintF(path, BASE "/dl/%s", file);
    if (VFSImportDatabaseFromFile(vol, path, &card, &db) == errNone) n++;
    else {   // a folder left over from before may be in the way: move it aside, then once more
      UInt16 m;
      dbNameOf(path, name);
      list[0] = 0;
      if (addStale(list, sizeof(list), name) && (m = unstale(list)) > 0 && VFSImportDatabaseFromFile(vol, path, &card, &db) == errNone) { n++; moved += m; }
      else fails++;
    }
    VFSFileDelete(vol, path);
  }
  if (fails) { if (!status[0]) StrPrintF(status, "%s: %u files could not be installed", a->name, fails); }
  else {
    Boolean was = nupd > 0;
    if (moved) StrPrintF(status, "%s installed; old files in stale/", a->name);
    else StrPrintF(status, "%s is installed.", a->name);
    rememberSha(a);
    findUpdates();
    if (was && !nupd && !moved) StrCopy(status, "All apps are up to date.");
  }
}

static void getApp(App *a) {   // all in one go (Update all)
  char req[40], what[48];
  StrPrintF(req, "get %s\n", a->id);
  StrPrintF(what, "Getting %s...", a->name);
  busyApp = a;
  drawBusyButton(0, false);
  if (!request(req, what)) { busyApp = NULL; return; }
  drawBusyButton(100, true);
  busyApp = NULL;
  installFiles(a);
}

// Get / Update on an app opens its page (what is new) and loads it meanwhile; Install is the second tap
static void startLoad(App *a) {
  char req[40];
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/done");
  StrPrintF(req, "get %s\n", a->id);
  writeText(BASE "/request", req);
  dlApp = a; dlPhase = 1;
  StrCopy(status, "Loading. Read what is new, then tap Install.");
}
static Boolean pollLoad(void) {   // true when it has finished (well or not)
  char *st;
  if (dlPhase != 1 || !exists(BASE "/done")) return false;
  VFSFileDelete(vol, BASE "/done");
  st = readAll(BASE "/status", NULL);
  if (st) { Char *nl = StrChr(st, '\n'); if (nl) *nl = 0; }
  if (st && !StrNCompare(st, "ok", 2)) { dlPhase = 2; StrCopy(status, "Loaded. Tap Install."); }
  else {
    StrNCopy(status, st ? st : "error", sizeof(status) - 1); status[sizeof(status) - 1] = 0;
    if (!StrNCompare(status, "error: ", 7)) MemMove(status, status + 7, StrLen(status + 7) + 1);
    dlPhase = 0; dlApp = NULL;
  }
  if (st) MemPtrFree(st);
  return true;
}

// your own Palm files from /mnt/us/palm (shelf.sh copies them to dl/usb and lists them in usb.txt)
static void installUsb(void) {
  char *list, *p, name[48], path[96], done[60];
  UInt16 i, n = 0, fails = 0, card;
  LocalID db;
  if (!request("usb\n", "Looking in the palm folder...")) return;
  if ((list = readAll(BASE "/usb.txt", NULL)) == NULL) { StrCopy(status, "Nothing to install."); return; }
  done[0] = 0;
  for (p = list; *p; ) {
    for (i = 0; *p && *p != '\n' && i < sizeof(name) - 1; ) name[i++] = *p++;
    name[i] = 0;
    if (*p) p++;
    if (!name[0]) continue;
    StrPrintF(path, BASE "/dl/usb/%s", name);
    if (VFSImportDatabaseFromFile(vol, path, &card, &db) == errNone) {
      n++;
      if (StrLen(done) + StrLen(name) < sizeof(done) - 4) { if (done[0]) StrCat(done, ", "); StrCat(done, name); }
    } else fails++;
    VFSFileDelete(vol, path);
  }
  MemPtrFree(list);
  if (fails) StrPrintF(status, "%u installed, %u could not be", n, fails);
  else StrPrintF(status, "%u installed", n);
  { char head[48];   // say which, in full: the footer is too narrow
    StrPrintF(head, "From the palm folder: %u installed%s", n, fails ? "" : ".");
    kCustomAlert(UsbAlert, head, done, fails ? "Some files were not Palm apps or databases." : "They are in Home now.");
    status[0] = 0; }
}

// like Palm's own Delete: the app and every database with its creator (its data, level packs)
static void removeApp(App *a) {
  DmSearchStateType st;
  UInt16 card, moved = 0;
  LocalID id;
  Boolean first = true;
  char names[4][dmDBNameLength], list[300];
  UInt16 k, nn = 0;
  while (DmGetNextDatabaseByTypeCreator(first, &st, 0, creatorOf(a), false, &card, &id) == errNone && id) {
    if (nn < 4 && DmDatabaseInfo(card, id, names[nn], NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL) == errNone) nn++;
    if (DmDeleteDatabase(0, id) != errNone) break;   // open somewhere: don't loop on it
    first = true;   // start over: the list changed
  }
  { App c = *a; c.shas[0] = 0; rememberSha(&c); }   // forget its line
  StrPrintF(status, "%s was removed.", a->name);
  // a folder that stayed although the database is gone blocks the next install: move it aside now
  // (shelf.sh only moves what is still there; usually nothing is)
  list[0] = 0;
  for (k = 0; k < nn; k++) addStale(list, sizeof(list), names[k]);
  if (!list[0] || dlPhase == 1) return;   // (an app is loading: its request must not be overwritten)
  if ((moved = unstale(list)) > 0) StrPrintF(status, "%s removed; old files in stale/", a->name);
  else if (!status[0]) StrPrintF(status, "%s was removed.", a->name);   // nothing was left behind
  else StrPrintF(status, "%s was removed (see shelf.log).", a->name);  // shelf.sh couldn't tidy up
}

// ------------------------------------------------------------------ screen
static void textFit(const char *s, Coord x, Coord y, Coord maxW) {   // cut with an ellipsis to fit
  char buf[128];
  UInt16 n = StrLen(s);
  FntSetFont(stdFont);
  if (n > sizeof(buf) - 2) n = sizeof(buf) - 2;
  MemMove(buf, s, n); buf[n] = 0;
  if (FntCharsWidth(buf, n) > maxW) {
    while (n > 0 && FntCharsWidth(buf, n) + FntCharWidth('\x85') > maxW) n--;
    buf[n++] = '\x85'; buf[n] = 0;
  }
  WinDrawChars(buf, n, x, y);
}

static Boolean inCat(const App *a) {
  if (cat == 0) return true;
  if (cat == 4) return installedAny(a) != 0;
  return !StrCaselessCompare(a->category, cats[cat]);
}

static Boolean matches(const App *a) {
  UInt16 i, n = StrLen(query), m;
  if (!n) return true;
  for (m = 0; m < 2; m++) {
    const char *t = m ? a->desc : a->name;
    for (i = 0; t[i]; i++) if (!StrNCaselessCompare(t + i, query, n)) return true;
  }
  return false;
}
static Coord itemH(UInt16 i) { return items[i].head ? HEADH : rowH; }
static void dotted(Coord y) { Coord x; for (x = 12; x < W - 12; x += 6) WinDrawPixel(x, y); }
// the newest "what is new" entry, else the description
static const char *headline(const App *a, char *out, UInt16 max) {
  const char *p = a->news[0] ? a->news : a->desc, *colon;
  UInt16 i;
  if (a->news[0] && (colon = StrStr(p, ": ")) != NULL) p = colon + 2;   // without the release number
  for (i = 0; p[i] && p[i] != '~' && i < max - 1; i++) out[i] = p[i];
  out[i] = 0;
  return out;
}

// Get / Open / Update, or System when the app needs a newer one. The button's id is the app.
static void actionButton(UInt16 i, Coord x, Coord y) {
  App *a = &apps[i];
  State s = stateOf(a);
  Boolean sys = s != stOpen && needsSystem(a);
  char pc[8];
  Boolean mine = dlApp == a && dlPhase;
  const char *label = sys ? "System" : s == stGet ? "Get" : s == stUpdate ? "Update" : installedApp(a) ? "Open" : "Active";
  KButton *b;
  if (mine && dlPhase == 1) { StrPrintF(pc, "%u%%", progressOf(a)); label = pc; }
  else if (mine) label = "Install";
  b = kAdd(sys ? B_SYSTEM + i : i, label, x, y, 92, 34);
  b->inv = !sys && s != stOpen && !(mine && dlPhase == 1);
  kDrawButton(b, boldFont);
}

// when the store's files last changed (index, Unix time): "29 Dec", with the year "29 Dec 2026"; "" when not known
static const char *dateOf(const App *a, char *out, Boolean year) {
  static const char *const mon[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  DateTimeType dt;
  out[0] = 0;
  if (!a->changed[0] || !StrAToI(a->changed)) return out;
  TimSecondsToDateTime((UInt32)StrAToI(a->changed) + 2082844800UL, &dt);
  if (year) StrPrintF(out, "%d %s %d", dt.day, mon[dt.month - 1], dt.year);
  else StrPrintF(out, "%d %s", dt.day, mon[dt.month - 1]);
  return out;
}
// the names of the apps with an update, after what is in t already, as many as fit into its max bytes
static void addNames(char *t, UInt16 max) {
  UInt16 i;
  for (i = 0; i < nupd && StrLen(t) + StrLen(apps[upd[i]].name) + 3 <= max; i++) { if (i) StrCat(t, ", "); StrCat(t, apps[upd[i]].name); }
}
// the updates, above the list: one bar. "Update all" is in it; the rest of it opens the page with every update
static void drawBox(void) {
  char t[64], names[100];
  KButton *b;
  kFrame(6, boxY, W - 12, boxH, 3);
  StrPrintF(t, nupd == 1 ? "%u update" : "%u updates", nupd);
  { char d[16]; if (dateOf(&apps[upd[0]], d, false)[0]) { StrCat(t, " \xB7 "); StrCat(t, d); } }
  kText(t, 16, boxY + 6, boldFont, false);
  names[0] = 0;
  addNames(names, sizeof(names));
  textFit(names, 16, boxY + 28, W - 160);
  if (nupd > 1) { b = kAdd(B_UPDALL, "Update all", W - 142, boxY + 8, 128, 40); kDrawButton(b, boldFont); }
  else actionButton(upd[0], W - 112, boxY + 8);
  kAdd(B_MORE, "", 8, boxY + 2, W - 16, boxH - 4);   // the rest of the bar opens the page: found by kHit (after the button), not drawn
}

static void drawPager(UInt16 pages) {
  KButton *b;
  char pg[12];
  if (pages <= 1) return;
  StrPrintF(pg, "%u/%u", page + 1, pages);
  b = kAdd(201, "<", W - 230, H - 40, 36, 32); b->off = !page; kDrawButton(b, boldFont);
  kText(pg, W - 188, H - 34, boldFont, false);
  b = kAdd(202, ">", W - 140, H - 40, 36, 32); b->off = page + 1 >= pages; kDrawButton(b, boldFont);
}

static UInt16 updRows(void) { Coord n = (H - KTITLE - 46 - 36) / rowH; return n < 1 ? 1 : n; }
static void drawAllUpdates(void) {
  UInt16 i, pages, per = updRows();
  Coord y = KTITLE + 40;
  char t[48], sub[200];
  KButton *b;
  StrPrintF(t, nupd == 1 ? "%u update" : "%u updates", nupd);
  kText(t, 12, KTITLE + 8, largeBoldFont, false);
  pages = (nupd + per - 1) / per;
  if (page >= pages) page = pages - 1;
  for (i = page * per; i < nupd && i < (page + 1) * per; i++, y += rowH) {
    App *a = &apps[upd[i]];
    kText(a->name, 12, y + 6, boldFont, false);
    { char d[16], foot[32];   // after the name: the date of this version and what it takes
      FontID old = FntSetFont(boldFont);
      Coord x = 12 + FntCharsWidth(a->name, StrLen(a->name)) + 10;
      FntSetFont(old);
      dateOf(a, d, false);
      if (a->kb[0]) StrPrintF(foot, "%s%s%s KB", d, d[0] ? " \xB7 " : "", a->kb); else StrCopy(foot, d);
      textFit(foot, x, y + 6, W - 116 - x); }
    if (needsSystem(a)) { StrPrintF(sub, "Needs the system update %s", a->needs); textFit(sub, 12, y + 32, W - 130); }
    else textFit(headline(a, sub, sizeof(sub)), 12, y + 32, W - 130);
    actionButton(upd[i], W - 104, y + 14);
    dotted(y + rowH - 2);
  }
  b = kAdd(B_BACK, "Back", 8, H - 40, 70, 32); kDrawButton(b, boldFont);
  drawPager(pages);
  if (status[0]) textFit(status, 12, H - 62, W - 24);
  b = kAdd(B_UPDALL, "Update all", W - 138, KTITLE + 4, 130, 32); kDrawButton(b, boldFont);
}

// one wrapped paragraph from y; returns the y after it (stops above the buttons)
static Coord wrapped(const char *s, UInt16 len, Coord y, FontID f) {
  FontID old = FntSetFont(f);
  Coord lh = FntLineHeight();
  while (len && y + lh < H - 46) {
    UInt16 n = FntWordWrap(s, W - 24), k;
    if (!n || n > len) n = len;
    for (k = n; k && s[k - 1] == ' '; k--) ;
    WinDrawChars(s, k, 12, y);
    s += n; len -= n; y += lh;
    while (len && *s == ' ') { s++; len--; }
  }
  FntSetFont(old);
  return y;
}
static const char kUnofficial[] = "Unofficial app: made independently, not affiliated with or endorsed by any company or service it works with. Names belong to their owners.";
static const char kOthers[] = "Written by others and not reviewed here: use at your own risk.";
static void drawDetail(void) {
  App *a = detail;
  State s = stateOf(a);
  char t[64];
  const char *p;
  Coord y = KTITLE + 8;
  KButton *b;
  kText(a->name, 12, y, largeBoldFont, false);
  y += 30;
  if (a->kb[0]) StrPrintF(t, "%s%s \xB7 %s KB%s", a->category, !StrCompare(a->creator, "Kgam") ? " \xB7 Multiplayer" : "", a->kb, s == stUpdate ? " \xB7 update ready" : s == stOpen ? " \xB7 installed" : "");
  else StrPrintF(t, "%s \xB7 installed", a->category);   // an app that is not in the store
  kText(t, 12, y, stdFont, false);
  y += 30;
  y = wrapped(a->desc, StrLen(a->desc), y, stdFont);
  if (a->source[0] && StrCompare(a->source, "kindle-palmos")) {   // not one of this repository's own
    StrPrintF(t, "From: %s", a->source);
    y = wrapped(t, StrLen(t), y + 6, stdFont);
    y = wrapped(kOthers, StrLen(kOthers), y + 2, stdFont);
  }
  y = wrapped(kUnofficial, StrLen(kUnofficial), y + 8, stdFont);   // every app: none of them is official
  if (needsSystem(a) && s != stOpen) {
    StrPrintF(t, "Needs the system update %s (System)", a->needs);
    y = wrapped(t, StrLen(t), y + 6, boldFont);
  }
  if (!a->news[0] && a->changed[0]) {
    char d[16];
    StrPrintF(t, "Version of %s", dateOf(a, d, true));
    y = wrapped(t, StrLen(t), y + 8, stdFont);
  }
  if (a->news[0]) {
    char d[16];
    dateOf(a, d, true);
    y += 8;
    dotted(y);
    StrPrintF(t, "What's new%s%s", d[0] ? " \xB7 " : "", d);
    kText(t, 12, y + 8, boldFont, false);
    y += 36;
    for (p = a->news; *p && y < H - 66; ) {
      const char *e = StrChr(p, '~');
      UInt16 n = e ? (UInt16)(e - p) : StrLen(p);
      y = wrapped(p, n, y, stdFont) + 4;
      p += e ? n + 1 : n;
    }
  }
  b = kAdd(B_BACK, "Back", 8, H - 40, 70, 32); kDrawButton(b, boldFont);
  if (s != stGet) { b = kAdd(B_REMOVE, "Remove", 86, H - 40, 100, 32); kDrawButton(b, boldFont); }
  actionButton((UInt16)(a - apps), W - 100, H - 40);
  if (status[0]) textFit(status, 12, H - 62, W - 24);
}

// the search box; the category is picked at the top right, as in Palm's own apps
#define SEARCHY (KTITLE + 8)
static Boolean catOpen;
static void drawHeader(void) {
  static char shown[sizeof(query) + 2];
  Boolean cross = typing || query[0];
  KButton *b;
  if (typing) StrPrintF(shown, "%s_", query); else StrCopy(shown, query[0] ? query : "Search apps");
  if (cross) { b = kAdd(122, "X", W - 56, SEARCHY, 44, 44); kDrawButton(b, boldFont); }   // empties the field and closes it
  b = kAdd(120, shown, 12, SEARCHY, W - 24 - (cross ? 52 : 0), 44);
  kDrawButton(b, typing || query[0] ? boldFont : stdFont);
  kViewButton(121, cats[cat]);
}
static void drawCats(void) {   // the list that drops down from the title; only it takes taps while open
  kClear();
  kViewList(110, cats, NCAT, cat, 200);
}

static void stopTyping(void) {
  if (typing) PINSetInputAreaState(pinInputAreaClosed);
  typing = false;
}
static Boolean typed(WChar c) {   // a key while the shelf shows: it goes into the search field. true when the screen changes
  UInt16 n = StrLen(query);
  if (c == '\n' || c == '\r') { if (!typing) return false; stopTyping(); return true; }
  if (c == '\b') { if (!n) return false; query[n - 1] = 0; }
  else if (c >= ' ' && c < 0x100 && n + 2 < sizeof(query)) { query[n] = (char)c; query[n + 1] = 0; }
  else return false;
  page = 0; status[0] = 0;
  return true;
}

// ------------------------------------------------------------------ the start page: a board of tiles
// up to three apps worth a look: what is not on this Kindle yet, the newest first; then the newest of the rest
static UInt16 highlights(UInt16 *out) {
  UInt16 n = 0, pass, i, j, k;
  for (pass = 0; pass < 2 && n < 3; pass++) {
    UInt16 first = n;
    for (i = 0; i < nstore; i++) {
      const App *a = &apps[i];
      if (needsSystem(a) || (stateOf(a) == stGet) == (pass == 1)) continue;
      for (j = first; j < n && StrAToI(apps[out[j]].changed) >= StrAToI(a->changed); j++) ;
      if (j >= 3) continue;
      for (k = n < 3 ? n : 2; k > j; k--) out[k] = out[k - 1];
      out[j] = i;
      if (n < 3) n++;
    }
  }
  return n;
}
// text in lines of the tile's width; the last one cut with an ellipsis
static void lines(const char *t, Coord x, Coord y, Coord w, UInt16 most) {
  FontID old = FntSetFont(stdFont);
  Coord lh = FntLineHeight();
  while (*t && most) {
    UInt16 n = FntWordWrap(t, w), k;
    if (!n) break;
    if (most == 1) { textFit(t, x, y, w); break; }
    for (k = n; k && t[k - 1] == ' '; k--) ;
    WinDrawChars(t, k, x, y);
    t += n; y += lh; most--;
    while (*t == ' ') t++;
  }
  FntSetFont(old);
}
static void appTile(UInt16 i, Coord x, Coord y, Coord w, Coord h, Boolean big) {
  App *a = &apps[i];
  char sub[200];
  Coord ny = y + 10, by = y + h - 42;
  kFrame(x, y, w, h, big ? 4 : 2);
  kText(a->name, x + 12, ny, big ? largeBoldFont : boldFont, false);
  ny += big ? 32 : 26;
  if (ny + 18 <= by) lines(stateOf(a) == stGet ? a->desc : headline(a, sub, sizeof(sub)), x + 12, ny, w - 24, big ? (UInt16)((by - ny) / 20) : (UInt16)((by - ny) / 20 > 2 ? 2 : (by - ny) / 20));
  if (big) { kText(a->category, x + 12, by + 8, boldFont, false); }
  actionButton(i, x + w - 102, by);
  kAdd(B_TILE + i, "", x, y, w, h);   // the rest of the tile opens the app's page
}
static void section(const char *name, Coord x, Coord y) { kText(name, x + 2, y, boldFont, false); }
static void drawHome(Coord top) {
  static const UInt16 tiles[4] = { 1, 2, 3, 5 };   // Games, Tools, Cloud, Community
  Boolean wide = W > H;
  Coord gap = 8, x = 10, w = wide ? (W - 30) / 2 : W - 20, bottom = H - 66, y = top, room, hero, pair, catH, inst;
  Coord x2 = wide ? x + w + 10 : x;
  UInt16 pick[3], n, i, k, have = 0, count;
  char t[64], names[100];
  n = highlights(pick);
  room = bottom - top - (wide ? 24 : 72) - (wide ? 8 : 40);
  // upright, one column: the Installed block and the categories have their size, the highlights take the rest
  catH = wide ? (bottom - top - 48 - 24) * 30 / 100 : 50;
  inst = wide ? bottom - top - 48 - 2 * catH - 2 * gap : 76;
  hero = wide ? room * 56 / 100 : room - inst - 2 * catH - 98;   // 98: a small tile with a line of text
  pair = wide ? room - hero : room - inst - 2 * catH - hero;
  if (!wide && hero < 100) {   // a short screen: no big tile, only two small ones; without room for those, none
    hero = 0; pair = room - inst - 2 * catH + gap;
    if (pair < 80) n = 0; else if (n > 2) n = 2;
  }
  if (n) {
    section("Highlights", x, y); y += 24;
    if (hero) { appTile(pick[0], x, y, w, hero, true); y += hero + gap; }
    for (i = hero ? 1 : 0; i < n; i++) appTile(pick[i], x + (i - (hero ? 1 : 0)) * ((w - gap) / 2 + gap), y, (w - gap) / 2, pair, false);
    y += pair + gap;
  }
  if (wide) y = top;
  section("Categories", x2, y); y += 24;
  for (k = 0; k < 4; k++) {
    Coord tx = x2 + (k % 2) * ((w - gap) / 2 + gap), ty = y + (k / 2) * (catH + gap), tw = (w - gap) / 2;
    for (i = 0, count = 0; i < nstore; i++) if (!StrCaselessCompare(apps[i].category, cats[tiles[k]])) count++;
    kFrame(tx, ty, tw, catH, 2);
    kText(cats[tiles[k]], tx + 10, ty + catH / 2 - 21, boldFont, false);
    StrPrintF(t, count == 1 ? "%u app" : "%u apps", count);
    kText(t, tx + 10, ty + catH / 2 + 1, stdFont, false);
    kAdd(B_CAT + tiles[k], "", tx, ty, tw, catH);
  }
  y += 2 * catH + 2 * gap;
  addOthers();
  for (i = 0; i < napps; i++) if (installedAny(&apps[i])) have++;
  napps = nstore;
  section("Installed", x2, y); y += 24;
  kFrame(x2, y, w, inst, nupd ? 4 : 2);
  StrPrintF(t, "%u apps", have);
  kText(t, x2 + 12, y + 10, largeBoldFont, false);
  if (nupd) {   // one button; the rest of the block opens the installed apps, where each update has its own
    Coord bw = nupd > 1 ? 130 : 92, by = inst >= 100 ? y + inst - 42 : y + (inst - 34) / 2;
    { char d[16];
      StrPrintF(t, nupd == 1 ? "%u update" : "%u updates", nupd);
      if (dateOf(&apps[upd[0]], d, false)[0]) { StrCat(t, " \xB7 "); StrCat(t, d); }
      StrCat(t, ": "); }
    StrCopy(names, t);   // into the longer one: in t[64] a long name went past the end, and Palm OS crashed here at every start of the shelf
    addNames(names, sizeof(names));
    textFit(names, x2 + 12, y + 42, inst >= 100 ? w - 24 : w - bw - 34);
    if (nupd > 1) { KButton *b = kAdd(B_UPDALL, "Update all", x2 + w - bw - 10, by, bw, 34); b->inv = true; kDrawButton(b, boldFont); }
    else actionButton(upd[0], x2 + w - bw - 10, by);
  } else kText("All up to date", x2 + 12, y + 42, stdFont, false);
  kAdd(B_CAT + 4, "", x2, y, w, inst);   // the rest of it: the installed apps
}

static void draw(void) {
  UInt16 i, j, pages;
  Coord x, y;
  char top[48];
  kScreen();
  kFill(0, 0, W, H, false);
  napps = nstore;
  if (cat == 4) addOthers();
  findUpdates();
  if (allUpd && !nupd) { allUpd = false; page = 0; }
  if (checked[0]) StrPrintF(top, "checked %s", checked); else StrCopy(top, "");
  kTitle("App Shelf", NULL);
  kClear();
  if (detail) { drawDetail(); return; }
  if (allUpd) { drawAllUpdates(); return; }
  drawHeader();
  listTop = SEARCHY + 44 + 8;
  if (cat == 0 && !query[0] && !typing && nstore) {
    boxH = 0; npages = 1; nitems = 0; pageFirst[0] = pageFirst[1] = 0; page = 0;
    drawHome(listTop);
    { KButton *b = kAdd(203, "USB", 8, H - 40, 64, 32); kDrawButton(b, boldFont); }
    { KButton *b = kAdd(200, "Check", W - 96, H - 40, 86, 32); kDrawButton(b, boldFont); }
    textFit(status[0] ? status : top, 84, H - 34, W - 190);
    if (catOpen) drawCats();
    return;
  }
  // the updates, on All and Installed: their apps are not repeated in the list
  boxH = 0;
  if (nupd && (cat == 0 || cat == 4) && !query[0]) {
    boxY = listTop;
    boxH = 54;
    listTop = boxY + boxH + 6;
  }
  // the items: what you have first, then what you can get (the Installed tab is one list)
  nitems = 0;
  for (j = 0; j < 2; j++) {
    UInt16 head = nitems, count = 0;
    if (cat != 4) items[nitems].head = j ? 2 : 1, items[nitems].n = 0, items[nitems++].app = 0;
    for (i = 0; i < napps; i++) {
      UInt16 u;
      if (!inCat(&apps[i]) || !matches(&apps[i])) continue;
      if (cat != 4 && (installedAny(&apps[i]) != 0) == (j == 1)) continue;
      for (u = 0; boxH && u < nupd && upd[u] != i; u++) ;
      if (boxH && u < nupd) continue;
      items[nitems].head = 0; items[nitems].n = 0; items[nitems++].app = i; count++;
    }
    if (cat == 4) break;
    if (!count) nitems = head;   // an empty group has no head
    else { items[head].n = count; if (j && head == 0) items[head].head = query[0] ? 3 : 2; }
  }
  // page breaks by height
  {
    Coord room = H - listTop - 52, used = 0;
    npages = 1; pageFirst[0] = 0;
    for (i = 0; i < nitems; i++) {
      if (used + itemH(i) > room && used > 0) { pageFirst[npages++] = i; used = 0; }
      used += itemH(i);
    }
    pageFirst[npages] = nitems;
  }
  pages = npages;
  if (page >= pages) page = pages - 1;
  y = listTop;
  if (napps == 0) {
    kText("Nothing on the shelf yet.", 12, y + 10, boldFont, false);
    kText("Tap Check to look at the repository", 12, y + 40, stdFont, false);
    kText("(needs Wi-Fi).", 12, y + 62, stdFont, false);
  } else if (nitems == 0 && !boxH) kText(query[0] ? "Nothing matches." : cat == 4 ? "Nothing installed from here yet." : "No apps in this category.", 12, y + 10, stdFont, false);
  for (i = pageFirst[page]; i < pageFirst[page + 1]; i++) {
    Item *it = &items[i];
    if (it->head) {
      char hn[8];
      kText(it->head == 1 ? "Installed" : it->head == 3 ? "Matches" : "More to get", 12, y + 4, boldFont, false);
      StrPrintF(hn, "%u", it->n);
      kText(hn, W - 12 - kTextW(hn, stdFont), y + 6, stdFont, false);
      for (x = 12; x < W - 12; x += 6) WinDrawPixel(x, y + HEADH - 2);
      y += HEADH;
    } else {
      App *a = &apps[it->app];
      char sub[130];
      if (a->kb[0]) StrPrintF(sub, "%s \xB7 %s KB", a->desc, a->kb); else StrCopy(sub, a->desc);
      kText(a->name, 12, y + 6, boldFont, false);
      textFit(sub, 12, y + 32, W - 130);
      actionButton(it->app, W - 104, y + 14);
      for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y + rowH - 2);
      y += rowH;
    }
  }
  if (boxH) drawBox();
  // footer: status, Check, pages
  if (cat) { KButton *b = kAdd(B_CAT, "Back", 8, H - 40, 70, 32); kDrawButton(b, boldFont); }   // to the board
  else { KButton *b = kAdd(203, "USB", 8, H - 40, 64, 32); kDrawButton(b, boldFont); }   // your own files
  { KButton *b = kAdd(200, "Check", W - 96, H - 40, 86, 32); kDrawButton(b, boldFont); }
  drawPager(pages);
  textFit(status[0] ? status : top, 12, H - 62, W - 24);   // what happened, else when the list was fetched
  if (catOpen) drawCats();
}

// every update that can be installed, one after the other; stops at the first that fails
static void updateAll(void) {
  UInt16 i;
  if (dlPhase == 1) { StrCopy(status, "Wait until the app has loaded."); return; }
  for (;;) {
    draw();
    for (i = 0; i < nupd && needsSystem(&apps[upd[i]]); i++) ;
    if (i == nupd) break;
    { App *a = &apps[upd[i]];
      if (!kFind(upd[i])) { allUpd = true; page = 0; draw(); }   // its button must be on screen for the progress
      getApp(a);
      if (stateOf(a) == stUpdate) break;
    }
  }
}

static void openSystem(void) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id = 0;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Ksys', true, &card, &id) == errNone && id)
    SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static void openApp(App *a) { LocalID id = installedApp(a); if (id) SysUIAppSwitch(0, id, sysAppLaunchCmdNormalLaunch, NULL); }

static void pen(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (catOpen) {   // a category, or a tap elsewhere to close the list
    catOpen = false;
    if (b && b->id >= 110 && b->id < 110 + NCAT) { cat = b->id - 110; page = 0; status[0] = 0; }
    draw();
    return;
  }
  if (b) {
    UInt16 id = b->id;
    if (id == 120) { if (!typing) { typing = true; PINSetInputAreaState(pinInputAreaOpen); draw(); } return; }
    if (id == 122) { stopTyping(); query[0] = 0; page = 0; draw(); return; }
    if (id != 201 && id != 202) stopTyping();   // anything but turning the list's pages ends the typing
    if (id >= B_TILE) { detail = &apps[id - B_TILE]; status[0] = 0; draw(); return; }
    if (id >= B_CAT) { cat = id - B_CAT; page = 0; status[0] = 0; draw(); return; }
    if (id >= B_SYSTEM) { openSystem(); return; }
    if (id == 121) { catOpen = true; draw(); return; }
    switch (id) {
      case 200: checkNow(); draw(); return;
      case 203: installUsb(); draw(); return;
      case 201: if (page) page--; draw(); return;
      case 202: page++; draw(); return;
      case B_UPDALL: updateAll(); draw(); return;
      case B_MORE: allUpd = true; page = 0; draw(); return;
      case B_BACK: if (detail) detail = NULL; else { allUpd = false; page = 0; } status[0] = 0; draw(); return;
      case B_REMOVE:
        if (kCustomAlert(InfoAlert, "Remove deletes the app and everything it saved.", NULL, NULL) == 0) { removeApp(detail); detail = NULL; }
        draw(); return;
    }
    if (id < MAXAPPS) {   // the Get / Open / Update button
      App *a = &apps[id];
      if (stateOf(a) == stOpen) { openApp(a); return; }
      if (dlPhase == 1) { if (dlApp != a) { StrCopy(status, "Wait: another app is loading."); draw(); } return; }
      if (dlPhase == 2 && dlApp == a) { dlPhase = 0; dlApp = NULL; installFiles(a); draw(); return; }
      if (dlPhase == 2) { dlPhase = 0; dlApp = NULL; }   // another app was loaded and not installed: its files stay in dl/, it is loaded again if asked
      detail = a; startLoad(a); draw();
      return;
    }
  }
  if (detail) return;
  // the rest of a row opens the app's page
  if (allUpd) {
    Coord top = KTITLE + 40;
    UInt16 i = page * updRows() + (y - top) / rowH;
    if (y >= top && i < nupd && i < (page + 1) * updRows()) { detail = &apps[upd[i]]; status[0] = 0; draw(); }
  } else if (y >= listTop && y < H - 52) {
    Coord top = listTop;
    UInt16 i;
    for (i = pageFirst[page]; i < pageFirst[page + 1]; top += itemH(i), i++)
      if (y < top + itemH(i)) {
        if (!items[i].head) { stopTyping(); detail = &apps[items[i].app]; status[0] = 0; draw(); }
        return;
      }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(prefs);
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (!findVol()) return 0;
  if (PrefGetAppPreferences(CREATOR, 0, &prefs, &size, true) == noPreferenceFound || size != sizeof(prefs) || cat >= NCAT) MemSet(&prefs, sizeof(prefs), 0);
  loadIndex();
  loadSystem();
  detail = NULL; allUpd = false; boxH = 0; query[0] = 0; cat = 0;   // the board first
  StrCopy(status, napps ? "" : "Tap Check to see what's there.");
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, dlPhase == 1 ? SysTicksPerSecond() : evtWaitForever);
    if (e.eType == nilEvent) {   // while an app loads: its button shows how far, and Install when it is there
      if (pollLoad()) draw(); else if (dlPhase == 1) { busyApp = dlApp; drawBusyButton(progressOf(dlApp), false); busyApp = NULL; }
      continue;
    }
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent) {
      draw();
      checkNow(); draw();   // every start: the list from last time first, then the shelf as it is now
      continue;
    }
    if (e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == penDownEvent) { pen(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask) && !detail && !allUpd && typed(e.data.keyDown.chr)) { draw(); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == checkCmd) checkNow();
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &prefs, sizeof(prefs), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
