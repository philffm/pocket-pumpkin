// Mesh: messages over a LoRa mesh, through your own node: Meshtastic or MeshCore. The Kindle has no LoRa radio and
// meshd (tools/mesh) talks to the node over the network. This app only reads and writes /PALM/Mesh:
// account and request are written; status, channels, nodes, positions and msgs are read (formats: tools/mesh/meshd.c).
// Messages are read and written here, or in Chat (apps/Chat/meshsvc.h): the menu's "Messages in Chat" (the file
// PALM/Mesh/inchat) leaves this app to the radio itself, its nodes, map, sensors and setup.
// The Map view shows the nodes that told their position on Offgrid's map packs (../map.h, PALM/Offgrid/maps).
// "active" exists while the app is open; "seen" keeps what was read in each chat.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../tz.h"
#include "../kchat.h"
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define DIR "/PALM/Mesh"
#define ROWH KC_ROW
#define MAXCH 40
#define MAXND 200
#define MAXMS 200
#define BUFSZ 66000

typedef struct { char key[16], name[40]; UInt16 unread; UInt32 last, at; char line[60]; } Chat;
typedef struct { char key[16], name[40], shrt[8]; UInt8 type; UInt32 heard; Int16 hops, batt, snr; Boolean hasSnr, hasPos; double lat, lon; UInt8 fav, ign; char nick[24]; } Node;   // fav, ign, nick: your own marks (PALM/Mesh/marks)
typedef struct { char key[16], nick[24]; UInt8 fav, ign; } NMark;
typedef struct { UInt32 id, time; char *chat, *from, *state, *text; } Msg;

enum { V_LIST, V_CHAT, V_NODES, V_SETUP, V_PIN, V_SENSE, V_MAP, V_NODE };
static UInt8 view = V_LIST;
static Boolean inChat;   // messages in Chat: no list and no chats here, the nodes are the first page
#define HOME_VIEW (inChat ? V_NODES : V_LIST)
static Chat chats[MAXCH + 32];
static UInt16 nchats;
static Node *nodes;
static NMark nMarks[MAXND];
static UInt16 nnMarks, vis[MAXND], nvis, nign;   // vis: the nodes the list shows (ignored ones are hidden unless showIgn)
static Boolean showIgn;
static char selKey[16];
static UInt16 nnodes, nmsg, page, pages, vol = 0xffff;
static Msg msgs[MAXMS];
static char *msgbuf;
static char bleType[4] = "1";
static char netname[16], state[16], why[96], me[40], cur[16], curName[40], netSel[16], host[64], linkKind[8], bleSel[20];
static Boolean useBle;   // Set up: the node over Bluetooth (MeshCore, through kbt) instead of Wi-Fi
#define MAXBLE 8
typedef struct { char mac[18], name[32]; Int32 rssi; UInt8 atype; } BleRow;
static BleRow bles[MAXBLE];
static UInt16 nbles;
static UInt32 bleSum;
static UInt16 maxText = 200, seenN;
static UInt32 rev;
static struct { char chat[16]; UInt32 id; } seen[64];
static Boolean armed, first = true, typing;
static UInt8 openSoon, hideSoon;
static Boolean quick, u8;   // the quick panel (emoji and ready-made lines) over the messages; u8: the text is UTF-8, so emoji work
#define NQ 10
static char qline[NQ][44];
static UInt16 nq;
#define CNTX ((W + 106) / 2)   // the character count sits between Quick and Send
// the emoji the Unicode plug-in has pictures for sit at U+E000 + picture number (emoji_pic.lua); meshd turns them into the real
// emoji when it sends, and incoming ones into these
static const UInt8 EMOJI_PIC[16] = { 57, 58, 4, 11, 20, 46, 28, 61, 62, 64, 63, 82, 86, 96, 55, 159 };
static char EMOJI[16][4];
#include "../map.h"   // the offline map (Offgrid's packs); it needs vol
#include "../mapui.h" // the zoom buttons and Get map, as in Transit
static Boolean myHave;   // your own node's position (PALM/Mesh/positions, "me")
static double myLat, myLon;
static UInt32 posSum;    // what the positions file held: the map is redrawn only when it changes
static void emojiInit(void) {
  UInt16 i;
  for (i = 0; i < 16; i++) { UInt16 c = 0xE000 + EMOJI_PIC[i]; EMOJI[i][0] = 0xE0 | (c >> 12); EMOJI[i][1] = 0x80 | ((c >> 6) & 0x3F); EMOJI[i][2] = 0x80 | (c & 0x3F); EMOJI[i][3] = 0; }
}

