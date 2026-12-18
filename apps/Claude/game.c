// Claude: Claude on the Kindle, through the Claude bridge on your computer (bridge/ in this repository).
// Four views: Chat (talk with Claude), Sessions (your Claude Code sessions: what runs, what needs you, and
// "Away from the desk", which sends their permission requests here), Activity (one session's steps and a
// pending permission to Allow or Deny) and Usage. claude.sh does the network: the app reads
// /PALM/Claude/feed.txt and status, and writes request, say.txt and answers/<id>. Format: docs/CLAUDE-APP.md.
#include "resource.h"
#include "../kui.h"

#define CREATOR 'KClu'
#define BASE    "/PALM/Claude"
#define MAXS 8
#define MAXU 6
#define MAXE 12
#define MAXM 30
#define MAXL 400

typedef struct { char name[32], state[12], text[48]; } Sess;
typedef struct { char label[20], note[32]; UInt8 pct; } Use;
typedef struct { char t[10], kind[10], text[64]; } Ev;
typedef struct { Boolean you; char *text; } Msg;
static Sess ss[MAXS]; static UInt16 ns;
static Use us[MAXU]; static UInt16 nu;
static Ev es[MAXE]; static UInt16 ne;
static Msg ms[MAXM]; static UInt16 nm;
static char *feed;                       // the feed as read; chat texts point into it
static char dayL[7][3]; static UInt16 dayV[7]; static UInt16 nd;
static char updated[16], focus[32], status[96];
static char askId[24], askSession[32], askText[100];
static Boolean away, busy, sending;
static UInt16 vol = 0xffff;
static struct { UInt16 tab; } prefs;     // 0 chat, 1 sessions, 2 activity, 3 usage
static Int16 scroll;                     // chat: lines up from the newest

