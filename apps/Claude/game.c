// Claude: your Claude sessions on the Kindle. Three views: Sessions (what runs, what needs you), Usage (how
// much of the plan is used) and Activity (one session's recent steps, and a pending permission to allow or
// deny). The data is a text file, /PALM/Claude/feed.txt, written by something on your computer; the app only
// reads it (every 30 seconds) and writes your answers to /PALM/Claude/answers/<id>. Format: docs/CLAUDE-APP.md.
// Without a feed the app shows demo data, marked as such.
#include "resource.h"
#include "common.h"
#include <VFSMgr.h>

#define CREATOR 'KClu'
#define FEED    "/PALM/Claude/feed.txt"
#define ROWH    12
#define MAXS 8
#define MAXU 6
#define MAXE 12

typedef struct { char name[32], state[12], text[48]; UInt8 pct; } Sess;
typedef struct { char label[20], note[32]; UInt8 pct; } Use;
typedef struct { char t[10], kind[10], text[48]; } Ev;
static Sess ss[MAXS]; static UInt16 ns;
static Use us[MAXU]; static UInt16 nu;
static Ev es[MAXE]; static UInt16 ne;
static char dayL[7][3]; static UInt8 dayV[7]; static UInt16 nd;
static char updated[16], plan[16], focus[32];
static char askId[24], askSession[32], askText[96];
static Boolean demo;
static UInt16 tab;   // 0 sessions, 1 usage, 2 activity
static UInt16 vol = 0xffff;

static const char *demoFeed =
  "updated|17:12\nplan|Pro\n"
  "s|kindle-palmos|running|72|Building the ARM release\n"
  "s|Mainhattan|running|35|Writing game.c\n"
  "s|Trip research|needs|0|Waiting for your answer\n"
  "s|Weekly report|done|100|Done 16:40\n"
  "u|Session (5 h)|64|Resets in 1 h 48 min\nu|Week, all models|38|Resets Monday 9:00\nu|Week, Opus|52|\n"
  "d|M|30\nd|T|52\nd|W|44\nd|T|70\nd|F|18\nd|S|8\nd|S|61\n"
  "f|kindle-palmos\n"
  "e|17:12:40|Bash|make ARM release (pass 2)\ne|17:12:05|Edit|dia.c: black ink\ne|17:11:52|Read|grail.c\n"
  "e|17:11:30|Bash|simulator: Graffiti test\ne|17:10:58|Message|Graffiti works now\n"
  "a|demo1|kindle-palmos|Push 3 commits to philffm/kindle-palmos (main)?\n";

static Boolean volume(void) { UInt32 it = vfsIteratorStart; return vol != 0xffff || VFSVolumeEnumerate(&vol, &it) == errNone; }

static char *readFeed(void) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *buf;
  if (!volume() || VFSFileOpen(vol, FEED, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > 16000) size = 16000;
  if ((buf = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, buf, &got); buf[got] = 0; }
  VFSFileClose(f);
  return buf;
}

// split a line at '|' into up to n fields (in place)
static UInt16 fields(char *line, char **out, UInt16 n) {
  UInt16 k = 0;
  out[k++] = line;
  while (*line && k < n) { if (*line == '|') { *line = 0; out[k++] = line + 1; } line++; }
  return k;
}

static void copy(char *dst, const char *src, UInt16 max) { StrNCopy(dst, src, max - 1); dst[max - 1] = 0; }

static UInt32 lastHash;

