// Atlas Quiz: capitals, currencies, dial codes, driving sides and plugs of the countries in ../Travel/countries.h.
// Rounds of ten, never the same country twice in a round. Saves in /PALM/AtlasQuiz/state:
//   best=N (best full round)  streak=N (answers right in a row)  beststreak=N  plays=N  miss=n,n,... (one count per country)
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#define KMAXB 40
#include "../kui.h"
#include "../Travel/countries.h"
#include "atlas.h"

#define BASE "/PALM/AtlasQuiz"
#define NC ((UInt16)NCOUNTRY)
#define NQ 10

enum { F_CAP, F_CUR, F_DIAL, F_DRIVE, F_PLUG, F_ALL };
static const char *const filterName[6] = { "Capitals", "Currency", "Dial codes", "Driving", "Plugs", "All" };

// QUIZGEN begin ------------------------------------------------------------ pure: needs only country[], capital[] and plain types
typedef struct { UInt8 type, nch, ans, q; UInt8 c[4]; } Quiz;   // type 0 capital, 1 currency, 2 dial code, 3 driving side, 4 plugs, 5 country of a dial code
static UInt32 rnd(UInt32 *s) { *s = *s * 1664525UL + 1013904223UL; return (*s >> 8) & 0xffffff; }
static const char *kindStr(UInt8 t, UInt16 c) {   // what country c answers for a question of type t
  switch (t) {
    case 0: return capital[c];
    case 1: return country[c].cur;
    case 2: return country[c].dial;
    case 4: return country[c].plug;
    default: return country[c].name;
  }
}
static Boolean dialUnique(UInt16 c) {
  UInt16 i;
  for (i = 0; i < NC; i++) if (i != c && !StrCompare(country[i].dial, country[c].dial)) return false;
  return true;
}
static Boolean askable(UInt8 t, UInt16 c) {   // may country c be asked about, with type t
  if (t == 0) return capital[c][0] != 0;
  if (t == 5) return dialUnique(c);
  return true;
}
static Boolean genQuiz(UInt32 *s, Quiz *q, const UInt8 *used, const UInt8 *miss, UInt8 filter) {
  static const UInt8 pool[6][6] = { { 0 }, { 1 }, { 2, 5 }, { 3 }, { 4 }, { 0, 1, 2, 3, 4, 5 } };
  static const UInt8 poolN[6] = { 1, 1, 2, 1, 1, 6 };
  UInt8 t = 0, k, tr;
  UInt16 c = 0, a, b, n, i, start = (UInt16)(rnd(s) % poolN[filter]);
  Boolean found = false;
  for (tr = 0; tr < poolN[filter] && !found; tr++) {
    t = pool[filter][(start + tr) % poolN[filter]];
    for (n = 0; n < 300 && !found; n++) {
      a = (UInt16)(rnd(s) % NC); b = (UInt16)(rnd(s) % NC);
      if (used[a] || !askable(t, a)) a = NC;
      if (used[b] || !askable(t, b)) b = NC;
      if (a == NC && b == NC) continue;
      c = a == NC ? b : b == NC ? a : (miss[b] > miss[a] ? b : a);   // of two, the one missed more often
      found = true;
    }
  }
  if (!found) return false;
  MemSet(q, sizeof(Quiz), 0);
  q->type = t; q->q = (UInt8)c;
  if (t == 3) { q->nch = 2; q->ans = country[c].drive == 'L' ? 0 : 1; q->c[0] = q->c[1] = (UInt8)c; return true; }
  q->nch = 4;
  q->c[0] = (UInt8)c;
  for (k = 1; k < 4; k++) {
    for (n = 0; n < 400; n++) {
      a = (UInt16)(rnd(s) % NC);
      if (a == c) continue;
      if (t != 5 && !kindStr(t, a)[0]) continue;
      if (t == 5) { if (!StrCompare(country[a].dial, country[c].dial)) continue; }
      else if (!StrCompare(kindStr(t, a), kindStr(t, c))) continue;
      for (i = 0; i < k; i++) if (q->c[i] == a || (t != 5 && !StrCompare(kindStr(t, q->c[i]), kindStr(t, a)))) break;
      if (i < k) continue;
      q->c[k] = (UInt8)a;
      break;
    }
    if (n == 400) return false;
  }
  q->ans = (UInt8)(rnd(s) % 4);
  a = q->c[q->ans]; q->c[q->ans] = q->c[0]; q->c[0] = (UInt8)a;
  return true;
}
static void quizText(const Quiz *q, char *out) {
  const Country *c = &country[q->q];
  switch (q->type) {
    case 0: StrPrintF(out, "What is the capital of %s?", c->name); break;
    case 1: StrPrintF(out, "Which currency does %s use?", c->name); break;
    case 2: StrPrintF(out, "What is the dial code of %s?", c->name); break;
    case 3: StrPrintF(out, "Which side of the road do they drive on in %s?", c->name); break;
    case 4: StrPrintF(out, "Which plug types are used in %s?", c->name); break;
    default: StrPrintF(out, "Which country has the dial code %s?", c->dial); break;
  }
}
static const char *quizChoice(const Quiz *q, UInt8 k) {
  if (q->type == 3) return k == 0 ? "Left" : "Right";
  return kindStr(q->type, q->c[k]);
}
static void quizMiss(const Quiz *q, char *out) {   // one line for the list of missed ones
  if (q->type == 5) StrPrintF(out, "%s = %s", country[q->q].dial, country[q->q].name);
  else StrPrintF(out, "%s: %s", country[q->q].name, quizChoice(q, q->ans));
}
// QUIZGEN end --------------------------------------------------------------

