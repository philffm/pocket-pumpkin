// Shelf: more apps for Palm OS on Kindle, from the kindle-palmos repository (store/ on GitHub).
// The network side is shelf.sh (started by run.sh). They talk through files in /PALM/Shelf:
//   request   written here: "index" (fetch the list) or "get <id>" (download an app's files)
//   done      written by shelf.sh when a request is finished; status: "ok ..." or "error ..."
//   index.txt the list: id|Name|Category|KB|files|sha256s|creator|description|changed|needs|news
//             (files and sums: comma lists; news: "0.41: text" entries with ~ between them)
//   dl/       downloaded and checked files; imported here with VFSImportDatabaseFromFile, then deleted
//   installed "id sha" lines: what Shelf installed, to offer updates when the repository has a newer file
// Apps with an update stand in a box above the list (and leave it once updated); tapping an app opens its page.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kshf'
#define BASE "/PALM/Shelf"
#define MAXAPPS 64
#define NCAT 5

typedef struct { char id[16], name[24], category[12], kb[8], files[96], shas[336], creator[5], desc[100], changed[12], needs[10], news[260], source[20]; } App;
static App apps[MAXAPPS];
static UInt16 napps, shown[MAXAPPS], nshown, page;
static char status[64];
static struct { UInt16 cat; char checked[8]; } prefs;
#define cat prefs.cat
#define checked prefs.checked
static UInt16 vol = 0xffff;
static const char *cats[NCAT] = { "All", "Games", "Tools", "Cloud", "Installed" };
static Coord listTop, rowH = 64;
static Boolean popup;                   // the list of categories is open under the title
static UInt16 upd[MAXAPPS], nupd;      // the apps with an update
static char sysVersion[12];            // from PALM/System/info (shelf.sh writes it)
static App *detail;                    // the app whose page is open
static Boolean allUpd;                 // the page with every update
static Coord boxY, boxH;               // the box of updates on the list, boxH 0: none
static UInt16 boxRows;
enum { B_UPDALL = 204, B_MORE, B_BACK, B_REMOVE, B_MAIN, B_SYSTEM = 300 };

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
    if (busyApp) drawBusyButton(progressOf(busyApp), false);   // on the app's own button
    else {   // looking at the shelf: in the title, the list stays usable to look at
      StrPrintF(msg, "%s", what);
      kFill(W - 190, 2, 188, KTITLE - 8, false);
      kText(msg, W - 8 - kTextW(msg, boldFont), 9, boldFont, false);
    }
    if (s > (busyApp ? 900UL : 45UL)) { StrCopy(status, "No answer from shelf.sh. Is Wi-Fi on?"); return false; }
    SysTaskDelay(SysTicksPerSecond() / 2);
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

