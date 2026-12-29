// Mac: a Mac Plus or 512K in a window. The emulator (Mini vMac, its own program) is run by mac.sh and talks through
// two pipes: it sends the rows of its screen that changed ('F', top, bottom, then 64 bytes a row, 1 = black) and takes
// "m x y" (the pointer), "d" and "u" (its button). This app draws the 512 x 342 picture, turns the pen (a finger, or a
// Bluetooth mouse) into those lines and turns the screen sideways while it is in front. Elsewhere the Mac waits.
#include <PalmOS.h>
#include <VFSMgr.h>
#include <fcntl.h>
#include <unistd.h>
#include <stdio.h>
#include "../kui.h"
#include "resource.h"

#define MW 512
#define MH 342
#define ROWB (MW / 8)
#define BASE "/PALM/Mac"
#define KEEP "/tmp/mac.keep"    // the picture and a half-read piece, while another app is in front

static UInt16 vol;
static UInt8 pic[MH * ROWB];
static UInt8 in[5 + MH * ROWB];
static UInt32 have;
static int rd = -1, wr = -1;
static Coord ox, oy, panX, panY;
static Int16 dirtyTop = MH, dirtyBottom;
static UInt32 drawnAt, changedAt, pressAt, releaseAt, upAt, stateAt;
static Boolean held, pending, fast, running, missing, ended;
static Coord lastX = -100, lastY = -100;
static Boolean viewSaid;
static Boolean away;   // full screen: the viewer has the pipes, outside Palm OS (mac.sh freezes it meanwhile)

static void readFile(const char *path, char *out, UInt16 max) {
  FileRef f;
  UInt32 got = 0;
  MemSet(out, max, 0);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) { VFSFileRead(f, max - 1, out, &got); VFSFileClose(f); }
}
static void writeFile(const char *path, const char *text) {
  FileRef f;
  UInt32 put = 0;
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) == errNone && VFSFileOpen(vol, path, vfsModeWrite, &f) == errNone) {
    VFSFileWrite(f, StrLen(text), (void *)text, &put);
    VFSFileClose(f);
  }
}

static void say(const char *line) {
  if (wr >= 0 && write(wr, line, StrLen(line)) < 0) { }   // full: the next movement says it again
}
static void saySpot(Coord x, Coord y) {
  char s[24];
  StrPrintF(s, "m %d %d\n", x, y);
  say(s);
}

// ------------------------------------------------------------------ the picture
// where the Mac is on the screen, for the mouse: there the screen library sends movement to the Mac and shows no
// crosshair of its own. Not said while a menu or a question covers it.
static void view(Boolean on) {
  char s[48];
  if (on == viewSaid) return;
  viewSaid = on;
  if (!on) { VFSFileDelete(vol, BASE "/view"); return; }
  StrPrintF(s, "%d %d %d %d %d %d\n", ox, oy, panX, panY, W - ox < MW ? W - ox : MW, H - oy < MH ? H - oy : MH);
  writeFile(BASE "/view", s);
}
static void drawRows(Int16 top, Int16 bottom) {
  UInt16 err, rowb = 0, vw = W - ox < MW ? W - ox : MW;
  BitmapType *bmp;
  UInt8 *bits;
  RectangleType clip, was;
  Int16 y, n = bottom - top;
  if (n <= 0 || missing) return;
  if (!(bmp = BmpCreate3(MW, n, 0, kDensityDouble, 1, false, 0, NULL, &err))) return;
  bits = (UInt8 *)BmpGetBits(bmp);
  BmpGetDimensions(bmp, NULL, NULL, &rowb);
  if (bits && rowb >= ROWB) {
    for (y = 0; y < n; y++) MemMove(bits + (UInt32)y * rowb, pic + (top + y) * ROWB, ROWB);
    WinGetClip(&was);
    RctSetRectangle(&clip, ox, oy, vw, H - oy < MH ? H - oy : MH);
    WinSetClip(&clip);
    WinDrawBitmap(bmp, ox - panX, oy + top - panY);
    WinSetClip(&was);
  }
  BmpDelete(bmp);
}

