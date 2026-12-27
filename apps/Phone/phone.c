// Phone (experimental, design "Phone A"): SIP calls. phone.sh (started by run.sh) runs baresip; this app writes
// PALM/Phone/request and reads status, call and recent there. You hear the call over Bluetooth; you speak with a
// USB-C headset or (experimental, "mic bt") with the Bluetooth headset, then with a level meter during the call.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Phone"
#define MAXR 30
static UInt16 vol = 0xffff;
static char status[80], state[12], peer[48], micS[8], number[40], sig[200];
static UInt32 since, talkStart;
static Boolean muted, showRecent, showPad;
static UInt16 level;
static Coord meterY;   // 0: no meter on the screen
// the account screen: all fields on one page, typed with the keyboard right there
enum { F_ADDR, F_PASS, F_SERVER, F_NAME, NF };
static const char *flabel[NF] = { "Address", "Password", "Proxy", "Name" };
static const UInt16 fmax[NF] = { 63, 47, 47, 39 };
static char field[NF][64], note[64];
static Boolean editing, reveal, hasPass, noHelper;
static UInt16 focus;
typedef struct { UInt32 when; char kind[8], peer[40], label[16]; UInt16 secs; } Rec;
static Rec rec[MAXR];
static UInt16 nrec;

static char *readAll(const char *p) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *b;
  if (VFSFileOpen(vol, p, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((b = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, b, &got); b[got] = 0; }
  VFSFileClose(f);
  return b;
}
static void firstLine(const char *p, char *out, UInt16 max) {
  char *b = readAll(p), *nl;
  out[0] = 0;
  if (!b) return;
  if ((nl = StrChr(b, '\n')) != NULL) *nl = 0;
  StrNCopy(out, b, max - 1); out[max - 1] = 0;
  MemPtrFree(b);
}
static void keyValue(const char *data, const char *key, char *out, UInt16 max) {
  const char *p;
  UInt16 n = StrLen(key), i = 0;
  out[0] = 0;
  for (p = data; p && *p; ) {
    if (!StrNCompare(p, key, n) && p[n] == ' ') { p += n + 1; while (*p && *p != '\n' && i < max - 1) out[i++] = *p++; out[i] = 0; return; }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
}
static void request(const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}

static Boolean load(void) {
  char *c = readAll(BASE "/call"), *r = readAll(BASE "/recent"), v[16], s[200];
  firstLine(BASE "/status", status, sizeof(status));
  keyValue(c, "state", state, sizeof(state));
  keyValue(c, "peer", peer, sizeof(peer));
  keyValue(c, "mic", micS, sizeof(micS));
  keyValue(c, "since", v, sizeof(v)); since = (UInt32)StrAToI(v);
  keyValue(c, "muted", v, sizeof(v)); muted = v[0] == '1';
  keyValue(c, "level", v, sizeof(v)); level = (UInt16)StrAToI(v);   // not part of sig: only the meter is redrawn
  if (!state[0]) StrCopy(state, "idle");
  nrec = 0;
  { char *p = r;   // "unix time|kind|peer|seconds"
    while (p && *p && nrec < MAXR) {
      Rec *q = &rec[nrec];
      char t[16];
      UInt16 i;
      for (i = 0; *p && *p != '|' && i < 15; ) t[i++] = *p++; t[i] = 0; if (*p == '|') p++; q->when = (UInt32)StrAToI(t);
      for (i = 0; *p && *p != '|' && i < 7; ) q->kind[i++] = *p++; q->kind[i] = 0; if (*p == '|') p++;
      for (i = 0; *p && *p != '|' && i < 39; ) q->peer[i++] = *p++; q->peer[i] = 0; if (*p == '|') p++;
      for (i = 0; *p && *p != '|' && *p != '\n' && i < 15; ) t[i++] = *p++; t[i] = 0; q->secs = (UInt16)StrAToI(t); if (*p == '|') p++;
      for (i = 0; *p && *p != '\n' && i < 15; ) q->label[i++] = *p++; q->label[i] = 0;
      while (*p && *p != '\n') p++;
      if (*p) p++;
      if (q->peer[0]) nrec++;
    } }
  StrPrintF(s, "%s|%s|%s|%s|%lu|%d|%u|%lu", status, state, peer, micS, since, muted, nrec, nrec ? rec[0].when : 0UL);
  if (c) MemPtrFree(c);
  if (r) MemPtrFree(r);
  if (!StrCompare(s, sig)) return false;
  StrCopy(sig, s);
  return true;
}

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
  return r == TextOK;
}

// ------------------------------------------------------------------ drawing
static void wrap(const char *t, Coord x, Coord *y, Coord w, FontID f) {
  UInt16 len = StrLen(t);
  FntSetFont(f);
  while (len) {
    UInt16 k = FntWordWrap(t, w), n = k;
    if (!k) break;
    while (n && (t[n - 1] == ' ' || t[n - 1] == '\n')) n--;
    WinDrawChars(t, n, x, *y);
    t += k; len -= k; *y += FntLineHeight();
    while (len && *t == ' ') { t++; len--; }
  }
}
static void routeLine(Coord y) {
  char t[80];
  StrPrintF(t, "Hear: Bluetooth \x95 Speak: %s", !StrCompare(micS, "usb") ? "USB headset" : !StrCompare(micS, "bt") ? "Bluetooth headset" : "no microphone");
  kText(t, 10, y, stdFont, false);
  { Coord x; for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y + 20); }
}
static void drawMeter(void) {   // ten boxes, filled up to the level
  UInt16 i;
  if (!meterY) return;
  for (i = 0; i < 10; i++) {
    Coord x = (W - 10 * 24) / 2 + i * 24;
    kFill(x, meterY, 18, 16, false);
    if (i < level && !muted) kFill(x, meterY, 18, 16, true); else kFrame(x, meterY, 18, 16, 1);
  }
}
static void bigButton(UInt16 id, const char *t, Coord x, Coord y, Coord w, Boolean inv) { KButton *b = kAdd(id, t, x, y, w, 50); b->inv = inv; kDrawButton(b, largeBoldFont); }

