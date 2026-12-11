// Intro: a short story about this port, shown on the Kindle (kindle-palmos).
// "Same system. New body.": a floppy disk finds an organizer from 1996 with a dead battery, builds a time
// machine and finds the same system on an e-reader in 2026, with before and after (sync, writing, screen
// and battery, backup) and how to use it. Nine 1-bit pictures from the design canvas (video/introD),
// each a full screen with Graffiti hidden. They move on by themselves; tap the right side for the next
// picture, the left side for the one before.
#include <PalmOS.h>
#include "resource.h"
#include "intro_data.h"

static Coord gW, gH;
static UInt16 pic;
static UInt32 shownAt;
static Boolean ended;

static void unpack(const IntroImage *im, UInt8 *dst) {   // LZSS: flag byte, then 8 literals or (offset 12 bits, length 4 bits)
  const UInt8 *s = im->data, *e = im->data + im->len;
  UInt32 o = 0;
  if (im->len == im->rawLen) { MemMove(dst, im->data, im->rawLen); return; }
  while (s < e && o < im->rawLen) {
    UInt8 flags = *s++, b;
    for (b = 0; b < 8 && s < e && o < im->rawLen; b++) {
      if (flags & (1 << b)) {
        UInt16 off = (s[0] << 4) | (s[1] >> 4), len = (s[1] & 15) + 3, k;
        s += 2;
        for (k = 0; k < len && o < im->rawLen; k++, o++) dst[o] = dst[o - off];
      } else dst[o++] = *s++;
    }
  }
}

static void fitWindow(void) {   // the window covers the whole screen (taller once the Graffiti area is closed)
  RectangleType r;
  WinGetDisplayExtent(&gW, &gH);
  RctSetRectangle(&r, 0, 0, gW, gH);
  WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
}

static void draw(void) {
  const IntroImage *im = &pictures[pic];
  BitmapType *b, *b2;
  RectangleType r;
  Err err;
  fitWindow();
  RctSetRectangle(&r, 0, 0, gW, gH);
  WinEraseRectangle(&r, 0);
  if ((b = BmpCreate(im->w, im->h, 1, NULL, &err)) != NULL) {
    unpack(im, BmpGetBits(b));
    // stored at the Kindle's double density: 201 x 225 in standard coordinates, the whole app area
    if ((b2 = (BitmapType *)BmpCreateBitmapV3(b, kDensityDouble, BmpGetBits(b), NULL)) != NULL) {
      WinDrawBitmap(b2, (gW - im->w / 2) / 2, (gH - im->h / 2) / 2);
      BmpDelete(b2);
    }
    BmpDelete(b);
  }
  shownAt = TimGetTicks();
}

static void go(Int16 by) {
  if (by > 0 && pic + 1 >= NPICS) { ended = true; return; }   // the last picture stays
  if (by < 0 && pic == 0) return;
  pic += by;
  ended = false;
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  area = PINGetInputAreaState();
  pic = 0; ended = false;
  FrmGotoForm(IntroForm);
  for (;;) {
    Int32 wait = ended ? evtWaitForever : (Int32)(shownAt + pictures[pic].secs * SysTicksPerSecond() - TimGetTicks());
    EvtGetEvent(&e, ended ? evtWaitForever : (wait > 0 ? wait : 0));
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // the whole screen for the story
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == penDownEvent) {
      if (ended) { pic = 0; ended = false; draw(); }   // tap at the end: from the start
      else go(e.screenX < gW / 3 ? -1 : 1);
      continue;
    }
    if (e.eType == penUpEvent || e.eType == penMoveEvent) continue;
    if (SysHandleEvent(&e)) continue;
    if (e.eType == nilEvent) {
      if (!ended && TimGetTicks() - shownAt >= pictures[pic].secs * SysTicksPerSecond()) go(1);
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  PINSetInputAreaState(area);
  return 0;
}