// ------------------------------------------------------------------ files
static char *readAll(const char *path, UInt32 max) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *buf;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > max) size = max;
  if ((buf = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, buf, &got); buf[got] = 0; }
  VFSFileClose(f);
  return buf;
}
static void writeFile(const char *path, const char *text) {
  FileRef f;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) == errNone && VFSFileOpen(vol, path, vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, StrLen(text), text, NULL);
    VFSFileClose(f);
  }
}
static void request(const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  if (VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}

static UInt16 fields(char *line, char **out, UInt16 n) {   // split at '|', in place
  UInt16 k = 0;
  out[k++] = line;
  while (*line && k < n) { if (*line == '|') { *line = 0; out[k++] = line + 1; } line++; }
  return k;
}
static void copy(char *dst, const char *src, UInt16 max) { StrNCopy(dst, src, max - 1); dst[max - 1] = 0; }
static void unescape(char *s) {   // the bridge writes newlines in chat text as "\n"
  char *o = s;
  for (; *s; s++) { if (s[0] == '\\' && s[1] == 'n') { *o++ = '\n'; s++; } else *o++ = *s; }
  *o = 0;
}

static UInt32 lastHash;
static char lastStatus[96];
static Boolean load(void) {   // true when something on screen changed
  char *buf = readAll(BASE "/feed.txt", 24000), *line, *nl, *f[5];
  UInt32 h = 2166136261UL;
  { char st[96]; FileRef fr; UInt32 got = 0; st[0] = 0;
    if (VFSFileOpen(vol, BASE "/status", vfsModeRead, &fr) == errNone) { VFSFileRead(fr, sizeof(st) - 1, st, &got); st[got] = 0; VFSFileClose(fr); }
    if ((line = StrChr(st, '\n')) != NULL) *line = 0;
    copy(status, st, sizeof(status)); }
  if (buf) { const char *p; for (p = buf; *p; p++) h = (h ^ (UInt8)*p) * 16777619UL; }
  if (h == lastHash && !StrCompare(status, lastStatus)) { if (buf) MemPtrFree(buf); return false; }
  copy(lastStatus, status, sizeof(lastStatus));
  if (h != lastHash) { scroll = 0; sending = false; }
  lastHash = h;
  if (feed) MemPtrFree(feed);
  feed = buf;
  ns = nu = ne = nd = nm = 0;
  updated[0] = focus[0] = askId[0] = 0;
  away = busy = false;
  for (line = feed; line && *line; line = nl) {
    UInt16 k;
    nl = StrChr(line, '\n');
    if (nl) *nl++ = 0;
    if (line[0] && line[StrLen(line) - 1] == '\r') line[StrLen(line) - 1] = 0;
    k = fields(line, f, 5);
    if (!StrCompare(f[0], "updated") && k > 1) copy(updated, f[1], sizeof(updated));
    else if (!StrCompare(f[0], "away") && k > 1) away = f[1][0] == '1';
    else if (!StrCompare(f[0], "busy") && k > 1) busy = f[1][0] == '1';
    else if (!StrCompare(f[0], "f") && k > 1) copy(focus, f[1], sizeof(focus));
    else if (!StrCompare(f[0], "s") && k >= 5 && ns < MAXS) {
      copy(ss[ns].name, f[1], 32); copy(ss[ns].state, f[2], 12); copy(ss[ns].text, f[4], 48); ns++;
    } else if (!StrCompare(f[0], "u") && k >= 3 && nu < MAXU) {
      copy(us[nu].label, f[1], 20); us[nu].pct = (UInt8)StrAToI(f[2]); copy(us[nu].note, k > 3 ? f[3] : "", 32); nu++;
    } else if (!StrCompare(f[0], "d") && k >= 3 && nd < 7) {
      copy(dayL[nd], f[1], 3); dayV[nd] = (UInt16)StrAToI(f[2]); nd++;
    } else if (!StrCompare(f[0], "e") && k >= 4 && ne < MAXE) {
      copy(es[ne].t, f[1], 10); copy(es[ne].kind, f[2], 10); copy(es[ne].text, f[3], 64); ne++;
    } else if (!StrCompare(f[0], "a") && k >= 4) {
      copy(askId, f[1], sizeof(askId)); copy(askSession, f[2], sizeof(askSession)); copy(askText, f[3], sizeof(askText));
    } else if (!StrCompare(f[0], "m") && k >= 3) {
      if (nm == MAXM) { MemMove(ms, ms + 1, sizeof(Msg) * (MAXM - 1)); nm--; }
      ms[nm].you = !StrCompare(f[1], "you");
      if (k > 3) f[2][StrLen(f[2])] = '|';   // a '|' in the text: put it back
      unescape(f[2]);
      ms[nm++].text = f[2];
    }
  }
  if (askId[0]) {   // answered here already: don't ask again
    char p[64]; FileRef fr;
    StrPrintF(p, BASE "/answers/%s", askId);
    if (VFSFileOpen(vol, p, vfsModeRead, &fr) == errNone) { VFSFileClose(fr); askId[0] = 0; }
  }
  return true;
}
static Boolean connected(void) { return StrCompare(status, "setup") && (feed || StrNCompare(status, "error", 5)); }

static void answer(Boolean allow) {
  char p[64];
  if (!askId[0]) return;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE); VFSDirCreate(vol, BASE "/answers");
  StrPrintF(p, BASE "/answers/%s", askId);
  writeFile(p, allow ? "allow\n" : "deny\n");
  askId[0] = 0;
}

// ------------------------------------------------------------------ dialogs
static Boolean askFor(UInt16 formId, const char *label, char *out, UInt16 max) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(formId);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, formId == SayForm ? SayField : TextField));
  if (label) FrmCopyLabel(frm, TextLabel, label);
  PINSetInputAreaState(pinInputAreaOpen);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, formId == SayForm ? SayField : TextField));
  r = FrmDoDialog(frm);
  out[0] = 0;
  if (r == TextOK || r == SayOK) { const char *s = FldGetTextPtr(fld); StrNCopy(out, s ? s : "", max - 1); out[max - 1] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return (r == TextOK || r == SayOK) && out[0];
}
static void connect(void) {
  char addr[64], tok[48], line[128];
  if (!askFor(TextForm, "Bridge address (e.g. 100.64.1.2:8765):", addr, sizeof(addr))) return;
  if (!askFor(TextForm, "Token (python3 install.py shows it):", tok, sizeof(tok))) return;
  StrPrintF(line, "setup %s %s", addr, tok);
  request(line);
  MemSet(tok, sizeof(tok), 0); MemSet(line, sizeof(line), 0);
  StrCopy(status, "busy checking");
}
static void compose(void) {
  static char text[1000];
  if (busy || sending) return;
  if (!askFor(SayForm, NULL, text, sizeof(text))) return;
  writeFile(BASE "/say.txt", text);
  request("say");
  sending = true;
  scroll = 0;
}

