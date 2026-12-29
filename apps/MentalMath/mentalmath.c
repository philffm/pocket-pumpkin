// Mental Math: ten tasks a day, no clock stress (kindle-palmos). A round is 10 tasks; the level goes up after a perfect,
// fairly fast round and down after two or more wrong ones. Practice is endless and keeps no score.
// Falling sums is a game beside the round: sums come down, typing an answer shoots that sum before it lands on a house.
// The pure parts (tasks, answer check, level and streak rules, state text) are in mathcore.h, tested by mathtest.c.
// State in /PALM/MentalMath/state (text): level, streak, last day, tasks today, a 14-day history.
// A Bluetooth keyboard works too: digits, minus, Backspace, Enter, Esc for Home.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#define KUI_NO_FOCUS
#include "../kui.h"
#include "mathcore.h"

#define BASE "/PALM/MentalMath"
enum { S_HOME, S_TASK, S_RESULT, S_STORM };
enum { B_DEL = 8, B_ENTER = 13, B_HOME = 300, B_START, B_PRACTICE, B_DOWN, B_UP, B_DONE, B_STORM, B_STOP };
#define NFALL 3
#define STEPS 12   // a sum is this many moves above the ground: e-ink moves in steps

static UInt16 vol = 0xffff;
static MMState st;
static int screen = S_HOME;
static Boolean practice;
static unsigned seed;
static MMTask rt[MM_ROUND];            // the tasks of this round (practice: only rt[0])
static char rin[MM_ROUND][10];         // what was typed
static int rtime[MM_ROUND];            // tenths of a second
static Boolean rok[MM_ROUND];
static int idx, nOk, nAnswered;
static char typed[10];
static char fbText[48];                // about the last answer, shown while the next task is already there
static UInt32 started;
static int oldLevel, medianT, shownStreak;
static Boolean levelUp;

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
static int today(void) { return (int)(TimGetSeconds() / 86400UL); }
static void save(void) {
  char buf[400];
  mmFormat(&st, buf);
  writeText(BASE "/state", buf);
}
static void load(void) {
  char *d = readAll(BASE "/state");
  if (d) { mmLoad(&st, d); MemPtrFree(d); } else mmInit(&st);
}

// ------------------------------------------------------------------ drawing
static void fmtTenths(char *o, int t) { StrPrintF(o, "%d.%d s", t / 10, t % 10); }

static void barChart(Coord y) {   // the last 14 days: a bar as high as the score, a dot where no round was done
  int i, d0 = today() - (MM_HIST - 1);
  for (i = 0; i < MM_HIST; i++) {
    int sc = mmHistGet(&st, d0 + i);
    Coord x = 16 + i * 36;
    if (sc < 0) kFill(x, y + 46, 30, 2, true);
    else { Coord h = 4 + sc * 4; kFill(x, y + 48 - h, 30, h, true); }
  }
}
static void drawLevel(void) {
  char s[16];
  kFill(0, 206, W - 160, 50, false);
  StrPrintF(s, "Level %d", st.level);
  kText(s, 16, 220, largeBoldFont, false);
}
// ------------------------------------------------------------------ falling sums
static MMTask ft[NFALL];
static char falive[NFALL];
static int fstep[NFALL], fans[NFALL];
static int shots, lives, sinceNew, burst = -1, burstStep, best;
static UInt32 nextMove;
static Coord fTop, fGround, fPad;     // the sky's top, the ground, the keypad's top

