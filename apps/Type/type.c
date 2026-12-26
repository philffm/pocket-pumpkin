// Type: a typing tutor for a Bluetooth keyboard (kindle-palmos). Keys come in as keyDownEvents. A lesson is about six short
// lines: a wrong key does not advance (it is counted, and the expected character is shown inverted); the typed line is
// echoed below the text; per key only a few pixels are redrawn. After the lesson: words a minute, accuracy, the keys missed most.
// The pure parts (speed, accuracy, weak keys, state text, word wrap) are in typecore.h, tested by typetest.c.
// State in /PALM/Type/state (text): best speed per lesson, weak-key counts, "keyed 1" once a key was ever received.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#define KUI_NO_FOCUS
#include "../kui.h"
#include "typecore.h"

#define BASE "/PALM/Type"
#define NLINES 6
#define MAXLEN 48
#define MAXROWS 3
#define PITCH 96          // one row of text: the line, the bar under the expected character, the echo
#define Y0 84
#define SPEED 7           // the lesson index of the speed test
#define SPEEDSECS 60
enum { S_HOME, S_LESSON, S_RESULT };
enum { B_BACK = 100, B_AGAIN, B_LESSONS };

// the German lesson uses stand-ins for the umlauts: { | } ~ are converted to a-umlaut, o-umlaut, u-umlaut, sharp s (Windows-1252)
static const char *const lines[7][NLINES] = {
  { "asdf jkl; asdf jkl; fdsa ;lkj", "ask dad; add a salad; flag falls", "a lad has a glass; a sad flash", "dad asks a lass; all fall", "had gals; lag; hash; flask; shall", "ask a sad lad; dash; a glad fall" },
  { "qwer tyui op wert yuio qwer", "type tower quiet write power", "pepper report property pretty", "you try to write; we quote it", "twenty pupils pour out; true", "our tire; wet pipe; your output" },
  { "zxcv bnm,. zxcv bnm,. zxcv", "can vex; mix; zinc; combo; calm", "a big box, a vast zone, a bank", "move a bench, bring a cabin", "next, mix a cube; zoom in, zoom", "a van; a zoo; an ax; a numb bum" },
  { "the quick brown fox jumps over", "people think about work and time", "water house school world family", "morning coffee before we leave", "always remember to take a break", "small steps every day add up" },
  { "The cat sat on the warm mat.", "Practice makes progress, not perfect.", "We went to the market on Saturday.", "Please send me the report by noon.", "It is raining, so take an umbrella.", "Good typing is calm, even and steady." },
  { "1234 5678 90 0987 6543 21", "12 + 34 = 46; 90 - 45 = 45", "Call 555 0142 after 8:30.", "In 2026 we saw 17 of 24 plans.", "3.14 x 2 = 6.28; 100 / 4 = 25", "Room 204, floor 3, bus 66 at 7:15" },
  { "{ | } ~ { | } ~ {{ || }} ~~", "b{r k{se m|we s}~ gr}~en", "F}r M{dchen ist es sch|n.", "Ich m|chte hei~en Tee trinken.", "Die B{ume sind gr}n.", "Gr}~e aus K|ln und M}nchen." }
};
static const char *const words[] = { "the", "and", "you", "that", "was", "for", "are", "with", "his", "they", "this", "have", "from", "one", "had", "word",
  "but", "not", "what", "all", "were", "when", "your", "can", "said", "there", "use", "each", "which", "she", "how", "their", "will", "other", "about",
  "out", "many", "then", "them", "these", "some", "her", "would", "make", "like", "him", "into", "time", "has", "look", "two", "more", "write", "see",
  "number", "way", "could", "people", "my", "than", "first", "water", "been", "call", "who", "oil", "its", "now", "find", "long", "down", "day", "did" };
#define NWORDS (sizeof(words) / sizeof(words[0]))
static const char *const title[8] = { "1 Home row (asdf jkl;)", "2 Top row", "3 Bottom row", "4 Words", "5 Sentences", "6 Numbers",
  "7 German letters (\xe4 \xf6 \xfc \xdf)", "Speed test (1 minute)" };

