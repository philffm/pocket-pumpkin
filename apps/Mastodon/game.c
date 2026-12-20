// Mastodon for PumpkinOS on Kindle (design "Mastodon A"): the home timeline and the mentions, a post in full,
// favourite, boost, reply and new posts. mastodon.sh (started by run.sh) does the network side through
// PALM/Mastodon (see its header); the token stays in /mnt/us/mastodon.conf.
// Signing in: the server's address, then a QR code of its sign-in page for a phone; the code the server shows
// after "Authorize" is typed in here.
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
// apps/Bluesky builds this file too, with BLUESKY set: the same timeline, its own helper and words; its account is added
// in Accounts, so there is no sign-in here.
#ifdef BLUESKY
#define BASE "/PALM/Bluesky"
#define APPNAME "Bluesky"
#define LIMIT 300
#define W_FAV "Like"
#define W_UNFAV "Unlike"
#define W_BOOST "Repost"
#define W_UNBOOST "Undo"
#define W_FAVN "like"
#define W_BOOSTN "repost"
#define W_BOOSTED "reposted"
#else
#include "qrcodegen.h"
#include "qrcodegen.c"
#define BASE "/PALM/Mastodon"
#define APPNAME "Mastodon"
#define LIMIT 500
#define W_FAV "Fav"
#define W_UNFAV "Unfav"
#define W_BOOST "Boost"
#define W_UNBOOST "Unboost"
#define W_FAVN "fav"
#define W_BOOSTN "boost"
#define W_BOOSTED "boosted"
#endif
#define MAXP 40

typedef struct { char id[24], acct[48], name[40], booster[32]; UInt32 created; UInt16 replies, boosts, favs; UInt8 fav, boosted; char *text; } Post;
static Post posts[MAXP];
static UInt16 nposts, first, shown, open = 0xffff;   // open: the post shown in full
static UInt32 fetchedAt;                                       // "#now" of the list (Unix time)
static Boolean mentions;
static UInt16 vol = 0xffff;
static char status[80], sig[96], me[64];
static char *data;                                             // the list file, posts point into it
static Coord pageStarts[64];
static UInt16 npages, pageNo;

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
static void request(const char *line) {   // appended, one command a line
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

static void field(char **p, char *out, UInt16 max) {   // the next tab-separated field
  UInt16 i = 0;
  while (**p && **p != '\t' && **p != '\n') { if (out && i < max - 1) out[i++] = **p; (*p)++; }
  if (out) out[i] = 0;
  if (**p == '\t') (*p)++;
}
static void loadPosts(void) {
  char *p, num[16];
  if (data) { MemPtrFree(data); data = NULL; }
  nposts = 0;
  if ((data = readAll(mentions ? BASE "/mentions" : BASE "/home")) == NULL) return;
  for (p = data; *p && nposts < MAXP; ) {
    char *line = p, *e = StrChr(p, '\n');
    if (e) *e = 0;
    p = e ? e + 1 : line + StrLen(line);
    if (!StrNCompare(line, "#now ", 5)) { fetchedAt = (UInt32)StrAToI(line + 5); continue; }
    { Post *q = &posts[nposts];
      char *c = line;
      field(&c, q->id, sizeof(q->id)); field(&c, q->acct, sizeof(q->acct)); field(&c, q->name, sizeof(q->name));
      field(&c, num, sizeof(num)); q->created = (UInt32)StrAToI(num);
      field(&c, num, sizeof(num)); q->replies = (UInt16)StrAToI(num);
      field(&c, num, sizeof(num)); q->boosts = (UInt16)StrAToI(num);
      field(&c, num, sizeof(num)); q->favs = (UInt16)StrAToI(num);
      field(&c, num, sizeof(num)); q->fav = num[0] == '1';
      field(&c, num, sizeof(num)); q->boosted = num[0] == '1';
      field(&c, q->booster, sizeof(q->booster));
      q->text = c;
      { char *s = c, *d = c;   // "\n" -> a new line
        while (*s) { if (s[0] == '\\' && s[1] == 'n') { *d++ = '\n'; s += 2; } else *d++ = *s++; }
        *d = 0; }
      if (q->id[0]) nposts++; }
  }
}

static Boolean loadStatus(void) {   // true when something changed
  char st[80], s2[96];
  firstLine(BASE "/status", st, sizeof(st));
  StrPrintF(s2, "%s|%d", st, mentions);
  if (!StrCompare(s2, sig)) return false;
  StrNCopy(sig, s2, sizeof(sig) - 1); sig[sizeof(sig) - 1] = 0;
  StrCopy(status, st);
  if (!StrNCompare(st, "ok", 2)) { if (st[2] == ' ') { StrNCopy(me, st + 3, sizeof(me) - 1); me[sizeof(me) - 1] = 0; } loadPosts(); }
  return true;
}

// ------------------------------------------------------------------ text input (native forms)
#ifndef BLUESKY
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
  if (r == TextOK) {   // a code or a server name: no spaces or line breaks in either
    const char *s = FldGetTextPtr(fld);
    UInt16 n = 0;
    for (; s && *s && n < max - 1; s++) if ((UInt8)*s > ' ') out[n++] = *s;
    out[n] = 0;
  }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == TextOK && out[0];
}

