// Calculator (kindle-palmos): big keys, and six views in a drop-down at the top right (design canvas, LangCalc):
// Tape (variant B: a desk calculator with the tape of the last steps), Scientific, VAT and tip, Units, Date and time, Programmer.
// Tape works like a desk calculator: a number, an operation, a number, =. % takes a percent of the first number (200 + 10 % = 220).
// The arithmetic of the other views is in calcmath.h (plain C, tested on the Mac: tools/calc_test.sh).
#define KMAXB 48
#include "resource.h"
#include "../kui.h"
#include "calcmath.h"

#define CREATOR 'Kclc'
#define TAPE 6
#define SHOWN 4   // tape lines on screen
enum { V_TAPE, V_SCI, V_VAT, V_UNITS, V_DATE, V_PROG, NVIEWS };
static const char *viewName[NVIEWS] = { "Tape", "Scientific", "VAT and tip", "Units", "Date and time", "Programmer" };
typedef struct { char op; char val[20]; } TapeLine;
typedef struct {
  TapeLine tape[TAPE]; UInt16 ntape;
  UInt8 view, rad, vmode, tip, people, ucat, base, dmode;
  UInt8 ufrom[CM_NCAT], uto[CM_NCAT];
  double rate;   // VAT rate in percent
} Prefs;
static Prefs s;
static UInt8 popup;   // the view list is open

// ids of the buttons: digits and operations are their own characters; the rest above 255
enum { B_TRIGGER = 256, B_ITEM = 270,
  S_2ND = 300, S_LP, S_RP, S_SIN, S_COS, S_TAN, S_LN, S_LOG, S_SQ, S_SQRT, S_POW, S_INV, S_FACT, S_PI, S_E, S_EXP, S_RAD,
  V_NG = 330, V_GN, V_R7, V_R19, V_TIP, V_MINUS, V_PLUS, V_AMT, V_RATE, V_FIELD,
  U_CAT = 340, U_FROM = 350, U_SWAP, U_TO,
  D_MODE = 360, D_A = 370, D_B, D_TODAY, D_FIELD,
  P_BASE = 380, P_AND = 390, P_OR, P_XOR, P_SHL, P_SHR, P_NOT };

static Coord y0;            // the first free row under the title
static char copyText[40];   // what Menu > Copy result copies

// ------------------------------------------------------------------ small helpers
static void bigNumber(const char *t, Coord y, Coord h, Coord right) {   // segment digits where the text is only digits, else text
  Boolean digits = true;
  const char *p;
  Coord dw = 34, dh = h, th = 8;
  for (p = t; *p; p++) if (!((*p >= '0' && *p <= '9') || *p == '.' || *p == '-' || *p == ':')) digits = false;
  kFill(0, y, W, h + 4, false);
  if (digits) {
    dh = h; dw = h * 34 / 56; th = dw / 4; if (th < 3) th = 3;
    while (dw > 12 && kDigitsW(t, dw, th) > right - 24) { dw -= 3; dh = dh * 9 / 10; th = dw / 4; if (th < 3) th = 3; }
    kDigits(t, right - kDigitsW(t, dw, th) / 2, y + (h - dh) / 2, dw, dh, th);
  } else {
    kText(t, right - 4 - kTextW(t, largeBoldFont), y + h / 2 - 10, largeBoldFont, false);
  }
}
static FontID labelFont(const char *l, UInt16 cols) { return StrLen(l) <= 3 && cols <= 5 ? largeBoldFont : boldFont; }
typedef struct { UInt16 id; const char *label; UInt8 span; UInt8 inv; } Cell;
// a grid of buttons from the cells, left to right, cols wide, in the area x0, top .. bottom
static void grid(Coord top, Coord bottom, UInt16 cols, UInt16 rows, const Cell *c, UInt16 n, Coord gap) {
  Coord kw = (W - 24 - (Coord)(cols - 1) * gap) / (Coord)cols, kh = (bottom - top - (Coord)(rows - 1) * gap) / (Coord)rows;
  UInt16 i, col = 0, row = 0;
  for (i = 0; i < n; i++) {
    if (c[i].label) {
      Coord w = kw * c[i].span + gap * (c[i].span - 1);
      KButton *b = kAdd(c[i].id, c[i].label, 12 + (Coord)col * (kw + gap), top + (Coord)row * (kh + gap), w, kh);
      b->inv = c[i].inv;
    }
    col += c[i].span;
    if (col >= cols) { col = 0; row++; }
  }
}
static void textRow(const char *l, const char *v, Coord y, FontID f) {   // a label left, a value right, a dotted rule under
  kText(l, 14, y, f, false);
  kText(v, W - 14 - kTextW(v, f), y, f, false);
}
static void triangle(Coord x, Coord cy) { Coord k; for (k = 0; k < 5; k++) kFill(x + k, cy + k - 2, 9 - 2 * k, 1, true); }

// an entry such as "12.5": digits, one point, Del, C, +/-. Returns true when it changed
static Boolean edit(char *buf, UInt16 cap, UInt16 k, Boolean neg) {
  UInt16 n = StrLen(buf);
  if (k >= '0' && k <= '9') {
    if (n >= cap) return false;
    if (!StrCompare(buf, "0")) { buf[0] = (char)k; return true; }
    if (!StrCompare(buf, "-0")) { buf[1] = (char)k; return true; }
    buf[n] = (char)k; buf[n + 1] = 0; return true;
  }
  if (k == '.') { if (!n) StrCopy(buf, "0"); if (!StrChr(buf, '.') && StrLen(buf) < cap) StrCat(buf, "."); return true; }
  if (k == 'D') { if (n) buf[n - 1] = 0; if (!StrCompare(buf, "-")) buf[0] = 0; return true; }
  if (k == 'C') { buf[0] = 0; return true; }
  if (k == 'N' && neg) { if (buf[0] == '-') MemMove(buf, buf + 1, n); else if (n && StrCompare(buf, "0")) { MemMove(buf + 1, buf, n + 1); buf[0] = '-'; } return true; }
  return false;
}

