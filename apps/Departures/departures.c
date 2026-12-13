// Departures: the next trains and buses to work and to bed (kindle-palmos).
// Start: two boxes, "To work" and "Home" (or "Tonight" when you sleep somewhere else); a tap opens the board
// of the stop you leave from. Places keeps your stops by category (Home, Work, Friend, Travel, Other).
// departures.sh does the network: it takes the lines in PALM/Departures/request and writes the files read here.
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kdep'
#define BASE "/PALM/Departures"
#define UNIX_1904 2082844800UL
#define MAXFAV 10
#define MAXROW 8

typedef struct { char *cat, *stop, *nick, *key; } Fav;
typedef struct { UInt32 leaves, arrives; Int16 delay; char line[8], to[41], flag; } Dep;
typedef struct { Dep d[MAXROW]; UInt16 n; Boolean live; UInt32 fetched; char label[10], from[26], to[26]; } List;

static UInt16 vol;
static Fav fav[MAXFAV];
static UInt16 nfav;
static char favText[1400], foundText[600], statusText[64], tonightKey[16];
static char *found[6];
static UInt16 nfound;
static List trip[2], board;
static UInt16 view, sel;              // sel: the place shown (board and place views)
static UInt16 addCat;
static UInt32 asked, sent;            // when data was last asked for; when a request was sent
static UInt32 shownHash;

enum { V_MAIN, V_BOARD, V_PLACES, V_PLACE, V_ADD, V_FOUND, V_TONIGHT };
enum { B_PLACES = 1, B_REFRESH, B_OFFLINE, B_CHANGE, B_BACK, B_ADD, B_DEPS, B_SLEEP, B_MAIN, B_NICK, B_REMOVE,
  B_TRIP = 40, B_CAT = 50, B_ROW = 60, B_HOME = 80 };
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