// ------------------------------------------------------------------ files
static UInt32 readFile(const char *name, char *buf, UInt32 room) {
  char path[48];
  FileRef f;
  UInt32 got = 0, size = 0;
  buf[0] = 0;
  StrPrintF(path, DIR "/%s", name);
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return 0;
  VFSFileSize(f, &size);
  if (size > room - 1) VFSFileSeek(f, vfsOriginBeginning, size - (room - 1));
  VFSFileRead(f, room - 1, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  return got;
}
static void writeFile(const char *name, const char *data) {
  char path[48];
  StrPrintF(path, DIR "/%s", name);
  kWriteFile(DIR, path, data, StrLen(data));
}
static void request(const char *line) {   // appended: meshd takes the file whole
  FileRef f;
  UInt32 size = 0;
  if (vol == 0xffff) return;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, DIR);
  if (VFSFileOpen(vol, DIR "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, DIR "/request") != errNone || VFSFileOpen(vol, DIR "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
// the next line of *p, cut at '|' into at most n parts; false at the end
static Boolean fields(char **p, char **part, UInt16 n) {
  char *s = *p, *end;
  UInt16 k = 1, i;
  if (!*s) return false;
  end = StrChr(s, '\n');
  if (end) { *end = 0; *p = end + 1; } else *p = s + StrLen(s);
  part[0] = s;
  while (k < n && (s = StrChr(s, '|')) != NULL) { *s++ = 0; part[k++] = s; }
  for (i = k; i < n; i++) part[i] = "";
  return true;
}
static void copy(char *to, const char *from, UInt16 room) { StrNCopy(to, from, room - 1); to[room - 1] = 0; }

static UInt32 seenOf(const char *chat) {
  UInt16 i;
  for (i = 0; i < seenN; i++) if (!StrCompare(seen[i].chat, chat)) return seen[i].id;
  return 0;
}
#define SEENROOM (64 * (15 + 1 + 10 + 1) + 8)   // 64 lines "chat|id\n" at their longest
static void seenLoad(void) {
  static char buf[SEENROOM];
  char *p = buf, *f[2];
  readFile("seen", buf, sizeof(buf));
  for (seenN = 0; seenN < 64 && fields(&p, f, 2); seenN++) { copy(seen[seenN].chat, f[0], 16); seen[seenN].id = StrAToI(f[1]); }
}
static void seenMark(const char *chat, UInt32 id) {
  static char out[SEENROOM];
  UInt16 i, n = 0;
  if (id <= seenOf(chat)) return;
  for (i = 0; i < seenN && StrCompare(seen[i].chat, chat); i++);
  if (i == seenN) { if (seenN < 64) seenN++; else i = 0; }
  copy(seen[i].chat, chat, 16); seen[i].id = id;
  for (i = 0; i < seenN; i++) n += StrPrintF(out + n, "%s|%lu\n", seen[i].chat, seen[i].id);
  writeFile("seen", out);
}

static Chat *chatGet(const char *key, const char *name) {
  UInt16 i;
  for (i = 0; i < nchats; i++) if (!StrCompare(chats[i].key, key)) return &chats[i];
  if (nchats == MAXCH + 32) return NULL;
  MemSet(&chats[nchats], sizeof(Chat), 0);
  copy(chats[nchats].key, key, 16);
  copy(chats[nchats].name, name, 40);
  return &chats[nchats++];
}
static const char *nodeName(const char *key) {
  UInt16 i;
  for (i = 0; i < nnodes; i++) if (!StrCompare(nodes[i].key, key)) return nodes[i].nick[0] ? nodes[i].nick : nodes[i].name;
  return NULL;
}
static const char *niceName(const char *key, const char *name) {   // your own name for a node, when you gave one
  UInt16 i;
  for (i = 0; i < nnodes; i++) if (!StrCompare(nodes[i].key, key) && nodes[i].nick[0]) return nodes[i].nick;
  return name;
}
// your marks on nodes: a star (favourites first), hidden, your own name for it. Only on this Kindle, never sent to the mesh.
static void marksLoad(void) {
  static char mb[12000];
  char *p, *f[4];
  nnMarks = 0;
  readFile("marks", mb, sizeof(mb));
  for (p = mb; nnMarks < MAXND && fields(&p, f, 4);) {
    NMark *m = &nMarks[nnMarks++];
    copy(m->key, f[0], 16); m->fav = f[1][0] == '1'; m->ign = f[2][0] == '1'; copy(m->nick, f[3], 24);
  }
}
static void marksSave(void) {
  static char mb[12000];
  UInt16 i, k = 0;
  for (i = 0; i < nnMarks && k < sizeof(mb) - 90; i++) {
    NMark *m = &nMarks[i];
    if (!m->fav && !m->ign && !m->nick[0]) continue;
    k += StrPrintF(mb + k, "%s|%d|%d|%s\n", m->key, m->fav, m->ign, m->nick);
  }
  mb[k] = 0;
  writeFile("marks", mb);
}
static NMark *markOf(const char *key, Boolean make) {
  UInt16 i;
  for (i = 0; i < nnMarks; i++) if (!StrCompare(nMarks[i].key, key)) return &nMarks[i];
  if (!make || nnMarks >= MAXND) return NULL;
  copy(nMarks[nnMarks].key, key, 16); nMarks[nnMarks].fav = nMarks[nnMarks].ign = 0; nMarks[nnMarks].nick[0] = 0;
  return &nMarks[nnMarks++];
}


static void load(void) {
  static char buf[14000];
  char *p, *f[8];
  UInt16 i;
  UInt32 top = 0;
  p = buf;
  readFile("status", buf, sizeof(buf));
  copy(state, "", sizeof(state)); why[0] = netname[0] = me[0] = linkKind[0] = 0; maxText = 200;
  while (fields(&p, f, 1)) {
    char *v = StrChr(f[0], ' ');
    if (!v) continue;
    *v++ = 0;
    if (!StrCompare(f[0], "rev")) top = StrAToI(v);
    else if (!StrCompare(f[0], "state")) copy(state, v, sizeof(state));
    else if (!StrCompare(f[0], "why")) copy(why, v, sizeof(why));
    else if (!StrCompare(f[0], "net")) copy(netname, v, sizeof(netname));
    else if (!StrCompare(f[0], "node")) copy(me, v, sizeof(me));
    else if (!StrCompare(f[0], "max")) maxText = StrAToI(v);
    else if (!StrCompare(f[0], "link")) copy(linkKind, v, sizeof(linkKind));
  }
  rev = top;
  nnodes = 0;
  readFile("nodes", buf, sizeof(buf));
  for (p = buf; nnodes < MAXND && fields(&p, f, 8);) {
    Node *n = &nodes[nnodes++];
    copy(n->key, f[0], 16); copy(n->name, f[1], 40); copy(n->shrt, f[2], sizeof(n->shrt));
    n->hasPos = false;
    n->type = StrAToI(f[3]); n->heard = StrAToI(f[4]);
    n->hops = f[5][0] ? StrAToI(f[5]) : -1;
    n->hasSnr = f[6][0] != 0; n->snr = StrAToI(f[6]);
    n->batt = f[7][0] ? StrAToI(f[7]) : -1;
    { NMark *m = markOf(n->key, false); n->fav = m ? m->fav : 0; n->ign = m ? m->ign : 0; copy(n->nick, m ? m->nick : "", 24); }
  }
  { UInt16 a, b;   // favourites first, the rest keep their order
    for (a = 1; a < nnodes; a++) for (b = a; b > 0 && nodes[b].fav > nodes[b - 1].fav; b--) { Node t = nodes[b]; nodes[b] = nodes[b - 1]; nodes[b - 1] = t; } }
  for (nvis = nign = 0, i = 0; i < nnodes; i++) { if (nodes[i].ign) nign++; if (!nodes[i].ign || showIgn) vis[nvis++] = i; }
  { static char pb[8000];   // positions: "key|lat|lon", "me|lat|lon"
    UInt32 h = 5381;
    myHave = false;
    readFile("positions", pb, sizeof(pb));
    for (p = pb; *p; p++) h = h * 33 + (UInt8)*p;
    posSum = h;
    for (p = pb; fields(&p, f, 3);) {
      double la = mapParseD(f[1]), lo = mapParseD(f[2]);
      if (!f[1][0] || !f[2][0] || (la == 0 && lo == 0)) continue;
      if (!StrCompare(f[0], "me")) { myHave = true; myLat = la; myLon = lo; continue; }
      for (i = 0; i < nnodes; i++) if (!StrCompare(nodes[i].key, f[0])) { nodes[i].hasPos = true; nodes[i].lat = la; nodes[i].lon = lo; break; }
    } }
  nchats = 0;
  readFile("channels", buf, sizeof(buf));
  for (p = buf; nchats < MAXCH && fields(&p, f, 2);) chatGet(f[0], f[1]);
  nmsg = 0;
  readFile("msgs", msgbuf, BUFSZ);
  for (p = msgbuf; fields(&p, f, 6);) {
    Msg *m;
    Chat *c;
    if (!f[1][0] || !f[5][0]) continue;   // the first line of a cut file
    if (nmsg == MAXMS) { MemMove(msgs, msgs + 1, (MAXMS - 1) * sizeof(Msg)); nmsg--; }
    m = &msgs[nmsg++];
    m->id = StrAToI(f[0]); m->chat = f[1]; m->from = f[2]; m->state = f[3]; m->time = StrAToI(f[4]); m->text = f[5];
    c = chatGet(m->chat, m->chat[0] == 'd' && nodeName(m->chat) ? nodeName(m->chat) : m->from[0] ? m->from : m->chat);
    if (!c) continue;
    c->last = m->id;
    c->at = m->time;
    StrNCopy(c->line, m->from[0] ? m->from : "You", 20); c->line[19] = 0;
    StrCat(c->line, ": ");
    i = StrLen(c->line);
    copy(c->line + i, m->text, sizeof(c->line) - i);
    if (!StrCompare(m->state, "in") && m->id > seenOf(m->chat)) c->unread++;
  }
}

// ------------------------------------------------------------------ the field (the address, or what to send)
static FieldType *field(void) { FormType *frm = FrmGetActiveForm(); return FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, QueryField)); }
static void fieldSet(const char *t) {
  FieldType *f = field();
  if (FldGetTextLength(f)) FldDelete(f, 0, FldGetTextLength(f));
  if (t[0]) FldInsert(f, t, StrLen(t));
}
static const char *fieldText(void) { const char *t = FldGetTextPtr(field()); return t ? t : ""; }
static void type(void) {
  FormType *frm = FrmGetActiveForm();
  typing = true;
  FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField));
  kFill(0, KTITLE, W, H - KTITLE, false);
  PINSetInputAreaState(pinInputAreaOpen);
  openSoon = 2;
}
static void stopTyping(void) {
  typing = false; openSoon = 0;
  FrmSetFocus(FrmGetActiveForm(), noFocus);
  hideSoon = 2;   // closing the on-screen keyboard with a pen still down crashes PumpkinOS
}