#endif

static Boolean PostHandler(EventType *e) {   // the count of what is left
  if (e->eType == keyDownEvent || e->eType == fldChangedEvent || e->eType == frmOpenEvent) {
    FormType *frm = FrmGetActiveForm();
    FieldType *f = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, PostField));
    char t[16];
    StrPrintF(t, "%d left", LIMIT - (Int16)FldGetTextLength(f) - (e->eType == keyDownEvent ? 1 : 0));
    FrmCopyLabel(frm, PostCount, t);
  }
  return false;
}

static void compose(const Post *replyTo) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(PostForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, PostField));
  MemHandle h = MemHandleNew(LIMIT + 10);
  char *t = MemHandleLock(h);
#ifdef BLUESKY
  t[0] = 0;   // a reply names nobody: the thread does
#else
  if (replyTo) StrPrintF(t, "@%s ", replyTo->acct); else t[0] = 0;
#endif
  MemHandleUnlock(h);
  FldSetTextHandle(fld, h);
  FldSetInsPtPosition(fld, FldGetTextLength(fld));
  if (replyTo) FrmSetTitle(frm, "Reply");
  FrmSetEventHandler(frm, PostHandler);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, PostField));
  r = FrmDoDialog(frm);
  if (r == PostOK && FldGetTextLength(fld)) {
    const char *s = FldGetTextPtr(fld);
    char cmd[40];
    kWriteFile(BASE, BASE "/post.txt", s, StrLen(s));
    StrPrintF(cmd, replyTo ? "post %s" : "post", replyTo ? replyTo->id : "");
    request(cmd);
    request(mentions ? "mentions" : "home");
  }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
}

// ------------------------------------------------------------------ drawing
static void ago(UInt32 created, char *out) {
  UInt32 now = fetchedAt, d = now > created ? now - created : 0;
  if (d < 3600) StrPrintF(out, "%lu min", d / 60);
  else if (d < 86400) StrPrintF(out, "%lu h", d / 3600);
  else StrPrintF(out, "%lu d", d / 86400);
}

// text wrapped into the width from y on, at most maxLines (0: all); returns the lines drawn (or that would be)
static UInt16 wrapText(const char *t, Coord x, Coord y, Coord w, UInt16 maxLines, Boolean draw) {
  UInt16 lines = 0, len = StrLen(t);
  FntSetFont(stdFont);
  while (len && (!maxLines || lines < maxLines)) {
    UInt16 k = FntWordWrap(t, w), n = k;
    if (!k) break;
    while (n && (t[n - 1] == '\n' || t[n - 1] == ' ')) n--;
    if (draw) {
      if (maxLines && lines == maxLines - 1 && k < len) {   // more: an ellipsis
        char buf[120];
        Int16 ww = w - FntCharWidth('\x85'), l = n < 110 ? n : 110;
        Boolean fits;
        MemMove(buf, t, l); buf[l] = 0;
        FntCharsInWidth(buf, &ww, &l, &fits);
        buf[l] = '\x85';
        WinDrawChars(buf, l + 1, x, y + lines * 22);
      } else WinDrawChars(t, n, x, y + lines * 22);
    }
    t += k; len -= k; lines++;
    while (len && *t == ' ') { t++; len--; }
  }
  return lines;
}

static Coord postFrame(const Post *p) { return 8 + 22 + 20 + (p->booster[0] ? 20 : 0) + 8; }
static Coord postH(const Post *p, UInt16 maxl) { return postFrame(p) + wrapText(p->text, 60, 0, W - 72, maxl, false) * 22; }
// the lines of a post that fit between y and the footer (4 at most, 0: it doesn't fit even with 2)
static UInt16 fitLines(const Post *p, Coord y) {
  Coord room = H - 48 - y - postFrame(p);
  UInt16 l = room < 0 ? 0 : room / 22;
  if (l >= 4 || postH(p, 4) <= H - 48 - y) return 4;
  return l >= 2 ? l : 0;
}

