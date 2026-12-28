// Beacon: switch this Kindle's location signal on and off. kbt (tools/kbt/findmy.h) sends it; this app reads its
// state file and writes requests, through kbt.sh.
//   PALM/Keyboard/active   exists while this app is open: kbt.sh then copies the state
//   PALM/Keyboard/state    "fm|key|on|sending|since"; no such line: Bluetooth is off
//   PALM/Keyboard/request  "findmy on|off|import|forget"
//   PALM/Keyboard/findmy.msg   why an import failed
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Keyboard"
enum { B_ON = 1, B_IMPORT, B_FORGET };

static UInt16 vol = 0xffff;
static Boolean radio, haveKey, on, sending, sure;   // sure: "Remove key" was tapped once
static char msg[64];
static UInt32 sum = 1;

// ------------------------------------------------------------------ files
static void setActive(Boolean on) {
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (on) VFSFileCreate(vol, BASE "/active"); else VFSFileDelete(vol, BASE "/active");
}
static void ask(const char *line) { kWriteFile(BASE, BASE "/request", line, StrLen(line)); }
static char *field(char *p, char *out, UInt16 max) {   // the next |-separated field
  UInt16 i = 0;
  while (*p && *p != '|' && *p != '\n') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '|') p++;
  return p;
}
static Boolean load(void) {   // true when what is shown would differ
  FileRef f;
  UInt32 size = 0, got = 0, now;
  char *data = NULL, *p;
  if (VFSFileOpen(vol, BASE "/state", vfsModeRead, &f) == errNone) {
    VFSFileSize(f, &size);
    if ((data = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, data, &got); data[got] = 0; }
    VFSFileClose(f);
  }
  radio = haveKey = on = sending = false;
  for (p = data; p && *p; ) {
    char tag[4], x[16];
    p = field(p, tag, sizeof(tag));
    if (!StrCompare(tag, "fm")) {
      radio = true;
      p = field(p, x, sizeof(x)); haveKey = x[0] == '1';
      p = field(p, x, sizeof(x)); on = x[0] == '1';
      p = field(p, x, sizeof(x)); sending = x[0] == '1';
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  if (data) MemPtrFree(data);
  msg[0] = 0;
  if (VFSFileOpen(vol, BASE "/findmy.msg", vfsModeRead, &f) == errNone) {
    got = 0; VFSFileRead(f, sizeof(msg) - 1, msg, &got); msg[got] = 0; VFSFileClose(f);
    if (got && msg[got - 1] == '\n') msg[got - 1] = 0;
  }
  now = 1 + radio + haveKey * 2 + on * 4 + sending * 8 + StrLen(msg) * 16;
  if (now == sum) return false;
  sum = now;
  return true;
}

// ------------------------------------------------------------------ screen
static void lines(const char *const *t, UInt16 n, Coord y) {
  UInt16 i;
  for (i = 0; i < n; i++) kText(t[i], 16, y + i * 24, stdFont, false);
}
static void draw(void) {
  Coord y = KTITLE + 14;
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Beacon", "experimental");
  if (!radio) {
    static const char *const t[] = { "Switch Bluetooth on in Settings. The signal", "goes out over Bluetooth." };
    kText("Bluetooth is off.", 16, y, boldFont, false);
    lines(t, 2, y + 36);
    return;
  }
  if (!haveKey) {
    static const char *const t[] = { "1. On your computer, make a Custom Key in", "    findmykindle (github.com/DroidThug).", "2. Copy findmy_seed.txt to the Kindle's drive.", "3. Tap Import. The file leaves the drive." };
    kText("No key yet.", 16, y, boldFont, false);
    lines(t, 4, y + 36);
    b = kAdd(B_IMPORT, "Import", 16, y + 148, 140, 40); kDrawButton(b, boldFont);
    if (msg[0]) kText(msg, 16, y + 204, boldFont, false);
    return;
  }
  kCheckRow(B_ON, "Send my location signal", !on ? "Off" : sending ? "Sending" : "Paused for a moment", y, on);
  y += kRowH + 16;
  {
    static const char *const t[] = { "Apple devices passing by report this Kindle.", "Only you can read where: with findmykindle", "on your computer and your Apple account.", "It sends while Palm OS runs. With power", "saving on, not while the Kindle sleeps." };
    lines(t, 5, y);
  }
  b = kAdd(B_FORGET, sure ? "Tap again to remove" : "Remove key", 16, y + 136, 220, 40); kDrawButton(b, boldFont);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  Boolean was = sure;
  sure = false;
  if (!b) return;
  if (b->id == B_ON) ask(on ? "findmy off\n" : "findmy on\n");
  if (b->id == B_IMPORT) ask("findmy import\n");
  if (b->id == B_FORGET) { if (was) ask("findmy forget\n"); else { sure = true; draw(); } }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  setActive(true);
  VFSFileDelete(vol, BASE "/findmy.msg");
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
    if (e.eType == nilEvent) { if (load()) draw(); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert); draw(); continue; }
    FrmDispatchEvent(&e);
  }
  setActive(false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
