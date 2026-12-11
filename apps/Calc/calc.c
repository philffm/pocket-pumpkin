// Calculator: big keys and a tape (kindle-palmos). Variant B of the design canvas.
// Works like a desk calculator: a number, an operation, a number, =. % takes a percent of the first
// number (200 + 10 % = 220). The tape above the result shows the last steps.
#include "resource.h"
#include "../kui.h"

#define CREATOR 'Kclc'
#define TAPE 6
#define SHOWN 4   // tape lines on screen
typedef struct { char op; char val[20]; } TapeLine;
typedef struct { TapeLine tape[TAPE]; UInt16 ntape; } Prefs;
static Prefs s;

static char entry[20];          // what is typed, or the last result
static Boolean typing;          // entry holds typed digits (not a result)
static double acc;              // the first number
static char pend;               // pending operation: + - * / or 0
static Boolean err;

// ------------------------------------------------------------------ numbers
static void fmt(double v, char *out) {   // up to 10 significant digits, no trailing zeros
  char tmp[32];
  Boolean neg = v < 0;
  UInt32 ip;
  double fp;
  Int16 dec, i, len;
  if (neg) v = -v;
  if (v >= 1e10) { StrCopy(out, "Too big"); err = true; return; }
  ip = (UInt32)v;
  StrIToA(tmp, ip);
  len = StrLen(tmp);
  dec = 10 - len; if (dec > 8) dec = 8; if (dec < 0) dec = 0;
  fp = v - (double)ip;
  { double m = 1; for (i = 0; i < dec; i++) m *= 10; fp = fp * m + 0.5;
    if (fp >= m) { ip++; StrIToA(tmp, ip); fp -= m; }
    out[0] = 0; if (neg && (ip || (UInt32)fp)) StrCat(out, "-"); StrCat(out, tmp);
    if (dec > 0 && (UInt32)fp) {
      char f[12]; UInt32 fv = (UInt32)fp;
      for (i = dec - 1; i >= 0; i--) { f[i] = '0' + fv % 10; fv /= 10; }
      f[dec] = 0;
      for (i = dec - 1; i >= 0 && f[i] == '0'; i--) f[i] = 0;
      StrCat(out, "."); StrCat(out, f);
    }
  }
}
static double parse(const char *p) {
  double v = 0, scale = 0;
  Boolean neg = false;
  if (*p == '-') { neg = true; p++; }
  for (; *p; p++) {
    if (*p == '.') { scale = 1; continue; }
    if (*p < '0' || *p > '9') break;
    if (scale) { scale *= 10; v += (*p - '0') / scale; } else v = v * 10 + (*p - '0');
  }
  return neg ? -v : v;
}
static double apply(double a, char op, double b) {
  switch (op) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b;
    case '/': if (b == 0) { err = true; return 0; } return a / b;
  }
  return b;
}
static void tape(char op, const char *val) {
  if (s.ntape == TAPE) { MemMove(&s.tape[0], &s.tape[1], sizeof(TapeLine) * (TAPE - 1)); s.ntape--; }
  s.tape[s.ntape].op = op; StrNCopy(s.tape[s.ntape].val, val, 19); s.tape[s.ntape].val[19] = 0; s.ntape++;
}

// ------------------------------------------------------------------ screen
enum { K_0 = '0', K_DOT = '.', K_ADD = '+', K_SUB = '-', K_MUL = '*', K_DIV = '/', K_EQ = '=', K_C = 'C', K_DEL = 'D', K_PCT = '%', K_NEG = 'N' };
static const char keyIds[20] = { 'C', 'D', '%', '/', '7', '8', '9', '*', '4', '5', '6', '-', '1', '2', '3', '+', '0', '.', 'N', '=' };
static const char *keyLabels[20] = { "C", "Del", "%", "\367", "7", "8", "9", "\327", "4", "5", "6", "-", "1", "2", "3", "+", "0", ".", "+/-", "=" };
static Coord dispY, tapeY;

static char opChar(char op) { return op == '*' ? '\327' : op == '/' ? '\367' : op; }

static void drawTop(void) {
  UInt16 i;
  Coord y, lh = 22;
  char l[4];
  kFill(0, KTITLE, W, dispY + 66 - KTITLE, false);
  for (i = s.ntape > SHOWN ? s.ntape - SHOWN : 0; i < s.ntape; i++) {   // the tape: operation left, number right
    y = tapeY + (i - (s.ntape > SHOWN ? s.ntape - SHOWN : 0)) * lh;
    l[0] = opChar(s.tape[i].op); l[1] = 0;
    kText(l, 16, y, stdFont, false);
    kText(s.tape[i].val, W - 16 - kTextW(s.tape[i].val, stdFont), y, stdFont, false);
    { Coord x; for (x = 12; x < W - 12; x += 6) WinDrawPixel(x, y + lh - 2); }
  }
  {
    // the result in big segment digits, as wide as fits; the pending operation in front
    char op[4] = { 0 };
    Coord dw = 34, dh = 56, t = 8;
    if (pend && !typing) { op[0] = opChar(pend); kText(op, 16, dispY + 20, largeBoldFont, false); }
    if (err || entry[0] == 'T') { kText("Error", W - 16 - kTextW("Error", largeBoldFont), dispY + 20, largeBoldFont, false); }
    else {
      while (dw > 14 && kDigitsW(entry, dw, t) > W - 60) { dw -= 4; dh -= 6; t = dw / 4; }
      kDigits(entry, W - 16 - kDigitsW(entry, dw, t) / 2, dispY + 4 + (56 - dh), dw, dh, t);
    }
  }
}