static UInt16 vol = 0xffff;
static TCState st;
static int screen = S_HOME, lesson;
static char text[NLINES][MAXLEN];       // the lines of this run (converted)
static int line, pos;                   // the current line and the next expected character in it
static int rowStart[MAXROWS + 1], rowLen[MAXROWS], nrows;
static int good, mistakes, runMiss[256];
static UInt32 started;                  // ticks at the first key, 0 before
static Boolean wrongShown;
static int lastLeft = -1;
static unsigned seed;
// the result
static int rWpm, rAcc, rBest, rTop[3], rN;
static Boolean rNew;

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
static void save(void) {
  char *buf = MemPtrNew(4096);
  if (!buf) return;
  tcFormat(&st, buf);
  writeText(BASE "/state", buf);
  MemPtrFree(buf);
}
static void load(void) {
  char *d = readAll(BASE "/state");
  if (d) { tcLoad(&st, d); MemPtrFree(d); } else tcInit(&st);
}

// ------------------------------------------------------------------ text
static int wLarge(const char *s, int n) { FontID o = FntSetFont(largeFont); int w = FntCharsWidth(s, n); FntSetFont(o); return w; }
static Coord rowX(int r, int p) { return 16 + wLarge(text[line] + rowStart[r], p - rowStart[r]); }   // x of character p, which lies in row r
static int rowOf(int p) { int r; for (r = nrows - 1; r > 0; r--) if (p >= rowStart[r]) break; return r; }
static void wrapLine(void) {
  int p = 0, n = StrLen(text[line]);
  nrows = 0;
  while (p < n && nrows < MAXROWS) {
    int len = tcRowLen(text[line] + p, W - 32, wLarge);
    if (len < 1) len = 1;
    rowStart[nrows] = p; rowLen[nrows] = len; nrows++; p += len;
  }
  rowStart[nrows] = n;
}
static unsigned rnd(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return seed; }
static void makeLine(int i) {   // the speed test: a line of common words, about 30 characters
  char *o = text[i];
  int n = 0;
  o[0] = 0;
  while (n < 30) {
    const char *w = words[rnd() % NWORDS];
    int l = StrLen(w);
    if (n + l + 1 >= MAXLEN - 2) break;
    if (n) o[n++] = ' ';
    StrCopy(o + n, w); n += l;
  }
  o[n++] = ' '; o[n] = 0;   // the speed test goes on over the line end with a space
}
static void convertGerman(char *s) {
  for (; *s; s++) *s = *s == '{' ? (char)0xe4 : *s == '|' ? (char)0xf6 : *s == '}' ? (char)0xfc : *s == '~' ? (char)0xdf : *s;
}
static void keyName(int c, char *o) { if (c == ' ') StrCopy(o, "space"); else { o[0] = (char)c; o[1] = 0; } }

