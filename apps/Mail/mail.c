// Mail for PumpkinOS on Kindle: one app, three views of the same messages (Inbox, People, Triage), plus Sent and Drafts.
// mail.sh (started by run.sh) does the network side through PALM/Mail (see its header): IMAP and SMTP through curl.
// The password goes to /mnt/us/mail.netrc and is not kept in Palm OS. Settings and sign-out are in the menu.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Mail"
#define MAXM 40
#define MAXT 200
#define MAXL 500
#define ROWH 46

typedef struct { UInt32 uid; char flag, name[30], addr[40], date[14], subj[64], id[60]; } Msg;
static Msg msgs[MAXM];
static UInt16 nmsgs;
static UInt16 vol = 0xffff;
static char status[96], sig[128], me[64], box[24] = "INBOX", filter[24], person[40];
enum { V_INBOX, V_PEOPLE, V_TRIAGE, V_SENT, V_DRAFTS };
static const char *viewName[5] = { "Inbox", "People", "Triage", "Sent", "Drafts" };
static UInt8 view;
static UInt8 tab;   // triage: 0 Today, 1 Later, 2 Done
static UInt16 top, ddOpen;
static Int16 cur = -1;     // the message shown in full (index in msgs)
static char *text;         // its text
static UInt16 lineAt[MAXL], nlines, tpage;
static Boolean waiting;
static struct { UInt32 uid; char st; } tri[MAXT];   // triage: L later, D done
static UInt16 ntri;
static UInt16 shown[MAXM], nshown;   // the rows of the list now: indices into msgs (people: first message of each person)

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
static void firstLine(const char *path, char *out, UInt16 max) {
  char *p = readAll(path), *nl;
  out[0] = 0;
  if (!p) return;
  if ((nl = StrChr(p, '\n')) != NULL) *nl = 0;
  StrNCopy(out, p, max - 1); out[max - 1] = 0;
  MemPtrFree(p);
}
static void request(const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, BASE);
  if (VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, BASE "/request") != errNone || VFSFileOpen(vol, BASE "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static const char *boxOf(UInt8 v) { return v == V_SENT ? "Sent" : v == V_DRAFTS ? "Drafts" : "INBOX"; }

static void field(char **p, char *out, UInt16 max) {   // the next |-separated field
  UInt16 i = 0;
  while (**p && **p != '|' && **p != '\n') { if (out && i < max - 1) out[i++] = **p; (*p)++; }
  if (out) out[i] = 0;
  if (**p == '|') (*p)++;
}
static void loadTriage(void) {
  char *d = readAll(BASE "/triage"), *p;
  ntri = 0;
  if (!d) return;
  for (p = d; *p && ntri < MAXT; ) {
    tri[ntri].uid = (UInt32)StrAToI(p);
    while (*p && *p != '|' && *p != '\n') p++;
    tri[ntri].st = *p == '|' ? p[1] : 0;
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (tri[ntri].st) ntri++;
  }
  MemPtrFree(d);
}
static char triOf(UInt32 uid) { UInt16 i; for (i = 0; i < ntri; i++) if (tri[i].uid == uid) return tri[i].st; return 0; }
static void saveTriage(void) {
  char *buf = MemPtrNew(ntri * 16 + 4), line[20];
  UInt16 i;
  if (!buf) return;
  buf[0] = 0;
  for (i = 0; i < ntri; i++) { StrPrintF(line, "%lu|%c\n", tri[i].uid, tri[i].st); StrCat(buf, line); }
  kWriteFile(BASE, BASE "/triage", buf, StrLen(buf));
  MemPtrFree(buf);
}
static void setTriage(UInt32 uid, char st) {
  UInt16 i;
  for (i = 0; i < ntri; i++) if (tri[i].uid == uid) { tri[i].st = st; saveTriage(); return; }
  if (ntri < MAXT) { tri[ntri].uid = uid; tri[ntri].st = st; ntri++; saveTriage(); }
}

static void loadIndex(void) {
  char *d = readAll(BASE "/index"), *p, bx[24];
  nmsgs = 0;
  firstLine(BASE "/index.box", bx, sizeof(bx));
  if (bx[0]) StrCopy(box, bx);
  if (!d) return;
  for (p = d; *p && nmsgs < MAXM; ) {
    Msg *m = &msgs[nmsgs];
    char num[16], fl[4];
    field(&p, num, sizeof(num)); m->uid = (UInt32)StrAToI(num);
    field(&p, fl, sizeof(fl)); m->flag = fl[0];
    field(&p, m->name, sizeof(m->name)); field(&p, m->addr, sizeof(m->addr)); field(&p, m->date, sizeof(m->date));
    field(&p, m->subj, sizeof(m->subj)); field(&p, m->id, sizeof(m->id));
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (m->uid) nmsgs++;
  }
  MemPtrFree(d);
}
static Boolean loadStatus(void) {
  char st[96], s2[128];
  firstLine(BASE "/status", st, sizeof(st));
  StrPrintF(s2, "%s|%s", st, box);
  if (!StrCompare(s2, sig)) return false;
  StrNCopy(sig, s2, sizeof(sig) - 1); sig[sizeof(sig) - 1] = 0;
  StrCopy(status, st);
  if (!StrNCompare(st, "ok", 2)) { if (st[2] == ' ') { StrNCopy(me, st + 3, sizeof(me) - 1); me[sizeof(me) - 1] = 0; } loadIndex(); loadTriage(); }
  return true;
}

// ------------------------------------------------------------------ text input
static Boolean askText(const char *label, const char *init, char *out, UInt16 max) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(TextForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  MemHandle h = MemHandleNew(max);
  char *t = MemHandleLock(h);
  StrNCopy(t, init, max - 1); t[max - 1] = 0;
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FrmCopyLabel(frm, TextLabel, label);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  if (r == TextOK) { const char *s = FldGetTextPtr(fld); StrNCopy(out, s ? s : "", max - 1); out[max - 1] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == TextOK && out[0];
}
static void setFieldText(FormType *frm, UInt16 id, const char *s, UInt16 max) {
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, id));
  MemHandle h = MemHandleNew(max);
  char *t = MemHandleLock(h);
  StrNCopy(t, s, max - 1); t[max - 1] = 0;
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FldSetInsPtPosition(fld, FldGetTextLength(fld));
}
static const char *fieldText(FormType *frm, UInt16 id) {
  const char *s = FldGetTextPtr(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, id)));
  return s ? s : "";
}