static void meta(const Post *p, char *t) {
  char a[12];
  ago(p->created, a);
  StrPrintF(t, "%s \x95 %u repl%s \x95 %u " W_BOOSTN "%s%s \x95 %u " W_FAVN "%s%s", a, p->replies, p->replies == 1 ? "y" : "ies",
            p->boosts, p->boosts == 1 ? "" : "s", p->boosted ? " (you)" : "", p->favs, p->favs == 1 ? "" : "s", p->fav ? " (you)" : "");
}

static void drawPost(const Post *p, Coord y, Boolean full, UInt16 maxl) {
  char t[120];
  Coord x = 60, w = W - 72, yy = y + 8;
  RectangleType r;
  RctSetRectangle(&r, 10, y + 10, 40, 40);   // the initial in a box, for the picture
  WinDrawRectangleFrame(roundFrame, &r);
  t[0] = p->name[0] ? p->name[0] : '?'; t[1] = 0;
  kText(t, 30 - kTextW(t, boldFont) / 2, y + 19, boldFont, false);
  if (p->booster[0]) { StrPrintF(t, "%s " W_BOOSTED, p->booster); kText(t, x, yy, stdFont, false); yy += 20; }
  kText(p->name, x, yy, boldFont, false);
  StrPrintF(t, "@%s", p->acct);
  FntSetFont(stdFont);
  { Coord nw = kTextW(p->name, boldFont) + 8; if (nw < w - 40) WinDrawTruncChars(t, StrLen(t), x + nw, yy, w - nw); }
  yy += 22;
  yy += wrapText(p->text, x, yy, w, full ? 0 : maxl, true) * 22;
  meta(p, t);
  FntSetFont(stdFont);
  WinDrawTruncChars(t, StrLen(t), x, yy + 2, w);
  if (!full) { Coord k; for (k = 10; k < W - 10; k += 6) WinDrawPixel(k, y + postH(p, maxl) - 2); }
}

static void footer(void) {
  KButton *b;
  char pg[16];
  if (open != 0xffff) {
    const Post *p = &posts[open];
    b = kAdd(10, "Back", 6, H - 40, 70, 34); kDrawButton(b, boldFont);
    b = kAdd(11, "Reply", 82, H - 40, 76, 34); kDrawButton(b, boldFont);
    b = kAdd(12, p->boosted ? W_UNBOOST : W_BOOST, 164, H - 40, 96, 34); b->inv = p->boosted; kDrawButton(b, boldFont);
    b = kAdd(13, p->fav ? W_UNFAV : W_FAV, 266, H - 40, 76, 34); b->inv = p->fav; kDrawButton(b, boldFont);
    return;
  }
  b = kAdd(1, "Write", 6, H - 40, 76, 34); kDrawButton(b, boldFont);
  b = kAdd(2, mentions ? "Home" : "Mentions", 88, H - 40, 110, 34); kDrawButton(b, boldFont);
  if (npages > 1) {
    StrPrintF(pg, "%u/%u", pageNo + 1, npages);
    b = kAdd(3, "<", W - 150, H - 40, 34, 34); kDrawButton(b, boldFont);
    kText(pg, W - 108, H - 33, boldFont, false);
    b = kAdd(4, ">", W - 42, H - 40, 34, 34); kDrawButton(b, boldFont);
  }
}