// ================================================================== Tape
static char entry[20];          // what is typed, or the last result
static Boolean typing;          // entry holds typed digits (not a result)
static double acc;              // the first number
static char pend;               // pending operation: + - * / or 0
static Boolean err;

static void fmt(double v, char *out) {   // up to 10 significant digits, no trailing zeros
  if (v >= 1e10 || v <= -1e10) { StrCopy(out, "Too big"); err = true; return; }
  if (v != 0 && cmAbs(v) < 1e-6) {   // no exponent on the tape: eight decimals, as before
    UInt16 k = 0;
    if (v < 0) out[k++] = '-';
    cmFixed(cmAbs(v), 8, out + k);
    if (!StrCompare(out + k, "0")) out[0] = '0', out[1] = 0;
    return;
  }
  cmFmt(v, out);
}
static double parse(const char *p) { return cmParse(p); }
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
static Coord dispY, tapeY;
static char opChar(char op) { return op == '*' ? '\327' : op == '/' ? '\367' : op; }

static void tapeTop(void) {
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
    char op[4] = { 0 };
    Coord dw = 34, dh = 56, t = 8;
    if (pend && !typing) { op[0] = opChar(pend); kText(op, 16, dispY + 20, largeBoldFont, false); }
    if (err || entry[0] == 'T') { kText("Error", W - 16 - kTextW("Error", largeBoldFont), dispY + 20, largeBoldFont, false); }
    else {
      while (dw > 14 && kDigitsW(entry, dw, t) > W - 60) { dw -= 4; dh -= 6; t = dw / 4; }
      kDigits(entry, W - 16 - kDigitsW(entry, dw, t) / 2, dispY + 4 + (56 - dh), dw, dh, t);
    }
  }
  StrCopy(copyText, entry);
}
static void tapeBuild(void) {
  static const char keyIds[20] = { 'C', 'D', '%', '/', '7', '8', '9', '*', '4', '5', '6', '-', '1', '2', '3', '+', '0', '.', 'N', '=' };
  static const char *keyLabels[20] = { "C", "Del", "%", "\367", "7", "8", "9", "\327", "4", "5", "6", "-", "1", "2", "3", "+", "0", ".", "+/-", "=" };
  Coord gap = 8, cols = 4, rows = 5, kw, kh, top, i;
  tapeY = KTITLE + 6;
  dispY = tapeY + SHOWN * 22 + 4;
  top = dispY + 72;
  kw = (W - 2 * 12 - (cols - 1) * gap) / cols;
  kh = (H - top - 12 - (rows - 1) * gap) / rows;
  for (i = 0; i < 20; i++) {
    KButton *b = kAdd((UInt16)keyIds[i], keyLabels[i], 12 + (i % cols) * (kw + gap), top + (i / cols) * (kh + gap), kw, kh);
    b->inv = keyIds[i] == '/' || keyIds[i] == '*' || keyIds[i] == '-' || keyIds[i] == '+' || keyIds[i] == '=';
  }
}
static void tapeKey(char k) {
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
}

// ================================================================== Scientific
static char ex[100];       // the expression as typed: sin(30)*2
static char sres[28];      // the last result
static Boolean second, sdone, serr;

