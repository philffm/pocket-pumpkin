// Emergency: what a helper should know, and who to call (kindle-palmos). Tap a line to type it, tick what may be
// read while the Kindle is locked. PALM/Emergency/pass holds everything; PALM/Emergency/locked only the ticked
// lines, and that is all the lock screen reads (../emergency.h).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "qrcodegen.h"
#include "../emergency.h"

#define NF 13                     // the fields; the last four are the two contacts (name, phone)
#define PICTURE NF                // one more tick: print the first contact on the lock picture
#define VMAX 92
static const char *label[NF] = { "Name", "Born", "Languages", "Blood type", "Allergies", "Conditions", "Medication",
  "Organ donor", "Insurance", "Contact 1", "  Phone", "Contact 2", "  Phone" };
static const char key[10] = "NBLTACMDI";
static char val[NF][VMAX];
static Boolean show[NF + 1];
static Boolean preview;
static char locked[EM_MAX];

enum { B_DONE = 1, B_PREVIEW, B_BACK, B_ROW = 20, B_TICK = 40 };

static void load(void) {
  static char buf[1800];
  UInt16 v, i;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  char *p, *e;
  for (i = 0; i < NF; i++) { val[i][0] = 0; show[i] = i != 8; }   // insurance: hidden unless ticked
  show[PICTURE] = false;
  if (VFSVolumeEnumerate(&v, &it) != errNone || VFSFileOpen(v, "/PALM/Emergency/pass", vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, sizeof(buf) - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  for (p = buf; *p; p = e + 1) {   // "field<TAB>ticked<TAB>text"
    char *t, *t2;
    if (!(e = StrChr(p, '\n'))) break;
    *e = 0;
    if (!(t = StrChr(p, '\t')) || !(t2 = StrChr(t + 1, '\t'))) continue;
    i = StrAToI(p);
    if (i > PICTURE) continue;
    show[i] = t[1] == '1';
    if (i < NF) { StrNCopy(val[i], t2 + 1, VMAX - 1); val[i][VMAX - 1] = 0; }
  }
}

static void save(void) {
  static char buf[1800];
  UInt16 i, v;
  UInt32 it = vfsIteratorStart;
  buf[0] = 0;
  for (i = 0; i <= NF; i++) StrPrintF(buf + StrLen(buf), "%u\t%u\t%s\n", i, show[i] ? 1 : 0, i < NF ? val[i] : "");
  kWriteFile("/PALM/Emergency", "/PALM/Emergency/pass", buf, StrLen(buf));
  buf[0] = 0;
  for (i = 0; i < 9; i++) if (show[i] && val[i][0]) StrPrintF(buf + StrLen(buf), "%c\t%s\n", key[i], val[i]);
  for (i = 9; i < NF; i += 2)   // a contact's tick is on its name line
    if (show[i] && (val[i][0] || val[i + 1][0])) StrPrintF(buf + StrLen(buf), "P\t%s\t%s\n", val[i], val[i + 1]);
  if (buf[0] && show[PICTURE]) StrCat(buf, "O\t1\n");
  if (buf[0]) kWriteFile("/PALM/Emergency", EM_FILE, buf, StrLen(buf));
  else if (VFSVolumeEnumerate(&v, &it) == errNone) VFSFileDelete(v, EM_FILE);
}

static void tick(Coord x, Coord y, Boolean on) {
  kFrame(x, y, 20, 20, 2);
  if (on) kFill(x + 5, y + 5, 10, 10, true);
}

static void draw(void) {
  UInt16 i;
  Coord y, x;
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (preview) {
    if (emRead(locked)) emDraw(locked, W, H);
    else kTextC("Nothing is ticked yet.", W / 2, H / 3, boldFont);
    kDrawButton(kAdd(B_BACK, "Done", 8, H - 44, 80, 36), boldFont);
    return;
  }
  kTitle("Emergency", "show when locked");
  y = KTITLE + 2;
  for (i = 0; i <= NF; i++) {
    const char *l = i < NF ? label[i] : "Lock picture";
    kText(l, 10, y + 4, boldFont, false);
    if (i == PICTURE) kText("print first contact", 150, y + 4, stdFont, false);
    else {
      FontID old = FntSetFont(stdFont);
      const char *s = val[i][0] ? val[i] : "-";
      WinDrawTruncChars(s, StrLen(s), 150, y + 4, W - 150 - 40);
      FntSetFont(old);
      kAdd(B_ROW + i, "", 0, y, W - 40, 26);
    }
    if (i != 10 && i != 12) { tick(W - 30, y + 4, show[i]); kAdd(B_TICK + i, "", W - 40, y, 40, 26); }
    for (x = 8; x < W - 8; x += 4) WinDrawPixel(x, y + 24);
    y += 26;
  }
  kDrawButton(kAdd(B_PREVIEW, "Preview", 8, H - 40, 100, 34), boldFont);
  b = kAdd(B_DONE, "Done", W - 92, H - 40, 84, 34);
  kDrawButton(b, boldFont);
}

static void edit(UInt16 i) {
  FormType *frm, *old = FrmGetActiveForm();
  FieldType *fld;
  MemHandle h;
  UInt16 button, prev = WinSetCoordinateSystem(kCoordinatesStandard);
  char title[24];
  frm = FrmInitForm(TextForm);
  FrmSetActiveForm(frm);
  if (i == 10 || i == 12) StrPrintF(title, "Contact %u, phone", i == 10 ? 1 : 2);
  else if (i == 9 || i == 11) StrPrintF(title, "%s, who", label[i]);
  else StrCopy(title, label[i]);
  FrmCopyLabel(frm, TextLabel, title);
  fld = (FieldType *)FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(VMAX);
  StrCopy((char *)MemHandleLock(h), val[i]);
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  button = FrmDoDialog(frm);
  if (button == TextOK) {
    const char *s = FldGetTextPtr(fld);
    UInt16 n = 0;
    for (; s && *s && n < VMAX - 1; s++) val[i][n++] = *s == '\t' || *s == '\n' ? ' ' : *s;
    val[i][n] = 0;
    save();
  }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  draw();
}

static void tapped(KButton *b) {
  if (b->id == B_PREVIEW) { save(); preview = true; }
  else if (b->id == B_BACK) preview = false;
  else if (b->id == B_DONE) {
    EventType stop;
    save();
    MemSet(&stop, sizeof(stop), 0);
    stop.eType = keyDownEvent;
    stop.data.keyDown.chr = launchChr;   // back to Home
    stop.data.keyDown.modifiers = commandKeyMask;
    EvtAddEventToQueue(&stop);
    return;
  } else if (b->id >= B_TICK) { show[b->id - B_TICK] = !show[b->id - B_TICK]; save(); }
  else { edit(b->id - B_ROW); return; }
  draw();
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); draw(); return true;
    case frmUpdateEvent: case winDisplayChangedEvent: draw(); return true;
    case penDownEvent: { KButton *b = kHit(e->screenX, e->screenY); if (b) { tapped(b); return true; } return false; }
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  load();
  preview = false;
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      if (SysHandleEvent(&e)) continue;
      if (e.eType == menuEvent) { if (e.data.menu.itemID == aboutCmd) { kAlert(AboutAlert); draw(); } continue; }
      if (MenuHandleEvent(NULL, &e, &err)) continue;
    }
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetActiveForm(frm);
      FrmSetEventHandler(frm, handler);
      continue;
    }
    FrmDispatchEvent(&e);
  } while (e.eType != appStopEvent);
  FrmCloseAllForms();
  return 0;
}