// ------------------------------------------------------------------ drawing
static void drawStatus(void) {
  char s[48], t[24];
  kFill(0, 42, W, 30, false);
  if (lesson == SPEED) {
    int left = SPEEDSECS - (started ? (int)((TimGetTicks() - started) / SysTicksPerSecond()) : 0);
    if (left < 0) left = 0;
    StrPrintF(t, "%d:%02d", left / 60, left % 60);
    StrPrintF(s, "Time left %s", t);
  } else StrPrintF(s, "Line %d of %d", line + 1, NLINES);
  kText(s, 16, 46, boldFont, false);
  StrPrintF(s, "Mistakes %d", mistakes);
  kText(s, W - 16 - kTextW(s, boldFont), 46, boldFont, false);
}
// one character of the line: normal, or inverted when the wrong key was struck; the bar under it marks the expected one
static void drawCell(int p, Boolean expected, Boolean wrong) {
  int r = rowOf(p);
  char c = text[line][p];
  Coord x = rowX(r, p), w = wLarge(&c, 1), y = Y0 + r * PITCH;
  FontID o;
  kFill(x - 1, y - 2, w + 2, 38, false);
  if (wrong && expected) kFill(x, y, w, 28, true);
  o = FntSetFont(largeFont);
  if (wrong && expected) WinDrawInvertedChars(&c, 1, x, y); else WinDrawChars(&c, 1, x, y);
  FntSetFont(o);
  if (expected) kFill(x, y + 30, w, 4, true);
}
static void drawEcho(int p) {
  char c = text[line][p];
  Coord x = rowX(rowOf(p), p), y = Y0 + rowOf(p) * PITCH + 40;
  FontID o = FntSetFont(largeFont);
  WinDrawChars(&c, 1, x, y);
  FntSetFont(o);
}
static void drawLine(void) {   // the whole text area: the line, and the echo of what is typed so far
  int p, n = StrLen(text[line]);
  kFill(0, Y0 - 4, W, MAXROWS * PITCH, false);
  for (p = 0; p < n; p++) {
    if (p == pos) drawCell(p, true, wrongShown); else drawCell(p, false, false);
    if (p < pos) drawEcho(p);
  }
}
static void drawLesson(void) {
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Type", lesson == SPEED ? "Speed test" : "Lesson");
  drawStatus();
  drawLine();
  b = kAdd(B_BACK, "Back", 16, H - 56, 120, 46); kDrawButton(b, boldFont);
  if (!st.keyed) kText("Waiting for a key from the keyboard.", 160, H - 44, stdFont, false);
}
static void drawHome(void) {
  int i, top[3], n;
  Coord y = KTITLE + 2;
  char s[24];
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kRowH = 46;
  kTitle("Type", "lessons");
  for (i = 0; i < 8; i++, y += kRowH) {
    kAdd(i, "", 0, y, W, kRowH);
    kText(title[i], 14, y + 13, stdFont, false);
    if (st.best[i]) { StrPrintF(s, "%d wpm", st.best[i]); kText(s, W - 14 - kTextW(s, boldFont), y + 13, boldFont, false); }
    else kText("-", W - 24, y + 13, stdFont, false);
    kDotRule(y + kRowH - KT_DOT);
  }
  y += 10;
  n = tcTop3(st.weak, top);
  if (!st.keyed) kText("Connect a keyboard (System > Bluetooth)", 14, y, boldFont, false);
  else if (n) {
    char k[8], all[48];
    StrCopy(all, "Keys to practise:");
    for (i = 0; i < n; i++) { keyName(top[i], k); StrCat(all, "  "); StrCat(all, k); }
    kText(all, 14, y, boldFont, false);
  } else kText("Pick a lesson and start typing.", 14, y, boldFont, false);
}
static void drawResult(void) {
  char s[64], k[8];
  int i;
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle("Type", "Result");
  kText(title[lesson], 16, 48, boldFont, false);
  StrPrintF(s, "%d words a minute", rWpm);
  kText(s, 16, 84, largeBoldFont, false);
  StrPrintF(s, "Accuracy %d %%   Mistakes %d", rAcc, mistakes);
  kText(s, 16, 122, boldFont, false);
  if (rNew) StrPrintF(s, "A new best: %d wpm", rBest); else StrPrintF(s, "Your best: %d wpm", rBest);
  kText(s, 16, 150, boldFont, false);
  if (rN) {
    kText("Most missed keys:", 16, 190, boldFont, false);
    for (i = 0; i < rN; i++) { keyName(rTop[i], k); StrPrintF(s, "%s  (%d)", k, runMiss[rTop[i]]); kText(s, 40, 220 + i * 28, largeFont, false); }
  } else kText("No mistakes. Clean.", 16, 190, boldFont, false);
  b = kAdd(B_AGAIN, "Again", 16, H - 62, 230, 52); kDrawButton(b, boldFont);
  b = kAdd(B_LESSONS, "Lessons", W - 246, H - 62, 230, 52); kDrawButton(b, boldFont);
}
static void draw(void) { if (screen == S_HOME) drawHome(); else if (screen == S_LESSON) drawLesson(); else drawResult(); }