// ------------------------------------------------------------------ drawing
static void dots(Coord x0, Coord x1, Coord y) { Coord x; for (x = x0; x < x1; x += 6) kFill(x, y, 2, 2, true); }
static void pill(const char *t, Coord xr, Coord y, Boolean filled) {   // a rounded label ending at xr
  KButton *b;
  Coord w = kTextW(t, boldFont) + 18;
  b = kAdd(0, t, xr - w, y, w, 28);
  b->on = filled;
  kDrawButton(b, boldFont);
  nkb--;   // only drawn, not a button
}
static Coord wrapText(const char *t, Coord x, Coord y, Coord w, FontID f, Coord maxY) {
  FontID old = FntSetFont(f);
  Coord lh = FntLineHeight();
  while (*t && y + lh <= maxY) {
    UInt16 k = FntWordWrap(t, w), n = k;
    if (!k) break;
    while (n && (t[n - 1] == ' ' || t[n - 1] == '\n')) n--;
    WinDrawChars(t, n, x, y);
    t += k; y += lh;
  }
  FntSetFont(old);
  return y;
}

#define TABY (H - 40)
static void drawTabs(void) {
  static const char *labels[4] = { "Chat", "Sessions", "Activity", "Usage" };
  Coord w = (W - 12 - 3 * 6) / 4, i;
  for (i = 0; i < 4; i++) {
    KButton *b = kAdd(10 + i, labels[i], 6 + i * (w + 6), TABY, w, 34);
    b->on = prefs.tab == i;
    kDrawButton(b, boldFont);
  }
}

// the chat: messages laid out as lines, the newest at the bottom; the page keys scroll
typedef struct { const char *p; UInt16 n; UInt8 kind; } Line;   // kind 0 text, 1 "You", 2 "Claude", 3 gap
static Line ln[MAXL];
static UInt16 nl;
static void layout(Coord w) {
  UInt16 i;
  nl = 0;
  FntSetFont(stdFont);
  for (i = 0; i < nm && nl < MAXL - 4; i++) {
    const char *t = ms[i].text;
    ln[nl].p = ms[i].you ? "You" : "Claude"; ln[nl].n = ms[i].you ? 3 : 6; ln[nl++].kind = ms[i].you ? 1 : 2;
    if (!*t) { ln[nl].p = busy ? "..." : "(nothing)"; ln[nl].n = StrLen(ln[nl].p); ln[nl++].kind = 0; }
    while (*t && nl < MAXL - 2) {
      UInt16 k = FntWordWrap(t, w - (ms[i].you ? 40 : 0)), n = k;
      if (!k) break;
      while (n && (t[n - 1] == ' ' || t[n - 1] == '\n')) n--;
      ln[nl].p = t; ln[nl].n = n; ln[nl++].kind = ms[i].you ? 4 : 0;
      t += k;
      while (*t == ' ') t++;
    }
    ln[nl].p = ""; ln[nl].n = 0; ln[nl++].kind = 3;
  }
}
static void drawChat(Coord top) {
  Coord bottom = TABY - 52, lh, y, rows, first, i;
  KButton *b;
  FntSetFont(stdFont);
  lh = FntLineHeight();
  layout(W - 24);
  rows = (bottom - top) / lh;
  if (scroll > (Int16)nl - rows) scroll = nl > (UInt16)rows ? nl - rows : 0;
  if (scroll < 0) scroll = 0;
  first = nl > (UInt16)rows ? nl - rows - scroll : 0;
  if (!nm) {
    y = wrapText("Talk with Claude here. It answers from your computer, through the bridge, with your Claude Code sign-in.",
                 12, top + 10, W - 24, stdFont, bottom);
    wrapText("Tap the line below to write.", 12, y + 10, W - 24, stdFont, bottom);
  }
  y = top;
  for (i = first; i < (Coord)nl && i < first + rows; i++, y += lh) {
    Line *l = &ln[i];
    if (l->kind == 1) kText("You", W - 12 - kTextW("You", boldFont), y, boldFont, false);
    else if (l->kind == 2) kText("Claude", 12, y, boldFont, false);
    else if (l->kind == 4) { FntSetFont(stdFont); WinDrawChars(l->p, l->n, W - 12 - FntCharsWidth(l->p, l->n), y); }
    else if (l->kind == 0) { FntSetFont(stdFont); WinDrawChars(l->p, l->n, 12, y); }
  }
  if (scroll > 0) kText("more below: page down", W / 2 - kTextW("more below: page down", stdFont) / 2, bottom - lh, stdFont, true);
  // the line to write on
  if (!StrNCompare(status, "call ", 5)) {   // on the phone with Claude: what is going on, and hang up
    b = kAdd(0, status + 5, 6, TABY - 46, W - 134, 38); b->on = true; kDrawButton(b, boldFont); nkb--;
    b = kAdd(33, "Hang up", W - 122, TABY - 46, 116, 38); b->inv = true; kDrawButton(b, boldFont);
    return;
  }
  if (!StrNCompare(status, "busy ", 5)) {   // recording: claude.sh says what is going on, with a level
    b = kAdd(0, status + 5, 6, TABY - 46, W - 12, 38); b->on = true; kDrawButton(b, boldFont); nkb--;
    return;
  }
  b = kAdd(30, busy ? "Claude is writing..." : sending ? "Sending..." : "Write to Claude...", 6, TABY - 46, W - 184, 38);
  kDrawButton(b, busy || sending ? boldFont : stdFont);
  b = kAdd(31, "Mic", W - 172, TABY - 46, 76, 38); kDrawButton(b, boldFont);
  b = kAdd(32, "Call", W - 90, TABY - 46, 84, 38); b->inv = true; kDrawButton(b, boldFont);
}

