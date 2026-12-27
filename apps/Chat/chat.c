// Chat: every message in one list: XMPP, Matrix, bitchat's places and your radio mesh (meshsvc.h; set up in Mesh), as Pidgin does with several accounts. The app only reads and writes /PALM/Chat;
// chat.sh and its helpers talk to the servers (docs/CHAT.md). Each service has a folder with the same files:
//   status    "ok me|show|note", "setup", "busy ..." or "error: ..."
//   convs     id|name|when|unread|room|show|last|seconds        newest first
//   roster    id|name|group|show|status|unread
//   chat      id|name|room|show|status, then when|i or o|who|text, newest last
//   request   "open ID", "close", "send ID TEXT", "add ID", "join ID", "leave ID", "status o|a|d"
// "active" exists while the app is open. The screens are made of kchat.h, as Mesh's are (design/LANGUAGE.md, pattern 25).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../kchat.h"
#include "../tz.h"
#include "../emoji.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define DIR "/PALM/Chat"
#define NSVC 3           // the services with a folder of their own
#define MESH NSVC        // and the radio mesh, read from PALM/Mesh
#define MAXCV 200
#define MAXPP 300
#define MAXMS 101
#define MAXPC 260          // bubbles: a long message is shown as several
#define PIECE 10           // lines of one bubble
#define PAGERH 40

static const char *svcDir[NSVC] = { "xmpp", "matrix", "bitchat" };
static const char *svcName[NSVC + 1] = { "XMPP", "Matrix", "bitchat", "Mesh" };
typedef struct { UInt8 svc, room; UInt16 unread; UInt32 at; const char *id, *name, *when, *last; } Conv;
typedef struct { UInt8 svc; UInt16 unread; const char *id, *name, *group, *show, *status; } Person;
typedef struct { const char *when, *who, *text; Boolean mine; const char *ref; } Msg;   // ref: what a reaction names (Bluetooth chats)
typedef struct { UInt16 msg, from, len; } Piece;

enum { V_LIST, V_CHAT, V_PEOPLE, V_NEAR, V_SERVICES, V_PIC };
static UInt8 view, curSvc, backTo;
static char cur[160], curName[40];
static Conv *convs;
static Person *people;
static Msg msgs[MAXMS];
static Piece pieces[MAXPC];
static UInt16 nconv, npeople, nmsg, npiece, page, pages, vol = 0xffff;
static UInt16 skip, shown, backSkip[64], nback;   // the chat is read from its newest end; skip: bubbles below the screen
static char *file[NSVC * 4];                      // status, convs, roster, chat of each service, split in place
static UInt32 sum;
static Boolean armed, typing;
static UInt8 openSoon, hideSoon;
static const char *chatShow = "", *chatStat = "";
static Boolean chatRoom;

