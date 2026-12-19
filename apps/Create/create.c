// Create: describe an app, an AI writes it, it lands in Home. pumpkinos-kindle/create.sh talks to the AI;
// this app draws, installs what came back (the kit of kit.lua plus the description, in one LuaS resource),
// opens, changes and deletes. Files in /PALM/Create:
//   request (make | change), say.txt (the description), old.lua (the app to change),
//   made.lua (the answer), status (busy | ok | error: ...), pending (the creator being made or changed).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Create"
#define MAXA 8
#define CODE_MAX 16000
#define ROW 46

typedef struct { LocalID id; UInt32 creator; char title[32]; } Made;
enum { S_LIST, S_APP, S_WAIT };

static Made made[MAXA];
static UInt16 nmade, scr, current;
static UInt16 vol = 0xffff;
static char msg[120], say[510];
static Boolean confirmDel;
static UInt32 pending, waitSince;   // pending: the creator of the app being made or changed
static UInt32 hearApp;               // while the headset is being listened to: the app the words are for
static UInt8 hearing;                // 0 no, 1 for a new app, 2 for a change
static char heard[48];               // what the helper is doing, for the screen

// ------------------------------------------------------------------ files
static char *readAll(const char *path, UInt32 max, UInt32 *len) {
  FileRef f; UInt32 size = 0, got = 0; char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > max) size = max;
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; if (len) *len = got; }
  VFSFileClose(f);
  return p;
}
static void writeAll(const char *path, const char *s, UInt32 len) {
  FileRef f;
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) return;
  VFSFileWrite(f, len, s, NULL);
  VFSFileClose(f);
}

// ------------------------------------------------------------------ the made apps (databases "Create Zxxx")
static void dbName(UInt32 c, char *name) {
  StrPrintF(name, "Create %c%c%c%c", (char)(c >> 24), (char)(c >> 16), (char)(c >> 8), (char)c);
}
static LocalID findApp(UInt32 c) { char name[32]; dbName(c, name); return DmFindDatabase(0, name); }

static void readTitle(LocalID id, char *out, UInt16 max) {
  DmOpenRef db = DmOpenDatabase(0, id, dmModeReadOnly);
  MemHandle h;
  out[0] = 0;
  if (!db) return;
  if ((h = DmGet1Resource('tAIN', 1000)) != NULL) {
    StrNCopy(out, MemHandleLock(h), max - 1); out[max - 1] = 0;
    MemHandleUnlock(h); DmReleaseResource(h);
  }
  DmCloseDatabase(db);
}

static void scan(void) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  Boolean first = true;
  nmade = 0;
  while (nmade < MAXA && DmGetNextDatabaseByTypeCreator(first, &st, sysFileTApplication, 0, false, &card, &id) == errNone) {
    char name[32];
    UInt32 creator = 0;
    first = false;
    if (DmDatabaseInfo(card, id, name, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &creator) != errNone) continue;
    if (StrNCompare(name, "Create Z", 8)) continue;
    made[nmade].id = id; made[nmade].creator = creator;
    readTitle(id, made[nmade].title, sizeof(made[0].title));
    if (!made[nmade].title[0]) StrCopy(made[nmade].title, name);
    nmade++;
  }
}

static Boolean addRes(DmOpenRef db, DmResType type, DmResID rid, const void *data, UInt32 len) {
  MemHandle h = DmNewResource(db, type, rid, len);
  if (!h) return false;
  DmWrite(MemHandleLock(h), 0, data, len);
  MemHandleUnlock(h);
  DmReleaseResource(h);
  return true;
}

// the title of the app{...} table, for Home
static void titleOf(const char *code, char *out, UInt16 max) {
  const char *p = StrStr(code, "title");
  UInt16 i = 0;
  if (p) {
    p += 5;
    while (*p == ' ' || *p == '=') p++;
    if (*p == '"' || *p == '\'') {
      char q = *p++;
      while (*p && *p != q && *p != '\n' && i < max - 1) out[i++] = *p++;
    }
  }
  out[i] = 0;
  if (!i) StrCopy(out, "My App");
}

