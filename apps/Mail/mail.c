// Mail for PumpkinOS on Kindle: one app, three views of the same messages (Inbox, People, Triage), plus Sent and Drafts.
// mail.sh (started by run.sh) does the network side through PALM/Mail (see its header): IMAP and SMTP through curl.
// The password goes to /mnt/us/mail.netrc and is not kept in Palm OS. Settings and sign-out are in the menu.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "sec.h"
#include "sections.h"
#include "DateDB.h"
#include "Datebook.h"
#include "AddressDB.h"
#include "AddrTools.h"
#include "../kui.h"
#include "../khtml.h"   // the shared HTML reader, for messages that come as HTML
#include "language.h"   // from PumpkinOS libpumpkin: the Unicode plug-in (apps/Unicode), when it is installed

#define BASE "/PALM/Mail"
#define MAXM 40
#define MAXT 200
#define MAXL 500
#define ROWH 46

typedef struct { UInt32 uid; char flag, star, name[30], addr[40], date[14], subj[64], id[60]; } Msg;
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
static UInt16 lineAt[MAXL + 1], nlines, tpage;
// a message that has HTML is shown with the reader from khtml.h; the plain text stays for Reply and for messages without
#define HPAGES 120
static KHtml *kd;
static UInt16 hstart[HPAGES + 1], hpages;
static Coord hW, hH;            // the screen the pages were made for
static Boolean mailU8;          // the Unicode plug-in is on: texts stay UTF-8
static char linkMsg[64];        // the address of the link last tapped
static UInt16 linkPage;   // one more: lineAt[n] is the end of the last line
static UInt8 lineB[MAXL];   // 1 = the paragraph is drawn bold (the helper puts byte 1 in front of headings)
// an invitation in the message (the helper's first line, \2EVENT|...): shown as a card, added to Date Book on a tap
typedef struct { Boolean ok, added, allDay, rsvp; DateTimeType s, e; UInt8 rtype, rfreq, ron; UInt16 rend; char title[60], place[60], org[40], msg[48]; } Ev;
static Ev ev;
#define CARDH 134
#define RSVPH 44     // the answer row under the invitation card (Yes, Maybe, No), only when the invitation can be answered
#define BOOKH 66     // a card for an EPUB in the message
// EPUBs in the message (the helper's lines \3BOOK|number|name|KB after the invitation line): a card each, one tap puts the book in the Reader's folder
typedef struct { UInt8 num; UInt16 kb; char name[48]; } Bk;
static Bk bk[3];
static UInt8 nbk;
static UInt8 bkSt[3];        // 0 not yet, 1 adding, 2 added, 3 did not work
static char bkMsg[3][40];
// the answer to an invitation: 0 not yet, 1 sending, 2 sent, 3 did not work
static UInt8 rsvpSt;
static char rsvpAns, rsvpMsg[40];
static UInt32 cardUid;       // the message the two states above belong to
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