// ------------------------------------------------------------------ screen
static void ago(UInt32 unixTime, char *out) {   // the files carry Unix time, Palm counts from 1904
  Int32 d = (Int32)ktzUtc() - (Int32)unixTime;   // both UTC (tz.h)
  DateTimeType t;
  TimSecondsToDateTime(TimGetSeconds(), &t);
  if (!unixTime) out[0] = 0;
  else if (d < 90) StrCopy(out, "now");
  else if (d < 3600) StrPrintF(out, "%ld min", d / 60);
  else if (d < 86400) StrPrintF(out, "%ld h", d / 3600);
  else StrPrintF(out, "%ld d", d / 86400);
}
static const char *netTitle(void) { return !StrCompare(netname, "meshcore") ? "MeshCore" : !StrCompare(netname, "meshtastic") ? "Meshtastic" : ""; }
static void connState(char *out) {
  if (!StrCompare(state, "on")) StrPrintF(out, "Node \"%s\" over %s", me[0] ? me : "?", !StrCompare(linkKind, "ble") ? "Bluetooth" : "Wi-Fi");
  else if (!StrCompare(state, "pin")) StrCopy(out, "Type the number the node shows.");
  else if (!StrCompare(state, "failed")) copy(out, why, 80);
  else if (!StrCompare(state, "setup")) StrCopy(out, "Choose your node under Set up.");
  else StrCopy(out, "Connecting...");
}
static KButton *btn(UInt16 id, const char *label, Coord x, Coord w, Boolean filled) {
  KButton *b = kAdd(id, label, x, H - 46, w, 40);
  b->on = filled;
  kDrawButton(b, boldFont);
  return b;
}
// the page buttons on a row of their own above the buttons, in the corner of your hand: right, or left when System > Accessibility
// > Left-handed dock is on (the file PALM/lefthand), like the other apps
#define PAGERH 40
static Boolean leftHanded(void) {
  FileRef f;
  if (vol == 0xffff || VFSFileOpen(vol, "/PALM/lefthand", vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
static void pager(UInt16 rows, UInt16 per) {
  char t[16];
  Coord x0, y = H - 46 - PAGERH + 2;
  pages = rows ? (rows + per - 1) / per : 1;
  if (page >= pages) page = pages - 1;
  if (pages < 2) return;
  x0 = leftHanded() ? 8 : W - 8 - 178;   // the group is 178 wide
  StrPrintF(t, "%u/%u", page + 1, pages);
  { KButton *b = kAdd(2001, "<", x0, y, 44, 36); kDrawButton(b, boldFont); }
  kText(t, x0 + 44 + (90 - kTextW(t, boldFont)) / 2, y + 9, boldFont, false);
  { KButton *b = kAdd(2002, ">", x0 + 134, y, 44, 36); kDrawButton(b, boldFont); }
}

static void drawList(void) {
  char t[96];
  UInt16 i, per = (H - KTITLE - 34 - 52 - PAGERH) / ROWH;
  Coord y = KTITLE + 34;
  connState(t);
  kcStatus(t);
  if (!per) per = 1;
  for (i = page * per; i < nchats && i < (page + 1) * per; i++, y += ROWH) {
    Chat *c = &chats[i];
    char when[16];
    ago(c->at, when);
    kcRow(100 + i, y, niceName(c->key, c->name[0] ? c->name : c->key), c->line[0] ? c->line : c->key[0] == 'c' ? "Channel" : "", when, c->unread, NULL);
  }
  if (!nchats && !StrCompare(state, "on")) kText("No channels yet.", 8, y + 6, stdFont, false);
  btn(2000, "Done", 8, 78, false);
  pager(nchats, per);
  btn(2005, "Sensors", W - 290, 106, false);
  btn(2003, "Nodes", W - 180, 84, false);
  btn(2004, "Set up", W - 90, 84, false);
}

static void quickLoad(void) {   // PALM/Mesh/quick: one line each; without it the ready-made lines below
  static char buf[500];
  char *p = buf, *f[1];
  static const char *const std[] = { "I'm here", "OK", "On my way", "Need help", "Thanks", "Where are you?", "Arrived safely", "Back soon" };
  UInt16 i;
  nq = 0;
  if (readFile("quick", buf, sizeof(buf) - 1))
    while (nq < NQ && fields(&p, f, 1)) { if (f[0][0]) copy(qline[nq++], f[0], sizeof(qline[0])); }
  if (!nq) for (i = 0; i < 8; i++) copy(qline[nq++], std[i], sizeof(qline[0]));
}
// the panel: emoji in two rows, then the lines; a tap puts it into the field, the Send button sends
static void drawQuick(Coord top, Coord bottom) {
  Coord y = top, cw = (W - 16) / 8, rh = 52;
  UInt16 i;
  if (u8) {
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

static void drawChat(void) {
  char t[96], when[16];
  Int16 i;
  Coord bottom = H - 100, y = bottom, h;
  UInt32 newest = 0;
  if (StrCompare(state, "on")) connState(t);
  else StrCopy(t, cur[0] == 'c' ? "Everyone on this channel" : "Only the two of you");
  kcStatus(t);
  if (quick) drawQuick(KTITLE + 38, bottom);
  for (i = nmsg - 1; i >= 0 && !quick; i--) {
    Msg *m = &msgs[i];
    Boolean mine = !StrCompare(m->state, "wait") || !StrCompare(m->state, "sent") || !StrCompare(m->state, "heard") || !StrCompare(m->state, "delivered") || (!StrCompare(m->state, "failed") && !m->from[0]);
    if (StrCompare(m->chat, cur)) continue;
    if (m->id > newest) newest = m->id;
    ago(m->time, when);
    if (mine) StrPrintF(t, "%s%s%s", !StrCompare(m->state, "wait") ? "sending" : !StrCompare(m->state, "failed") ? "NOT SENT" : m->state, when[0] ? " - " : "", when);
    else StrPrintF(t, "%s - %s", m->from, when);
    h = kcBubble(m->text, t, mine, KTITLE + 34, y, 8);
    if (h < 0) break;
    y = h;
  }
  if (newest) seenMark(cur, newest);
  // the field
  { KButton *b = kAdd(2010, "", 8, H - 94, W - 16, 42); kDrawButton(b, stdFont); }
  { RectangleType r;
    FormType *frm = FrmGetActiveForm();
    RctSetRectangle(&r, 20, H - 85, W - 40, 26);
    FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, QueryField), &r);
    FldDrawField(field()); }
  btn(2000, "Back", 8, 78, false);
  btn(2012, "Quick", 96, 100, quick);
  StrPrintF(t, "%u / %u", (UInt16)StrLen(fieldText()), maxText);
  kText(t, CNTX - kTextW(t, stdFont) / 2, H - 36, stdFont, false);
  btn(2011, "Send", W - 90, 82, true);
}

static void drawNodes(void) {
  char t[96], when[16];
  UInt16 i, per = (H - KTITLE - 34 - 52 - PAGERH) / ROWH;
  Coord y = KTITLE + 34;
  if (nign) StrPrintF(t, "%u nodes known to yours, %u hidden. Tap one to write.", nvis, showIgn ? 0 : nign);
  else StrPrintF(t, "%u nodes known to yours. Tap one to write.", nvis);
  kcStatus(t);
  if (!per) per = 1;
  for (i = page * per; i < nvis && i < (page + 1) * per; i++, y += ROWH) {
    Node *n = &nodes[vis[i]];
    UInt16 k = 0;
    kAdd(3000 + i, "", 0, y, 44, ROWH);                 // the star: a favourite
    kAdd(100 + i, "", 44, y, W - 44 - 64, ROWH);       // the row: write
    kAdd(3300 + i, "", W - 64, y, 64, ROWH);           // the dots: the node's page
    kFill(13, y + 16, 18, 18, true);
    if (!n->fav) kFill(15, y + 18, 14, 14, false);
    kFill(W - 64, y + 6, 1, ROWH - 12, true);
    kText("...", W - 64 + (64 - kTextW("...", boldFont)) / 2, y + 12, boldFont, false);
    ago(n->heard, when);
    kText(when, W - 72 - kTextW(when, stdFont), y + 6, stdFont, false);
    kcFit(n->nick[0] ? n->nick : n->name, 52, y + 2, W - 52 - 72 - 90, n->ign ? stdFont : largeFont, false);
    t[0] = 0;
    if (n->ign) k += StrPrintF(t + k, "hidden  ");
    if (n->type == 2) k += StrPrintF(t + k, "repeater  ");
    if (n->type == 3) k += StrPrintF(t + k, "room  ");
    if (n->hops == 0) k += StrPrintF(t + k, "direct  ");
    else if (n->hops > 0) k += StrPrintF(t + k, "%d hop%s  ", n->hops, n->hops > 1 ? "s" : "");
    if (n->hasSnr) k += StrPrintF(t + k, "SNR %d  ", n->snr);
    if (n->batt > 100) k += StrPrintF(t + k, "on power");
    else if (n->batt >= 0) k += StrPrintF(t + k, "battery %d%%", n->batt);
    kcFit(t, 52, y + 29, W - 52 - 72, stdFont, false);
    kFill(0, y + ROWH - 1, W, 1, true);
  }
  btn(2000, inChat ? "Done" : "Back", 8, 78, false);
  if (nign) btn(2007, showIgn ? "Hide hidden" : "Show hidden", 94, 150, showIgn);
  pager(nvis, per);
  if (inChat) {   // the first page: what the list's bar would hold
    btn(2005, "Sensors", W - 290, 106, false);
    btn(2004, "Set up", W - 180, 84, false);
  }
  btn(2006, "Map", W - 90, 82, false);
}
static Node *selNode(void) {
  UInt16 i;
  for (i = 0; i < nnodes; i++) if (!StrCompare(nodes[i].key, selKey)) return &nodes[i];
  return NULL;
}
static void drawNodeSheet(void) {   // one node: what is known, a name of your own, star and hide
  Node *n = selNode();
  char t[96], when[16];
  Coord y = KTITLE + 12;
  UInt16 k;
  if (!n) { kText("This node is gone.", 8, y, stdFont, false); btn(2000, "Back", 8, 78, false); return; }
  kcFit(n->nick[0] ? n->nick : n->name, 8, y, W - 16, largeBoldFont, false);
  y += 34;
  if (n->nick[0]) { StrPrintF(t, "Calls itself %s", n->name); kcFit(t, 8, y, W - 16, stdFont, false); y += 26; }
  StrPrintF(t, "Short name %s   id %s", n->shrt[0] ? n->shrt : "-", n->key);
  kcFit(t, 8, y, W - 16, stdFont, false); y += 26;
  ago(n->heard, when);
  k = StrPrintF(t, "%s   heard %s", n->type == 2 ? "Repeater" : n->type == 3 ? "Room" : "Node", when);
  kcFit(t, 8, y, W - 16, stdFont, false); y += 26;
  t[0] = 0; k = 0;
  if (n->hops == 0) k += StrPrintF(t + k, "direct  ");
  else if (n->hops > 0) k += StrPrintF(t + k, "%d hop%s  ", n->hops, n->hops > 1 ? "s" : "");
  if (n->hasSnr) k += StrPrintF(t + k, "SNR %d  ", n->snr);
  if (n->batt > 100) k += StrPrintF(t + k, "on power");
  else if (n->batt >= 0) k += StrPrintF(t + k, "battery %d%%", n->batt);
  if (t[0]) { kcFit(t, 8, y, W - 16, stdFont, false); y += 26; }
  kcFit(n->hasPos ? "Has told its position (see the Map)." : "No position known.", 8, y, W - 16, stdFont, false);
  y += 40;
  kText("Your own name for it (only on this Kindle)", 8, y, boldFont, false);
  y += 28;
  { KButton *b = kAdd(2010, "", 8, y, W - 124, 44); kDrawButton(b, stdFont);
    b = kAdd(3501, "Save", W - 108, y, 100, 44); kDrawButton(b, boldFont);
    { RectangleType r; FormType *frm = FrmGetActiveForm();
      RctSetRectangle(&r, 20, y + 10, W - 148, 26);
      FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, QueryField), &r);
      FldDrawField(field()); } }
  y += 62;
  kText(n->fav ? "A star: it is at the top of the list." : "Tap Star to keep it at the top of the list.", 8, y, stdFont, false);
  y += 26;
  kText(n->ign ? "Hidden: not in the list unless you ask for it." : "Hide a node you do not want to see in the list.", 8, y, stdFont, false);
  btn(2000, "Back", 8, 78, false);
  btn(3500, "Write", 94, 84, false);
  btn(3502, "Star", 186, 100, n->fav);
  btn(3503, "Hide", 294, 100, n->ign);
}

#define KBD "/PALM/Keyboard"
static Boolean bleRead(void) {   // the nodes kbt hears with the serial service; true when the list changed
  static char buf[4000];
  char *p = buf, *f[9];
  FileRef fr;
  UInt32 got = 0, size = 0, sum = 0, i;
  UInt16 a, b;
  buf[0] = 0;
  if (vol != 0xffff && VFSFileOpen(vol, KBD "/state", vfsModeRead, &fr) == errNone) {
    VFSFileSize(fr, &size);
    VFSFileRead(fr, size < sizeof(buf) - 1 ? size : sizeof(buf) - 1, buf, &got);
    VFSFileClose(fr);
    buf[got] = 0;
  }
  nbles = 0;
  while (fields(&p, f, 9)) {
    if (StrCompare(f[0], "l") || StrCompare(f[5], "1") || nbles == MAXBLE) continue;   // only nodes that offer the serial service
    copy(bles[nbles].mac, f[1], 18); copy(bles[nbles].name, f[3][0] ? f[3] : f[1], 32);
    bles[nbles].atype = f[8][0] == '0' ? 0 : 1;
    bles[nbles].rssi = f[2][0] == '-' ? -StrAToI(f[2] + 1) : StrAToI(f[2]);
    for (i = 0; f[1][i]; i++) sum = sum * 31 + (UInt8)f[1][i];   // who is there, not how loud: no redraw for every change of signal
    for (i = 0; f[3][i]; i++) sum = sum * 31 + (UInt8)f[3][i];
    nbles++;
  }
  if (sum == bleSum && bleSum) return false;
  bleSum = sum;
  for (a = 1; a < nbles; a++) for (b = a; b > 0 && bles[b].rssi > bles[b - 1].rssi; b--) { BleRow t = bles[b]; bles[b] = bles[b - 1]; bles[b - 1] = t; }
  return true;
}
static void bleScan(Boolean on) {   // kbt.sh copies its state to PALM/Keyboard while "active" is there
  if (on) { kWriteFile(KBD, KBD "/active", "1", 1); kWriteFile(KBD, KBD "/request", "lescan\n", 7); }
  else if (vol != 0xffff) { kWriteFile(KBD, KBD "/request", "lestop\n", 7); VFSFileDelete(vol, KBD "/active"); }
}
static void drawPin(void) {
  RectangleType r;
  FormType *frm = FrmGetActiveForm();
  Coord y = KTITLE + 30;
  kText("Your node asks for a number.", 8, y, boldFont, false);
  y += 30;
  kText("It shows six digits on its screen.", 8, y, stdFont, false);
  y += 22;
  kText("Type them here:", 8, y, stdFont, false);
  y += 36;
  kAdd(2010, "", 8, y, W - 16, 52);
  kFrame(8, y, W - 16, 52, 2);
  RctSetRectangle(&r, 20, y + 12, W - 40, 28);
  FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, QueryField), &r);
  FldDrawField(field());
  y += 70;
  if (why[0]) kcFit(why, 8, y, W - 16, stdFont, false);
  btn(2000, "Cancel", 8, 100, false);
  btn(2023, "Pair", W - 118, 110, true);
}
static void drawSetup(void) {
  char t[96];
  Coord y = KTITLE + 40;
  kcStatus("The Kindle has no LoRa: it talks to your node.");
  kText("Network", 8, y, boldFont, false);
  y += 26;
  { KButton *b = kAdd(2020, "Meshtastic", 8, y, (W - 24) / 2, 44); b->on = !StrCompare(netSel, "meshtastic"); kDrawButton(b, boldFont);
    b = kAdd(2021, "MeshCore", 16 + (W - 24) / 2, y, (W - 24) / 2, 44); b->on = !StrCompare(netSel, "meshcore"); kDrawButton(b, boldFont); }
  y += 58;
  { Boolean canBle = !StrCompare(netSel, "meshcore");
    KButton *b = kAdd(2030, "Wi-Fi", 8, y, (W - 24) / 2, 40); b->on = !useBle; kDrawButton(b, boldFont);
    b = kAdd(2031, "Bluetooth", 16 + (W - 24) / 2, y, (W - 24) / 2, 40); b->on = useBle && canBle; b->off = !canBle; kDrawButton(b, boldFont);
    y += 52; }
  if (!useBle || StrCompare(netSel, "meshcore")) {
    kText("The node's address on your Wi-Fi", 8, y, boldFont, false);
    y += 26;
    { KButton *b = kAdd(2010, "", 8, y, W - 16, 42); kDrawButton(b, stdFont); }
    { RectangleType r;
      FormType *frm = FrmGetActiveForm();
      RctSetRectangle(&r, 20, y + 9, W - 40, 26);
      FrmSetObjectBounds(frm, FrmGetObjectIndex(frm, QueryField), &r);
      FldDrawField(field()); }
    y += 52;
    kText(StrCompare(netSel, "meshcore") ? "For example 192.168.1.40. Bluetooth: MeshCore only." : "For example 192.168.1.40", 8, y, stdFont, false);
    y += 30;
  } else {
    UInt16 i, rows = (H - 46 - 40 - y - 30) / 46;
    kText("Nodes nearby (Bluetooth on)", 8, y, boldFont, false);
    y += 28;
    if (!nbles) { kText("Listening... none heard yet.", 8, y + 6, stdFont, false); y += 36; }
    for (i = 0; i < nbles && i < rows; i++, y += 46) {
      KButton *b = kAdd(2040 + i, "", 8, y, W - 16, 42);
      Boolean chosen = !StrCompare(bles[i].mac, bleSel);
      b->on = chosen; kDrawButton(b, boldFont);
      kText(bles[i].name, 20, y + 10, boldFont, chosen);
      StrPrintF(t, "%s%ld dBm", bles[i].rssi < 0 ? "-" : "", bles[i].rssi < 0 ? -bles[i].rssi : bles[i].rssi);
      kText(t, W - 24 - kTextW(t, stdFont), y + 12, stdFont, chosen);
    }
  }
  connState(t);
  if (StrCompare(state, "setup")) kcFit(t, 8, y, W - 16, stdFont, false);
  btn(2000, "Back", 8, 78, false);
  btn(2022, "Connect", W - 118, 110, true);
}

