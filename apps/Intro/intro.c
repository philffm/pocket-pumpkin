// Intro: a one-minute-feeling, half-minute-long silent film about kindle-palmos, made for e-ink.
// 1-bit pictures (dithered stills from the promo video and real screens), about 26 KB in all, played at
// 5 to 30 frames a second with wipes, slow pans, a VHS-style "PLAY" line and subtitles drawn in Palm fonts.
// While it plays, /PALM/fast asks the Kindle driver (libkindle) for the fast black-and-white A2 waveform; the
// driver writes the screen updates it managed per second to /PALM/fps_now, shown top right.
// Tap the top line to change the frame rate (3, the default, then 5, 10, 15), elsewhere to skip a shot; at the end, tap to
// play again. Home leaves.
#include <PalmOS.h>
#include "resource.h"
#include <VFSMgr.h>
#include "intro_data.h"

static UInt16 FPS = 3;   // what the 2022 Kindle manages in A2 mode
static const UInt16 rates[] = { 3, 5, 10, 15 };
#define UNIT 5   // shot lengths are in fifths of a second
enum { I_RESI, I_PHIL, I_SMILE, I_BENCH, I_HOME, I_AB, I_DATE, I_DECK, I_MEMO, I_FOUR, I_LOCK, NONE = 255 };
#define WIPE 1
#define PAN  2

typedef struct { UInt8 img, fx; UInt8 frames; const char *osd, *big, *sub1, *sub2; } Shot;
static const Shot film[] = {
  { NONE,    0,     8, "",            "1999.",                  "Everyone had an organizer.", "" },
  { I_RESI,  PAN,  16, "DEC.11 1999", NULL,                     "A stylus, Graffiti,", "and no Wi-Fi." },
  { NONE,    0,    12, "",            "Remember the organizer?", "It never really left.", "" },
  { I_PHIL,  PAN,  16, "DEC.11 2026", NULL,                     "2026: Palm OS,", "on a Kindle." },
  { I_HOME,  WIPE, 12, "DEC.11 2026", NULL,                     "Unofficial,", "and it runs." },
  { I_AB,    WIPE, 10, "DEC.11 2026", NULL,                     "Contacts,", "synced with Nextcloud." },
  { I_DATE,  WIPE, 10, "DEC.11 2026", NULL,                     "Calendar,", "both ways." },
  { I_DECK,  WIPE, 10, "DEC.11 2026", NULL,                     "Nextcloud Deck,", "on e-ink." },
  { I_MEMO,  WIPE, 10, "DEC.11 2026", NULL,                     "Nextcloud Notes", "as memos." },
  { I_FOUR,  WIPE, 10, "DEC.11 2026", NULL,                     "Games,", "of course." },
  { I_BENCH, PAN,  14, "DEC.11 2026", NULL,                     "Play with friends.", "" },
  { I_LOCK,  WIPE, 12, "DEC.11 2026", NULL,                     "Lock screen:", "your day at a glance." },
  { I_SMILE, PAN,  16, "DEC.11 2026", NULL,                     "Made for fun. Not affiliated", "with Palm, Amazon or Nextcloud." },
  { NONE,    0,    18, "",            "kindle-palmos",           "github.com/philffm/", "kindle-palmos" },
};
#define NSHOTS (sizeof(film) / sizeof(film[0]))

static BitmapType *bmp[11];
static BitmapType *bmpShown[11];   // high-density wrappers for the screens
static Coord gW, gH;
static UInt16 shot, frame, total;
static Boolean ended;
static UInt16 vol = 0xffff;
static char shownFps[8];

static Boolean volume(void) {
  UInt32 it = vfsIteratorStart;
  return vol != 0xffff || VFSVolumeEnumerate(&vol, &it) == errNone;
}

static void fastMode(Boolean on) {
  if (!volume()) return;
  if (on) VFSFileCreate(vol, "/PALM/fast");   // already there is fine
  else VFSFileDelete(vol, "/PALM/fast");
}