// ------------------------------------------------------------------ files
static Boolean svcOn[NSVC + 1];   // Services: all off until switched on
static Boolean quick, u8;   // the ready-made lines (and emoji) over the messages; u8: the text is UTF-8
static char *readAll(const char *path, UInt32 *h) {
  FileRef f;
  UInt32 size = 0, got = 0, i;
  char *p;
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > 200000) size = 200000;
  if ((p = MemPtrNew(size + 1)) != NULL) {
    VFSFileRead(f, size, p, &got);
    p[got] = 0;
    for (i = 0; i < got; i++) *h = *h * 33 + (UInt8)p[i];
  }
  VFSFileClose(f);
  return p;
}
static void writeFile(const char *name, const char *data) {
  char path[48];
  StrPrintF(path, DIR "/%s", name);
  kWriteFile(DIR, path, data, StrLen(data));
}
// The app writes emoji as their pictures' code points; what leaves the Kindle must be the real ones.
static void realEmoji(char *out, UInt16 room, const char *in) {
  UInt16 k = 0;
  const UInt8 *p = (const UInt8 *)in;
  while (*p && k + 5 < room) {
    if (p[0] == 0xEE && (p[1] & 0xC0) == 0x80 && (p[2] & 0xC0) == 0x80) {
      UInt32 cp = emo_back(0xE000 + (((p[1] & 0x3F) << 6) | (p[2] & 0x3F)));
      if (cp >= 0x10000) { out[k++] = 0xF0 | (cp >> 18); out[k++] = 0x80 | ((cp >> 12) & 0x3F); }
      else out[k++] = 0xE0 | (cp >> 12);
      out[k++] = 0x80 | ((cp >> 6) & 0x3F); out[k++] = 0x80 | (cp & 0x3F);
      p += 3;
    } else out[k++] = *p++;
  }
  out[k] = 0;
}
static void request(UInt8 svc, const char *cmd, const char *arg, const char *text) {   // one line, appended
  static char line[520];
  char path[48];
  FileRef f;
  UInt32 size = 0;
  StrPrintF(path, DIR "/%s/request", svcDir[svc]);
  StrCopy(line, cmd);
  if (arg) { StrCat(line, " "); StrNCat(line, arg, 180); }
  if (text) {
    static char real[520];
    if (u8) realEmoji(real, sizeof(real), text); else StrCopy(real, "");
    StrCat(line, " "); StrNCat(line, u8 ? real : text, sizeof(line) - 2);
  }
  StrCat(line, "\n");
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, DIR);
  { char d[32]; StrPrintF(d, DIR "/%s", svcDir[svc]); VFSDirCreate(vol, d); }
  if (VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
// splits the next line of *p at '|' into n parts, the last one taking the rest; false at the end
static Boolean fields(char **p, char **part, UInt16 n) {
  char *s = *p, *e;
  UInt16 i;
  if (!s || !*s) return false;
  for (e = s; *e && *e != '\n'; e++);
  if (*e) { *e = 0; *p = e + 1; } else *p = e;
  for (i = 0; i < n; i++) {
    part[i] = s;
    if (i + 1 < n) { while (*s && *s != '|') s++; if (*s) *s++ = 0; }
  }
  return true;
}
static void copy(char *to, const char *from, UInt16 room) { StrNCopy(to, from, room - 1); to[room - 1] = 0; }

#include "meshsvc.h"
#include "../kim.h"
static void onPath(UInt8 s, char *path) { if (s == MESH) StrCopy(path, DIR "/meshon"); else StrPrintF(path, DIR "/%s/on", svcDir[s]); }
static void setOn(UInt8 s, Boolean on) {
  char path[48], d[32];
  onPath(s, path);
  if (s == MESH) StrCopy(d, DIR); else StrPrintF(d, DIR "/%s", svcDir[s]);
  if (on) { VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, DIR); kWriteFile(d, path, "1", 1); } else VFSFileDelete(vol, path);
  svcOn[s] = on;
  if (s == MESH && meshThere(MDIR "/account")) {   // meshd runs while "active" is there
    if (on) kWriteFile(MDIR, MDIR "/active", "1", 1); else VFSFileDelete(vol, MDIR "/active");
  }
}
static void cutPieces(void) {   // the messages as bubbles of at most PIECE lines
  UInt16 i;
  FontID old = FntSetFont(stdFont);
  npiece = 0;
  for (i = 0; i < nmsg; i++) {
    const char *t = msgs[i].text, *start = t;
    UInt16 lines = 0;
    while (*t) {
      UInt16 k;
      if (lines) while (*t == ' ') t++;
      if (!*t) break;
      k = FntWordWrap(t, W - 90);
      t += k ? k : 1;
      if (++lines == PIECE || !*t) {
        if (npiece == MAXPC) { MemMove(pieces, pieces + 1, (MAXPC - 1) * sizeof(Piece)); npiece--; }
        pieces[npiece].msg = i; pieces[npiece].from = start - msgs[i].text; pieces[npiece].len = t - start;
        npiece++;
        start = t; lines = 0;
      }
    }
  }
  FntSetFont(old);
}
// reads everything again; true when something is new
static Boolean load(void) {
  static const char *names[4] = { "status", "convs", "roster", "chat" };
  static char *fresh[NSVC * 4];
  UInt32 h = 5381;
  UInt16 s, k, i, j;
  char path[48], *p, *f[8];
  for (s = 0; s < NSVC; s++) for (k = 0; k < 4; k++) {
    StrPrintF(path, DIR "/%s/%s", svcDir[s], names[k]);
    fresh[s * 4 + k] = svcOn[s] ? readAll(path, &h) : NULL;
    h = h * 33 + 7;
  }
  { Boolean mesh = meshLoad();
    if (mesh) sum = 0;
    h = h * 33 + meshOn; }
  if (view == V_PIC) { char *pic = readAll(DIR "/bitchat/pic.kim", &h); if (pic) MemPtrFree(pic); }
  if (view == V_NEAR) { char *near = readAll(DIR "/bitchat/near", &h), *ble = readAll(DIR "/bitchat/ble", &h); if (near) MemPtrFree(near); if (ble) MemPtrFree(ble); }
  if (h == sum) { for (i = 0; i < NSVC * 4; i++) if (fresh[i]) MemPtrFree(fresh[i]); return false; }
  sum = h;
  for (i = 0; i < NSVC * 4; i++) { if (file[i]) MemPtrFree(file[i]); file[i] = fresh[i]; }
  nconv = npeople = nmsg = 0;
  chatShow = chatStat = ""; chatRoom = false;
  for (s = 0; s < NSVC; s++) {
    if (file[s * 4] && (p = StrChr(file[s * 4], '\n'))) *p = 0;
    for (p = file[s * 4 + 1]; nconv < MAXCV && fields(&p, f, 8); ) {
      Conv c;
      if (!f[0][0]) continue;
      c.svc = s; c.id = f[0]; c.name = f[1]; c.when = f[2]; c.unread = StrAToI(f[3]); c.room = f[4][0] == '1'; c.last = f[6]; c.at = StrAToI(f[7]);
      for (i = 0; i < nconv && convs[i].at >= c.at; i++);   // newest first across the services
      for (j = nconv++; j > i; j--) convs[j] = convs[j - 1];
      convs[i] = c;
    }
    for (p = file[s * 4 + 2]; npeople < MAXPP && fields(&p, f, 6); ) {
      Person *q = &people[npeople];
      if (!f[0][0]) continue;
      q->svc = s; q->id = f[0]; q->name = f[1]; q->group = f[2]; q->show = f[3]; q->status = f[4]; q->unread = StrAToI(f[5]);
      npeople++;
    }
  }
  for (k = 0; k < nmeshCv && nconv < MAXCV; k++) {   // the mesh's chats among the others, newest first
    static char when[MMAXCV][12];
    MeshConv *m = &meshCv[k];
    Conv c;
    meshAgo(m->at, when[k]);
    c.svc = MESH; c.id = m->key; c.name = m->name[0] ? m->name : m->key; c.when = when[k]; c.unread = m->unread; c.room = m->key[0] == 'c';
    c.last = m->line[0] ? m->line : m->key[0] == 'c' ? "Channel" : ""; c.at = m->at;
    for (i = 0; i < nconv && convs[i].at >= c.at; i++);
    for (j = nconv++; j > i; j--) convs[j] = convs[j - 1];
    convs[i] = c;
  }
  if (svcOn[2] && npeople < MAXPP) {   // the first row: who is around
    MemMove(&people[1], &people[0], npeople * sizeof(Person));
    people[0].svc = 2; people[0].id = "?"; people[0].name = "Who is around?"; people[0].group = "bitchat"; people[0].show = ""; people[0].status = "Round where Transit says you are"; people[0].unread = 0;
    npeople++;
  }
  for (k = 0; k < nmeshNd && npeople < MAXPP; k++) if (meshNd[k].key[0] == 'd' && !meshNd[k].hidden) {
    Person *q = &people[npeople++];
    q->svc = MESH; q->id = meshNd[k].key; q->name = meshNd[k].name; q->group = "Mesh"; q->show = ""; q->status = "Over your radio node"; q->unread = 0;
  }
  if (curSvc == MESH) {
    if (cur[0]) {
      static char stamp[MAXMS][32];
      static char *work;
      UInt32 newest = 0;
      if (work) MemPtrFree(work);
      work = meshMsgs ? MemPtrNew(StrLen(meshMsgs) + 1) : NULL;
      chatRoom = false;
      chatStat = cur[0] == 'c' ? "Everyone on this channel" : "Only the two of you";
      if (work) StrCopy(work, meshMsgs);
      for (p = work; p && fields(&p, f, 6); ) {
        char ago[12];
        Boolean mine;
        if (StrCompare(f[1], cur) || !f[5][0]) continue;
        if (nmsg == MAXMS) { MemMove(msgs, msgs + 1, (MAXMS - 1) * sizeof(Msg)); MemMove(stamp, stamp + 1, (MAXMS - 1) * 32); nmsg--; }
        mine = !StrCompare(f[3], "wait") || !StrCompare(f[3], "sent") || !StrCompare(f[3], "heard") || !StrCompare(f[3], "delivered") || (!StrCompare(f[3], "failed") && !f[2][0]);
        meshAgo(StrAToI(f[4]), ago);
        if (mine) StrPrintF(stamp[nmsg], "%s%s%s", !StrCompare(f[3], "wait") ? "sending" : !StrCompare(f[3], "failed") ? "NOT SENT" : f[3], ago[0] ? ", " : "", ago);
        else copy(stamp[nmsg], ago, 32);
        msgs[nmsg].when = stamp[nmsg]; msgs[nmsg].mine = mine; msgs[nmsg].who = f[2]; msgs[nmsg].text = f[5]; msgs[nmsg].ref = NULL;
        nmsg++;
        if (StrAToI(f[0]) > newest) newest = StrAToI(f[0]);
      }
      for (i = 0; i < nmsg; i++) msgs[i].when = stamp[i];
      if (newest) meshSeenMark(cur, newest);
    }
    cutPieces();
    return true;
  }
  p = file[curSvc * 4 + 3];
  if (cur[0] && fields(&p, f, 5) && !StrCompare(f[0], cur)) {
    chatRoom = f[2][0] == '1'; chatShow = f[3]; chatStat = f[4];
    if (f[1][0]) copy(curName, f[1], 17);
    while (nmsg < MAXMS && fields(&p, f, 4)) {
      msgs[nmsg].when = f[0]; msgs[nmsg].mine = f[1][0] == 'o'; msgs[nmsg].who = f[2]; msgs[nmsg].text = f[3];
      msgs[nmsg].ref = NULL;
      { char *tab = StrChr(f[0], '\t'); if (tab) { *tab = 0; if (tab[1]) msgs[nmsg].ref = tab + 1; } }
      nmsg++;
    }
  }
  cutPieces();
  return true;
}