static UInt16 vol = 0xffff;
enum { S_HOME, S_QUIZ, S_RESULT };
static UInt8 screen, filter = F_ALL;
static Quiz qz[NQ];
static UInt8 nq, qi, score, picked, answered, missedQ[NQ];
static UInt16 best, plays, streak, bestStreak;
static UInt8 miss[48];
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
  UInt16 i;
  best = plays = streak = bestStreak = 0;
  MemSet(miss, sizeof(miss), 0);
  if (!d) return;
  if ((p = StrStr(d, "best=")) != NULL) best = (UInt16)StrAToI(p + 5);
  if ((p = StrStr(d, "plays=")) != NULL) plays = (UInt16)StrAToI(p + 6);
  if ((p = StrStr(d, "streak=")) != NULL && (p == d || p[-1] == '\n')) streak = (UInt16)StrAToI(p + 7);
  if ((p = StrStr(d, "beststreak=")) != NULL) bestStreak = (UInt16)StrAToI(p + 11);
  if ((p = StrStr(d, "miss=")) != NULL) {
    p += 5;
    for (i = 0; i < NC && *p && *p != '\n'; i++) {
      miss[i] = (UInt8)StrAToI(p);
      while (*p && *p != ',' && *p != '\n') p++;
      if (*p == ',') p++;
    }
  }
  MemPtrFree(d);
}
static void saveState(void) {
  char t[256], n[8];
  UInt16 i;
  StrPrintF(t, "best=%u\nstreak=%u\nbeststreak=%u\nplays=%u\nmiss=", best, streak, bestStreak, plays);
  for (i = 0; i < NC; i++) { StrPrintF(n, i ? ",%u" : "%u", (UInt16)miss[i]); StrCat(t, n); }
  StrCat(t, "\n");
  writeText(BASE "/state", t);
}