// text that stops at a width (WinDrawTruncChars does not clip in this coordinate mode): cut at a character boundary, add "..."
static void fit(const char *str, Coord x, Coord y, Coord w, FontID f) {
  char b[100];
  UInt16 n = StrLen(str);
  if (n > 96) n = 96;
  MemMove(b, str, n); b[n] = 0;
  if (kTextW(b, f) > w) {
    while (n > 0 && kTextW(b, f) + kTextW("...", f) > w) { n--; while (n > 0 && (b[n] & 0xC0) == 0x80) n--; b[n] = 0; }
    StrCat(b, "...");
  }
  kText(b, x, y, f, false);
}
#define WinDrawTruncChars(s, l, x, y, w) fit(s, x, y, w, FntGetFont())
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
static char triOf(UInt32 uid) {   // D (done, kept here on the Kindle), L (later: the message has the follow-up flag on the server), or 0
  UInt16 i;
  for (i = 0; i < ntri; i++) if (tri[i].uid == uid && tri[i].st == 'D') return 'D';
  for (i = 0; i < nmsgs; i++) if (msgs[i].uid == uid) return msgs[i].star ? 'L' : 0;
  return 0;
}
static void saveTriage(void) {
  char *buf = MemPtrNew(ntri * 16 + 4), line[20];
  UInt16 i;
  if (!buf) return;
  buf[0] = 0;
  for (i = 0; i < ntri; i++) { StrPrintF(line, "%lu|%c\n", tri[i].uid, tri[i].st); StrCat(buf, line); }
  kWriteFile(BASE, BASE "/triage", buf, StrLen(buf));
  MemPtrFree(buf);
}
static Boolean archOn(void);
static void setTriage(UInt32 uid, char st) {   // L: flag it on the server; D: unflag, mark read, remember it here
  UInt16 i;
  char c[60];
  for (i = 0; i < nmsgs; i++) if (msgs[i].uid == uid) {
    msgs[i].star = st == 'L';
    if (st == 'D') msgs[i].flag = '-';
  }
  StrPrintF(c, "%s %s %lu", st == 'L' ? "star" : "unstar", box, uid); request(c);
  if (st == 'D') { StrPrintF(c, "read %s %lu", box, uid); request(c); }
  if (st == 'D' && archOn()) { StrPrintF(c, "archive %s %lu", box, uid); request(c); for (i = 0; i < nmsgs; i++) if (msgs[i].uid == uid) { UInt16 k; for (k = i; k + 1 < nmsgs; k++) msgs[k] = msgs[k + 1]; nmsgs--; break; } return; }
  for (i = 0; i < ntri; i++) if (tri[i].uid == uid) {
    if (st == 'D') tri[i].st = 'D'; else { tri[i] = tri[ntri - 1]; ntri--; }
    saveTriage(); return;
  }
  if (st == 'D' && ntri < MAXT) { tri[ntri].uid = uid; tri[ntri].st = 'D'; ntri++; saveTriage(); }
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
    field(&p, fl, sizeof(fl)); m->flag = fl[0]; m->star = fl[1] == 'F';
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

static void dots(Coord y);
// ------------------------------------------------------------------ Address Book: pick a recipient
typedef struct { char name[30], mail[48]; } Contact;
static Contact *people;
static UInt16 npeople;
static void loadContacts(void) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'addr', dmModeReadOnly);
  UInt16 n, i, k;
  npeople = 0;
  if (!db) return;
  if (!people && !(people = MemPtrNew(sizeof(Contact) * 150))) { DmCloseDatabase(db); return; }
  n = DmNumRecords(db);
  for (i = 0; i < n && npeople < 150; i++) {
    AddrDBRecordType r;
    MemHandle h;
    if (AddrDBGetRecord(db, i, &r, &h) != errNone) continue;
    for (k = 0; k < 5; k++) {
      UInt32 lbl;
      char *v = r.fields[ad_phone1 + k];
      switch (k) { case 0: lbl = r.options.phones.phone1; break; case 1: lbl = r.options.phones.phone2; break; case 2: lbl = r.options.phones.phone3; break; case 3: lbl = r.options.phones.phone4; break; default: lbl = r.options.phones.phone5; }
      if (lbl == emailLabel && v && StrChr(v, '@')) {
        Contact *c = &people[npeople++];
        c->name[0] = 0;
        if (r.fields[ad_firstName]) StrNCopy(c->name, r.fields[ad_firstName], 14);
        c->name[14] = 0;
        if (r.fields[ad_name]) { if (c->name[0]) StrCat(c->name, " "); StrNCat(c->name, r.fields[ad_name], 28 - StrLen(c->name)); }
        if (!c->name[0] && r.fields[ad_company]) StrNCopy(c->name, r.fields[ad_company], 28);
        StrNCopy(c->mail, v, sizeof(c->mail) - 1); c->mail[sizeof(c->mail) - 1] = 0;
        break;   // the first e-mail of a contact
      }
    }
    MemHandleUnlock(h);
  }
  DmCloseDatabase(db);
}
static Boolean pickContact(char *out, UInt16 max) {   // its own small screen; true if one was chosen
  EventType e;
  UInt16 pg = 0, per = (H - KTITLE - 60) / ROWH, i;
  Boolean got = false;
  Int16 redraw = 3;   // the screen is still settling after the dialog closed, so draw a few times
  loadContacts();
  for (;;) {
    char t[24];
    KButton *b;
    if (redraw-- > 0) {
    kScreen(); kFill(0, 0, W, H, false); kClear(); kTitle("To", NULL);
    for (i = 0; i < per && pg * per + i < npeople; i++) {
      Contact *c = &people[pg * per + i];
      Coord y = KTITLE + 4 + i * ROWH;
      kAdd(300 + i, "", 0, y, W, ROWH - 2);
      fit(c->name, 14, y + 4, W - 28, boldFont);
      FntSetFont(stdFont); WinDrawTruncChars(c->mail, StrLen(c->mail), 14, y + 24, W - 28);
      dots(y + ROWH - 2);
    }
    if (!npeople) { FntSetFont(stdFont); WinDrawChars("No contact with an e-mail address.", 34, 14, KTITLE + 14); }
    b = kAdd(1, "Cancel", 6, H - 40, 90, 34); kDrawButton(b, boldFont);
    if (npeople > per) {
      StrPrintF(t, "%u/%u", pg + 1, (npeople + per - 1) / per);
      b = kAdd(2, "<", W - 150, H - 40, 34, 34); kDrawButton(b, boldFont);
      kText(t, W - 108, H - 33, boldFont, false);
      b = kAdd(3, ">", W - 42, H - 40, 34, 34); kDrawButton(b, boldFont);
    }
    }
    kGetEvent(&e, SysTicksPerSecond());
    if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); return false; }
    if (e.eType != penDownEvent) { if (e.eType != nilEvent) redraw = 1; continue; }
    redraw = 1;
    b = kHit(e.screenX, e.screenY);
    if (!b) continue;
    if (b->id == 1) break;
    if (b->id == 2 && pg) pg--;
    if (b->id == 3 && (pg + 1) * per < npeople) pg++;
    if (b->id >= 300 && b->id < 300 + per) { StrNCopy(out, people[pg * per + b->id - 300].mail, max - 1); out[max - 1] = 0; got = true; break; }
  }
  return got;
}

