// Intro: a short story about this port, shown on the Kindle (kindle-palmos).
// "Same system. New body.": a floppy disk finds an organizer from 1996 with a dead battery, builds a time
// machine and finds the same system on an e-reader in 2026, with before and after (sync, writing, screen
// and battery, backup) and how to use it. Nine 1-bit pictures from the design canvas (video/introD),
// each a full screen with Graffiti hidden. They move on by themselves; tap the right side for the next
// picture, the left side for the one before. Before the pictures: the message, when message.sh made one (a message.pdf in the
// Kindle's documents folder): its text and pictures on one or more pages (PALM/Intro/message/text, i<id>).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "intro_data.h"

static Coord gW, gH;
static UInt16 pic;
static UInt32 shownAt;
static Boolean ended;
static UInt16 vol;
#define MSG "/PALM/Intro/message"
static char *msg;          // the text of the message (message.sh): one paragraph a line, "\3id w h" a picture; NULL: none
static UInt16 msgPages;    // how many screens it takes
#define MARGIN 8
#define PICGAP 8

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


// ---- the message
static char *slurp(const char *path, UInt32 max) {   // a whole file (at most max) in new memory, or NULL
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > max) size = max;
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static UInt32 num(const char **p) { UInt32 v = 0; while (**p == ' ') (*p)++; while (**p >= '0' && **p <= '9') v = v * 10 + (*(*p)++ - '0'); return v; }
static Boolean picInfo(const char *p, char *id, UInt16 idMax, Coord *w, Coord *h) {   // "\3id w h"
  UInt16 n = 0;
  if (*p != 3) return false;
  p++;
  while (*p && *p != ' ' && *p != '\n' && n + 1 < idMax) id[n++] = *p++;
  id[n] = 0;
  *w = (Coord)num(&p);
  *h = (Coord)num(&p);
  return n > 0 && *w > 0 && *h > 0;
}
static void kimDraw(const char *d, Coord w, Coord h, UInt8 depth, Coord x, Coord y) {   // a KIM1 file's rows (imgdither), at double density
  UInt16 err, rowb = depth == 1 ? ((w + 15) / 16) * 2 : ((w + 3) / 4) * 2, rb2 = 0;
  UInt8 *bits;
  BitmapType *bmp = BmpCreate3(w, h, 0, kDensityDouble, depth, false, 0, NULL, &err);
  if (!bmp) return;
  bits = (UInt8 *)BmpGetBits(bmp);
  BmpGetDimensions(bmp, NULL, NULL, &rb2);
  if (bits && rb2 > 0) {
    UInt16 r, n = rb2 < rowb ? rb2 : rowb;
    for (r = 0; r < h; r++) MemMove(bits + (UInt32)r * rb2, d + 10 + (UInt32)r * rowb, n);
    WinDrawBitmap(bmp, x, y);
  }
  BmpDelete(bmp);
}
static void drawPicture(const char *p, Coord y) {   // the picture on the line at p, centred, its top at y
  char id[12], path[40];
  Coord pw, ph;
  char *d;
  UInt8 depth;
  if (!picInfo(p, id, sizeof(id), &pw, &ph)) return;
  StrPrintF(path, MSG "/i%s", id);
  if ((d = slurp(path, 100000)) == NULL) return;
  depth = (UInt8)d[8];
  if (d[0] == 'K' && (depth == 1 || depth == 4)) kimDraw(d, pw, ph, depth, (gW - pw / 2) / 2, y);
  MemPtrFree(d);
}
// One walk over the message in pages: the page `want` is drawn when draw is set; the number of pages comes back.
static UInt16 walk(UInt16 want, Boolean draw) {
  const char *p = msg;
  UInt16 page = 0, first = 1;
  Coord y = MARGIN, w = gW - 2 * MARGIN, bottom = gH - MARGIN;
  while (p && *p) {
    const char *e = p;
    Coord lh, need;
    Boolean center;
    if (*p == 3) {   // a picture, a line of its own
      char id[12]; Coord pw, ph;
      while (*e && *e != '\n') e++;
      need = picInfo(p, id, sizeof(id), &pw, &ph) ? ph / 2 + PICGAP : 0;
      if (need && y + need > bottom && y > MARGIN) { page++; y = MARGIN; }
      if (need && draw && page == want) drawPicture(p, y);
      y += need;
      p = *e ? e + 1 : e;
    } else {   // a paragraph, word wrapped; the first one is the heading
      while (*e && *e != '\n') e++;
      center = first || e - p <= 48;   // the first line and every short one (a greeting, a name) stand in the middle, in bold
      FntSetFont(first ? largeBoldFont : center ? boldFont : stdFont);
      lh = FntLineHeight();
      while (p < e) {
        UInt16 n = FntWordWrap(p, w), k = n;
        if (!n) n = 1;
        if (p + n > e) n = e - p;
        k = n;
        while (k > 0 && (p[k - 1] == ' ' || p[k - 1] == '\n')) k--;
        if (y + lh > bottom && y > MARGIN) { page++; y = MARGIN; }
        if (draw && page == want && k > 0) WinDrawChars(p, k, center ? (gW - FntCharsWidth(p, k)) / 2 : MARGIN, y);
        y += lh;
        p += n;
      }
      y += first ? lh / 2 : center ? 6 : 4;
      first = 0;
      p = *e ? e + 1 : e;
    }
  }
  return page + 1;
}