// "local SOURCE = [==[\n<app>]==]\n<kit>": as many "=" as it takes for the app not to end the string early
// The app's "--|" lines, without the mark: its icon as shapes (Home renders them, see apps/Home/shapeicon.h).
static UInt16 iconShapes(const char *app, char *out, UInt16 max) {
  const char *line;
  UInt16 n = 0;
  for (line = app; line && *line; line = StrChr(line, '\n'), line = line ? line + 1 : NULL) {
    UInt16 l = 3;
    if (StrNCompare(line, "--|", 3)) continue;
    while (line[l] && line[l] != '\n' && line[l] != '\r' && n + 2 < max) { out[n++] = line[l]; l++; }
    if (n + 2 < max) out[n++] = '\n';
  }
  out[n] = 0;
  return n;
}

static Boolean install(UInt32 creator, const char *app) {
  MemHandle kit, icon;
  char eq[12], end[16], name[32], title[32], *code;
  UInt32 alen = StrLen(app), klen, n = 0;
  UInt16 k = 1;
  LocalID id;
  DmOpenRef db;
  Boolean ok = false;

  eq[0] = '='; eq[1] = 0;
  for (;;) {
    StrPrintF(end, "]%s]", eq);
    if (!StrStr(app, end) && !(alen && app[alen - 1] == ']')) break;
    if (k >= 10) return false;
    eq[k++] = '='; eq[k] = 0;
  }
  if ((kit = DmGet1Resource('KitL', 1)) == NULL) return false;
  klen = MemHandleSize(kit);
  if ((code = MemPtrNew(alen + klen + 112)) != NULL) {
    StrPrintF(code, "local SOURCE = [%s[\n", eq);
    n = StrLen(code);
    MemMove(code + n, app, alen); n += alen;
    StrPrintF(code + n, "]%s]\nlocal ID = \"%c%c%c%c\"\n", eq, (char)(creator >> 24), (char)(creator >> 16), (char)(creator >> 8), (char)creator);
    n += StrLen(code + n);
    MemMove(code + n, MemHandleLock(kit), klen); n += klen;
    MemHandleUnlock(kit);
  }
  DmReleaseResource(kit);
  if (!code) return false;

  titleOf(app, title, sizeof(title));
  dbName(creator, name);
  icon = DmGet1Resource('tAIB', 1000);   // while this app's own database is the current one
  if ((id = DmFindDatabase(0, name)) != 0) DmDeleteDatabase(0, id);
  if (DmCreateDatabase(0, name, creator, sysFileTApplication, true) == errNone && (id = DmFindDatabase(0, name)) != 0
      && (db = DmOpenDatabase(0, id, dmModeReadWrite)) != NULL) {
    ok = addRes(db, 'LuaS', 1, code, n) && addRes(db, 'tAIN', 1000, title, StrLen(title) + 1);
    if (ok) {
      char *shapes = MemPtrNew(2048);   // the fallback icon is Create's; the drawing, when there is one, wins in Home
      UInt16 n = shapes ? iconShapes(app, shapes, 2048) : 0;
      if (n) addRes(db, 'tISH', 1000, shapes, (UInt32)n + 1);
      if (shapes) MemPtrFree(shapes);
      if (icon) { addRes(db, 'tAIB', 1000, MemHandleLock(icon), MemHandleSize(icon)); MemHandleUnlock(icon); }
    }
    DmCloseDatabase(db);
    if (!ok) DmDeleteDatabase(0, id);
  }
  if (icon) DmReleaseResource(icon);
  MemPtrFree(code);
  return ok;
}

