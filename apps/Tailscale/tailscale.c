// Tailscale: reach this Kindle from your own devices. The client is an add-on that this app has downloaded and
// switched by pumpkinos-kindle/tailscale.sh, through shelf.sh: requests are words in /PALM/Update/request, the state
// comes back in /PALM/System/info ("ts none|installing|off|starting|login URL|on ADDRESS|error ...").
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "qrcodegen.h"

enum { B_GET = 1, B_ON, B_AUTO, B_HELP, B_BACK };

static UInt16 vol = 0xffff;
static char ts[128], tsauto[4], sshauth[12];
static Boolean help;
static Coord y;

static void ask(const char *word) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, "/PALM/Update");
  if (VFSFileOpen(vol, "/PALM/Update/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, "/PALM/Update/request") != errNone || VFSFileOpen(vol, "/PALM/Update/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(word), word, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static void value(const char *data, const char *key, char *out, UInt16 max) {   // the line "key value"
  const char *p;
  UInt16 n = StrLen(key), i = 0;
  out[0] = 0;
  for (p = data; p && *p; ) {
    if (!StrNCompare(p, key, n) && p[n] == ' ') {
      for (p += n + 1; *p && *p != '\n' && i < max - 1; ) out[i++] = *p++;
      out[i] = 0;
      return;
    }
    if ((p = StrChr(p, '\n')) != NULL) p++;
  }
}
// true when what is shown changed
static Boolean load(void) {
  static char last[160];
  char now[160], data[1024];
  FileRef f;
  UInt32 got = 0;
  MemSet(data, sizeof(data), 0);
  if (VFSFileOpen(vol, "/PALM/System/info", vfsModeRead, &f) == errNone) { VFSFileRead(f, sizeof(data) - 1, data, &got); VFSFileClose(f); }
  value(data, "ts", ts, sizeof(ts));
  value(data, "tsauto", tsauto, sizeof(tsauto));
  value(data, "sshauth", sshauth, sizeof(sshauth));
  StrPrintF(now, "%s|%s|%s", ts, tsauto, sshauth);
  if (!StrCompare(now, last)) return false;
  StrCopy(last, now);
  return true;
}

static void para(const char *s, FontID font) {   // wrapped to the screen, at y
  FontID old = FntSetFont(font);
  while (*s && y < H - 56) {
    UInt16 n = FntWordWrap(s, W - 24), len = n;
    if (!n) break;
    while (len && (s[len - 1] == '\n' || s[len - 1] == ' ')) len--;
    WinDrawChars(s, len, 12, y);
    y += FntLineHeight() + 1;
    s += n;
  }
  FntSetFont(old);
  y += 8;
}
static void button(UInt16 id, const char *label, Coord x, Coord w) {
  KButton *b = kAdd(id, label, x, H - 42, w, 34);
  kDrawButton(b, boldFont);
}
static void qr(const char *text) {
  static uint8_t code[qrcodegen_BUFFER_LEN_FOR_VERSION(7)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(7)];
  UInt16 size, cx, cy, m = 5;
  RectangleType r;
  Coord room = H - 50 - y, ox;
  if (!qrcodegen_encodeText(text, tmp, code, qrcodegen_Ecc_LOW, 1, 7, qrcodegen_Mask_AUTO, true)) return;
  size = qrcodegen_getSize(code);
  while (m > 1 && size * m > room) m--;
  ox = (W - size * m) / 2;
  for (cy = 0; cy < size; cy++) for (cx = 0; cx < size; cx++)
    if (qrcodegen_getModule(code, cx, cy)) { RctSetRectangle(&r, ox + cx * m, y + cy * m, m, m); WinDrawRectangle(&r, 0); }
}

static void drawHelp(void) {
  para("1.  Make a free account at tailscale.com and install Tailscale on your phone or computer.", stdFont);
  para("2.  Here, download the add-on and switch Tailscale on.", stdFont);
  para("3.  Scan the code with your phone's camera and sign in. The Kindle appears as \"kindle\".", stdFont);
  para("4.  Before that, set System > Privacy and security > SSH sign-in to Key: everyone in your tailnet can reach SSH.", stdFont);
  para("Programs on the Kindle reach other devices by their 100.x address. A sleeping Kindle cannot be reached.", stdFont);
  button(B_BACK, "Done", 6, 80);
}

static void draw(void) {
  Boolean on, login, starting;
  kScreen();
  kRowH = KT_ROW;
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Tailscale", "unofficial");
  y = KTITLE + 10;
  if (help) { drawHelp(); return; }
  on = !StrNCompare(ts, "on ", 3);
  login = !StrNCompare(ts, "login ", 6);
  starting = !StrCompare(ts, "starting") || !StrCompare(ts, "...");
  button(B_HELP, "How to set up", W - 146, 140);
  if (!ts[0]) { para("This needs a newer Pocket Pumpkin: System > Software update.", stdFont); return; }
  if (!StrCompare(ts, "installing")) { para("Downloading\x85", boldFont); return; }
  if (!StrCompare(ts, "none") || !StrNCompare(ts, "error ", 6)) {
    if (ts[0] == 'e') para(ts + 6, boldFont);
    para("Reach this Kindle from your own devices, also away from home.", boldFont);
    para("The program comes from Tailscale itself (pkgs.tailscale.com, about 36 MB). It is not part of Pocket Pumpkin and runs only when you switch it on.", stdFont);
    button(B_GET, "Download", 6, 110);
    return;
  }
  kToggleRow(B_ON, "Tailscale", on ? "Connected" : login ? "Waiting for your sign-in" : starting ? "Starting\x85" : "Off", y, on || login || starting);
  y += kRowH;
  kToggleRow(B_AUTO, "Start with Palm OS", NULL, y, tsauto[0] == '1');
  y += kRowH + 10;
  if (!StrCompare(sshauth, "open")) para("SSH has no password. Set SSH sign-in to Key in System first.", boldFont);
  if (on) {
    char v[64];
    para("Address", stdFont);
    y -= 6;
    para(ts + 3, largeBoldFont);
    StrPrintF(v, "ssh root@%s", ts + 3);
    para(v, stdFont);
  } else if (login) {
    para("Scan with your phone and sign in there:", stdFont);
    qr(ts + 6);
  }
}

static void tap(Coord x, Coord yy) {
  KButton *b = kHit(x, yy);
  if (!b) return;
  if (b->id == B_HELP) help = true;
  else if (b->id == B_BACK) help = false;
  else if (b->id == B_GET) { ask("tsinstall"); StrCopy(ts, "installing"); }
  else if (b->id == B_ON) { ask(StrNCompare(ts, "off", 3) ? "tsoff" : "tson"); StrCopy(ts, "..."); }
  else if (b->id == B_AUTO) { ask(tsauto[0] == '1' ? "tsnoauto" : "tsauto"); StrCopy(tsauto, tsauto[0] == '1' ? "0" : "1"); }
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  load();
  ask("info");
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    Boolean settled = !StrNCompare(ts, "on ", 3) || !StrCompare(ts, "off") || !StrCompare(ts, "none");
    kGetEvent(&e, (settled ? 5 : 2) * SysTicksPerSecond());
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
      if (!settled) ask("info");   // the sign-in happens on the phone, the download takes a while
      if (load()) draw();
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == helpCmd) help = true;
      if (e.data.menu.itemID == logoutCmd) ask("tslogout");
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
