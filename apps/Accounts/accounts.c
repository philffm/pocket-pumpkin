// Accounts: add a service once (Nextcloud, CalDAV, WebDAV, S3, Wallabag, Kaivou) and say what it is used for.
// The app draws and asks; pumpkinos-kindle/accounts.sh checks the server and writes /mnt/us/accounts/<id>.conf.
// Files in /PALM/Accounts: active, request (lines: list | probe | save <id> | uses <id> | show <id> | remove <id>),
//   new (KIND= NAME= URL= USER= PASS= BUCKET= REGION=), uses (words), list (id|name|kind|uses), found (use|label),
//   detail (name|kind|url|user|uses|offers), status (busy | ok | error: ...).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"

#define BASE "/PALM/Accounts"
#define MAXA 8   // what fits on one screen
#define MAXU 8
#define NKIND 10

typedef struct { char id[32], name[32], kind[12], uses[80]; } Acct;
typedef struct { char use[12], label[40]; Boolean on; } Use;
enum { S_LIST, S_PICK, S_SIGN, S_USES, S_DETAIL };
static Boolean noMastodon;
enum { W_NONE, W_LIST, W_PROBE, W_SAVE, W_SHOW, W_EDIT, W_CODE };
// a Kaivou library lies in one of three places
enum { P_WEBDAV, P_S3, P_CLOUD };
static const char *places[3][2] = { { "webdav", "WebDAV" }, { "s3", "S3" }, { "cloud", "byPhil Cloud" } };
static UInt16 place;

static const char *kinds[NKIND][3] = {
  { "nextcloud", "Nextcloud", "Files, calendar, contacts, notes" },
  { "caldav", "CalDAV server", "Fastmail, iCloud, Radicale, mailbox.org" },
  { "webdav", "WebDAV", "Any folder on a server" },
  { "s3", "S3 storage", "Amazon, Cloudflare R2, Backblaze, MinIO" },
  { "wallabag", "Wallabag", "Read it later" },
  { "kaivou", "Kaivou library", "Your saved articles" },
  { "ai", "AI server", "OpenRouter or compatible, for Create" },
  { "bluesky", "Bluesky", "Handle and app password" },
  { "xmpp", "XMPP (Jabber)", "Chat: name@server" },
  { "matrix", "Matrix", "Chat: Element and others" } };

// the categories of the list and of Add account
#define NCAT 3
static const char *cats[NCAT] = { "AI", "Cloud", "Communication" };
static UInt16 catOf(const char *kind) {
  if (!StrCompare(kind, "ai")) return 0;
  return !StrCompare(kind, "bluesky") || !StrCompare(kind, "mastodon") || !StrCompare(kind, "xmpp") || !StrCompare(kind, "matrix") ? 2 : 1;
}

static Acct acc[MAXA];
static Use use[MAXU];
static UInt16 nacc, nuse, scr, wait, kindIx, current;   // current: the account shown in S_DETAIL
static UInt16 vol = 0xffff;
static char fld[6][80], msg[100], editId[32], detail[300];
static Boolean confirmDel;
static UInt32 waitSince;

static const char *useLabel(const char *w) {
  static const char *t[][2] = { { "calendar", "Calendar" }, { "contacts", "Contacts" }, { "notes", "Notes" }, { "deck", "Deck" },
                                { "files", "Files" }, { "readlater", "Read later" }, { "ai", "Create apps" }, { "bluesky", "Bluesky" }, { "podcasts", "Podcasts" }, { "xmpp", "XMPP chat" }, { "matrix", "Matrix chat" } };
  UInt16 i;
  for (i = 0; i < 11; i++) if (!StrCompare(w, t[i][0])) return t[i][1];
  return w;
}

// ------------------------------------------------------------------ files
static char *readAll(const char *path) {
  FileRef f; UInt32 size = 0, got = 0; char *p;
  if (VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}
static void writeAll(const char *path, const char *s) {   // replaces the file
  FileRef f;
  VFSFileDelete(vol, path);
  if (VFSFileCreate(vol, path) != errNone || VFSFileOpen(vol, path, vfsModeReadWrite, &f) != errNone) return;
  VFSFileWrite(f, StrLen(s), s, NULL);
  VFSFileClose(f);
}
static void setActive(Boolean on) {
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, BASE);
  if (on) VFSFileCreate(vol, BASE "/active"); else VFSFileDelete(vol, BASE "/active");
}
static void request(const char *line, UInt16 what) {   // the old answer goes first: its absence means "not yet"
  VFSFileDelete(vol, BASE "/status");
  writeAll(BASE "/request", line);
  wait = what; waitSince = TimGetSeconds(); msg[0] = 0;
}
static char *field(char *p, char *out, UInt16 max) {
  UInt16 i = 0;
  while (*p && *p != '|' && *p != '\n' && *p != '\r') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '|') p++;
  return p;
}
static char *nextLine(char *p) { while (*p && *p != '\n') p++; return *p ? p + 1 : p; }

