// Elements: the periodic table offline. Table, detail, name list and a quiz of ten questions.
// Saves the best score in /PALM/Elements/state ("best=N", "plays=N"), nothing else.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#define KMAXB 80
#include "../kui.h"
#include "elements.h"

#define BASE "/PALM/Elements"
#define NEL 118
#define NQ 10

static UInt16 vol = 0xffff;
static UInt8 screen;                       // 0 table, 1 detail, 2 list, 3 quiz, 4 result
enum { S_TABLE, S_DETAIL, S_LIST, S_QUIZ, S_RESULT };
static UInt16 cur;                         // the element shown in the detail (index 0..117)
static UInt8 detailFrom;                   // screen to return to from the detail
static UInt16 listPage, order[NEL];        // list: pages, names in alphabetical order
static UInt16 best, plays;

// QUIZGEN begin ------------------------------------------------------------ pure: needs only elem[] and the plain types
typedef struct { UInt8 type, ans; UInt8 el[4]; } Quiz;   // el: the four choices as element indexes; ans: the right one
static UInt32 rnd(UInt32 *s) { *s = *s * 1664525UL + 1013904223UL; return (*s >> 8) & 0xffffff; }
// is element i a sure case for a question of this type (used for the right answer and for the wrong ones)
static Boolean qOk(UInt8 t, UInt16 i) {
  const Elem *e = &elem[i];
  if (t <= 2) return true;
  if (t == 3) return e->z <= 92 && e->grp != 12 && e->z != 84 && e->z != 85 && e->z != 71;   // leave out the ones the books class differently
  return e->z <= 92 && e->state != 3;
}
static Boolean qRight(UInt8 t, UInt16 i) {   // may it be the right answer
  if (!qOk(t, i)) return false;
  if (t == 4) return elem[i].state == 1;
  if (t == 5) return elem[i].state == 2;
  return true;
}
static Boolean qWrong(UInt8 t, UInt16 right, UInt16 i) {   // may it be a wrong choice next to `right`
  if (!qOk(t, i) || i == right) return false;
  if (t == 3) return elem[i].cat != elem[right].cat && !(elem[right].cat == 5 && (elem[i].cat == 6 || elem[i].cat == 7));   // halogens and noble gases are nonmetals too
  if (t == 4 || t == 5) return elem[i].state != elem[right].state && (t == 4 ? true : elem[i].state != 1);
  return true;
}
// one question; used[i] marks elements already the right answer in this round. Returns false only if nothing fits.
static Boolean genQuiz(UInt32 *s, Quiz *q, UInt8 *used) {
  UInt8 t, k, n, tries;
  UInt16 right = 0, c, i;
  Boolean found = false;
  t = (UInt8)(rnd(s) % 10);
  t = t < 2 ? 0 : t < 4 ? 1 : t < 6 ? 2 : t < 8 ? 3 : t == 8 ? 4 : 5;
  for (tries = 0; tries < 8 && !found; tries++) {
    for (n = 0; n < 200 && !found; n++) {
      right = (UInt16)(rnd(s) % NEL);
      if (!used[right] && qRight(t, right)) found = true;
    }
    if (!found) t = (UInt8)(tries % 4);   // a liquid or gas question that is used up: an ordinary one
  }
  if (!found) return false;
  used[right] = 1;
  q->type = t;
  q->el[0] = (UInt8)right;
  for (k = 1; k < 4; k++) {
    for (n = 0; n < 250; n++) {
      c = (UInt16)(rnd(s) % NEL);
      if (!qWrong(t, right, c)) continue;
      for (i = 0; i < k; i++) if (q->el[i] == c) break;
      if (i < k) continue;
      q->el[k] = (UInt8)c;
      break;
    }
    if (n == 250) return false;
  }
  // put the right one at a random place
  q->ans = (UInt8)(rnd(s) % 4);
  c = q->el[q->ans]; q->el[q->ans] = q->el[0]; q->el[0] = (UInt8)c;
  return true;
}
static void quizText(const Quiz *q, char *out) {
  const Elem *e = &elem[q->el[q->ans]];
  switch (q->type) {
    case 0: StrPrintF(out, "Which element has the symbol %s?", e->sym); break;
    case 1: StrPrintF(out, "What is the symbol of %s?", e->name); break;
    case 2: StrPrintF(out, "What is the atomic number of %s?", e->name); break;
    case 3: StrPrintF(out, "Which element is a %s?", catName[e->cat]); break;
    case 4: StrCopy(out, "Which element is a liquid at room temperature?"); break;
    default: StrCopy(out, "Which element is a gas at room temperature?"); break;
  }
}
static void quizChoice(const Quiz *q, UInt8 k, char *out) {
  const Elem *e = &elem[q->el[k]];
  if (q->type == 1) StrCopy(out, e->sym);
  else if (q->type == 2) StrPrintF(out, "%u", (UInt16)e->z);
  else StrCopy(out, e->name);
}
// QUIZGEN end --------------------------------------------------------------

