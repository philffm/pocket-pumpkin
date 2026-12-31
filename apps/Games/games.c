// Games: the table for multiplayer games. The Kindle hosts, the phones on the same Wi-Fi play on a web page
// (pumpkinos-kindle/games, docs/GAMES.md). This app switches the table on and off and shows the code to scan.
// Files in /PALM/Games (vfs/app_card/PALM/Games on the Kindle), written by games.sh:
//   state     "off", or "on", the page address and the Wi-Fi name, one per line; "off" + "no Wi-Fi" when there is none
//   request   "on" or "off", written by this app, taken and cleared by games.sh
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "qrcodegen.h"
#include "pixelart.h"
#include "party.h"   // the questions of the party games and Bingo, the same as the server's (pumpkinos-kindle/games)
#include "talk.h"    // Tell me more's cards
#include "language.h"   // the Unicode plug-in: the German questions of Tell me more and names with umlauts are UTF-8

#define BASE "/PALM/Games"
#define B_POWER 1
#define B_WIFI  2
#define B_BACK  3
#define B_CODE  4
#define B_END   5
#define B_GAME  10   // + 0..8: Start a game from the lobby
#define B_EN    20
#define B_DE    21
#define B_LBACK 22
#define B_AGAIN 23
#define B_GENRE 24
#define B_PEOPLE 25   // Bingo's kind, on the language question
#define B_YEAR  26
#define B_KIND  40   // .. B_KIND + 13
#define B_PREV  60   // the list of games, a page back and on
#define B_NEXT  61
#define NGAMES  9

static UInt16 vol = 0xffff;
static char url[96], wifi[40], note[40], shown[160];
typedef struct { Int16 seat, score; char name[22]; } Person;
static char game[12], tmsg[100], brows[15][18], shownTable[24], card[160], deckName[24];   // card, deckName, cardNo: Tell me more
static Int16 cardNo, likes[NGAMES], pickGame = -1, page = 0, pages = 1;   // likes: the hearts of the phones, per game (Four in a Row, Tilewords, Tell me more); pickGame: the language question is open for this one
static Int16 chk, lastMove[2];   // Chess: the king is attacked; the last move's squares
static Int16 turn, over, nbrows, npers;
// the party games (Most likely to, Would you rather, Imposter): round, phase (0 answering/talking, 1 vote, 2 result, 3 end), who has answered
static Int16 pround, prounds, pphase, pdone, pof, ptally[4], pcaught, nord;
static Int16 bmode, bpick;   // Bingo: 0 people, 1 my year (bpick: the kind chosen before the start); bteller: who tells the drawn question
static char bteller[22];
static Int16 syear;   // Backspin: the year, artist and title once they are revealed
static char sartist[80], stitle[80];
static char ssong[4][120];   // Backspin's end screen: the last songs, "year|title|artist"
static Int16 nsong;
static char pprompt[160], popta[100], poptb[100], pcat[28], pord[4][22], podd[22], pwords[64];
static Person pers[6];
static Boolean tableOn, wifiPage, codeView;
static UInt32 startedAt;   // ticks when "Start the table" was tapped, 0 when not waiting: the screen says so until the state file answers
static char wpass[72];   // the Wi-Fi password, typed once here; it stays in PALM/Games/wifi on this Kindle and goes nowhere else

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
static Boolean fileThere(const char *path) {
  FileRef f;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
static Boolean dialogText(const char *title, char *text, UInt16 max) {   // one small form with one field
  UInt16 prev, area = PINGetInputAreaState(), r;
  static char ttl[40];
  FormType *frm;
  FieldType *fld;
  MemHandle h;
  Boolean ok;
  StrNCopy(ttl, title, sizeof(ttl) - 1); ttl[sizeof(ttl) - 1] = 0;
  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  frm = FrmInitForm(TextForm);
  FrmSetTitle(frm, ttl);
  fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  h = MemHandleNew(max + 1);
  StrCopy(MemHandleLock(h), text); MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  ok = r == TextOK;
  if (ok) { char *t = FldGetTextPtr(fld); StrNCopy(text, t ? t : "", max); text[max] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return ok;
}
static void ask(const char *line) {
  FileRef f;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  VFSFileDelete(vol, BASE "/request");
  if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeWrite, &f) != errNone) return;
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
static void line(char **p, char *out, UInt16 max) {   // the next line of the state file
  UInt16 i = 0;
  while (**p && **p != '\n' && **p != '\r') { if (i < max - 1) out[i++] = **p; (*p)++; }
  out[i] = 0;
  while (**p == '\n' || **p == '\r') (*p)++;
}
static char hintStr[96];   // the letters being laid down now ("r,c,L;..."), and whose they are
static UInt16 hintSeat;
static UInt32 tableSig(const char *s) { UInt32 h = 5381; for (; *s; s++) h = h * 33 + (UInt8)*s; return h; }
static void loadTable(void) {   // PALM/Games/table, written by pumpkin-games after every change
  char *data, *p, ln[200];   // a card line is "card " and up to 140 bytes of question
  game[0] = tmsg[0] = card[0] = deckName[0] = 0; turn = over = cardNo = 0; for (nord = 0; nord < NGAMES; nord++) likes[nord] = 0; chk = 0; lastMove[0] = lastMove[1] = -1; syear = 0; nsong = 0; sartist[0] = stitle[0] = pprompt[0] = 0; nord = nbrows = npers = 0; pround = prounds = pphase = pdone = pof = pcaught = 0; ptally[0] = ptally[1] = ptally[2] = ptally[3] = 0; pprompt[0] = popta[0] = poptb[0] = pcat[0] = podd[0] = pwords[0] = 0; hintStr[0] = 0; hintSeat = 0; bmode = 0; bteller[0] = 0;
  StrCopy(shownTable, "");
  if ((data = readAll(BASE "/table")) == NULL) return;
  StrPrintF(shownTable, "%lx", tableSig(data));
  p = data;
  while (*p) {
    line(&p, ln, sizeof ln);
    if (!StrNCompare(ln, "game ", 5)) StrNCopy(game, ln + 5, sizeof game - 1);
    else if (!StrNCompare(ln, "turn ", 5)) turn = StrAToI(ln + 5);
    else if (!StrNCompare(ln, "over ", 5)) over = StrAToI(ln + 5);
    else if (!StrNCompare(ln, "hint ", 5)) { char *q = ln + 5; hintSeat = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++; StrNCopy(hintStr, q, sizeof hintStr - 1); hintStr[sizeof hintStr - 1] = 0; }
    else if (!StrNCompare(ln, "card ", 5)) { StrNCopy(card, ln + 5, sizeof card - 1); card[sizeof card - 1] = 0; }
    else if (!StrNCompare(ln, "deck ", 5)) { StrNCopy(deckName, ln + 5, sizeof deckName - 1); deckName[sizeof deckName - 1] = 0; }
    else if (!StrNCompare(ln, "cardno ", 7)) cardNo = StrAToI(ln + 7);
    else if (!StrNCompare(ln, "likes ", 6)) { char *q = ln + 6; Int16 k; for (k = 0; k < NGAMES; k++) { likes[k] = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++; } }
    else if (!StrNCompare(ln, "check ", 6)) chk = StrAToI(ln + 6);
    else if (!StrNCompare(ln, "last ", 5)) { char *q = ln + 5; lastMove[0] = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++; lastMove[1] = StrAToI(q); }
    else if (!StrNCompare(ln, "round ", 6)) { char *q = ln + 6; pround = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++; prounds = StrAToI(q); }
    else if (!StrNCompare(ln, "phase ", 6)) pphase = StrAToI(ln + 6);
    else if (!StrNCompare(ln, "done ", 5)) { char *q = ln + 5; pdone = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++; pof = StrAToI(q); }
    else if (!StrNCompare(ln, "prompt ", 7)) { StrNCopy(pprompt, ln + 7, sizeof pprompt - 1); pprompt[sizeof pprompt - 1] = 0; }
    else if (!StrNCompare(ln, "opta ", 5)) { StrNCopy(popta, ln + 5, sizeof popta - 1); popta[sizeof popta - 1] = 0; }
    else if (!StrNCompare(ln, "optb ", 5)) { StrNCopy(poptb, ln + 5, sizeof poptb - 1); poptb[sizeof poptb - 1] = 0; }
    else if (!StrNCompare(ln, "cat ", 4)) { StrNCopy(pcat, ln + 4, sizeof pcat - 1); pcat[sizeof pcat - 1] = 0; }
    else if (!StrNCompare(ln, "order ", 6) && nord < 4) { StrNCopy(pord[nord], ln + 6, 21); pord[nord++][21] = 0; }
    else if (!StrNCompare(ln, "tally ", 6)) { char *q = ln + 6; Int16 k; for (k = 0; k < 4; k++) { ptally[k] = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++; } }
    else if (!StrNCompare(ln, "odd ", 4)) { StrNCopy(podd, ln + 4, sizeof podd - 1); podd[sizeof podd - 1] = 0; }
    else if (!StrNCompare(ln, "words ", 6)) { StrNCopy(pwords, ln + 6, sizeof pwords - 1); pwords[sizeof pwords - 1] = 0; }
    else if (!StrNCompare(ln, "caught ", 7)) pcaught = StrAToI(ln + 7);
    else if (!StrNCompare(ln, "bmode ", 6)) bmode = StrAToI(ln + 6);
    else if (!StrNCompare(ln, "teller ", 7)) { StrNCopy(bteller, ln + 7, sizeof bteller - 1); bteller[sizeof bteller - 1] = 0; }
    else if (!StrNCompare(ln, "note ", 5)) { StrNCopy(pprompt, ln + 5, sizeof pprompt - 1); pprompt[sizeof pprompt - 1] = 0; }
    else if (!StrNCompare(ln, "song ", 5) && nsong < 4) { StrNCopy(ssong[nsong], ln + 5, sizeof ssong[0] - 1); ssong[nsong++][sizeof ssong[0] - 1] = 0; }
    else if (!StrNCompare(ln, "year ", 5)) syear = StrAToI(ln + 5);
    else if (!StrNCompare(ln, "artist ", 7)) { StrNCopy(sartist, ln + 7, sizeof sartist - 1); sartist[sizeof sartist - 1] = 0; }
    else if (!StrNCompare(ln, "title ", 6)) { StrNCopy(stitle, ln + 6, sizeof stitle - 1); stitle[sizeof stitle - 1] = 0; }
    else if (!StrNCompare(ln, "msg ", 4)) { StrNCopy(tmsg, ln + 4, sizeof tmsg - 1); tmsg[sizeof tmsg - 1] = 0; }
    else if (!StrNCompare(ln, "b ", 2) && nbrows < 15) { StrNCopy(brows[nbrows], ln + 2, 17); brows[nbrows++][17] = 0; }
    else if (!StrNCompare(ln, "p ", 2) && npers < 6) {
      char *q = ln + 2; Person *pr = &pers[npers++];
      pr->seat = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++;
      pr->score = StrAToI(q); while (*q && *q != ' ') q++; if (*q) q++;
      StrNCopy(pr->name, q, sizeof pr->name - 1); pr->name[sizeof pr->name - 1] = 0;
    }
  }
  game[sizeof game - 1] = 0;
  MemPtrFree(data);
}
static Boolean playing(void) { return tableOn && game[0] && StrCompare(game, "none"); }
static const char *seatName(Int16 seat) { Int16 i; for (i = 0; i < npers; i++) if (pers[i].seat == seat) return pers[i].name; return "?"; }
static void loadPass(void) {
  char *d = readAll(BASE "/wifi");
  wpass[0] = 0;
  if (d) { char *p = d; line(&p, wpass, sizeof wpass); MemPtrFree(d); }
}
static void escapeInto(char *out, UInt16 max, const char *in) {   // the WIFI: format wants \ ; , : " escaped
  UInt16 n = 0;
  for (; *in && n + 3 < max; in++) { if (*in == '\\' || *in == ';' || *in == ',' || *in == ':' || *in == '"') out[n++] = '\\'; out[n++] = *in; }
  out[n] = 0;
}
static void load(void) {
  char *data, *p, first[16];
  url[0] = wifi[0] = note[0] = 0;
  tableOn = false;
  StrCopy(shown, "");
  if ((data = readAll(BASE "/state")) == NULL) return;
  StrNCopy(shown, data, sizeof(shown) - 1); shown[sizeof(shown) - 1] = 0;
  p = data;
  line(&p, first, sizeof first);
  if (!StrCompare(first, "on")) { tableOn = true; line(&p, url, sizeof url); line(&p, wifi, sizeof wifi); }
  else line(&p, note, sizeof note);
  MemPtrFree(data);
}

static void fitText(const char *s, Coord x, Coord y, Coord w, FontID f) {   // one line, cut to the width
  FontID old = FntSetFont(f);
  WinDrawTruncChars(s, StrLen(s), x, y, w);
  FntSetFont(old);
}
static void drawQRIn(const char *text, Coord left, Coord right, Coord top, Coord bottom) {   // a QR code, as big as fits in this column, centred; dark on light also in dark mode
  static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(12)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(12)];
  Boolean dk = fileThere("/PALM/dark");   // dark mode inverts the whole screen: draw the code inverted so a phone sees black on white
  Coord size, mod, side, x0, y0, x, y;
  if (!qrcodegen_encodeText(text, tmp, qr, qrcodegen_Ecc_LOW, 1, 12, qrcodegen_Mask_AUTO, true)) return;
  size = qrcodegen_getSize(qr);
  mod = (bottom - top) / (size + 4);
  if (mod > (right - left - 24) / (size + 4)) mod = (right - left - 24) / (size + 4);
  if (mod < 1) mod = 1;
  side = (size + 4) * mod;
  x0 = left + (right - left - side) / 2 + 2 * mod;
  y0 = top + ((bottom - top) - side) / 2 + 2 * mod;
  kFill(x0 - 2 * mod, y0 - 2 * mod, side, side, dk);   // the quiet zone
  for (y = 0; y < size; y++)
    for (x = 0; x < size; x++)
      if (qrcodegen_getModule(qr, x, y)) kFill(x0 + x * mod, y0 + y * mod, mod, mod, !dk);
}