#ifdef BLUESKY
static void openAccounts(void) {
  DmSearchStateType st;
  UInt16 card;
  LocalID db;
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kacc', true, &card, &db) == errNone) SysUIAppSwitch(card, db, sysAppLaunchCmdNormalLaunch, NULL);
}
static void drawSetup(void) {
  Coord y = KTITLE + 20;
  KButton *b;
  y += wrapText("Read your timeline, mentions and replies, like, repost and write short posts.", 14, y, W - 28, 0, true) * 22 + 12;
  y += wrapText("Make an app password at bsky.app under Settings, Privacy and security. Then add Bluesky in Accounts with your handle and that password.", 14, y, W - 28, 0, true) * 22 + 12;
  if (!StrNCompare(status, "error", 5)) y += wrapText(status, 14, y, W - 28, 0, true) * 22 + 8;
  if (!StrNCompare(status, "busy", 4)) kText("Talking to Bluesky\x85", 14, y, boldFont, false);
  b = kAdd(30, "Open Accounts", 14, H - 40, 170, 34); b->inv = true; kDrawButton(b, boldFont);
}
#else
static Boolean byHand;   // the sign-in page that shows a code, for a phone that is not on this Wi-Fi
static void drawSetup(void) {
  Coord y = KTITLE + 20;
  KButton *b;
  if (!StrCompare(status, "auth")) {   // the sign-in page as a QR code, then the code
    char *other = readAll(BASE "/auth_url_code"), *url, *nl;   // there: the phone can bring the code back by itself
    Boolean self = other != NULL && !byHand;
    url = readAll(other && byHand ? BASE "/auth_url_code" : BASE "/auth_url");
    if (other) MemPtrFree(other);
    static uint8_t qr[qrcodegen_BUFFER_LEN_FOR_VERSION(12)], tmp[qrcodegen_BUFFER_LEN_FOR_VERSION(12)];
    if (url && (nl = StrChr(url, '\n')) != NULL) *nl = 0;
    kText("1. Scan this with your phone.", 14, y, boldFont, false); y += 26;
    kText("2. Sign in and tap Authorize.", 14, y, boldFont, false); y += 26;
    kText(self ? "That's all. Phone on the same Wi-Fi." : "3. Type the code it shows here.", 14, y, boldFont, false); y += 26;
    if (url && qrcodegen_encodeText(url, tmp, qr, qrcodegen_Ecc_LOW, 1, 12, qrcodegen_Mask_AUTO, true)) {
      Int16 n = qrcodegen_getSize(qr), px = (W - 40) / (n + 8), i, j, x0;
      if (px > (H - 52 - y) / (n + 8)) px = (H - 52 - y) / (n + 8);
      if (px > 8) px = 8;
      if (px < 1) px = 1;
      x0 = (W - n * px) / 2;
      y += 4 * px - 4;   // the quiet zone
      { // in dark mode the screen is inverted: draw the code inverted so it shows dark on light, as scanners expect
        FileRef f;
        Boolean dark = VFSFileOpen(vol, "/PALM/dark", vfsModeRead, &f) == errNone;
        if (dark) { VFSFileClose(f); kFill(x0 - 4 * px, y - 4 * px, (n + 8) * px, (n + 8) * px, true); }
        for (j = 0; j < n; j++) for (i = 0; i < n; i++) if (qrcodegen_getModule(qr, i, j)) kFill(x0 + i * px, y + j * px, px, px, !dark);
      }
      y += n * px + 16;
    }
    if (url) MemPtrFree(url);
    if (self) { b = kAdd(23, "Type a code instead", 12, H - 40, 214, 34); kDrawButton(b, boldFont); }
    else { b = kAdd(20, "Type the code", 14, H - 40, 170, 34); b->inv = true; kDrawButton(b, boldFont); }
    b = kAdd(21, "Start again", W - 150, H - 40, 140, 34); kDrawButton(b, boldFont);
    return;
  }
  kText("Mastodon", 14, y, boldFont, false); y += 34;
  y += wrapText("Read your home timeline and mentions, favourite, boost and write short posts. Any server with the Mastodon API works.", 14, y, W - 28, 0, true) * 22 + 12;
  y += wrapText("You sign in on your phone: type your server here, then scan the QR code. Only a token is kept here, never your password.", 14, y, W - 28, 0, true) * 22 + 12;
  if (!StrNCompare(status, "error", 5)) { y += wrapText(status, 14, y, W - 28, 0, true) * 22 + 8; }
  if (!StrNCompare(status, "busy", 4)) { kText("Talking to the server\x85", 14, y, boldFont, false); }
  b = kAdd(22, "Sign in\x85", 14, H - 40, 140, 34); b->inv = true; kDrawButton(b, boldFont);
}
#endif