static Quiz qz[NQ];
static UInt8 qi, score, picked, answered, missed[NQ];
static UInt32 seed;

// ------------------------------------------------------------------ files
static char *readAll(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static void writeText(const char *path, const char *t) {
  FileRef f;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  {   // written aside, then renamed: a full disk leaves the old file as it was
    char tmp[128];
    UInt32 n = 0;
    if (StrLen(path) > sizeof(tmp) - 5) return;
    StrPrintF(tmp, "%s.new", path);
    VFSFileDelete(vol, tmp);
    if (VFSFileCreate(vol, tmp) != errNone || VFSFileOpen(vol, tmp, vfsModeWrite, &f) != errNone) return;
    VFSFileWrite(f, StrLen(t), t, &n);
    VFSFileClose(f);
    if (n != StrLen(t)) { VFSFileDelete(vol, tmp); return; }
    if (VFSFileRename(vol, tmp, path) != errNone) { VFSFileDelete(vol, path); VFSFileRename(vol, tmp, path); }
  }
}
static void loadState(void) {
  char *d = readAll(BASE "/state"), *p;
  best = 0; plays = 0;
  if (!d) return;
  if ((p = StrStr(d, "best=")) != NULL) best = (UInt16)StrAToI(p + 5);
  if ((p = StrStr(d, "plays=")) != NULL) plays = (UInt16)StrAToI(p + 6);
  MemPtrFree(d);
}
static void saveState(void) {
  char t[40];
  StrPrintF(t, "best=%u\nplays=%u\n", best, plays);
  writeText(BASE "/state", t);
}

// ------------------------------------------------------------------ helpers
static Coord wrap(const char *s, Coord x, Coord y, Coord maxw, FontID f, Coord lineh) {   // draws wrapped text, returns the y after it
  char line[96];
  UInt16 n = 0, lastSp = 0, i = 0, len = StrLen(s);
  while (i <= len) {
    if (s[i] == ' ' || s[i] == 0) {
      line[n] = 0;
      if (n && kTextW(line, f) > maxw && lastSp) {   // too long: break at the last space
        line[lastSp] = 0;
        kText(line, x, y, f, false); y += lineh;
        i = i - (n - lastSp - 1); n = 0; lastSp = 0;
        continue;
      }
      if (s[i] == 0) break;
      lastSp = n;
    }
    if (n < sizeof(line) - 1) line[n++] = s[i];
    i++;
  }
  line[n] = 0;
  if (n) { kText(line, x, y, f, false); y += lineh; }
  return y;
}
static Coord cellW(void) { return (W - 8) / 18; }
static Coord rowH(void) { return (H - KTITLE - 8 - 16 - 64) / 9; }
static Coord gridY(void) { return KTITLE + 8; }

static void listOrder(void) {
  UInt16 i, j, t;
  for (i = 0; i < NEL; i++) order[i] = i;
  for (i = 1; i < NEL; i++) {
    t = order[i];
    for (j = i; j > 0 && StrCompare(elem[order[j - 1]].name, elem[t].name) > 0; j--) order[j] = order[j - 1];
    order[j] = t;
  }
}

// ------------------------------------------------------------------ screens
static void drawTable(void) {
  UInt16 i;
  Coord cw = cellW(), rh = rowH(), x0 = (W - cw * 18) / 2, y0 = gridY();
  char buf[48];
  KButton *b;
  if (best) StrPrintF(buf, "best %u/10", best); else StrCopy(buf, "118 elements");
  kTitle("Elements", buf);
  for (i = 0; i < NEL; i++) {
    const Elem *e = &elem[i];
    Coord x, yy;
    if (e->grp) { x = x0 + (e->grp - 1) * cw; yy = y0 + (e->per - 1) * rh; }
    else if (e->z <= 71) { x = x0 + (2 + e->z - 57) * cw; yy = y0 + 7 * rh + 16; }
    else { x = x0 + (2 + e->z - 89) * cw; yy = y0 + 8 * rh + 16; }
    kFrame(x, yy, cw + 1, rh + 1, 1);
    kTextC(e->sym, x + cw / 2, yy + (rh - 20) / 2, boldFont);
  }
  kTextC("*", x0 + 2 * cw + cw / 2, y0 + 5 * rh + (rh - 20) / 2, boldFont);
  kTextC("**", x0 + 2 * cw + cw / 2, y0 + 6 * rh + (rh - 20) / 2, boldFont);
  kTextC("*", x0 + cw, y0 + 7 * rh + 16 + (rh - 20) / 2, boldFont);
  kTextC("**", x0 + cw, y0 + 8 * rh + 16 + (rh - 20) / 2, boldFont);
  b = kAdd(10, "List", 16, H - 58, (W - 48) / 2, 52); kDrawButton(b, largeBoldFont);
  b = kAdd(11, "Quiz", 32 + (W - 48) / 2, H - 58, (W - 48) / 2, 52); kDrawButton(b, largeBoldFont);
}

static void drawDetail(void) {
  const Elem *e = &elem[cur];
  char buf[64];
  Coord y = KTITLE + 16;
  KButton *b;
  kTitle("Elements", catName[e->cat]);
  kFrame(16, y, 150, 150, 4);
  StrPrintF(buf, "%u", (UInt16)e->z);
  kText(buf, 28, y + 10, boldFont, false);
  kTextC(e->sym, 16 + 75, y + 54, largeBoldFont);
  kTextC(e->mass, 16 + 75, y + 112, stdFont);
  kText(e->name, 186, y + 8, largeBoldFont, false);
  StrPrintF(buf, "Number %u", (UInt16)e->z); kText(buf, 186, y + 52, boldFont, false);
  StrPrintF(buf, "Mass %s", e->mass); kText(buf, 186, y + 84, boldFont, false);
  StrPrintF(buf, "State: %s", stateName[e->state]); kText(buf, 186, y + 116, boldFont, false);
  y += 176;
  StrPrintF(buf, "Category: %s", catName[e->cat]);
  y = wrap(buf, 16, y, W - 32, stdFont, 32);
  if (e->grp) StrPrintF(buf, "Group %u, period %u", (UInt16)e->grp, (UInt16)e->per);
  else StrPrintF(buf, "f-block, period %u", (UInt16)e->per);
  kText(buf, 16, y, stdFont, false); y += 44;
  if (e->fact[0]) y = wrap(e->fact, 16, y, W - 32, boldFont, 34);
  b = kAdd(20, "<", 16, H - 66, 100, 56); b->off = cur == 0; kDrawButton(b, largeBoldFont);
  b = kAdd(21, "Back", 132, H - 66, W - 264, 56); kDrawButton(b, largeBoldFont);
  b = kAdd(22, ">", W - 116, H - 66, 100, 56); b->off = cur == NEL - 1; kDrawButton(b, largeBoldFont);
}

static Coord listTop;
static char one[26][2];
static UInt16 listPer(void) { return (UInt16)((H - KTITLE - 8 - 92 - 64) / 40); }
static void drawList(void) {
  UInt16 pp = listPer(), pages = (NEL + pp - 1) / pp, i, n = 0;
  Coord y = KTITLE + 8, x = 8;
  char buf[24], letters[28];
  KButton *b;
  kTitle("Elements", "names");
  for (i = 0; i < NEL; i++) {   // the first letters that occur
    char c = elem[i].name[0];
    UInt16 k;
    for (k = 0; k < n; k++) if (letters[k] == c) break;
    if (k == n && n < 26) letters[n++] = c;
  }
  for (i = 0; i < 26; i++) {   // in alphabetical order
    UInt16 k;
    for (k = 0; k < n; k++) if (letters[k] == 'A' + i) {
      one[i][0] = 'A' + i; one[i][1] = 0;
      b = kAdd(3000 + i, one[i], x, y, 41, 42);
      kDrawButton(b, boldFont);
      x += 43;
      if (x + 41 > W - 8) { x = 8; y += 44; }
      break;
    }
  }
  if (x != 8) y += 44;
  y += 4;
  listTop = y;
  if (listPage >= pages) listPage = pages - 1;
  for (i = listPage * pp; i < NEL && i < (listPage + 1) * pp; i++, y += 40) {
    const Elem *e = &elem[order[i]];
    kText(e->name, 16, y + 8, boldFont, false);
    StrPrintF(buf, "%s  %u", e->sym, (UInt16)e->z);
    kText(buf, W - 16 - kTextW(buf, stdFont), y + 8, stdFont, false);
    kDotRule(y + 39);
  }
  b = kAdd(30, "<", 16, H - 58, 80, 52); b->off = listPage == 0; kDrawButton(b, largeBoldFont);
  StrPrintF(buf, "%u/%u", listPage + 1, pages);
  kTextC(buf, W / 2 - 60, H - 44, boldFont);
  b = kAdd(31, ">", W / 2 - 4, H - 58, 80, 52); b->off = listPage + 1 >= pages; kDrawButton(b, largeBoldFont);
  b = kAdd(32, "Back", W - 136, H - 58, 120, 52); kDrawButton(b, boldFont);
}

static void drawQuiz(void) {
  const Quiz *q = &qz[qi];
  char buf[96];
  Coord y, bw = (W - 40) / 2, i;
  KButton *b;
  StrPrintF(buf, "%u/%u", qi + 1, NQ);
  kTitle("Quiz", buf);
  quizText(q, buf);
  wrap(buf, 16, KTITLE + 14, W - 32, largeBoldFont, 32);
  for (i = 0; i < 4; i++) {
    static char lab[4][24];
    quizChoice(q, (UInt8)i, lab[i]);
    b = kAdd(40 + i, lab[i], 16 + (i & 1) * (bw + 8), 128 + (i >> 1) * 82, bw, 74);
    if (answered && i == q->ans) b->on = true;
    kDrawButton(b, largeBoldFont);
  }
  y = 128 + 2 * 82 + 6;
  if (answered) {
    if (picked == q->ans) kText("Correct!", 16, y, largeBoldFont, false);
    else {
      StrPrintF(buf, "Wrong. Right: %s (%s)", elem[q->el[q->ans]].name, elem[q->el[q->ans]].sym);
      wrap(buf, 16, y, W - 32, boldFont, 30);
    }
    b = kAdd(50, qi + 1 < NQ ? "Next" : "Finish", W - 216, H - 66, 200, 56); kDrawButton(b, largeBoldFont);
  }
  b = kAdd(51, "Home", 16, H - 66, 140, 56); kDrawButton(b, boldFont);
}

static void drawResult(void) {
  char buf[64];
  Coord y = KTITLE + 12;
  UInt16 i, shown = 0;
  KButton *b;
  kTitle("Quiz", "done");
  StrPrintF(buf, "Score %u/%u", score, NQ);
  kText(buf, 16, y, largeBoldFont, false); y += 40;
  if (score >= best && score > 0 && score == best) kText("Best score!", 16, y, boldFont, false);
  else { StrPrintF(buf, "Best: %u/%u", best, NQ); kText(buf, 16, y, stdFont, false); }
  y += 34;
  if (score < NQ) { kText("Missed:", 16, y, boldFont, false); y += 32; }
  for (i = 0; i < NQ; i++) {
    const Elem *e;
    if (!missed[i]) continue;
    if (y + 60 > H - 66 && shown < 99) { kText("...", 24, y, stdFont, false); break; }
    shown++;
    e = &elem[qz[i].el[qz[i].ans]];
    StrPrintF(buf, "%s  %s  (%u)", e->sym, e->name, (UInt16)e->z);
    kText(buf, 24, y, stdFont, false); y += 28;
  }
  b = kAdd(60, "Again", 16, H - 66, (W - 48) / 2, 56); kDrawButton(b, largeBoldFont);
  b = kAdd(61, "Table", 32 + (W - 48) / 2, H - 66, (W - 48) / 2, 56); kDrawButton(b, largeBoldFont);
}

static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (screen == S_TABLE) drawTable();
  else if (screen == S_DETAIL) drawDetail();
  else if (screen == S_LIST) drawList();
  else if (screen == S_QUIZ) drawQuiz();
  else drawResult();
}