static void fullButton(void) {
  KButton *b;
  kClear();
  if (missing || ended || oy < KTITLE) return;
  b = kAdd(1, "Full screen", W - 124, 2, 120, KTITLE - 6);
  kDrawButton(b, boldFont);
}

// where the picture goes: under the title, or over everything when the screen is too low for both; on a screen
// smaller than the Mac it is moved by pressing at its edge
static void layout(void) {
  kScreen();
  oy = H - KTITLE >= MH ? KTITLE + (H - KTITLE - MH) / 2 : H > MH ? (H - MH) / 2 : 0;
  ox = W > MW ? (W - MW) / 2 : 0;
  if (W >= MW) panX = 0;
  if (H >= MH) panY = 0;
}

// while the Mac gets going, before full screen takes over: a little computer of our own
static Boolean splash = true;
static void box(Coord x, Coord y, Coord bw, Coord bh, UInt16 corner) {
  RectangleType r;
  RctSetRectangle(&r, x, y, bw, bh);
  WinDrawRectangle(&r, corner);
}
static void paper(Coord x, Coord y, Coord bw, Coord bh, UInt16 corner) {
  RectangleType r;
  RctSetRectangle(&r, x, y, bw, bh);
  WinEraseRectangle(&r, corner);
}
static void startScreen(void) {
  Coord x = W / 2, y = H / 2 - 90, i;
  box(x - 50, y, 100, 96, 10); paper(x - 46, y + 4, 92, 88, 7);      // the case
  box(x - 36, y + 12, 72, 52, 5); paper(x - 33, y + 15, 66, 46, 3);  // the screen
  for (i = 0; i < 3; i++) box(x - 16 + i * 13, y + 35, 6, 6, 0);     // ... waiting
  box(x + 8, y + 76, 28, 4, 0);                                      // the disk slot
  box(x - 40, y + 96, 80, 10, 3);                                    // the foot
  kTextC("Mac", x, y + 122, largeBoldFont);
  kTextC("is starting up", x, y + 148, stdFont);
}

static void draw(void) {
  view(false);
  layout();
  WinEraseWindow();
  if (splash && !missing && !ended) {
    startScreen();
    dirtyTop = MH;
    dirtyBottom = 0;
    return;
  }
  if (oy >= KTITLE) kTitle("Mac", "");
  fullButton();
  if (missing) {
    kTextC("No Mac yet", W / 2, H / 3, largeBoldFont);
    kTextC("Copy over USB into pumpkin/mac/:", W / 2, H / 3 + 40, stdFont);
    kTextC("disk1.dsk and your own ROM", W / 2, H / 3 + 66, stdFont);
    kTextC("(vMac.ROM or Mac128K.ROM)", W / 2, H / 3 + 88, stdFont);
  } else if (ended) {
    kTextC("The Mac is off", W / 2, H / 3, largeBoldFont);
    kTextC("Tap to start it again", W / 2, H / 3 + 40, stdFont);
  } else drawRows(0, MH);
  dirtyTop = MH;
  dirtyBottom = 0;
}

// ------------------------------------------------------------------ the emulator
static void pipes(void) {
  if (rd < 0) rd = open("/tmp/mac.out", O_RDONLY | O_NONBLOCK);
  if (wr < 0) wr = open("/tmp/mac.in", O_WRONLY | O_NONBLOCK);
}
static void shut(void) {
  if (rd >= 0) close(rd);
  if (wr >= 0) close(wr);
  rd = wr = -1;
}