static int wave(void) { return 1 + shots / 8; }
static UInt32 pace(void) { int ms = 1600 - 120 * (wave() - 1); if (ms < 700) ms = 700; return (UInt32)ms * SysTicksPerSecond() / 1000; }
static Coord laneX(int i) { return 8 + i * ((W - 16) / NFALL); }
static Coord stepY(int s) { return fTop + (Coord)((long)(fGround - fTop - 48) * s / STEPS); }
static void drawSum(int i, Boolean erase) {
  Coord w = (W - 16) / NFALL - 8, x = laneX(i) + 4, y = stepY(fstep[i]);
  kFill(x, y, w, 46, false);
  if (erase) return;
  kFrame(x + 6, y + 6, w - 12, 38, 2);
  kFill(x + w / 2 - 1, y, 2, 6, true);   // the string it hangs on
  kText(ft[i].text, x + (w - kTextW(ft[i].text, largeBoldFont)) / 2, y + 13, largeBoldFont, false);
}
static void drawBurst(int i, int s, Boolean erase) {   // where a sum was hit
  Coord w = (W - 16) / NFALL - 8, cx = laneX(i) + 4 + w / 2, cy = stepY(s) + 24, k;
  if (erase) { kFill(cx - 30, cy - 27, 60, 54, false); return; }
  for (k = 8; k < 24; k += 6) {
    kFill(cx - k - 4, cy - 2, 5, 4, true); kFill(cx + k, cy - 2, 5, 4, true);
    kFill(cx - 2, cy - k - 4, 4, 5, true); kFill(cx - 2, cy + k, 4, 5, true);
    kFill(cx - k, cy - k, 4, 4, true); kFill(cx + k, cy - k, 4, 4, true); kFill(cx - k, cy + k, 4, 4, true); kFill(cx + k, cy + k, 4, 4, true);
  }
}
static void drawHouses(void) {   // one house for each life left
  int i, k;
  kFill(0, fGround, W, 34, false);
  kFill(0, fGround + 30, W, 3, true);
  for (i = 0; i < 3; i++) {
    Coord x = W / 6 + i * W / 3 - 20, y = fGround + 4;
    if (i >= lives) { kFill(x, y + 22, 12, 4, true); kFill(x + 18, y + 18, 8, 8, true); kFill(x + 30, y + 23, 10, 3, true); continue; }   // rubble
    for (k = 0; k < 10; k++) kFill(x + 20 - 2 * k - 2, y + k, 4 * k + 4, 1, true);
    kFill(x + 4, y + 10, 32, 16, true);
    kFill(x + 16, y + 16, 8, 10, false);
  }
}
static void drawTyped(void) {
  char s[24];
  kFill(0, fPad - 34, W, 30, false);
  StrCopy(s, typed); StrCat(s, "_");
  kTextC(s, W / 2, fPad - 32, largeBoldFont);
}
static void drawScore(void) {
  char s[32];
  kFill(W / 2, 0, W / 2, KTITLE - KRULE, false);
  if (best) StrPrintF(s, "%d hit, best %d", shots, best); else StrPrintF(s, "%d hit", shots);
  kText(s, W - KMARGIN - kTextW(s, boldFont), KRULE + 5, boldFont, false);
}
static void drawStorm(void) {
  static const char *const lab[12] = { "1", "2", "3", "4", "5", "Del", "6", "7", "8", "9", "0", "-" };
  static const UInt16 id[12] = { '1', '2', '3', '4', '5', B_DEL, '6', '7', '8', '9', '0', '-' };
  Coord kw, kh = 50;
  int i;
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Falling Sums", "");
  kw = (W - 16 - 5 * 6) / 6;
  fPad = H - 2 * kh - 6 - 46;
  fTop = KTITLE + 4;
  fGround = fPad - 70;
  for (i = 0; i < 12; i++) { b = kAdd(id[i], lab[i], 8 + (i % 6) * (kw + 6), fPad + (i / 6) * (kh + 6), kw, kh); kDrawButton(b, largeBoldFont); }
  b = kAdd(B_STOP, lives > 0 ? "Stop" : "Again", 8, H - 42, W - 16, 38); kDrawButton(b, boldFont);
  if (lives > 0) {
    for (i = 0; i < NFALL; i++) if (falive[i]) drawSum(i, false);
    drawTyped();
  } else {
    char s[40];
    StrPrintF(s, "%d hit", shots);
    kTextC("All three houses are down.", W / 2, fTop + 60, boldFont);
    kTextC(s, W / 2, fTop + 92, largeBoldFont);
    b = kAdd(B_HOME, "Back", W / 2 - 80, fTop + 140, 160, 52); kDrawButton(b, boldFont);
  }
  drawHouses();
  drawScore();
}
static void spawn(void) {
  int i, k, start = (int)(seed % NFALL);
  for (k = 0; k < NFALL; k++) {
    i = (start + k) % NFALL;
    if (falive[i]) continue;
    mmTask(st.level, &seed, &ft[i]);
    fans[i] = ft[i].answer; fstep[i] = 0; falive[i] = 1; sinceNew = 0;
    drawSum(i, false);
    return;
  }
}
static void startStorm(void) {
  int i;
  char *d = readAll(BASE "/best");
  best = d ? StrAToI(d) : 0;
  if (d) MemPtrFree(d);
  seed ^= TimGetTicks() * 2654435761U;
  for (i = 0; i < NFALL; i++) falive[i] = 0;
  shots = 0; lives = 3; sinceNew = 0; burst = -1; typed[0] = 0;
  screen = S_STORM;
  drawStorm();
  spawn();
  nextMove = TimGetTicks() + pace();
}
static void stormOver(void) {
  if (shots > best) { char s[16]; best = shots; StrPrintF(s, "%d", best); writeText(BASE "/best", s); }
}
static void stormTick(void) {
  int i, up = 0, most = wave() < NFALL ? 1 + wave() / 2 : NFALL;
  nextMove = TimGetTicks() + pace();
  if (burst >= 0) { drawBurst(burst, burstStep, true); burst = -1; }
  for (i = 0; i < NFALL; i++) {
    if (!falive[i]) continue;
    drawSum(i, true);
    if (++fstep[i] >= STEPS) {   // it has landed
      falive[i] = 0; lives--;
      drawHouses();
      if (lives <= 0) { stormOver(); drawStorm(); return; }
    } else { drawSum(i, false); up++; }
  }
  if (!up || (up < most && ++sinceNew >= 4)) spawn();
}
static void stormKey(UInt16 c) {
  int n = StrLen(typed), hit;
  if (lives <= 0) return;
  if (c == B_DEL) { if (n) typed[n - 1] = 0; }
  else if (c != B_ENTER && n < 6 && (c != '-' || n == 0)) { typed[n] = (char)c; typed[n + 1] = 0; }
  hit = mmShot(fans, falive, NFALL, typed, c == B_ENTER);
  if (hit >= 0) {
    if (burst >= 0) drawBurst(burst, burstStep, true);
    drawSum(hit, true);
    falive[hit] = 0; burst = hit; burstStep = fstep[hit];
    drawBurst(burst, burstStep, false);
    typed[0] = 0; shots++;
    drawScore();
    mmCount(&st, today());
    save();
  } else if (c == B_ENTER) typed[0] = 0;   // a miss: start the number again
  drawTyped();
}