// ------------------------------------------------------------------ a lesson
static void setLine(int i) {
  line = i; pos = 0; wrongShown = false;
  wrapLine();
}
static void startLesson(int n) {
  int i;
  lesson = n; good = 0; mistakes = 0; started = 0; lastLeft = -1;
  for (i = 0; i < 256; i++) runMiss[i] = 0;
  seed ^= TimGetTicks() * 2654435761U;
  for (i = 0; i < NLINES; i++) {
    if (n == SPEED) makeLine(i);
    else { StrCopy(text[i], lines[n][i]); if (n == 6) convertGerman(text[i]); }
  }
  setLine(0);
  screen = S_LESSON;
  draw();
}
static void finish(void) {
  int tenths = (int)((TimGetTicks() - started) * 10 / SysTicksPerSecond()), i;
  if (lesson == SPEED && tenths > SPEEDSECS * 10) tenths = SPEEDSECS * 10;
  rWpm = tcWpm(good, started ? tenths : 10);
  rAcc = tcAcc(good, mistakes);
  rNew = rWpm > st.best[lesson];
  if (rNew) st.best[lesson] = rWpm;
  rBest = st.best[lesson];
  rN = tcTop3(runMiss, rTop);
  for (i = 0; i < 256; i++) if (runMiss[i]) tcAddWeak(&st, i, runMiss[i]);
  save();
  screen = S_RESULT;
  draw();
}
static void leave(void) {   // the misses so far still count as weak keys
  int i;
  for (i = 0; i < 256; i++) if (runMiss[i]) tcAddWeak(&st, i, runMiss[i]);
  if (mistakes) save();
  screen = S_HOME;
  draw();
}
static void typedKey(WChar c) {
  int expect = (unsigned char)text[line][pos];
  if (!started) started = TimGetTicks();
  if ((int)c == expect) {
    int old = pos;
    good++; pos++; wrongShown = false;
    drawCell(old, false, false);
    drawEcho(old);
    if (!text[line][pos]) {   // the end of the line
      if (lesson == SPEED) { makeLine(line); setLine(line); drawStatus(); drawLine(); return; }
      if (line + 1 >= NLINES) { finish(); return; }
      setLine(line + 1); drawStatus(); drawLine();
      return;
    }
    drawCell(pos, true, false);
    if (lesson == SPEED) {   // the clock, when the second has changed
      int left = SPEEDSECS - (int)((TimGetTicks() - started) / SysTicksPerSecond());
      if (left <= 0) { finish(); return; }
      if (left != lastLeft) { lastLeft = left; drawStatus(); }
    }
  } else {
    mistakes++;
    if (expect >= 0 && expect < 256) runMiss[expect]++;
    wrongShown = true;
    drawCell(pos, true, true);
    drawStatus();
  }
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  if (!b) return;
  if (screen == S_HOME) { if (b->id < 8) startLesson(b->id); return; }
  if (screen == S_LESSON) { if (b->id == B_BACK) leave(); return; }
  if (b->id == B_AGAIN) startLesson(lesson);
  else if (b->id == B_LESSONS) { screen = S_HOME; draw(); }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  load();
  seed = (unsigned)(TimGetTicks() ^ (TimGetSeconds() * 2654435761U)) | 1;
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    #ifdef TYPE_DEMO
    kGetEvent(&e, 2);
#else
    kGetEvent(&e, 2 * SysTicksPerSecond());
#endif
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
#ifdef TYPE_DEMO   // simulator test only: types the lesson itself, a wrong key every 7th, and stops after TYPE_DEMO characters
    if (e.eType == nilEvent && screen == S_LESSON) {
      static int n;
      if (n < TYPE_DEMO) { n++; if (n % 7 == 0) typedKey('#'); else typedKey((unsigned char)text[line][pos]); }
      continue;
    }
#endif
    if (e.eType == nilEvent) {   // the speed test ends on the clock even when no key comes
      if (screen == S_LESSON && lesson == SPEED && started && TimGetTicks() - started >= (UInt32)SPEEDSECS * SysTicksPerSecond()) finish();
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {
      WChar c = e.data.keyDown.chr;
      if (c == 0x1F81 || c == 27) {   // Esc
        if (screen == S_LESSON) leave(); else if (screen == S_RESULT) { screen = S_HOME; draw(); }
        continue;
      }
      if (c >= 32 && c != 127 && c < 0xF000) {
        if (!st.keyed) { st.keyed = 1; save(); if (screen == S_LESSON) drawLesson(); else if (screen == S_HOME) drawHome(); }
        if (screen == S_LESSON) typedKey(c);
        continue;
      }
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
  if (screen == S_LESSON) leave();
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