static void sciShow(void) {   // the expression, the result
  char shown[120];
  UInt16 i, n = 0;
  for (i = 0; ex[i] && n < 110; i++) shown[n++] = ex[i] == '*' ? '\327' : ex[i] == '/' ? '\367' : ex[i];
  shown[n] = 0;
  kFill(0, y0, W, 70, false);
  { Coord w = kTextW(shown, stdFont); const char *t = shown; while (w > W - 28 && *t) { t++; w = kTextW(t, stdFont); }   // the end of a long expression
    kText(t, W - 14 - w, y0 + 2, stdFont, false); }
  if (serr) kText("Error", W - 14 - kTextW("Error", largeBoldFont), y0 + 30, largeBoldFont, false);
  else bigNumber(sres[0] ? sres : "0", y0 + 24, 42, W - 14 - 12);
  StrCopy(copyText, sres[0] ? sres : "0");
}
static void sciBuild(void) {
  static const char *f2[5] = { "sin", "cos", "tan", "ln", "log" }, *f2b[5] = { "asin", "acos", "atan", "e^x", "10^x" };
  const Cell c[35] = {
    { S_2ND, "2nd", 1, 0 }, { S_LP, "(", 1, 0 }, { S_RP, ")", 1, 0 }, { 'D', "Del", 1, 0 }, { 'C', "C", 1, 0 },
    { S_SIN, second ? f2b[0] : f2[0], 1, 0 }, { S_COS, second ? f2b[1] : f2[1], 1, 0 }, { S_TAN, second ? f2b[2] : f2[2], 1, 0 }, { S_LN, second ? f2b[3] : f2[3], 1, 0 }, { S_LOG, second ? f2b[4] : f2[4], 1, 0 },
    { S_SQ, "x\262", 1, 0 }, { S_SQRT, "sqrt", 1, 0 }, { S_POW, "x^y", 1, 0 }, { S_INV, "1/x", 1, 0 }, { S_FACT, "n!", 1, 0 },
    { '7', "7", 1, 0 }, { '8', "8", 1, 0 }, { '9', "9", 1, 0 }, { '/', "\367", 1, 1 }, { S_PI, "pi", 1, 0 },
    { '4', "4", 1, 0 }, { '5', "5", 1, 0 }, { '6', "6", 1, 0 }, { '*', "\327", 1, 1 }, { S_E, "e", 1, 0 },
    { '1', "1", 1, 0 }, { '2', "2", 1, 0 }, { '3', "3", 1, 0 }, { '-', "-", 1, 1 }, { S_EXP, "EXP", 1, 0 },
    { '0', "0", 1, 0 }, { '.', ".", 1, 0 }, { 'N', "+/-", 1, 0 }, { '+', "+", 1, 1 }, { '=', "=", 1, 1 } };
  KButton *r = kAdd(S_RAD, s.rad ? "RAD" : "DEG", 12, y0 + 70, 76, 26);
  (void)r;
  grid(y0 + 102, H - 8, 5, 7, c, 35, 6);
  { KButton *b = kFind(S_2ND); if (b) b->on = second; }
}
static void sciAdd(const char *t) {
  UInt16 n = StrLen(ex), m = StrLen(t);
  if (n + m >= sizeof(ex) - 1) return;
  StrCopy(ex + n, t);
}
static Boolean sciIsOp(char c) { return c == '+' || c == '-' || c == '*' || c == '/' || c == '^'; }
static void sciEval(void) {
  int er;
  double v = cmEval(ex, s.rad, &er);
  if (er || v != v || v >= 1e300 || v <= -1e300) { serr = true; sres[0] = 0; return; }
  cmFmt(v, sres);
  serr = false; sdone = true;
}
static void sciKey(UInt16 k) {
  UInt16 n;
  if (serr && k != 'C' && k != 'D') { ex[0] = 0; serr = false; sres[0] = 0; }
  if (sdone && k != '=' && k != S_2ND && k != S_RAD) {   // after a result: an operation goes on with it, anything else begins anew
    if (k == '+' || k == '-' || k == '*' || k == '/' || k == S_POW || k == S_SQ || k == S_INV || k == S_FACT) { StrCopy(ex, sres); }
    else if (k != 'D') { ex[0] = 0; }
    sdone = false;
    if (k == 'C') sres[0] = 0;
  }
  switch (k) {
    case S_2ND: second = !second; return;
    case S_RAD: s.rad = !s.rad; return;
    case 'C': ex[0] = 0; sres[0] = 0; serr = false; sdone = false; return;
    case 'D':
      n = StrLen(ex);
      if (!n) return;
      if (ex[n - 1] == '(') { ex[--n] = 0; while (n && ex[n - 1] >= 'a' && ex[n - 1] <= 'z') ex[--n] = 0; }   // a function goes at once
      else ex[n - 1] = 0;
      return;
    case '=': if (ex[0]) sciEval(); return;
    case S_LP: sciAdd("("); return;
    case S_RP: sciAdd(")"); return;
    case S_SIN: sciAdd(second ? "asin(" : "sin("); second = false; return;
    case S_COS: sciAdd(second ? "acos(" : "cos("); second = false; return;
    case S_TAN: sciAdd(second ? "atan(" : "tan("); second = false; return;
    case S_LN: sciAdd(second ? "exp(" : "ln("); second = false; return;
    case S_LOG: sciAdd(second ? "10^(" : "log("); second = false; return;
    case S_SQ: sciAdd("^2"); return;
    case S_SQRT: sciAdd("sqrt("); return;
    case S_POW: sciAdd("^"); return;
    case S_INV: sciAdd("^(-1)"); return;
    case S_FACT: sciAdd("!"); return;
    case S_PI: sciAdd("pi"); return;
    case S_E: sciAdd("e"); return;
    case S_EXP: sciAdd("E"); return;
    case 'N': {   // the sign of the last number
      UInt16 i = StrLen(ex);
      while (i && ((ex[i - 1] >= '0' && ex[i - 1] <= '9') || ex[i - 1] == '.' || ex[i - 1] == 'E')) i--;
      if (i && ex[i - 1] == '-' && (i == 1 || ex[i - 2] == '(' || sciIsOp(ex[i - 2]))) MemMove(ex + i - 1, ex + i, StrLen(ex) - i + 1);
      else if (StrLen(ex) < sizeof(ex) - 2) { MemMove(ex + i + 1, ex + i, StrLen(ex) - i + 1); ex[i] = '-'; }
      return; }
    default: { char t[2]; t[0] = (char)k; t[1] = 0; sciAdd(t); }
  }
}