static void compose(const Msg *re, const char *quote) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(MailForm);
  char subj[80];
  setFieldText(frm, ToField, re ? re->addr : "", 100);
  if (re) {
    if (StrNCaselessCompare(re->subj, "re:", 3)) StrPrintF(subj, "Re: %s", re->subj); else StrCopy(subj, re->subj);
  } else subj[0] = 0;
  setFieldText(frm, SubField, subj, 100);
  setFieldText(frm, BodyField, quote ? quote : "", 2000);
  if (re) FrmSetTitle(frm, "Reply");
  FrmSetFocus(frm, FrmGetObjectIndex(frm, re ? BodyField : ToField));
  r = FrmDoDialog(frm);
  if (r == MailSend && fieldText(frm, ToField)[0] && StrChr(fieldText(frm, ToField), '@')) {
    UInt16 n = StrLen(fieldText(frm, BodyField)) + 300;
    char *s = MemPtrNew(n);
    if (s) {
      StrPrintF(s, "To: %s\nSubject: %s\n", fieldText(frm, ToField), fieldText(frm, SubField));
      if (re && re->id[0]) { StrCat(s, "In-Reply-To: "); StrCat(s, re->id); StrCat(s, "\n"); }
      StrCat(s, "\n"); StrCat(s, fieldText(frm, BodyField));
      kWriteFile(BASE, BASE "/send.txt", s, StrLen(s));
      MemPtrFree(s);
      request("send");
      StrCopy(status, "busy sending");
    }
  }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
}