// the node's own GPS and sensors (MeshCore): meshd asks the node every 5 s while this page is open and writes PALM/Mesh/sensors
static UInt32 senseSum;
static UInt32 sumOf(const char *s) { UInt32 h = 5381; while (*s) h = h * 33 + (UInt8)*s++; return h; }
static UInt32 senseOf(const char *s) {   // the time line changes every few seconds and is not shown
  if (s[0] == 't' && s[1] == '|') { while (*s && *s != '\n') s++; }
  return sumOf(s);
}
static void drawSense(void) {
  static char buf[1400], copy1[1400];
  char *p, *f[5], t[96];
  Coord y = KTITLE + 44;
  Boolean fix = false;
  Int16 gps = -1;
  kcStatus(!StrCompare(netname, "meshcore") ? "What your own node reports" : "Sensors need a MeshCore node for now");
  readFile("sensors", buf, sizeof(buf));
  senseSum = senseOf(buf);
  MemMove(copy1, buf, sizeof(buf));   // fields() cuts the lines in place: one pass for the position, one for the readings
  for (p = copy1; fields(&p, f, 5);) {
    if (!StrCompare(f[0], "v") && !StrCompare(f[1], "gps")) gps = !StrCompare(f[2], "on");
    else if (!StrCompare(f[0], "g")) {
      fix = true;
      kText("Position", 8, y, boldFont, false); StrPrintF(t, "%s, %s", f[1], f[2]); kcFit(t, 176, y, W - 184, stdFont, false); y += 34;
      kText("Height", 8, y, boldFont, false); StrPrintF(t, "%s m", f[3]); kcFit(t, 176, y, W - 184, stdFont, false); y += 34;
    }
  }
  if (!fix) { kText("Position", 8, y, boldFont, false); kcFit(gps == 1 ? "waiting for a fix" : gps == 0 ? "GPS is off" : "no GPS reported", 176, y, W - 184, stdFont, false); y += 34; }
  for (p = buf; fields(&p, f, 5);) {
    const char *unit = "", *name = f[2];
    if (StrCompare(f[0], "m")) continue;
    if (!StrCompare(f[2], "temperature")) { unit = " C"; name = "Temperature"; }
    else if (!StrCompare(f[2], "humidity")) { unit = " %"; name = "Humidity"; }
    else if (!StrCompare(f[2], "pressure")) { unit = " hPa"; name = "Pressure"; }
    else if (!StrCompare(f[2], "voltage")) { unit = " V"; name = "Voltage"; }
    else if (!StrCompare(f[2], "current")) { unit = " A"; name = "Current"; }
    else if (!StrCompare(f[2], "altitude")) { unit = " m"; name = "Altitude"; }
    else if (!StrCompare(f[2], "light")) { unit = " lx"; name = "Light"; }
    if (y + 34 > H - 60) break;
    kText(name, 8, y, boldFont, false); StrPrintF(t, "%s%s", f[3], unit); kcFit(t, 176, y, W - 184, stdFont, false); y += 34;
  }
  if (!buf[0]) kText(!StrCompare(state, "on") ? "Asking the node..." : "Not connected.", 8, y, stdFont, false);
  btn(2000, "Back", 8, 78, false);
  if (!StrCompare(netname, "meshcore")) btn(2060, gps == 1 ? "GPS off" : "GPS on", W - 130, 122, gps != 1);
}
static void draw(void);
// ------------------------------------------------------------------ the map: where the nodes are
// The nodes that told their position (PALM/Mesh/positions) on Offgrid's map packs. Nothing is kept: the pack is the one
// that holds the nodes (else the first), centred on your node when it knows where it is, else on the middle of the nodes.
#define MAPB (H - 70)   // the map's bottom: the credit, then the buttons
typedef struct { Coord x, y; Int16 n; UInt8 lab; } Mark;   // n: the node, -1 your own; lab: its name 1 right, 2 left, 0 none
static Mark marks[MAXND + 1];
static UInt16 nmarks;
static char mapSel[16];      // the key of the node tapped ("me": yours), "" none
static Boolean mapAuto;      // the view as it opened: follows new positions until moved or zoomed
static Coord downX, downY;   // where the pen went down, for a drag
static const char *shortName(Node *n) {   // Meshtastic has a short name; MeshCore only the long one, cut
  static char t[10];
  if (n->shrt[0]) return n->shrt;
  copy(t, n->name, 9);
  return t;
}
static double sqrtD(double x) { double r = x > 1 ? x : 1; Int16 i; if (x <= 0) return 0; for (i = 0; i < 30; i++) r = (r + x / r) / 2; return r; }
static void away(double la, double lo, double lb, double lob, char *out) {   // "1.2 km NE": from a to b, flat earth (as Offgrid)
  double dy = (lb - la) * 111195.0, dx = (lob - lo) * 111195.0 * mapCosd((la + lb) / 2), m = sqrtD(dx * dx + dy * dy);
  double ax = dx < 0 ? -dx : dx, ay = dy < 0 ? -dy : dy;
  const char *w = ax < ay * 0.4142 ? (dy > 0 ? "N" : "S") : ay < ax * 0.4142 ? (dx > 0 ? "E" : "W") : dy > 0 ? (dx > 0 ? "NE" : "NW") : (dx > 0 ? "SE" : "SW");
  if (m < 1000) StrPrintF(out, "%ld m", (Int32)(m + 0.5));
  else if (m < 10000) StrPrintF(out, "%ld.%ld km", (Int32)(m / 1000), (Int32)((m - (Int32)(m / 1000) * 1000) / 100));
  else StrPrintF(out, "%ld km", (Int32)(m / 1000 + 0.5));
  if (m >= 5) { StrCat(out, " "); StrCat(out, w); }
}
static void clockAt(UInt32 unix, char *out) {   // local hh:mm of a unix time (tz.h: the zone the Palm clock shows)
  Int32 m = (Int32)(((UInt32)((Int32)unix + ktzOffset()) / 60) % 1440);
  StrPrintF(out, "%02ld:%02ld", m / 60, m % 60);
}
static Boolean inPack(double la, double lo) {   // on the pack loaded
  Int32 x, y;
  toMap(la, lo, &x, &y);
  return x >= 0 && y >= 0 && x <= (Int32)mapNx[0] * mapT[0] * 10 && y <= (Int32)mapNy[0] * mapT[0] * 10;
}
static UInt16 withPos(Boolean onMap) {   // the nodes with a position (on this pack only: onMap)
  UInt16 i, k = 0;
  for (i = 0; i < nnodes; i++) if (nodes[i].hasPos && (!onMap || inPack(nodes[i].lat, nodes[i].lon))) k++;
  return k;
}
static Boolean nodesMiddle(double *la, double *lo) {   // the average of the positions of the nodes on this pack
  double a = 0, b = 0;
  UInt16 i, k = 0;
  for (i = 0; i < nnodes; i++) if (nodes[i].hasPos && inPack(nodes[i].lat, nodes[i].lon)) { a += nodes[i].lat; b += nodes[i].lon; k++; }
  if (!k) return false;
  *la = a / k; *lo = b / k;
  return true;
}
static Boolean fitsAt(UInt8 lvl) {   // everything with a position on this pack is in view at this level, around the centre
  Int32 hw = (Int32)(W / 2 - 30) * mapT[lvl] * 10 / 256, hh = (Int32)((MAPB - KTITLE - 28) / 2 - 30) * mapT[lvl] * 10 / 256, x, y;
  UInt16 i;
  for (i = 0; i <= nnodes; i++) {
    double a = i < nnodes ? nodes[i].lat : myLat, b = i < nnodes ? nodes[i].lon : myLon;
    if (i < nnodes ? !nodes[i].hasPos : !myHave) continue;
    if (!inPack(a, b)) continue;   // not on this map at all
    toMap(a, b, &x, &y);
    if (x - mapCx > hw || mapCx - x > hw || y - mapCy > hh || mapCy - y > hh) return false;
  }
  return true;
}
// the centre (your node, else the middle of the nodes, else the pack's) and the closest level at which all on the pack fit
static void mapCentre(Boolean onMe) {
  double la, lo;
  UInt16 i, k;
  UInt8 lvl;
  if (!mapHave) return;
  k = withPos(true) + (myHave && inPack(myLat, myLon) ? 1 : 0);
  if ((onMe || !withPos(true)) && myHave) toMap(myLat, myLon, &mapCx, &mapCy);
  else if (nodesMiddle(&la, &lo)) toMap(la, lo, &mapCx, &mapCy);
  else { mapCx = (Int32)mapNx[0] * mapT[0] * 5; mapCy = (Int32)mapNy[0] * mapT[0] * 5; }
  for (lvl = k > 1 ? 0 : 1; lvl < 2 && !fitsAt(lvl); lvl++);
  mapLvl = lvl;
  if (lvl == 2 && !fitsAt(2) && !((onMe || !withPos(true)) && myHave) && withPos(true) > 1) {   // too far apart for their average: the middle of their box
    Int32 x0 = 0x7fffffffL, x1 = -0x7fffffffL, y0 = 0x7fffffffL, y1 = -0x7fffffffL, x, y;
    for (i = 0; i < nnodes; i++) {
      if (!nodes[i].hasPos || !inPack(nodes[i].lat, nodes[i].lon)) continue;
      toMap(nodes[i].lat, nodes[i].lon, &x, &y);
      if (x < x0) x0 = x;
      if (x > x1) x1 = x;
      if (y < y0) y0 = y;
      if (y > y1) y1 = y;
    }
    mapCx = x0 / 2 + x1 / 2; mapCy = y0 / 2 + y1 / 2 - 14L * mapT[2] * 10 / 256;   // a little up: the line on top covers 28
  }
}
static void mapEnter(void) {   // the pack that holds your node, else the one with the most nodes on it
  UInt16 i, best = 0, most = 0;
  mapFind();
  mapHave = false;
  for (i = 0; i < npacks; i++) {
    UInt16 k;
    if (!mapLoad(packs[i])) continue;
    if (myHave && inPack(myLat, myLon)) { best = i; break; }
    k = withPos(true);
    if (k > most) { most = k; best = i; }
  }
  if (npacks && (i == npacks || StrCompare(mapPack, packs[best]))) mapLoad(packs[best]);
  mapSel[0] = 0; mapAuto = true;
  mapCentre(true);
}
static void markDot(Coord x, Coord y, Boolean me) {
  if (me) { disc_(x, y, 14, false); disc_(x, y, 11, true); disc_(x, y, 7, false); disc_(x, y, 3, true); }   // yours: a target
  else { disc_(x, y, 9, false); disc_(x, y, 7, true); }                                                   // a node: a black dot
}
static Boolean mapTarget(double *la, double *lo) {   // the place a map is wanted for: your node, else the first node with a position
  UInt16 i;
  if (myHave) { *la = myLat; *lo = myLon; return true; }
  for (i = 0; i < nnodes; i++) if (nodes[i].hasPos) { *la = nodes[i].lat; *lo = nodes[i].lon; return true; }
  return false;
}
static Boolean mapCovers(void) {
  double la, lo;
  return mapHave && (!mapTarget(&la, &lo) || inPack(la, lo));
}
static Boolean mapReload(void) { mapEnter(); return mapCovers(); }   // for mapFetchPoll
static void drawMapInfo(void) {   // the marker tapped, over the bottom of the map
  char t[96], u[24], w[16];
  Coord y = MAPB - 128;
  Int16 i;
  Node *n = NULL;
  KButton *b;
  for (i = 0; i < nnodes; i++) if (!StrCompare(nodes[i].key, mapSel)) n = &nodes[i];
  if (!n && StrCompare(mapSel, "me")) { mapSel[0] = 0; return; }
  if (n && !n->hasPos) { mapSel[0] = 0; return; }
  kFill(0, y - 4, W, 132, true); kFill(0, y - 2, W, 130, false);
  if (!n) {   // your own node
    StrPrintF(t, "Your node%s%s", me[0] ? ": " : "", me);
    kcFit(t, 12, y + 2, W - 24, boldFont, false);
    { char a[16], c[16]; Int32 v; 
      v = (Int32)(myLat * 100000 + (myLat < 0 ? -0.5 : 0.5)); StrPrintF(a, "%s%ld.%05ld", v < 0 ? "-" : "", (v < 0 ? -v : v) / 100000, (v < 0 ? -v : v) % 100000);
      v = (Int32)(myLon * 100000 + (myLon < 0 ? -0.5 : 0.5)); StrPrintF(c, "%s%ld.%05ld", v < 0 ? "-" : "", (v < 0 ? -v : v) / 100000, (v < 0 ? -v : v) % 100000);
      StrPrintF(t, "%s, %s", a, c); }
    kText(t, 12, y + 30, stdFont, false);
    kText("The position your node reports.", 12, y + 52, stdFont, false);
  } else {
    kcFit(n->name, 12, y + 2, W - 24, boldFont, false);
    if (myHave) { away(myLat, myLon, n->lat, n->lon, u); StrPrintF(t, "%s from you", u); }
    else StrCopy(t, "Distance: your node's position is not known.");
    kcFit(t, 12, y + 30, W - 24, stdFont, false);
    ago(n->heard, u);
    if (!n->heard) StrCopy(t, "Not heard yet.");
    else {
      clockAt(n->heard, w);
      if (!StrCompare(u, "now")) StrPrintF(t, "Last heard just now, %s", w);
      else if (ktzUtc() - n->heard < 86400) StrPrintF(t, "Last heard %s ago, %s", u, w);
      else StrPrintF(t, "Last heard %s ago", u);
    }
    kcFit(t, 12, y + 52, W - 24, stdFont, false);
    b = kAdd(2085, "Write", 12, y + 80, 140, 40); kDrawButton(b, boldFont);
  }
  b = kAdd(2086, "Close", W - 132, y + 80, 120, 40); kDrawButton(b, boldFont);
}
static void drawMap(void) {
  char t[96];
  RectangleType clip, old;
  UInt16 i, k = withPos(false), shown = 0;
  KButton *b;
  mL = 0; mT = KTITLE; mR = W; mB = MAPB;
  nmarks = 0;
  if (!mapHave) {
    Coord y = KTITLE + 30;
    kText("No map yet.", 12, y, boldFont, false);
    y += 34 + 22 * kcWrap("Get map fetches the area around a node once and keeps it, for this and every other app. It needs Wi-Fi and a position.", 12, y + 34, W - 24, false, 8);
    StrPrintF(t, k == 1 ? "%u node has told its position." : "%u nodes have told their position.", k);
    kText(t, 12, y + 16, stdFont, false);
    if (mapMsg[0]) kText(mapMsg, 12, y + 42, stdFont, false);
  } else {
    UInt16 on = withPos(true);
    mapBegin();
    mapControlsAvoid(mapSel[0] ? MAPB - 134 : MAPB - 44);
    if (myHave) { Int32 x, y; toMap(myLat, myLon, &x, &y); marks[nmarks].x = mapSX(x); marks[nmarks].y = mapSY(y); marks[nmarks].n = -1; marks[nmarks].lab = 0; nmarks++; }
    for (i = 0; i < nnodes; i++) {   // the nodes on screen
      Int32 x, y;
      Coord sx, sy;
      if (!nodes[i].hasPos) continue;
      toMap(nodes[i].lat, nodes[i].lon, &x, &y);
      sx = mapSX(x); sy = mapSY(y);
      if (sx < mL - 20 || sx > mR + 20 || sy < mT - 20 || sy > mB + 20) continue;
      marks[nmarks].x = sx; marks[nmarks].y = sy; marks[nmarks].n = (Int16)i; marks[nmarks].lab = 0; nmarks++;
      if (sx >= mL + 4 && sx < mR - 4 && sy >= mT + 32 && sy < mB - 4) shown++;   // in view, also under the line on top
    }
    t[0] = 0;   // the line on top, when something is worth saying
    if (mapMsg[0]) StrCopy(t, mapMsg);
    else if (!k) StrCopy(t, myHave ? "No other node has told its position yet." : "No node has told its position yet.");
    else if (!on) StrPrintF(t, "The nodes are outside this map (%s).", mapName);
    else if (!shown) StrCopy(t, "No node in this part of the map: tap All.");
    else if (!myHave) StrCopy(t, "Your node's position is not known.");
    else if (shown < on) StrPrintF(t, "%u node%s not in view: tap All.", on - shown, on - shown == 1 ? " is" : "s are");
    else if (on < k) StrPrintF(t, "%u node%s outside this map.", k - on, k - on == 1 ? " is" : "s are");
    // boxes no place label may cover: the scale bar, the line on top, the markers and the names that fit
    mapAvoid(W - 150, mB - 28, 150, 28);
    mapAvoid(W - 58, mB - 138, 58, 94);
    if (t[0]) mapAvoid(0, mT, W, 28);
    for (i = 0; i < nmarks && nmhit < MAXHIT - 16; i++) mapAvoid(marks[i].x - 14, marks[i].y - 14, 28, 28);
    for (i = 0; i < nmarks && nmhit < MAXHIT - 16; i++) {
      Coord w;
      if (marks[i].n < 0) continue;
      w = kTextW(shortName(&nodes[marks[i].n]), boldFont) + 6;
      if (marks[i].x + 15 + w <= mR && boxFree(marks[i].x + 15, marks[i].y - 11, w, 22)) { marks[i].lab = 1; mapAvoid(marks[i].x + 15, marks[i].y - 11, w, 22); }
      else if (marks[i].x - 15 - w >= mL && boxFree(marks[i].x - 15 - w, marks[i].y - 11, w, 22)) { marks[i].lab = 2; mapAvoid(marks[i].x - 15 - w, marks[i].y - 11, w, 22); }   // on the left
    }
    WinGetClip(&old);
    RctSetRectangle(&clip, mL, mT, mR - mL, mB - mT);
    WinSetClip(&clip);
    mapDrawTiles();
    for (i = nmarks; i-- > 0;) {   // the nodes, their names, yours on top
      Mark *m = &marks[i];
      Boolean sel = m->n < 0 ? !StrCompare(mapSel, "me") : !StrCompare(mapSel, nodes[m->n].key);
      markDot(m->x, m->y, m->n < 0);
      if (sel) kFrame(m->x - 17, m->y - 17, 34, 34, 3);
      if (m->lab) {
        const char *s = shortName(&nodes[m->n]);
        Coord w = kTextW(s, boldFont) + 6, x = m->lab == 1 ? m->x + 15 : m->x - 15 - w;
        kFill(x, m->y - 11, w, 22, false); kText(s, x + 3, m->y - 10, boldFont, false);
      }
    }
    if (t[0]) {
      kFill(mL, mT, mR - mL, 26, false); kFill(mL, mT + 26, mR - mL, 2, true);
      kcFit(t, 8, mT + 3, W - 16, stdFont, false);
    }
    WinSetClip(&old);
    scaleBar(H - 68);
  }
  btn(2000, "Back", 8, 78, false);
  if (mapHave) {   // above the panel when one is open
    Coord zb = mapSel[0] ? MAPB - 134 : MAPB - 44;
    mapPanButtons(2090, zb, false, false);
    mapZoomButtons(2081, 2080, zb, mapLvl == 0, mapLvl == 2);
  }
  b = kAdd(2082, "Me", 94, H - 46, 70, 40); b->off = !mapHave || !myHave; kDrawButton(b, boldFont);
  { double la, lo;
    if (!mapCovers() && !mapWait && mapTarget(&la, &lo)) { b = kAdd(2084, "Get map", 172, H - 46, 120, 40); kDrawButton(b, boldFont); } }
  b = kAdd(2083, "All", W - 90, H - 46, 82, 40); b->off = !mapHave || !withPos(true); kDrawButton(b, boldFont);
  if (mapHave && mapSel[0]) drawMapInfo();
}
static void mapTap(Coord x, Coord y) {   // the nearest marker within reach, else the selection goes
  UInt16 i;
  Int32 best = 24 * 24;
  Int16 hit = -1;
  if (!mapHave || y < mT || y >= mB) return;
  if (mapSel[0] && y >= MAPB - 132) return;   // on the panel
  for (i = 0; i < nmarks; i++) {
    Int32 dx = x - marks[i].x, dy = y - marks[i].y;
    if (dx * dx + dy * dy < best) { best = dx * dx + dy * dy; hit = (Int16)i; }
  }
  if (hit >= 0) copy(mapSel, marks[hit].n < 0 ? "me" : nodes[marks[hit].n].key, sizeof(mapSel));
  else if (mapSel[0]) mapSel[0] = 0;
  else return;
  draw();
}
static void mapMove(Coord dx, Coord dy) {   // screen pixels (arrows, drag)
  Int32 T = mapT[mapLvl];
  mapCx += (Int32)dx * T * 10 / 256; mapCy += (Int32)dy * T * 10 / 256;
  mapAuto = false;
  draw();
}
static Boolean mapDrag(Coord x, Coord y) {   // a drag on the map moves it
  if (!mapHave || downY < mT || downY >= mB || (downX - x) * (downX - x) + (downY - y) * (downY - y) <= 64) return false;
  if (mapSel[0] && downY >= mB - 132) return false;   // on the panel
  mapMove(downX - x, downY - y);
  return true;
}
// The service raises its counter for every packet the node hears, mostly for nothing you can see. The page is painted
// again only when what it shows is different: at once for text, rows and their order (a tap goes by the row), at most
// every half minute for what only wobbles (signal, hops, battery, when a node was heard).
static UInt32 shownHard, shownSoft, shownAt;
static UInt32 mix(UInt32 h, const void *p, UInt16 n) { const UInt8 *b = p; while (n--) h = (h ^ *b++) * 16777619u; return h; }
static UInt32 mixS(UInt32 h, const char *t) { return mix(h, t, StrLen(t) + 1); }
static void shows(UInt32 *hard, UInt32 *soft) {
  UInt32 h = 2166136261u, l = 2166136261u;
  char when[16];
  UInt16 i;
  h = mixS(mixS(mixS(mixS(h, state), why), netname), me);
  h = mixS(mixS(h, linkKind), curName);
  h = mix(h, &maxText, sizeof(maxText));
  if (view == V_LIST) {
    h = mix(h, &nchats, sizeof(nchats));
    for (i = 0; i < nchats; i++) {
      h = mixS(mixS(mixS(h, chats[i].key), chats[i].name), chats[i].line);
      h = mix(h, &chats[i].unread, sizeof(chats[i].unread));
      ago(chats[i].at, when); h = mixS(h, when);
    }
  } else if (view == V_CHAT) {
    for (i = 0; i < nmsg; i++) if (!StrCompare(msgs[i].chat, cur)) {
      h = mixS(mixS(mixS(h, msgs[i].from), msgs[i].text), msgs[i].state);
      ago(msgs[i].time, when); h = mixS(h, when);
    }
  } else if (view == V_NODES || view == V_NODE) {
    h = mix(mix(h, &nvis, sizeof(nvis)), &nign, sizeof(nign));
    for (i = 0; i < nvis; i++) {
      Node *n = &nodes[vis[i]];
      if (view == V_NODE && StrCompare(n->key, selKey)) continue;
      h = mixS(mixS(mixS(h, n->key), n->name), n->nick);
      h = mix(mix(h, &n->fav, sizeof(n->fav)), &n->ign, sizeof(n->ign));
      h = mix(h, &n->hasPos, sizeof(n->hasPos));
      l = mix(mix(l, &n->hops, sizeof(n->hops)), &n->snr, sizeof(n->snr));
      l = mix(l, &n->batt, sizeof(n->batt));
      ago(n->heard, when); l = mixS(l, when);
    }
  } else h = mix(h, &rev, sizeof(rev));   // the other pages: as before
  *hard = h;
  *soft = l;
}