// the app's own description back out of its LuaS resource, into old.lua
static Boolean saveSource(LocalID id) {
  DmOpenRef db = DmOpenDatabase(0, id, dmModeReadOnly);
  MemHandle h;
  Boolean ok = false;
  if (!db) return false;
  if ((h = DmGet1Resource('LuaS', 1)) != NULL) {
    UInt32 len = MemHandleSize(h), i = 16, start;
    const char *p = MemHandleLock(h);
    char end[16];
    UInt16 k = 0;
    while (i < len && p[i] == '=' && k < 10) { i++; k++; }   // after "local SOURCE = ["
    start = i + 2;
    end[0] = ']'; MemMove(end + 1, p + 16, k); end[k + 1] = ']';
    for (i = start; i + k + 2 <= len; i++)
      if (!MemCmp(p + i, end, k + 2)) { writeAll(BASE "/old.lua", p + start, i - start); ok = true; break; }
    MemHandleUnlock(h); DmReleaseResource(h);
  }
  DmCloseDatabase(db);
  return ok;
}

static UInt32 newCreator(void) {
  UInt32 c;
  SysRandom(TimGetTicks() ^ TimGetSeconds());
  do {
    UInt16 i;
    c = 'Z';
    for (i = 0; i < 3; i++) c = (c << 8) | (UInt32)('A' + (SysRandom(0) >> 3) % 26);
  } while (findApp(c));
  return c;
}

// ------------------------------------------------------------------ text input (standard coordinates)
// The description dialog, starting from what is in "say". 0 cancelled, 1 Make, 2 Speak (say keeps the text so far).
static UInt8 describe(const char *label) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(SayForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, SayField));
  MemHandle h = MemHandleNew(sizeof(say));
  UInt8 how;
  FileRef f;
  { char *p = MemHandleLock(h); StrCopy(p, say); MemHandleUnlock(h); }
  FldSetTextHandle(fld, h);
  FldSetInsPtPosition(fld, StrLen(say));
  FrmCopyLabel(frm, SayLabel, label);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, SayField));
  if (VFSFileOpen(vol, BASE "/mic", vfsModeRead, &f) == errNone) VFSFileClose(f);   // Speak only where there is a microphone
  else FrmHideObject(frm, FrmGetObjectIndex(frm, SaySpeak));
  r = FrmDoDialog(frm);
  how = r == SayOK ? 1 : r == SaySpeak ? 2 : 0;
  say[0] = 0;
  if (how) { const char *s = FldGetTextPtr(fld); if (s) { StrNCopy(say, s, sizeof(say) - 1); say[sizeof(say) - 1] = 0; } }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return how == 1 && !say[0] ? 0 : how;
}

// ------------------------------------------------------------------ screens
static void wrapped(const char *s, Coord x, Coord y, Coord w, UInt16 lines) {
  FontID old = FntSetFont(stdFont);
  while (*s && lines--) {
    UInt16 n = FntWordWrap(s, w), shown;
    if (!n) break;
    shown = n;
    while (shown && (s[shown - 1] == '\n' || s[shown - 1] == ' ')) shown--;
    WinDrawChars(s, shown, x, y);
    s += n; y += 24;
  }
  FntSetFont(old);
}

static void draw(void) {
  UInt16 i;
  Coord y = KTITLE + 6;
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (scr == S_LIST) {
    kTitle("Create", "");
    if (!nmade) {
      kText("No app of your own yet.", 12, y + 4, boldFont, false);
      wrapped("Tap New app and say what it should do: a counter, a tip calculator, a packing list.", 12, y + 34, W - 24, 4);
    }
    for (i = 0; i < nmade; i++, y += ROW) {
      kAdd(100 + i, "", 0, y - 4, W, ROW - 2);
      kText(made[i].title, 12, y + 8, boldFont, false);
      kFill(0, y + ROW - 7, W, 1, true);
    }
    if (msg[0]) wrapped(msg, 12, H - 100, W - 24, 2);
    b = kAdd(1, "New app...", 12, H - 50, W - 24, 38); if (nmade >= MAXA) b->off = true; kDrawButton(b, boldFont);
  } else if (scr == S_APP) {
    kTitle(made[current].title, "");
    b = kAdd(3, "Open", 12, y + 10, W - 24, 46); kDrawButton(b, boldFont);
    b = kAdd(4, "Change...", 12, y + 68, W - 24, 46); kDrawButton(b, boldFont);
    b = kAdd(5, confirmDel ? "Sure? Delete it" : "Delete", 12, y + 126, W - 24, 46); b->inv = confirmDel; kDrawButton(b, boldFont);
    if (msg[0]) wrapped(msg, 12, y + 190, W - 24, 4);
    b = kAdd(2, "Back", 12, H - 50, 90, 38); kDrawButton(b, boldFont);
  } else {
    kTitle("Create", "");
    if (hearing) {
      kText("Listening...", 12, y + 20, largeBoldFont, false);
      wrapped(heard, 12, y + 56, W - 24, 3);
      wrapped("Say what the app should do. It records for 9 seconds.", 12, y + 140, W - 24, 3);
    } else {
      kText("Writing your app...", 12, y + 20, largeBoldFont, false);
      wrapped("This takes a little while. You can leave and come back.", 12, y + 56, W - 24, 3);
    }
    b = kAdd(6, "Cancel", 12, H - 50, 120, 38); kDrawButton(b, boldFont);
  }
}