static void readFps(void) {
  FileRef f;
  UInt32 got = 0;
  char b[8];
  shownFps[0] = 0;
  if (!volume() || VFSFileOpen(vol, "/PALM/fps_now", vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, sizeof(b) - 1, b, &got);
  VFSFileClose(f);
  b[got] = 0;
  if (got && b[got - 1] == '\n') b[got - 1] = 0;
  StrCopy(shownFps, b);
}

static UInt16 shotTicks(UInt16 i) { return film[i].frames * FPS / UNIT; }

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

static void loadImages(void) {
  UInt16 i;
  Err err;
  for (i = 0; i < 11; i++) {
    const IntroImage *im = &images[i];
    bmp[i] = BmpCreate(im->w, im->h, 1, NULL, &err);
    if (!bmp[i]) continue;
    unpack(im, BmpGetBits(bmp[i]));
    // the screens are stored at the Kindle's double density; the film stills are drawn pixel-doubled
    bmpShown[i] = i >= I_HOME ? (BitmapType *)BmpCreateBitmapV3(bmp[i], kDensityDouble, BmpGetBits(bmp[i]), NULL) : bmp[i];
  }
}

static void freeImages(void) {
  UInt16 i;
  for (i = 0; i < 11; i++) {
    if (bmpShown[i] && bmpShown[i] != bmp[i]) BmpDelete(bmpShown[i]);
    if (bmp[i]) BmpDelete(bmp[i]);
  }
}

static void centered(const char *s, Coord y, FontID f) {
  FontID old = FntSetFont(f);
  WinDrawChars(s, StrLen(s), (gW - FntCharsWidth(s, StrLen(s))) / 2, y);
  FntSetFont(old);
}

static Boolean full_osd = true;
static void drawOSD(void) {
  RectangleType r;
  char t[16];
  UInt16 secs = total / FPS;
  static UInt16 lastSecs = 0xffff;
  if (!full_osd && secs == lastSecs) return;   // once a second is enough
  lastSecs = secs;
  readFps();
  FontID old = FntSetFont(boldFont);
  RctSetRectangle(&r, 0, 0, gW, 14);
  WinEraseRectangle(&r, 0);
  if (!ended && secs % 2 == 0) WinDrawChars("PLAY \x10", 6, 4, 2);   // blinking, like a camcorder
  if (ended) WinDrawChars("STOP", 4, 4, 2);
  { char osd[24];
    StrPrintF(osd, "SP %u:%02u", secs / 60, secs % 60);
    WinDrawChars(osd, StrLen(osd), gW - 4 - FntCharsWidth(osd, StrLen(osd)), 2); }
  if (shownFps[0]) StrPrintF(t, "%u fps (%s)", FPS, shownFps);
  else StrPrintF(t, "%u fps", FPS);
  FntSetFont(stdFont);
  WinDrawChars(t, StrLen(t), (gW - FntCharsWidth(t, StrLen(t))) / 2, 2);
  FntSetFont(old);
}

static void fitWindow(void) {   // the window follows the screen: taller once the Graffiti area is closed
  RectangleType r;
  WinGetDisplayExtent(&gW, &gH);
  RctSetRectangle(&r, 0, 0, gW, gH);
  WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
}

static void subtitles(Coord y) {   // burned-in style: white on a black band, two lines
  const Shot *s = &film[shot];
  RectangleType r;
  FontID old = FntSetFont(boldFont);
  RctSetRectangle(&r, 0, y, gW, 25);
  WinDrawRectangle(&r, 0);
  WinDrawInvertedChars(s->sub1, StrLen(s->sub1), (gW - FntCharsWidth(s->sub1, StrLen(s->sub1))) / 2, y + 1);
  WinDrawInvertedChars(s->sub2, StrLen(s->sub2), (gW - FntCharsWidth(s->sub2, StrLen(s->sub2))) / 2, y + 13);
  FntSetFont(old);
}

static void drawShot(Boolean full) {
  const Shot *s = &film[shot];
  RectangleType r, clip;
  Coord picY = 15;
  if (full) { fitWindow(); RctSetRectangle(&r, 0, 14, gW, gH - 14); WinEraseRectangle(&r, 0); }
  if (s->img == NONE) {
    if (full) {
      centered(s->big, gH / 2 - 34, largeBoldFont);
      centered(s->sub1, gH / 2 - 8, boldFont);
      centered(s->sub2, gH / 2 + 6, boldFont);
    }
    return;
  }
  if (s->img >= I_HOME) {   // a real screen, 100 x 135 in standard coordinates (double density), framed
    Coord x = (gW - 100) / 2, picH = 135, rows;
    UInt16 wt = FPS * 4 / UNIT;   // wipe down over 0.8 s
    Boolean wiping = s->fx == WIPE && frame < wt;
    if (!full && !wiping) return;
    if (full) { RectangleType f; RctSetRectangle(&f, x - 2, picY - 1, 104, picH + 2); WinDrawRectangleFrame(rectangleFrame, &f); }
    rows = wiping ? picH * (frame + 1) / wt : picH;
    RctSetRectangle(&clip, x, picY, 100, rows);
    WinSetClip(&clip);
    WinDrawBitmap(bmpShown[s->img], x, picY);
    WinResetClip();
    subtitles(gH - 25);
  } else {   // a film still: 168 x 126 low-density pixels (doubled on the Kindle), panned in a 160 x 120 window
    Coord w = 160, h = 120, x = (gW - w) / 2, maxX = 168 - w, maxY = 126 - h;
    UInt16 n = shotTicks(shot) ? shotTicks(shot) : 1;
    Coord ox = (Coord)((Int32)maxX * frame / n), oy = (Coord)((Int32)maxY * frame / n);
    RctSetRectangle(&clip, x, picY, w, h);
    WinSetClip(&clip);
    WinDrawBitmap(bmpShown[s->img], x - ox, picY - oy);
    WinResetClip();
    if (full) subtitles(gH - 25);
  }
}

static void step(void) {
  if (ended) return;
  frame++;
  total++;
  if (frame >= shotTicks(shot)) {
    frame = 0;
    if (shot + 1 < NSHOTS) { shot++; drawShot(true); full_osd = true; }
    else { ended = true; fastMode(false); full_osd = true; centered("Tap to play again", gH - 40, stdFont); }
  } else if (film[shot].fx) drawShot(false);
  full_osd = false;
  drawOSD();
}

static void restart(void) {
  shot = frame = total = 0;
  ended = false;
  full_osd = true;
  fastMode(true);
  drawShot(true);
  drawOSD();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area;
  UInt32 next;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  area = PINGetInputAreaState();
  FrmGotoForm(IntroForm);
  loadImages();
  next = TimGetTicks();
  for (;;) {
    Int32 wait = (Int32)(next - TimGetTicks());
    EvtGetEvent(&e, ended ? evtWaitForever : (wait > 0 ? wait : 0));
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // the whole screen for the film
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent) {
      RectangleType r;
      WinGetDisplayExtent(&gW, &gH);
      RctSetRectangle(&r, 0, 0, gW, gH);
      WinSetBounds(FrmGetWindowHandle(FrmGetActiveForm()), &r);
      WinEraseRectangle(&r, 0);
      if (e.eType == frmOpenEvent) restart(); else { drawShot(true); drawOSD(); }
      continue;
    }
    if (e.eType == penDownEvent) {
      if (e.screenY < 16) {   // the top line: next frame rate
        UInt16 k;
        UInt32 at = (UInt32)total * UNIT / FPS;   // keep the place in the film
        for (k = 0; k < 4 && rates[k] != FPS; k++) ;
        FPS = rates[(k + 1) % 4];
        total = (UInt16)(at * FPS / UNIT);
        frame = 0;
        full_osd = true;
        drawOSD();
        next = TimGetTicks();
        continue;
      }
      if (ended) restart();
      else if (shot + 1 < NSHOTS) { shot++; frame = 0; drawShot(true); drawOSD(); }
      continue;
    }
    if (e.eType == penUpEvent || e.eType == penMoveEvent) continue;
    if (SysHandleEvent(&e)) continue;
    if (e.eType == nilEvent || TimGetTicks() >= next) {
      if (!ended && (Int32)(TimGetTicks() - next) >= 0) { step(); next += SysTicksPerSecond() / FPS; }
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  fastMode(false);
  freeImages();
  PINSetInputAreaState(area);
  return 0;
}