// ------------------------------------------------------------------ the list, per view
static Boolean matches(const Msg *m) {
  char hay[160], *p;
  UInt16 i;
  if (!filter[0]) return true;
  StrPrintF(hay, "%s %s %s", m->name, m->addr, m->subj);
  for (i = 0; hay[i]; i++) if (hay[i] >= 'A' && hay[i] <= 'Z') hay[i] += 32;
  p = StrStr(hay, filter);   // filter is kept lower case
  return p != NULL;
}
static UInt16 countTri(char st) { UInt16 i, n = 0; for (i = 0; i < nmsgs; i++) if (triOf(msgs[i].uid) == st && matches(&msgs[i])) n++; return n; }
static UInt16 unreadOf(const char *addr) { UInt16 i, n = 0; for (i = 0; i < nmsgs; i++) if (msgs[i].flag == 'N' && !StrCompare(msgs[i].addr, addr)) n++; return n; }
static void buildList(void) {
  UInt16 i, j;
  nshown = 0;
  for (i = 0; i < nmsgs; i++) {
    if (!matches(&msgs[i])) continue;
    if (view == V_TRIAGE) {
      char s = triOf(msgs[i].uid);
      if ((tab == 0 && s) || (tab == 1 && s != 'L') || (tab == 2 && s != 'D')) continue;
    } else if (view == V_PEOPLE && !person[0]) {
      for (j = 0; j < nshown; j++) if (!StrCompare(msgs[shown[j]].addr, msgs[i].addr)) break;
      if (j < nshown) continue;
    } else if (view == V_PEOPLE && StrCompare(msgs[i].addr, person)) continue;
    shown[nshown++] = i;
  }
}

// ------------------------------------------------------------------ drawing
static UInt16 wrapLines(const char *t) {   // line starts into lineAt; the text is Windows-1252 with \n
  UInt16 n = 0, len = StrLen(t), at = 0;
  FntSetFont(stdFont);
  while (at < len && n < MAXL) {
    UInt16 k = FntWordWrap(t + at, W - 20);
    if (!k) break;
    lineAt[n++] = at; at += k;
  }
  lineAt[n] = len;
  return n;
}
static UInt16 pageLines(void) { return (H - KTITLE - 8 - 48) / 22; }

static void dots(Coord y) { Coord x; for (x = 10; x < W - 10; x += 4) WinDrawPixel(x, y); }
static void drawRow(UInt16 k, Coord y) {
  Msg *m = &msgs[shown[k]];
  char t[64];
  Coord right = W - 10;
  FntSetFont(stdFont);
  if (view == V_PEOPLE && !person[0]) {
    UInt16 u = unreadOf(m->addr);
    kText(m->name, 14, y + 6, boldFont, false);
    kText(m->addr, 14, y + 24, stdFont, false);
    if (u) { StrPrintF(t, "%u", u); { KButton *b = kAdd(900 + k, t, W - 56, y + 6, 44, 32); b->inv = true; kDrawButton(b, boldFont); } }
    else { KButton *b = kAdd(900 + k, "0", W - 56, y + 6, 44, 32); kDrawButton(b, boldFont); }
    dots(y + ROWH - 2);
    return;
  }
  if (view == V_TRIAGE) {
    KButton *b;
    right = W - 128;
    b = kAdd(1000 + k, "Later", W - 124, y + 6, 58, 32); b->off = tab == 1; kDrawButton(b, stdFont);
    b = kAdd(1100 + k, "Done", W - 62, y + 6, 52, 32); b->inv = true; b->off = tab == 2; kDrawButton(b, stdFont);
  }
  if (m->flag == 'N') { RectangleType r; RctSetRectangle(&r, 8, y + 12, 8, 8); WinDrawRectangle(&r, 4); }
  kText(m->name, 22, y + 4, boldFont, false);
  if (view != V_TRIAGE) { char d[8]; StrPrintF(d, "%c%c.%c%c", m->date[6], m->date[7], m->date[4], m->date[5]); kText(d, W - 10 - kTextW(d, stdFont), y + 6, stdFont, false); }
  FntSetFont(stdFont);
  WinDrawTruncChars(m->subj, StrLen(m->subj), 22, y + 24, right - 22);
  dots(y + ROWH - 2);
}
static UInt16 rowsPerPage(void) { return (H - KTITLE - 8 - 48 - (view == V_TRIAGE ? 40 : 0) - (person[0] || filter[0] ? 30 : 0)) / ROWH; }