static Boolean load(void) {   // true when the feed changed
  char *buf = readFeed(), *line, *nl, *f[6];
  UInt32 h = 2166136261UL;
  demo = buf == NULL;
  if (demo) { buf = MemPtrNew(StrLen(demoFeed) + 1); StrCopy(buf, demoFeed); }
  { const char *p; for (p = buf; *p; p++) h = (h ^ (UInt8)*p) * 16777619UL; }
  if (h == lastHash) { MemPtrFree(buf); return false; }
  lastHash = h;
  ns = nu = ne = nd = 0;
  updated[0] = plan[0] = focus[0] = askId[0] = 0;
  for (line = buf; line && *line; line = nl) {
    UInt16 k;
    nl = StrChr(line, '\n');
    if (nl) *nl++ = 0;
    if (line[0] && line[StrLen(line) - 1] == '\r') line[StrLen(line) - 1] = 0;
    k = fields(line, f, 6);
    if (!StrCompare(f[0], "updated") && k > 1) copy(updated, f[1], sizeof(updated));
    else if (!StrCompare(f[0], "plan") && k > 1) copy(plan, f[1], sizeof(plan));
    else if (!StrCompare(f[0], "f") && k > 1) copy(focus, f[1], sizeof(focus));
    else if (!StrCompare(f[0], "s") && k >= 5 && ns < MAXS) {
      copy(ss[ns].name, f[1], 32); copy(ss[ns].state, f[2], 12); ss[ns].pct = (UInt8)StrAToI(f[3]); copy(ss[ns].text, f[4], 48); ns++;
    } else if (!StrCompare(f[0], "u") && k >= 3 && nu < MAXU) {
      copy(us[nu].label, f[1], 20); us[nu].pct = (UInt8)StrAToI(f[2]); copy(us[nu].note, k > 3 ? f[3] : "", 32); nu++;
    } else if (!StrCompare(f[0], "d") && k >= 3 && nd < 7) {
      copy(dayL[nd], f[1], 3); dayV[nd] = (UInt8)StrAToI(f[2]); nd++;
    } else if (!StrCompare(f[0], "e") && k >= 4 && ne < MAXE) {
      copy(es[ne].t, f[1], 10); copy(es[ne].kind, f[2], 10); copy(es[ne].text, f[3], 48); ne++;
    } else if (!StrCompare(f[0], "a") && k >= 4) {
      copy(askId, f[1], sizeof(askId)); copy(askSession, f[2], sizeof(askSession)); copy(askText, f[3], sizeof(askText));
    }
  }
  MemPtrFree(buf);
  if (askId[0] && volume()) {   // already answered here: don't ask again
    char p[64];
    FileRef fr;
    StrPrintF(p, "/PALM/Claude/answers/%s", askId);
    if (VFSFileOpen(vol, p, vfsModeRead, &fr) == errNone) { VFSFileClose(fr); askId[0] = 0; }
  }
  return true;
}

static void answer(Boolean allow) {
  char p[64];
  FileRef f;
  UInt32 put;
  if (!askId[0]) return;
  if (!demo && volume()) {
    VFSDirCreate(vol, "/PALM/Claude");
    VFSDirCreate(vol, "/PALM/Claude/answers");
    StrPrintF(p, "/PALM/Claude/answers/%s", askId);
    VFSFileDelete(vol, p);
    if (VFSFileCreate(vol, p) == errNone && VFSFileOpen(vol, p, vfsModeWrite, &f) == errNone) {
      VFSFileWrite(f, allow ? 6 : 5, allow ? "allow\n" : "deny\n", &put);
      VFSFileClose(f);
    }
  }
  askId[0] = 0;
}

// ------------------------------------------------------------------ drawing
static void bar(Coord x, Coord y, Coord w, Coord h, UInt8 pct) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  WinDrawRectangleFrame(simpleFrame, &r);
  if (pct) { RctSetRectangle(&r, x, y, (Coord)((Int32)w * (pct > 100 ? 100 : pct) / 100), h); WinDrawRectangle(&r, 0); }
}

static void rule(Coord y) { RectangleType r; RctSetRectangle(&r, 2, y, gW - 4, 1); WinDrawRectangle(&r, 0); }
static void dots(Coord y) { Coord x; for (x = 2; x < gW - 2; x += 2) WinDrawPixel(x, y); }