static char cTo[100], cSub[100], cBody[2000];
static void compose(const Msg *re, const char *quote) {
  UInt16 prev, area;
  Boolean again = true, first = true;
  if (re) {
    StrCopy(cTo, re->addr);
    if (StrNCaselessCompare(re->subj, "re:", 3)) StrPrintF(cSub, "Re: %s", re->subj); else StrCopy(cSub, re->subj);
  } else { cTo[0] = 0; cSub[0] = 0; }
  StrNCopy(cBody, quote ? quote : "", sizeof(cBody) - 1); cBody[sizeof(cBody) - 1] = 0;
  while (again) {
    FormType *frm;
    UInt16 r;
    again = false;
    prev = WinSetCoordinateSystem(kCoordinatesStandard); area = PINGetInputAreaState();
    frm = FrmInitForm(MailForm);
    setFieldText(frm, ToField, cTo, 100);
    setFieldText(frm, SubField, cSub, 100);
    setFieldText(frm, BodyField, cBody, 2000);
    if (re) FrmSetTitle(frm, "Reply");
    FrmSetFocus(frm, FrmGetObjectIndex(frm, re || !first ? BodyField : ToField));
    first = false;
    r = FrmDoDialog(frm);
    StrNCopy(cTo, fieldText(frm, ToField), 99); cTo[99] = 0;
    StrNCopy(cSub, fieldText(frm, SubField), 99); cSub[99] = 0;
    StrNCopy(cBody, fieldText(frm, BodyField), 1999); cBody[1999] = 0;
    FrmDeleteForm(frm);
    WinSetCoordinateSystem(prev);
    PINSetInputAreaState(area);
    if (r == MailPick) {
      char m[60];
      WinSetCoordinateSystem(kCoordinatesDouble);
      if (pickContact(m, sizeof(m))) {
        if (cTo[0] && cTo[StrLen(cTo) - 1] != ',' && StrLen(cTo) + StrLen(m) < 96) StrCat(cTo, ", ");
        if (StrLen(cTo) + StrLen(m) < 99) StrCat(cTo, m);
      }
      again = true;
    } else if (r == MailSend && StrChr(cTo, '@')) {
      char *s = MemPtrNew(StrLen(cBody) + 400);
      if (s) {
        StrPrintF(s, "To: %s\nSubject: %s\n", cTo, cSub);
        if (re && re->id[0]) { StrCat(s, "In-Reply-To: "); StrCat(s, re->id); StrCat(s, "\n"); }
        StrCat(s, "\n"); StrCat(s, cBody);
        kWriteFile(BASE, BASE "/send.txt", s, StrLen(s));
        MemPtrFree(s);
        request("send");
        StrCopy(status, "busy sending");
      }
    }
  }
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
static UInt16 wrapLines(char *t) {   // line starts into lineAt, bold flags into lineB; the text is Windows-1252 with \n, byte 1 starts a bold paragraph
  UInt16 n = 0, len = StrLen(t) > 64000 ? 64000 : (UInt16)StrLen(t), at = 0;
  Boolean bold = false;
  while (at < len && n < MAXL) {
    UInt16 k;
    if (t[at] == 1) { bold = true; at++; if (at >= len) break; }
    FntSetFont(bold ? boldFont : stdFont);
    k = FntWordWrap(t + at, W - 20);
    if (!k) {   // a word that does not fit and has no place to break (a long address, Chinese without spaces): cut it where the line is full
      UInt16 j = 1, m = len - at, last = 0;
      while (j <= m) {
        if (j < m && ((UInt8)t[at + j] & 0xC0) == 0x80) { j++; continue; }   // inside a UTF-8 character
        if (t[at + j - 1] == '\n') { last = j; break; }
        if (FntCharsWidth(t + at, j) > W - 20) break;
        last = j; j++;
      }
      if (!last) { last = 1; while (last < m && ((UInt8)t[at + last] & 0xC0) == 0x80) last++; }
      k = last;
    }
    while (k > 1 && at + k < len && ((UInt8)t[at + k] & 0xC0) == 0x80) k--;   // never cut inside a UTF-8 character
    lineB[n] = bold; lineAt[n++] = at; at += k;
    if (t[at - 1] == '\n') bold = false;
  }
  lineAt[n] = len;
  FntSetFont(stdFont);
  return n;
}
static UInt16 pageLines(void) { return (H - KTITLE - 8 - 48) / 22; }
static UInt16 cardH(void) { return CARDH + (ev.rsvp ? RSVPH : 0); }
static UInt16 cardsH(void) { return (ev.ok ? cardH() : 0) + nbk * BOOKH; }
static UInt16 cap0(void) { UInt16 n = pageLines(), c = (cardsH() + 21) / 22; return c < n ? n - c : 1; }
static UInt16 firstLineOf(UInt16 p) { return p == 0 ? 0 : cap0() + (p - 1) * pageLines(); }
static UInt16 pagesOfText(void) { UInt16 c = cap0(), n = pageLines(); if (kd) return hpages; return nlines <= c ? 1 : 1 + (nlines - c + n - 1) / n; }
static void htmlPages(void) {   // where each page of the HTML view starts; the first one is under the invitation and book cards
  UInt16 at = 0, k;
  Coord full = H - 62 - (KTITLE + 6), first = full - cardsH();
  khtmlLayout(kd, W - 20, stdFont);
  hpages = 0;
  if (first < 30) first = 30;
  while (at < kd->nl && hpages < HPAGES) {
    hstart[hpages] = at;
    k = khtmlFit(kd, at, hpages ? full : first);
    hpages++; at += k ? k : 1;
  }
  hstart[hpages] = at;
  if (!hpages) { hstart[0] = hstart[1] = 0; hpages = 1; }
  hW = W; hH = H;
  if (tpage >= hpages) tpage = hpages - 1;
}
static void htmlDrop(void) { if (kd) { khtmlFree(kd); kd = NULL; } linkMsg[0] = 0; }

// ---- the invitation: parse, show, add to Date Book
static UInt32 secsOf(const char *ts, Boolean *utc, DateTimeType *dt) {   // "YYYYMMDDHHMM" or with a Z
  char b[8];
  MemSet(dt, sizeof(DateTimeType), 0);
  StrNCopy(b, ts, 4); b[4] = 0; dt->year = StrAToI(b);
  StrNCopy(b, ts + 4, 2); b[2] = 0; dt->month = StrAToI(b);
  StrNCopy(b, ts + 6, 2); b[2] = 0; dt->day = StrAToI(b);
  StrNCopy(b, ts + 8, 2); b[2] = 0; dt->hour = StrAToI(b);
  StrNCopy(b, ts + 10, 2); b[2] = 0; dt->minute = StrAToI(b);
  *utc = StrLen(ts) > 12 && ts[12] == 'Z';
  if (dt->year < firstYear || dt->year > firstYear + 127 || dt->month < 1 || dt->month > 12 || dt->day < 1 || dt->day > DaysInMonth(dt->month, dt->year) ||
      dt->hour > 23 || dt->minute > 59) { MemSet(dt, sizeof(DateTimeType), 0); *utc = false; return 0; }   // not a date (20251301): year 0, no card
  return TimDateTimeToSeconds(dt);
}
static void toLocal(const char *ts, DateTimeType *out) {
  Boolean utc;
  UInt32 sec = secsOf(ts, &utc, out);
  if (utc) {
    Int32 off = ((Int32)PrefGetPreference(prefTimeZone) + (Int32)PrefGetPreference(prefDaylightSavingAdjustment)) * 60;
    TimSecondsToDateTime(sec + off, out);
  }
}
static void parseEvent(char *line) {   // line: "\2EVENT|start|end|allday|repeat|title|place|organizer" (no newline)
  char *p = line + 6, st[20], en[20], ad[4], rp[40], num[24];
  MemSet(&ev, sizeof(ev), 0);
  if (*p == '|') p++;
  field(&p, st, sizeof(st)); field(&p, en, sizeof(en)); field(&p, ad, sizeof(ad)); field(&p, rp, sizeof(rp));
  field(&p, ev.title, sizeof(ev.title)); field(&p, ev.place, sizeof(ev.place)); field(&p, ev.org, sizeof(ev.org));
  { char rs[4]; field(&p, rs, sizeof(rs)); ev.rsvp = rs[0] == '1'; }
  if (StrLen(st) < 8) return;
  ev.allDay = ad[0] == '1';
  if (ev.allDay) { st[8] = 0; if (StrLen(en) > 8) en[8] = 0; StrCat(st, "0000"); StrCat(en, "0000"); }   // a day: its 8 digits (room for the 0000 in [20])
  toLocal(st, &ev.s); toLocal(en, &ev.e);
  if (ev.s.year == 0) return;   // the start is not a date: no card (ev.ok stays false)
  ev.rend = 0xffff;
  if (rp[0] > '0') {
    char *q = rp;
    field(&q, num, sizeof(num)); ev.rtype = StrAToI(num);
    q = StrChr(rp, ','); if (q) { q++; ev.rfreq = StrAToI(q); q = StrChr(q, ','); }
    if (q) {
      char u[12]; UInt16 k = 0; q++;
      while (*q && *q != ',' && k < 11) u[k++] = *q++;
      u[k] = 0;
      if (k == 8) {   // the last day, only when it is a date Date Book can hold (else no end)
        Int32 uy = StrAToI(u) / 10000, um = (StrAToI(u) / 100) % 100, ud = StrAToI(u) % 100;
        if (uy >= firstYear && uy <= firstYear + 127 && um >= 1 && um <= 12 && ud >= 1 && ud <= DaysInMonth(um, uy)) ev.rend = ((uy - firstYear) << 9) | (um << 5) | ud;
      }
      q = StrChr(q, ',');
      if (q) ev.ron = StrAToI(q + 1);
    }
    if (ev.rfreq == 0) ev.rfreq = 1;
  }
  ev.ok = ev.title[0] != 0 || ev.s.year != 0;
}
static void parseBook(char *line) {   // line: "\3BOOK|number|name|KB" (no newline)
  char *p = line + 5, num[6], kb[10];
  if (nbk >= 3) return;
  if (*p == '|') p++;
  field(&p, num, sizeof(num)); field(&p, bk[nbk].name, sizeof(bk[nbk].name)); field(&p, kb, sizeof(kb));
  bk[nbk].num = StrAToI(num); bk[nbk].kb = StrAToI(kb);
  if (bk[nbk].num >= 1 && bk[nbk].num <= 3) nbk++;
}
static void dateLine(char *out) {
  static const char *dn[7] = { "Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat" };
  static const char *mn[12] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun", "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };
  UInt16 dow = ev.s.month >= 1 && ev.s.month <= 12 ? DayOfWeek(ev.s.month, ev.s.day, ev.s.year) : 7;
  if (dow > 6) { StrCopy(out, "Date unknown"); return; }
  if (ev.allDay) StrPrintF(out, "%s %d %s, all day", dn[dow], ev.s.day, mn[ev.s.month - 1]);
  else StrPrintF(out, "%s %d %s, %02d:%02d-%02d:%02d", dn[dow], ev.s.day, mn[ev.s.month - 1], ev.s.hour, ev.s.minute, ev.e.hour, ev.e.minute);
}
static void conflict(char *out) {   // what Date Book already has then
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadOnly);
  UInt16 i;
  out[0] = 0;
  if (!db) { StrCopy(out, "Date Book has no entries yet."); return; }
  for (i = 0; i < DmNumRecords(db) && !out[0]; i++) {
    ApptDBRecordType r;
    MemHandle h;
    if (ApptGetRecord(db, i, &r, &h) != errNone) continue;
    if (!r.repeat && r.when->date.year == ev.s.year - firstYear && r.when->date.month == ev.s.month && r.when->date.day == ev.s.day) {
      Boolean timed = r.when->startTime.hours != 0xff;
      UInt16 a = r.when->startTime.hours * 60 + r.when->startTime.minutes, z = r.when->endTime.hours * 60 + r.when->endTime.minutes;
      UInt16 es = ev.s.hour * 60 + ev.s.minute, ee = ev.e.hour * 60 + ev.e.minute;
      if (!timed || ev.allDay || (a < ee && es < z)) StrPrintF(out, "Then: %.40s%s", r.description ? r.description : "", timed ? "" : " (all day)");
    }
    MemHandleUnlock(h);
  }
  DmCloseDatabase(db);
  if (!out[0]) StrCopy(out, "Nothing else then.");
}
static void addEvent(void) {
  DmOpenRef db = DmOpenDatabaseByTypeCreator('DATA', 'date', dmModeReadWrite);
  ApptDBRecordType r;
  ApptDateTimeType when;
  RepeatInfoType rp;
  char note[110];
  UInt16 idx;
  if (!db) { StrCopy(ev.msg, "Open Date Book once first."); return; }
  MemSet(&r, sizeof(r), 0); MemSet(&when, sizeof(when), 0); MemSet(&rp, sizeof(rp), 0);
  when.date.year = ev.s.year - firstYear; when.date.month = ev.s.month; when.date.day = ev.s.day;
  if (ev.allDay) { when.startTime.hours = when.startTime.minutes = 0xff; when.endTime.hours = when.endTime.minutes = 0xff; }
  else {
    when.startTime.hours = ev.s.hour; when.startTime.minutes = ev.s.minute;
    if (ev.e.year == ev.s.year && ev.e.month == ev.s.month && ev.e.day == ev.s.day && (ev.e.hour > ev.s.hour || (ev.e.hour == ev.s.hour && ev.e.minute >= ev.s.minute))) { when.endTime.hours = ev.e.hour; when.endTime.minutes = ev.e.minute; }
    else { when.endTime.hours = 23; when.endTime.minutes = 55; }
  }
  r.when = &when;
  r.description = ev.title[0] ? ev.title : "(invitation)";
  note[0] = 0;
  if (ev.place[0]) StrCopy(note, ev.place);
  if (ev.org[0]) { if (note[0]) StrCat(note, "\n"); StrCat(note, "From "); StrCat(note, ev.org); }
  r.note = note[0] ? note : NULL;
  if (ev.rtype) {
    rp.repeatType = ev.rtype == 1 ? repeatDaily : ev.rtype == 2 ? repeatWeekly : ev.rtype == 4 ? repeatMonthlyByDate : repeatYearly;
    rp.repeatFrequency = ev.rfreq;
    MemMove(&rp.repeatEndDate, &ev.rend, sizeof(UInt16));
    if (rp.repeatType == repeatWeekly) rp.repeatOn = ev.ron ? ev.ron : (1 << DayOfWeek(ev.s.month, ev.s.day, ev.s.year));
    r.repeat = &rp;
  }
  if (ApptNewRecord(db, &r, &idx) == errNone) { ev.added = true; StrCopy(ev.msg, "Added to Date Book."); }
  else StrCopy(ev.msg, "Could not add it.");
  DmCloseDatabase(db);
}