static void draw(void) {
  shows(&shownHard, &shownSoft);
  shownAt = TimGetTicks();
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  kTitle(view == V_CHAT ? curName : view == V_NODE ? "Node" : view == V_SENSE ? "Sensors" : view == V_NODES ? "Nodes" : view == V_MAP ? "Map" : view == V_SETUP ? "Set up" : view == V_PIN ? "Pair" : "Mesh", view == V_SETUP || view == V_PIN ? NULL : netTitle());
  FrmHideObject(FrmGetActiveForm(), FrmGetObjectIndex(FrmGetActiveForm(), QueryField));
  if (view == V_CHAT || view == V_PIN || view == V_NODE || (view == V_SETUP && !(useBle && !StrCompare(netSel, "meshcore")))) FrmShowObject(FrmGetActiveForm(), FrmGetObjectIndex(FrmGetActiveForm(), QueryField));
  if (view == V_LIST) drawList();
  else if (view == V_CHAT) drawChat();
  else if (view == V_NODES) drawNodes();
  else if (view == V_NODE) drawNodeSheet();
  else if (view == V_PIN) drawPin();
  else if (view == V_SENSE) drawSense();
  else if (view == V_MAP) drawMap();
  else drawSetup();
}

// ------------------------------------------------------------------ what a tap does
static Boolean scanning;
static UInt32 scanAt;
static void go(UInt8 v) {
  if (typing) stopTyping();
  if (view == V_SENSE && v != V_SENSE) request("sense off");
  if (v == V_SENSE && view != V_SENSE) request("sense on");
  view = v; page = 0; kFocus = 0; quick = false;
  if (scanning && v != V_SETUP) { bleScan(false); scanning = false; }
  if (v == V_SETUP) {
    static char buf[200];
    request("idle");   // meshd lets the node go while we choose
    char *p = buf, *f[1];
    netSel[0] = host[0] = bleSel[0] = 0; useBle = false;
    readFile("account", buf, sizeof(buf));
    while (fields(&p, f, 1)) {
      if (!StrNCompare(f[0], "net ", 4)) copy(netSel, f[0] + 4, sizeof(netSel));
      if (!StrNCompare(f[0], "host ", 5)) copy(host, f[0] + 5, sizeof(host));
      if (!StrNCompare(f[0], "ble ", 4)) { copy(bleSel, f[0] + 4, sizeof(bleSel)); useBle = true; if (StrLen(bleSel) > 18) { copy(bleType, bleSel + 18, sizeof(bleType)); bleSel[17] = 0; } }
    }
    if (useBle) { bleSum = 0; bleRead(); bleScan(true); scanning = true; scanAt = TimGetTicks(); }
    if (!netSel[0]) StrCopy(netSel, "meshtastic");
    fieldSet(host);
  } else fieldSet("");
  load();
  if (v == V_MAP) mapEnter();
  draw();
}
// with the messages in Chat: a note says which chat, then Chat starts
static void openInChat(const char *key, const char *name) {
  static char note[80];
  LocalID id;
  UInt16 card;
  DmSearchStateType st;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kcht', true, &card, &id) != errNone) { FrmCustomAlert(InfoAlert, "Install Chat from App Shelf, or switch Messages in Chat off in the menu.", "", ""); draw(); return; }
  StrPrintF(note, "mesh|%s|%s\n", key, name);
  kWriteFile("/PALM/Chat", "/PALM/Chat/open", note, StrLen(note));
  SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
static void openChat(const char *key, const char *name) {
  if (inChat) { openInChat(key, name); return; }
  copy(cur, key, sizeof(cur));
  copy(curName, name, 17);
  go(V_CHAT);
}
static void send(void) {
  static char line[260];
  const char *t = fieldText();
  if (!t[0]) return;
  if (StrLen(t) > maxText) return;
  StrPrintF(line, "send %s ", cur);
  copy(line + StrLen(line), t, sizeof(line) - StrLen(line));
  request(line);
  fieldSet("");
  quick = false;
  draw();
}
static void connect(void) {
  static char text[200];
  const char *t = fieldText();
  while (*t == ' ') t++;
  if (useBle && !StrCompare(netSel, "meshcore")) {
    if (!bleSel[0]) return;   // pick a node first
    StrPrintF(text, "net meshcore\nble %s %s\n", bleSel, bleType);
  } else {
    StrPrintF(text, "net %s\nhost ", netSel);
    copy(text + StrLen(text), t, 64);
    StrCat(text, "\n");
  }
  writeFile("account", text);
  request("reload");
  go(HOME_VIEW);
}
static void pairNow(void) {
  static char line[24];
  const char *t = fieldText();
  UInt16 i, n = 0;
  for (i = 0; t[i]; i++) if (t[i] >= '0' && t[i] <= '9') n++;
  if (n != 6 || StrLen(t) != 6) { copy(why, "Six digits, please.", sizeof(why)); draw(); return; }
  StrPrintF(line, "pin %s", t);
  request(line);
  fieldSet("");
  copy(why, "", sizeof(why));
  draw();
}
static void cancelPair(void) {   // let the node go and start over in Set up
  writeFile("account", "net meshcore\n");
  request("reload");
  go(V_SETUP);
}
static Boolean tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  UInt16 id;
  if (!b) { if (view == V_MAP) mapTap(x, y); return false; }
  id = b->id;
  if (id == 2000 && view == V_PIN) cancelPair();
  else if (id == 2000 && view == V_NODE) go(V_NODES);
  else if (id == 2000) { if (view == HOME_VIEW) return true; if (view == V_SETUP) request("reload"); go(HOME_VIEW); }
  else if (id == 2001) { if (page) page--; draw(); }
  else if (id == 2002) { if (page + 1 < pages) page++; draw(); }
  else if (id == 2003) go(V_NODES);
  else if (id == 2007 && view == V_NODES) { showIgn = !showIgn; page = 0; load(); draw(); }
  else if (id == 2006) go(V_MAP);
  else if (id == 2080 && view == V_MAP) { if (mapLvl < 2) mapLvl++; mapAuto = false; draw(); }
  else if (id == 2081 && view == V_MAP) { if (mapLvl > 0) mapLvl--; mapAuto = false; draw(); }
  else if (id >= 2090 && id < 2094 && view == V_MAP) { Coord dx, dy; mapPanStep(id - 2090, &dx, &dy); mapMove(dx, dy); }
  else if (id == 2082 && view == V_MAP) { mapCentre(true); mapAuto = false; draw(); }
  else if (id == 2083 && view == V_MAP) { mapCentre(false); mapAuto = false; draw(); }
  else if (id == 2084 && view == V_MAP) { double la, lo; if (mapTarget(&la, &lo)) { mapAsk(la, lo); draw(); } }
  else if (id == 2085 && view == V_MAP) { UInt16 i; for (i = 0; i < nnodes; i++) if (!StrCompare(nodes[i].key, mapSel)) { openChat(nodes[i].key, nodes[i].name); break; } }
  else if (id == 2086 && view == V_MAP) { mapSel[0] = 0; draw(); }
  else if (id == 2005) go(V_SENSE);
  else if (id == 2004) go(V_SETUP);
  else if (id == 2010) { quick = false; type(); draw(); }
  else if (id == 2060 && view == V_SENSE) { static char buf[200]; readFile("sensors", buf, sizeof(buf)); request(StrStr(buf, "v|gps|on") ? "gps off" : "gps on"); }
  else if (id == 2012 && view == V_CHAT) { if (typing) stopTyping(); quick = !quick; draw(); }
  else if (id >= 2050 && id < 2066 && view == V_CHAT) { FldInsert(field(), EMOJI[id - 2050], StrLen(EMOJI[id - 2050])); draw(); }
  else if (id >= 2070 && id < 2070 + NQ && view == V_CHAT && id - 2070 < nq) { fieldSet(qline[id - 2070]); quick = false; draw(); }
  else if (id == 2011) send();
  else if (id == 2020 || id == 2021) { StrCopy(netSel, id == 2020 ? "meshtastic" : "meshcore"); if (id == 2020 && useBle) { useBle = false; if (scanning) { bleScan(false); scanning = false; } } draw(); }
  else if (id == 2022) connect();
  else if (id == 2023) pairNow();
  else if (id == 2030 || id == 2031) { useBle = id == 2031 && !StrCompare(netSel, "meshcore"); if (useBle && !scanning) { bleSum = 0; bleRead(); bleScan(true); scanning = true; scanAt = TimGetTicks(); } else if (!useBle && scanning) { bleScan(false); scanning = false; } draw(); }
  else if (id >= 2040 && id < 2040 + MAXBLE && view == V_SETUP) { if (id - 2040 < nbles) { copy(bleSel, bles[id - 2040].mac, sizeof(bleSel)); bleType[0] = bles[id - 2040].atype ? '1' : '0'; bleType[1] = 0; } draw(); }
  else if (id >= 100 && view == V_LIST && id - 100 < nchats) openChat(chats[id - 100].key, chats[id - 100].name);
  else if (id >= 100 && id < 100 + MAXND && view == V_NODES && id - 100 < nvis) openChat(nodes[vis[id - 100]].key, nodes[vis[id - 100]].nick[0] ? nodes[vis[id - 100]].nick : nodes[vis[id - 100]].name);
  else if (id >= 3000 && id < 3000 + MAXND && view == V_NODES && id - 3000 < nvis) { NMark *m = markOf(nodes[vis[id - 3000]].key, true); if (m) { m->fav = !m->fav; marksSave(); load(); draw(); } }
  else if (id >= 3300 && id < 3300 + MAXND && view == V_NODES && id - 3300 < nvis) { copy(selKey, nodes[vis[id - 3300]].key, 16); go(V_NODE); { Node *n = selNode(); fieldSet(n ? n->nick : ""); } }
  else if (view == V_NODE && id == 3500) { Node *n = selNode(); if (n) openChat(n->key, n->nick[0] ? n->nick : n->name); }
  else if (view == V_NODE && id == 3501) { NMark *m = markOf(selKey, true); if (m) { const char *t = fieldText(); UInt16 k = 0; while (*t == ' ') t++; for (; *t && k < 23; t++, k++) m->nick[k] = (*t == '|' || *t == '\n') ? ' ' : *t; m->nick[k] = 0; while (k && m->nick[k - 1] == ' ') m->nick[--k] = 0; marksSave(); load(); draw(); } }
  else if (view == V_NODE && (id == 3502 || id == 3503)) { NMark *m = markOf(selKey, true); if (m) { if (id == 3502) m->fav = !m->fav; else m->ign = !m->ign; marksSave(); load(); draw(); } }
  return false;
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) vol = 0xffff;
  nodes = MemPtrNew(MAXND * sizeof(Node));
  msgbuf = MemPtrNew(BUFSZ);
  if (!nodes || !msgbuf) return 0;
  writeFile("active", "1");
  { language_t *ul = LanguageInit(langUTF8);   // with the Unicode plug-in the text is UTF-8 (emoji, other scripts); meshd follows PALM/Mesh/utf8
    if (ul) { LanguageSelect(ul); u8 = true; writeFile("utf8", "1"); } else if (vol != 0xffff) VFSFileDelete(vol, DIR "/utf8"); }
  seenLoad();
  { char flag[4]; inChat = readFile("inchat", flag, 3) != 0; view = HOME_VIEW; }
  quickLoad();
  marksLoad();
  emojiInit();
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
      if (e.eType == frmOpenEvent) FrmDrawForm(FrmGetActiveForm());
      if (first) { first = false; load(); if (!StrCompare(state, "setup") || !state[0]) { go(V_SETUP); continue; } if (!StrCompare(state, "pin")) { go(V_PIN); continue; } }
      draw();
      continue;
    }
    if (e.eType == penDownEvent) { armed = true; downX = e.screenX; downY = e.screenY; continue; }   // act when the pen lifts
    if (e.eType == penUpEvent && armed) {
      armed = false;
      if (view == V_MAP && !kHit(downX, downY) && mapDrag(e.screenX, e.screenY)) continue;
      if (tap(e.screenX, e.screenY)) { EventType q; MemSet(&q, sizeof(q), 0); q.eType = appStopEvent; EvtAddEventToQueue(&q); }
      continue;
    }
    // design/LANGUAGE.md, keyboard: Return sends or connects, Tab leaves the field for the buttons
    if (e.eType == keyDownEvent && !(e.data.keyDown.modifiers & commandKeyMask)) {
      FormType *frm = FrmGetActiveForm();
      WChar c = e.data.keyDown.chr;
      Boolean inField = FrmGetFocus(frm) != noFocus;
      if (inField && (c == '\n' || c == '\r')) { if (view == V_CHAT) send(); else if (view == V_SETUP) connect(); else if (view == V_PIN) pairNow(); continue; }
      if (inField && c == '\t') { stopTyping(); draw(); kFocus = 2010; kFocusKey(&e); continue; }
      if (!inField && (view == V_CHAT || view == V_SETUP || view == V_PIN || view == V_NODE) && ((c > ' ' && c < 0x100) || c == '\b')) { typing = true; FrmSetFocus(frm, FrmGetObjectIndex(frm, QueryField)); }
    }
    if (e.eType == nilEvent) {
      if (mapFetchPoll(view == V_MAP, mapReload) && view == V_MAP) draw();
      static char st[200];
      if (openSoon) { openSoon--; PINSetInputAreaState(pinInputAreaOpen); }
      if (hideSoon && !armed && !--hideSoon) { PINSetInputAreaState(pinInputAreaClosed); draw(); }
      if (view == V_SENSE && !kMenuOpen()) {   // the readings change every few seconds
        static char sb[1400];
        readFile("sensors", sb, sizeof(sb));
        if (senseOf(sb) != senseSum) draw();
      }
      if (view != V_SETUP && !kMenuOpen()) {   // something new from meshd?
        char *p;
        readFile("status", st, sizeof(st));
        p = st;
        if (!StrNCompare(p, "rev ", 4) && (UInt32)StrAToI(p + 4) != rev) {
          UInt32 was = posSum;
          load();
          if (!StrCompare(state, "pin") && view != V_PIN) { fieldSet(""); go(V_PIN); continue; }   // the node asks for its number
          if (view == V_PIN && StrCompare(state, "pin") && StrCompare(state, "failed")) { go(!StrCompare(state, "on") ? HOME_VIEW : V_SETUP); continue; }
          if (view == V_MAP) { if (posSum == was) continue; if (mapAuto) mapCentre(true); }   // e-ink: the map only for new positions
          else {
            UInt32 hard, soft;
            shows(&hard, &soft);
            if (hard == shownHard && (soft == shownSoft || TimGetTicks() - shownAt < 30 * SysTicksPerSecond())) continue;
          }
          draw();
        }
      } else if (view == V_SETUP) {
        char was[sizeof(state) + sizeof(why)];
        StrPrintF(was, "%s|%s", state, why);
        load();
        StrPrintF(st, "%s|%s", state, why);
        if (useBle && scanning && TimGetTicks() - scanAt > 25 * SysTicksPerSecond()) { bleScan(true); scanAt = TimGetTicks(); }   // the scan lasts 30 s
        if ((useBle && bleRead()) || StrCompare(st, was)) { if (!StrCompare(state, "pin")) { fieldSet(""); go(V_PIN); continue; } draw(); }
      }
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == setupCmd) { go(V_SETUP); continue; }
      if (e.data.menu.itemID == clearChatCmd && view == V_CHAT && kAlert(ClearChatAlert) == 0) { static char c[24]; StrPrintF(c, "clear %s", cur); request(c); go(V_LIST); continue; }
      if (e.data.menu.itemID == clearAllCmd && kAlert(ClearAllAlert) == 0) { request("clear all"); go(HOME_VIEW); continue; }
      if (e.data.menu.itemID == keepCmd || e.data.menu.itemID == soundCmd) {   // two switches meshd and mesh.sh read: files in PALM/Mesh
        Boolean isKeep = e.data.menu.itemID == keepCmd;
        const char *name = isKeep ? "keep" : "sound";
        static char path[24], msg[120];
        Boolean on = readFile(name, msg, 4) == 0;   // a file that is not there: switch it on
        StrPrintF(path, DIR "/%s", name);
        if (on) writeFile(name, "1"); else if (vol != 0xffff) VFSFileDelete(vol, path);
        if (isKeep) StrCopy(msg, on ? "On: the node stays connected after you leave Mesh, and new messages are counted on Home. This uses more battery." : "Off: the node is let go ten minutes after you leave Mesh.");
        else StrCopy(msg, on ? "On: a chime plays for each new message while Mesh is closed. Needs Stay connected." : "Off: no chime.");
        FrmCustomAlert(InfoAlert, msg, "", "");
        draw();
        continue;
      }
      if (e.data.menu.itemID == sensorsCmd) { go(V_SENSE); continue; }
      if (e.data.menu.itemID == nodesCmd) { go(V_NODES); continue; }
      if (e.data.menu.itemID == inChatCmd) {
        inChat = !inChat;
        if (inChat) writeFile("inchat", "1"); else if (vol != 0xffff) VFSFileDelete(vol, DIR "/inchat");
        FrmCustomAlert(InfoAlert, inChat ? "Messages are read and written in Chat now. Switch Mesh on there, under Services." : "Messages are read and written here again. Chat shows them too while Mesh is on under its Services.", "", "");
        go(HOME_VIEW); continue;
      }
      if (e.data.menu.itemID == mapCmd) { go(V_MAP); continue; }
      draw();
      continue;
    }
    { UInt16 before = view == V_CHAT ? StrLen(fieldText()) : 0;
      FrmDispatchEvent(&e);
      if (view == V_CHAT && StrLen(fieldText()) != before) {   // the count under the field
        char t[24];
        StrPrintF(t, "%u / %u", (UInt16)StrLen(fieldText()), maxText);
        kFill(CNTX - 50, H - 40, 100, 28, false);
        kText(t, CNTX - kTextW(t, stdFont) / 2, H - 36, stdFont, false);
      } }
  }
  if (scanning) bleScan(false);
  if (vol != 0xffff) VFSFileDelete(vol, DIR "/active");
  if (typing) PINSetInputAreaState(pinInputAreaClosed);
  mapClose();
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  MemPtrFree(nodes);
  MemPtrFree(msgbuf);
  return 0;
}