static void drawSessions(void) {
  UInt16 i, running = 0, needs = 0;
  Coord y = 14;
  char t[48];
  for (i = 0; i < ns; i++) { if (!StrCompare(ss[i].state, "running")) running++; if (!StrCompare(ss[i].state, "needs")) needs++; }
  StrPrintF(t, "%u running, %u need%s you", running, needs, needs == 1 ? "s" : "");
  G_Text(t, 2, y, boldFont, false);
  y += 13;
  rule(y - 1);
  for (i = 0; i < ns && y < gH - 40; i++) {
    const char *st = !StrCompare(ss[i].state, "needs") ? "needs you" : ss[i].state;
    Coord w = G_TextW(st, stdFont) + 6;
    RectangleType r;
    G_Text(ss[i].name, 2, y + 1, boldFont, false);
    RctSetRectangle(&r, gW - 3 - w, y + 1, w, 11);
    if (!StrCompare(ss[i].state, "needs")) { WinDrawRectangle(&r, 4); G_Text(st, gW - w, y + 1, stdFont, true); }
    else { WinDrawRectangleFrame(roundFrame, &r); G_Text(st, gW - w, y + 1, stdFont, false); }
    G_Text(ss[i].text, 2, y + 13, stdFont, false);
    y += 25;
    if (!StrCompare(ss[i].state, "running")) { bar(2, y, gW - 4, 4, ss[i].pct); y += 7; }
    dots(y);
    y += 3;
  }
}

static void drawUsage(void) {
  UInt16 i;
  Coord y = 14, x, bw;
  char t[32];
  for (i = 0; i < nu && y < gH - 60; i++) {
    StrPrintF(t, "%s %u%%", us[i].label, us[i].pct);
    G_Text(t, 2, y, boldFont, false);
    if (us[i].note[0]) G_Text(us[i].note, gW - 3 - G_TextW(us[i].note, stdFont), y, stdFont, false);
    bar(2, y + 12, gW - 4, 6, us[i].pct);
    y += 22;
  }
  if (nd && y + 50 <= gH - 14) {
    UInt8 max = 1;
    Coord base = gH - 27, h = base - y - 16;
    if (h > 40) h = 40;
    for (i = 0; i < nd; i++) if (dayV[i] > max) max = dayV[i];
    rule(y);
    G_Text("Last 7 days", 2, y + 2, boldFont, false);
    bw = (gW - 4) / nd;
    for (i = 0; i < nd; i++) {
      RectangleType r;
      Coord bh = (Coord)((Int32)h * dayV[i] / max);
      x = 2 + i * bw;
      RctSetRectangle(&r, x + 2, base - bh, bw - 4, bh);
      if (i == nd - 1) WinDrawRectangle(&r, 0); else WinDrawRectangleFrame(simpleFrame, &r);
      G_Text(dayL[i], x + (bw - G_TextW(dayL[i], stdFont)) / 2, base + 1, stdFont, false);
    }
  }
}

static void drawActivity(void) {
  FormType *frm = FrmGetActiveForm();
  Coord y = 14;
  UInt16 i;
  if (askId[0]) {
    RectangleType r;
    RctSetRectangle(&r, 3, y, gW - 6, 54);
    WinDrawRectangleFrame(boldRoundFrame, &r);
    G_Text("Permission needed", 7, y + 2, boldFont, false);
    G_Text(askSession, gW - 7 - G_TextW(askSession, stdFont), y + 2, stdFont, false);
    { const char *p = askText; Coord yy = y + 14; FntSetFont(stdFont);
      while (*p && yy < y + 38) { Int16 len = StrLen(p), cw = gW - 16, n = len; Boolean fits;
        FntCharsInWidth(p, &cw, &n, &fits);
        if (n < len) { Int16 k = n; while (k > 0 && p[k] != ' ') k--; if (k > 0) n = k; }
        WinDrawChars(p, n, 7, yy); p += n; while (*p == ' ') p++; yy += 11; } }
    FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, AllowBtn), 7, y + 39);
    FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, DenyBtn), 52, y + 39);
    FrmShowObject(frm, FrmGetObjectIndex(frm, AllowBtn));
    FrmShowObject(frm, FrmGetObjectIndex(frm, DenyBtn));
    y += 58;
  }
  G_Text(focus[0] ? focus : "Activity", 2, y, boldFont, false);
  y += 12;
  rule(y - 1);
  for (i = 0; i < ne && y < gH - 26; i++) {
    G_Text(es[i].t, 2, y, stdFont, false);
    G_Text(es[i].kind, 46, y, boldFont, false);
    G_Text(es[i].text, 102, y, stdFont, false);
    dots(y + 11);
    y += 12;
  }
}

