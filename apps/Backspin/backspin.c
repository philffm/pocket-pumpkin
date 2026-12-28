// Backspin: a music timeline game. The Kindle shows a song as a QR code, a phone scans it and plays it in Spotify, and
// the player says where on their timeline of years it belongs. Songs come from the editions in PALM/Backspin/*.tsv,
// or from live radio: listen.sh finds a station that names its song, looks up the year and plays it over Bluetooth
// without showing anything, and prepares the next song while this one is guessed.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../kqr.h"
#include "songs.h"

#define BASE "/PALM/Backspin"
#define MAXSONG 200
#define MAXED 6
#define MAXP 4
#define MAXLINE 30   // cards on one timeline: more than that ends the game

typedef struct { UInt16 year; const char *artist, *title, *url, *note; } Song;
static UInt16 vol;
static char edName[MAXED][32], edFile[MAXED][64];
static UInt16 neds, ed;                  // ed == neds: all of them
static char *text[MAXED];                // the editions' files, cut up in place
static Song song[MAXSONG];
static UInt16 nsong;
static UInt16 deck[MAXSONG], ndeck, next_;
static UInt16 line[MAXP][MAXLINE], nline[MAXP], players = 1, turn, cur;
static Int16 guess;
static Boolean right_;
enum { S_START, S_SONG, S_PLACE, S_RESULT, S_END, S_FIND, S_CHANGE };
static UInt8 screen, was;   // was: where "Change music" came from
static UInt16 oldEd;
enum { B_ED = 10, B_PLAYERS = 30, B_GO = 40, B_PLACE, B_SKIP, B_BACK, B_NEXT, B_AGAIN, B_REPLAY, B_CHANGE, B_CANCEL, B_KIND = 60, B_GAP = 100 };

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
static void writeStarters(void) {   // only where the file is not there yet: your own changes stay
  UInt16 i;
  FileRef f;
  VFSDirCreate(vol, BASE);
  for (i = 0; i < 2; i++) {
    if (VFSFileOpen(vol, starterName[i], vfsModeRead, &f) == errNone) { VFSFileClose(f); continue; }
    kWriteFile(BASE, starterName[i], starter[i], StrLen(starter[i]));
  }
}
static void findEditions(void) {
  FileRef dir;
  UInt32 it = vfsIteratorStart;
  FileInfoType info;
  char file[40];
  neds = 0;
  if (VFSFileOpen(vol, BASE, vfsModeRead, &dir) != errNone) return;
  info.nameP = file; info.nameBufLen = sizeof file;
  while (neds < MAXED && it != vfsIteratorStop && VFSDirEntryEnumerate(dir, &it, &info) == errNone) {
    UInt16 n = StrLen(file);
    char *head;
    if (n < 4 || StrCompare(file + n - 4, ".tsv")) continue;
    StrPrintF(edFile[neds], BASE "/%s", file);
    StrNCopy(edName[neds], file, n - 4 < 31 ? n - 4 : 31); edName[neds][n - 4 < 31 ? n - 4 : 31] = 0;
    head = readAll(edFile[neds]);
    if (head) {
      if (head[0] == '#') { UInt16 j; for (j = 0; j < 31 && head[j + 1] && head[j + 1] != '\n' && head[j + 1] != '\r'; j++) edName[neds][j] = head[j + 1]; edName[neds][j] = 0; }
      MemPtrFree(head);
    }
    neds++;
  }
  VFSFileClose(dir);
  { UInt16 i, j;   // by file name: the folder comes in no particular order
    for (i = 1; i < neds; i++)
      for (j = i; j && StrCompare(edFile[j - 1], edFile[j]) > 0; j--) {
        char t[64];
        StrCopy(t, edFile[j]); StrCopy(edFile[j], edFile[j - 1]); StrCopy(edFile[j - 1], t);
        StrCopy(t, edName[j]); StrCopy(edName[j], edName[j - 1]); StrCopy(edName[j - 1], t);
      } }
}
static char *field(char **p) {
  char *s = *p, *q = s;
  while (*q && *q != '|') q++;
  if (*q) *q++ = 0;
  *p = q;
  return s;
}
static void loadSongs(void) {   // the chosen edition, or all of them
  UInt16 i;
  nsong = 0;
  for (i = 0; i < neds; i++) {
    char *p, *nl;
    if (text[i]) { MemPtrFree(text[i]); text[i] = NULL; }
    if (ed != neds && ed != i) continue;
    text[i] = readAll(edFile[i]);
    for (p = text[i]; p && *p && nsong < MAXSONG; p = nl) {
      for (nl = p; *nl && *nl != '\n'; nl++) ;
      if (*nl) *nl++ = 0;
      if (p[0] == '#') continue;
      { Song *s = &song[nsong];
        char *q = p, *cr;
        for (cr = p; *cr; cr++) if (*cr == '\r') *cr = 0;
        s->year = (UInt16)StrAToI(field(&q));
        s->artist = field(&q); s->title = field(&q); s->url = field(&q); s->note = field(&q);
        if (s->year > 1000 && s->url[0]) nsong++; }
    }
  }
}
static Boolean radio(void) { return ed == neds + 1; }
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
static void deal(void) {
  UInt16 i;
  if (radio()) {
    char line[24];
    if (nsong >= MAXSONG) { screen = S_END; return; }
    VFSFileDelete(vol, BASE "/status"); VFSFileDelete(vol, BASE "/round");
    StrPrintF(line, "mystery %s", kindTag[kind]); helper(line);
    asked = TimGetTicks(); StrCopy(findMsg, "Asking the radio"); findFailed = false; screen = S_FIND;
    return;
  }
  if (next_ + players > ndeck && !turn) { screen = S_END; return; }   // everyone gets the same number of songs
  if (next_ >= ndeck) { screen = S_END; return; }
  for (i = 0; i < players; i++) if (nline[i] >= MAXLINE) { screen = S_END; return; }
  cur = deck[next_++];
  screen = S_SONG;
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
  g->url = "";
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
static void start(void) {
  UInt16 i;
  if (radio()) {   // one open year each to start from, then the radio
    SysRandom(TimGetTicks() | 1);
    nsong = 0; turn = 0;
    for (i = 0; i < players; i++) {
      Song *g = &song[nsong];
      g->year = 1970 + (UInt16)SysRandom(0) % 40;
      g->artist = g->title = g->url = g->note = "";
      nline[i] = 0; place(i, nsong++);
    }
    deal();
    return;
  }
  loadSongs();
  if (nsong < players * 2) return;
  SysRandom(TimGetTicks() | 1);
  for (i = 0; i < nsong; i++) deck[i] = i;
  for (i = nsong - 1; i > 0; i--) { UInt16 j = (UInt16)SysRandom(0) % (i + 1), t = deck[i]; deck[i] = deck[j]; deck[j] = t; }
  ndeck = nsong; next_ = 0; turn = 0;
  for (i = 0; i < players; i++) { nline[i] = 0; place(i, deck[next_++]); }   // one open card each to start from
  deal();
}

// another edition or genre during a game: the cards stay, only their years matter from now on
static void changeTo(void) {
  static UInt16 years[MAXP][MAXLINE];
  UInt16 i, j, cards = 0;
  for (i = 0; i < players; i++) for (j = 0; j < nline[i]; j++, cards++) years[i][j] = song[line[i][j]].year;
  if (radio()) nsong = 0;
  else {
    if (oldEd == neds + 1) helper("mystery_end");
    loadSongs();
    if (nsong > MAXSONG - cards - 1) nsong = MAXSONG - cards - 1;
    for (i = 0; i < nsong; i++) deck[i] = i;
    for (i = nsong ? nsong - 1 : 0; i > 0; i--) { UInt16 k = (UInt16)SysRandom(0) % (i + 1), t = deck[i]; deck[i] = deck[k]; deck[k] = t; }
    ndeck = nsong; next_ = 0;
  }
  for (i = 0; i < players; i++)
    for (j = 0; j < nline[i]; j++) {
      Song *g = &song[nsong];
      g->year = years[i][j]; g->artist = g->title = g->url = g->note = "";
      line[i][j] = nsong++;
    }
  if (was == S_RESULT) {   // as Next would: a radio game may be won already
    if (oldEd == neds + 1 && nline[turn] >= RADIOWIN) { helper("mystery_end"); screen = S_END; return; }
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
static void draw(void) {
  char s[80];
  UInt16 i;
  Coord y = KTITLE + 10;
  FileRef f;
  Boolean dark = VFSFileOpen(vol, "/PALM/dark", vfsModeRead, &f) == errNone;
  if (dark) VFSFileClose(f);
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (screen == S_START) {
    kTitle("Backspin", NULL);
    kText("Hear it, then place it in time.", 14, y, boldFont, false); y += 30;
    kText("Edition", 14, y, stdFont, false); y += 20;
    for (i = 0; i <= neds + 1; i++, y += 38) {
      KButton *b = kAdd(B_ED + i, i < neds ? edName[i] : i == neds ? "All of them" : "Live radio", 14, y, W - 28, 34);
      b->inv = i == ed; kDrawButton(b, boldFont);
    }
    if (radio())
      for (i = 0; i < NKIND; i++) {
        int row = i < 6 ? 0 : i < 10 ? 1 : 2, col = i < 6 ? i : (i - 6) % 4, per = row ? 4 : 6;   // years, genres, languages
        KButton *b = kAdd(B_KIND + i, kindName[i], 14 + col * ((W - 28) / per), y + row * 34, (W - 28) / per - 3, 30);
        b->inv = kind == i; kDrawButton(b, stdFont);
      }
    if (radio()) y += 102;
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
    for (i = 0; i <= neds + 1; i++, y += 38) {
      KButton *b = kAdd(B_ED + i, i < neds ? edName[i] : i == neds ? "All of them" : "Live radio", 14, y, W - 28, 34);
      b->inv = i == ed; kDrawButton(b, boldFont);
    }
    if (radio())
      for (i = 0; i < NKIND; i++) {
        int row = i < 6 ? 0 : i < 10 ? 1 : 2, col = i < 6 ? i : (i - 6) % 4, per = row ? 4 : 6;
        KButton *b = kAdd(B_KIND + i, kindName[i], 14 + col * ((W - 28) / per), y + row * 34, (W - 28) / per - 3, 30);
        b->inv = kind == i; kDrawButton(b, stdFont);
      }
    button(B_CANCEL, "Back", 8, H - 40, 122, 34);
  } else if (screen == S_SONG && radio()) {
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
  } else if (screen == S_SONG) {
    Coord used;
    who(s); kTitle("Backspin", s);
    kTextC("Scan with a phone and play.", W / 2, y, boldFont); y += 22;
    kTextC("Lay the phone face down.", W / 2, y, stdFont); y += 24;
    used = kQr(song[cur].url, W / 2, y, H - y - 46 < W - 20 ? H - y - 46 : W - 20, dark);
    if (!used) kTextC("No code for this link.", W / 2, y + 20, stdFont);
    button(B_SKIP, "Skip", 8, H - 40, 80, 34);
    button(B_CHANGE, "Music", 96, H - 40, 100, 34);
    { KButton *b = kAdd(B_PLACE, "Place it", 204, H - 40, W - 212, 34); b->inv = true; kDrawButton(b, boldFont); }
  } else if (screen == S_PLACE) {   // with a code on the screen there is no room for the gaps: a screen of their own
    who(s); kTitle("When?", s);
    gapButtons(y);
    button(B_BACK, "Back to the code", 8, H - 40, 190, 34);
  } else if (screen == S_RESULT) {
    const Song *g = &song[cur];
    char yr[8];
    kTitle(right_ ? "Right" : "Not quite", NULL);
    StrPrintF(yr, "%u", g->year);
    kDigits(yr, W / 2, y + 10, 44, 80, 10); y += 112;
    kTextC(g->title, W / 2, y, largeBoldFont); y += 30;
    kTextC(g->artist, W / 2, y, boldFont); y += 26;
    if (radio()) { char on[64]; StrPrintF(on, "Heard on %.40s", g->note); kTextC(on, W / 2, y, stdFont); }
    else kTextC(g->note, W / 2, y, stdFont);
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
      case B_PLACE: screen = S_PLACE; break;
      case B_BACK: screen = S_SONG; break;
      case B_SKIP: deal(); break;
      case B_NEXT:
        if (radio() && nline[turn] >= RADIOWIN) { helper("mystery_end"); screen = S_END; break; }
        turn = (turn + 1) % players; deal(); break;
      case B_AGAIN: if (radio()) helper("mystery_end"); screen = S_START; break;
      case B_REPLAY: helper("mystery_again"); return;
      case B_CHANGE: was = screen; oldEd = ed; screen = S_CHANGE; break;
      case B_CANCEL: ed = oldEd; screen = was; break;
    }
  } else if (k->id >= B_PLAYERS) players = k->id - B_PLAYERS + 1;
  else { ed = k->id - B_ED; if (screen == S_CHANGE && !radio()) changeTo(); }
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, i;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  writeStarters();
  findEditions();
  ed = neds; screen = S_START;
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
  if (radio() && screen != S_START) helper("mystery_end");
  for (i = 0; i < MAXED; i++) if (text[i]) MemPtrFree(text[i]);
  for (i = 0; i < MAXSONG; i++) if (radioText[i]) MemPtrFree(radioText[i]);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