// ================================================================== VAT and tip
static char vamt[16], vrt[10];
static UInt8 vfield;   // 0: the amount is typed, 1: the rate
static char vl[6][28];
static void vatTexts(char *net, char *vat, char *gross, double *total, double *each) {
  double amt = cmParse(vamt), r = s.rate, n, g, v;
  if (!s.vmode) { n = amt; v = n * r / 100; g = n + v; } else { g = amt; n = g / (1 + r / 100); v = g - n; }
  cmFmt(n, net); cmFmt(v, vat); cmFmt(g, gross);
  *total = g * (1 + s.tip / 100.0);
  *each = *total / s.people;
}
static void vatShow(void) {
  char net[24], vat[24], gross[24], t[24], e[24], l[40];
  double total, each;
  KButton *a = kFind(V_AMT), *r = kFind(V_RATE);
  vatTexts(net, vat, gross, &total, &each);
  if (a) { StrCopy(vl[0], vamt[0] ? vamt : "0"); a->label = vl[0]; a->on = vfield == 0; kDrawButton(a, largeBoldFont); }
  if (r) { StrCopy(vl[1], vrt[0] ? vrt : "0"); StrCat(vl[1], " %"); r->label = vl[1]; r->on = vfield == 1; kDrawButton(r, largeBoldFont); }
  kFill(0, y0 + 56, W, 92, false);
  textRow("Net", net, y0 + 58, boldFont);
  StrCopy(l, "VAT "); StrCat(l, vrt[0] ? vrt : "0"); StrCat(l, " %");
  textRow(l, vat, y0 + 80, boldFont);
  textRow("Gross", gross, y0 + 102, boldFont);
  cmFmt(total, t); cmFmt(each, e);
  if (s.tip || s.people > 1) {
    if (s.tip && s.people > 1) { StrPrintF(l, "Each of %d, tip %d", (int)s.people, (int)s.tip); StrCat(l, " %"); }
    else if (s.people > 1) StrPrintF(l, "Each of %d", (int)s.people);
    else { StrPrintF(l, "With tip %d", (int)s.tip); StrCat(l, " %"); }
    textRow(l, e, y0 + 124, boldFont);
    StrCopy(copyText, e);
  } else StrCopy(copyText, gross);
}
static void vatBuild(void) {
  const Cell c[16] = {
    { '7', "7", 1, 0 }, { '8', "8", 1, 0 }, { '9', "9", 1, 0 }, { 'D', "Del", 1, 0 },
    { '4', "4", 1, 0 }, { '5', "5", 1, 0 }, { '6', "6", 1, 0 }, { 'C', "C", 1, 0 },
    { '1', "1", 1, 0 }, { '2', "2", 1, 0 }, { '3', "3", 1, 0 }, { '.', ".", 1, 0 },
    { '0', "0", 2, 0 }, { V_FIELD, vfield ? "Amount" : "Rate", 2, 0 } };
  static char tipL[12];
  Coord w2 = (W - 24 - KGAP) / 2, wr;
  KButton *b;
  b = kAdd(V_AMT, "", 12, y0, W - 24 - 130 - KGAP, 50);
  b = kAdd(V_RATE, "", W - 12 - 130, y0, 130, 50);
  (void)b;
  b = kAdd(V_NG, "Net to gross", 12, y0 + 156, w2, 38); b->on = !s.vmode;
  b = kAdd(V_GN, "Gross to net", 12 + w2 + KGAP, y0 + 156, w2, 38); b->on = s.vmode;
  wr = (W - 24 - 5 * 6) / 6;
  b = kAdd(V_R7, "7 %", 12, y0 + 200, wr, 38); b->on = s.rate == 7;
  b = kAdd(V_R19, "19 %", 12 + (wr + 6), y0 + 200, wr, 38); b->on = s.rate == 19;
  StrPrintF(tipL, "Tip %d", (int)s.tip); StrCat(tipL, " %");
  b = kAdd(V_TIP, tipL, 12 + 2 * (wr + 6), y0 + 200, 2 * wr + 6, 38); b->on = s.tip > 0;
  kAdd(V_MINUS, "-", 12 + 4 * (wr + 6) - 0, y0 + 200, wr, 38);
  kAdd(V_PLUS, "+", 12 + 5 * (wr + 6), y0 + 200, wr, 38);
  grid(y0 + 246, H - 8, 4, 4, c, 14, 6);
}
static void vatKey(UInt16 k) {
  if (k == V_FIELD) { vfield = !vfield; return; }
  if (k == V_AMT) { vfield = 0; return; }
  if (k == V_RATE) { vfield = 1; return; }
  if ((k >= '0' && k <= '9') || k == '.' || k == 'D' || k == 'C') {
    if (vfield) { edit(vrt, 6, k, false); s.rate = cmParse(vrt); }
    else edit(vamt, 11, k, false);
    return;
  }
  switch (k) {
    case V_NG: s.vmode = 0; break;
    case V_GN: s.vmode = 1; break;
    case V_R7: s.rate = 7; StrCopy(vrt, "7"); break;
    case V_R19: s.rate = 19; StrCopy(vrt, "19"); break;
    case V_TIP: s.tip = s.tip == 0 ? 5 : s.tip == 5 ? 10 : s.tip == 10 ? 15 : 0; break;
    case V_MINUS: if (s.people > 1) s.people--; break;
    case V_PLUS: if (s.people < 20) s.people++; break;
  }
}

// ================================================================== Units
static char uval[20];
static void unitsShow(void) {
  char out[30], res[40];
  int er;
  double v = cmParse(uval), r = cmConvert(s.ucat, s.ufrom[s.ucat], s.uto[s.ucat], v, &er);
  const CmUnit *u = cmCat(s.ucat);
  kFill(0, y0 + 98, W, 104, false);
  StrCopy(out, uval[0] ? uval : "0");
  bigNumber(out, y0 + 100, 44, W - 14 - 12);
  kText(u[s.ufrom[s.ucat]].name, 14, y0 + 112, boldFont, false);
  if (er) { StrCopy(res, "-"); } else cmFmt(r, res);
  bigNumber(res, y0 + 152, 44, W - 14 - 12);
  kText(u[s.uto[s.ucat]].name, 14, y0 + 164, boldFont, false);
  StrCopy(copyText, res);
}
static void unitsBuild(void) {
  const Cell c[14] = {
    { '7', "7", 1, 0 }, { '8', "8", 1, 0 }, { '9', "9", 1, 0 }, { 'D', "Del", 1, 0 },
    { '4', "4", 1, 0 }, { '5', "5", 1, 0 }, { '6', "6", 1, 0 }, { 'C', "C", 1, 0 },
    { '1', "1", 1, 0 }, { '2', "2", 1, 0 }, { '3', "3", 1, 0 }, { '.', ".", 1, 0 },
    { '0', "0", 2, 0 }, { 'N', "+/-", 2, 0 } };
  Coord cw = (W - 24 - 4 * 4) / 5, wu = (W - 24 - 2 * KGAP - 60) / 2;
  UInt16 i;
  const CmUnit *u = cmCat(s.ucat);
  KButton *b;
  for (i = 0; i < CM_NCAT; i++) { b = kAdd((UInt16)(U_CAT + i), cmCatName[i], 12 + (Coord)i * (cw + 4), y0, cw, 38); b->on = i == s.ucat; }
  kAdd(U_FROM, u[s.ufrom[s.ucat]].name, 12, y0 + 46, wu, 44);
  kAdd(U_SWAP, "Swap", 12 + wu + KGAP, y0 + 46, 60, 44);
  kAdd(U_TO, u[s.uto[s.ucat]].name, 12 + wu + 60 + 2 * KGAP, y0 + 46, wu, 44);
  grid(y0 + 206, H - 8, 4, 4, c, 14, 6);
}
static void unitsKey(UInt16 k) {
  UInt8 *f = &s.ufrom[s.ucat], *t = &s.uto[s.ucat];
  if (k >= U_CAT && k < U_CAT + CM_NCAT) { s.ucat = (UInt8)(k - U_CAT); return; }
  if (k == U_FROM) { *f = (UInt8)((*f + 1) % cmCatN[s.ucat]); return; }
  if (k == U_TO) { *t = (UInt8)((*t + 1) % cmCatN[s.ucat]); return; }
  if (k == U_SWAP) { UInt8 x = *f; *f = *t; *t = x; return; }
  edit(uval, 14, k, true);
}

