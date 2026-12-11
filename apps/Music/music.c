// Music: a remote for MPD (design "Music A", with the queue as a second page). mpd.sh (started by run.sh) talks
// to MPD while this app is open; the address stays in /mnt/us/mpd.conf.
// Files in /PALM/Music: active (exists while open), now ("key: value" from MPD), queue ("pos|title|artist|s"),
// status ("ok", "setup" or "error ..."), request (commands for mpd.sh).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kmpd'
#define BASE "/PALM/Music"
#define MAXQ 100

typedef struct { char title[40], artist[32]; UInt16 secs; } QItem;
static QItem queue[MAXQ];
static UInt16 nq, qpage, qpages;
static UInt16 vol = 0xffff;
static char state[12], title[64], artist[48], album[48], status[64], sig[160];
static Int16 volume = -1, song = -1;
static UInt32 elapsed, duration;
static Boolean showQueue;
static Coord progY = -1;          // where the progress bar is, for its own small update
static UInt32 progAt;
static Coord qTop, qRowH = 48;

// ------------------------------------------------------------------ files
static char *readAll(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static void active(Boolean on) {
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (on) VFSFileCreate(vol, BASE "/active"); else VFSFileDelete(vol, BASE "/active");
}
static void send(const char *cmd) {   // appended: mpd.sh runs them within 3 seconds
  FileRef f;
  UInt32 size = 0;
  if (VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(cmd), cmd, NULL);
  VFSFileClose(f);
}
static UInt32 num(const char *s) { UInt32 v = 0; while (*s >= '0' && *s <= '9') v = v * 10 + (*s++ - '0'); return v; }

// "key: value" -> value into out
static void value(const char *data, const char *key, char *out, UInt16 max) {
  char k[24];
  const char *p;
  UInt16 i = 0;
  out[0] = 0;
  StrPrintF(k, "%s: ", key);
  for (p = data; p && *p; ) {
    if (!StrNCompare(p, k, StrLen(k))) {
      p += StrLen(k);
      while (*p && *p != '\n' && i < max - 1) out[i++] = *p++;
      out[i] = 0;
      return;
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
}

static Boolean load(void) {   // true when something changed
  char *now = readAll(BASE "/now"), *st = readAll(BASE "/status"), v[24], newSig[160];
  { const char *el = now ? StrStr(now, "elapsed: ") : NULL;   // the seconds tick: not a reason to redraw all
    UInt32 n1 = el ? (UInt32)(el - now) : (now ? StrLen(now) : 0);
    StrNCopy(newSig, now ? now : "", n1 < sizeof(newSig) - 20 ? n1 + 1 : sizeof(newSig) - 20); newSig[n1 < sizeof(newSig) - 20 ? n1 : sizeof(newSig) - 21] = 0;
    StrNCat(newSig, "|", sizeof(newSig) - 1); StrNCat(newSig, st ? st : "", sizeof(newSig) - 1); }
  newSig[sizeof(newSig) - 1] = 0;
  { char *q = readAll(BASE "/queue");   // the queue, when it changed too
    if (q) { UInt16 l = StrLen(q); StrPrintF(v, "|%u", l); StrNCat(newSig, v, sizeof(newSig) - 1); }
    if (q && StrCompare(newSig, sig)) {
      char *p = q;
      nq = 0;
      while (*p && nq < MAXQ) {
        char *f[4];
        UInt16 k = 0;
        f[0] = p;
        while (*p && *p != '\n') { if (*p == '|' && k < 3) { *p = 0; f[++k] = p + 1; } p++; }
        if (*p) *p++ = 0;
        if (k < 3) continue;
        StrNCopy(queue[nq].title, f[1], sizeof(queue[nq].title) - 1); queue[nq].title[sizeof(queue[nq].title) - 1] = 0;
        StrNCopy(queue[nq].artist, f[2], sizeof(queue[nq].artist) - 1); queue[nq].artist[sizeof(queue[nq].artist) - 1] = 0;
        queue[nq].secs = (UInt16)num(f[3]);
        nq++;
      }
    }
    if (q) MemPtrFree(q); }
  if (!StrCompare(newSig, sig)) {
    value(now, "elapsed", v, sizeof(v)); elapsed = num(v);
    if (now) MemPtrFree(now); if (st) MemPtrFree(st); return false; }
  StrCopy(sig, newSig);
  status[0] = 0;
  if (st) { Char *nl = StrChr(st, '\n'); if (nl) *nl = 0; StrNCopy(status, st, sizeof(status) - 1); status[sizeof(status) - 1] = 0; }
  value(now, "state", state, sizeof(state));
  value(now, "Title", title, sizeof(title));
  if (!title[0]) value(now, "Name", title, sizeof(title));
  if (!title[0]) { value(now, "file", title, sizeof(title)); }
  value(now, "Artist", artist, sizeof(artist));
  value(now, "Album", album, sizeof(album));
  value(now, "volume", v, sizeof(v)); volume = v[0] ? (Int16)num(v) : -1;
  value(now, "song", v, sizeof(v)); song = v[0] ? (Int16)num(v) : -1;
  value(now, "elapsed", v, sizeof(v)); elapsed = num(v);
  value(now, "duration", v, sizeof(v)); duration = num(v);
  if (now) MemPtrFree(now);
  if (st) MemPtrFree(st);
  return true;
}

// ------------------------------------------------------------------ screen
static void mmss(UInt32 s, char *out) { StrPrintF(out, "%lu:%02lu", s / 60, s % 60); }

static void centerText(const char *s, Coord y, FontID f) {
  FontID old = FntSetFont(f);
  Coord w = FntCharsWidth(s, StrLen(s));
  if (w > W - 24) { WinDrawTruncChars(s, StrLen(s), 12, y, W - 24); }
  else WinDrawChars(s, StrLen(s), (W - w) / 2, y);
  FntSetFont(old);
}

static void drawNow(void) {
  Coord y = KTITLE + 20, x, bw;
  char a[16], b[16], line[100];
  KButton *k;
  // a record sleeve with a note
  kFrame(W / 2 - 55, y, 110, 110, 4);
  { Coord cx = W / 2, cy = y + 55;
    kFill(cx - 26, cy + 18, 20, 16, true); kFill(cx + 8, cy + 10, 20, 16, true);
    kFill(cx - 10, cy - 30, 5, 58, true); kFill(cx + 24, cy - 38, 5, 58, true); kFill(cx - 10, cy - 38, 39, 8, true); }
  y += 124;
  if (!StrCompare(status, "setup")) {
    centerText("Not set up yet:", y, boldFont);
    centerText("Menu > Set up... says how.", y + 28, stdFont);
    return;
  }
  if (!StrNCompare(status, "error", 5)) { centerText("MPD didn't answer.", y, boldFont); centerText(status + 7, y + 28, stdFont); return; }
  centerText(state[0] ? (title[0] ? title : "Nothing playing") : "Asking MPD...", y, largeBoldFont);
  StrPrintF(line, "%s%s%s", artist, artist[0] && album[0] ? " \xB7 " : "", album);
  centerText(line, y + 34, stdFont);
  y += 60;
  // progress
  progY = y; progAt = TimGetSeconds();
  bw = W - 80;
  kFrame(40, y, bw, 12, 2);
  if (duration) kFill(42, y + 2, (Coord)((UInt32)(bw - 4) * (elapsed > duration ? duration : elapsed) / duration), 8, true);
  mmss(elapsed, a); mmss(duration, b);
  StrPrintF(line, "%s / %s", a, b);
  centerText(duration ? line : a, y + 18, stdFont);
  y += 44;
  // transport: previous, play/pause, next
  x = W / 2 - 150;
  k = kAdd(1, "|<", x, y, 90, 50); kDrawButton(k, largeBoldFont);
  k = kAdd(2, !StrCompare(state, "play") ? "Pause" : "Play", x + 105, y, 90, 50); k->inv = true; kDrawButton(k, boldFont);
  k = kAdd(3, ">|", x + 210, y, 90, 50); kDrawButton(k, largeBoldFont);
  y += 60;
  // volume: - bar +
  if (volume >= 0) {
    k = kAdd(4, "-", 20, y, 50, 40); kDrawButton(k, largeBoldFont);
    kFrame(84, y + 14, W - 168, 14, 2);
    kFill(86, y + 16, (Coord)((Int32)(W - 172) * volume / 100), 10, true);
    k = kAdd(5, "+", W - 70, y, 50, 40); kDrawButton(k, largeBoldFont);
  } else centerText("Volume: set by the player", y + 10, stdFont);
}

static UInt16 perPage(void) { return (UInt16)((H - qTop - 50) / qRowH); }

static void drawProgress(void) {   // every 15 s while playing: only the bar and the times
  char a[16], b[16], line[40];
  Coord y = progY, bw = W - 80;
  kFill(40, y, bw, 40, false);
  kFrame(40, y, bw, 12, 2);
  if (duration) kFill(42, y + 2, (Coord)((UInt32)(bw - 4) * (elapsed > duration ? duration : elapsed) / duration), 8, true);
  mmss(elapsed, a); mmss(duration, b);
  StrPrintF(line, "%s / %s", a, b);
  centerText(duration ? line : a, y + 18, stdFont);
  progAt = TimGetSeconds();
}

static void drawQueue(void) {
  UInt16 i, pp;
  Coord y;
  char t[12], line[100];
  qTop = KTITLE + 10;
  pp = perPage();
  qpages = nq ? (nq + pp - 1) / pp : 1;
  if (qpage >= qpages) qpage = qpages - 1;
  y = qTop;
  if (nq == 0) kText("The queue is empty.", 16, y + 10, stdFont, false);
  for (i = qpage * pp; i < nq && i < (qpage + 1) * pp; i++) {
    Boolean cur = (Int16)i == song;
    Coord x;
    if (cur) kFill(8, y + 2, 10, qRowH - 6, true);
    FntSetFont(cur ? boldFont : stdFont);
    WinDrawTruncChars(queue[i].title, StrLen(queue[i].title), 26, y + 4, W - 110);
    mmss(queue[i].secs, t);
    kText(t, W - 16 - kTextW(t, stdFont), y + 4, stdFont, false);
    StrCopy(line, queue[i].artist);
    kText(line, 26, y + 24, stdFont, false);
    for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y + qRowH - 2);
    y += qRowH;
  }
  if (qpages > 1) {
    KButton *b;
    char pg[12];
    b = kAdd(201, "<", W - 170, H - 42, 40, 34); kDrawButton(b, boldFont);
    StrPrintF(pg, "%u/%u", qpage + 1, qpages); kText(pg, W - 122, H - 36, boldFont, false);
    b = kAdd(202, ">", W - 56, H - 42, 40, 34); kDrawButton(b, boldFont);
  }
}

static void draw(void) {
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  progY = -1;
  kTitle(showQueue ? "Queue" : "Music", showQueue ? NULL : (!StrCompare(state, "play") ? "playing" : !StrCompare(state, "pause") ? "paused" : NULL));
  if (showQueue) drawQueue(); else drawNow();
  b = kAdd(200, showQueue ? "Now playing" : "Queue", 8, H - 42, showQueue ? 140 : 100, 34);
  kDrawButton(b, boldFont);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char cmd[24];
  if (b) {
    switch (b->id) {
      case 1: send("previous\n"); break;
      case 2: send(!StrCompare(state, "play") ? "pause\n" : "play\n"); StrCopy(state, !StrCompare(state, "play") ? "pause" : "play"); draw(); break;
      case 3: send("next\n"); break;
      case 4: case 5:
        volume += b->id == 4 ? -5 : 5;
        if (volume < 0) volume = 0;
        if (volume > 100) volume = 100;
        StrPrintF(cmd, "volume %d\n", volume);
        send(cmd);
        draw();
        break;
      case 200: showQueue = !showQueue; draw(); break;
      case 201: if (qpage) qpage--; draw(); break;
      case 202: if (qpage + 1 < qpages) qpage++; draw(); break;
    }
    return;
  }
  if (showQueue && y >= qTop && y < qTop + perPage() * qRowH) {   // play that song
    UInt16 i = qpage * perPage() + (y - qTop) / qRowH;
    if (i < nq) { StrPrintF(cmd, "playpos %u\n", i); send(cmd); song = (Int16)i; draw(); }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  active(true);
  load();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 3 * SysTicksPerSecond());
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
    if (e.eType == nilEvent) {   // e-ink: a full redraw only when MPD's state changed
      if (load()) draw();
      else if (!showQueue && progY >= 0 && !StrCompare(state, "play") && TimGetSeconds() - progAt >= 15) drawProgress();
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == setupCmd) kAlert(SetupAlert);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  active(false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