static void drawSessions(Coord y) {
  UInt16 i;
  KButton *b;
  { const char *l = away ? "Away from the desk" : "At the desk";
    b = kAdd(40, l, 6, y, kTextW(l, boldFont) + 30, 34); }
  b->on = away;
  kDrawButton(b, boldFont);
  kText(away ? "Asks come here" : "Tap when you leave", b->r.topLeft.x + b->r.extent.x + 10, y + 6, stdFont, false);
  y += 44;
  if (!ns) { wrapText("No sessions yet. Claude Code sessions started after installing the bridge show here.", 12, y + 8, W - 24, stdFont, TABY - 8); return; }
  for (i = 0; i < ns && y + 50 < TABY; i++) {
    Boolean needs = !StrCompare(ss[i].state, "needs");
    const char *st = needs ? "needs you" : ss[i].state;
    kText(ss[i].name, 12, y + 6, boldFont, false);
    pill(st, W - 8, y + 2, needs);
    kText(ss[i].text, 12, y + 30, stdFont, false);
    if (needs) kAdd(50 + i, "", 0, y, W, 52);   // tap: Activity
    y += 54;
    dots(8, W - 8, y - 3);
  }
}

static void drawActivity(Coord y) {
  UInt16 i;
  if (askId[0]) {
    KButton *b;
    Coord yy;
    kFrame(6, y, W - 12, 128, 3);
    kText("Permission needed", 16, y + 8, boldFont, false);
    kText(askSession, W - 16 - kTextW(askSession, stdFont), y + 8, stdFont, false);
    yy = wrapText(askText, 16, y + 32, W - 32, stdFont, y + 84);
    (void)yy;
    b = kAdd(60, "Allow", 16, y + 86, 110, 34); b->inv = true; kDrawButton(b, boldFont);
    b = kAdd(61, "Deny", 134, y + 86, 100, 34); kDrawButton(b, boldFont);
    y += 138;
  } else if (!away && ns) {
    y = wrapText("Permission requests come here while Sessions says \"Away from the desk\".", 12, y + 4, W - 24, stdFont, y + 60) + 8;
  }
  kText(focus[0] ? focus : "Activity", 12, y, boldFont, false);
  y += 26;
  kFill(6, y - 4, W - 12, 2, true);
  for (i = 0; i < ne && y + 24 < TABY; i++) {
    kText(es[i].t, 12, y, stdFont, false);
    kText(es[i].kind, 96, y, boldFont, false);
    { RectangleType clip, old; WinGetClip(&old); RctSetRectangle(&clip, 184, y, W - 190, 24); WinSetClip(&clip);
      kText(es[i].text, 184, y, stdFont, false); WinSetClip(&old); }
    y += 24;
    dots(8, W - 8, y - 2);
  }
}

