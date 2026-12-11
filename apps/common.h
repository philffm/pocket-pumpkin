// Shared helpers for the Kindle PumpkinOS games: flat, black-on-white drawing in standard coordinates.
#include <PalmOS.h>

static Coord gW = 160, gH = 160;

static void G_FitForm(void) {
  FormType *frm = FrmGetActiveForm();
  RectangleType r;
  WinGetDisplayExtent(&gW, &gH);
  RctSetRectangle(&r, 0, 0, gW, gH);
  if (frm) WinSetBounds(FrmGetWindowHandle(frm), &r);
}

// classic Palm form: title tab + standard controls drawn by the OS, then the content area is ours.
// The "New" button (ID NewButton) is kept on the bottom edge of the current screen.
static void G_Clear(void) {
  FormType *frm = FrmGetActiveForm();
  RectangleType r;
  UInt16 idx;
  if (frm) {
    idx = FrmGetObjectIndex(frm, NewButton);
    if (idx != frmInvalidObjectId) FrmSetObjectPosition(frm, idx, 1, gH - 13);
    RctSetRectangle(&r, 0, 0, gW, gH);
    WinEraseRectangle(&r, 0);
    FrmDrawForm(frm);
  }
}

static void G_Text(const char *s, Coord x, Coord y, FontID f, Boolean inv) {
  FontID old = FntSetFont(f);
  if (inv) WinDrawInvertedChars(s, StrLen(s), x, y);
  else WinDrawChars(s, StrLen(s), x, y);
  FntSetFont(old);
}

static void G_TextC(const char *s, Coord cx, Coord cy, FontID f, Boolean inv) {
  FontID old = FntSetFont(f);
  Coord w = FntCharsWidth(s, StrLen(s)), h = FntLineHeight();
  if (inv) WinDrawInvertedChars(s, StrLen(s), cx - w / 2, cy - h / 2);
  else WinDrawChars(s, StrLen(s), cx - w / 2, cy - h / 2);
  FntSetFont(old);
}

static Coord G_TextW(const char *s, FontID f) {
  FontID old = FntSetFont(f);
  Coord w = FntCharsWidth(s, StrLen(s));
  FntSetFont(old);
  return w;
}

static void G_Fill(Coord x, Coord y, Coord w, Coord h, UInt16 corner) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  WinDrawRectangle(&r, corner);
}

static void G_Frame(Coord x, Coord y, Coord w, Coord h) {
  RectangleType r;
  RctSetRectangle(&r, x + 1, y + 1, w - 2, h - 2);
  WinDrawRectangleFrame(roundFrame, &r);
}

static void G_Erase(Coord x, Coord y, Coord w, Coord h, UInt16 corner) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  WinEraseRectangle(&r, corner);
}

// info text right of the Palm title tab; returns the y where content starts
static Coord G_Header(const char *title, const char *info) {
  if (info) G_Text(info, gW - 2 - G_TextW(info, stdFont), 1, stdFont, false);
  return 17;
}

// status line right of the New button
static void G_Footer(const char *s) {
  Coord w = G_TextW(s, stdFont), x = 42;
  if (x + w > gW - 2) x = gW - 2 - w;
  G_Text(s, x, gH - 12, stdFont, false);
}