// the order: the message pages first (a message.pdf, if there is one), then the pictures; pic counts through both
static Boolean onMessage(void) { return pic < msgPages; }
static UInt16 picIndex(void) { UInt16 i = pic >= msgPages ? pic - msgPages : 0; return i < NPICS ? i : NPICS - 1; }

static void draw(void) {
  const IntroImage *im = &pictures[picIndex()];
  BitmapType *b, *b2;
  RectangleType r;
  Err err;
  fitWindow();
  RctSetRectangle(&r, 0, 0, gW, gH);
  WinEraseRectangle(&r, 0);
  if (onMessage()) { walk(pic, true); shownAt = TimGetTicks(); return; }   // the message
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
  if (by > 0 && pic + 1 >= msgPages + NPICS) { ended = true; return; }   // the last picture stays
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
  {
    UInt32 it = vfsIteratorStart;
    vol = 0;
    if (VFSVolumeEnumerate(&vol, &it) == errNone) msg = slurp(MSG "/text", 20000);
    if (msg && !*msg) { MemPtrFree(msg); msg = NULL; }
  }
  pic = 0; ended = false; msgPages = 0;
  FrmGotoForm(IntroForm);
  for (;;) {
    Boolean still = ended || onMessage();   // the end, or the message: it waits for a tap
    Int32 wait = still ? evtWaitForever : (Int32)(shownAt + pictures[picIndex()].secs * SysTicksPerSecond() - TimGetTicks());
    EvtGetEvent(&e, still ? evtWaitForever : (wait > 0 ? wait : 0));
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // the whole screen for the story
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) {
      if (msg) { fitWindow(); msgPages = walk(0, false); if (pic >= msgPages + NPICS) pic = msgPages + NPICS - 1; }   // the screen is known now
      draw(); continue;
    }
    if (e.eType == penDownEvent) {
      if (ended) { pic = 0; ended = false; draw(); }   // tap at the end: from the start
      else go(e.screenX < gW / 3 ? -1 : 1);
      continue;
    }
    if (e.eType == penUpEvent || e.eType == penMoveEvent) continue;
    if (SysHandleEvent(&e)) continue;
    if (e.eType == nilEvent) {
      if (!ended && !onMessage() && TimGetTicks() - shownAt >= pictures[picIndex()].secs * SysTicksPerSecond()) go(1);
      continue;
    }
    FrmDispatchEvent(&e);
  }
  if (msg) MemPtrFree(msg);
  FrmCloseAllForms();
  PINSetInputAreaState(area);
  return 0;
}