static void draw(void) {
  char t[40];
  UInt16 i;
  Coord y;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  if (!StrCompare(status, "setup") || !StrCompare(status, "auth") || (!nposts && !StrNCompare(status, "error", 5) && !me[0]) ||
      (!StrNCompare(status, "busy", 4) && !me[0])) {
    kTitle(APPNAME, NULL);
    drawSetup();
    return;
  }
  if (open != 0xffff && open < nposts) {
    kTitle(APPNAME, "Post");
    drawPost(&posts[open], KTITLE + 4, true, 0);
    footer();
    return;
  }
  open = 0xffff;
  kTitle(APPNAME, mentions ? "Mentions" : "Home");
  // pages: as many posts as fit
  npages = 0;
  for (i = 0, y = KTITLE + 4; i < nposts && npages < 64; i++) {
    UInt16 l = i ? fitLines(&posts[i], y) : 4;
    if (i == 0 || !l) { pageStarts[npages++] = i; y = KTITLE + 4; l = 4; }
    y += l < 4 ? H : postH(&posts[i], l);   // a shortened post ends the page
  }
  if (!npages) npages = 1;
  if (pageNo >= npages) pageNo = npages - 1;
  first = nposts ? pageStarts[pageNo] : 0;
  shown = 0;
  for (i = first, y = KTITLE + 4; i < nposts; i++) {
    UInt16 l = shown ? fitLines(&posts[i], y) : 4;
    if (!l) break;
    drawPost(&posts[i], y, false, l);
    y += postH(&posts[i], l); shown++;
    if (l < 4) break;
  }
  if (!nposts) kText(StrNCompare(status, "busy", 4) ? "Nothing here yet." : "Loading\x85", 14, KTITLE + 20, stdFont, false);
  if (!StrNCompare(status, "error", 5)) { FntSetFont(stdFont); WinDrawTruncChars(status, StrLen(status), 14, H - 66, W - 28); }
  else if (!StrNCompare(status, "busy", 4) && nposts) { StrCopy(t, "Loading\x85"); kText(t, W - 8 - kTextW(t, stdFont), H - 66, stdFont, false); }
  footer();
}

// ------------------------------------------------------------------ taps
static void act(const char *what, Post *p) {
  char cmd[48];
  StrPrintF(cmd, "%s %s", what, p->id);
  request(cmd);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char t[128];
  if (b) {
    switch (b->id) {
      case 1: compose(NULL); break;
      case 2: mentions = !mentions; pageNo = 0; loadPosts(); request(mentions ? "mentions" : "home"); break;
      case 3: if (pageNo) pageNo--; break;
      case 4: if (pageNo + 1 < npages) pageNo++; break;
      case 10: open = 0xffff; break;
      case 11: compose(&posts[open]); break;
      case 12: { Post *p = &posts[open]; act(p->boosted ? "unboost" : "boost", p); p->boosted = !p->boosted; p->boosts += p->boosted ? 1 : -1; break; }
      case 13: { Post *p = &posts[open]; act(p->fav ? "unfav" : "fav", p); p->fav = !p->fav; p->favs += p->fav ? 1 : -1; break; }
#ifdef BLUESKY
      case 30: openAccounts(); return;
#else
      case 20: if (askText("The code from the server:", "", t, 100)) { StrPrintF(sig, "-"); StrCopy(status, "busy"); { char c[120]; StrPrintF(c, "code %s", t); request(c); } } break;
      case 21: byHand = false; request("signout"); break;
      case 23: byHand = true; break;
      case 22: if (askText("Your server, e.g. mastodon.social:", "", t, 100)) { char c[120]; StrPrintF(c, "setup %s", t); request(c); StrCopy(status, "busy"); } break;
#endif
    }
    draw();
    return;
  }
  if (open == 0xffff && y > KTITLE && y < H - 48) {   // a post: open it
    Coord yy = KTITLE + 4;
    UInt16 i;
    for (i = first; i < first + shown; i++) { Coord h = postH(&posts[i], i == first ? 4 : fitLines(&posts[i], yy)); if (y >= yy && y < yy + h) { open = i; draw(); return; } yy += h; }
  }
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  firstLine(BASE "/me", me, sizeof(me));
  loadStatus();
#ifdef BLUESKY
  request("home");   // the account may have been added since the helper started
#else
  if (!StrNCompare(status, "ok", 2)) request("home");
#endif
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, 2 * SysTicksPerSecond());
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
      Boolean wasBusy = !StrNCompare(status, "busy", 4);
      if (loadStatus()) {
        if (!StrNCompare(status, "ok", 2) && (wasBusy || !nposts) && !nposts) request(mentions ? "mentions" : "home");
        draw();
      }
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (e.eType == keyDownEvent && open == 0xffff && (e.data.keyDown.chr == vchrPageDown || e.data.keyDown.chr == vchrPageUp)) {
      if (e.data.keyDown.chr == vchrPageDown && pageNo + 1 < npages) pageNo++;
      if (e.data.keyDown.chr == vchrPageUp && pageNo) pageNo--;
      draw();
      continue;
    }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case refreshCmd: request(mentions ? "mentions" : "home"); StrCopy(status, "busy"); break;
        case writeCmd: compose(NULL); break;
        case signOutCmd: if (kAlert(SignOutAlert) == 0) { request("signout"); me[0] = 0; nposts = 0; } break;
        case aboutCmd: kAlert(AboutAlert); break;
      }
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  if (data) MemPtrFree(data);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