// all that is there; a piece is kept until it is whole
static void receive(void) {
  Int32 n, want, total = 0;
  if (rd < 0) return;
  for (;;) {
    UInt16 top = 0, bottom = 0;
    want = 5;
    if (have >= 5) { top = in[1] << 8 | in[2]; bottom = in[3] << 8 | in[4]; want = 5 + (Int32)(bottom - top) * ROWB; }
    if ((n = read(rd, in + have, want - have)) <= 0) return;
    have += n;
    total += n;
    if (have < 5) continue;
    top = in[1] << 8 | in[2]; bottom = in[3] << 8 | in[4];
    if (in[0] != 'F' || top >= bottom || bottom > MH) { have = 0; return; }   // out of step: the next piece
    if (have < 5 + (UInt32)(bottom - top) * ROWB) continue;
    MemMove(pic + top * ROWB, in + 5, (UInt32)(bottom - top) * ROWB);
    if (top < dirtyTop) dirtyTop = top;
    if (bottom > dirtyBottom) dirtyBottom = bottom;
    changedAt = TimGetTicks();
    have = 0;
    if (total > 4 * MH * ROWB) return;   // the pen is looked at in between
  }
}

static void keep(Boolean save) {
  int fd = open(KEEP, save ? O_WRONLY | O_CREAT | O_TRUNC : O_RDONLY, 0600);
  if (fd < 0) return;
  if (save) {
    if (write(fd, pic, sizeof(pic)) == sizeof(pic) && write(fd, in, have) < 0) have = 0;
  } else if (read(fd, pic, sizeof(pic)) == sizeof(pic)) {
    Int32 n = read(fd, in, sizeof(in));
    have = n > 0 ? n : 0;
  }
  close(fd);
}

static void setFast(Boolean on) {   // e-ink's quick black and white while the picture changes
  if (on == fast) return;
  fast = on;
  if (on) writeFile("/PALM/fast", "1"); else VFSFileDelete(vol, "/PALM/fast");
}

static void full(void) {
  if (!running || away) return;
  view(false);
  setFast(false);
  keep(true);   // the viewer starts from this picture; nothing more is read here until it is back
  away = true;
  stateAt = TimGetTicks();
  writeFile(BASE "/state", "full\n");   // before the request: whatever the helper says next means it is over
  writeFile(BASE "/request", "full\n");
}

static void start(void) {
  MemSet(pic, sizeof(pic), 0);
  have = 0;
  ended = missing = false;
  VFSFileDelete(vol, BASE "/state");
  writeFile(BASE "/request", "start\n");
  running = true;
}

static void poll(void) {
  UInt32 t = TimGetTicks(), sec = SysTicksPerSecond();
  if (away) {
    char s[16];
    if (t - stateAt <= sec / 5) return;
    stateAt = t;
    readFile(BASE "/state", s, sizeof(s));
    if (!s[0] || !StrNCompare(s, "full", 4)) return;
    away = false;
    keep(false);
    stateAt = 0;   // ended or running: looked at just below
    pending = held = false; releaseAt = 0;
    draw();
  }
  if (running && t - stateAt > sec / 2) {
    char s[16];
    stateAt = t;
    readFile(BASE "/state", s, sizeof(s));
    if (!StrNCompare(s, "running", 7)) pipes();
    else if (!StrNCompare(s, "ended", 5) || !StrNCompare(s, "missing", 7)) {
      missing = s[0] == 'm';
      ended = !missing;
      running = false;
      view(false);
      setFast(false);
      shut();
      draw();
    }
  }
  view(running && !away && !kMenuOpen());
  if (!running) return;
  receive();
  if (pending && t >= pressAt) { say("d\n"); pending = false; }
  if (releaseAt && !pending && t >= releaseAt) { say("u\n"); releaseAt = 0; }
  if (dirtyBottom > dirtyTop && t - drawnAt >= sec / 10 && !kMenuOpen() && !splash) {
    setFast(true);
    drawRows(dirtyTop, dirtyBottom);
    dirtyTop = MH;
    dirtyBottom = 0;
    drawnAt = t;
  }
  if (fast && t - changedAt > 3 * sec) setFast(false);
}