static void drawSetup(void) {
  static const char *names[6] = { "Fastmail", "iCloud", "Gmail", "GMX", "Yahoo", "Other server" };
  Coord y = KTITLE + 12;
  UInt16 i;
  KButton *b;
  kText("Add your mail account", 14, y, boldFont, false); y += 28;
  FntSetFont(stdFont);
  WinDrawTruncChars("Pick your provider. Gmail and iCloud ask", 41, 14, y, W - 28); y += 20;
  WinDrawTruncChars("for an app password, not your own.", 34, 14, y, W - 28); y += 30;
  for (i = 0; i < 6; i++) {
    b = kAdd(200 + i, names[i], 14 + (i % 2) * 190, y + (i / 2) * 50, 176, 42);
    kDrawButton(b, boldFont);
  }
  y += 160;
  if (!StrNCompare(status, "error", 5)) { FntSetFont(stdFont); WinDrawTruncChars(status, StrLen(status), 14, y, W - 28); }
  if (!StrNCompare(status, "busy", 4)) kText("Signing in\x85", 14, y, boldFont, false);
}

static void drawMessage(void) {
  KButton *b;
  UInt16 i, n = pageLines(), a, e;
  char t[16];
  kTitle("Mail", "Message");
  if (waiting || !text) { kText("Loading\x85", 14, KTITLE + 16, stdFont, false); }
  else {
    a = tpage * n; e = a + n; if (e > nlines) e = nlines;
    for (i = a; i < e; i++) { char buf[120]; UInt16 l = lineAt[i + 1] - lineAt[i]; if (l > 110) l = 110; MemMove(buf, text + lineAt[i], l); while (l && (buf[l - 1] == '\n' || buf[l - 1] == ' ')) l--; WinDrawChars(buf, l, 10, KTITLE + 6 + (i - a) * 22); }
  }
  b = kAdd(10, "Back", 6, H - 40, 66, 34); kDrawButton(b, boldFont);
  b = kAdd(11, "Reply", 78, H - 40, 76, 34); kDrawButton(b, boldFont);
  if (view == V_TRIAGE) { b = kAdd(12, "Done", 160, H - 40, 70, 34); b->inv = true; kDrawButton(b, boldFont); }
  else { b = kAdd(13, "Delete", 160, H - 40, 86, 34); kDrawButton(b, boldFont); }
  if (text && nlines > n) {
    StrPrintF(t, "%u/%u", tpage + 1, (nlines + n - 1) / n);
    b = kAdd(14, "<", W - 120, H - 40, 34, 34); kDrawButton(b, boldFont);
    b = kAdd(15, ">", W - 42, H - 40, 34, 34); kDrawButton(b, boldFont);
    kText(t, W - 82 + (kTextW("10/10", boldFont) - kTextW(t, boldFont)) / 2 - 8, H - 33, boldFont, false);
  }
}