static void drawQR(const char *text, Coord top, Coord bottom) { drawQRIn(text, 0, W, top, bottom); }

static char premAt(Int16 r, Int16 c) {   // the premium squares of Tilewords (same layout as the server): l, t double and triple letter, D, W double and triple word
  static const char Q[8][9] = { "W..l...W", ".D...t..", "..D...l.", "l..D...l", "....D...", ".t...t..", "..l...l.", "W..l...D" };
  return Q[r > 7 ? 14 - r : r][c > 7 ? 14 - c : c];
}
static void drawTalk(void) {   // Tell me more: whose turn it is and the question, big, in a frame
  KButton *b;
  Coord y = KTITLE + 14, x, lh = 34, pad = 22, bh, i;
  char t[96], ln[10][64];
  Int16 n = 0, k;
  const char *p = card;
  StrPrintF(t, "%s, this one is for you", seatName(turn));
  kText(t, 16, y, boldFont, false);
  y += 40;
  while (*p && n < 10) {   // wrap the question to the width of the frame
    char word[64]; UInt16 wl = 0; const char *q = p;
    ln[n][0] = 0;
    while (*q) {
      char trial[128]; UInt16 tl;
      wl = 0; while (q[wl] && q[wl] != ' ' && wl < 62) { word[wl] = q[wl]; wl++; } word[wl] = 0;
      StrPrintF(trial, "%s%s%s", ln[n], ln[n][0] ? " " : "", word);
      tl = kTextW(trial, largeBoldFont);
      if (tl > W - 32 - 2 * pad && ln[n][0]) break;
      if (StrLen(trial) < 63) StrCopy(ln[n], trial);
      q += wl; while (*q == ' ') q++;
    }
    if (!ln[n][0]) break;
    n++; p = q;
  }
  bh = n * lh + 2 * pad;
  kFill(16, y, W - 32, bh, true);
  kFill(19, y + 3, W - 38, bh - 6, false);
  for (k = 0; k < n; k++) kText(ln[k], 16 + 3 + pad - 3, y + pad + k * lh, largeBoldFont, false);
  y += bh + 14;
  if (deckName[0]) { StrPrintF(t, "%s  -  card %d", deckName, cardNo); kText(t, 16, y, stdFont, false); y += 34; }
  kText("Answer, then everybody may ask one more thing.", 16, y, stdFont, false);
  y += 44;
  x = 16;
  for (i = 0; i < npers; i++) {
    if (pers[i].seat < 1) continue;
    StrPrintF(t, "%s%s", turn == pers[i].seat ? "> " : "", pers[i].name);
    kText(t, x, y, boldFont, false);
    x += kTextW(t, boldFont) + 28;
    if (x > W - 120) { x = 16; y += 28; }
  }
  kTextC(tmsg[0] ? tmsg : "The phones hold the buttons: Next person, Swap.", W / 2, H - 98, stdFont);
  b = kAdd(B_CODE, "Join code", 24, H - 64, (W - 64) / 2, 48);
  kDrawButton(b, boldFont);
  b = kAdd(B_END, over ? "Back to the games" : "End game", 40 + (W - 64) / 2, H - 64, (W - 64) / 2, 48);
  b->on = over; kDrawButton(b, boldFont);
}
static Int16 wrapText(const char *p, Coord maxw, FontID f, char ln[][64], Int16 maxn) {   // word wrap into lines; the number of lines
  Int16 n = 0;
  while (*p && n < maxn) {
    const char *q = p; ln[n][0] = 0;
    while (*q) {
      char word[64], trial[128]; UInt16 wl = 0;
      while (q[wl] && q[wl] != ' ' && wl < 62) { word[wl] = q[wl]; wl++; } word[wl] = 0;
      StrPrintF(trial, "%s%s%s", ln[n], ln[n][0] ? " " : "", word);
      if (kTextW(trial, f) > maxw && ln[n][0]) break;
      if (StrLen(trial) < 63) StrCopy(ln[n], trial);
      q += wl; while (*q == ' ') q++;
    }
    if (!ln[n][0]) break;
    n++; p = q;
  }
  return n;
}
static Coord frameText(const char *head, const char *text, Coord y) {   // a framed question: a small head line and the text, big; the y below it
  char ln[6][64]; Int16 n, k; Coord pad = 18, lh = 34, bh;
  n = wrapText(text, W - 32 - 2 * pad, largeBoldFont, ln, 6);
  bh = n * lh + 2 * pad + 22;
  kFill(16, y, W - 32, bh, true);
  kFill(19, y + 3, W - 38, bh - 6, false);
  kText(head, 16 + pad, y + 10, stdFont, false);
  for (k = 0; k < n; k++) kText(ln[k], 16 + pad, y + pad + 22 + k * lh, largeBoldFont, false);
  return y + bh + 14;
}
static void drawBingo(void) {   // the cards stay on the phones; here the drawn question (my year) and how far everybody is
  KButton *b;
  Coord y = KTITLE + 14, x = 24;
  Int16 i;
  char t[60];
  if (bmode && pprompt[0]) {
    y = frameText("Drawn", pprompt, y);
    if (bteller[0]) { StrPrintF(t, "%s tells first.", bteller); kText(t, 16, y, largeBoldFont, false); y += 40; }
    else { kText("On your card and something to tell? Tick it.", 16, y, boldFont, false); y += 34; }
  } else if (!bmode) {
    kText("Find somebody for every square.", 16, y, largeBoldFont, false); y += 40;
    kText("They say yes on their own phone.", 16, y, stdFont, false); y += 24;
    kText("Nobody more than twice on a card.", 16, y, stdFont, false); y += 34;
  }
  kFill(16, y, W - 32, 1, true); y += 12;
  kText("Squares filled, four in a line win", 16, y, boldFont, false); y += 28;
  for (i = 0; i < npers; i++) {
    if (pers[i].seat < 1 || pers[i].seat > 4) continue;
    StrPrintF(t, "%s %d", pers[i].name, pers[i].score);
    if (x + kTextW(t, largeFont) > W - 16) { x = 24; y += 34; }
    kText(t, x, y, largeFont, false); x += kTextW(t, largeFont) + 24;
  }
  kTextC(tmsg[0] ? tmsg : "The phones hold the cards.", W / 2, H - 98, over ? largeBoldFont : stdFont);
  b = kAdd(B_CODE, "Join code", 24, H - 64, (W - 64) / 2, 48);
  kDrawButton(b, boldFont);
  b = kAdd(B_END, over ? "Back to the games" : "End game", 40 + (W - 64) / 2, H - 64, (W - 64) / 2, 48);
  b->on = over; kDrawButton(b, boldFont);
}
static void drawParty(void) {   // the question on the table, who has answered, the result; the answers themselves stay on the phones
  KButton *b;
  Coord y = KTITLE + 14;
  Int16 i, k;
  char t[120], s[40];
  Boolean likely = !StrCompare(game, "likely"), rather = !StrCompare(game, "rather");
  if (pphase < 2) {
    if (likely) y = frameText("Most likely to ...", pprompt, y);
    else if (rather) { char two[240]; StrPrintF(two, "A  %s     B  %s", popta, poptb); y = frameText("Would you rather ...", two, y); }
    else y = frameText("Category", pcat, y);
    if (pphase == 0 && !likely && !rather) {
      kText("Everyone says one word that fits.", 16, y, boldFont, false); y += 30;
      if (nord) {
        StrCopy(t, "Order: ");
        for (i = 0; i < nord; i++) { StrCat(t, pord[i]); if (i + 1 < nord) StrCat(t, ", "); }
        kText(t, 16, y, stdFont, false); y += 34;
      }
      kText("The first player moves on to the vote.", 16, y, stdFont, false);
    } else {
      StrPrintF(t, "%s %d of %d answered", pphase == 1 ? "Vote:" : "", pdone, pof);
      kText(t, 16, y, boldFont, false); y += 30;
      kText("Answers are private until the reveal.", 16, y, stdFont, false);
    }
    y += 40;
  } else if (pphase == 2) {
    if (likely) {
      kText("Who got the most points", 16, y, boldFont, false); y += 34;
      for (i = 0; i < npers; i++) if (pers[i].seat >= 1 && pers[i].seat <= 4) { StrPrintF(t, "%s", pers[i].name); kText(t, 24, y, largeFont, false); StrPrintF(s, "%d", ptally[pers[i].seat - 1]); kText(s, W - 80, y, largeBoldFont, false); y += 36; }
    } else if (rather) {
      StrPrintF(t, "A: %d", ptally[0]); kText(t, 24, y, largeBoldFont, false); y += 40;
      StrPrintF(t, "B: %d", ptally[1]); kText(t, 24, y, largeBoldFont, false); y += 44;
      kText("Closest guess gets the point.", 16, y, stdFont, false); y += 30;
    } else {
      kText(pcaught ? "Caught!" : "Got away!", 16, y, largeBoldFont, false); y += 44;
      StrPrintF(t, "Imposter: %s", podd); kText(t, 16, y, boldFont, false); y += 34;
      kText(pwords, 16, y, largeFont, false); y += 44;
    }
  } else {
    kText("That was the last round.", 16, y, largeBoldFont, false); y += 44;
  }
  kFill(16, y, W - 32, 1, true); y += 12;
  kText("Scores", 16, y, boldFont, false); y += 28;
  { Coord x = 24;
    for (i = 0; i < npers; i++) {
      if (pers[i].seat < 1) continue;
      StrPrintF(t, "%s %d", pers[i].name, pers[i].score);
      if (x + kTextW(t, largeFont) > W - 16) { x = 24; y += 34; }
      kText(t, x, y, largeFont, false); x += kTextW(t, largeFont) + 24;
    }
  }
  (void)k;
  kTextC(tmsg[0] ? tmsg : "The phones hold the buttons.", W / 2, H - 98, stdFont);
  b = kAdd(B_CODE, "Join code", 24, H - 64, (W - 64) / 2, 48);
  kDrawButton(b, boldFont);
  b = kAdd(B_END, pphase == 3 ? "Back to the games" : "End game", 40 + (W - 64) / 2, H - 64, (W - 64) / 2, 48);
  b->on = pphase == 3; kDrawButton(b, boldFont);
}
// Chess: the pieces as pixel art. White is an outline, black is solid; dark squares are dotted. White plays from below.
static const char *const PIECES[6][11] = {
  { "...........", "...........", "....###....", "...#####...", "...#####...", "....###....", "....###....", "...#####...", "..#######..", "..#######..", "..........." },   // pawn
  { "...........", "...##......", "...#####...", "..##.####..", ".#########.", ".###.#####.", "....######.", "...######..", "..########.", "..########.", "..........." },   // knight
  { "...........", ".....#.....", "....##.....", "...##..#...", "...#..##...", "...#####...", "....###....", "....###....", "..#######..", "..#######..", "..........." },   // bishop
  { "...........", "..##.#.##..", "..#######..", "...#####...", "...#####...", "...#####...", "...#####...", "..#######..", ".#########.", ".#########.", "..........." },   // rook
  { "...........", ".#...#...#.", ".##.###.##.", ".##.###.##.", ".#########.", "..#######..", "...#####...", "...#####...", "..#######..", ".#########.", "..........." },   // queen
  { "...........", ".....#.....", "....###....", ".....#.....", "..##.#.##..", ".#########.", ".#########.", "..#######..", "...#####...", "..#######..", "..........." },   // king
};
static void piece(Int16 k, Boolean white, Coord x, Coord y, Coord u) {
  Int16 r, c, dr, dc;
  const char *const *m = PIECES[k];
  for (r = 0; r < 11; r++) for (c = 0; c < 11; c++) {   // a white rim round the piece, so that it stands on a dotted square
    Boolean on = m[r][c] == '#', near = false, inner = on;
    for (dr = -1; dr <= 1; dr++) for (dc = -1; dc <= 1; dc++) {
      Boolean p = r + dr >= 0 && r + dr < 11 && c + dc >= 0 && c + dc < 11 && m[r + dr][c + dc] == '#';
      if (p) near = true;
      if (!p && !(dr && dc)) inner = false;
    }
    if (near) kFill(x + c * u, y + r * u, u, u, on && (!white || !inner));
  }
}
static void drawChess(Coord top, Coord side) {
  static const char ORDER[] = "pnbrqk";
  Coord cell = (W - 32) / 8, gx, r, c, x, y, u;
  if (cell * 8 > side) cell = side / 8;
  u = cell / 11 > 1 ? cell / 11 : 1;
  gx = (W - cell * 8) / 2;
  kFill(gx - 3, top - 3, cell * 8 + 6, cell * 8 + 6, true);
  kFill(gx, top, cell * 8, cell * 8, false);
  for (r = 0; r < 8; r++) for (c = 0; c < 8; c++) {
    Coord cx = gx + c * cell, cy = top + r * cell;
    char v = r < nbrows && (Int16)StrLen(brows[r]) > c ? brows[r][c] : '.';
    const char *at;
    if ((r + c) % 2) for (y = 2; y < cell - 1; y += 5) for (x = 2 + (y / 5 % 2) * 2; x < cell - 1; x += 5) kFill(cx + x, cy + y, 2, 2, true);
    if (lastMove[0] == r * 8 + c || lastMove[1] == r * 8 + c) kFrame(cx + 1, cy + 1, cell - 2, cell - 2, 2);
    at = v != '.' ? StrChr(ORDER, v | 32) : NULL;
    if (at) piece((Int16)(at - ORDER), v >= 'A' && v <= 'Z', cx + (cell - 11 * u) / 2, cy + (cell - 11 * u) / 2, u);
  }
}
static void drawBoard(void) {
  KButton *b;
  Coord y = KTITLE + 10, x, top, cell, side, gx, i, r, c;
  char s[2] = { 0, 0 }, t[90];
  Boolean fr4 = !StrCompare(game, "fourrow"), chess = !StrCompare(game, "chess");
  // who plays: a marker before the name of the one to move; Tilewords adds the scores
  x = 16;
  for (i = 0; i < npers; i++) {
    if (pers[i].seat < 1 || ((fr4 || chess) && pers[i].seat > 2)) continue;
    StrPrintF(t, "%s%s%s", turn == pers[i].seat && !over ? "> " : "", pers[i].name, "");
    if (!fr4 && !chess) { char sc[16]; StrPrintF(sc, "  %d", pers[i].score); StrCat(t, sc); }
    kText(t, x, y, boldFont, false);
    x += kTextW(t, boldFont) + 28;
    if (x > W - 120) { x = 16; y += 28; }
  }
  if (fr4) { StrPrintF(t, "Solid: %s     Ring: %s", seatName(1), seatName(2)); kTextC(t, W / 2, y + 26, stdFont); }
  if (chess) { StrPrintF(t, "White: %s     Black: %s", seatName(1), seatName(2)); kTextC(t, W / 2, y + 26, stdFont); }
  top = y + (fr4 || chess ? 56 : 36);
  side = H - 110 - top;                     // the board's square: what is left above the button
  if (chess) drawChess(top, side);
  else if (fr4) {
    cell = (W - 40) / 7; if (cell * 6 > side) cell = side / 6;
    gx = (W - cell * 7) / 2;
    kFill(gx - 4, top - 4, cell * 7 + 8, cell * 6 + 8, true);
    kFill(gx - 1, top - 1, cell * 7 + 2, cell * 6 + 2, false);
    for (r = 0; r < nbrows && r < 6; r++) for (c = 0; c < 7; c++) {
      Coord cx = gx + c * cell, cy = top + r * cell, m = cell / 8;
      char v = brows[r][c];
      if (v == '1') kFill(cx + m, cy + m, cell - 2 * m, cell - 2 * m, true);                       // first player: solid
      else if (v == '2') { kFill(cx + m, cy + m, cell - 2 * m, cell - 2 * m, true); kFill(cx + m + 5, cy + m + 5, cell - 2 * m - 10, cell - 2 * m - 10, false); }   // second: ring
      else kFill(cx + cell / 2 - 2, cy + cell / 2 - 2, 4, 4, true);
    }
  } else {
    cell = (W - 24) / 15; if (cell * 15 > side) cell = side / 15;
    gx = (W - cell * 15) / 2;
    kFill(gx - 2, top - 2, cell * 15 + 4, cell * 15 + 4, true);
    kFill(gx, top, cell * 15, cell * 15, false);
    for (r = 0; r < nbrows && r < 15; r++) for (c = 0; c < 15; c++) {
      Coord cx = gx + c * cell, cy = top + r * cell;
      s[0] = brows[r][c];
      if (s[0] != '.' && s[0]) { kFill(cx + 1, cy + 1, cell - 2, cell - 2, true); kFill(cx + 3, cy + 3, cell - 6, cell - 6, false); kText(s, cx + (cell - kTextW(s, boldFont)) / 2, cy + (cell - 14) / 2, boldFont, false); }
      else if (r == 7 && c == 7) kFill(cx + cell / 2 - 3, cy + cell / 2 - 3, 6, 6, true);
      else {   // a premium square: a small dot for a letter (bigger = triple), a 2 or a 3 for a word; a plain square is a speck
        char pm = premAt(r, c);
        if (pm == 'l') kFill(cx + cell / 2 - 2, cy + cell / 2 - 2, 4, 4, true);
        else if (pm == 't') kFill(cx + cell / 2 - 4, cy + cell / 2 - 4, 8, 8, true);
        else if (pm == 'D' || pm == 'W') { char dg[2] = { pm == 'D' ? '2' : '3', 0 }; kText(dg, cx + (cell - kTextW(dg, boldFont)) / 2, cy + (cell - 22) / 2, boldFont, false); }
        else kFill(cx + cell / 2 - 1, cy + cell / 2 - 1, 2, 2, true);
      }
    }
    if (hintStr[0]) {   // letters laid down but not played yet: a thick frame, no fill
      const char *q = hintStr;
      while (*q) {
        Int16 hr = 0, hc = 0;
        char hl[2] = { 0, 0 };
        while (*q >= '0' && *q <= '9') hr = hr * 10 + (*q++ - '0');
        if (*q == ',') q++;
        while (*q >= '0' && *q <= '9') hc = hc * 10 + (*q++ - '0');
        if (*q == ',') q++;
        hl[0] = *q ? *q++ : 0;
        if (*q == ';') q++;
        if (hr < 15 && hc < 15 && hl[0]) {
          Coord cx = gx + hc * cell, cy = top + hr * cell;
          kFill(cx, cy, cell, cell, true); kFill(cx + 3, cy + 3, cell - 6, cell - 6, false);
          kText(hl, cx + (cell - kTextW(hl, boldFont)) / 2, cy + (cell - 22) / 2, boldFont, false);
        }
      }
    }
    if (nbrows > 0) { UInt16 n = 0; for (r = 0; r < nbrows; r++) for (c = 0; brows[r][c]; c++) if (brows[r][c] != '.') n++; if (!n) kTextC("The first word covers the star.", W / 2, top + cell * 15 + 10, stdFont); }
  }
  if (hintStr[0] && !over) { StrPrintF(t, "%s is laying letters ...", seatName(hintSeat)); kTextC(t, W / 2, H - 98, stdFont); }
  else kTextC(over ? (tmsg[0] ? tmsg : "Game over") : (tmsg[0] ? tmsg : chk ? "Check" : "Waiting for the next move"), W / 2, H - 98, chk && !over ? largeBoldFont : stdFont);
  b = kAdd(B_CODE, "Join code", 24, H - 64, (W - 64) / 2, 48);
  kDrawButton(b, boldFont);
  b = kAdd(B_END, over ? "Back to the games" : "End game", 40 + (W - 64) / 2, H - 64, (W - 64) / 2, 48);
  b->on = over; kDrawButton(b, boldFont);
}