static void openAccount(void) {   // fill the fields with what phone.sh says is saved (never the password)
  char *c = readAll(BASE "/settings"), v[8];
  UInt16 i;
  MemSet(field, sizeof(field), 0);
  noHelper = c == NULL;
  keyValue(c, "addr", field[F_ADDR], fmax[F_ADDR] + 1);
  keyValue(c, "server", field[F_SERVER], fmax[F_SERVER] + 1);
  keyValue(c, "name", field[F_NAME], fmax[F_NAME] + 1);
  keyValue(c, "pass", v, sizeof(v)); hasPass = v[0] == '1';
  if (c) MemPtrFree(c);
  for (i = 0; i < NF; i++) if (field[i][0] == ' ') field[i][0] = 0;
  editing = true; reveal = false; note[0] = 0; focus = F_ADDR;
}
static void closeAccount(void) {
  MemSet(field, sizeof(field), 0);   // the typed password doesn't stay in memory
  editing = reveal = false;
  PINSetInputAreaState(pinInputAreaClosed);
}
static void drawAccount(void) {   // one line a field: it all stays visible above the keyboard
  Coord y = KTITLE + 4, row = H < 300 ? 42 : 52;
  UInt16 i;
  KButton *b;
  kTitle("Phone", "account");
  for (i = 0; i < NF; i++) {
    Coord x = 122, w = W - x - (i == F_PASS ? 74 : 10), ty = y + row / 2 - 10;
    char t[72];
    const char *p = t;
    Boolean on = i == focus;
    UInt16 n = StrLen(field[i]), k;
    kText(flabel[i], 10, ty, boldFont, false);
    if (i == F_PASS && !reveal) { for (k = 0; k < n; k++) t[k] = '\x95'; t[n] = 0; }
    else StrCopy(t, field[i]);
    if (i == F_PASS && !n && hasPass && !on) StrCopy(t, "saved");
    if (i == F_ADDR && !n && !on) StrCopy(t, "name@server");
    if ((i == F_SERVER || i == F_NAME) && !n && !on) StrCopy(t, "optional");
    FntSetFont(stdFont);
    while (*p && FntCharsWidth(p, StrLen(p)) > w - 6) p++;   // the end of a long value stays in sight
    WinDrawChars(p, StrLen(p), x, ty);
    if (on) { kFill(x + FntCharsWidth(p, StrLen(p)) + 1, ty + 1, 2, 18, true); kFill(x, y + row - 6, w, 3, true); }
    else { Coord xx; for (xx = x; xx < x + w; xx += 6) WinDrawPixel(xx, y + row - 5); }
    kAdd((UInt16)(300 + i), "", 0, y, x + w, row);
    if (i == F_PASS) { b = kAdd(310, reveal ? "Hide" : "Show", W - 68, y + 4, 60, row - 8); b->inv = reveal; kDrawButton(b, boldFont); }
    y += row;
  }
  y += 6;
  if (noHelper) wrap("The Kindle helper did not answer. System > About this device > Reboot OS, then try again.", 12, &y, W - 24, boldFont);
  else if (note[0]) wrap(note, 12, &y, W - 24, boldFont);
  else if (!StrNCompare(status, "error", 5)) wrap(status, 12, &y, W - 24, boldFont);
  else if (H >= 300) wrap(hasPass ? "Saved on the Kindle. Leave the password empty to keep it." : "Your Fritz!Box, sipgate, easybell or a company phone system. Stored on the Kindle only.", 12, &y, W - 24, stdFont);
  b = kAdd(311, "Cancel", 6, H - 40, 90, 34); kDrawButton(b, boldFont);
  if (hasPass) { b = kAdd(312, "Sign out", 104, H - 40, 100, 34); kDrawButton(b, boldFont); }
  if (!noHelper) { b = kAdd(313, "Save", W - 106, H - 40, 100, 34); b->inv = true; kDrawButton(b, boldFont); }
}
static void drawCall(void) {
  char t[32];
  Coord y = KTITLE + 8;
  Boolean in = !StrCompare(state, "incoming"), talking = !StrCompare(state, "talking");
  if (talking) { UInt32 s; if (!talkStart) talkStart = TimGetSeconds(); s = TimGetSeconds() - talkStart; StrPrintF(t, "%lu:%02lu", s / 60, s % 60); }
  else { talkStart = 0; StrCopy(t, in ? "Incoming call" : !StrCompare(state, "ringing") ? "Ringing\x85" : "Calling\x85"); }
  kTitle("Phone", t);
  routeLine(y); y += 40;
  kText(peer[0] ? peer : "Unknown", (W - kTextW(peer[0] ? peer : "Unknown", largeBoldFont)) / 2, y + 30, largeBoldFont, false);
  if (!StrCompare(micS, "bt") && !in) { meterY = y + 66; drawMeter(); }
  y += 90;
  if (talking && !StrCompare(micS, "none")) {
    Coord yy = y;
    kFrame(10, y, W - 20, 100, 2);
    yy += 10;
    wrap("Listening only: no microphone, the other side hears silence. A USB-C or Bluetooth headset makes you heard.", 20, &yy, W - 40, stdFont);
    y += 110;
  }
  if (in) {
    bigButton(30, "Decline", 14, H - 70, 170, false);
    bigButton(31, "Answer", W - 184, H - 70, 170, true);
  } else {
    if (talking) {
      KButton *b = kAdd(32, muted ? "Unmute" : "Mute", 14, y, 120, 40); b->inv = muted; kDrawButton(b, boldFont);
      b = kAdd(33, "Keypad", 144, y, 120, 40); kDrawButton(b, boldFont);
    }
    bigButton(34, "Hang up", (W - 200) / 2, H - 70, 200, true);
  }
}
static const char *keys = "123456789*0#";
static void drawPad(Coord y) {
  UInt16 i;
  Coord kw = (W - 60) / 3, kh = 46;
  for (i = 0; i < 12; i++) {
    char k[2];
    KButton *b;
    k[0] = keys[i]; k[1] = 0;
    b = kAdd((UInt16)(100 + i), k, 20 + (i % 3) * (kw + 10), y + (i / 3) * (kh + 8), kw, kh);
    kDrawButton(b, largeBoldFont);
  }
}
static void drawMain(void) {
  Coord y = KTITLE + 6;
  KButton *b;
  char t[64];
  kTitle("Phone", !StrNCompare(status, "ready", 5) ? "ready" : !StrCompare(status, "registering") ? "connecting\x85" : "offline");
  routeLine(y); y += 26;
  if (!StrNCompare(status, "error", 5)) { FntSetFont(stdFont); WinDrawTruncChars(kStatusText(status), StrLen(kStatusText(status)), 10, y, W - 20); y += 22; }
  if (showRecent) {
    UInt16 i;
    if (!nrec) kText("No calls yet.", 12, y + 10, stdFont, false);
    for (i = 0; i < nrec && y + 46 < H - 50; i++) {
      kText(rec[i].peer, 12, y + 4, !StrCompare(rec[i].kind, "missed") ? boldFont : stdFont, false);
      StrPrintF(t, "%s \x95 %s%s", !StrCompare(rec[i].kind, "in") ? "incoming" : !StrCompare(rec[i].kind, "out") ? "outgoing" : "missed", rec[i].label,
                rec[i].secs ? "" : "");
      if (rec[i].secs) { char d[16]; StrPrintF(d, " \x95 %u:%02u", rec[i].secs / 60, rec[i].secs % 60); StrCat(t, d); }
      kText(t, 12, y + 24, stdFont, false);
      kAdd((UInt16)(200 + i), "", 0, y, W, 46);
      { Coord x; for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y + 45); }
      y += 46;
    }
    b = kAdd(40, "Keypad", 6, H - 42, 90, 34); b->inv = true; kDrawButton(b, boldFont);
    return;
  }
  // the number being typed, big, with a delete key
  kFill(14, y + 46, W - 28, 3, true);
  if (number[0]) kText(number, (W - kTextW(number, largeBoldFont)) / 2, y + 12, largeBoldFont, false);
  else kText("Number or name@server", (W - kTextW("Number or name@server", stdFont)) / 2, y + 18, stdFont, false);
  b = kAdd(41, "<", W - 50, y + 6, 40, 34); kDrawButton(b, boldFont);
  kAdd(42, "", 14, y, W - 70, 46);   // tap the number: type it with the keyboard
  drawPad(y + 60);
  b = kAdd(43, "Recent", 6, H - 42, 90, 34); kDrawButton(b, boldFont);
  b = kAdd(44, "Call", W - 106, H - 42, 100, 34); b->inv = number[0] != 0; kDrawButton(b, boldFont);
}
static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  meterY = 0;
  if (!StrCompare(state, "idle") && !StrNCompare(status, "busy", 4)) { Coord y = KTITLE + 40; kTitle("Phone", "one moment"); wrap(status + 5, 12, &y, W - 24, boldFont); return; }
  if (!StrCompare(state, "idle") && (!StrCompare(status, "setup") || !status[0]) && !editing) openAccount();   // no account yet: straight to it
  if (editing && !StrCompare(state, "idle")) { drawAccount(); return; }
  if (editing) closeAccount();   // a call comes first
  if (StrCompare(state, "idle")) { if (showPad && !StrCompare(state, "talking")) { kTitle("Phone", "Keypad"); drawPad(KTITLE + 20); { KButton *b = kAdd(45, "Back", 6, H - 42, 80, 34); kDrawButton(b, boldFont); } } else drawCall(); return; }
  drawMain();
}