static void draw(void) {
  UInt16 i, per, k;
  Coord y;
  char t[48];
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (!StrCompare(status, "setup") || (!me[0] && StrNCompare(status, "ok", 2))) { kTitle("Mail", NULL); drawSetup(); return; }
  if (cur >= 0) { drawMessage(); return; }
  kTitle("Mail", NULL);
  b = kAdd(1, viewName[view], W - 138, 4, 130, 26); kDrawButton(b, boldFont);
  { Coord x; for (x = 0; x < 5; x++) WinDrawLine(W - 28 + x, 14 + x - 2, W - 20 - x, 14 + x - 2); }
  y = KTITLE + 4;
  if (view == V_TRIAGE) {
    static const char *tn[3] = { "Today", "Later", "Done" };
    for (i = 0; i < 3; i++) {
      StrPrintF(t, "%s %u", tn[i], i == 0 ? (UInt16)(nmsgs - countTri('L') - countTri('D')) : countTri(i == 1 ? 'L' : 'D'));
      b = kAdd(20 + i, t, 6 + i * 130, y, 124, 34); b->inv = i == tab; kDrawButton(b, boldFont);
    }
    y += 40;
  }
  if (person[0] || filter[0]) {
    StrPrintF(t, "%s%s", person[0] ? person : "Search: ", person[0] ? "" : filter);
    kText(t, 14, y + 2, boldFont, false);
    b = kAdd(30, person[0] ? "All" : "Clear", W - 80, y - 2, 70, 28); kDrawButton(b, boldFont);
    y += 30;
  }
  buildList();
  per = rowsPerPage();
  if (top >= nshown) top = 0;
  for (k = top, i = 0; k < nshown && i < per; k++, i++, y += ROWH) drawRow(k, y);
  if (!nshown) {
    FntSetFont(stdFont);
    if (!StrNCompare(status, "busy", 4)) kText("Loading\x85", 14, y + 10, stdFont, false);
    else kText(view == V_TRIAGE ? "Nothing here. Inbox zero." : "No mail here.", 14, y + 10, stdFont, false);
  }
  if (!StrNCompare(status, "error", 5)) { FntSetFont(stdFont); WinDrawTruncChars(status, StrLen(status), 14, H - 66, W - 28); }
  else if (!StrNCompare(status, "busy", 4)) { kText("Working\x85", W - 8 - kTextW("Working\x85", stdFont), H - 66, stdFont, false); }
  b = kAdd(2, "New", 6, H - 40, 66, 34); kDrawButton(b, boldFont);
  b = kAdd(3, "Check", 78, H - 40, 84, 34); kDrawButton(b, boldFont);
  if (nshown > per) {
    StrPrintF(t, "%u/%u", top / per + 1, (nshown + per - 1) / per);
    b = kAdd(4, "<", W - 150, H - 40, 34, 34); kDrawButton(b, boldFont);
    kText(t, W - 108, H - 33, boldFont, false);
    b = kAdd(5, ">", W - 42, H - 40, 34, 34); kDrawButton(b, boldFont);
  }
  if (ddOpen) {   // the list of views
    kFill(W - 198, KTITLE, 190, 5 * 36 + 4, true);
    kFill(W - 196, KTITLE + 2, 186, 5 * 36, false);
    for (i = 0; i < 5; i++) { b = kAdd(40 + i, viewName[i], W - 194, KTITLE + 4 + i * 36, 182, 32); b->inv = i == view; kDrawButton(b, boldFont); }
  }
}