static void layout(void) {
  Coord gap = 8, cols = 4, rows = 5, kw, kh, top, i;
  kScreen();
  kClear();
  tapeY = KTITLE + 6;
  dispY = tapeY + SHOWN * 22 + 4;
  top = dispY + 72;
  kw = (W - 2 * 12 - (cols - 1) * gap) / cols;
  kh = (H - top - 12 - (rows - 1) * gap) / rows;
  for (i = 0; i < 20; i++) {
    KButton *b = kAdd(keyIds[i], keyLabels[i], 12 + (i % cols) * (kw + gap), top + (i / cols) * (kh + gap), kw, kh);
    b->inv = keyIds[i] == '/' || keyIds[i] == '*' || keyIds[i] == '-' || keyIds[i] == '+' || keyIds[i] == '=';
  }
}

static void drawAll(void) {
  UInt16 i;
  layout();
  kFill(0, 0, W, H, false);
  kTitle("Calc", "tape");
  drawTop();
  for (i = 0; i < nkb; i++) kDrawButton(&kb[i], largeBoldFont);
}

// ------------------------------------------------------------------ keys
static void key(char k) {
  double v;
  if (err && k != 'C') return;
  switch (k) {
    case 'C':
      if (typing && StrCompare(entry, "0")) { StrCopy(entry, "0"); }   // first C clears the entry, then all
      else { StrCopy(entry, "0"); acc = 0; pend = 0; err = false; }
      typing = false;
      break;
    case 'D':
      if (typing) { UInt16 n = StrLen(entry); if (n > 1) entry[n - 1] = 0; else StrCopy(entry, "0"); if (!StrCompare(entry, "-")) StrCopy(entry, "0"); }
      break;
    case 'N':
      if (entry[0] == '-') MemMove(entry, entry + 1, StrLen(entry)); else if (StrCompare(entry, "0")) { MemMove(entry + 1, entry, StrLen(entry) + 1); entry[0] = '-'; }
      break;
    case '.':
      if (!typing) { StrCopy(entry, "0"); typing = true; }
      if (!StrChr(entry, '.') && StrLen(entry) < 16) StrCat(entry, ".");
      break;
    case '+': case '-': case '*': case '/':
      v = parse(entry);
      if (pend && typing) { tape(pend, entry); acc = apply(acc, pend, v); fmt(acc, entry); }
      else if (!pend || !typing) {
        if (!pend && !(s.ntape && s.tape[s.ntape - 1].op == '=' && !StrCompare(s.tape[s.ntape - 1].val, entry))) tape(' ', entry);
        acc = v;
      }
      pend = k; typing = false;
      break;
    case '%':
      if (pend) { v = acc * parse(entry) / 100; fmt(v, entry); typing = true; }
      break;
    case '=':
      if (!pend) break;
      tape(pend, entry);
      acc = apply(acc, pend, parse(entry));
      fmt(acc, entry);
      tape('=', entry);
      pend = 0; typing = false;
      break;
    default:   // a digit
      if (!typing) { StrCopy(entry, "0"); typing = true; }
      if (StrLen(entry) >= 12) break;
      if (!StrCompare(entry, "0")) entry[0] = k; else if (!StrCompare(entry, "-0")) entry[1] = k; else { UInt16 n = StrLen(entry); entry[n] = k; entry[n + 1] = 0; }
  }
  drawTop();
}

static void flash(KButton *b) {   // a pressed key shows inverted for a moment
  b->inv = !b->inv; kDrawButton(b, largeBoldFont);
  SysTaskDelay(SysTicksPerSecond() / 12);
  b->inv = !b->inv; kDrawButton(b, largeBoldFont);
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, prev, size = sizeof(s), er;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  MemSet(&s, sizeof(s), 0);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s)) MemSet(&s, sizeof(s), 0);
  StrCopy(entry, s.ntape ? s.tape[s.ntape - 1].val : "0");
  if (s.ntape && s.tape[s.ntape - 1].op != '=') StrCopy(entry, "0");
  area = PINGetInputAreaState();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, evtWaitForever);
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);   // room for big keys
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) { drawAll(); continue; }
    if (e.eType == penDownEvent) {
      KButton *b = kHit(e.screenX, e.screenY);
      if (b) { flash(b); key((char)b->id); }
      continue;
    }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {   // Graffiti or keyboard
      WChar c = e.data.keyDown.chr;
      if ((c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-' || c == '*' || c == '/' || c == '=' || c == '%') { key((char)c); continue; }
      if (c == chrBackspace) { key('D'); continue; }
      if (c == chrLineFeed) { key('='); continue; }
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == clearTapeCmd) s.ntape = 0;
      if (e.data.menu.itemID == copyCmd) ClipboardAddItem(clipboardText, entry, StrLen(entry));
      drawAll();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  PrefSetAppPreferences(CREATOR, 0, 1, &s, sizeof(s), true);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return 0;
}