static void drawHome(void) {
  char s[40];
  KButton *b;
  int tdone = mmToday(&st, today());
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Mental Math", "ten a day");
  shownStreak = mmStreakShown(&st, today());
  if (shownStreak) StrPrintF(s, "Day %d", shownStreak); else StrCopy(s, "No streak yet");
  kText(s, 16, 52, largeBoldFont, false);
  StrPrintF(s, "Today: %d of %d", tdone, MM_ROUND);
  kText(s, 16, 86, boldFont, false);
  kText("The last 14 days", 16, 122, stdFont, false);
  barChart(134);
  drawLevel();
  b = kAdd(B_DOWN, "<", W - 152, 202, 64, 54); kDrawButton(b, largeBoldFont);
  b = kAdd(B_UP, ">", W - 80, 202, 64, 54); kDrawButton(b, largeBoldFont);
  b = kAdd(B_START, "Start", 16, 268, W - 32, 84); kDrawButton(b, largeBoldFont);
  b = kAdd(B_PRACTICE, "Practice", 16, 362, (W - 40) / 2, 52); kDrawButton(b, boldFont);
  b = kAdd(B_STORM, "Falling sums", 24 + (W - 40) / 2, 362, (W - 40) / 2, 52); kDrawButton(b, boldFont);
  kText("A perfect round moves you up, two misses down.", 16, 424, stdFont, false);
  kText("Set the level with < > to hold it today.", 16, 444, stdFont, false);
}

static const char *const keyLabel[12] = { "7", "8", "9", "4", "5", "6", "1", "2", "3", "-", "0", "Del" };
static const UInt16 keyId[12] = { '7', '8', '9', '4', '5', '6', '1', '2', '3', '-', '0', B_DEL };
#define BOXX 118
#define BOXW 300