static void startQuiz(void) {
  UInt8 used[NEL];
  UInt16 i;
  MemSet(used, sizeof(used), 0);
  seed ^= TimGetTicks() * 2654435761UL ^ TimGetSeconds();
  for (i = 0; i < NQ; i++) { MemSet(&qz[i], sizeof(Quiz), 0); if (!genQuiz(&seed, &qz[i], used)) { i--; seed++; } missed[i] = 0; }
  qi = 0; score = 0; answered = 0; screen = S_QUIZ;
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  UInt16 id = b ? b->id : 0;
  if (screen == S_TABLE) {
    Coord cw = cellW(), rh = rowH(), x0 = (W - cw * 18) / 2, y0 = gridY();
    if (id == 10) { screen = S_LIST; draw(); return; }
    if (id == 11) { startQuiz(); draw(); return; }
    if (x >= x0 && x < x0 + cw * 18 && y >= y0) {
      Int16 col = (x - x0) / cw, row = (y - y0) / rh, z = 0;
      UInt16 i;
      if (y < y0 + 7 * rh) { for (i = 0; i < NEL; i++) if (elem[i].grp == col + 1 && elem[i].per == row + 1) z = i + 1; }
      else if (y >= y0 + 7 * rh + 16 && y < y0 + 9 * rh + 16) {
        row = (y - (y0 + 7 * rh + 16)) / rh;
        if (col >= 2 && col <= 16) z = row == 0 ? 57 + col - 2 : 89 + col - 2;
      }
      if (z) { cur = z - 1; detailFrom = S_TABLE; screen = S_DETAIL; draw(); }
    }
  } else if (screen == S_DETAIL) {
    if (id == 20 && cur > 0) { cur--; draw(); }
    else if (id == 22 && cur < NEL - 1) { cur++; draw(); }
    else if (id == 21) { screen = detailFrom; draw(); }
  } else if (screen == S_LIST) {
    UInt16 pp = listPer(), pages = (NEL + pp - 1) / pp;
    if (id >= 3000) {
      UInt16 i;
      for (i = 0; i < NEL; i++) if (elem[order[i]].name[0] == 'A' + (id - 3000)) { listPage = i / pp; break; }
      draw();
    } else if (id == 30) { if (listPage) listPage--; draw(); }
    else if (id == 31) { if (listPage + 1 < pages) listPage++; draw(); }
    else if (id == 32) { screen = S_TABLE; draw(); }
    else if (!id) {   // a row
      Coord yy = y - listTop;
      if (yy >= 0 && yy / 40 < pp && listPage * pp + yy / 40 < NEL) { cur = order[listPage * pp + yy / 40]; detailFrom = S_LIST; screen = S_DETAIL; draw(); }
    }
  } else if (screen == S_QUIZ) {
    if (id == 51) { screen = S_TABLE; draw(); }
    else if (!answered && id >= 40 && id <= 43) {
      picked = (UInt8)(id - 40); answered = 1;
      if (picked == qz[qi].ans) score++; else missed[qi] = 1;
      draw();
    } else if (answered && id == 50) {
      answered = 0;
      if (++qi >= NQ) {
        plays++;
        if (score > best) best = score;
        saveState();
        screen = S_RESULT;
      }
      draw();
    }
  } else {
    if (id == 60) { startQuiz(); draw(); }
    else if (id == 61) { screen = S_TABLE; draw(); }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  listOrder();
  loadState();
  seed = TimGetSeconds();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 10 * SysTicksPerSecond());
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
    if (e.eType == nilEvent) continue;
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