static void loadList(void) {
  char *data, *p;
  nacc = 0;
  if ((data = readAll(BASE "/list")) == NULL) return;
  for (p = data; *p && nacc < MAXA; p = nextLine(p)) {
    Acct *a = &acc[nacc];
    p = field(p, a->id, sizeof(a->id)); p = field(p, a->name, sizeof(a->name)); p = field(p, a->kind, sizeof(a->kind)); p = field(p, a->uses, sizeof(a->uses));
    if (a->id[0]) nacc++;
    if (!*p) break;
    p--; if (*p != '\n') p++;
  }
  MemPtrFree(data);
}
static void loadUses(const char *file, const char *want) {   // "use|label" lines; those in want (words) start on
  char *data, *p;
  nuse = 0;
  if ((data = readAll(file)) == NULL) return;
  for (p = data; *p && nuse < MAXU; ) {
    Use *u = &use[nuse];
    p = field(p, u->use, sizeof(u->use)); p = field(p, u->label, sizeof(u->label));
    u->on = want == NULL || StrStr(want, u->use) != NULL;
    p = nextLine(p);
    if (u->use[0]) nuse++;
  }
  MemPtrFree(data);
}
static void loadStatus(char *out, UInt16 max) {
  char *st = readAll(BASE "/status");
  out[0] = 0;
  if (st) { Char *nl = StrChr(st, '\n'); if (nl) *nl = 0; StrNCopy(out, st, max - 1); out[max - 1] = 0; MemPtrFree(st); }
}

// ------------------------------------------------------------------ text input (standard coordinates, like Ride)
static Boolean askText(const char *label, char *out, UInt16 max, const char *was) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(TextForm);
  FieldType *fldp = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  MemHandle h = MemHandleNew(max);
  { char *p = MemHandleLock(h); StrNCopy(p, was, max - 1); p[max - 1] = 0; MemHandleUnlock(h); }
  FldSetTextHandle(fldp, h);
  FrmCopyLabel(frm, TextLabel, label);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  if (r == TextOK) { const char *s = FldGetTextPtr(fldp); StrNCopy(out, s ? s : "", max - 1); out[max - 1] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == TextOK;
}

// ------------------------------------------------------------------ the fields of the sign-in screen
static Boolean isKaivou(void) { return !StrCompare(kinds[kindIx][0], "kaivou"); }
static Boolean isCloud(void) { return isKaivou() && place == P_CLOUD; }
static Boolean isS3(void) { return !StrCompare(kinds[kindIx][0], "s3") || (isKaivou() && place == P_S3); }
static Boolean isWallabag(void) { return !StrCompare(kinds[kindIx][0], "wallabag"); }   // BUCKET is the client id, REGION its secret
static Boolean isAI(void) { return !StrCompare(kinds[kindIx][0], "ai"); }   // USER is the model, PASS the key
static UInt16 nfields(void) { return isS3() || isWallabag() ? 6 : isCloud() ? 3 : 4; }
static UInt16 fieldIx(UInt16 i) { return isCloud() && i ? i + 1 : i; }   // the cloud has no server: name, e-mail (USER), code (PASS)
static const char *fieldLabel(UInt16 i) {
  static const char *std[4] = { "Name", "Server", "User", "Password" };
  static const char *s3[6] = { "Name", "Endpoint", "Access key", "Secret", "Bucket", "Region" };
  static const char *ai[4] = { "Name", "Server", "Model", "API key" };
  static const char *cl[3] = { "Name", "E-mail", "Code from the mail" };
  static const char *bs[4] = { "Name", "Server", "Handle", "App password" };
  static const char *xm[4] = { "Name", "Server (may be empty)", "Address (name@server)", "Password" };
  static const char *mx[4] = { "Name", "Server (may be empty)", "Address (@name:server)", "Password" };
  static const char *wb[6] = { "Name", "Server", "User", "Password", "Client id", "Client secret" };
  if (isWallabag()) return wb[i];
  if (!StrCompare(kinds[kindIx][0], "bluesky")) return bs[i];
  if (!StrCompare(kinds[kindIx][0], "xmpp")) return xm[i];
  if (!StrCompare(kinds[kindIx][0], "matrix")) return mx[i];
  return isS3() ? s3[i] : isAI() ? ai[i] : isCloud() ? cl[i] : std[i];
}
static void resetFields(void) {
  UInt16 i;
  for (i = 0; i < 6; i++) fld[i][0] = 0;
  StrCopy(fld[0], kinds[kindIx][1]);
  if (!StrCompare(kinds[kindIx][0], "nextcloud")) StrCopy(fld[1], "https://");
  if (isS3()) StrCopy(fld[5], "auto");
  if (isAI()) StrCopy(fld[1], "https://openrouter.ai/api/v1");
  if (!StrCompare(kinds[kindIx][0], "bluesky")) StrCopy(fld[1], "https://bsky.social");
}
static void sendNew(void) {   // the "new" file, then the check
  char buf[620];
  StrPrintF(buf, "KIND=%s\nNAME=%s\nURL=%s\nUSER=%s\nPASS=%s\nBUCKET=%s\nREGION=%s\nSTORE=%s\nID=%s\n", kinds[kindIx][0], fld[0], fld[1], fld[2], fld[3], fld[4], fld[5],
            isKaivou() ? places[place][0] : "", editId);
  writeAll(BASE "/new", buf);
}