// ------------------------------------------------------------------ the pen
static void pen(const EventType *e) {
  if (splash && !ended) return;
  UInt32 t = TimGetTicks(), sec = SysTicksPerSecond();
  Coord x = e->screenX - ox + panX, y = e->screenY - oy + panY;
  if (e->eType == penDownEvent) {
    if (ended) { if (e->screenY > KTITLE) { start(); draw(); } return; }
    if (!running || x < 0 || x >= MW || y < 0 || y >= MH) return;
    if (H < MH && (e->screenY > H - 8 || e->screenY < oy + 8)) {   // the edge of a screen too low for it: move the picture
      Coord to = e->screenY > H - 8 ? MH - H : 0;
      if (to != panY) { panY = to; drawRows(0, MH); view(false); return; }
    }
    // a second tap close by and soon after lands on the first, so that it counts as a double click
    if (t - upAt < sec * 7 / 10 && x - lastX < 8 && lastX - x < 8 && y - lastY < 8 && lastY - y < 8) { x = lastX; y = lastY; }
    held = true; lastX = x; lastY = y; pressAt = t + sec * 6 / 100; pending = true; releaseAt = 0;
    saySpot(x, y);   // the pointer gets there first, the button follows
  } else if (held) {
    x = x < 0 ? 0 : x >= MW ? MW - 1 : x;
    y = y < 0 ? 0 : y >= MH ? MH - 1 : y;
    if (x - lastX > 2 || lastX - x > 2 || y - lastY > 2 || lastY - y > 2 || e->eType == penMoveEvent) saySpot(x, y);
    if (e->eType == penUpEvent) {
      held = false; upAt = t;
      releaseAt = pending ? pressAt + sec * 8 / 100 : t + 1;
    }
  }
}

// ------------------------------------------------------------------ in front and away
static void turnOn(void) {
  char was[8], is[8];
  readFile(BASE "/rotate.was", was, sizeof(was));
  readFile("/PALM/rotate", is, sizeof(is));
  if (!was[0]) writeFile(BASE "/rotate.was", is[0] ? is : "0");   // what to put back (mac.sh does it after a crash)
  if (StrNCompare(is, "90", 2) && StrNCompare(is, "270", 3)) writeFile("/PALM/rotate", "90");
}
static void turnBack(void) {
  char was[8];
  readFile(BASE "/rotate.was", was, sizeof(was));
  writeFile("/PALM/rotate", was[0] == '9' || was[0] == '1' || was[0] == '2' ? was : "0");   // written, not deleted: read at once
  VFSFileDelete(vol, BASE "/rotate.was");
}

