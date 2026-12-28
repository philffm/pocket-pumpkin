// Earbuds: the earbuds or headphones connected to this Kindle, whatever their make. Volume for all of them; their
// battery when they tell it (AirPods, Redmi and Xiaomi buds); noise control for AirPods (tools/kbt/aap.h).
// kbt speaks to them; this app reads its state file and writes requests, through kbt.sh.
//   PALM/Keyboard/active   exists while this app is open: kbt.sh then copies the state
//   PALM/Keyboard/state    "a|address|classic|name|state" per sound device (state 1: connected)
//                          "ap|address|left|charging|right|charging|case|charging|mode|aware|ear|ear|autopause"
//                          "xb|address|left|charging|right|charging|case|charging"      (-1: not told)
//                          "bat|address|percent"                 (speakers and headphones, hands-free link)
//   PALM/Keyboard/request  "aap anc 1|2|3", "aap aware 0|1", "aap auto 0|1"
//   PALM/Audio/volume, and "volume N" in PALM/Audio/request
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Keyboard"
enum { B_OFF = 1, B_ANC, B_THROUGH, B_AWARE, B_AUTO, B_BT, B_LESS, B_MORE };

static UInt16 vol = 0xffff;
static Boolean there, pods, batt;   // something is connected for sound; it is AirPods and they reported; a battery is known
static char name[48];
static int single = -1;              // one value for the whole device: speakers and most headphones
static int v[11];                   // the numbers of the ap line, in its order (an xb line fills the first six)
static int volume = 60;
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
static char *readFile(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *data;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((data = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, data, &got); data[got] = 0; }
  VFSFileClose(f);
  return data;
}
static Boolean load(void) {   // true when what is shown would differ
  UInt32 now = 7;
  char *data = readFile(BASE "/state"), *p, mac[20] = "", xb[20] = "";
  int b[6], i, one = -1;
  char oneMac[20] = "";
  there = pods = batt = false; name[0] = 0;
  for (p = data; p && *p; ) {
    char tag[4], a[20], n[48], x[8];
    p = field(p, tag, sizeof(tag));
    if (!StrCompare(tag, "a")) {
      p = field(p, a, sizeof(a)); p = field(p, x, sizeof(x)); p = field(p, n, sizeof(n)); p = field(p, x, sizeof(x));
      if (x[0] == '1') { there = true; StrCopy(mac, a); StrCopy(name, n); }
    } else if (!StrCompare(tag, "ap")) {
      p = field(p, a, sizeof(a));
      for (i = 0; i < 11; i++) { p = field(p, x, sizeof(x)); v[i] = x[0] == '-' ? -1 : (int)StrAToI(x); }
      pods = batt = true;   // the channel is up, with or without sound
    } else if (!StrCompare(tag, "bat")) {
      char m[20];
      p = field(p, m, sizeof(m)); p = field(p, x, sizeof(x));
      if (there && !StrCompare(m, mac)) { StrCopy(oneMac, m); one = (int)StrAToI(x); }
    } else if (!StrCompare(tag, "xb")) {
      p = field(p, xb, sizeof(xb));
      for (i = 0; i < 6; i++) { p = field(p, x, sizeof(x)); b[i] = x[0] == '-' ? -1 : (int)StrAToI(x); }
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  if (data) MemPtrFree(data);
  if (pods) { there = true; if (!name[0]) StrCopy(name, "AirPods"); }
  else if (there && xb[0] && !StrCompare(xb, mac)) { for (i = 0; i < 6; i++) v[i] = b[i]; batt = true; }
  single = !pods && !batt && one >= 0 && !StrCompare(oneMac, mac) ? one : -1;
  if ((data = readFile("/PALM/Audio/volume")) != NULL) { volume = (int)StrAToI(data); MemPtrFree(data); }
  now = now * 31 + there + pods * 2 + batt * 4 + volume * 8 + (single + 1) * 4096;
  for (i = 0; name[i]; i++) now = now * 31 + (UInt8)name[i];
  if (batt) for (i = 0; i < (pods ? 11 : 6); i++) now = now * 31 + v[i] + 2;
  if (now == sum) return false;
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
  Coord y = KTITLE + 10;
  KButton *b;
  char t[64];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Earbuds", NULL);
  if (!there) {
    kText("Not connected.", 16, y, boldFont, false);
    kText("Take them out of the case. If they do not", 16, y + 36, stdFont, false);
    kText("connect by themselves, open Bluetooth.", 16, y + 58, stdFont, false);
    b = kAdd(B_BT, "Bluetooth", 16, y + 100, 140, 36); kDrawButton(b, boldFont);
    return;
  }
  StrNCopy(t, name, sizeof(t) - 1); t[sizeof(t) - 1] = 0;
  kText(t, 16, y, largeBoldFont, false); y += 34;
  if (batt) {
    battery("Left", v[0], v[1], y); battery("Right", v[2], v[3], y + 30); battery("Case", v[4], v[5], y + 60);
    y += 94;
  } else if (single >= 0) {
    battery("Battery", single, 0, y); y += 34;
  } else {
    kText("No battery level from these.", 16, y, stdFont, false); y += 30;
  }
  kText("Volume", 16, y + 10, boldFont, false);
  b = kAdd(B_LESS, "-", W - 196, y, 56, 40); kDrawButton(b, boldFont);
  StrPrintF(t, "%d%%", volume); kTextC(t, W - 106, y + 10, boldFont);
  b = kAdd(B_MORE, "+", W - 72, y, 56, 40); kDrawButton(b, boldFont);
  y += 54;
  if (!pods) return;
  kText("NOISE CONTROL", 16, y, boldFont, false);
  if (v[6] == 4) kText("Adaptive", W - 90, y, stdFont, false);
  y += 26;
  {
    static const char *const names[3] = { "Off", "Noise cancel", "Transparency" };
    Coord w = (W - 32 - 16) / 3;
    UInt16 i;
    for (i = 0; i < 3; i++) {
      b = kAdd((UInt16)(B_OFF + i), names[i], 16 + i * (w + 8), y, w, 44);
      b->inv = v[6] == i + 1;
      kDrawButton(b, boldFont);
    }
  }
  y += 56;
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
static Boolean tapped;   // a volume just set: give audio.sh a moment before its file is read again
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return;
  if (b->id >= B_OFF && b->id <= B_THROUGH) ask(b->id == B_OFF ? "aap anc 1\n" : b->id == B_ANC ? "aap anc 2\n" : "aap anc 3\n");
  if (b->id == B_AWARE) ask(v[7] == 1 ? "aap aware 0\n" : "aap aware 1\n");
  if (b->id == B_AUTO) ask(v[10] == 1 ? "aap auto 0\n" : "aap auto 1\n");
  if (b->id == B_BT) openBluetooth();
  if (b->id == B_LESS || b->id == B_MORE) {
    char t[20];
    volume += b->id == B_MORE ? 10 : -10; volume = volume < 0 ? 0 : volume > 100 ? 100 : volume;
    StrPrintF(t, "volume %d", volume);
    VFSDirCreate(vol, "/PALM/Audio");
    kWriteFile("/PALM/Audio", "/PALM/Audio/request", t, StrLen(t));
    sum = 1; tapped = true; draw();   // shown at once; audio.sh follows
  }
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
    if (e.eType == nilEvent) { static UInt16 hold; if (hold) hold--; else if (load()) draw(); if (tapped) { tapped = false; hold = 2; } continue; }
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
