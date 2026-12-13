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

static Boolean askText(const char *label, char *out, UInt16 max, Boolean secret) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(TextForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  FrmCopyLabel(frm, TextLabel, label);
  (void)secret;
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

static void drawSetup(void) {
  Coord y = KTITLE + 16;
  KButton *b;
  kTitle("Phone", "experimental");
  wrap("Calls go through a SIP account: your Fritz!Box at home, sipgate, easybell or a company phone system.", 12, &y, W - 24, stdFont);
  y += 8;
  wrap("You hear the call over Bluetooth. To speak, use a USB-C headset, or (experimental) your Bluetooth headset's microphone. Without either you can still listen.", 12, &y, W - 24, stdFont);
  y += 8;
  wrap("The password goes to /mnt/us/sip.conf on the Kindle and stays out of Palm OS.", 12, &y, W - 24, stdFont);
  if (!StrNCompare(status, "error", 5)) { y += 8; wrap(status, 12, &y, W - 24, boldFont); }
  if (!StrNCompare(status, "busy", 4)) { y += 8; wrap(status + 5, 12, &y, W - 24, boldFont); }
  b = kAdd(20, "Set up\x85", 6, H - 42, 110, 34); b->inv = true; kDrawButton(b, boldFont);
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
  if (!StrNCompare(status, "error", 5)) { FntSetFont(stdFont); WinDrawTruncChars(status + 7, StrLen(status + 7), 10, y, W - 20); y += 22; }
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
  if (!StrCompare(state, "idle") && (!StrCompare(status, "setup") || !status[0] || (!StrNCompare(status, "busy", 4)))) { drawSetup(); return; }
  if (StrCompare(state, "idle")) { if (showPad && !StrCompare(state, "talking")) { kTitle("Phone", "Keypad"); drawPad(KTITLE + 20); { KButton *b = kAdd(45, "Back", 6, H - 42, 80, 34); kDrawButton(b, boldFont); } } else drawCall(); return; }
  drawMain();
}

static void setup(void) {
  char addr[64], pass[48], server[48], line[180];
  if (!askText("Your SIP address (name@server):", addr, sizeof(addr), false) || !StrChr(addr, '@')) return;
  if (!askText("Password:", pass, sizeof(pass), true) || !pass[0]) return;
  askText("Proxy server (empty: none):", server, sizeof(server), false);
  StrPrintF(line, "setup %s %s %s", addr, pass, server[0] ? server : "-");
  request(line);
  MemSet(pass, sizeof(pass), 0);
  MemSet(line, sizeof(line), 0);
  StrCopy(status, "busy saving");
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
  if (b->id >= 200 && b->id < 200 + MAXR) { StrCopy(number, rec[b->id - 200].peer); showRecent = false; draw(); return; }
  switch (b->id) {
    case 20: setup(); break;
    case 30: request("hangup"); break;
    case 31: request("accept"); break;
    case 32: request("mute"); muted = !muted; break;
    case 33: showPad = true; break;
    case 45: showPad = false; break;
    case 34: request("hangup"); break;
    case 40: showRecent = false; break;
    case 43: showRecent = true; break;
    case 41: { UInt16 n = StrLen(number); if (n) number[n - 1] = 0; } break;
    case 42: askText("Number or name@server:", number, sizeof(number), false); break;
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
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case setupCmd: setup(); break;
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