// ------------------------------------------------------------------ actions
static void closeMsg(void) { cur = -1; if (text) { MemPtrFree(text); text = NULL; } waiting = false; }
static void loadMsgText(void) {
  char path[64];
  if (text) { MemPtrFree(text); text = NULL; }
  StrPrintF(path, BASE "/msg/%lu", msgs[cur].uid);
  text = readAll(path);
  if (text) { nlines = wrapLines(text); tpage = 0; waiting = false; }
}
static void openMsg(UInt16 idx) {
  char cmd[48], path[64];
  FileRef f;
  cur = idx; tpage = 0;
  if (text) { MemPtrFree(text); text = NULL; }
  StrPrintF(path, BASE "/msg/%lu", msgs[idx].uid);
  if (VFSFileOpen(vol, path, vfsModeRead, &f) == errNone) { VFSFileClose(f); loadMsgText(); StrPrintF(cmd, "read %s %lu", box, msgs[idx].uid); request(cmd); }
  else { waiting = true; StrPrintF(cmd, "open %s %lu", box, msgs[idx].uid); request(cmd); }
  msgs[idx].flag = '-';
}
static void switchView(UInt8 v) {
  Boolean needBox = StrCompare(box, boxOf(v));
  view = v; top = 0; person[0] = 0; ddOpen = 0; tab = 0;
  kWriteFile(BASE, BASE "/view", viewName[v], StrLen(viewName[v]));
  if (needBox) { char c[40]; StrPrintF(c, "check %s", boxOf(v)); StrCopy(box, boxOf(v)); nmsgs = 0; request(c); StrCopy(status, "busy"); }
}
static void provider(UInt16 i) {
  static const char *imap[5] = { "imap.fastmail.com", "imap.mail.me.com", "imap.gmail.com", "imap.gmx.net", "imap.mail.yahoo.com" };
  static const char *smtp[5] = { "smtp.fastmail.com:465", "smtp.mail.me.com:587", "smtp.gmail.com:465", "mail.gmx.net:587", "smtp.mail.yahoo.com:465" };
  char addr[60], pw[60], is[60], ss[60], *file;
  if (!askText("Your e-mail address:", "", addr, 60)) return;
  if (!askText(i == 2 || i == 1 ? "App password (shown while typing):" : "Password (shown while typing):", "", pw, 60)) return;
  if (i < 5) { StrCopy(is, imap[i]); StrCopy(ss, smtp[i]); }
  else {
    if (!askText("Incoming (IMAP) server:", "", is, 60) || !askText("Outgoing (SMTP) server, e.g. smtp.example.com:465:", "", ss, 60)) return;
  }
  file = MemPtrNew(300);
  if (!file) return;
  StrPrintF(file, "%s\n%s\n%s\n%s\nssl\n", addr, pw, is, ss);
  kWriteFile(BASE, BASE "/setup.txt", file, StrLen(file));
  MemSet(file, 300, 0); MemPtrFree(file);
  MemSet(pw, sizeof(pw), 0);
  request("setup");
  StrCopy(status, "busy signing in");
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char c[60];
  UInt16 per = rowsPerPage();
  if (ddOpen) {
    if (b && b->id >= 40 && b->id < 45) switchView(b->id - 40);
    ddOpen = 0; draw(); return;
  }
  if (!b) return;
  if (b->id >= 200 && b->id < 206) { provider(b->id - 200); draw(); return; }
  if (cur >= 0) {
    switch (b->id) {
      case 10: closeMsg(); break;
      case 11: { char *q = NULL; if (text) { UInt16 i = 0, j = 0; q = MemPtrNew(StrLen(text) + 40); if (q) { char *p = StrStr(text, "\n\n"); StrCopy(q, "\n\n> "); j = 4; for (p = p ? p + 2 : text; *p && j < 900; p++) { q[j++] = *p; if (*p == '\n') { q[j++] = '>'; q[j++] = ' '; } } q[j] = 0; (void)i; } }
                 compose(&msgs[cur], q); if (q) MemPtrFree(q); break; }
      case 12: setTriage(msgs[cur].uid, 'D'); closeMsg(); break;
      case 13: StrPrintF(c, "trash %s %lu", box, msgs[cur].uid); request(c); { UInt16 i; for (i = cur; i + 1 < nmsgs; i++) msgs[i] = msgs[i + 1]; nmsgs--; } closeMsg(); break;
      case 14: if (tpage) tpage--; break;
      case 15: if ((tpage + 1) * pageLines() < nlines) tpage++; break;
    }
    draw(); return;
  }
  switch (b->id) {
    case 1: ddOpen = 1; break;
    case 2: compose(NULL, NULL); break;
    case 3: StrPrintF(c, "check %s", box); request(c); StrCopy(status, "busy"); break;
    case 4: top = top > per ? top - per : 0; break;
    case 5: if (top + per < nshown) top += per; break;
    case 20: case 21: case 22: tab = b->id - 20; top = 0; break;
    case 30: person[0] = 0; filter[0] = 0; top = 0; break;
    default:
      if (b->id >= 900 && b->id < 900 + MAXM) { StrCopy(person, msgs[shown[b->id - 900]].addr); top = 0; }
      else if (b->id >= 1000 && b->id < 1000 + MAXM) setTriage(msgs[shown[b->id - 1000]].uid, 'L');
      else if (b->id >= 1100 && b->id < 1100 + MAXM) setTriage(msgs[shown[b->id - 1100]].uid, 'D');
  }
  draw();
}
static void tapList(Coord x, Coord y) {   // a row of the list opens its message
  Coord yy = KTITLE + 4 + (view == V_TRIAGE ? 40 : 0) + (person[0] || filter[0] ? 30 : 0);
  UInt16 k = top + (y - yy) / ROWH;
  if (cur >= 0 || ddOpen || y < yy || k >= nshown || k >= top + rowsPerPage()) return;
  (void)x;
  if (view == V_PEOPLE && !person[0]) { StrCopy(person, msgs[shown[k]].addr); top = 0; draw(); return; }
  openMsg(shown[k]);
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  { char v[12]; UInt8 i; firstLine(BASE "/view", v, sizeof(v)); for (i = 0; i < 5; i++) if (!StrCompare(v, viewName[i])) view = i; }
  StrCopy(box, boxOf(view));
  loadStatus();
  if (!StrNCompare(status, "ok", 2)) { char c[40]; StrPrintF(c, "check %s", box); request(c); }
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (waiting || !StrNCompare(status, "busy", 4) ? 1 : 3) * SysTicksPerSecond());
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
      if (loadStatus()) { if (waiting && cur >= 0) loadMsgText(); draw(); }
      else if (waiting && cur >= 0) { loadMsgText(); if (!waiting) draw(); }
      continue;
    }
    if (e.eType == penDownEvent) {
      KButton *b = kHit(e.screenX, e.screenY);
      if (!b && !ddOpen && cur < 0) tapList(e.screenX, e.screenY); else tap(e.screenX, e.screenY);
      continue;
    }
    if (e.eType == keyDownEvent && (e.data.keyDown.chr == vchrPageDown || e.data.keyDown.chr == vchrPageUp)) {
      if (cur >= 0) { if (e.data.keyDown.chr == vchrPageDown && (tpage + 1) * pageLines() < nlines) tpage++; if (e.data.keyDown.chr == vchrPageUp && tpage) tpage--; }
      else { UInt16 per = rowsPerPage(); if (e.data.keyDown.chr == vchrPageDown && top + per < nshown) top += per; if (e.data.keyDown.chr == vchrPageUp) top = top > per ? top - per : 0; }
      draw();
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      char c[60], q[24];
      UInt16 i;
      switch (e.data.menu.itemID) {
        case newCmd: compose(NULL, NULL); break;
        case checkCmd: StrPrintF(c, "check %s", box); request(c); StrCopy(status, "busy"); break;
        case searchCmd:
          if (askText("Find in sender and subject:", "", q, 24)) { for (i = 0; q[i]; i++) if (q[i] >= 'A' && q[i] <= 'Z') q[i] += 32; StrCopy(filter, q); top = 0; }
          break;
        case readAllCmd: for (i = 0; i < nmsgs; i++) if (msgs[i].flag == 'N') { StrPrintF(c, "read %s %lu", box, msgs[i].uid); request(c); msgs[i].flag = '-'; } break;
        case signOutCmd: if (kAlert(SignOutAlert) == 0) { request("signout"); me[0] = 0; nmsgs = 0; closeMsg(); StrCopy(status, "setup"); } break;
        case aboutCmd: kAlert(AboutAlert); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  if (text) MemPtrFree(text);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