static void installFiles(App *a) {   // the files shelf.sh has loaded into dl/ become the app
  char file[40], path[80], *p;
  UInt16 i, n = 0, fails = 0, card;
  LocalID db;
  for (p = a->files; *p; ) {   // install each file of the app (an app may bring a database of levels)
    for (i = 0; *p && *p != ',' && i < sizeof(file) - 1; ) file[i++] = *p++;
    file[i] = 0;
    if (*p == ',') p++;
    StrPrintF(path, BASE "/dl/%s", file);
    if (VFSImportDatabaseFromFile(vol, path, &card, &db) == errNone) n++; else fails++;
    VFSFileDelete(vol, path);
  }
  if (fails) StrPrintF(status, "%s: %u files could not be installed", a->name, fails);
  else {
    Boolean was = nupd > 0;
    StrPrintF(status, "%s is installed.", a->name);
    rememberSha(a);
    findUpdates();
    if (was && !nupd) StrCopy(status, "All apps are up to date.");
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
  UInt16 card;
  LocalID id;
  Boolean first = true;
  while (DmGetNextDatabaseByTypeCreator(first, &st, 0, creatorOf(a), false, &card, &id) == errNone && id) {
    DmDeleteDatabase(0, id);
    first = true;   // start over: the list changed
  }
  { App c = *a; c.shas[0] = 0; rememberSha(&c); }   // forget its line
  StrPrintF(status, "%s was removed.", a->name);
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

static Coord perPage(void) { Coord n = (H - listTop - 70) / rowH; return n < 0 ? 0 : n; }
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

// the updates, above the list: up to two with their own buttons, the rest behind "+N more"
static void drawBox(void) {
  UInt16 i, n;
  Coord y = boxY, more;
  char t[64], sub[200];
  KButton *b;
  n = nupd < boxRows ? nupd : boxRows;
  more = nupd - n;
  kFrame(6, boxY, W - 12, boxH, 3);
  StrPrintF(t, nupd == 1 ? "%u update" : "%u updates", nupd);
  kText(t, 16, y + 10, largeBoldFont, false);
  if (nupd > 1) { b = kAdd(B_UPDALL, "Update all", W - 146, y + 6, 130, 32); kDrawButton(b, boldFont); }
  y += 44;
  for (i = 0; i < n; i++, y += 50) {
    App *a = &apps[upd[i]];
    dotted(y);
    kText(a->name, 16, y + 4, boldFont, false);
    if (needsSystem(a)) { StrPrintF(sub, "Needs the system update %s", a->needs); textFit(sub, 16, y + 28, W - 130); }
    else textFit(headline(a, sub, sizeof(sub)), 16, y + 28, W - 130);
    actionButton(upd[i], W - 108, y + 8);
  }
  if (more > 0) {
    dotted(y);
    StrPrintF(t, more == 1 ? "+%d more app with an update \x9B" : "+%d more apps with updates \x9B", more);
    kTextC(t, W / 2, y + 8, boldFont);
    kAdd(B_MORE, "", 8, y + 2, W - 16, 30);      // the whole line is the button: found by kHit, not drawn
  }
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
static void drawDetail(void) {
  App *a = detail;
  State s = stateOf(a);
  char t[64];
  const char *p;
  Coord y = KTITLE + 8;
  KButton *b;
  kText(a->name, 12, y, largeBoldFont, false);
  y += 30;
  StrPrintF(t, "%s \xB7 %s KB%s", a->category, a->kb, s == stUpdate ? " \xB7 update ready" : s == stOpen ? " \xB7 installed" : "");
  kText(t, 12, y, stdFont, false);
  y += 30;
  y = wrapped(a->desc, StrLen(a->desc), y, stdFont);
  if (a->source[0] && StrCompare(a->source, "kindle-palmos")) {   // not one of this repository's own
    StrPrintF(t, "From: %s", a->source);
    y = wrapped(t, StrLen(t), y + 6, stdFont);
  }
  if (needsSystem(a) && s != stOpen) {
    StrPrintF(t, "Needs the system update %s (System)", a->needs);
    y = wrapped(t, StrLen(t), y + 6, boldFont);
  }
  if (a->news[0]) {
    y += 8;
    dotted(y);
    kText("What's new", 12, y + 8, boldFont, false);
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

// the category at the top right, as Palm apps pick one: a trigger with an arrow, the list under it
#define POPW 170
#define POPH 40
static void drawTrigger(void) {
  Coord tw = kTextW(cats[cat], boldFont) + 34, x = W - tw - 6;
  kFill(x, 3, tw, 26, true); kFill(x + 2, 5, tw - 4, 22, false);
  kFill(x + 8, 12, 11, 2, true); kFill(x + 10, 14, 7, 2, true); kFill(x + 12, 16, 3, 2, true);
  kText(cats[cat], x + 24, 7, boldFont, false);
  kAdd(100, "", x - 20, 0, tw + 26, KTITLE);
}
static void drawPopup(void) {
  Coord x = W - POPW - 6, y = KTITLE;
  UInt16 i;
  kFill(x - 2, y - 2, POPW + 4, NCAT * POPH + 4, true);
  kFill(x, y, POPW, NCAT * POPH, false);
  for (i = 0; i < NCAT; i++) {
    if (i == cat) kFill(x + 2, y + i * POPH + 2, POPW - 4, POPH - 4, true);
    kText(cats[i], x + 14, y + i * POPH + 10, boldFont, i == cat);
  }
}

static void draw(void) {
  UInt16 i, j, pages, per;
  Coord x, y;
  char top[48];
  kScreen();
  kFill(0, 0, W, H, false);
  findUpdates();
  if (allUpd && !nupd) { allUpd = false; page = 0; }
  if (checked[0]) StrPrintF(top, "checked %s", checked); else StrCopy(top, "");
  kTitle("Shelf", NULL);
  kClear();
  if (detail) { drawDetail(); return; }
  if (allUpd) { drawAllUpdates(); return; }
  drawTrigger();
  listTop = KTITLE + 8;
  // the updates, on All and Installed: their apps are not repeated in the list
  boxH = 0;
  if (nupd && (cat == 0 || cat == 4)) {
    boxY = listTop;
    boxRows = H < 420 ? 1 : 2;
    boxH = 44 + 50 * (nupd < boxRows ? nupd : boxRows) + (nupd > boxRows ? 34 : 6);
    listTop = boxY + boxH + 6;
  }
  nshown = 0;
  for (i = 0; i < napps; i++) {
    if (!inCat(&apps[i])) continue;
    for (j = 0; boxH && j < nupd && upd[j] != i; j++) ;
    if (boxH && j < nupd) continue;
    shown[nshown++] = i;
  }
  per = perPage();
  pages = nshown && per ? (nshown + per - 1) / per : 1;
  if (page >= pages) page = pages - 1;
  y = listTop;
  if (napps == 0) {
    kText("Nothing on the shelf yet.", 12, y + 10, boldFont, false);
    kText("Tap Check to look at the repository", 12, y + 40, stdFont, false);
    kText("(needs Wi-Fi).", 12, y + 62, stdFont, false);
  } else if (nshown == 0 && !boxH) kText(cat == 4 ? "Nothing installed from here yet." : "No apps in this category.", 12, y + 10, stdFont, false);
  for (i = page * per; i < nshown && i < (page + 1) * per; i++) {
    App *a = &apps[shown[i]];
    char sub[130];
    StrPrintF(sub, "%s \xB7 %s KB", a->desc, a->kb);
    kText(a->name, 12, y + 6, boldFont, false);
    textFit(sub, 12, y + 32, W - 130);
    actionButton(shown[i], W - 104, y + 14);
    for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y + rowH - 2);
    y += rowH;
  }
  if (boxH) drawBox();
  // footer: status, Check, pages
  { KButton *b = kAdd(203, "USB", 8, H - 40, 64, 32); kDrawButton(b, boldFont); }   // your own files
  { KButton *b = kAdd(200, "Check", W - 96, H - 40, 86, 32); kDrawButton(b, boldFont); }
  drawPager(pages);
  textFit(status[0] ? status : top, 12, H - 62, W - 24);   // what happened, else when the list was fetched
  if (popup) drawPopup();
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
  if (popup) {   // the list lies over everything: it takes the tap, wherever it is
    popup = false;
    if (x >= W - POPW - 6 && x < W - 6 && y >= KTITLE && y < KTITLE + NCAT * POPH) { cat = (y - KTITLE) / POPH; page = 0; status[0] = 0; }
    draw();
    return;
  }
  if (b) {
    UInt16 id = b->id;
    if (id >= B_SYSTEM) { openSystem(); return; }
    if (id == 100) { popup = true; draw(); return; }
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
  } else if (boxH && y >= boxY + 44 && y < boxY + boxH) {
    UInt16 i = (y - boxY - 44) / 50;
    if (i < boxRows && i < nupd) { detail = &apps[upd[i]]; status[0] = 0; draw(); }
  } else if (y >= listTop && y < listTop + perPage() * rowH) {
    UInt16 i = page * perPage() + (y - listTop) / rowH;
    if (i < nshown) { detail = &apps[shown[i]]; status[0] = 0; draw(); }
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
  detail = NULL; allUpd = false; popup = false; boxH = 0;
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