// ================================================================== Date and time
static char dA[12], dB[12];   // between: two dates typed as digits; add: a date and a number of days (signed)
static UInt8 dfield;
static char tin[12];          // time sum: the entry (h:mm, or hours as 1.5), and the lines
static long ttotal;           // minutes
static char tlog[4][20];
static char dres[3][40];

static Boolean parseDate(const char *d, long *days) {
  int y, m, dd;
  if (StrLen(d) != 8) return false;
  y = (d[0] - '0') * 1000 + (d[1] - '0') * 100 + (d[2] - '0') * 10 + (d[3] - '0');
  m = (d[4] - '0') * 10 + (d[5] - '0');
  dd = (d[6] - '0') * 10 + (d[7] - '0');
  if (!cmValidDate(y, m, dd)) return false;
  *days = cmDays(y, m, dd);
  return true;
}
static void dateText(long days, char *out) {
  int y, m, d;
  cmCivil(days, &y, &m, &d);
  StrPrintF(out, "%s %d-%d%d-%d%d", kDay[cmWeekday(days)], y, m / 10, m % 10, d / 10, d % 10);
}
static void minText(long m, char *out) {
  char t[16];
  Boolean neg = m < 0;
  if (neg) m = -m;
  StrPrintF(t, "%d:%d%d", (int)(m / 60), (int)((m % 60) / 10), (int)(m % 10));
  out[0] = 0; if (neg) StrCopy(out, "-"); StrCat(out, t);
}
static long timeEntry(const char *e) {   // "1:45" or "1.5" hours
  const char *c = StrChr(e, ':');
  if (c) { long h = 0, mm = 0; const char *p; for (p = e; p < c; p++) h = h * 10 + (*p - '0'); for (p = c + 1; *p; p++) mm = mm * 10 + (*p - '0'); if (StrLen(c + 1) == 1) mm *= 10; return h * 60 + mm; }
  return (long)(cmParse(e) * 60 + 0.5);
}
static void dateShow(void) {
  char shown[20];
  long a, b;
  UInt16 i;
  KButton *fa = kFind(D_A), *fb = kFind(D_B);
  dres[0][0] = dres[1][0] = dres[2][0] = 0;
  if (s.dmode == 2) {
    kFill(0, y0 + 50, W, 176, false);
    minText(ttotal, shown);
    bigNumber(shown, y0 + 56, 56, W - 14 - 12);
    for (i = 0; i < 4; i++) if (tlog[i][0]) kText(tlog[i], W - 14 - kTextW(tlog[i], stdFont), y0 + 120 + i * 20, stdFont, false);
    kText(tin[0] ? tin : "0", 14, y0 + 120, boldFont, false);
    StrCopy(copyText, shown);
    return;
  }
  cmDateText(dA, shown);
  if (fa) { StrCopy(dres[2], dA[0] ? shown : "yyyy-mm-dd"); fa->label = dres[2]; fa->on = dfield == 0; kDrawButton(fa, boldFont); }
  if (fb) {
    static char bl[24];
    if (s.dmode == 0) { cmDateText(dB, shown); StrCopy(bl, dB[0] ? shown : "yyyy-mm-dd"); }
    else StrPrintF(bl, "%s days", dB[0] ? dB : "0");
    fb->label = bl; fb->on = dfield == 1; kDrawButton(fb, boldFont);
  }
  kFill(0, y0 + 146, W, 84, false);
  if (s.dmode == 0) {
    if (parseDate(dA, &a) && parseDate(dB, &b)) {
      long d = b - a; int y, m, dd;
      char t[40];
      if (d < 0) { long x = a; a = b; b = x; }
      StrPrintF(t, "%ld days", d < 0 ? -d : d);
      kText(t, 14, y0 + 148, largeBoldFont, false);
      StrCopy(copyText, t);
      cmSpan(a, b, &y, &m, &dd);
      StrPrintF(t, "%d weeks %d days", (int)((b - a) / 7), (int)((b - a) % 7));
      kText(t, 14, y0 + 178, boldFont, false);
      StrPrintF(t, "%d y %d m %d d", y, m, dd);
      kText(t, 14, y0 + 200, boldFont, false);
    } else { kText("Type two dates as 20261225.", 14, y0 + 152, stdFont, false); copyText[0] = 0; }
  } else {
    if (parseDate(dA, &a)) {
      long n = 0;
      char t[40];
      const char *p = dB;
      Boolean neg = false;
      if (*p == '-') { neg = true; p++; }
      for (; *p; p++) n = n * 10 + (*p - '0');
      dateText(a + (neg ? -n : n), t);
      kText(t, 14, y0 + 148, largeBoldFont, false);
      StrCopy(copyText, t);
    } else { kText("Type a date as 20261225.", 14, y0 + 152, stdFont, false); copyText[0] = 0; }
  }
}
static void dateBuild(void) {
  static const char *modes[3] = { "Between", "Add days", "Time sum" };
  const Cell c[16] = {
    { '7', "7", 1, 0 }, { '8', "8", 1, 0 }, { '9', "9", 1, 0 }, { 'D', "Del", 1, 0 },
    { '4', "4", 1, 0 }, { '5', "5", 1, 0 }, { '6', "6", 1, 0 }, { 'C', "C", 1, 0 },
    { '1', "1", 1, 0 }, { '2', "2", 1, 0 }, { '3', "3", 1, 0 }, { D_TODAY, "Today", 1, 0 },
    { '0', "0", 1, 0 }, { 'N', "+/-", 1, 0 }, { D_FIELD, "Field", 2, 0 } };
  const Cell t[16] = {
    { '7', "7", 1, 0 }, { '8', "8", 1, 0 }, { '9', "9", 1, 0 }, { 'D', "Del", 1, 0 },
    { '4', "4", 1, 0 }, { '5', "5", 1, 0 }, { '6', "6", 1, 0 }, { 'C', "C", 1, 0 },
    { '1', "1", 1, 0 }, { '2', "2", 1, 0 }, { '3', "3", 1, 0 }, { '.', ".", 1, 0 },
    { '0', "0", 1, 0 }, { ':', ":", 1, 0 }, { '+', "+", 1, 1 }, { '-', "-", 1, 1 } };
  Coord w3 = (W - 24 - 2 * 6) / 3;
  UInt16 i;
  KButton *b;
  for (i = 0; i < 3; i++) { b = kAdd((UInt16)(D_MODE + i), modes[i], 12 + (Coord)i * (w3 + 6), y0, w3, 38); b->on = i == s.dmode; }
  if (s.dmode < 2) {
    kAdd(D_A, "", 12, y0 + 46, W - 24, 44);
    kAdd(D_B, "", 12, y0 + 46 + 50, W - 24, 44);
    grid(y0 + 232, H - 8, 4, 4, c, 15, 6);
  } else grid(y0 + 232, H - 8, 4, 4, t, 16, 6);
}
static void dateKey(UInt16 k) {
  char *f = dfield ? dB : dA;
  UInt16 cap = s.dmode == 0 || !dfield ? 8 : 6;
  if (k >= D_MODE && k < D_MODE + 3) { s.dmode = (UInt8)(k - D_MODE); dfield = 0; return; }
  if (s.dmode == 2) {
    if (k >= '0' && k <= '9') { if (StrLen(tin) < 8) { UInt16 n = StrLen(tin); tin[n] = (char)k; tin[n + 1] = 0; } }
    else if (k == '.') { if (!StrChr(tin, '.') && !StrChr(tin, ':') && StrLen(tin) < 8) StrCat(tin, tin[0] ? "." : "0."); }
    else if (k == ':') { if (!StrChr(tin, ':') && !StrChr(tin, '.') && StrLen(tin) < 8) StrCat(tin, tin[0] ? ":" : "0:"); }
    else if (k == 'D') { UInt16 n = StrLen(tin); if (n) tin[n - 1] = 0; }
    else if (k == 'C') { if (tin[0]) tin[0] = 0; else { ttotal = 0; MemSet(tlog, sizeof(tlog), 0); } }
    else if ((k == '+' || k == '-') && tin[0]) {
      long m = timeEntry(tin);
      char t[16], l[20];
      ttotal += k == '+' ? m : -m;
      minText(m, t);
      MemMove(tlog[1], tlog[0], 3 * 20);
      l[0] = (char)k; l[1] = ' '; StrCopy(l + 2, t);
      StrNCopy(tlog[0], l, 19); tlog[0][19] = 0;
      tin[0] = 0;
    }
    return;
  }
  if (k == D_FIELD) { dfield = !dfield; return; }
  if (k == D_A) { dfield = 0; return; }
  if (k == D_B) { dfield = 1; return; }
  if (k == D_TODAY) {
    DateTimeType d;
    TimSecondsToDateTime(TimGetSeconds(), &d);
    StrPrintF(f, "%d%d%d%d%d%d%d%d", d.year / 1000, (d.year / 100) % 10, (d.year / 10) % 10, d.year % 10, d.month / 10, d.month % 10, d.day / 10, d.day % 10);
    return;
  }
  if (k >= '0' && k <= '9') { UInt16 n = StrLen(f); if (n < cap) { f[n] = (char)k; f[n + 1] = 0; } return; }
  if (k == 'D') { UInt16 n = StrLen(f); if (n) f[n - 1] = 0; return; }
  if (k == 'C') { f[0] = 0; return; }
  if (k == 'N' && s.dmode == 1 && dfield) { if (dB[0] == '-') MemMove(dB, dB + 1, StrLen(dB)); else if (StrLen(dB) < 6) { MemMove(dB + 1, dB, StrLen(dB) + 1); dB[0] = '-'; } }
}