// ------------------------------------------------------------------ the field
static FieldType *field(void) { FormType *frm = FrmGetActiveForm(); return FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QueryField)); }
static void fieldClear(void) { FieldType *f = field(); if (FldGetTextLength(f)) FldDelete(f, 0, FldGetTextLength(f)); }
static const char *fieldText(void) { const char *t = FldGetTextPtr(field()); return t ? t : ""; }
static void type(void) {
  FormType *frm = FrmGetActiveForm();
  typing = true;
  FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField));
  PINSetInputAreaState(pinInputAreaOpen);
  openSoon = 2;
}
static void stopTyping(void) {
  typing = false; openSoon = 0;
  FrmSetFocus(FrmGetActiveForm(), noFocus);
  hideSoon = 2;   // closing the on-screen keyboard with a pen still down crashes PumpkinOS
}

// ------------------------------------------------------------------ screens
static char nearGh[8][13];
static char note[64];   // what the last Send ran into
static const char *showWord(const char *s) { return *s == 'o' ? "Online" : *s == 'a' ? "Away" : *s == 'd' ? "Do not disturb" : *s == 'x' ? "Offline" : ""; }
static const char *statusOf(UInt8 s) { return s < NSVC && file[s * 4] ? file[s * 4] : ""; }
static void trouble(char *t, UInt16 room) {   // what the services report, the worst first
  UInt16 s, none = 0;
  t[0] = 0;
  if (!svcOn[0] && !svcOn[1] && !svcOn[2] && !svcOn[MESH]) { copy(t, "Every service is off.", room); return; }
  if (meshOn && !StrCompare(meshState, "failed")) { StrPrintF(t, "Mesh: "); StrNCat(t, meshWhy, room - 1); return; }
  if (meshOn && !StrCompare(meshState, "pin")) { copy(t, "Mesh: pair your node in the Mesh app.", room); return; }
  for (s = 0; s < NSVC; s++) {
    const char *st = statusOf(s);
    if (!StrNCompare(st, "error", 5)) { StrPrintF(t, "%s: ", svcName[s]); StrNCat(t, kStatusText(st), room - 1); return; }
  }
  for (s = 0; s < NSVC; s++) if (!StrNCompare(statusOf(s), "busy", 4)) { StrPrintF(t, "%s: connecting\x85", svcName[s]); return; }
  for (s = 0; s < NSVC; s++) {
    const char *st = statusOf(s), *p;
    if (!st[0] || !StrCompare(st, "setup")) { none++; continue; }
    if (!StrNCompare(st, "ok ", 3) && (p = StrChr(st, '|'))) {
      if (p[1] && p[2] == '|' && p[3]) { copy(t, p + 3, room); return; }   // something to tell
      if (s == 0) copy(t, showWord(p + 1), room);
    }
  }
  if (none == NSVC && !meshOn && !nconv) copy(t, view == V_PEOPLE ? "Places need no account." : "No chat account yet.", room);
  else if (!t[0]) copy(t, "Online", room);
}
static KButton *btn(UInt16 id, const char *label, Coord x, Coord w, Boolean filled) {
  KButton *b = kAdd(id, label, x, H - 46, w, 40);
  b->on = filled;
  kDrawButton(b, boldFont);
  return b;
}
static void pager(UInt16 rows, UInt16 per) {   // above the bar, in the corner of your hand
  char t[16];
  Coord x0, y = H - 46 - PAGERH + 2;
  FileRef f;
  pages = rows ? (rows + per - 1) / per : 1;
  if (page >= pages) page = pages - 1;
  if (pages < 2) return;
  x0 = W - 8 - 178;
  if (vol != 0xffff && VFSFileOpen(vol, "/PALM/lefthand", vfsModeRead, &f) == errNone) { VFSFileClose(f); x0 = 8; }
  StrPrintF(t, "%u/%u", page + 1, pages);
  { KButton *b = kAdd(2001, "<", x0, y, 44, 36); b->off = page == 0; kDrawButton(b, boldFont); }
  kText(t, x0 + 44 + (90 - kTextW(t, boldFont)) / 2, y + 9, boldFont, false);
  { KButton *b = kAdd(2002, ">", x0 + 134, y, 44, 36); b->off = page + 1 >= pages; kDrawButton(b, boldFont); }
}