// the lobby: the join code on the left (on top when the screen is upright), who is at the table, and the games, the ones the phones
// voted for most first. Start asks for the language here; the phones only join and vote.
static const char *GNAME[NGAMES] = { "Four in a Row", "Tilewords", "Tell me more", "Most likely to", "Would you rather", "Imposter", "Backspin", "Chess", "Bingo" };
static const char *GSUB[NGAMES] = { "two players", "2 to 4 players", "2 to 4 players", "2 to 4 players", "2 to 4 players", "3 to 4 players", "sound on phones", "two players", "2 to 4 players" };
static const char *GKEY[NGAMES] = { "fourrow", "tilewords", "talk", "likely", "rather", "spy", "backspin", "chess", "bingo" };
static Boolean soloList, soloLang;   // playing on this Kindle alone: below, before draw()
static Boolean soloGame(Int16 g);
static Int16 minPlayers(Int16 g) { return g == 6 ? 1 : g == 5 ? 3 : 2; }
static void drawLanguage(void) {
  Coord y = KTITLE + (H - KTITLE) / 2 - 130, bw = (W - 72) / 2;
  KButton *b;
  kTextC("Which language do we play in?", W / 2, y, largeBoldFont);
  kTextC(GNAME[pickGame], W / 2, y + 44, boldFont);
  kTextC(soloLang ? "The questions are in it." : "The phones show the letters and words in it.", W / 2, y + 74, stdFont);
  b = kAdd(B_EN, "English", 24, y + 120, bw, 96); b->on = true; kDrawButton(b, largeBoldFont);
  b = kAdd(B_DE, "Deutsch", 48 + bw, y + 120, bw, 96); kDrawButton(b, largeBoldFont);
  if (pickGame == 8 && !soloLang) {   // Bingo: which kind (on this Kindle alone it is my year)
    kTextC("Find people for the squares, or tell your year?", W / 2, y + 236, stdFont);
    b = kAdd(B_PEOPLE, "People", 24, y + 266, bw, 56); b->on = bpick == 0; kDrawButton(b, boldFont);
    b = kAdd(B_YEAR, "My year", 48 + bw, y + 266, bw, 56); b->on = bpick == 1; kDrawButton(b, boldFont);
  }
  b = kAdd(B_LBACK, "Back to the games", 24, H - 64, W - 48, 48); kDrawButton(b, boldFont);
}
static const char *const KNAME[14] = { "Any", "70s", "80s", "90s", "00s", "10s", "Rock", "Pop", "Hip-Hop", "Schlager", "Deutsch", "English", "Français", "Español" };
static const char *const KKEY[14] = { "any", "70s", "80s", "90s", "00s", "10s", "rock", "pop", "hiphop", "schlager", "de", "en", "fr", "es" };
static Boolean changing;   // the genre question during a game
static void drawKinds(void) {   // Backspin: what the radio plays; years, genres, languages
  Coord y = KTITLE + (H - KTITLE) / 2 - 150;
  Int16 i;
  KButton *b;
  kTextC("What shall the radio play?", W / 2, y, largeBoldFont);
  y += 48;
  for (i = 0; i < 14; i++) {
    Int16 row = i < 6 ? 0 : i < 10 ? 1 : 2, col = i < 6 ? i : (i - 6) % 4, per = row ? 4 : 6;
    b = kAdd(B_KIND + i, KNAME[i], 24 + col * ((W - 48) / per), y + row * 64, (W - 48) / per - 6, 52);
    b->on = i == 0; kDrawButton(b, boldFont);
  }
  b = kAdd(B_LBACK, changing ? "Back to the game" : "Back to the games", 24, H - 64, W - 48, 48); kDrawButton(b, boldFont);
}
static void pixels(const char *const *rows, Int16 n, Coord x, Coord y, Coord unit) {   // pixel art, one square per mark
  Int16 i, j, k;
  for (j = 0; j < n; j++)
    for (i = 0; rows[j][i]; i = k) {   // a run of marks in one go
      for (k = i + 1; rows[j][i] != '.' && rows[j][k] && rows[j][k] != '.'; k++) ;
      if (rows[j][i] != '.') kFill(x + i * unit, y + j * unit, (k - i) * unit, unit, true);
    }
}
static void face(const char *const *f, Coord cx, Coord y, Coord unit) { pixels(f, sizeof FACE_AWAKE / sizeof *FACE_AWAKE, cx - StrLen(f[0]) * unit / 2, y, unit); }
static void drawLobby(Boolean running) {
  Boolean wide = W > H;
  Coord y = KTITLE + 10, lw = wide ? W * 2 / 5 : W, rx = wide ? lw + 14 : 16, rw = W - rx - 14, qb = wide ? H - 140 : y + (H - KTITLE) / 4;
  Int16 ord[NGAMES] = { 6, 0, 7, 8, 1, 2, 3, 4, 5 }, i, j, fit;   // Backspin first; hearts move a game up
  Coord rh;
  char t[100];
  KButton *b;
  kTextC("Scan to join", lw / 2, y, boldFont);
  drawQRIn(url, 0, lw, y + 28, qb);
  kTextC(!StrNCompare(url, "http://", 7) ? url + 7 : url, lw / 2, qb + 4, stdFont);   // without http://: it has to fit under the code
  if (wide) { Coord d; for (d = KTITLE + 8; d < H - 80; d += 8) kFill(lw, d, 1, 4, true); y = KTITLE + 10; } else y = qb + 34;
  face(npers ? FACE_AWAKE : FACE_BORED, rx + 21, y + 4, 3);
  kText("At the table", rx + 52, y, boldFont, false);
  y += 26;
  if (npers) {
    StrCopy(t, "");
    for (i = 0; i < npers; i++) {
      char c[100];
      StrPrintF(c, "%s%s%s", t, i ? ", " : "", pers[i].name);
      if (kTextW(c, largeFont) > rw - 52) { StrPrintF(c, "%s +%d", t, (Int16)(npers - i)); StrCopy(t, c); break; }
      StrCopy(t, c);
    }
    kText(t, rx + 52, y, largeFont, false);
  } else kText("Nobody yet. Scan the code.", rx + 52, y, stdFont, false);
  y += 36;
  if (running) {
    kText("A game is running.", rx, y, stdFont, false);
    b = kAdd(B_CODE, "Back to the board", rx, y + 34, rw, 48); kDrawButton(b, boldFont);
    return;
  }
  kText("Most wanted first", rx, y, boldFont, false);
  y += 28;
  for (i = 1; i < NGAMES; i++) for (j = i; j > 0 && likes[ord[j]] > likes[ord[j - 1]]; j--) { Int16 k = ord[j]; ord[j] = ord[j - 1]; ord[j - 1] = k; }
  // rows large enough to read and tap; what does not fit goes on further pages
  fit = (H - 68 - y) / 44; if (fit < 1) fit = 1;
  pages = 1; rh = 44;
  if (fit < NGAMES) {
    fit = (H - 68 - 52 - y) / 44; if (fit < 1) fit = 1;
    pages = (NGAMES + fit - 1) / fit;
  } else { fit = NGAMES; rh = (H - 68 - y) / NGAMES; if (rh > 48) rh = 48; }
  if (page >= pages) page = pages - 1;
  for (i = page * fit; i < NGAMES && i < (page + 1) * fit; i++) {
    Int16 g = ord[i];
    Coord bwid = 84, tx = rx + 30;
    pixels(GICON[g], 11, rx, y + (rh - 2 - 22) / 2, 2);
    if (rh >= 40) {
      fitText(GNAME[g], tx, y, rw - bwid - 38, boldFont);
      if (likes[g]) StrPrintF(t, "%s, %d vote%s", GSUB[g], likes[g], likes[g] == 1 ? "" : "s"); else StrCopy(t, GSUB[g]);
      fitText(t, tx, y + 19, rw - bwid - 38, stdFont);
    } else {   // one line each when the list is long: the name, and the votes when there are some
      if (likes[g]) StrPrintF(t, "%s (%d)", GNAME[g], likes[g]); else StrCopy(t, GNAME[g]);
      fitText(t, tx, y + (rh - 24) / 2, rw - bwid - 38, boldFont);
    }
    b = kAdd(B_GAME + g, npers < minPlayers(g) && soloGame(g) ? "Here" : "Start", rx + rw - bwid, y + 1, bwid, rh - 6);
    b->on = i == 0 && npers >= minPlayers(g); b->off = npers < minPlayers(g) && !soloGame(g);
    kDrawButton(b, boldFont);
    kFill(rx, y + rh - 2, rw, 1, true);
    y += rh;
  }
  if (pages > 1) {
    Coord py = H - 68 - 48;
    b = kAdd(B_PREV, "<", rx, py, 96, 44); b->off = page == 0; kDrawButton(b, largeBoldFont);
    b = kAdd(B_NEXT, ">", rx + rw - 96, py, 96, 44); b->off = page == pages - 1; kDrawButton(b, largeBoldFont);
    StrPrintF(t, "%d of %d", page + 1, pages);
    kTextC(t, rx + rw / 2, py + 12, boldFont);
  } else if (y + 24 < H - 68) { if (npers < 2) kText("Too few phones: Here plays on this Kindle.", rx, y + 2, stdFont, false); else kText("Phones heart what they want to play.", rx, y + 2, stdFont, false); }
}