// ================================================================== Programmer
static char pe[36];            // the typed entry in the shown base
static unsigned long pacc;     // the first number of an operation
static char pop;               // the pending operation, 0: none
static Boolean ptyping;
static unsigned long pval;     // the value shown
static char pl[5][44];
static const int bases[4] = { 10, 16, 2, 8 };
static void progValue(void) { pval = cmFromBase(pe, bases[s.base]); }
static void progShow(void) {
  char t[44], hi[24], lo[24];
  static const char *nm[4] = { "Dec", "Hex", "Bin", "Oct" };
  Coord y = y0 + 44;
  UInt16 i;
  kFill(0, y, W, 136, false);
  for (i = 0; i < 4; i++) {
    if (i == 2) { cmBits(pval, hi, lo); kText("Bin", 14, y, boldFont, false); kText(hi, W - 14 - kTextW(hi, stdFont), y, stdFont, false); y += 22; kText(lo, W - 14 - kTextW(lo, stdFont), y, stdFont, false); y += 22; continue; }
    cmBase(pval, i == 0 ? 10 : i == 1 ? 16 : 8, t);
    kText(nm[i], 14, y, boldFont, false);
    kText(t, W - 14 - kTextW(t, stdFont), y, stdFont, false);
    y += 22;
  }
  cmBase(pval, bases[s.base], copyText);
  if (pop) { char o[8]; o[0] = pop == '*' ? '\327' : pop == '/' ? '\367' : pop; o[1] = 0; if (pop == '&') StrCopy(o, "AND"); else if (pop == '|') StrCopy(o, "OR"); else if (pop == '^') StrCopy(o, "XOR"); else if (pop == '<') StrCopy(o, "<<"); else if (pop == '>') StrCopy(o, ">>"); kText("Op", 14, y + 2, boldFont, false); kText(o, W - 14 - kTextW(o, stdFont), y + 2, stdFont, false); }
}
static void progBuild(void) {
  static const char *bn[4] = { "Dec", "Hex", "Bin", "Oct" };
  const Cell c[30] = {
    { 'A', "A", 1, 0 }, { 'B', "B", 1, 0 }, { 'C', "C", 1, 0 }, { 'D', "D", 1, 0 }, { 'E', "E", 1, 0 }, { 'F', "F", 1, 0 },
    { '7', "7", 1, 0 }, { '8', "8", 1, 0 }, { '9', "9", 1, 0 }, { P_AND, "AND", 1, 1 }, { P_OR, "OR", 1, 1 }, { P_XOR, "XOR", 1, 1 },
    { '4', "4", 1, 0 }, { '5', "5", 1, 0 }, { '6', "6", 1, 0 }, { P_SHL, "<<", 1, 1 }, { P_SHR, ">>", 1, 1 }, { P_NOT, "NOT", 1, 1 },
    { '1', "1", 1, 0 }, { '2', "2", 1, 0 }, { '3', "3", 1, 0 }, { '+', "+", 1, 1 }, { '-', "-", 1, 1 }, { '*', "\327", 1, 1 },
    { '0', "0", 1, 0 }, { 'X', "Clr", 1, 0 }, { 'Z', "Del", 1, 0 }, { '/', "\367", 1, 1 }, { '=', "=", 2, 1 } };
  Coord w4 = (W - 24 - 3 * 6) / 4;
  UInt16 i;
  KButton *b;
  for (i = 0; i < 4; i++) { b = kAdd((UInt16)(P_BASE + i), bn[i], 12 + (Coord)i * (w4 + 6), y0, w4, 38); b->on = i == s.base; }
  grid(y0 + 182, H - 8, 6, 5, c, 29, 5);
  // greyed: the digits the base does not have
  for (i = 0; i < nkb; i++) {
    int d = kb[i].id >= '0' && kb[i].id <= '9' ? kb[i].id - '0' : kb[i].id >= 'A' && kb[i].id <= 'F' && kb[i].label[0] == (char)kb[i].id ? kb[i].id - 'A' + 10 : -1;
    if (d >= 0 && d >= bases[s.base]) kb[i].off = true;
  }
}
static unsigned long progApply(unsigned long a, char op, unsigned long b) {
  switch (op) {
    case '+': return a + b;
    case '-': return a - b;
    case '*': return a * b;
    case '/': return b ? a / b : 0;
    case '&': return a & b;
    case '|': return a | b;
    case '^': return a ^ b;
    case '<': return b > 31 ? 0 : a << b;
    case '>': return b > 31 ? 0 : a >> b;
  }
  return b;
}
static void progSet(unsigned long v) { cmBase(v, bases[s.base], pe); progValue(); }
static void progKey(UInt16 k) {
  char op = 0;
  if (k >= P_BASE && k < P_BASE + 4) { UInt8 nb = (UInt8)(k - P_BASE); s.base = nb; progSet(pval); ptyping = false; return; }
  if (k == 'Z') { UInt16 n = StrLen(pe); if (n > 1 && ptyping) pe[n - 1] = 0; else { pe[0] = '0'; pe[1] = 0; } progValue(); return; }
  if (k == 'X') { pe[0] = '0'; pe[1] = 0; pacc = 0; pop = 0; ptyping = false; progValue(); return; }
  if (k == P_NOT) { progSet(~pval); ptyping = false; return; }
  if (k == '+' || k == '-' || k == '*' || k == '/') op = (char)k;
  else if (k == P_AND) op = '&'; else if (k == P_OR) op = '|'; else if (k == P_XOR) op = '^'; else if (k == P_SHL) op = '<'; else if (k == P_SHR) op = '>';
  if (op) {
    if (pop && ptyping) { pacc = progApply(pacc, pop, pval); progSet(pacc); } else pacc = pval;
    pop = op; ptyping = false;
    return;
  }
  if (k == '=') { if (pop) { pacc = progApply(pacc, pop, pval); progSet(pacc); pop = 0; } ptyping = false; return; }
  {   // a digit of the base
    int d = cmDigit((char)k);
    UInt16 n;
    if (d >= bases[s.base]) return;
    if (!ptyping) { pe[0] = 0; ptyping = true; }
    n = StrLen(pe);
    if (!StrCompare(pe, "0")) { n = 0; pe[0] = 0; }
    if (n >= (s.base == 2 ? 32 : s.base == 1 ? 8 : s.base == 3 ? 11 : 10)) return;
    pe[n] = (char)k; pe[n + 1] = 0;
    progValue();
    if (!pe[0]) { pe[0] = '0'; pe[1] = 0; }
  }
}