static void drawDyn(void) {   // what changes from task to task and key to key
  char s[24];
  Coord tw;
  kFill(W - 190, 0, 190, KTITLE - KRULE, false);
  if (practice) StrPrintF(s, "Practice  %d", nAnswered + 1); else StrPrintF(s, "%d of %d", idx + 1, MM_ROUND);
  kText(s, W - KMARGIN - kTextW(s, boldFont), KRULE + 5, boldFont, false);
  kFill(0, 42, W, 32, false);
  tw = kTextW(rt[idx].text, largeBoldFont);
  kText(rt[idx].text, (W - tw) / 2, 46, largeBoldFont, false);
  kFill(BOXX + 3, 78 + 3, BOXW - 6, 48, false);
  StrCopy(s, typed);
  StrCat(s, "_");
  tw = kTextW(s, largeBoldFont);
  kText(s, (W - tw) / 2, 90, largeBoldFont, false);
  kFill(0, 136, W, 26, false);
  if (fbText[0]) kTextC(fbText, W / 2, 140, boldFont);
}
static void drawTask(void) {
  int i;
  KButton *b;
  Coord kw = 112, y0 = 168, rh, rx;
  kScreen();
  rh = (H - y0 - 8 - 24) / 4;   // the keys use what the screen has: 68 on the small simulator screen
  if (rh > 96) rh = 96;
  rx = 16 + 3 * (kw + 8);
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Mental Math", "");
  kFrame(BOXX, 78, BOXW, 54, 3);
  for (i = 0; i < 12; i++) {
    b = kAdd(keyId[i], keyLabel[i], 16 + (i % 3) * (kw + 8), y0 + (i / 3) * (rh + 8), kw, rh);
    kDrawButton(b, largeBoldFont);
  }
  b = kAdd(B_HOME, "Home", rx, y0, W - 16 - rx, rh); kDrawButton(b, boldFont);
  b = kAdd(B_ENTER, "Enter", rx, y0 + rh + 8, W - 16 - rx, 3 * rh + 16); kDrawButton(b, largeBoldFont);
  drawDyn();
}

static void drawResult(void) {
  char s[60], t[12];
  int i, shown = 0, missed = 0, maxRows;
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Mental Math", "Result");
  StrPrintF(s, "%d of %d", nOk, MM_ROUND);
  kText(s, 16, 52, largeBoldFont, false);
  fmtTenths(t, medianT);
  StrPrintF(s, "%s a task, typically", t);
  kText(s, 16, 90, stdFont, false);
  if (levelUp) StrPrintF(s, "Level %d -> %d", oldLevel, st.level);
  else if (st.level < oldLevel) StrPrintF(s, "Level %d -> %d", oldLevel, st.level);
  else StrPrintF(s, "Level %d stays", st.level);
  kText(s, 16, 120, boldFont, false);
  StrPrintF(s, "Day %d in a row", st.streak);
  kText(s, 16, 148, boldFont, false);
  for (i = 0; i < MM_ROUND; i++) if (!rok[i]) missed++;
  if (missed) kText("Missed:", 16, 178, boldFont, false);
  else kText("All right. Well done.", 16, 178, boldFont, false);
  maxRows = (H - 70 - 206) / 28;
  for (i = 0; i < MM_ROUND && shown < maxRows; i++) {
    if (rok[i]) continue;
    StrPrintF(s, "%s = %d   (you: %s)", rt[i].text, rt[i].answer, rin[i]);
    kText(s, 16, 210 + shown * 28, stdFont, false);
    shown++;
  }
  if (missed > shown) { StrPrintF(s, "+ %d more", missed - shown); kText(s, 16, 210 + shown * 28, stdFont, false); }
  b = kAdd(B_DONE, "Done", 16, H - 62, W - 32, 52); kDrawButton(b, largeBoldFont);
}

static void draw(void) {
  if (screen == S_HOME) drawHome(); else if (screen == S_TASK) drawTask(); else if (screen == S_STORM) drawStorm(); else drawResult();
}