static void keyboard(void) { PINSetInputAreaState(pinInputAreaOpen); }
// The fields go to PALM/Phone/account; phone.sh writes sip.conf from it and deletes it at once.
static void save(void) {
  static const char *key[NF] = { "addr", "pass", "server", "name" };
  FileRef f;
  UInt16 i;
  if (!StrChr(field[F_ADDR], '@')) { StrCopy(note, "The address looks like name@server."); focus = F_ADDR; return; }
  if (!field[F_PASS][0] && !hasPass) { StrCopy(note, "Type the password too."); focus = F_PASS; return; }
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/account");
  if (VFSFileCreate(vol, BASE "/account") != errNone || VFSFileOpen(vol, BASE "/account", vfsModeReadWrite, &f) != errNone) { StrCopy(note, "Couldn't save."); return; }
  for (i = 0; i < NF; i++) {
    char line[96];
    StrPrintF(line, "%s %s\n", key[i], field[i]);
    VFSFileWrite(f, StrLen(line), line, NULL);
    MemSet(line, sizeof(line), 0);
  }
  VFSFileClose(f);
  request("save");
  closeAccount();
  StrCopy(status, "busy saving");
}
static Boolean typed(EventType *e) {   // the keyboard writes into the field in focus
  WChar c = e->data.keyDown.chr;
  UInt16 n;
  if (!editing || (e->data.keyDown.modifiers & commandKeyMask)) return false;
  n = StrLen(field[focus]);
  if (c == chrBackspace) { if (n) field[focus][n - 1] = 0; }
  else if (c == chrLineFeed || c == chrCarriageReturn || c == chrHorizontalTabulation) focus = (UInt16)((focus + 1) % NF);
  else if (c >= ' ' && c < 256) { if (n < fmax[focus]) { field[focus][n] = (char)c; field[focus][n + 1] = 0; } }
  else return false;
  note[0] = 0;
  draw();
  return true;
}
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char line[64];
  if (!b) return;
  if (b->id >= 100 && b->id < 112) {
    char k = keys[b->id - 100];
    if (!StrCompare(state, "talking")) { StrPrintF(line, "dtmf %c", k); request(line); return; }
    { UInt16 n = StrLen(number); if (n < sizeof(number) - 1) { number[n] = k; number[n + 1] = 0; } }
    draw(); return;
  }
  if (b->id >= 300 && b->id < 300 + NF) { focus = b->id - 300; keyboard(); draw(); return; }
  if (b->id >= 200 && b->id < 200 + MAXR) { StrCopy(number, rec[b->id - 200].peer); showRecent = false; draw(); return; }
  switch (b->id) {
    case 310: reveal = !reveal; break;
    case 311: closeAccount(); if (!StrCompare(status, "setup")) { EventType q; MemSet(&q, sizeof(q), 0); q.eType = keyDownEvent; q.data.keyDown.chr = vchrLaunch; q.data.keyDown.modifiers = commandKeyMask; EvtAddEventToQueue(&q); return; } break;
    case 312: if (kAlert(SignOutAlert) == 0) { request("signout"); closeAccount(); StrCopy(status, "busy signing out"); } break;
    case 313: save(); break;
    case 30: request("hangup"); break;
    case 31: request("accept"); break;
    case 32: request("mute"); muted = !muted; break;
    case 33: showPad = true; break;
    case 45: showPad = false; break;
    case 34: request("hangup"); break;
    case 40: showRecent = false; break;
    case 43: showRecent = true; break;
    case 41: { UInt16 n = StrLen(number); if (n) number[n - 1] = 0; } break;
    case 42: askText("Number or name@server:", number, sizeof(number)); break;
    case 44: if (number[0]) { StrPrintF(line, "dial %s", number); request(line); StrCopy(state, "calling"); StrCopy(peer, number); } break;
  }
  sig[0] = 0;
  load();
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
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
    if (e.eType == nilEvent) {
      static UInt32 lastTick;
      static UInt16 shown;
      if (load()) { draw(); shown = level; }
      else if (level != shown && meterY) { kScreen(); drawMeter(); shown = level; }
      else if (!StrCompare(state, "talking") && TimGetSeconds() - lastTick >= 10 && !showPad) { lastTick = TimGetSeconds(); draw(); }   // the call's time, now and then
      continue;
    }
    if (e.eType == penDownEvent && e.screenY < H) { tap(e.screenX, e.screenY); continue; }   // below H: the keyboard
    if (e.eType == keyDownEvent && typed(&e)) continue;
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case setupCmd: openAccount(); break;
        case signOutCmd: if (kAlert(SignOutAlert) == 0) request("signout"); break;
        case aboutCmd: kAlert(AboutAlert); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