// ------------------------------------------------------------------ asking for an app
static void ask(const char *what, UInt32 creator) {
  char c[8];
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/status");
  VFSFileDelete(vol, BASE "/made.lua");
  writeAll(BASE "/say.txt", say, StrLen(say));
  pending = creator;
  StrPrintF(c, "%c%c%c%c", (char)(creator >> 24), (char)(creator >> 16), (char)(creator >> 8), (char)creator);
  writeAll(BASE "/pending", c, 4);
  writeAll(BASE "/request", what, StrLen(what));
  msg[0] = 0; waitSince = TimGetSeconds(); scr = S_WAIT;
}
static void done(void) { VFSFileDelete(vol, BASE "/pending"); VFSFileDelete(vol, BASE "/status"); pending = 0; }

static void forget(UInt32 creator) {   // what a made app saved (kit.lua writes it)
  char path[48];
  StrPrintF(path, BASE "/data-%c%c%c%c", (char)(creator >> 24), (char)(creator >> 16), (char)(creator >> 8), (char)creator);
  VFSFileDelete(vol, path);
}

static void show(UInt32 creator) {   // the screen of this app, or the list when it isn't there
  UInt16 i;
  scan();
  scr = S_LIST; confirmDel = false;
  for (i = 0; i < nmade; i++) if (made[i].creator == creator) { current = i; scr = S_APP; }
}

static void listen(UInt8 kind, UInt32 creator) {
  VFSFileDelete(vol, BASE "/status");
  VFSFileDelete(vol, BASE "/heard.txt");
  writeAll(BASE "/request", "hear\n", 5);
  hearing = kind; hearApp = creator; heard[0] = 0; msg[0] = 0; waitSince = TimGetSeconds(); scr = S_WAIT;
}

// ask for the description of a new app (1) or a change (2), and act on the button
static void prompt(UInt8 kind, UInt32 creator) {
  UInt8 how = describe(kind == 1 ? "What should the app do?" : "What should change?");
  if (how == 2) listen(kind, creator);
  else if (how == 1 && kind == 1) ask("make\n", creator);
  else if (how == 1) {
    show(creator);
    if (scr == S_APP && saveSource(made[current].id)) ask("change\n", creator);
    else StrCopy(msg, "This app can't be read.");
  }
}