static void dots(Coord y) { Coord x; for (x = 10; x < W - 10; x += 4) WinDrawPixel(x, y); }
static void drawRow(UInt16 k, Coord y) {
  Msg *m = &msgs[shown[k]];
  char t[64];
  Coord right = W - 10;
  FntSetFont(stdFont);
  if (view == V_PEOPLE && !person[0]) {
    UInt16 u = unreadOf(m->addr);
    fit(m->name, 14, y + 6, W - 76, boldFont);
    fit(m->addr, 14, y + 24, W - 76, stdFont);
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
  fit(m->name, 22, y + 4, right - 22 - (view != V_TRIAGE ? 56 : 0), boldFont);
  if (view != V_TRIAGE) { char d[8]; StrPrintF(d, "%c%c.%c%c", m->date[6], m->date[7], m->date[4], m->date[5]); kText(d, W - 10 - kTextW(d, stdFont), y + 6, stdFont, false); }
  FntSetFont(stdFont);
  WinDrawTruncChars(m->subj, StrLen(m->subj), 22, y + 24, right - 22);
  dots(y + ROWH - 2);
}

// ---- archive: the Done list can go to the archive folder in one request; "Done archives" does it at once for one mail
static Boolean archOn(void) {
  FileRef f; if (VFSFileOpen(vol, BASE "/archive.on", vfsModeRead, &f) != errNone) return false; VFSFileClose(f); return true; }
static void archSet(Boolean on) { if (on) kWriteFile(BASE, BASE "/archive.on", "1", 1); else VFSFileDelete(vol, BASE "/archive.on"); }
static void dropMsg(UInt16 i) { for (; i + 1 < nmsgs; i++) msgs[i] = msgs[i + 1]; nmsgs--; }
static void archiveDone(void) {   // every message in the Done list: one request with all the UIDs
  char list[MAXM * 12 + 24], num[14];
  UInt16 i, n = 0;
  StrPrintF(list, "archive %s ", box);
  for (i = 0; i < nmsgs; i++) if (triOf(msgs[i].uid) == 'D' && matches(&msgs[i])) {
    StrPrintF(num, n ? ",%lu" : "%lu", msgs[i].uid); StrCat(list, num); n++;
  }
  if (!n) return;
  request(list);
  for (i = 0; i < nmsgs; ) if (triOf(msgs[i].uid) == 'D' && matches(&msgs[i])) {
    UInt16 j;
    for (j = 0; j < ntri; j++) if (tri[j].uid == msgs[i].uid) { tri[j] = tri[ntri - 1]; ntri--; break; }
    dropMsg(i);
  } else i++;
  saveTriage();
  StrCopy(status, "busy moving"); top = 0;
}
static UInt16 rowsPerPage(void) { return (H - KTITLE - 8 - 48 - (view == V_TRIAGE ? 40 : 0) - (view == V_TRIAGE && tab == 2 ? 44 : 0) - (person[0] || filter[0] ? 30 : 0)) / ROWH; }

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
  UInt16 i, n = pageLines(), a, e, c0 = cap0(), pages = pagesOfText();
  Coord y0 = KTITLE + 6;
  char t[64];
  kTitle("Mail", "Message");
  if (waiting || !text) { kText("Loading\x85", 14, KTITLE + 16, stdFont, false); }
  else {
    if (kd && (hW != W || hH != H)) { htmlPages(); pages = hpages; }
    if (tpage == 0 && (ev.ok || nbk)) {   // the invitation card, then a card for each EPUB
     if (ev.ok) {
      RectangleType r;
      RctSetRectangle(&r, 8, y0, W - 16, cardH() - 10);
      WinDrawRectangleFrame(simpleFrame, &r);
      FntSetFont(boldFont); WinDrawTruncChars(ev.title[0] ? ev.title : "Invitation", StrLen(ev.title[0] ? ev.title : "Invitation"), 16, y0 + 4, W - 32);
      FntSetFont(stdFont);
      dateLine(t); WinDrawChars(t, StrLen(t), 16, y0 + 26);
      if (ev.place[0]) WinDrawTruncChars(ev.place, StrLen(ev.place), 16, y0 + 46, W - 32);
      if (!ev.msg[0]) conflict(t); else StrCopy(t, ev.msg);
      WinDrawTruncChars(t, StrLen(t), 16, y0 + 66, W - 32);
      if (!ev.added) { b = kAdd(16, "Add to Date Book", 16, y0 + 84, 200, 34); kDrawButton(b, boldFont); }
      if (ev.rsvp) {   // the answer: Yes, Maybe, No (a mail goes to the organizer), then what was sent
        Coord bx = 16;
        WinDrawChars("Going?", 6, 16, y0 + 130 - 4);
        if (rsvpSt == 0 || rsvpSt == 3) {
          bx = 16 + FntCharsWidth("Going?", 6) + 12;
          b = kAdd(23, "Yes", bx, y0 + 124, 64, 34); kDrawButton(b, boldFont); bx += 72;
          b = kAdd(24, "Maybe", bx, y0 + 124, 92, 34); kDrawButton(b, boldFont); bx += 100;
          b = kAdd(25, "No", bx, y0 + 124, 64, 34); kDrawButton(b, boldFont);
          if (rsvpSt == 3) { FntSetFont(stdFont); WinDrawTruncChars(rsvpMsg, StrLen(rsvpMsg), 16, y0 + 124 + 36 - 2, W - 32); }
        } else {
          StrPrintF(t, rsvpSt == 1 ? "Sending your answer\x85" : "You said %s. It was sent.", rsvpAns == 'y' ? "Yes" : rsvpAns == 'm' ? "Maybe" : "No");
          FntSetFont(boldFont); WinDrawTruncChars(t, StrLen(t), 16 + FntCharsWidth("Going?", 6) + 12, y0 + 130 - 4, W - 32 - 60);
          FntSetFont(stdFont);
        }
      }
      y0 += cardH();
     }
     for (i = 0; i < nbk; i++) {   // an EPUB: its name, the size or what happened, and one button
      RectangleType r;
      RctSetRectangle(&r, 8, y0, W - 16, BOOKH - 8);
      WinDrawRectangleFrame(simpleFrame, &r);
      FntSetFont(boldFont); WinDrawTruncChars(bk[i].name, StrLen(bk[i].name), 16, y0 + 6, W - 16 - 150 - 16);
      FntSetFont(stdFont);
      if (bkSt[i] == 0) StrPrintF(t, "EPUB book, %u KB", bk[i].kb); else StrCopy(t, bkMsg[i]);
      WinDrawTruncChars(t, StrLen(t), 16, y0 + 32, W - 16 - 150 - 16);
      if (bkSt[i] == 0 || bkSt[i] == 3) { b = kAdd(17 + i, "Add to Reader", W - 8 - 142, y0 + 11, 134, 34); kDrawButton(b, boldFont); }
      y0 += BOOKH;
     }
      a = 0; e = c0 < nlines ? c0 : nlines;
    } else {
      a = firstLineOf(tpage); e = a + (tpage == 0 ? c0 : n); if (e > nlines) e = nlines;
    }
    if (kd) {
      khtmlDraw(kd, hstart[tpage], hstart[tpage + 1] - hstart[tpage], 10, y0);
      if (linkPage != tpage) linkMsg[0] = 0;
      if (linkMsg[0]) kText(linkMsg, 10, H - 62, stdFont, false);
    } else for (i = a; i < e; i++) {
      char buf[220];   // a line of CJK characters is three bytes each
      UInt16 l = lineAt[i + 1] - lineAt[i];
      if (i + 1 >= nlines) l = StrLen(text) - lineAt[i];
      if (l > 210) l = 210;
      MemMove(buf, text + lineAt[i], l);
      while (l && (buf[l - 1] == '\n' || buf[l - 1] == ' ')) l--;
      FntSetFont(lineB[i] ? boldFont : stdFont);
      WinDrawChars(buf, l, 10, y0 + (i - a) * 22);
    }
    FntSetFont(stdFont);
  }
  b = kAdd(10, "Back", 6, H - 40, 66, 34); kDrawButton(b, boldFont);
  b = kAdd(11, "Reply", 78, H - 40, 76, 34); kDrawButton(b, boldFont);
  if (view == V_TRIAGE) { b = kAdd(12, "Done", 160, H - 40, 70, 34); b->inv = true; kDrawButton(b, boldFont); }
  else { b = kAdd(13, "Delete", 160, H - 40, 86, 34); kDrawButton(b, boldFont); }
  if (text && pages > 1) {
    StrPrintF(t, "%u/%u", tpage + 1, pages);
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
  if (view == V_TRIAGE && tab == 2 && nshown) { StrPrintF(t, "Archive all %u", countTri('D')); b = kAdd(6, t, 6, H - 84, W - 12, 34); b->inv = true; kDrawButton(b, boldFont); }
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
// ---- the cards: a book into the Reader's folder, an answer to an invitation (the helper writes one line when it is done)
static void bookAdd(UInt16 i) {
  char c[64];
  if (cur < 0 || i >= nbk) return;
  VFSFileDelete(vol, BASE "/bookres");   // an old answer must not be taken for this one
  StrPrintF(c, "book %lu %u %s", msgs[cur].uid, bk[i].num, box); request(c);
  bkSt[i] = 1; StrCopy(bkMsg[i], "Adding to the Reader\x85");
}
static void rsvpSend(char a) {   // 'y', 'm' or 'n'
  char c[64];
  if (cur < 0) return;
  VFSFileDelete(vol, BASE "/rsvpres");
  StrPrintF(c, "rsvp %lu %s %s", msgs[cur].uid, a == 'y' ? "yes" : a == 'm' ? "maybe" : "no", box); request(c);
  rsvpSt = 1; rsvpAns = a; rsvpMsg[0] = 0;
}
static Boolean cardsBusy(void) {
  UInt16 i;
  for (i = 0; i < 3; i++) if (bkSt[i] == 1) return true;
  return rsvpSt == 1;
}
static Boolean pollCards(void) {   // true: something changed, draw again
  char l[160], *p, *q;
  Boolean ch = false;
  UInt16 i;
  UInt32 uid;
  if (cur < 0) return false;
  for (i = 0; i < nbk; i++) if (bkSt[i] == 1) {   // "<uid> <number> ok <name>" or "... error <why>" or "... busy"
    firstLine(BASE "/bookres", l, sizeof(l));
    uid = StrAToI(l); p = StrChr(l, ' ');
    if (!p || uid != msgs[cur].uid || StrAToI(p + 1) != bk[i].num) continue;
    q = StrChr(p + 1, ' '); if (!q) continue;
    q++;
    if (!StrNCompare(q, "ok", 2)) { bkSt[i] = 2; StrCopy(bkMsg[i], "Added. You find it in the Reader."); ch = true; }
    else if (!StrNCompare(q, "error", 5)) { bkSt[i] = 3; StrNCopy(bkMsg[i], q + (q[5] == ' ' ? 6 : 5), sizeof(bkMsg[i]) - 1); bkMsg[i][sizeof(bkMsg[i]) - 1] = 0; ch = true; }
  }
  if (rsvpSt == 1) {   // "<uid> <yes|maybe|no> ok" or "... error <why>"
    firstLine(BASE "/rsvpres", l, sizeof(l));
    uid = StrAToI(l); p = StrChr(l, ' ');
    if (p && uid == msgs[cur].uid && (q = StrChr(p + 1, ' ')) != NULL) {
      q++;
      if (!StrNCompare(q, "ok", 2)) { rsvpSt = 2; ch = true; }
      else if (!StrNCompare(q, "error", 5)) { rsvpSt = 3; StrNCopy(rsvpMsg, q + (q[5] == ' ' ? 6 : 5), sizeof(rsvpMsg) - 1); rsvpMsg[sizeof(rsvpMsg) - 1] = 0; ch = true; }
    }
  }
  return ch;
}
static void closeMsg(void) { cur = -1; if (text) { MemPtrFree(text); text = NULL; } htmlDrop(); waiting = false; }
static void loadMsgText(void) {
  char path[64];
  if (text) { MemPtrFree(text); text = NULL; }
  StrPrintF(path, BASE "/msg/%lu", msgs[cur].uid);
  text = readAll(path);
  ev.ok = false; nbk = 0;
  while (text && (text[0] == 2 || text[0] == 3)) {   // first lines: an invitation (\2EVENT), then the books (\3BOOK), each on a line
    char *nl = StrChr(text, '\n');
    if (!nl) break;
    *nl = 0;
    if (text[0] == 2) parseEvent(text); else parseBook(text);
    MemMove(text, nl + 1, StrLen(nl + 1) + 1);
  }
  htmlDrop();
  if (text) {
    char *html;
    nlines = wrapLines(text); tpage = 0; waiting = false;
    StrPrintF(path, BASE "/msg/%lu.html", msgs[cur].uid);
    if ((html = readAll(path)) != NULL) {
      kd = khtmlNew(html, StrLen(html), mailU8);
      MemPtrFree(html);
      if (kd) htmlPages();
    }
  }
}
static void openMsg(UInt16 idx) {
  char cmd[48], path[64];
  FileRef f;
  cur = idx; tpage = 0; ev.ok = false; nbk = 0;
  if (cardUid != msgs[idx].uid) { cardUid = msgs[idx].uid; rsvpSt = 0; rsvpAns = 0; rsvpMsg[0] = 0; MemSet(bkSt, sizeof(bkSt), 0); MemSet(bkMsg, sizeof(bkMsg), 0); }
  if (text) { MemPtrFree(text); text = NULL; }
  htmlDrop();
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
  if (!b && cur >= 0 && kd) {   // a tap on a link shows its address
    const char *u = khtmlLinkAt(kd, x, y);
    if (u) { StrNCopy(linkMsg, u, sizeof(linkMsg) - 1); linkMsg[sizeof(linkMsg) - 1] = 0; linkPage = tpage; draw(); }
  }
  if (!b) return;
  if (b->id >= 200 && b->id < 206) { provider(b->id - 200); draw(); return; }
  if (cur >= 0) {
    switch (b->id) {
      case 10: closeMsg(); break;
      case 11: { char *q = NULL; if (text) { UInt16 i = 0, j = 0; q = MemPtrNew(900 + 8); /* j < 900 before each char, 3 bytes at most a char ("\n> "): 903 */ if (q) { char *p = StrStr(text, "\n\n"); StrCopy(q, "\n\n> "); j = 4; for (p = p ? p + 2 : text; *p && j < 900; p++) { q[j++] = *p; if (*p == '\n') { q[j++] = '>'; q[j++] = ' '; } } q[j] = 0; (void)i; } }
                 compose(&msgs[cur], q); if (q) MemPtrFree(q); break; }
      case 12: setTriage(msgs[cur].uid, 'D'); closeMsg(); break;
      case 13: StrPrintF(c, "trash %s %lu", box, msgs[cur].uid); request(c); { UInt16 i; for (i = cur; i + 1 < nmsgs; i++) msgs[i] = msgs[i + 1]; nmsgs--; } closeMsg(); break;
      case 14: if (tpage) tpage--; break;
      case 15: if (tpage + 1 < pagesOfText()) tpage++; break;
      case 16: addEvent(); break;
      case 17: case 18: case 19: bookAdd(b->id - 17); break;
      case 23: rsvpSend('y'); break;
      case 24: rsvpSend('m'); break;
      case 25: rsvpSend('n'); break;
    }
    draw(); return;
  }
  switch (b->id) {
    case 1: ddOpen = 1; break;
    case 2: compose(NULL, NULL); break;
    case 3: StrPrintF(c, "check %s", box); request(c); StrCopy(status, "busy"); break;
    case 4: top = top > per ? top - per : 0; break;
    case 5: if (top + per < nshown) top += per; break;
    case 6: archiveDone(); break;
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


// ---- Menu > Archive: whether Done archives the mail, and which folder is the archive (the server's own list)
#define MAXB 40
static char bname[MAXB][40];
static UInt8 bspecial[MAXB];
static UInt16 nbox;
static void loadBoxes(void) {
  char *d = readAll(BASE "/boxes"), *p;
  nbox = 0;
  if (!d) return;
  for (p = d; *p && nbox < MAXB; ) {
    char fl[60];
    field(&p, bname[nbox], 40); field(&p, fl, sizeof(fl));
    while (*p && *p != '\n') p++;
    if (*p) p++;
    bspecial[nbox] = StrStr(fl, "\\Archive") || StrStr(fl, "\\All");
    if (bname[nbox][0] && StrCompare(bname[nbox], "INBOX")) nbox++;
  }
  MemPtrFree(d);
}
static void archiveScreen(void) {
  EventType e;
  UInt16 pg = 0, per = (H - KTITLE - 150) / 40, i;
  Int16 redraw = 3;
  char cur[40];
  request("folders");
  for (;;) {
    char t[64];
    KButton *b;
    if (redraw-- > 0) {
      firstLine(BASE "/archive", cur, sizeof(cur));
      loadBoxes();
      kScreen(); kFill(0, 0, W, H, false); kClear(); kTitle("Archive", NULL);
      kToggleRow(1, "Done archives the mail", NULL, KTITLE + 2, archOn());
      FntSetFont(stdFont); StrPrintF(t, "Folder: %s", cur[0] ? cur : "automatic"); fit(t, 10, KTITLE + 52, W - 20, boldFont);
      b = kAdd(300, "Automatic (the server's archive)", 6, KTITLE + 80, W - 12, 34); b->inv = !cur[0]; kDrawButton(b, stdFont);
      for (i = 0; i < per && pg * per + i < nbox; i++) {
        UInt16 k = pg * per + i;
        StrPrintF(t, "%s%s", bname[k], bspecial[k] ? "  (archive)" : "");
        b = kAdd(301 + i, t, 6, KTITLE + 120 + i * 40, W - 12, 34); b->inv = !StrCompare(cur, bname[k]); kDrawButton(b, stdFont);
      }
      b = kAdd(2, "Back", 6, H - 40, 76, 34); kDrawButton(b, boldFont);
      if (nbox > per) {
        b = kAdd(3, "<", W - 90, H - 40, 34, 34); kDrawButton(b, boldFont);
        b = kAdd(4, ">", W - 46, H - 40, 34, 34); kDrawButton(b, boldFont);
      }
    }
    kGetEvent(&e, SysTicksPerSecond());
    if (e.eType == appStopEvent) { EvtAddEventToQueue(&e); return; }
    if (e.eType != penDownEvent) { if (e.eType != nilEvent) redraw = 1; else if (redraw < 1 && !nbox) redraw = 1; continue; }
    b = kHit(e.screenX, e.screenY);
    if (!b) continue;
    redraw = 1;
    if (b->id == 2) return;
    if (b->id == 1) archSet(!archOn());
    if (b->id == 3 && pg) pg--;
    if (b->id == 4 && (pg + 1) * per < nbox) pg++;
    if (b->id == 300) VFSFileDelete(vol, BASE "/archive");
    if (b->id > 300 && b->id < 300 + per + 1) { UInt16 k = pg * per + b->id - 301; kWriteFile(BASE, BASE "/archive", bname[k], StrLen(bname[k])); }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  language_t *lang;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  { char v[12]; UInt8 i; firstLine(BASE "/view", v, sizeof(v)); for (i = 0; i < 5; i++) if (!StrCompare(v, viewName[i])) view = i; }
  StrCopy(box, boxOf(view));
  loadStatus();
  if (!StrNCompare(status, "ok", 2)) { char c[40]; StrPrintF(c, "check %s", box); request(c); }
  // with the Unicode plug-in installed the text is UTF-8 (Cyrillic, Greek, ...); mail.sh follows the file PALM/Mail/utf8
  lang = LanguageInit(langUTF8);
  if (lang) { LanguageSelect(lang); kWriteFile(BASE, BASE "/utf8", "1", 1); mailU8 = true; }
  else VFSFileDelete(vol, BASE "/utf8");
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (waiting || cardsBusy() || !StrNCompare(status, "busy", 4) ? 1 : 3) * SysTicksPerSecond());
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
      else if (cardsBusy() && pollCards()) draw();
      continue;
    }
    if (e.eType == penDownEvent) {
      KButton *b = kHit(e.screenX, e.screenY);
      if (!b && !ddOpen && cur < 0) tapList(e.screenX, e.screenY); else tap(e.screenX, e.screenY);
      continue;
    }
    if (e.eType == keyDownEvent && (e.data.keyDown.chr == vchrPageDown || e.data.keyDown.chr == vchrPageUp)) {
      if (cur >= 0) { if (e.data.keyDown.chr == vchrPageDown && tpage + 1 < pagesOfText()) tpage++; if (e.data.keyDown.chr == vchrPageUp && tpage) tpage--; }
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
        case archiveCmd: archiveScreen(); break;
        case aboutCmd: kAlert(AboutAlert); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  if (text) MemPtrFree(text);
  if (lang) { LanguageSelect(NULL); LanguageFinish(lang); }
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}

// AddressDB.c references this when it creates the database, which Mail never does (Address Book does).
void ToolsSetDBAttrBits(DmOpenRef dbP, UInt16 attrBits) { (void)dbP; (void)attrBits; }

// DateDB.c references the Date Book preferences; Mail only adds an entry
Int16 DatebookLoadPrefs(DatebookPreferenceType *prefsP) {
  MemSet(prefsP, sizeof(DatebookPreferenceType), 0);
  return 0;
}