// ------------------------------------------------------------------ screens
static void dots(const char *s, char *out) { UInt16 i, n = StrLen(s); if (n > 20) n = 20; for (i = 0; i < n; i++) out[i] = '*'; out[n] = 0; }

// the screen is about 402 x 467 units (double coordinates): W and H come from kScreen
static void draw(void) {
  UInt16 i;
  Coord y;
  KButton *b;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  y = KTITLE + 6;
  if (scr == S_LIST) {
    kTitle("Accounts", "");
    if (!nacc) kText("No account yet.", 16, y + 6, boldFont, false);
    {   // by category, each with its heading; the rows shrink when all six accounts are there
      Coord rh;
      UInt16 c, heads = 0;
      for (c = 0; c < NCAT; c++) for (i = 0; i < nacc; i++) if (catOf(acc[i].kind) == c) { heads++; break; }
      rh = nacc ? (Coord)((H - 56 - y - heads * 27) / nacc) : 58;
      if (rh > 58) rh = 58;
      for (c = 0; c < NCAT; c++) {
        Boolean head = false;
        for (i = 0; i < nacc; i++) {
          if (catOf(acc[i].kind) != c) continue;
          if (!head) { kText(cats[c], 12, y, boldFont, false); kFill(0, y + 19, W, 2, true); y += 27; head = true; }
          {
            char line[100], *w = acc[i].uses, one[14];
            UInt16 n = 0;
            line[0] = 0;
            while (*w) {   // "calendar contacts" -> "Calendar, Contacts"
              UInt16 k = 0;
              while (*w == ' ') w++;
              while (*w && *w != ' ' && k < 12) one[k++] = *w++;
              one[k] = 0;
              if (k && n < 4) { if (n) StrCat(line, ", "); StrCat(line, useLabel(one)); n++; }
            }
            if (!line[0]) StrCopy(line, "not used for anything yet");
            b = kAdd(100 + i, "", 0, y - 4, W, rh - 2); b->off = false;
            kText(acc[i].name, 12, y, boldFont, false);
            kText(line, 12, y + 20, stdFont, false);
            kFill(0, y + rh - 8, W, 1, true);
              y += rh;
          }
        }
      }
    }
    b = kAdd(1, "Add account...", 12, H - 50, W - 24, 38); kDrawButton(b, boldFont);
  } else if (scr == S_PICK) {
    UInt16 c;   // two columns, so that every service and Mastodon keeps a finger-sized target on one screen
    kTitle("Add account", noMastodon ? "Get Mastodon from App Shelf" : "");
    for (c = 0; c < NCAT; c++) {
      UInt16 n = 0;
      kText(cats[c], 12, y, boldFont, false); kFill(0, y + 19, W, 2, true); y += 24;
      for (i = 0; i <= NKIND; i++) {   // i == NKIND: Mastodon, listed with Communication
        const char *kind = i < NKIND ? kinds[i][0] : "mastodon";
        if (catOf(kind) != c) continue;
        b = kAdd(i < NKIND ? 200 + i : 600, i < NKIND ? kinds[i][1] : "Mastodon", (n & 1) ? W / 2 + 3 : 12, y + (n / 2) * 48 + 4, W / 2 - 15, 40);
        kDrawButton(b, boldFont);
        n++;
      }
      y += ((n + 1) / 2) * 48 + 4;
    }
    b = kAdd(2, "Back", 12, H - 50, 90, 38); kDrawButton(b, boldFont);
  } else if (scr == S_SIGN) {
    char t[40], shownv[24];
    StrPrintF(t, "Sign in: %s", kinds[kindIx][1]);
    kTitle(t, "");
    if (isKaivou()) {   // where the library lies
      Coord x = 12;
      for (i = 0; i < 3; i++) {
        Coord w = i == P_CLOUD ? 176 : 92;
        b = kAdd(500 + i, places[i][1], x, y, w, 34); b->inv = place == i; kDrawButton(b, boldFont);
        x += w + 8;
      }
      y += 44;
    }
    for (i = 0; i < nfields(); i++, y += 46) {
      UInt16 f = fieldIx(i);
      const char *v = fld[f];
      if (f == 3 && !isCloud()) { dots(fld[3], shownv); v = shownv; }
      kText(fieldLabel(i), 12, y, stdFont, false);
      kText(v[0] ? v : "tap to type", 12, y + 18, boldFont, false);
      kFill(12, y + 40, W - 24, 1, true);
      kAdd(300 + i, "", 0, y - 2, W, 44);
    }
    if (wait == W_PROBE) kText("Checking the server...", 12, y + 2, boldFont, false);
    else if (wait == W_CODE) kText("Sending the code...", 12, y + 2, boldFont, false);
    else if (msg[0]) kText(msg, 12, y + 2, stdFont, false);
    b = kAdd(3, "Check", W - 12 - 120, H - 50, 120, 38); kDrawButton(b, boldFont);
    if (isCloud()) { b = kAdd(7, "Send code", 112, H - 50, 140, 38); kDrawButton(b, boldFont); }
    b = kAdd(2, "Back", 12, H - 50, 90, 38); kDrawButton(b, boldFont);
  } else if (scr == S_USES) {
    kTitle("Use for", "");
    kText("This account offers:", 12, y, boldFont, false);
    y += 28;
    for (i = 0; i < nuse; i++, y += 40) {
      b = kAdd(400 + i, "", 12, y, 32, 32); b->on = use[i].on; kDrawButton(b, boldFont);
      kText(use[i].label, 56, y + 6, boldFont, false);
    }
    if (wait == W_SAVE) kText("Saving...", 12, y + 4, boldFont, false);
    else if (msg[0]) kText(msg, 12, y + 4, stdFont, false);
    b = kAdd(4, "Save", W - 12 - 120, H - 50, 120, 38); kDrawButton(b, boldFont);
    b = kAdd(2, "Back", 12, H - 50, 90, 38); kDrawButton(b, boldFont);
  } else {   // S_DETAIL
    char name[40], kind[14], url[80], user[40], uses[80], offers[80], *p = detail;
    p = field(p, name, sizeof(name)); p = field(p, kind, sizeof(kind)); p = field(p, url, sizeof(url));
    p = field(p, user, sizeof(user)); p = field(p, uses, sizeof(uses)); p = field(p, offers, sizeof(offers));
    kTitle(name, "");
    kText(url, 12, y - 4, stdFont, false); y += 20;
    kText(user, 12, y - 4, stdFont, false); y += 30;
    kText("Used for:", 12, y, boldFont, false); y += 24;
    for (i = 0; i < nuse; i++, y += 34) {
      b = kAdd(400 + i, "", 12, y, 28, 28); b->on = use[i].on; kDrawButton(b, boldFont);
      kText(use[i].label, 50, y + 4, boldFont, false);
    }
    if (!nuse) kText("Nothing to choose from here.", 12, y, stdFont, false);
    if (msg[0]) kText(msg, 12, H - 96, stdFont, false);
    if (!StrCompare(kind, "kaivou")) { b = kAdd(9, "Library passphrase", 12, H - 136, W - 24, 38); kDrawButton(b, boldFont); }   // opens the library once: the key stays here, the phrase does not
    b = kAdd(5, "Sign in again", 12, H - 92, (W - 32) / 2, 38); kDrawButton(b, boldFont);
    b = kAdd(6, confirmDel ? "Sure?" : "Remove", W - 12 - (W - 32) / 2, H - 92, (W - 32) / 2, 38); b->inv = confirmDel; kDrawButton(b, boldFont);
    b = kAdd(2, "Back", 12, H - 50, 90, 38); kDrawButton(b, boldFont);
  }
}