// ------------------------------------------------------------------ the round
static void newTask(void) {
  int n;
  char prev[28];
  StrCopy(prev, rt[idx].text);
  for (n = 0; n < 6; n++) { mmTask(st.level, &seed, &rt[idx]); if (StrCompare(prev, rt[idx].text)) break; }
  typed[0] = 0;
  started = TimGetTicks();
}
static void startRound(Boolean prac) {
  practice = prac; idx = 0; nOk = 0; nAnswered = 0;
  rt[0].text[0] = 0; fbText[0] = 0;
  seed ^= TimGetTicks() * 2654435761U;
  newTask();
  screen = S_TASK;
  draw();
}
static void finishRound(void) {
  int wrong = MM_ROUND - nOk;
  medianT = mmMedian(rtime, MM_ROUND);
  oldLevel = st.level;
  st.level = mmNewLevel(st.level, wrong, medianT, st.manual == today());
  levelUp = st.level > oldLevel;
  mmStreakDone(&st, today());
  mmHistAdd(&st, today(), nOk);
  save();
  screen = S_RESULT;
  draw();
}
static void submit(void) {
  Boolean ok;
  int t = (int)((TimGetTicks() - started) * 10 / SysTicksPerSecond());
  if (!typed[0] || (typed[0] == '-' && !typed[1])) return;
  ok = mmCheck(&rt[idx], typed);
  if (ok) StrCopy(fbText, "Right."); else StrPrintF(fbText, "%s was %d", rt[idx].text, rt[idx].answer);
  if (!practice) {
    StrCopy(rin[idx], typed); rtime[idx] = t; rok[idx] = ok;
    if (ok) nOk++;
    mmCount(&st, today());
    save();
  }
  nAnswered++;
  if (!practice && idx == MM_ROUND - 1) { finishRound(); return; }
  if (!practice) idx++;
  newTask();
  drawDyn();
}
static void key(UInt16 c) {   // a digit, '-', B_DEL or B_ENTER
  int n = StrLen(typed);
  if (c == B_ENTER) { submit(); return; }
  if (c == B_DEL) { if (n) typed[n - 1] = 0; }
  else if (n < 6 && (c != '-' || n == 0)) { typed[n] = (char)c; typed[n + 1] = 0; }
  drawDyn();
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (screen == S_TASK) {
    if (b && b->id == B_HOME) { screen = S_HOME; draw(); return; }
    if (b) key(b->id);
    return;
  }
  if (!b) return;
  if (screen == S_STORM) {
    if (b->id == B_HOME || (b->id == B_STOP && lives > 0)) { stormOver(); screen = S_HOME; draw(); }
    else if (b->id == B_STOP) startStorm();
    else stormKey(b->id);
    return;
  }
  if (screen == S_RESULT) { if (b->id == B_DONE) { screen = S_HOME; draw(); } return; }
  switch (b->id) {
  case B_START: startRound(false); break;
  case B_PRACTICE: startRound(true); break;
  case B_STORM: startStorm(); break;
  case B_DOWN: case B_UP:
    st.level += b->id == B_UP ? 1 : -1;
    if (st.level < 1) st.level = 1;
    if (st.level > 10) st.level = 10;
    st.manual = today();
    save();
    drawLevel();
    break;
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  load();
  seed = (unsigned)(TimGetTicks() ^ (TimGetSeconds() * 2654435761U));
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    {
      Int32 wait = evtWaitForever;
      if (screen == S_STORM && lives > 0) { wait = (Int32)(nextMove - TimGetTicks()); if (wait < 1) wait = 1; }
      kGetEvent(&e, wait);
    }
    if (screen == S_STORM && lives > 0 && (Int32)(TimGetTicks() - nextMove) >= 0 && !kMenuOpen()) stormTick();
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
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {
      WChar c = e.data.keyDown.chr;
      if ((screen == S_TASK || screen == S_STORM) && ((c >= '0' && c <= '9') || c == '-' || c == '\n' || c == '\r' || c == '\b')) {
        UInt16 k = c == '\n' || c == '\r' ? B_ENTER : c == '\b' ? B_DEL : c;
        if (screen == S_STORM) stormKey(k); else key(k);
        continue;
      }
      if (c == 0x1F81 && screen != S_HOME) { if (screen == S_STORM) stormOver(); screen = S_HOME; draw(); continue; }
    }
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
