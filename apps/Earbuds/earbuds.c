// Earbuds: what the AirPods connected to this Kindle say about themselves, and their listening mode.
// kbt (tools/kbt/aap.h) speaks to them; this app reads its state file and writes requests, through kbt.sh.
//   PALM/Keyboard/active   exists while this app is open: kbt.sh then copies the state
//   PALM/Keyboard/state    "a|address|classic|name|connected" per speaker, and while AirPods are connected
//                          "ap|address|left|charging|right|charging|case|charging|mode|aware|ear|ear|autopause"
//                          (-1: not told yet; ear 0: in the ear)
//   PALM/Keyboard/request  "aap anc 1|2|3", "aap aware 0|1", "aap auto 0|1"
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Keyboard"
enum { B_OFF = 1, B_ANC, B_THROUGH, B_AWARE, B_AUTO, B_BT };

static UInt16 vol = 0xffff;
static Boolean there, told;   // AirPods connected; their report has come
static int v[11];             // the numbers of the ap line, in its order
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
  UInt32 size = 0, got = 0, now = 0;
  char *data = NULL, *p;
  Boolean wasThere = there, wasTold = told;
  if (VFSFileOpen(vol, BASE "/state", vfsModeRead, &f) == errNone) {
    VFSFileSize(f, &size);
    if ((data = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, data, &got); data[got] = 0; }
    VFSFileClose(f);
  }
  there = told = false;
  for (p = data; p && *p; ) {
    char tag[4], a[20], name[48], x[8];
    UInt16 i;
    p = field(p, tag, sizeof(tag));
    if (!StrCompare(tag, "a")) {
      p = field(p, a, sizeof(a)); p = field(p, x, sizeof(x)); p = field(p, name, sizeof(name)); p = field(p, x, sizeof(x));
      if (x[0] == '1' && StrStr(name, "AirPods")) there = true;
    } else if (!StrCompare(tag, "ap")) {
      p = field(p, a, sizeof(a));
      for (i = 0; i < 11; i++) { p = field(p, x, sizeof(x)); v[i] = x[0] == '-' ? -1 : (int)StrAToI(x); now = now * 31 + v[i] + 2; }
      told = there = true;   // the channel is up, with or without sound
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  if (data) MemPtrFree(data);
  if (now == sum && there == wasThere && told == wasTold) return false;
  sum = now;
  return true;
}

// ------------------------------------------------------------------ screen
static void battery(const char *what, int level, int charging, Coord y) {
  char t[24];
  kText(what, 16, y, stdFont, false);
  if (level < 0) StrCopy(t, "\x97"); else StrPrintF(t, "%d%%%s", level, charging == 1 ? " charging" : "");
  kText(t, 100, y, boldFont, false);
  kFrame(260, y + 2, W - 276, 18, 2);
  if (level > 0) kFill(264, y + 6, (Coord)((Int32)(W - 284) * level / 100), 10, true);
}
static void draw(void) {
  Coord y = KTITLE + 14;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Earbuds", "for AirPods");
  if (!there) {
    KButton *b;
    kText("Not connected.", 16, y, boldFont, false);
    kText("Take them out of the case. If they do not", 16, y + 36, stdFont, false);
    kText("connect by themselves, open Bluetooth.", 16, y + 58, stdFont, false);
    b = kAdd(B_BT, "Bluetooth", 16, y + 100, 140, 36); kDrawButton(b, boldFont);
    return;
  }
  if (!told) { kText("Waiting for the AirPods\x85", 16, y, boldFont, false); return; }
  battery("Left", v[0], v[1], y); battery("Right", v[2], v[3], y + 36); battery("Case", v[4], v[5], y + 72);
  y += 116;
  kText(v[8] == 0 && v[9] == 0 ? "Both are in your ears." : v[8] == 0 || v[9] == 0 ? "One is in your ear." : "Not in your ears.", 16, y, stdFont, false);
  y += 40;
  kText("NOISE CONTROL", 16, y, boldFont, false);
  y += 30;
  {
    static const char *const names[3] = { "Off", "Noise cancel", "Transparency" };
    Coord w = (W - 32 - 16) / 3;
    UInt16 i;
    for (i = 0; i < 3; i++) {
      KButton *b = kAdd((UInt16)(B_OFF + i), names[i], 16 + i * (w + 8), y, w, 44);
      b->inv = v[6] == i + 1;
      kDrawButton(b, boldFont);
    }
  }
  y += 52;
  if (v[6] == 4) { kText("Adaptive, set on another device.", 16, y, stdFont, false); y += 28; }
  y += 8;
  kCheckRow(B_AWARE, "Conversation awareness", "Quieter while you talk", y, v[7] == 1);
  kCheckRow(B_AUTO, "Pause when taken out", "Music, radio, podcasts", y + kRowH, v[10] == 1);
}

static void openBluetooth(void) {   // Settings opens on its Bluetooth page when this file names who sent it
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  kWriteFile("/PALM", "/PALM/bluetooth", "Kpod", 4);
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Ksys', true, &card, &id) == errNone && id)
    SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return;
  if (b->id >= B_OFF && b->id <= B_THROUGH) ask(b->id == B_OFF ? "aap anc 1\n" : b->id == B_ANC ? "aap anc 2\n" : "aap anc 3\n");
  if (b->id == B_AWARE) ask(v[7] == 1 ? "aap aware 0\n" : "aap aware 1\n");
  if (b->id == B_AUTO) ask(v[10] == 1 ? "aap auto 0\n" : "aap auto 1\n");
  if (b->id == B_BT) openBluetooth();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  setActive(true);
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