static void goList(void) { scr = S_LIST; confirmDel = false; request("list\n", W_LIST); draw(); }

static void saveUses(void) {   // the "uses" file from the boxes
  char buf[100]; UInt16 i;
  buf[0] = 0;
  for (i = 0; i < nuse; i++) if (use[i].on) { StrCat(buf, use[i].use); StrCat(buf, "\n"); }
  writeAll(BASE "/uses", buf);
}

static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char req[60];
  UInt16 i;
  if (!b || wait) return;
  if (b->id == 1) { scr = S_PICK; draw(); return; }
  if (b->id == 600) {   // Mastodon signs in inside its own app (a QR code for the phone)
    DmSearchStateType st;
    UInt16 card;
    LocalID db;
    if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Kmst', true, &card, &db) == errNone) SysUIAppSwitch(card, db, sysAppLaunchCmdNormalLaunch, NULL);
    else { noMastodon = true; draw(); }
    return;
  }
  if (b->id == 2) { if (scr == S_USES) scr = S_SIGN; else if (scr == S_SIGN && editId[0]) scr = S_DETAIL; else if (scr == S_SIGN) scr = S_PICK; else { confirmDel = false; scr = S_LIST; } draw(); return; }
  if (b->id >= 100 && b->id < 100 + MAXA && scr == S_LIST) {
    current = b->id - 100; confirmDel = false; editId[0] = 0;
    StrPrintF(req, "show %s\n", acc[current].id); request(req, W_SHOW); draw(); return;
  }
  if (b->id >= 200 && b->id < 200 + NKIND) { kindIx = b->id - 200; editId[0] = 0; place = P_WEBDAV; resetFields(); scr = S_SIGN; draw(); return; }
  if (b->id >= 300 && b->id < 306 && scr == S_SIGN) {
    i = b->id - 300;
    { UInt16 f = fieldIx(i); askText(fieldLabel(i), fld[f], sizeof(fld[f]), fld[f]); }
    draw(); return;
  }
  if (b->id >= 500 && b->id < 503 && scr == S_SIGN) {   // another place: its fields start empty, the name stays
    char name[80];
    StrCopy(name, fld[0]); place = b->id - 500; resetFields(); StrCopy(fld[0], name); msg[0] = 0;
    draw(); return;
  }
  if (b->id == 9 && scr == S_DETAIL) {   // the passphrase of the Kaivou library: the helper makes the key and deletes this file
    char name[40], kind[14], *p = detail, pw[96];
    p = field(p, name, sizeof(name)); p = field(p, kind, sizeof(kind));
    pw[0] = 0;
    if (!StrCompare(kind, "kaivou") && askText("Library passphrase", pw, sizeof(pw), "") && pw[0]) {
      VFSDirCreate(vol, "/PALM/ReadLater");
      kWriteFile("/PALM/ReadLater", "/PALM/ReadLater/pass", pw, StrLen(pw));
      kWriteFile("/PALM/ReadLater", "/PALM/ReadLater/request", "sync", 4);
      MemSet(pw, sizeof(pw), 0);
      StrCopy(msg, "Sent. Open Reader and tap Refresh.");
    }
    draw(); return;
  }
  if (b->id == 7) { msg[0] = 0; sendNew(); request("code\n", W_CODE); draw(); return; }
  if (b->id == 3) { msg[0] = 0; sendNew(); request("probe\n", W_PROBE); draw(); return; }
  if (b->id >= 400 && b->id < 400 + MAXU) {
    i = b->id - 400; use[i].on = !use[i].on;
    if (scr == S_DETAIL) {   // changes at once
      saveUses(); StrPrintF(req, "uses %s\n", acc[current].id); request(req, W_EDIT);
    }
    draw(); return;
  }
  if (b->id == 4) { saveUses(); StrPrintF(req, "save %s\n", editId[0] ? editId : fld[0]); request(req, W_SAVE); draw(); return; }
  if (b->id == 5) {   // sign in again: the same fields, the password asked for again
    char name[40], kind[14], url[80], user[40], *p = detail;
    p = field(p, name, sizeof(name)); p = field(p, kind, sizeof(kind)); p = field(p, url, sizeof(url)); p = field(p, user, sizeof(user));
    for (i = 0; i < NKIND; i++) if (!StrCompare(kinds[i][0], kind)) kindIx = i;
    {   // the seventh word: where a Kaivou library lies
      char skip[80];
      p = field(p, skip, sizeof(skip)); p = field(p, skip, sizeof(skip)); p = field(p, skip, sizeof(skip));
      place = P_WEBDAV;
      for (i = 0; i < 3; i++) if (!StrCompare(places[i][0], skip)) place = i;
    }
    resetFields(); StrNCopy(fld[0], name, 79); StrNCopy(fld[1], url, 79); StrNCopy(fld[2], user, 79); fld[3][0] = 0;
    StrCopy(editId, acc[current].id); scr = S_SIGN; draw(); return;
  }
  if (b->id == 6) {
    if (!confirmDel) { confirmDel = true; draw(); return; }
    StrPrintF(req, "remove %s\n", acc[current].id); confirmDel = false; request(req, W_LIST); scr = S_LIST; draw(); return;
  }
}