static void draw(void) {
  FormType *frm = FrmGetActiveForm();
  char t[32];
  G_FitForm();
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, TabUsage), 46, gH - 13);
  FrmSetObjectPosition(frm, FrmGetObjectIndex(frm, TabActivity), 81, gH - 13);
  FrmHideObject(frm, FrmGetObjectIndex(frm, AllowBtn));
  FrmHideObject(frm, FrmGetObjectIndex(frm, DenyBtn));
  FrmSetControlGroupSelection(frm, 1, tab == 0 ? NewButton : tab == 1 ? TabUsage : TabActivity);
  G_Clear();
  StrPrintF(t, "%s%s", demo ? "Demo " : "", tab == 1 && plan[0] ? plan : updated);
  G_Text(t, gW - 3 - G_TextW(t, boldFont), 1, boldFont, false);
  if (askId[0] && tab != 2) {   // a pending permission shows in the title on every view; tap it
    Coord w = G_TextW("Needs you", boldFont) + 6, x = gW - 8 - G_TextW(t, boldFont) - w;
    RectangleType r;
    RctSetRectangle(&r, x, 1, w, 11);
    WinDrawRectangle(&r, 4);
    G_Text("Needs you", x + 3, 1, boldFont, true);
  }
  if (tab == 0) drawSessions(); else if (tab == 1) drawUsage(); else drawActivity();
}

static Boolean MainHandler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: case frmUpdateEvent: case winDisplayChangedEvent:
      draw();
      return true;
    case ctlSelectEvent:
      switch (e->data.ctlSelect.controlID) {
        case NewButton: tab = 0; draw(); return true;
        case TabUsage: tab = 1; draw(); return true;
        case TabActivity: tab = 2; draw(); return true;
        case AllowBtn: answer(true); draw(); return true;
        case DenyBtn: answer(false); draw(); return true;
      }
      break;
    case penDownEvent:
      if (tab != 2 && askId[0] && e->screenY < 13 && e->screenX > gW / 3) { tab = 2; draw(); return true; }
      break;
    case menuEvent:
      switch (e->data.menu.itemID) {
        case refreshCmd: lastHash = 0; load(); draw(); return true;
        case feedCmd: FrmAlert(FeedAlert); return true;
        case aboutCmd: FrmAlert(AboutAlert); return true;
      }
      break;
    default:
      break;
  }
  return false;
}

static Boolean AppHandleEvent(EventType *e) {
  if (e->eType == frmLoadEvent) {
    FormType *frm = FrmInitForm(e->data.frmLoad.formID);
    FrmSetActiveForm(frm);
    FrmSetEventHandler(frm, MainHandler);
    return true;
  }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  Err err;
  UInt16 size = sizeof(tab);
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  PrefGetAppPreferences(CREATOR, 0, &tab, &size, true);
  if (tab > 2) tab = 0;
  load();
  FrmGotoForm(MainForm);
  do {
    EvtGetEvent(&e, SysTicksPerSecond() * 30);
    if (e.eType == nilEvent) { if (load()) draw(); continue; }   // redraw only when the feed changed (e-ink)
    if (SysHandleEvent(&e)) continue;
    if (MenuHandleEvent(NULL, &e, &err)) continue;
    if (AppHandleEvent(&e)) continue;
    FrmDispatchEvent(&e);
  } while (e.eType != appStopEvent);
  PrefSetAppPreferences(CREATOR, 0, 1, &tab, sizeof(tab), true);
  FrmCloseAllForms();
  return 0;
}