static void scoreRows(Coord y, Coord step) {   // everybody, with six boxes for their cards
  Int16 i, k;
  for (i = 0; i < npers; i++, y += step) {
    Boolean up = pers[i].seat == turn && pphase < 3;
    kText(pers[i].name, 24, y, up ? largeBoldFont : largeFont, false);
    for (k = 0; k < 6; k++) {
      Coord x = W - 24 - (6 - k) * 17;
      if (k < pers[i].score) kFill(x, y + 2, 13, 17, true); else kFrame(x, y + 2, 13, 17, 2);
    }
  }
}
static void disc(Coord cx, Coord cy, Coord r, Boolean black) {   // a filled circle
  Coord y, x = r;
  for (y = 0; y <= r; y++) { while (x * x + y * y > r * r + r) x--; kFill(cx - x, cy - y, 2 * x + 1, 1, black); kFill(cx - x, cy + y, 2 * x + 1, 1, black); }
}
static void drawSong(void) {   // Backspin: who is up and how far everybody is; the sound and the choosing are on the phones
  Coord y = KTITLE + 14;
  Int16 i;
  char t[100];
  KButton *b;
  if (pphase == 3) {   // the end: the winner, the table, the last songs
    Int16 win = -1;
    for (i = 0; i < npers; i++) if (win < 0 || pers[i].score > pers[win].score) win = i;
    kFill(16, y, W - 32, 42, true);
    StrPrintF(t, "%s wins", win >= 0 ? pers[win].name : "Somebody"); kText(t, W / 2 - kTextW(t, largeBoldFont) / 2, y + 11, largeBoldFont, true);
    y += 52; scoreRows(y, 30); y += npers * 30 + 6;
    if (nsong) { kText("Songs tonight", 24, y, boldFont, false); y += 28; }
    for (i = nsong - 1; i >= 0 && y < H - 100; i--, y += 32) {   // one line each: year, title - artist
      char *q = ssong[i], *title = "", *artist = "", yr[8];
      Int16 n = 0;
      while (*q && *q != '|' && n < 7) yr[n++] = *q++;
      yr[n] = 0;
      if (*q) title = ++q;
      while (*q && *q != '|') q++;
      if (*q) artist = q + 1;
      StrNCopy(t, title, q - title < 60 ? q - title : 60); t[q - title < 60 ? q - title : 60] = 0;
      if (*artist) { StrNCat(t, " - ", sizeof t); StrNCat(t, artist, sizeof t); }
      t[sizeof t - 4] = 0;
      if (kTextW(t, stdFont) > W - 108) {   // too long for the line: cut, with dots
        for (n = StrLen(t); n > 0 && kTextW(t, stdFont) > W - 122; ) t[--n] = 0;
        StrCat(t, "...");
      }
      kText(yr, 24, y, boldFont, false); kText(t, 84, y, stdFont, false);
      kFill(24, y + 27, W - 48, 1, true);
    }
    b = kAdd(B_AGAIN, "Play again", 24, H - 64, (W - 64) / 2, 48); b->inv = true; kDrawButton(b, boldFont);
    b = kAdd(B_END, "End the game", 40 + (W - 64) / 2, H - 64, (W - 64) / 2, 48); kDrawButton(b, boldFont);
    return;
  }
  if (pphase == 0) { kTextC("Finding a song", W / 2, y, largeBoldFont); y += 28; kTextC(pprompt, W / 2, y, stdFont); y += 24; }
  else if (pphase == 1) {
    for (i = 0; i < npers; i++) if (pers[i].seat == turn) break;
    StrPrintF(t, "%s is up", i < npers ? pers[i].name : "Somebody"); kTextC(t, W / 2, y, largeBoldFont); y += 28;
  } else { kTextC(pcaught ? "Right place" : "Not there", W / 2, y, largeBoldFont); y += 28; }
  if (pphase == 2) {
    char yr[8];
    StrPrintF(yr, "%d", syear);
    if (syear) kDigits(yr, W / 2, y + 6, 36, 64, 8);
    y += 82; kTextC(stitle, W / 2, y, largeBoldFont); kTextC(sartist, W / 2, y + 26, boldFont); y += 56;
  } else {   // the record: the song is hidden
    Coord r = 64, cx = W / 2, cy = y + r + 4;
    disc(cx, cy, r, true); disc(cx, cy, 48, false); disc(cx, cy, 46, true); disc(cx, cy, 35, false); disc(cx, cy, 33, true); disc(cx, cy, 23, false);
    kText("?", cx - kTextW("?", largeBoldFont) / 2, cy - 8, largeBoldFont, false);
    y = cy + r + 8; kTextC("The song plays on your phones.", W / 2, y, stdFont); y += 24;
  }
  scoreRows(y + 6, 30);
  b = kAdd(B_CODE, "Join code", 24, H - 64, (W - 80) / 3, 48); kDrawButton(b, boldFont);
  b = kAdd(B_GENRE, "Genre", 40 + (W - 80) / 3, H - 64, (W - 80) / 3, 48); kDrawButton(b, boldFont);
  b = kAdd(B_END, "End", 56 + 2 * (W - 80) / 3, H - 64, (W - 80) / 3, 48); kDrawButton(b, boldFont);
}
static void draw(void);
// ---- On this Kindle alone: no Wi-Fi, no phones. Joining stays the main way (Start the table); these are for when nobody
// has a phone at hand. The questions are the server's (party.h, talk.h, copied next to this file when it is built).
// Four in a Row and Backspin have apps of their own, which this starts.
#define B_SOLO   70   // + a game: on this Kindle (the list, or a Start in the lobby with too few phones)
#define B_ALONE  79   // the start screen: Play on this Kindle
#define B_SNEXT  80
#define B_SEND   81
#define B_SDECK  82
#define B_SSHOW  83
#define B_SHIDE  84
#define B_SWHO   85
#define B_SAGAIN 86
#define B_SN     90   // + 3..8: how many play Imposter
#define B_SQ    100   // + 0..15: a square of the Bingo card
static Int16 solo = -1, slang;   // the game played here (an index of GNAME), the language of its questions
static Boolean soloList, soloLang;   // the list of games for here; the language question for one of them
static char snote[80];
static Int16 sord[TALK_DECKS * TALK_PER], sno, slen, sdeck = -1;   // the order of the questions and where we are
static Int16 sn = 4, si, simp, sstep;   // Imposter: players, whose turn to look, the imposter, the step
static Int16 scard[16], sdrawn; static UInt16 smark; static Boolean sbingo;   // Bingo: the card (questions), how many are drawn, the ticks
static Boolean soloGame(Int16 g) { return g != 1 && g != 7; }   // Tilewords and Chess need the phones
static void shuffle(Int16 *a, Int16 n) { Int16 i; for (i = 0; i < n; i++) a[i] = i; for (i = n - 1; i > 0; i--) { Int16 j = (Int16)(SysRandom(0) % (UInt32)(i + 1)), t = a[i]; a[i] = a[j]; a[j] = t; } }
static void soloOrder(void) {   // a fresh order, the questions do not come twice until all have come
  Int16 i;
  (void)BINGO_T;
  if (solo == 2) {
    if (sdeck < 0) { slen = TALK_DECKS * TALK_PER; shuffle(sord, slen); }
    else { slen = TALK_PER; shuffle(sord, slen); for (i = 0; i < slen; i++) sord[i] += sdeck * TALK_PER; }
  } else { slen = solo == 3 ? LIKELY_N : solo == 4 ? RATHER_N : solo == 5 ? SPY_N : YEAR_N; shuffle(sord, slen); }
  sno = 0;
}
static void soloNext(void) { if (++sno >= slen) soloOrder(); }
static Boolean bgLine(void) {
  static const UInt8 L[10][4] = { {0,1,2,3},{4,5,6,7},{8,9,10,11},{12,13,14,15},{0,4,8,12},{1,5,9,13},{2,6,10,14},{3,7,11,15},{0,5,10,15},{3,6,9,12} };
  Int16 k, i;
  for (k = 0; k < 10; k++) { for (i = 0; i < 4 && (smark >> L[k][i] & 1); i++) continue; if (i == 4) return true; }
  return false;
}
static Boolean bgDrawn(Int16 q) { Int16 i; for (i = 0; i < sdrawn; i++) if (sord[i] == q) return true; return false; }
static void soloStart(Int16 g, Int16 lang) {
  solo = g; slang = lang; soloList = soloLang = false; snote[0] = 0;
  soloOrder();
  if (g == 5) sstep = 0;
  if (g == 8) { Int16 k[YEAR_N], i; shuffle(k, YEAR_N); for (i = 0; i < 16; i++) scard[i] = k[i]; sdrawn = 1; smark = 0; sbingo = false; }
}
static void openApp(UInt32 creator, const char *name) {   // the game's own app; it comes back to the launcher
  LocalID id; UInt16 card; DmSearchStateType st;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, creator, true, &card, &id) != errNone) { StrPrintF(snote, "Get %s from App Shelf first.", name); soloList = true; return; }
  SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static void soloPick(Int16 g) {   // a game for here: the two with an app start it, the others ask the language first
  if (g == 0) openApp('F4Rw', "Four in a Row");
  else if (g == 6) openApp('Kbsp', "Backspin");
  else { pickGame = g; soloLang = true; soloList = false; }
}
static void drawSoloList(void) {
  static const Int16 ord[7] = { 2, 3, 4, 5, 8, 0, 6 };
  static const char *const SUB[NGAMES] = { "its own app: you and the Kindle, or two", "", "a question to talk about, pass it on", "everybody points at somebody", "hands up for one side",
    "pass the Kindle round, find who has another word", "its own app, with live radio", "", "my year: one card for everybody" };
  Coord y = KTITLE + 10, rh = 44, bwid = 84;
  Int16 i;
  KButton *b;
  kTitle("On this Kindle", NULL);
  kText(snote[0] ? snote : "No phones? Play here, passed around.", 16, y, boldFont, false); y += 30;
  if (H - 72 - y < 7 * rh) rh = (H - 72 - y) / 7;
  for (i = 0; i < 7; i++) {
    Int16 g = ord[i];
    pixels(GICON[g], 11, 16, y + (rh - 2 - 22) / 2, 2);
    fitText(GNAME[g], 46, y, W - 46 - bwid - 24, boldFont);
    if (rh >= 40) fitText(SUB[g], 46, y + 19, W - 46 - bwid - 24, stdFont);
    b = kAdd(B_SOLO + g, "Start", W - 16 - bwid, y + 1, bwid, rh - 6); kDrawButton(b, boldFont);
    kFill(16, y + rh - 2, W - 32, 1, true);
    y += rh;
  }
  b = kAdd(B_LBACK, "Back", 24, H - 64, W - 48, 48); kDrawButton(b, boldFont);
}
static void soloButtons(const char *go, Boolean goOff) {   // the bottom row: End, and the one thing to do next
  Coord bw = (W - 64) / 2;
  KButton *b = kAdd(B_SEND, "End", 24, H - 64, bw, 48); kDrawButton(b, boldFont);
  b = kAdd(B_SNEXT, go, 40 + bw, H - 64, bw, 48); b->on = !goOff; b->off = goOff; kDrawButton(b, boldFont);
}
static void drawSolo(void) {
  static char lab[48], t[160];
  Coord y = KTITLE + 14, bw = (W - 64) / 2;
  KButton *b;
  if (solo == 2) {   // Tell me more: the card, big; the deck can change
    Int16 c = sord[sno], d = c / TALK_PER;
    kTitle("Tell me more", "on this Kindle");
    y = frameText(TALK_DECK[slang][d], TALK_Q[slang][d][c % TALK_PER], y);
    if (y + 24 < H - 124) kText("Read it out and answer. Then pass the Kindle on.", 16, y, stdFont, false);
    StrPrintF(lab, "Deck: %s", sdeck < 0 ? (slang ? "alle" : "all") : TALK_DECK[slang][sdeck]);
    b = kAdd(B_SDECK, lab, 24, H - 124, W - 48, 48); kDrawButton(b, boldFont);
    soloButtons("Next card", false);
  } else if (solo == 3) {
    kTitle("Most likely to", "on this Kindle");
    y = frameText(slang ? "Wer w\xc3\xbcrde am ehesten \xe2\x80\xa6" : "Who is most likely to \xe2\x80\xa6", LIKELY_T[slang][sord[sno]], y);
    if (y + 50 < H - 64) { kText("On three, everybody points at somebody.", 16, y, boldFont, false); y += 26;
      kText("Whoever gets the most fingers says why not.", 16, y, stdFont, false); }
    soloButtons("Next question", false);
  } else if (solo == 4) {
    char *o;
    StrNCopy(t, RATHER_T[slang][sord[sno]], sizeof t - 1); t[sizeof t - 1] = 0;
    o = StrChr(t, '|'); if (o) *o++ = 0; else o = t;
    kTitle("Would you rather", "on this Kindle");
    y = frameText(slang ? "Was w\xc3\xa4re dir lieber?" : "Would you rather", t, y);
    y = frameText(slang ? "oder" : "or", o, y);
    if (y + 24 < H - 64) kText("Hands up for the first, then for the second.", 16, y, stdFont, false);
    soloButtons("Next question", false);
  } else if (solo == 5) {   // Imposter: the word goes round, one player has another
    char *w, *odd;
    StrNCopy(t, SPY_T[slang][sord[sno]], sizeof t - 1); t[sizeof t - 1] = 0;
    w = StrChr(t, '|'); *w++ = 0; odd = StrChr(w, '|'); *odd++ = 0;
    kTitle("Imposter", "on this Kindle");
    if (sstep == 0) {
      Int16 n;
      kTextC("How many play?", W / 2, y + 10, largeBoldFont);
      kTextC("Everybody gets the same word, except one.", W / 2, y + 52, stdFont);
      for (n = 3; n <= 8; n++) {
        static char nl[6][3];
        Int16 k = n - 3; Coord cw = (W - 48 - 2 * 12) / 3;
        StrPrintF(nl[k], "%d", n);
        b = kAdd(B_SN + n, nl[k], 24 + (k % 3) * (cw + 12), y + 96 + (k / 3) * 76, cw, 64); b->on = n == sn; kDrawButton(b, largeBoldFont);
      }
      soloButtons("Deal the words", false);
    } else if (sstep == 1) {
      StrPrintF(lab, "Player %d of %d", si + 1, sn);
      kTextC(lab, W / 2, y + 40, largeBoldFont);
      kTextC("Take the Kindle. Nobody else looks.", W / 2, y + 90, stdFont);
      b = kAdd(B_SSHOW, "Show my word", 24, y + 140, W - 48, 64); b->on = true; kDrawButton(b, largeBoldFont);
      b = kAdd(B_SEND, "End", 24, H - 64, W - 48, 48); kDrawButton(b, boldFont);
    } else if (sstep == 2) {
      StrPrintF(lab, "Player %d", si + 1);
      kText(lab, 16, y, boldFont, false); y += 30;
      y = frameText(t, si == simp ? odd : w, y);
      kText("Remember it, then hide it.", 16, y, stdFont, false);
      b = kAdd(B_SHIDE, si + 1 < sn ? "Hide and pass on" : "Hide: everybody has one", 24, H - 64, W - 48, 48); b->on = true; kDrawButton(b, boldFont);
    } else if (sstep == 3) {
      kText("Everybody has a word.", 16, y, largeBoldFont, false); y += 44;
      kText("Player 1 begins: in turn, say one word", 16, y, stdFont, false); y += 24;
      kText("that fits. Not too clear: one of you", 16, y, stdFont, false); y += 24;
      kText("has another word and should not notice.", 16, y, stdFont, false); y += 36;
      kText("Then, on three, point at the imposter.", 16, y, boldFont, false);
      b = kAdd(B_SWHO, "Show the imposter", 24, H - 124, W - 48, 48); b->on = true; kDrawButton(b, boldFont);
      b = kAdd(B_SEND, "End", 24, H - 64, W - 48, 48); kDrawButton(b, boldFont);
    } else {
      StrPrintF(lab, "Player %d", simp + 1);
      y = frameText("The imposter was", lab, y);
      StrPrintF(lab, "Everybody: %s", w); kText(lab, 16, y, largeFont, false); y += 34;
      StrPrintF(lab, "Imposter: %s", odd); kText(lab, 16, y, largeFont, false);
      b = kAdd(B_SAGAIN, "New round", 40 + bw, H - 64, bw, 48); b->on = true; kDrawButton(b, boldFont);
      b = kAdd(B_SEND, "End", 24, H - 64, bw, 48); kDrawButton(b, boldFont);
    }
  } else if (solo == 8) {   // Bingo, my year: one card for everybody; a drawn question that somebody tells about is ticked
    char ln[4][64]; Int16 n, k, r, c, cur = sord[sdrawn - 1], lines;
    Coord top, gw, gh, cw, ch, lh;
    StrPrintF(lab, "question %d of %d", sdrawn, YEAR_N);
    kTitle("Bingo", lab);
    y = KTITLE + 8;
    n = wrapText(YEAR_T[slang][cur], W - 32, largeBoldFont, ln, 2);
    for (k = 0; k < n; k++) { kText(ln[k], 16, y, largeBoldFont, false); y += 30; }
    kText(sbingo ? "Bingo! Four in a line." : "On the card? Who has a story tells it, then tap it.", 16, y + 2, sbingo ? boldFont : stdFont, false);
    top = y + 30; gw = W - 32; gh = H - 76 - top; cw = (gw - 3 * 6) / 4; ch = (gh - 3 * 6) / 4;
    { FontID old = FntSetFont(stdFont); lh = FntLineHeight(); FntSetFont(old); }
    lines = (ch - 8) / lh; if (lines > 4) lines = 4; if (lines < 1) lines = 1;
    for (r = 0; r < 4; r++) for (c = 0; c < 4; c++) {
      Int16 i = r * 4 + c, q = scard[i]; Boolean on = smark >> i & 1, open = bgDrawn(q);
      Coord x = 16 + c * (cw + 6), yy = top + r * (ch + 6), m = q == cur && !on ? 4 : open || on ? 2 : 1;
      kFill(x, yy, cw, ch, true);
      if (!on) kFill(x + m, yy + m, cw - 2 * m, ch - 2 * m, false);
      n = wrapText(YEAR_T[slang][q], cw - 10, stdFont, ln, lines);
      for (k = 0; k < n; k++) kText(ln[k], x + 5, yy + 4 + k * lh, stdFont, on);
      kAdd(B_SQ + i, "", x, yy, cw, ch);
    }
    soloButtons(sdrawn < YEAR_N ? "Next question" : "No questions left", sdrawn >= YEAR_N);
  }
}
static Boolean soloTap(KButton *b) {   // true: the tap was for the game played here
  if (!b) return false;
  if (b->id == B_SEND) { solo = -1; pickGame = -1; soloList = true; draw(); return true; }
  if (solo == 5) {
    if (b->id >= B_SN + 3 && b->id <= B_SN + 8) { sn = b->id - B_SN; draw(); return true; }
    if (b->id == B_SNEXT || b->id == B_SAGAIN) { if (b->id == B_SAGAIN) soloNext(); simp = (Int16)(SysRandom(0) % (UInt32)sn); si = 0; sstep = 1; draw(); return true; }
    if (b->id == B_SSHOW) { sstep = 2; draw(); return true; }
    if (b->id == B_SHIDE) { if (++si >= sn) sstep = 3; else sstep = 1; draw(); return true; }
    if (b->id == B_SWHO) { sstep = 4; draw(); return true; }
    return false;
  }
  if (solo == 8) {
    if (b->id >= B_SQ && b->id < B_SQ + 16) { Int16 i = b->id - B_SQ; if (bgDrawn(scard[i]) && !sbingo) { smark ^= 1 << i; sbingo = bgLine(); draw(); } return true; }
    if (b->id == B_SNEXT && sdrawn < YEAR_N) { sdrawn++; draw(); return true; }
    return false;
  }
  if (b->id == B_SDECK && solo == 2) { sdeck = sdeck >= TALK_DECKS - 1 ? -1 : sdeck + 1; soloOrder(); draw(); return true; }
  if (b->id == B_SNEXT) { soloNext(); draw(); return true; }
  return false;
}