static void drawList(void) {
  char t[120];
  UInt16 i, per = (H - KTITLE - 34 - 52 - PAGERH) / KC_ROW, both = 0;
  Coord y = KTITLE + 34;
  trouble(t, sizeof(t));
  kcStatus(t);
  if (!per) per = 1;
  for (i = 1; i < nconv; i++) if (convs[i].svc != convs[0].svc) both = 1;   // the service is named when there are two
  for (i = page * per; i < nconv && i < (page + 1) * per; i++, y += KC_ROW) {
    Conv *c = &convs[i];
    kcRow(100 + i, y, c->name, c->last, c->when, c->unread, c->svc == 2 ? (c->id[0] == '~' ? "Bluetooth" : "Internet") : both ? svcName[c->svc] : NULL);
  }
  if (!nconv) {
    if (!svcOn[0] && !svcOn[1] && !svcOn[2] && !svcOn[MESH]) { kText("Tap Services and switch on what you", 8, y + 6, stdFont, false); kText("want to use.", 8, y + 28, stdFont, false); }
    else if (!StrCompare(t, "No chat account yet.")) { kText("Join a place under Contacts, set up", 8, y + 6, stdFont, false); kText("your radio node in Mesh, or add an", 8, y + 28, stdFont, false); kText("XMPP or Matrix account in Accounts.", 8, y + 50, stdFont, false); }
    else kText("No chats yet. Tap Contacts to start one.", 8, y + 6, stdFont, false);
  }
  btn(2000, "Done", 8, 78, false);
  pager(nconv, per);
  if (pages < 2) btn(2006, "Services", W - 240, 112, false);
  btn(2003, "Contacts", W - 120, 112, true);
}

// the emoji the Unicode plug-in has pictures for sit at U+E000 + picture number; meshd turns them into the real ones
static const UInt8 EMOJI_PIC[16] = { 57, 58, 4, 11, 20, 46, 28, 61, 62, 64, 63, 82, 86, 96, 55, 159 };
static char EMOJI[16][4], qline[10][44];
static UInt16 nq;
static void quickLoad(void) {   // PALM/Mesh/quick: one line each; without it the ready-made lines below
  static const char *const std[] = { "I'm here", "OK", "On my way", "Need help", "Thanks", "Where are you?", "Arrived safely", "Back soon" };
  UInt32 h = 0;
  char *data = readAll(MDIR "/quick", &h), *p = data, *f[1];
  UInt16 i;
  nq = 0;
  while (p && nq < 10 && fields(&p, f, 1)) if (f[0][0]) copy(qline[nq++], f[0], sizeof(qline[0]));
  if (data) MemPtrFree(data);
  if (!nq) for (i = 0; i < 8; i++) copy(qline[nq++], std[i], sizeof(qline[0]));
  for (i = 0; i < 16; i++) { UInt16 c = 0xE000 + EMOJI_PIC[i]; EMOJI[i][0] = 0xE0 | (c >> 12); EMOJI[i][1] = 0x80 | ((c >> 6) & 0x3F); EMOJI[i][2] = 0x80 | (c & 0x3F); EMOJI[i][3] = 0; }
}
static void drawQuick(Coord top, Coord bottom) {
  Coord y = top, cw = (W - 16) / 8, rh = 52;
  UInt16 i;
  if (u8 && curSvc == MESH) {
    FontID old = FntSetFont(largeFont);
    for (i = 0; i < 16; i++) {
      Coord x = 8 + (i % 8) * cw, yy = top + (i / 8) * rh;
      kAdd(2050 + i, "", x, yy, cw, rh);
      kFrame(x + 2, yy + 2, cw - 4, rh - 4, 1);
      WinDrawChars(EMOJI[i], StrLen(EMOJI[i]), x + cw / 2 - FntCharsWidth(EMOJI[i], StrLen(EMOJI[i])) / 2, yy + 12);
    }
    FntSetFont(old);
    y += 2 * rh + 6;
  }
  for (i = 0; i < nq && y + 44 <= bottom; i++, y += 44) {
    kAdd(2070 + i, "", 0, y, W, 44);
    kcFit(qline[i], 12, y + 10, W - 24, largeFont, false);
    kFill(0, y + 43, W, 1, true);
  }
}
static char reactRef[9];   // the message a reaction is being picked for; "": none
static const UInt8 REACT_PIC[6] = { 57, 28, 11, 46, 20, 63 };   // thumb, heart, laugh, wow, sad, fire (apps/emoji.h)
static void drawReact(Coord bottom) {
  static const char *const word[6] = { "+1", "<3", ":D", ":o", ":(", "fire" };
  Coord cw = (W - 16) / 6, y = bottom - 64;
  UInt16 i;
  kFill(8, y - 30, W - 16, 90, false);
  kText("React:", 12, y - 24, stdFont, false);
  for (i = 0; i < 6; i++) {
    Coord x = 8 + i * cw;
    kAdd((UInt16)(2600 + i), "", x, y, cw, 52);
    kFrame(x + 2, y + 2, cw - 4, 48, 1);
    if (u8) {
      UInt16 c = 0xE000 + REACT_PIC[i];
      char e[4];
      FontID old = FntSetFont(largeFont);
      e[0] = 0xE0 | (c >> 12); e[1] = 0x80 | ((c >> 6) & 0x3F); e[2] = 0x80 | (c & 0x3F); e[3] = 0;
      WinDrawChars(e, 3, x + cw / 2 - FntCharsWidth(e, 3) / 2, y + 12);
      FntSetFont(old);
    } else kText(word[i], x + 12, y + 18, boldFont, false);
  }
}
static void drawChat(void) {
  char t[120], foot[64];
  Int16 i;
  Coord bottom = H - 100, y = bottom, h;
  const char *st = statusOf(curSvc), *p;
  if (!StrNCompare(st, "error", 5) || !StrNCompare(st, "busy", 4)) trouble(t, sizeof(t));
  else if (!StrNCompare(st, "ok ", 3) && (p = StrChr(st, '|')) && p[1] && p[2] == '|' && p[3]) copy(t, p + 3, sizeof(t));
  else if (chatStat[0]) copy(t, chatStat, sizeof(t));
  else if (chatRoom) copy(t, "Everyone in this room", sizeof(t));
  else copy(t, showWord(chatShow), sizeof(t));
  if (note[0]) copy(t, note, sizeof(t));
  kcStatus(t);
  shown = 0;
  if (quick) drawQuick(KTITLE + 38, bottom);
  for (i = (Int16)npiece - 1 - skip; i >= 0 && !quick; i--) {
    Piece *q = &pieces[i];
    Msg *m = &msgs[q->msg];
    static char part[800];
    UInt16 n = q->len < sizeof(part) ? q->len : sizeof(part) - 1;
    MemMove(part, m->text + q->from, n); part[n] = 0;
    StrNCopy(foot, m->mine ? "You" : m->who, 30); foot[30] = 0;
    if (m->when[0]) { StrCat(foot, " - "); StrNCat(foot, m->when, sizeof(foot) - 1); }
    if (curSvc == 2 && cur[0] == '~' && !StrNCompare(part, "[picture ", 9)) {
      h = kcBubble("Picture. Tap to see it.", foot, m->mine, KTITLE + 34, y, PIECE);
      if (h >= 0) kAdd(2400 + (part[9] - '0'), "", 8, h, W - 16, y - h);
    } else {
      h = kcBubble(part, foot, m->mine, KTITLE + 34, y, PIECE);
      if (h >= 0 && m->ref && !reactRef[0]) kAdd((UInt16)(2700 + i), "", 8, h, W - 16, y - h);   // tap: react
    }
    if (h < 0) break;
    y = h;
    shown++;
  }
  if (reactRef[0]) drawReact(bottom);
  if (!nmsg && !quick) kText("No messages yet.", 8, KTITLE + 40, stdFont, false);
  { KButton *b = kAdd(2010, "", 8, H - 94, W - 16, 42); kDrawButton(b, stdFont); }
  { RectangleType r;
    FormType *frm = FrmGetActiveForm();
    RctSetRectangle(&r, 20, H - 85, W - 40, 26);
    FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, QueryField), &r);
    FldDrawField(field()); }
  btn(2000, "Back", 8, 90, false);
  { KButton *b = kAdd(2001, "<", 118, H - 46, 56, 40); b->off = skip + shown >= npiece; kDrawButton(b, boldFont); }
  { KButton *b = kAdd(2002, ">", 182, H - 46, 56, 40); b->off = !skip; kDrawButton(b, boldFont); }
  btn(2012, "Quick", 256, 100, false);
  btn(2011, "Send", W - 104, 96, true);
}