static void drawUsage(Coord y) {
  UInt16 i, max = 1;
  char t[32];
  for (i = 0; i < nu && y + 44 < TABY; i++) {
    StrPrintF(t, "%s %u%%", us[i].label, us[i].pct);
    kText(t, 12, y, boldFont, false);
    if (us[i].note[0]) kText(us[i].note, W - 12 - kTextW(us[i].note, stdFont), y, stdFont, false);
    kFrame(12, y + 24, W - 24, 12, 2);
    kFill(12, y + 24, (Coord)((Int32)(W - 24) * (us[i].pct > 100 ? 100 : us[i].pct) / 100), 12, true);
    y += 48;
  }
  if (!nd) return;
  kText("Steps, last 7 days", 12, y, boldFont, false);
  y += 30;
  for (i = 0; i < nd; i++) if (dayV[i] > max) max = dayV[i];
  { Coord base = TABY - 40, h = base - y, bw = (W - 24) / nd;
    if (h > 200) h = 200;
    for (i = 0; i < nd; i++) {
      Coord bh = (Coord)((Int32)h * dayV[i] / max), x = 12 + i * bw;
      if (i == nd - 1) kFill(x + 6, base - bh, bw - 12, bh, true); else kFrame(x + 6, base - bh, bw - 12, bh, 2);
      StrPrintF(t, "%u", dayV[i]);
      kText(t, x + (bw - kTextW(t, stdFont)) / 2, base - bh - 24, stdFont, false);
      kText(dayL[i], x + (bw - kTextW(dayL[i], boldFont)) / 2, base + 4, boldFont, false);
    } }
}

static void drawSetup(Coord y) {
  KButton *b;
  y = wrapText("Claude on the Kindle talks to the Claude bridge on your computer, where Claude Code is signed in.", 12, y + 6, W - 24, stdFont, H) + 10;
  y = wrapText("On the computer: python3 bridge/install.py from this project. It shows an address and a token.", 12, y, W - 24, stdFont, H) + 10;
  y = wrapText("The Kindle reaches it over Tailscale or your home network.", 12, y, W - 24, stdFont, H) + 16;
  b = kAdd(20, "Connect...", 12, y, 160, 34); b->inv = true; kDrawButton(b, boldFont);
  if (!StrNCompare(status, "error", 5) || !StrNCompare(status, "busy", 4)) wrapText(status, 12, y + 50, W - 24, boldFont, H);
}

static void draw(void) {
  Coord y = KTITLE + 8;
  char right[24];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  StrCopy(right, askId[0] ? "Needs you" : updated);
  kTitle("Claude", connected() ? right : NULL);
  if (!connected()) { drawSetup(y); return; }
  if (!StrNCompare(status, "error", 5)) { y = wrapText(kStatusText(status), 12, y, W - 24, boldFont, y + 48) + 4; }
  drawTabs();
  if (prefs.tab == 0) drawChat(y); else if (prefs.tab == 1) drawSessions(y); else if (prefs.tab == 2) drawActivity(y); else drawUsage(y);
}

static void tap(Coord x, Coord y) {
  KButton *b;
  if (askId[0] && y < KTITLE && x > W / 2) { prefs.tab = 2; draw(); return; }
  b = kHit(x, y);
  if (!b) return;
  if (b->id >= 10 && b->id < 14) { prefs.tab = b->id - 10; scroll = 0; }
  else if (b->id >= 50 && b->id < 50 + MAXS) prefs.tab = 2;
  else switch (b->id) {
    case 20: connect(); break;
    case 30: compose(); break;
    case 31: if (!busy && !sending) { request("mic"); StrCopy(status, "busy connecting the headset..."); } break;
    case 32: if (!busy && !sending) { request("call"); StrCopy(status, "call connecting..."); } break;
    case 33: request("hangup"); StrCopy(status, "call hanging up..."); break;
    case 40: request(away ? "away 0" : "away 1"); away = !away; break;
    case 60: answer(true); break;
    case 61: answer(false); break;
  }
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size = sizeof(prefs);
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  if (PrefGetAppPreferences(CREATOR, 0, &prefs, &size, true) == noPreferenceFound || prefs.tab > 3) prefs.tab = 0;
  writeFile(BASE "/active", "1\n");   // claude.sh keeps the feed open while this is here
  load();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, SysTicksPerSecond());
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
    if (e.eType == nilEvent) { if (load()) draw(); continue; }   // redraw only when something changed (e-ink)
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && prefs.tab == 0 && (e.data.keyDown.chr == vchrPageUp || e.data.keyDown.chr == vchrPageDown)) {
      scroll += e.data.keyDown.chr == vchrPageUp ? 8 : -8;
      draw();
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case newCmd: if (!busy) { request("new"); prefs.tab = 0; } break;
        case connectCmd: connect(); break;
        case refreshCmd: lastHash = 0; load(); break;
        case aboutCmd: kAlert(AboutAlert); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  VFSFileDelete(vol, BASE "/active");
  PrefSetAppPreferences(CREATOR, 0, 1, &prefs, sizeof(prefs), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  if (feed) MemPtrFree(feed);
  return 0;
}