static void pollHeard(void) {
  char *st = readAll(BASE "/status", 200, NULL), *nl;
  if (!st || !StrNCompare(st, "busy", 4)) {
    if (st && StrLen(st) > 5) {
      if ((nl = StrChr(st, '\n')) != NULL) *nl = 0;
      if (StrNCompare(heard, st + 5, sizeof(heard) - 1)) { StrNCopy(heard, st + 5, sizeof(heard) - 1); heard[sizeof(heard) - 1] = 0; draw(); }
    }
    if (st) MemPtrFree(st);
    if (TimGetSeconds() - waitSince > 180) { hearing = 0; show(hearApp); StrCopy(msg, "No answer. Is the helper running?"); draw(); }
    return;
  }
  if ((nl = StrChr(st, '\n')) != NULL) *nl = 0;
  { UInt8 kind = hearing;
    hearing = 0;
    show(hearApp);
    if (!StrNCompare(st, "ok", 2)) {
      char *words = readAll(BASE "/heard.txt", sizeof(say) - 1, NULL);
      if (words) {
        UInt16 n = StrLen(say);
        if (n && n + 2 < sizeof(say)) { say[n++] = ' '; say[n] = 0; }
        StrNCopy(say + n, words, sizeof(say) - 1 - n); say[sizeof(say) - 1] = 0;
        MemPtrFree(words);
      }
    } else { StrNCopy(msg, kStatusText(st), sizeof(msg) - 1); msg[sizeof(msg) - 1] = 0; }
    VFSFileDelete(vol, BASE "/status");
    draw();
    prompt(kind, hearApp);   // back to the text, with what was said added (or as it was, to try again or type)
    draw(); }
  MemPtrFree(st);
}

static void poll(void) {
  char *st = readAll(BASE "/status", 200, NULL), *nl;
  if (!st || !StrNCompare(st, "busy", 4)) {
    if (st) MemPtrFree(st);
    if (TimGetSeconds() - waitSince > 400) { done(); show(0); StrCopy(msg, "No answer. Is the helper running?"); draw(); }
    return;
  }
  if ((nl = StrChr(st, '\n')) != NULL) *nl = 0;
  if (!StrNCompare(st, "ok", 2)) {
    char *code = readAll(BASE "/made.lua", CODE_MAX, NULL);
    UInt32 creator = pending;
    Boolean ok;
    if (!findApp(creator)) forget(creator);   // a new app never starts with what an earlier one left
    ok = code && install(creator, code);
    if (code) MemPtrFree(code);
    done(); show(creator);
    StrCopy(msg, ok ? "Ready. It is in Home too." : "The app could not be installed.");
  } else {
    UInt32 creator = pending;
    char why[120];
    StrNCopy(why, kStatusText(st), sizeof(why) - 1); why[sizeof(why) - 1] = 0;
    done(); show(creator);
    StrCopy(msg, why);
  }
  MemPtrFree(st);
  draw();
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return;
  if (b->id >= 100 && b->id < 100 + MAXA) { current = b->id - 100; scr = S_APP; msg[0] = 0; confirmDel = false; draw(); return; }
  if (b->id == 1) { say[0] = 0; prompt(1, newCreator()); draw(); return; }
  if (b->id == 2) { scr = S_LIST; msg[0] = 0; confirmDel = false; draw(); return; }
  if (b->id == 3) { SysUIAppSwitch(0, made[current].id, sysAppLaunchCmdNormalLaunch, NULL); return; }
  if (b->id == 4) {
    confirmDel = false;
    say[0] = 0; prompt(2, made[current].creator);
    draw(); return;
  }
  if (b->id == 5) {
    if (!confirmDel) { confirmDel = true; draw(); return; }
    forget(made[current].creator);
    DmDeleteDatabase(0, made[current].id);
    confirmDel = false; msg[0] = 0; scan(); scr = S_LIST; draw(); return;
  }
  if (b->id == 6) { VFSFileDelete(vol, BASE "/request"); hearing = 0; done(); show(0); msg[0] = 0; draw(); return; }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  char *p;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  scan();
  scr = S_LIST; msg[0] = 0; pending = 0;
  if ((p = readAll(BASE "/pending", 4, NULL)) != NULL) {   // left while it was being written
    if (StrLen(p) == 4) { pending = ((UInt32)(UInt8)p[0] << 24) | ((UInt32)(UInt8)p[1] << 16) | ((UInt32)(UInt8)p[2] << 8) | (UInt8)p[3]; scr = S_WAIT; waitSince = TimGetSeconds(); }
    MemPtrFree(p);
  }
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (scr == S_WAIT ? 1 : 30) * SysTicksPerSecond());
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
    if (e.eType == nilEvent) { if (scr == S_WAIT) { if (hearing) pollHeard(); else poll(); } continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
