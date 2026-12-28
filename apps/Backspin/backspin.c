// Backspin: a music timeline game from live radio. listen.sh finds a station that names its song, looks up the year
// and plays it over Bluetooth without showing anything, and prepares the next song while this one is guessed.
// The player says where on their timeline of years it belongs.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Backspin"
#define MAXSONG 200
#define MAXP 4
#define MAXLINE 30   // cards on one timeline: more than that ends the game

typedef struct { UInt16 year; const char *artist, *title, *note; } Song;
static UInt16 vol;
static Song song[MAXSONG];
static UInt16 nsong;
static UInt16 line[MAXP][MAXLINE], nline[MAXP], players = 1, turn, cur;
static Int16 guess;
static Boolean right_;
enum { S_START, S_SONG, S_RESULT, S_END, S_FIND, S_CHANGE };
static UInt8 screen, was;   // was: where "Change music" came from
enum { B_PLAYERS = 30, B_GO = 40, B_SKIP, B_NEXT, B_AGAIN, B_REPLAY, B_CHANGE, B_CANCEL, B_KIND = 60, B_GAP = 100 };

#define LISTEN "/PALM/Listen"
#define RADIOWIN 6      // cards that win a radio game
#define NKIND 14
static const char *const kindName[NKIND] = { "Any", "70s", "80s", "90s", "00s", "10s",
                                             "Rock", "Pop", "Hip-Hop", "Schlager", "Deutsch", "English", "Français", "Español" };
static const char *const kindTag[NKIND] = { "any", "70s", "80s", "90s", "00s", "10s", "rock", "pop", "hiphop", "schlager", "de", "en", "fr", "es" };
static UInt16 kind;
static char *radioText[MAXSONG];   // each radio round's line, cut up in place
static UInt32 asked;               // when the search was asked for, in ticks
static char findMsg[80];
static Boolean findFailed;   // only then another search may be asked for
static Boolean replay, justBegan;

static char *readAll(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > 30000) size = 30000;
  p = MemPtrNew(size + 1);
  if (p) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static char *field(char **p) {
  char *s = *p, *q = s;
  while (*q && *q != '|') q++;
  if (*q) *q++ = 0;
  *p = q;
  return s;
}
static void helper(const char *what) {   // one line for listen.sh
  char line[32];
  StrPrintF(line, "%s\n", what);
  VFSDirCreate(vol, LISTEN);
  kWriteFile(LISTEN, LISTEN "/request", line, StrLen(line));
}
static void place(UInt16 p, UInt16 s) {   // into the player's timeline, oldest first
  UInt16 i = nline[p];
  if (i >= MAXLINE) return;
  while (i && song[line[p][i - 1]].year > song[s].year) { line[p][i] = line[p][i - 1]; i--; }
  line[p][i] = s; nline[p]++;
}
static void deal(void) {   // ask the radio for the next song
  char line[24];
  if (nsong >= MAXSONG) { screen = S_END; return; }
  VFSFileDelete(vol, BASE "/status"); VFSFileDelete(vol, BASE "/round");
  StrPrintF(line, "mystery %s", kindTag[kind]); helper(line);
  asked = TimGetTicks(); StrCopy(findMsg, "Asking the radio"); findFailed = false; screen = S_FIND;
}
static void radioSong(void) {   // PALM/Backspin/round: "year|artist|title|station|length|age"
  char *p, *q, *nl;
  Song *g;
  if (radioText[nsong]) MemPtrFree(radioText[nsong]);
  p = radioText[nsong] = readAll(BASE "/round");
  if (!p) return;
  for (nl = p; *nl && *nl != '\n'; nl++) ;
  *nl = 0;
  q = p; g = &song[nsong];
  g->year = (UInt16)StrAToI(field(&q));
  g->artist = field(&q); g->title = field(&q); g->note = field(&q); field(&q);
  justBegan = *q != 0; replay = *q == '0' && !q[1];   // age 0: the prepared clip, which can be heard again
  if (g->year < 1000) return;
  cur = nsong++; screen = S_SONG;
}
static Boolean poll(void) {   // while searching: true when the screen changed
  char *s = readAll(BASE "/status"), *nl;
  Boolean changed = false;
  if (!s) {
    if (TimGetTicks() - asked > 20 * SysTicksPerSecond() && !StrCompare(findMsg, "Asking the radio")) {
      StrCopy(findMsg, "No answer. System > About > Reboot OS."); findFailed = true; return true; }
    return false;
  }
  for (nl = s; *nl && *nl != '\n'; nl++) ;
  *nl = 0;
  if (!StrCompare(s, "ok")) { radioSong(); changed = screen == S_SONG; }
  else {
    const char *m = !StrNCompare(s, "busy ", 5) ? s + 5 : !StrNCompare(s, "error: ", 7) ? s + 7 : s;
    if (!StrNCompare(s, "error: ", 7) && !findFailed) { findFailed = changed = true; }
    if (StrCompare(findMsg, m)) { StrNCopy(findMsg, m, sizeof findMsg - 1); changed = true; }
  }
  MemPtrFree(s);
  return changed;
}
static void start(void) {   // one open year each to start from, then the radio
  UInt16 i;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  SysRandom(TimGetTicks() | 1);
  nsong = 0; turn = 0;
  for (i = 0; i < players; i++) {
    Song *g = &song[nsong];
    g->year = 1970 + (UInt16)SysRandom(0) % 40;
    g->artist = g->title = g->note = "";
    nline[i] = 0; place(i, nsong++);
  }
  deal();
}