static void draw(void) {
  KButton *b;
  Coord y;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (solo >= 0) { drawSolo(); return; }
  if (soloLang) { kTitle("On this Kindle", NULL); drawLanguage(); return; }
  if (soloList) { drawSoloList(); return; }
  if (changing && !StrCompare(game, "backspin") && pphase < 3) { kTitle("Backspin", NULL); drawKinds(); }
  else if (playing() && !codeView && !wifiPage) {
    char hd[60];
    Boolean party = !StrCompare(game, "likely") || !StrCompare(game, "rather") || !StrCompare(game, "spy");
    if (!StrCompare(game, "backspin")) {
      StrPrintF(hd, pphase == 3 ? "%d rounds" : "Round %d", pround);
      kTitle("Backspin", hd);
      drawSong();
      return;
    }
    if (!StrCompare(game, "bingo")) {
      if (bmode) StrPrintF(hd, "my year, question %d", pround); else StrCopy(hd, "people");
      kTitle("Bingo", hd);
      drawBingo();
      return;
    }
    if (party) {
      StrPrintF(hd, "round %d of %d", pround, prounds);
      kTitle(!StrCompare(game, "likely") ? "Most likely to" : !StrCompare(game, "rather") ? "Would you rather" : "Imposter", hd);
      drawParty();
      return;
    }
    if (over) StrCopy(hd, "game over"); else StrPrintF(hd, !StrCompare(game, "talk") ? "%s is up" : "%s to move", seatName(turn));
    kTitle(!StrCompare(game, "fourrow") ? "Four in a Row" : !StrCompare(game, "talk") ? "Tell me more" : !StrCompare(game, "chess") ? "Chess" : "Tilewords", hd);
    if (!StrCompare(game, "talk")) drawTalk(); else drawBoard();
    return;
  }
  kTitle("NoBoredGames", tableOn ? "table is on" : "");
  y = KTITLE + 10;
  if (wifiPage && wifi[0] && wpass[0]) {   // the Wi-Fi code: a phone camera offers to join the network
    char s[200], a[80], p[160];
    escapeInto(a, sizeof a, wifi); escapeInto(p, sizeof p, wpass);
    StrPrintF(s, "WIFI:T:WPA;S:%s;P:%s;;", a, p);
    kTextC("Join the Wi-Fi first", W / 2, y, boldFont);
    drawQR(s, y + 34, H - 150);
    { char t[60]; StrPrintF(t, "Network: %s", wifi); kTextC(t, W / 2, H - 138, stdFont); }
    kTextC("Point the phone camera at the code.", W / 2, H - 112, stdFont);
    b = kAdd(B_BACK, "Back to the game code", 24, H - 64, W - 48, 48);
    kDrawButton(b, boldFont);
    return;
  }
  if (startedAt && !tableOn) {   // asked, games.sh has not answered yet: say so at once, the answer follows in a moment
    face(FACE_SLEEP, W / 2, y + 12, 5);
    kTextC("Starting the table ...", W / 2, y + 90, boldFont);
    kTextC("The code appears in a moment.", W / 2, y + 126, stdFont);
    return;
  }
  if (tableOn) {
    if (pickGame >= 0 && !playing()) (pickGame == 6 ? drawKinds() : drawLanguage()); else drawLobby(playing() && codeView);
  } else {
    Coord u = W / 70 > 4 ? W / 70 : 4, gap = H > 500 ? 24 : 8;
    if (H < 420) u = 3;
    pixels(WORD1, 7, W / 2 - StrLen(WORD1[0]) * u / 2, y + gap, u);
    pixels(WORD2, 7, W / 2 - StrLen(WORD2[0]) * u / 2, y + gap + 9 * u, u);
    y += gap + 16 * u + gap;
    face(FACE_BORED, W / 2, y, u);
    y += 14 * u + gap;
    kTextC("Play with other people", W / 2, y, boldFont);
    kTextC("This Kindle is the table. Phones on", W / 2, y + 28, stdFont);
    kTextC("the same Wi-Fi scan a code and play.", W / 2, y + 50, stdFont);
    if (note[0]) kTextC(note, W / 2, y + 80, boldFont);
  }
  if (tableOn && pickGame >= 0 && !playing()) return;   // the language question has its own back button
  if (tableOn) {   // two buttons in a row: the Wi-Fi code and Stop
    b = kAdd(B_WIFI, wifi[0] ? (wpass[0] ? "Wi-Fi code" : "Wi-Fi: password") : "Wi-Fi code", 24, H - 64, (W - 64) / 2, 48); kDrawButton(b, boldFont);
    b = kAdd(B_POWER, "Stop the table", 40 + (W - 64) / 2, H - 64, (W - 64) / 2, 48); kDrawButton(b, boldFont);
  } else {
    b = kAdd(B_ALONE, "On this Kindle", 24, H - 64, (W - 64) / 2, 48); kDrawButton(b, boldFont);   // no phones: played here
    b = kAdd(B_POWER, "Start the table", 40 + (W - 64) / 2, H - 64, (W - 64) / 2, 48); b->on = true; kDrawButton(b, boldFont);
  }
}