// the helper's answer to what was asked
static void answered(void) {
  char st[100];
  loadStatus(st, sizeof(st));
  if (!st[0] || !StrCompare(st, "busy")) {
    if (TimGetSeconds() - waitSince > 60) { wait = W_NONE; StrCopy(msg, "The helper did not answer. Is it running?"); draw(); }
    return;
  }
  if (!StrNCompare(st, "error", 5)) {
    UInt16 w = wait;
    wait = W_NONE; StrNCopy(msg, kStatusText(st), sizeof(msg) - 1); msg[sizeof(msg) - 1] = 0;
    if (w == W_SHOW || w == W_LIST) scr = S_LIST;
    draw(); return;
  }
  switch (wait) {
  case W_CODE: wait = W_NONE; StrCopy(msg, "Code sent. Type it in, then Check."); break;
  case W_PROBE: loadUses(BASE "/found", NULL); wait = W_NONE; scr = S_USES; break;
  case W_SAVE: wait = W_NONE; scr = S_LIST; request("list\n", W_LIST); break;
  case W_SHOW: {
    char *d = readAll(BASE "/detail");
    char name[40], kind[14], url[80], user[40], uses[80], offers[80], *p;
    detail[0] = 0;
    if (d) { StrNCopy(detail, d, sizeof(detail) - 1); detail[sizeof(detail) - 1] = 0; MemPtrFree(d); }
    p = detail; p = field(p, name, sizeof(name)); p = field(p, kind, sizeof(kind)); p = field(p, url, sizeof(url));
    p = field(p, user, sizeof(user)); p = field(p, uses, sizeof(uses)); p = field(p, offers, sizeof(offers));
    {   // the boxes: what the account offers (or, for an old account, what it has), the used ones on
      char *w = offers[0] ? offers : uses; UInt16 k;
      nuse = 0;
      while (*w && nuse < MAXU) {
        Use *u = &use[nuse];
        while (*w == ' ') w++;
        for (k = 0; *w && *w != ' ' && k < 11; ) u->use[k++] = *w++;
        u->use[k] = 0;
        if (k) { StrCopy(u->label, useLabel(u->use)); u->on = StrStr(uses, u->use) != NULL; nuse++; }
      }
    }
    wait = W_NONE; scr = S_DETAIL; break; }
  default: wait = W_NONE; loadList(); break;
  }
  if (wait == W_NONE || wait == W_LIST) { }
  if (scr == S_LIST) loadList();
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev;
  UInt32 it = vfsIteratorStart;
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  setActive(true);
  loadList();
  request("list\n", W_LIST);
  prev = WinSetCoordinateSystem(kCoordinatesDouble);
  FrmGotoForm(MainForm);
  for (;;) {
    kGetEvent(&e, (wait ? 1 : 5) * SysTicksPerSecond());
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
    if (e.eType == nilEvent) { if (wait) answered(); continue; }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      if (e.data.menu.itemID == aboutCmd) kAlert(AboutAlert);
      if (e.data.menu.itemID == refreshCmd) goList();
      draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  setActive(false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