static void drawServices(void) {
  static const char *const line[NSVC + 1] = { "Your account (set up in Accounts)", "Your account (set up in Accounts)", "Public places, no account", "Your radio node (set up in Mesh)" };
  UInt16 s;
  Coord y = KTITLE + 34;
  kcStatus("Connected only while Chat is open.");
  for (s = 0; s <= MESH; s++, y += KC_ROW) kcRow(2100 + s, y, svcName[s], line[s], svcOn[s] ? "On" : "Off", 0, NULL);
  kText("Each one that is on costs battery.", 8, y + 8, stdFont, false);
  btn(2000, "Back", 8, 78, false);
}
static char blePeer[6][17], bleId[6][18], bleLab[6][28];   // who is in Bluetooth range, for a tap on the name
static void drawPic(void) {
  UInt32 size = 0, dummy = 0;
  char *d;
  FileRef f;
  Boolean there = false;
  if (VFSFileOpen(vol, DIR "/bitchat/pic.kim", vfsModeRead, &f) == errNone) { VFSFileSize(f, &size); VFSFileClose(f); there = size > 0; }
  d = there ? readAll(DIR "/bitchat/pic.kim", &dummy) : NULL;
  if (!d) kText("Making the picture ready...", 8, KTITLE + 12, stdFont, false);
  else if (!kimDrawData(d, size, W, KTITLE + 6)) kText("This picture cannot be shown.", 8, KTITLE + 12, stdFont, false);
  if (d) MemPtrFree(d);
  btn(2000, "Back", 8, 90, false);
}
static void drawNear(void) {
  static char buf[1500];
  static char *f[8][4];
  UInt32 dummy = 0;
  UInt16 n = 0, i, j, order[8];
  Coord y = KTITLE + 34;
  char t[120];
  char *ble = readAll(DIR "/bitchat/ble", &dummy);
  Int32 nble = ble ? StrAToI(ble) : -1;
  char *data = readAll(DIR "/bitchat/near", &dummy), *p;
  copy(buf, data ? data : "", sizeof(buf));
  if (data) MemPtrFree(data);
  for (p = buf; n < 8 && fields(&p, f[n], 4); ) if (f[n][0][0]) n++;
  for (i = 0; i < n; i++) {   // the busiest first
    for (j = i; j && StrAToI(f[order[j - 1]][3]) < StrAToI(f[i][3]); j--) order[j] = order[j - 1];
    order[j] = i;
  }
  trouble(t, sizeof(t));
  kcStatus(StrCompare(t, "Online") ? t : "Listening. It takes a minute or two.");
  // round you: what Bluetooth hears, wherever you are; no place and no internet
  kText("In Bluetooth range", 8, y + 4, boldFont, false);
  if (nble < 0) StrCopy(t, "Bluetooth does not answer here yet.");
  else if (!nble) StrCopy(t, "No bitchat device heard so far.");
  else StrPrintF(t, nble == 1 ? "1 bitchat device heard." : "%ld bitchat devices heard.", nble);
  kText(t, 8, y + 26, stdFont, false);
  if (nble >= 0) btn(2000 + 19, "Write", 92, 44, false);
  y += 46;
  { char *q = ble, *e;
    UInt16 lines = 0, people = 0;
    while (q && (q = StrChr(q, '\n')) != NULL) {   // "p|name|id|unread" and "m|name: text"
      q++;
      if ((q[0] != 'p' && q[0] != 'm') || q[1] != '|' || !(e = StrChr(q, '\n'))) continue;
      *e = 0;
      if (q[0] == 'p') {
        char *id = StrChr(q + 2, '|'), *un = id ? StrChr(id + 1, '|') : NULL;
        if (un && people < 6) {   // tap a name to write to that person alone
          KButton *k;
          *id = 0; *un = 0;
          StrNCopy(blePeer[people], q + 2, 16); blePeer[people][16] = 0;
          bleId[people][0] = '~'; StrNCopy(bleId[people] + 1, id + 1, 16); bleId[people][17] = 0;
          if (StrAToI(un + 1)) StrPrintF(bleLab[people], "%s (%ld)", blePeer[people], StrAToI(un + 1)); else StrCopy(bleLab[people], blePeer[people]);
          k = kAdd(2300 + people, bleLab[people], 8 + (people % 2) * (W / 2 - 4), y, W / 2 - 12, 26); kDrawButton(k, StrAToI(un + 1) ? boldFont : stdFont);
          *id = '|'; *un = '|';
          if (++people % 2 == 0) y += 30;
        }
      } else if (lines < 4) { StrNCopy(t, q + 2, 58); t[58] = 0; kText(t, 8, y + (people % 2 ? 30 : 0), stdFont, false); y += 18; lines++; }
      *e = '\n'; q = e;
    }
    if (people % 2) y += 30;
  }
  if (ble) MemPtrFree(ble);
  y += 8;
  kText("Internet rooms of a saved place", 8, y, boldFont, false);
  y += 22;
  for (i = 0; i < n && y + KC_ROW <= H - 104; i++, y += KC_ROW) {
    char **r = f[order[i]];
    char name[48], here[48];
    StrCopy(name, "Near "); StrNCat(name, r[2], sizeof(name) - 1);
    if (StrAToI(r[3])) StrPrintF(here, "%s here in the last 5 min", r[3]); else StrCopy(here, "quiet so far");
    kcRow(2200 + order[i], y, name, here, r[1], 0, NULL);
    copy(nearGh[order[i]], r[0], sizeof(nearGh[0]));
  }
  if (!n) kText("None: save a place in Transit.", 8, y + 6, stdFont, false);
  { Boolean me = meshThere(DIR "/bitchat/show");
    kText("The place is from Transit: I am here.", 8, H - 98, stdFont, false);
    kText(me ? "Others count you here (no name)." : "Nobody sees you. Relays see your address.", 8, H - 76, stdFont, false);
    btn(2000, "Back", 8, 78, false);
    btn(2007 + 10, me ? "Show me: on" : "Show me: off", W - 180, 172, false); }   // never filled: a black area leaves a ghost on e-ink
}
static void drawPeople(void) {
  UInt16 i, n = 0, per = (H - KTITLE - 34 - 52 - PAGERH) / KC_ROW;
  Coord y = KTITLE + 34;
  char t[120];
  trouble(t, sizeof(t));
  kcStatus(t);
  if (!per) per = 1;
  for (i = page * per; i < npeople && i < (page + 1) * per; i++, y += KC_ROW, n++) {
    Person *q = &people[i];
    StrNCopy(t, q->status[0] ? q->status : showWord(q->show), 80); t[80] = 0;
    kcRow(100 + i, y, q->name, t, "", q->unread, q->group);
  }
  if (!npeople) kText(svcOn[0] || svcOn[1] || svcOn[2] || svcOn[MESH] ? "Nobody here yet. Tap Add." : "Every service is off.", 8, y + 6, stdFont, false);
  btn(2000, "Back", 8, 78, false);
  btn(2004, "Add", W - 90, 82, true);
  btn(2005, "Join room", W - 220, 122, false);
  pager(npeople, per);
}