// ------------------------------------------------------------------ screens
static Coord wrap(const char *s, Coord x, Coord y, Coord maxw, FontID f, Coord lineh) {   // draws wrapped text, returns the y after it
  char line[96];
  UInt16 n = 0, lastSp = 0, i = 0, len = StrLen(s);
  while (i <= len) {
    if (s[i] == ' ' || s[i] == 0) {
      line[n] = 0;
      if (n && kTextW(line, f) > maxw && lastSp) {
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

static void drawHome(void) {
  char buf[64];
  UInt16 i, a = NC, b = NC, c = NC;
  Coord y, fw = (W - 32 - 16) / 3;
  KButton *bt;
  if (best) StrPrintF(buf, "best %u/10", best); else StrPrintF(buf, "%u countries", NC);
  kTitle("Atlas Quiz", buf);
  bt = kAdd(10, "Start", 16, KTITLE + 12, W - 32, 64); kDrawButton(bt, largeBoldFont);
  kText("Questions about", 16, KTITLE + 92, boldFont, false);
  for (i = 0; i < 6; i++) {
    bt = kAdd(20 + i, filterName[i], 16 + (i % 3) * (fw + 8), KTITLE + 120 + (i / 3) * 54, fw, 46);
    bt->on = filter == i;
    kDrawButton(bt, boldFont);
  }
  y = KTITLE + 240;
  StrPrintF(buf, "Best round: %u/10 in %u rounds", best, plays); kText(buf, 16, y, stdFont, false); y += 32;
  StrPrintF(buf, "Streak: %u right in a row (best %u)", streak, bestStreak); kText(buf, 16, y, stdFont, false); y += 32;
  for (i = 0; i < NC; i++) {   // the three missed most
    if (!miss[i]) continue;
    if (a == NC || miss[i] > miss[a]) { c = b; b = a; a = i; }
    else if (b == NC || miss[i] > miss[b]) { c = b; b = i; }
    else if (c == NC || miss[i] > miss[c]) c = i;
  }
  if (a != NC) {
    StrPrintF(buf, "Missed most: %s", country[a].name);
    if (b != NC) { StrCat(buf, ", "); StrCat(buf, country[b].name); }
    if (c != NC) { StrCat(buf, ", "); StrCat(buf, country[c].name); }
    wrap(buf, 16, y, W - 32, stdFont, 28);
  }
}

static void drawQuiz(void) {
  const Quiz *q = &qz[qi];
  char buf[96];
  Coord y, bw = q->nch == 2 ? (W - 40) / 2 : (W - 40) / 2, i;
  KButton *b;
  StrPrintF(buf, "%u/%u", qi + 1, nq);
  kTitle("Atlas Quiz", buf);
  quizText(q, buf);
  wrap(buf, 16, KTITLE + 14, W - 32, largeBoldFont, 32);
  for (i = 0; i < q->nch; i++) {
    const char *l = quizChoice(q, (UInt8)i);
    Coord x = 16 + (i & 1) * (bw + 8), by = q->nch == 2 ? 140 : 128 + (i >> 1) * 82, bh = q->nch == 2 ? 96 : 74;
    b = kAdd(40 + i, l, x, by, bw, bh);
    if (answered && i == q->ans) b->on = true;
    kDrawButton(b, kTextW(l, largeBoldFont) > bw - 16 ? boldFont : largeBoldFont);
  }
  y = (q->nch == 2 ? 140 + 96 : 128 + 2 * 82) + 12;
  if (answered) {
    if (picked == q->ans) kText("Correct!", 16, y, largeBoldFont, false);
    else {
      StrPrintF(buf, "Wrong. Right answer: %s", q->type == 5 ? country[q->q].name : quizChoice(q, q->ans));
      wrap(buf, 16, y, W - 32, boldFont, 30);
    }
    b = kAdd(50, qi + 1 < nq ? "Next" : "Finish", W - 216, H - 66, 200, 56); kDrawButton(b, largeBoldFont);
  }
  b = kAdd(51, "Home", 16, H - 66, 140, 56); kDrawButton(b, boldFont);
}

static void drawResult(void) {
  char buf[96];
  Coord y = KTITLE + 12;
  UInt16 i, nmiss = nq - score;
  KButton *b;
  kTitle("Atlas Quiz", "done");
  StrPrintF(buf, "Score %u/%u", score, nq); kText(buf, 16, y, largeBoldFont, false); y += 40;
  if (nq == NQ && score == best && score > 0) StrCopy(buf, "Best round so far!"); else StrPrintF(buf, "Best round: %u/10   Streak: %u", best, streak);
  kText(buf, 16, y, stdFont, false); y += 34;
  if (nmiss) { kText("Missed:", 16, y, boldFont, false); y += 32; }
  for (i = 0; i < nq; i++) {
    if (!missedQ[i]) continue;
    if (y + 56 > H - 66) { kText("...", 24, y, stdFont, false); break; }
    quizMiss(&qz[i], buf);
    kText(buf, 24, y, stdFont, false); y += 28;
  }
  if (nmiss) { b = kAdd(60, "Repeat the missed", 16, H - 66, W - 188, 56); kDrawButton(b, boldFont); }
  else { b = kAdd(62, "New round", 16, H - 66, W - 188, 56); kDrawButton(b, boldFont); }
  b = kAdd(61, "Home", W - 156, H - 66, 140, 56); kDrawButton(b, boldFont);
}

static void draw(void) {
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (screen == S_HOME) drawHome();
  else if (screen == S_QUIZ) drawQuiz();
  else drawResult();
}

static void startRound(void) {
  UInt8 used[48];
  UInt16 i;
  MemSet(used, sizeof(used), 0);
  seed ^= TimGetTicks() * 2654435761UL ^ TimGetSeconds();
  for (i = 0; i < NQ; i++) {
    if (!genQuiz(&seed, &qz[i], used, miss, filter)) break;
    used[qz[i].q] = 1;
  }
  nq = (UInt8)i;
  if (!nq) return;
  qi = 0; score = 0; answered = 0; screen = S_QUIZ;
  MemSet(missedQ, sizeof(missedQ), 0);
}
static void repeatMissed(void) {
  Quiz keep[NQ];
  UInt8 n = 0, i;
  for (i = 0; i < nq; i++) if (missedQ[i]) keep[n++] = qz[i];
  for (i = 0; i < n; i++) qz[i] = keep[i];
  nq = n; qi = 0; score = 0; answered = 0; screen = S_QUIZ;
  MemSet(missedQ, sizeof(missedQ), 0);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  UInt16 id = b ? b->id : 0;
  if (!id) return;
  if (screen == S_HOME) {
    if (id == 10) { startRound(); draw(); }
    else if (id >= 20 && id < 26) { filter = (UInt8)(id - 20); draw(); }
  } else if (screen == S_QUIZ) {
    if (id == 51) { screen = S_HOME; draw(); }
    else if (!answered && id >= 40 && id <= 43) {
      UInt8 c = qz[qi].q;
      picked = (UInt8)(id - 40); answered = 1;
      if (picked == qz[qi].ans) {
        score++;
        if (miss[c]) miss[c]--;
        if (++streak > bestStreak) bestStreak = streak;
      } else {
        missedQ[qi] = 1;
        if (miss[c] < 9) miss[c]++;
        streak = 0;
      }
      draw();
    } else if (answered && id == 50) {
      answered = 0;
      if (++qi >= nq) {
        plays++;
        if (nq == NQ && score > best) best = score;
        saveState();
        screen = S_RESULT;
      }
      draw();
    }
  } else {
    if (id == 60) { repeatMissed(); draw(); }
    else if (id == 62) { startRound(); draw(); }
    else if (id == 61) { screen = S_HOME; draw(); }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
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