// another genre during a game: the cards stay, only their years matter from now on
static void changeTo(void) {
  static UInt16 years[MAXP][MAXLINE];
  UInt16 i, j;
  for (i = 0; i < players; i++) for (j = 0; j < nline[i]; j++) years[i][j] = song[line[i][j]].year;
  nsong = 0;
  for (i = 0; i < players; i++)
    for (j = 0; j < nline[i]; j++) {
      Song *g = &song[nsong];
      g->year = years[i][j]; g->artist = g->title = g->note = "";
      line[i][j] = nsong++;
    }
  if (was == S_RESULT) {   // as Next would: the game may be won already
    if (nline[turn] >= RADIOWIN) { helper("mystery_end"); screen = S_END; return; }
    turn = (turn + 1) % players;
  }
  deal();
}
static void button(UInt16 id, const char *label, Coord x, Coord y, Coord w, Coord h) { kDrawButton(kAdd(id, label, x, y, w, h), boldFont); }
static void who(char *out) {
  if (players > 1) StrPrintF(out, "Player %u: %u card%s", turn + 1, nline[turn], nline[turn] == 1 ? "" : "s"); else StrPrintF(out, "%u card%s", nline[0], nline[0] == 1 ? "" : "s");
}
// The places a card can go, between the years already down: one tap places it. Two columns when one is not enough.
static void gapButtons(Coord y) {
  static char label[MAXLINE + 1][24];
  UInt16 i, n = nline[turn], gaps = n + 1, per = (H - y - 46) / 40;
  Coord w = gaps > per ? (W - 36) / 2 : W - 28;
  for (i = 0; i < gaps && i < 2 * per; i++) {
    if (!i) StrPrintF(label[i], "%u or earlier", song[line[turn][0]].year);
    else if (i == n) StrPrintF(label[i], "%u or later", song[line[turn][n - 1]].year);
    else StrPrintF(label[i], "%u to %u", song[line[turn][i - 1]].year, song[line[turn][i]].year);
    button(B_GAP + i, label[i], gaps > per && i >= per ? W / 2 + 4 : 14, y + (gaps > per ? i % per : i) * 40, w, 34);
  }
}
static Coord kindButtons(Coord y) {   // years, genres, languages
  UInt16 i;
  for (i = 0; i < NKIND; i++) {
    int row = i < 6 ? 0 : i < 10 ? 1 : 2, col = i < 6 ? i : (i - 6) % 4, per = row ? 4 : 6;
    KButton *b = kAdd(B_KIND + i, kindName[i], 14 + col * ((W - 28) / per), y + row * 38, (W - 28) / per - 3, 34);
    b->inv = kind == i; kDrawButton(b, stdFont);
  }
  return y + 114;
}
static void draw(void) {
  char s[80];
  UInt16 i;
  Coord y = KTITLE + 10;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (screen == S_START) {
    kTitle("Backspin", NULL);
    kText("Hear it, then place it in time.", 14, y, boldFont, false); y += 30;
    y += 6; kText("Music", 14, y, stdFont, false); y += 20;
    y = kindButtons(y);
    y += 6; kText("Players", 14, y, stdFont, false); y += 20;
    for (i = 0; i < MAXP; i++) {
      static const char *const n[MAXP] = { "1", "2", "3", "4" };
      KButton *b = kAdd(B_PLAYERS + i, n[i], 14 + i * 62, y, 54, 34);
      b->inv = players == i + 1; kDrawButton(b, boldFont);
    }
    button(B_GO, "Start", W - 130, H - 40, 122, 34);
  } else if (screen == S_FIND) {
    who(s); kTitle("Backspin", s);
    kTextC("Finding a song", W / 2, y + 60, largeBoldFont);
    kTextC(findMsg, W / 2, y + 96, stdFont);
    button(B_AGAIN, "Stop", 8, H - 40, 80, 34);
    if (findFailed) button(B_SKIP, "Try again", W - 130, H - 40, 122, 34);
  } else if (screen == S_CHANGE) {
    kTitle("Change music", NULL);
    kindButtons(y);
    button(B_CANCEL, "Back", 8, H - 40, 122, 34);
  } else if (screen == S_SONG) {
    char *a = readAll("/PALM/Audio/status");
    Boolean silent = a && (!StrNCompare(a, "error", 5) || !StrNCompare(a, "setup", 5));
    who(s); kTitle("Backspin", s);
    kTextC("Listen.", W / 2, y, largeBoldFont); y += 30;
    kTextC(silent ? "No sound: check Listen, Speakers." : replay ? "A new song, from its start." : justBegan ? "Playing live, it has just begun." : "Playing live.", W / 2, y, stdFont); y += 30;
    if (a) MemPtrFree(a);
    kText("When is it from?", 14, y, boldFont, false); y += 26;
    gapButtons(y);   // no step in between: what to do is on the screen from the start
    button(B_SKIP, "Skip song", 8, H - 40, 120, 34);
    if (replay) button(B_REPLAY, "Again", 136, H - 40, 80, 34);
    button(B_CHANGE, "Music", 224, H - 40, 100, 34);
  } else if (screen == S_RESULT) {
    const Song *g = &song[cur];
    char yr[8];
    kTitle(right_ ? "Right" : "Not quite", NULL);
    StrPrintF(yr, "%u", g->year);
    kDigits(yr, W / 2, y + 10, 44, 80, 10); y += 112;
    kTextC(g->title, W / 2, y, largeBoldFont); y += 30;
    kTextC(g->artist, W / 2, y, boldFont); y += 26;
    { char on[64]; StrPrintF(on, "Heard on %.40s", g->note); kTextC(on, W / 2, y, stdFont); }
    y += 36;
    kTextC(right_ ? "The card is yours." : "The card is gone.", W / 2, y, boldFont);
    button(B_NEXT, players > 1 ? "Next player" : "Next song", W - 150, H - 40, 142, 34);
    button(B_CHANGE, "Change music", 8, H - 40, 180, 34);
  } else {
    kTitle("Backspin", "End");
    y += 20;
    for (i = 0; i < players; i++, y += 34) {
      if (players > 1) StrPrintF(s, "Player %u: %u cards", i + 1, nline[i]); else StrPrintF(s, "%u cards on your timeline", nline[0]);
      kTextC(s, W / 2, y, largeBoldFont);
    }
    button(B_AGAIN, "Play again", W - 150, H - 40, 142, 34);
  }
}
static void tap(Coord x, Coord y) {
  KButton *k = kHit(x, y);
  if (!k) return;
  if (k->id >= B_GAP) {   // the gaps
    UInt16 g = k->id - B_GAP, n = nline[turn], year = song[cur].year;
    guess = g;
    right_ = (g == 0 || song[line[turn][g - 1]].year <= year) && (g == n || year <= song[line[turn][g]].year);
    if (right_) place(turn, cur);
    screen = S_RESULT;
  } else if (k->id >= B_KIND) {
    kind = k->id - B_KIND;
    if (screen == S_CHANGE) changeTo();
  } else if (k->id >= B_GO) {
    switch (k->id) {
      case B_GO: start(); break;
      case B_SKIP: deal(); break;
      case B_NEXT:
        if (nline[turn] >= RADIOWIN) { helper("mystery_end"); screen = S_END; break; }
        turn = (turn + 1) % players; deal(); break;
      case B_AGAIN: helper("mystery_end"); screen = S_START; break;
      case B_REPLAY: helper("mystery_again"); return;
      case B_CHANGE: was = screen; screen = S_CHANGE; break;
      case B_CANCEL: screen = was; break;
    }
  } else if (k->id >= B_PLAYERS) players = k->id - B_PLAYERS + 1;
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, i;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  screen = S_START;
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, screen == S_FIND ? SysTicksPerSecond() : evtWaitForever);
    if (e.eType == nilEvent) { if (screen == S_FIND && poll()) draw(); continue; }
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
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  if (screen != S_START) helper("mystery_end");
  for (i = 0; i < MAXSONG; i++) if (radioText[i]) MemPtrFree(radioText[i]);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