static void draw(void) {
  FormType *frm = FrmGetActiveForm();
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle(view == V_CHAT ? curName : view == V_PEOPLE ? "Contacts" : view == V_NEAR ? "Around you" : view == V_SERVICES ? "Services" : "Chat", view == V_CHAT ? (curSvc == 2 ? (cur[0] == '~' ? "Bluetooth" : "Internet") : svcName[curSvc]) : NULL);
  if (view == V_CHAT) FrmShowObject(frm, FrmGetObjectIndex(frm, QueryField)); else FrmHideObject(frm, FrmGetObjectIndex(frm, QueryField));
  if (view == V_LIST) drawList(); else if (view == V_CHAT) drawChat(); else if (view == V_NEAR) drawNear(); else if (view == V_SERVICES) drawServices(); else if (view == V_PIC) drawPic(); else drawPeople();
}

// ------------------------------------------------------------------ what a tap does
static void go(UInt8 v) {
  if (typing) stopTyping();
  if ((view == V_CHAT || view == V_PIC) && v != V_CHAT && v != V_PIC) { if (curSvc != MESH) request(curSvc, "close", NULL, NULL); cur[0] = 0; fieldClear(); }
  quick = false; note[0] = 0; reactRef[0] = 0;
  if (view == V_NEAR && v != V_NEAR) request(2, "look", "off", NULL);
  if (v == V_NEAR && view != V_NEAR) { VFSFileDelete(vol, DIR "/bitchat/near"); request(2, "look", "on", NULL); }
  view = v; page = 0; kFocus = 0;
  sum = 0; meshSum = 0; load();
  draw();
}
static void openChat(UInt8 svc, const char *id, const char *name) {
  backTo = view;
  curSvc = svc;
  copy(cur, id, sizeof(cur));
  copy(curName, name, 17);
  skip = nback = 0;
  if (svc != MESH) request(svc, "open", cur, NULL);
  go(V_CHAT);
}
static void send(void) {
  const char *t = fieldText();
  if (!t[0]) return;
  if (curSvc == MESH) {
    if (StrLen(t) > meshMax) { StrPrintF(note, "Too long for the mesh: %u of %u", (UInt16)StrLen(t), meshMax); draw(); return; }
    if (StrCompare(meshState, "on")) { copy(note, "The node is not connected: not sent.", sizeof(note)); draw(); return; }
    meshRequest("send", cur, t);
  } else request(curSvc, "send", cur, t);
  note[0] = 0; quick = false;
  fieldClear();
  skip = nback = 0;
  draw();
}
static Boolean askText(const char *label, char *out, UInt16 max) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *old = FrmGetActiveForm(), *frm = FrmInitForm(TextForm);
  FieldType *fldp;
  MemHandle h = MemHandleNew(max);
  FrmSetActiveForm(frm);
  fldp = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  { char *p = MemHandleLock(h); p[0] = 0; MemHandleUnlock(h); }
  FldSetTextHandle(fldp, h);
  FrmCopyLabel(frm, TextLabel, label);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  out[0] = 0;
  if (r == TextOK) { const char *s = FldGetTextPtr(fldp); while (s && *s == ' ') s++; copy(out, s ? s : "", max); }
  FrmDeleteForm(frm);
  FrmSetActiveForm(old);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  { UInt16 n = StrLen(out); while (n && out[n - 1] == ' ') out[--n] = 0; }
  return r == TextOK && out[0];
}
// the address says which service it belongs to: @name:server, #room:server and !id:server are Matrix, the rest XMPP
static UInt8 svcOf(const char *a) { return *a == '#' && !StrChr(a, ':') ? 2 : *a == '@' || *a == '#' || *a == '!' ? 1 : 0; }   // #u33d: a place
static void add(Boolean room) {
  static char a[121];
  if (askText(room ? "#place, #room:server or room@server" : "name@server or @name:server", a, sizeof(a))) {
    if (StrChr(a, ' ')) return;
    if (!svcOn[svcOf(a)]) setOn(svcOf(a), true);   // asking to join is asking for the service
    request(svcOf(a), room || *a == '#' ? "join" : "add", a, NULL);
  }
  draw();
}
static void older(void) {
  if (!shown || skip + shown >= npiece || nback >= 64) return;
  backSkip[nback++] = skip;
  skip += shown;
  draw();
}
static void newer(void) {
  if (!skip) return;
  skip = nback ? backSkip[--nback] : 0;
  draw();
}
static Boolean tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  UInt16 id;
  if (!b) return false;
  id = b->id;
  if (id >= 2400 && id < 2408 && view == V_CHAT) {
    char n[4] = { (char)('0' + id - 2400), 0 };
    VFSFileDelete(vol, DIR "/bitchat/pic.kim");
    request(2, "pic", n, NULL);
    go(V_PIC);
  } else if (id >= 2700 && id < 2700 + npiece && view == V_CHAT) {
    Msg *m = &msgs[pieces[id - 2700].msg];
    if (m->ref) { copy(reactRef, m->ref, sizeof(reactRef)); draw(); }
  } else if (id >= 2600 && id < 2606 && view == V_CHAT && reactRef[0]) {
    char arg[24];
    StrPrintF(arg, "%s %s %d", cur, reactRef, id - 2600);
    request(2, "react", arg, NULL);
    reactRef[0] = 0; draw();
  } else if (id == 2000 && view == V_PIC) go(V_CHAT);
  else if (id == 2000 && reactRef[0]) { reactRef[0] = 0; draw(); }
  else if (id == 2000) { if (view == V_LIST) return true; go(view == V_CHAT ? backTo : V_LIST); }
  else if (id == 2019 && view == V_NEAR) openChat(2, "~ble", "Bluetooth");
  else if (id >= 2300 && id < 2306 && view == V_NEAR) openChat(2, bleId[id - 2300], blePeer[id - 2300]);
  else if (id == 2001) { if (view == V_CHAT) older(); else if (page) { page--; draw(); } }
  else if (id == 2002) { if (view == V_CHAT) newer(); else if (page + 1 < pages) { page++; draw(); } }
  else if (id == 2003) go(V_PEOPLE);
  else if (id == 2006) go(V_SERVICES);
  else if (id >= 2100 && id <= 2100 + MESH && view == V_SERVICES) { setOn(id - 2100, !svcOn[id - 2100]); go(V_SERVICES); }
  else if (id == 2017 && view == V_NEAR) {
    if (meshThere(DIR "/bitchat/show")) VFSFileDelete(vol, DIR "/bitchat/show"); else kWriteFile(DIR "/bitchat", DIR "/bitchat/show", "1", 1);
    draw();
  }
  else if (id >= 2200 && id < 2208 && view == V_NEAR) { char gh[13], nm[16]; copy(gh, nearGh[id - 2200], sizeof(gh)); StrPrintF(nm, "#%s", gh); openChat(2, gh, nm); backTo = V_PEOPLE; }
  else if (id == 2004) add(false);
  else if (id == 2005) add(true);
  else if (id == 2010) { type(); draw(); }
  else if (id == 2011) send();
  else if (id == 2012 && view == V_CHAT) { if (typing) stopTyping(); quick = !quick; draw(); }
  else if (id >= 2050 && id < 2066 && view == V_CHAT) { FldInsert(field(), EMOJI[id - 2050], StrLen(EMOJI[id - 2050])); quick = false; draw(); }
  else if (id >= 2070 && id < 2080 && view == V_CHAT && id - 2070 < nq) { fieldClear(); FldInsert(field(), qline[id - 2070], StrLen(qline[id - 2070])); quick = false; draw(); }
  else if (id >= 100 && view == V_LIST && id - 100 < nconv) { Conv c = convs[id - 100]; openChat(c.svc, c.id, c.name); }
  else if (id >= 100 && view == V_PEOPLE && id - 100 < npeople) { Person q = people[id - 100]; if (q.id[0] == '?') go(V_NEAR); else openChat(q.svc, q.id, q.name); }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  convs = MemPtrNew(MAXCV * sizeof(Conv));
  people = MemPtrNew(MAXPP * sizeof(Person));
  meshNd = MemPtrNew(MMAXND * sizeof(MeshNode));
  if (!convs || !people || !meshNd) return 0;
  quickLoad();
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, DIR); VFSDirCreate(vol, DIR "/xmpp"); VFSDirCreate(vol, DIR "/matrix"); VFSDirCreate(vol, DIR "/bitchat");
  { language_t *ul = LanguageInit(langUTF8);   // with the Unicode plug-in the text is UTF-8; the helpers follow PALM/Chat/utf8
    if (ul) { LanguageSelect(ul); u8 = true; writeFile("utf8", "1"); } else VFSFileDelete(vol, DIR "/utf8"); }
  { UInt16 s; char path[48]; for (s = 0; s <= MESH; s++) { onPath(s, path); svcOn[s] = meshThere(path); } }
  VFSFileDelete(vol, DIR "/bitchat/request");   // nothing left over from before is carried out
  if (svcOn[MESH] && meshThere(MDIR "/account")) {   // meshd runs while "active" is there, and writes text the way utf8 says
    kWriteFile(MDIR, MDIR "/active", "1", 1);
    if (u8) kWriteFile(MDIR, MDIR "/utf8", "1", 1); else VFSFileDelete(vol, MDIR "/utf8");
  }
  writeFile("active", "1");
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, openSoon || hideSoon ? SysTicksPerSecond() / 4 : SysTicksPerSecond());
    if (kMenuOpen() && kMenu(&e)) continue;
    if (e.eType == appStopEvent) break;
    if (e.eType == frmLoadEvent) {
      FormType *frm = FrmInitForm(e.data.frmLoad.formID);
      FrmSetDIAPolicyAttr(frm, frmDIAPolicyCustom);
      PINSetInputAreaState(pinInputAreaClosed);
      FrmSetActiveForm(frm);
      continue;
    }
    if (e.eType == frmOpenEvent || e.eType == winDisplayChangedEvent || e.eType == frmUpdateEvent) {
      if (e.eType == frmOpenEvent) {
        UInt32 h = 0;
        char *n = readAll(DIR "/open", &h), *p = n, *f[3];
        FrmDrawForm(FrmGetActiveForm()); load(); draw();   // draw first: the text is broken into lines for this width
        if (n) {
          VFSFileDelete(vol, DIR "/open");
          if (fields(&p, f, 3) && !StrCompare(f[0], "mesh") && f[1][0]) { if (!svcOn[MESH]) setOn(MESH, true); openChat(MESH, f[1], f[2]); MemPtrFree(n); continue; }
          MemPtrFree(n);
        }
      }
      draw();
      continue;
    }
    if (e.eType == penDownEvent) { armed = true; continue; }   // act when the pen lifts
    if (e.eType == penUpEvent && armed) {
      armed = false;
      if (tap(e.screenX, e.screenY)) { EventType q; MemSet(&q, sizeof(q), 0); q.eType = appStopEvent; EvtAddEventToQueue(&q); }
      continue;
    }
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {
      FormType *frm = FrmGetActiveForm();
      WChar c = e.data.keyDown.chr;
      Boolean inField = FrmGetFocus(frm) != noFocus;
      if (c == vchrPageUp || c == vchrPageDown) {
        if (view == V_CHAT) { if (c == vchrPageUp) older(); else newer(); }
        else if (c == vchrPageUp ? page > 0 : page + 1 < pages) { if (c == vchrPageUp) page--; else page++; draw(); }
        continue;
      }
      if (inField && (c == '\n' || c == '\r')) { send(); continue; }
      if (inField && c == '\t') { stopTyping(); draw(); kFocus = 2010; kFocusKey(&e); continue; }
      if (!inField && view == V_CHAT && ((c > ' ' && c < 0x100) || c == '\b')) { typing = true; FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField)); }
    }
    if (e.eType == nilEvent) {
      if (openSoon) { openSoon--; PINSetInputAreaState(pinInputAreaOpen); }
      if (hideSoon && !armed && !--hideSoon) { PINSetInputAreaState(pinInputAreaClosed); draw(); }
      if (!kMenuOpen() && !armed && load()) draw();
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      UInt16 m = e.data.menu.itemID;
      if (m == aboutCmd) kAlert(AboutAlert);
      if (m == contactsCmd) { go(V_PEOPLE); continue; }
      if (m == servicesCmd) { go(V_SERVICES); continue; }
      if (m == nickCmd) { static char n[25]; if (askText("Name shown in places", n, sizeof(n))) request(2, "nick", n, NULL); draw(); continue; }
      if (m == availableCmd || m == awayCmd || m == dndCmd) request(0, "status", m == availableCmd ? "o" : m == awayCmd ? "a" : "d", NULL);
      if (m == clearCmd && view == V_CHAT && curSvc == MESH && kAlert(ClearAlert) == 0) { meshRequest("clear", cur, NULL); go(V_LIST); continue; }
      if (m == leaveCmd && view == V_CHAT && chatRoom && kAlert(LeaveAlert) == 0) { request(curSvc, "leave", cur, NULL); go(V_LIST); continue; }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  if (cur[0] && curSvc != MESH) request(curSvc, "close", NULL, NULL);
  if (view == V_NEAR) request(2, "look", "off", NULL);
  VFSFileDelete(vol, DIR "/active");
  if (meshThere(MDIR "/active")) VFSFileDelete(vol, MDIR "/active");
  if (typing) PINSetInputAreaState(pinInputAreaClosed);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  { UInt16 i; for (i = 0; i < NSVC * 4; i++) if (file[i]) MemPtrFree(file[i]); }
  MemPtrFree(convs);
  MemPtrFree(meshNd);
  if (meshMsgs) MemPtrFree(meshMsgs);
  MemPtrFree(people);
  return 0;
}