// ================================================================== the screen
static void drawPopup(void) {
  UInt16 i;
  Coord w = 230, x = W - w - 6, y = KTITLE, h = KT_ROW;
  kClear();
  kFill(x - 2, y - 2, w + 4, NVIEWS * h + 4, true);
  kFill(x, y, w, NVIEWS * h, false);
  for (i = 0; i < NVIEWS; i++) {
    Boolean on = i == s.view;
    kAdd((UInt16)(B_ITEM + i), viewName[i], x, y + i * h, w, h);
    if (on) { kFill(x + 2, y + i * h + 2, w - 4, h - 4, true); kText(viewName[i], x + 14, y + i * h + 14, boldFont, true); }
    else kText(viewName[i], x + 14, y + i * h + 14, boldFont, false);
  }
}
static void showDyn(void) {
  switch (s.view) {
    case V_TAPE: tapeTop(); break;
    case V_SCI: sciShow(); break;
    case V_VAT: vatShow(); break;
    case V_UNITS: unitsShow(); break;
    case V_DATE: dateShow(); break;
    default: progShow();
  }
}
static void drawAll(void) {
  UInt16 i;
  UInt16 cols = s.view == V_PROG ? 6 : s.view == V_SCI ? 5 : 4;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Calc", NULL);
  y0 = KTITLE + 6;
  { Coord tw = kTextW(viewName[s.view], boldFont) + 60, x = W - tw - 8;   // the view, a drop-down: the text centred, the triangle right
    KButton *b = kAdd(B_TRIGGER, viewName[s.view], x, 4, tw, 26);
    kDrawButton(b, boldFont);
    triangle(W - 28, 16); }
  switch (s.view) {
    case V_TAPE: tapeBuild(); break;
    case V_SCI: sciBuild(); break;
    case V_VAT: vatBuild(); break;
    case V_UNITS: unitsBuild(); break;
    case V_DATE: dateBuild(); break;
    default: progBuild();
  }
  for (i = 1; i < nkb; i++) kDrawButton(&kb[i], s.view == V_TAPE ? largeBoldFont : labelFont(kb[i].label, cols));
  showDyn();
  if (popup) drawPopup();
}
static void key(UInt16 k) {
  switch (s.view) {
    case V_TAPE: tapeKey((char)k); break;
    case V_SCI: { Boolean was = second; sciKey(k); if (was != second || k == S_RAD) { drawAll(); return; } break; }
    case V_VAT: vatKey(k); if (k == V_NG || k == V_GN || k == V_R7 || k == V_R19 || k == V_TIP || k == V_FIELD) { drawAll(); return; } break;
    case V_UNITS: unitsKey(k); if (k >= U_CAT && k <= U_TO) { drawAll(); return; } break;
    case V_DATE: dateKey(k); if (k >= D_MODE && k < D_MODE + 3) { drawAll(); return; } break;
    default: progKey(k); if (k >= P_BASE && k < P_BASE + 4) { drawAll(); return; }
  }
  if (s.view == V_PROG || s.view == V_VAT) { /* these redraw their own fields in showDyn */ }
  showDyn();
}
static void flash(KButton *b) {   // a pressed key shows inverted for a moment
  FontID f = s.view == V_TAPE ? largeBoldFont : labelFont(b->label, s.view == V_PROG ? 6 : s.view == V_SCI ? 5 : 4);
  Boolean was = b->inv;
  b->inv = !b->inv; kDrawButton(b, f);
  SysTaskDelay(SysTicksPerSecond() / 12);
  b->inv = was; kDrawButton(b, f);
}
static void goView(UInt8 v) { s.view = v; popup = 0; }

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 area, prev, size = sizeof(s), i;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  MemSet(&s, sizeof(s), 0);
  if (PrefGetAppPreferences(CREATOR, 0, &s, &size, true) == noPreferenceFound || size != sizeof(s)) MemSet(&s, sizeof(s), 0);
  if (!s.people) {   // first start of this version
    s.people = 1; s.rate = 19; s.base = 0;
    for (i = 0; i < CM_NCAT; i++) { s.ufrom[i] = 0; s.uto[i] = 1; }
    s.ufrom[3] = 0; s.uto[3] = 4;   // km/h to min/km, as a runner wants it
  }
  if (s.view >= NVIEWS) s.view = 0;
  StrCopy(entry, s.ntape ? s.tape[s.ntape - 1].val : "0");
  if (s.ntape && s.tape[s.ntape - 1].op != '=') StrCopy(entry, "0");
  StrPrintF(vrt, "%d", (int)s.rate);
  if (s.rate != (double)(int)s.rate) cmFmt(s.rate, vrt);
  StrCopy(pe, "0");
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
      if (popup) {
        UInt8 was = popup;
        popup = 0;
        if (b && was && b->id >= B_ITEM && b->id < B_ITEM + NVIEWS) goView((UInt8)(b->id - B_ITEM));
        drawAll();
        continue;
      }
      if (b && b->id == B_TRIGGER) { popup = 1; drawAll(); continue; }
      if (b) { flash(b); key(b->id); }
      continue;
    }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask) && !popup) {   // Graffiti or keyboard
      WChar c = e.data.keyDown.chr;
      UInt16 k = 0;
      if (c == chrBackspace) k = s.view == V_PROG ? 'Z' : 'D';
      else if (c == chrLineFeed) k = s.view == V_DATE || s.view == V_VAT || s.view == V_UNITS ? 0 : '=';
      else if (s.view == V_TAPE || s.view == V_SCI || s.view == V_PROG) {
        if ((c >= '0' && c <= '9') || c == '.' || c == '+' || c == '-' || c == '*' || c == '/' || c == '=' || c == '%') k = (UInt16)c;
        if (s.view == V_TAPE && c == '%') k = '%';
        else if (s.view == V_SCI && c == '%') k = 0;
        if (s.view == V_SCI) { if (c == '(') k = S_LP; else if (c == ')') k = S_RP; else if (c == '^') k = S_POW; else if (c == '!') k = S_FACT; }
        if (s.view == V_PROG) {
          if (c >= 'a' && c <= 'f') k = (UInt16)(c - 'a' + 'A'); else if (c >= 'A' && c <= 'F') k = (UInt16)c;
          if (c == '%' || c == '.') k = 0;
          if (c == '&') k = P_AND; else if (c == '|') k = P_OR;
        }
      } else if ((c >= '0' && c <= '9') || c == '.' || (c == ':' && s.view == V_DATE) || ((c == '+' || c == '-') && s.view == V_DATE && s.dmode == 2)) k = (UInt16)c;
      if (k) { key(k); continue; }
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == clearTapeCmd) { s.ntape = 0; if (s.view == V_TAPE) { StrCopy(entry, "0"); typing = false; pend = 0; err = false; } }
      if (e.data.menu.itemID == copyCmd && copyText[0]) ClipboardAddItem(clipboardText, copyText, StrLen(copyText));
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