// ------------------------------------------------------------------ the keys
// Palm gives characters; the Mac wants the keys of its (US) keyboard: the key that types the character, with Shift.
static void sayKey(UInt16 code, Boolean down) {
  char s[24];
  StrPrintF(s, "k %d %d\n", code, down ? 1 : 0);
  say(s);
}
static Boolean macKey(const EventType *e) {
  static const char plain[] = "abcdefghijklmnopqrstuvwxyz1234567890-=[]\\;',./` ";
  static const char shifted[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZ!@#$%^&*()_+{}|:\"<>?~";
  static const UInt8 codes[] = { 0, 11, 8, 2, 14, 3, 5, 4, 34, 38, 40, 37, 46, 45, 31, 35, 12, 15, 1, 17, 32, 9, 13, 7, 16, 6,
                                 18, 19, 20, 21, 23, 22, 26, 28, 25, 29, 27, 24, 33, 30, 42, 41, 39, 43, 47, 44, 50, 49 };
  UInt16 c = e->data.keyDown.chr, i, code = 0xFFFF;
  Boolean shift = false, cmd = (e->data.keyDown.modifiers & commandKeyMask) != 0;
  if (!running || away || wr < 0 || c >= 256) return false;   // Palm's own keys (Menu, the dock) stay Palm's
  if (c == '\n' || c == '\r') code = 36;
  else if (c == 8) code = 51;
  else if (c == 9) code = 48;
  else if (c == 27) code = 53;
  else if (c == 0x1C) code = 123;
  else if (c == 0x1D) code = 124;
  else if (c == 0x1F || c == vchrPageDown) code = 125;
  else if (c == 0x1E || c == vchrPageUp) code = 126;
  else {
    for (i = 0; plain[i]; i++) if ((UInt8)plain[i] == c) code = codes[i];
    for (i = 0; shifted[i]; i++) if ((UInt8)shifted[i] == c) { code = codes[i]; shift = true; }
  }
  if (code == 0xFFFF) return false;
  if (cmd) sayKey(55, true);
  if (shift) sayKey(56, true);
  sayKey(code, true);
  sayKey(code, false);
  if (shift) sayKey(56, false);
  if (cmd) sayKey(55, false);
  return true;
}

static Boolean handler(EventType *e) {
  switch (e->eType) {
    case frmOpenEvent: FrmDrawForm(FrmGetActiveForm()); draw(); return true;
    case frmUpdateEvent: draw(); return true;
    case winDisplayChangedEvent: draw(); return true;
    case menuEvent:
      if (e->data.menu.itemID == fullCmd) full();
      else if (e->data.menu.itemID == quitCmd) writeFile(BASE "/request", "quit\n");
      else if (e->data.menu.itemID == aboutCmd) { view(false); kAlert(AboutAlert); draw(); }
      return true;
    case penDownEvent: case penMoveEvent: case penUpEvent:
      if (e->eType == penDownEvent && e->screenY < KTITLE && oy >= KTITLE) {
        if (kHit(e->screenX, e->screenY)) { full(); return true; }
        return false;
      }   // the title opens the menu
      pen(e);
      return true;
    default: return false;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 err;
  UInt32 it = vfsIteratorStart;
  char s[16];
  Coord w0 = 0, h0 = 0, w, h;
  UInt32 turnAt, fullAt = 0;   // full screen is how the Mac opens; Back there leads to this window
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  turnAt = TimGetTicks() + SysTicksPerSecond();   // after the input area has folded away, or a gray piece of it stays
  readFile(BASE "/state", s, sizeof(s));
  if (!StrNCompare(s, "running", 7)) {   // it has been waiting
    running = true; ended = missing = false;
    keep(false);
    writeFile(BASE "/request", "resume\n");
  } else start();
  FrmGotoForm(MainForm);
  do {
    kGetEvent(&e, running ? SysTicksPerSecond() / 20 : SysTicksPerSecond() / 2);
    poll();
    if (turnAt && TimGetTicks() >= turnAt) { turnAt = 0; turnOn(); fullAt = TimGetTicks() + SysTicksPerSecond(); }   // turned and drawn first
    if (fullAt && TimGetTicks() >= fullAt && !kMenuOpen()) {
      readFile(BASE "/state", s, sizeof(s));
      if (!running) { fullAt = 0; splash = false; draw(); }   // no Mac
      else if (wr >= 0 && !StrNCompare(s, "running", 7)) { fullAt = 0; full(); splash = false; }   // once the helper has it going
    }
    WinGetDisplayExtent(&w, &h);
    if ((w != w0 || h != h0) && FrmGetActiveForm()) { w0 = w; h0 = h; if (!kMenuOpen()) draw(); }
    if (e.eType == nilEvent) continue;
    if (kMenuOpen()) { if (SysHandleEvent(&e) || kMenu(&e)) continue; }
    else {
      if (SysHandleEvent(&e)) continue;
      if (e.eType == menuEvent) { handler(&e); continue; }
      if (e.eType == keyDownEvent && macKey(&e)) continue;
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
  view(false);
  setFast(false);
  if (running) {   // also with a "full" not yet taken: it must not start over another app
    if (!away) keep(true);
    writeFile(BASE "/request", "pause\n");
  }
  shut();
  if (!turnAt) turnBack();
  FrmCloseAllForms();
  return 0;
}