static void loadPlaces(void) {
  char *p = favText, *line;
  readFile(BASE "/favs", favText, sizeof(favText));
  for (nfav = 0; nfav < MAXFAV && (line = nextLine(&p)); nfav++) {
    Fav *f = &fav[nfav];
    f->cat = field(&line); field(&line); f->stop = field(&line); f->nick = field(&line); f->key = field(&line);
  }
  { char t[48], *q = t; readFile(BASE "/tonight", t, sizeof(t));
    { char *k = field(&q); UInt32 until = StrAToI(field(&q));
      StrNCopy(tonightKey, now() < until ? k : "", sizeof(tonightKey) - 1); } }
}
static const char *name(Fav *f) { return f->nick[0] ? f->nick : f->stop; }
static Int16 mainOf(const char *cat) { UInt16 i; for (i = 0; i < nfav; i++) if (!StrCompare(fav[i].cat, cat)) return i; return -1; }
static Int16 bed(void) {
  UInt16 i;
  if (tonightKey[0]) for (i = 0; i < nfav; i++) if (!StrCompare(fav[i].key, tonightKey)) return i;
  return mainOf("Home");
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
static void load(void) {
  char *p = foundText, *line;
  loadPlaces();
  readFile(BASE "/status", statusText, sizeof(statusText));
  { char *q = statusText; nextLine(&q); }
  readFile(BASE "/found", foundText, sizeof(foundText));
  for (nfound = 0; nfound < 6 && (line = nextLine(&p)); ) found[nfound++] = line;
  loadList("trip_work", &trip[0]);
  loadList("trip_home", &trip[1]);
  if (view == V_BOARD && sel < nfav) { char file[32]; StrPrintF(file, "board_%s", fav[sel].key); loadList(file, &board); }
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

static void box(UInt16 i, Coord x, Coord w) {
  List *l = &trip[i];
  Coord y = KTITLE + 10, cx = x + w / 2;
  char s[48], t[8], a[8];
  kFrame(x, y, w, 214, 3);
  kAdd(B_TRIP + i, "", x, y, w, 214);
  kTextC(l->label[0] ? l->label : i ? "Home" : "To work", cx, y + 8, largeBoldFont);
  if (!l->n) { kTextC(busy() ? "..." : "nothing", cx, y + 90, stdFont); return; }
  { Int32 min = ((Int32)(l->d[0].leaves - now()) + 30) / 60;
    if (min < 100) { StrPrintF(s, "%ld", min < 0 ? 0L : min); kDigits(s, cx, y + 50, 36, 66, 9); }
    else { hhmm(l->d[0].leaves, s); kDigits(s, cx, y + 56, 22, 50, 6); } }
  hhmm(l->d[0].leaves, t);
  StrPrintF(s, "%s  %s", l->d[0].line, t);
  if (l->d[0].delay > 0) StrPrintF(s + StrLen(s), " +%d", l->d[0].delay);
  if (l->d[0].flag == 'C') StrCopy(s, "cancelled!");
  kTextC(s, cx, y + 128, boldFont);
  if (l->d[0].arrives) { hhmm(l->d[0].arrives, a); StrPrintF(s, "there %s", a); kTextC(s, cx, y + 154, stdFont); }
  if (l->n > 1) {
    hhmm(l->d[1].leaves, t);
    StrPrintF(s, "then %s", t);
    if (l->n > 2) { hhmm(l->d[2].leaves, a); StrPrintF(s + StrLen(s), ", %s", a); }
    kTextC(s, cx, y + 182, stdFont);
  }
}

static void drawMain(void) {
  Int16 b = bed(), work = mainOf("Work");
  char s[64];
  kTitle("Departures", NULL);
  if (b < 0 || work < 0) {
    kTextC("Add your Home and your Work", W / 2, 120, boldFont);
    kTextC("under Places.", W / 2, 146, boldFont);
  } else {
    Coord w = (W - 24) / 2;
    box(0, 8, w);
    box(1, 16 + w, w);
    StrPrintF(s, "Tonight: %s", name(&fav[b]));
    trunc(s, 10, 288, W - 118, boldFont);
    button(B_CHANGE, "Change", W - 100, 282, 92, 34);
    footer(trip[0].live || trip[1].live, trip[0].fetched);
  }
  button(B_PLACES, "Places", 8, H - 40, 92, 34);
  button(B_REFRESH, "Refresh", 108, H - 40, 100, 34);
  button(B_OFFLINE, "Save offline", 216, H - 40, 150, 34);
}

static void drawBoard(void) {
  UInt16 i;
  Coord y = KTITLE + 4;
  char s[48], t[8];
  kTitle("Board", NULL);
  if (sel >= nfav) return;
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
  if (!board.n) kTextC(busy() ? "asking..." : "No departures known", W / 2, 120, boldFont);
  footer(board.live, board.fetched);
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  button(B_REFRESH, "Refresh", 108, H - 40, 100, 34);
}

static void drawPlaces(Boolean tonight) {
  UInt16 c, i;
  Coord y = KTITLE + 2, h = 31;
  Int16 b = bed();
  kTitle(tonight ? "Tonight" : "Places", tonight ? "where do you sleep?" : NULL);
  if (tonight) { rowTap(B_HOME, y, h); kText("At home", 96, y + 5, boldFont, false); rule(y + h - 1); y += h; }
  for (c = 0; c < 5; c++)
    for (i = 0; i < nfav; i++) {
      if (StrCompare(fav[i].cat, cats[c])) continue;
      rowTap(B_ROW + i, y, h);
      kText(cats[c], 8, y + 5, stdFont, false);
      trunc(name(&fav[i]), 96, y + 5, W - 140, boldFont);
      if (!tonight && (Int16)i == b) kText("zz", W - 30, y + 5, stdFont, false);
      rule(y + h - 1);
      y += h;
    }
  if (!nfav) kTextC("No places yet: tap Add", W / 2, 120, boldFont);
  button(B_BACK, "Back", 8, H - 40, 92, 34);
  if (!tonight && nfav < MAXFAV) button(B_ADD, "Add", 108, H - 40, 92, 34);
}

static void drawPlace(void) {
  Fav *f;
  if (sel >= nfav) return;
  f = &fav[sel];
  kTitle("Place", f->cat);
  trunc(name(f), 10, KTITLE + 8, W - 20, largeBoldFont);
  trunc(f->stop, 10, KTITLE + 36, W - 20, stdFont);
  button(B_DEPS, "Departures", 40, 112, W - 80, 36);
  button(B_SLEEP, "Sleep here tonight", 40, 156, W - 80, 36);
  button(B_MAIN, "Make it the main one", 40, 200, W - 80, 36);
  button(B_NICK, "Nickname...", 40, 244, W - 80, 36);
  button(B_REMOVE, "Remove", 40, 288, W - 80, 36);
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
      char id[2], *tab = StrChr(found[i], '\t');
      if (!tab) continue;
      id[0] = found[i][0];
      rowTap(B_ROW + i, y, 46);
      trunc(tab + 1, 10, y + 4, W - 20, boldFont);
      kText(id[0] == '@' ? "address: show stops near it" : "stop", 10, y + 23, stdFont, false);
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
    case V_TONIGHT: drawPlaces(true); break;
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
  load();
  minute = now() / 60; b = busy();
  h = hash(&minute, 4, h); h = hash(&b, sizeof(b), h); h = hash(&view, 2, h);
  h = hash(&nfav, 2, h); h = hash(favText, sizeof(favText), h); h = hash(foundText, sizeof(foundText), h);
  h = hash(statusText, StrLen(statusText), h); h = hash(tonightKey, sizeof(tonightKey), h);
  h = hash(trip, sizeof(trip), h); h = hash(&board, sizeof(board), h);
  if (always || h != shownHash) { shownHash = h; draw(); }
}

static void ask(void) {   // fresh data for what is on the screen
  if (view == V_BOARD && sel < nfav) requestN("board", sel + 1);
  else if (view == V_MAIN && mainOf("Work") >= 0 && bed() >= 0) request("refresh");
  asked = now();
}
static void show(UInt16 v) { view = v; load(); ask(); refreshScreen(true); }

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

static void tap(Coord x, Coord y) {
  KButton *k = kHit(x, y);
  char text[64], line[96];
  if (!k) return;
  if (k->id >= B_TRIP && k->id < B_CAT) {   // a box: the board of the stop you leave from
    Int16 from = k->id == B_TRIP ? bed() : mainOf("Work");
    if (from >= 0) { sel = from; MemSet(&board, sizeof(board), 0); show(V_BOARD); }
    return;
  }
  if (k->id >= B_CAT && k->id < B_ROW) {
    addCat = k->id - B_CAT;
    if (askText("Stop or address:", text, sizeof(text))) {
      VFSFileDelete(vol, BASE "/found");
      StrPrintF(line, "find %s", text);
      request(line);
      show(V_FOUND);
    } else refreshScreen(true);
    return;
  }
  if (k->id >= B_ROW && k->id < B_HOME) {
    UInt16 i = k->id - B_ROW;
    if (view == V_PLACES) { sel = i; show(V_PLACE); }
    else if (view == V_TONIGHT) { requestN("tonight", i + 1); show(V_MAIN); }
    else if (view == V_FOUND && i < nfound) {
      if (found[i][0] == '@') { requestN("near", i + 1); VFSFileDelete(vol, BASE "/found"); }
      else { StrPrintF(line, "add %s %u", cats[addCat], i + 1); request(line); view = V_PLACES; }
      refreshScreen(true);
    }
    return;
  }
  switch (k->id) {
    case B_HOME: requestN("tonight", 0); show(V_MAIN); break;
    case B_PLACES: show(V_PLACES); break;
    case B_REFRESH: ask(); refreshScreen(true); break;
    case B_OFFLINE: request("offline"); refreshScreen(true); break;
    case B_CHANGE: show(V_TONIGHT); break;
    case B_ADD: show(V_ADD); break;
    case B_BACK: show(view == V_PLACE || view == V_ADD ? V_PLACES : view == V_FOUND ? V_ADD : V_MAIN); break;
    case B_DEPS: MemSet(&board, sizeof(board), 0); show(V_BOARD); break;
    case B_SLEEP: requestN("tonight", sel + 1); show(V_MAIN); break;
    case B_MAIN: requestN("top", sel + 1); view = V_PLACES; refreshScreen(true); break;
    case B_NICK:
      if (sel < nfav && askText("Nickname:", text, 25)) { StrPrintF(line, "nick %u %s", sel + 1, text); request(line); }
      view = V_PLACES; refreshScreen(true);
      break;
    case B_REMOVE:
      if (sel < nfav && kCustomAlert(RemoveAlert, name(&fav[sel]), NULL, NULL) == 0) { requestN("remove", sel + 1); view = V_PLACES; }
      refreshScreen(true);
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
    if (e.eType == frmOpenEvent) { load(); ask(); refreshScreen(true); continue; }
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