static Boolean changed(void) {   // e-ink: draw again only when games.sh or the server wrote something new
  char *st = readAll(BASE "/state"), *tb = readAll(BASE "/table"), sg[24];
  Boolean diff = (st ? StrCompare(st, shown) : (shown[0] != 0)) != 0;
  if (tb) StrPrintF(sg, "%lx", tableSig(tb)); else sg[0] = 0;
  if (StrCompare(sg, shownTable)) diff = true;
  if (st) MemPtrFree(st);
  if (tb) MemPtrFree(tb);
  return diff;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  { language_t *ul = LanguageInit(langUTF8); if (ul) LanguageSelect(ul); }
  SysRandom(TimGetTicks());
  load();
  loadTable();
  loadPass();
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, startedAt ? SysTicksPerSecond() / 4 : 2 * SysTicksPerSecond());   // quick polls while a start is on its way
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
    if (e.eType == nilEvent) {
      if (startedAt && TimGetTicks() - startedAt > 20 * SysTicksPerSecond()) { startedAt = 0; if (!changed()) { draw(); continue; } }   // nothing came: stop waiting
      if (changed()) { load(); loadTable(); if (tableOn || note[0]) startedAt = 0; if (solo < 0 && !soloList && !soloLang) draw(); }   // a game here is not redrawn for the phones
      continue;
    }
    if (e.eType == penDownEvent) {
      KButton *b = kHit(e.screenX, e.screenY);
      if (solo >= 0) { soloTap(b); continue; }
      if (b && b->id == B_ALONE) { soloList = true; snote[0] = 0; draw(); continue; }
      if (soloList && b && b->id >= B_SOLO && b->id < B_SOLO + NGAMES) { soloPick(b->id - B_SOLO); draw(); continue; }
      if (soloList && b && b->id == B_LBACK) { soloList = false; draw(); continue; }
      if (soloLang && b && (b->id == B_EN || b->id == B_DE)) { soloStart(pickGame, b->id == B_DE); pickGame = -1; draw(); continue; }
      if (soloLang && b && b->id == B_LBACK) { soloLang = false; pickGame = -1; soloList = true; draw(); continue; }
      if (b && b->id == B_POWER) {
        if (tableOn) ask("off\n");
        else { ask("on\n"); startedAt = TimGetTicks(); if (!startedAt) startedAt = 1; draw(); }
      }
      else if (b && b->id == B_BACK) { wifiPage = false; draw(); }
      else if (b && b->id == B_END) { ask("game none\n"); pickGame = -1; }   // the table answers with the lobby
      else if (b && b->id >= B_GAME && b->id < B_GAME + NGAMES) {
        Int16 g = b->id - B_GAME;
        if (npers < minPlayers(g) && soloGame(g)) { soloPick(g); draw(); }   // too few phones: on this Kindle
        else if (npers >= minPlayers(g)) { if (g == 0 || g == 7) { char l[32]; StrPrintF(l, "game %s en\n", GKEY[g]); ask(l); } else { pickGame = g; draw(); } }   // the others ask which language
      }
      else if (b && (b->id == B_EN || b->id == B_DE) && pickGame >= 0) {
        char l[40];
        if (pickGame == 8) StrPrintF(l, "game %s %s %d\n", GKEY[pickGame], b->id == B_EN ? "en" : "de", bpick);
        else StrPrintF(l, "game %s %s\n", GKEY[pickGame], b->id == B_EN ? "en" : "de");
        ask(l); pickGame = -1;
      }
      else if (b && (b->id == B_PEOPLE || b->id == B_YEAR) && pickGame == 8) { bpick = b->id == B_YEAR; draw(); }
      else if (b && (b->id == B_PREV || b->id == B_NEXT)) { if (!b->off) { page += b->id == B_NEXT ? 1 : -1; draw(); } }
      else if (b && b->id == B_GENRE) { changing = true; draw(); }
      else if (b && b->id >= B_KIND && b->id < B_KIND + 14 && changing) {
        char l[32];
        StrPrintF(l, "game backspin to-%s\n", KKEY[b->id - B_KIND]);
        ask(l); changing = false; draw();
      }
      else if (b && b->id == B_LBACK && changing) { changing = false; draw(); }
      else if (b && b->id >= B_KIND && b->id < B_KIND + 14 && pickGame == 6) {
        char l[32];
        StrPrintF(l, "game backspin %s\n", KKEY[b->id - B_KIND]);
        ask(l); pickGame = -1;
      }
      else if (b && b->id == B_LBACK) { pickGame = -1; draw(); }
      else if (b && b->id == B_AGAIN) { ask("game backspin again\n"); }   // the same genre
      else if (b && b->id == B_CODE) { codeView = !codeView; draw(); }
      else if (b && b->id == B_WIFI && wifi[0]) {
        if (!wpass[0]) {   // once: it is kept on this Kindle (PALM/Games/wifi) and nowhere else
          char t[72] = "";
          if (dialogText("Wi-Fi password", t, 63) && t[0]) { UInt32 n = StrLen(t); kWriteFile(BASE, BASE "/wifi", t, n); loadPass(); }
        }
        if (wpass[0]) wifiPage = true;
        draw();
      }
      continue;
    }
    if (e.eType == keyDownEvent && pages > 1 && !playing() && pickGame < 0 && (e.data.keyDown.chr == vchrPageUp || e.data.keyDown.chr == vchrPageDown)) {
      Int16 to = page + (e.data.keyDown.chr == vchrPageDown ? 1 : -1);
      if (to >= 0 && to < pages) { page = to; draw(); }
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == forgetCmd) { VFSFileDelete(vol, BASE "/wifi"); wpass[0] = 0; wifiPage = false; }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
