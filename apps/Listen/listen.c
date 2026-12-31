// Listen: one app for what you hear (design "listen", boards Ls1-Ls9). The view in the popup at the top right:
//   Library   your music: Nextcloud, kept offline, favorites, up next (audio.sh's lists in PALM/Audio)
//   Radio     your stations (PALM/Audio/stations) and a search on radio-browser.info (listen.sh)
//   Podcasts  subscriptions by feed address, episodes, where you stopped, a player, Nextcloud sync (listen.sh, PALM/Listen)
//   Speakers  the remote for MPD at home (mpdview.h and mpd.sh; its files are in PALM/Music, the folder of the old app)
// Sound goes through audio.sh over Bluetooth; what plays sits in a line at the bottom, a tap on it opens the player.
// The player has the sound window (PALM/Audio/eq) and the now playing pictures (visuals.h); the heart keeps what plays
// in the favorites ("fav" to audio.sh, "fav: 1" in its now). The popup also has the music folders of Nextcloud
// (audio.sh's folders, pick, use, rmfolder) and the pictures on the TV (PALM/Audio/visuals, read by the screen page).
// Listen took over from the app Music (creator 'Kmpd'), which used the same files.
// Files are Windows-1252.
// PALM/Listen: request (lines for listen.sh), status, found, found.q, podcasts, episodes, podfound, playing, acct,
// synced, sync ("on"/"off", written here), sleep, canresume, cansearch. Times in files are unix seconds, UTC (tz.h).
#include <PalmOS.h>
#include <VFSMgr.h>
#include "resource.h"
#include "../kui.h"
#include "../kqr.h"
#include "../tz.h"

#define LBASE "/PALM/Listen"
#define ABASE "/PALM/Audio"
#define MAXR 160
static UInt16 vol = 0xffff;
#include "../smarthome.h"
#include "mpdview.h"   // Speakers: the MPD remote (ids 1-5 and 200-202)

enum { V_LIB, V_RADIO, V_POD, V_SPK, V_HOME, V_N };   // the number is saved: add new ones at the end
static const char *viewName[V_N] = { "Library", "Radio", "Podcasts", "Speakers", "At home" };
#define remoteView() (view == V_SPK || view == V_HOME)   // pages of their own: no line of what plays
enum { L_NC, L_LOCAL, L_FAV, L_QUEUE, L_N };
static const char *libName[L_N] = { "Nextcloud", "Offline", "Favorites", "Up next" };
static const char *libReq[L_N] = { "open nc", "open local", "open fav", "open queue" };
static const char *libSrc[L_N] = { "nc", "local", "fav", "queue" };
enum { P_LIST, P_EPS, P_ADD, P_FOUND, P_PLAYER, P_SYNC };
enum { B_TRIGGER = 50, B_TAB = 60, B_ITEM = 70, B_FOLDERS = 74, B_TV, B_SOUND = 78, B_SLEEPPOP, B_PREV = 80, B_NEXT, B_BIG = 83, B_CHIP = 90,
       B_PLAY = 100, B_MINI, B_A1 = 110, B_A2, B_A3, B_A4, B_SKIPB = 120, B_PP, B_SKIPF, B_SLEEP = 130,
       B_CRUMB = 140, B_CPLAY = 155, B_EQ = 160, B_VIS, B_PIC, B_HEART, B_BTSET };   // B_CRUMB + k: the k-th place of the trail at the top (MAXC of them)

typedef struct { char name[64], info[72], id[12]; char t; UInt8 flag; UInt32 a, b, c; } Row;
static Row rows[MAXR];
static UInt16 nrows, page, pages, perPg;
static UInt8 view, lib, psub;
static UInt8 fmode;   // Nextcloud's music folders: 0 not shown, 1 the list of them, 2 choosing one (not saved)
static char saving[48], space[24];   // audio.sh: what is being kept offline ("Blue Room 3/12"), "MB-used MB-free kept"
static Boolean nFav;   // what plays is a favorite (the heart)
static const char *curSrc(void) { return fmode == 1 ? "folders" : fmode == 2 ? "pick" : libSrc[lib]; }   // the list's "#src"
static Boolean party;   // the Party page is shown (not saved: audio.sh holds the party itself)
static UInt32 partySeen;
static Boolean popup, libPlay, radPlay;   // the player, opened from the library (a song, a folder's Play) or from Radio
static char curPod[12], podTitle[64], path[256], lStatus[80], aStatus[80];
static char nState[8], nTitle[64], nArtist[48], nSrc[8];
static UInt32 nElapsed, nDur, drawnAt, sigL, sigC;
static UInt16 nIndex;   // where in audio.sh's queue what plays is (the jukebox's strips); not in the sums: no redraw of its own   // sigL: what the page shows, sigC: the line of what plays, the status line
static Coord listTop, listLeft, rowH = 48, barH = 56;   // barH: the bar at the bottom, 0 when it has nothing to hold
static UInt16 pgStack[12], pgDepth;
static Boolean waiting;   // the list on file is not yet the one asked for
static Boolean pend, pendPre;   // a folder was asked for: until the list on file is that folder, the page says Loading…
                                // (pendPre: its name was longer than a row holds, so only the start is known)
static char pendPath[256], pendStat[80];
static UInt32 pendAt;
static Boolean hoped;       // a tap set what plays ahead of audio.sh: kept until its "now" changes (15 s at most)
static UInt32 hopeNow, hopeAt;
static char lastPod[12];   // the episode started last from here: Play in the player starts it again where it stopped
static UInt16 lastEp;

// ------------------------------------------------------------------ files
static char *readAll(const char *p) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *b;
  if (VFSFileOpen(vol, p, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if (size > 200000) size = 200000;
  if ((b = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, b, &got); b[got] = 0; }
  VFSFileClose(f);
  return b;
}
static void firstLine(const char *p, char *out, UInt16 max) {
  char *b = readAll(p), *nl;
  out[0] = 0;
  if (!b) return;
  if ((nl = StrChr(b, '\n')) != NULL) *nl = 0;
  StrNCopy(out, b, max - 1); out[max - 1] = 0;
  MemPtrFree(b);
}
static Boolean exists(const char *p) { FileRef f; if (VFSFileOpen(vol, p, vfsModeRead, &f) != errNone) return false; VFSFileClose(f); return true; }
static void append(const char *dir, const char *p, const char *line) {
  FileRef f;
  UInt32 size = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, dir);
  if (VFSFileOpen(vol, p, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, p) != errNone || VFSFileOpen(vol, p, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}
static void lreq(const char *line) { append(LBASE, LBASE "/request", line); }   // listen.sh
static void areq(const char *line) { append(ABASE, ABASE "/request", line); }   // audio.sh
static void copyField(char **p, char *out, UInt16 max, char sep) {
  UInt16 i = 0;
  while (**p && **p != sep && **p != '\n') { if (i < max - 1) out[i++] = **p; (*p)++; }
  out[i] = 0;
  if (**p == sep) (*p)++;
}
static UInt32 numField(char **p) { char t[16]; copyField(p, t, sizeof(t), '|'); return (UInt32)StrAToI(t); }
static void val(const char *data, const char *key, char *out, UInt16 max) {   // "key: value"
  const char *p;
  UInt16 n = StrLen(key), i = 0;
  out[0] = 0;
  for (p = data; p && *p; ) {
    if (!StrNCompare(p, key, n) && p[n] == ':' && p[n + 1] == ' ') { p += n + 2; while (*p && *p != '\n' && i < max - 1) out[i++] = *p++; out[i] = 0; return; }
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
}
static UInt32 hashOf(const char *p, UInt32 h) {   // a file's text, the line "elapsed:" left out (it ticks)
  char *b = readAll(p), *q;
  if (!b) return h * 31 + 7;
  for (q = b; *q; q++) {
    if ((q == b || q[-1] == '\n') && !StrNCompare(q, "elapsed:", 8)) { while (*q && *q != '\n') q++; if (!*q) break; }
    h = h * 31 + (UInt8)*q;
  }
  MemPtrFree(b);
  return h;
}

// ------------------------------------------------------------------ time (UTC in the files, local on screen)
static void civil(Int32 days, Int16 *y, Int16 *m, Int16 *d) {
  Int32 z = days + 719468, era = (z >= 0 ? z : z - 146096) / 146097, doe = z - era * 146097;
  Int32 yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  *d = (Int16)(doy - (153 * mp + 2) / 5 + 1); *m = (Int16)(mp < 10 ? mp + 3 : mp - 9); *y = (Int16)(yoe + era * 400 + (*m <= 2));
}
static void dayText(UInt32 unixUtc, char *out) {   // "12 Dec", or "12 Dec 2025" in another year
  Int16 y, m, d, ny, nm, nd;
  Int32 off = ktzOffset();
  if (!unixUtc) { out[0] = 0; return; }
  civil(((Int32)unixUtc + off) / 86400, &y, &m, &d);
  civil(((Int32)ktzUtc() + off) / 86400, &ny, &nm, &nd);
  if (y == ny) StrPrintF(out, "%d %s", d, kMon[m]); else StrPrintF(out, "%d %s %d", d, kMon[m], y);
}
static void hmText(UInt32 unixUtc, char *out) {   // local "08:12", with the day when not today
  Int32 t = (Int32)unixUtc + ktzOffset(), now = (Int32)ktzUtc() + ktzOffset();
  if (t / 86400 == now / 86400) StrPrintF(out, "today %02ld:%02ld", (t % 86400) / 3600, (t % 3600) / 60);
  else { dayText(unixUtc, out); StrPrintF(out + StrLen(out), " %02ld:%02ld", (t % 86400) / 3600, (t % 3600) / 60); }
}
static void hms(UInt32 s, char *out) {   // 41:05 or 1:02:03 (out: 12 bytes; a feed's duration can be anything)
  if (s > 359999999UL) s = 359999999UL;   // 99999:59:59 at most
  if (s >= 3600) StrPrintF(out, "%lu:%02lu:%02lu", s / 3600, (s / 60) % 60, s % 60); else StrPrintF(out, "%lu:%02lu", s / 60, s % 60);
}

// ------------------------------------------------------------------ the rows of each view
static Boolean podPlaying(char *key, char *id, UInt32 *secs, char *title) {   // PALM/Listen/playing: key id secs start since title
  char *b = readAll(LBASE "/playing"), *p, t[16];
  if (!b) return false;
  p = b;
  copyField(&p, key ? key : t, 12, '\t');
  copyField(&p, id ? id : t, 12, '\t');
  copyField(&p, t, sizeof(t), '\t'); if (secs) *secs = (UInt32)StrAToI(t);
  copyField(&p, t, sizeof(t), '\t'); copyField(&p, t, sizeof(t), '\t');
  if (title) copyField(&p, title, 64, '\n');
  MemPtrFree(b);
  return true;
}
static Boolean samePath(const char *lp) { return pendPre ? !StrNCompare(lp, pendPath, StrLen(pendPath)) : !StrCompare(lp, pendPath); }
static void loadRows(void) {
  char *b = NULL, *p;
  nrows = 0; path[0] = 0; waiting = false;
  if (view == V_LIB) b = readAll(ABASE "/list");
  else if (view == V_RADIO) b = readAll(psub ? LBASE "/found" : ABASE "/stations");
  else if (view == V_POD) {
    if (psub == P_LIST) b = readAll(LBASE "/podcasts");
    else if (psub == P_EPS) b = readAll(LBASE "/episodes");
    else if (psub == P_FOUND) b = readAll(LBASE "/podfound");
  }
  if (!b) { waiting = view == V_LIB || (view == V_POD && psub == P_EPS); return; }   // not written yet
  if (view == V_LIB) {   // only the list that was asked for
    char want[16];
    StrPrintF(want, "#src %s\n", curSrc());
    if (StrNCompare(b, want, StrLen(want))) { MemPtrFree(b); waiting = true; if (pend) StrCopy(path, pendPath); return; }
    if (pend) {   // a folder asked for (opened, or a place of the trail): the list in between is not shown
      char lp[256], *q = StrStr(b, "\n#path ");
      lp[0] = 0;
      if (q) { q += 7; copyField(&q, lp, sizeof(lp), '\n'); }
      if (!samePath(lp) && TimGetSeconds() - pendAt < 20 &&
          !((!StrNCompare(aStatus, "error", 5) || !StrNCompare(aStatus, "setup", 5)) && StrCompare(aStatus, pendStat))) {
        MemPtrFree(b); waiting = true; StrCopy(path, pendPath); return;
      }
      pend = false;
    }
  }
  if (view == V_POD && psub == P_EPS) {
    char want[24];
    StrPrintF(want, "#pod %s\n", curPod);
    if (StrNCompare(b, want, StrLen(want))) { MemPtrFree(b); waiting = true; return; }
  }
  for (p = b; *p && nrows < MAXR; ) {
    Row *r = &rows[nrows];
    MemSet(r, sizeof(Row), 0);
    if (*p == '#') {
      if (!StrNCompare(p, "#path ", 6)) { p += 6; copyField(&p, path, sizeof(path), '\n'); continue; }
      if (!StrNCompare(p, "#title ", 7)) { p += 7; copyField(&p, podTitle, sizeof(podTitle), '\n'); continue; }
      while (*p && *p != '\n') p++;
      if (*p) p++;
      continue;
    }
    if (view == V_LIB) {   // t|name|saved
      char t[4], sv[4];
      copyField(&p, t, sizeof(t), '|'); copyField(&p, r->name, sizeof(r->name), '|'); copyField(&p, sv, sizeof(sv), '|');
      r->t = t[0]; r->flag = sv[0] == '1';
      if (r->t == 'p') {   // a playlist without its .m3u (it is played by its number)
        UInt16 n = StrLen(r->name);
        if (n > 5 && !StrCaselessCompare(r->name + n - 5, ".m3u8")) r->name[n - 5] = 0;
        else if (n > 4 && !StrCaselessCompare(r->name + n - 4, ".m3u")) r->name[n - 4] = 0;
      }
    } else if (view == V_RADIO) {   // url|name|info|uuid
      char u[4];
      copyField(&p, u, sizeof(u), '|'); copyField(&p, r->name, sizeof(r->name), '|'); copyField(&p, r->info, sizeof(r->info), '|');
    } else if (psub == P_LIST) {   // id|new|unplayed|count|newest|fetched|title
      copyField(&p, r->id, sizeof(r->id), '|'); r->a = numField(&p); r->b = numField(&p); r->c = numField(&p);
      numField(&p); numField(&p); copyField(&p, r->name, sizeof(r->name), '|');
    } else if (psub == P_EPS) {   // pub|secs|pos|played|new|title
      UInt32 pub = numField(&p), secs = numField(&p), pos = numField(&p), played = numField(&p), isNew = numField(&p);
      char d[20], m[24];
      copyField(&p, r->name, sizeof(r->name), '|');
      r->a = secs; r->b = pos; r->flag = (UInt8)(played ? 1 : 0); r->t = isNew ? 'n' : 0;
      dayText(pub, d);
      StrCopy(r->info, d);
      if (secs) { StrPrintF(m, "%s%lu min", d[0] ? " \x95 " : "", (secs + 30) / 60); StrCat(r->info, m); }
      if (played) StrCat(r->info, " \x95 played");
      else if (pos && secs > pos) { StrPrintF(m, " \x95 %lu min left", (secs - pos + 30) / 60); StrCat(r->info, m); }
      else if (pos) { char c[12]; hms(pos, c); StrPrintF(m, " \x95 at %s", c); StrCat(r->info, m); }
      else if (isNew) StrCat(r->info, " \x95 new");
    } else {   // podfound: title|info
      copyField(&p, r->name, sizeof(r->name), '|'); copyField(&p, r->info, sizeof(r->info), '|');
    }
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (r->name[0]) nrows++;
  }
  MemPtrFree(b);
}
// What is on screen, as two sums of what it is drawn from (not of whole files: audio.sh's "now" also holds the volume and
// the place in the queue, its status counts the songs it collects, and none of that is shown). 0: nothing changed,
// 1: only the line of what plays or the status line (redrawn on their own), 2: the page.
static void btDev(char *dev) {   // the speaker the sound goes to (PALM/Audio/bt "connected <name>"), "" for none
  char *f = readAll(ABASE "/bt"), *p;
  dev[0] = 0;
  if (f) { for (p = f; *p; ) { if (!StrNCompare(p, "connected ", 10)) { p += 10; copyField(&p, dev, 48, '\n'); break; } while (*p && *p != '\n') p++; if (*p) p++; } MemPtrFree(f); }
}
static void airName(char *name) {   // the chosen AirPlay speaker (PALM/Audio/airplay "address|port|name"), "" for none
  char t[112], a[24], *p = t;
  name[0] = 0;
  firstLine(ABASE "/airplay", t, sizeof(t));
  if (t[0]) { copyField(&p, a, sizeof(a), '|'); copyField(&p, a, sizeof(a), '|'); copyField(&p, name, 48, '\n'); }
}
static const char *busyOr(const char *st, const char *other);
static Boolean isBusy(const char *s) { return !StrNCompare(s, "busy", 4) || !StrNCompare(s, "error", 5) || !StrNCompare(s, "setup", 5); }
static Boolean playerShown(void) { return (view == V_POD && psub == P_PLAYER) || (view == V_LIB && libPlay) || (view == V_RADIO && radPlay); }
static Boolean vis;   // the picture in place of the player (visuals.h)
static Boolean picShown(void) { return vis && ((view == V_LIB && libPlay) || (view == V_RADIO && radPlay)); }   // not for episodes
static const char *shownStatus(void) {   // the status line's text source, or NULL where there is none
  if (view == V_LIB || (view == V_RADIO && radPlay)) return playerShown() && isBusy(aStatus) ? aStatus : NULL;
  if (remoteView() || (view == V_POD && (psub == P_PLAYER || psub == P_SYNC))) return NULL;
  return isBusy(lStatus) ? lStatus : NULL;
}
static UInt32 hs(UInt32 h, const char *s) { while (*s) h = h * 31 + (UInt8)*s++; return h * 31 + 1; }
static UInt32 hn(UInt32 h, UInt32 n) { return h * 31 + n + 7; }
// the line over what plays in Nextcloud and Offline: what is being kept offline, else how much is (always room for it)
static Boolean savingShown(void) { return view == V_LIB && !libPlay && !fmode && (lib == L_NC || lib == L_LOCAL); }
// the heart: a song or a station that plays or is paused (not an episode: audio.sh would keep it with the songs)
static Boolean heartOn(void) { return nTitle[0] && StrCompare(nState, "stop") && StrCompare(nSrc, "pod") && !exists(LBASE "/playing"); }
static UInt8 loadAll(void) {
  char *n = readAll(ABASE "/now"), v[16];
  UInt32 h = 0, c = 0;
  UInt16 i;
  const char *st;
  firstLine(LBASE "/status", lStatus, sizeof(lStatus));
  firstLine(ABASE "/status", aStatus, sizeof(aStatus));
  firstLine(ABASE "/saving", saving, sizeof(saving));
  firstLine(ABASE "/space", space, sizeof(space));
  if (hoped && (hashOf(ABASE "/now", 0) != hopeNow || TimGetSeconds() - hopeAt >= 15)) hoped = false;
  if (!hoped) {
    val(n, "state", nState, sizeof(nState));
    val(n, "title", nTitle, sizeof(nTitle));
    val(n, "artist", nArtist, sizeof(nArtist));
    val(n, "source", nSrc, sizeof(nSrc));
    val(n, "elapsed", v, sizeof(v)); nElapsed = (UInt32)StrAToI(v);
    val(n, "duration", v, sizeof(v)); nDur = (UInt32)StrAToI(v);
    val(n, "index", v, sizeof(v)); nIndex = (UInt16)StrAToI(v);
    val(n, "fav", v, sizeof(v)); nFav = v[0] == '1';
  }
  if (n) MemPtrFree(n);
  loadRows();
  h = hn(hn(hn(hn(hn(hn(hn(hn(hn(h, view), lib), psub), libPlay), radPlay), picShown()), page), waiting), fmode);
  h = hs(hs(hn(h, nrows), path), podTitle);
  for (i = 0; i < nrows; i++) { Row *r = &rows[i]; h = hs(hs(hn(hn(hn(hn(hn(h, (UInt8)r->t), r->flag), r->a), r->b), r->c), r->name), r->info); }
  if (!nrows) h = hs(h, busyOr(view == V_LIB ? aStatus : lStatus, ""));   // the note of an empty list
  if (view == V_RADIO && psub) h = hashOf(LBASE "/found.q", h);
  if (view == V_POD && psub == P_ADD) h = hn(h, exists(LBASE "/cansearch"));
  if (view == V_POD && psub == P_SYNC) { h = hashOf(LBASE "/sync", h); h = hashOf(LBASE "/acct", h); h = hashOf(LBASE "/synced", h); h = hs(h, lStatus); }
  if (picShown()) {   // the picture and the line of what plays under it: a new song or state draws them again
    h = hs(hs(hs(hs(hn(h, nDur), nTitle), nArtist), nState), nSrc);
    if ((st = shownStatus()) != NULL) c = hs(c, st);   // in place of the artist: redrawn on its own
  } else if (playerShown()) {
    h = hs(hs(hs(hs(hn(h, nDur), nTitle), nArtist), nState), nSrc);
    { char dev[48]; btDev(dev); h = hs(h, dev); }
    h = hashOf(LBASE "/playing", h); h = hashOf(LBASE "/sleep", h); h = hn(h, exists(LBASE "/canresume"));
    if ((st = shownStatus()) != NULL) c = hs(c, st);   // in place of the artist: redrawn on its own
  } else if (!remoteView()) {   // the line of what plays
    c = hs(hs(hs(c, nTitle), nArtist), nState);
    c = hn(hn(c, exists(LBASE "/playing")), exists(LBASE "/canresume"));
    if (!StrNCompare(aStatus, "error", 5)) c = hs(c, aStatus);
  }
  if (!playerShown() && (st = shownStatus()) != NULL) c = hs(c, st);
  if (!remoteView()) c = hn(c, heartOn() && nFav);   // the heart: drawn again on its own (drawChrome)
  if (savingShown()) c = hs(hs(c, saving), space);   // the saving line: on its own too, it ticks while albums come
  if (h != sigL) { sigL = h; sigC = c; return 2; }
  if (c != sigC) { sigC = c; return 1; }
  return 0;
}

#include "visuals.h"   // the now playing pictures

// ------------------------------------------------------------------ text input
static Boolean askText(const char *label, const char *ok, const char *pre, char *out, UInt16 max) {   // the shared dialog, pre-filled
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesStandard), area = PINGetInputAreaState(), r;
  FormType *frm = FrmInitForm(TextForm);
  FieldType *fld = FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextField));
  FrmCopyLabel(frm, TextLabel, label);
  FldSetMaxChars(fld, max - 1);
  if (pre && pre[0]) {
    MemHandle h = MemHandleNew(StrLen(pre) + 1);
    if (h) { StrCopy(MemHandleLock(h), pre); MemHandleUnlock(h); FldSetTextHandle(fld, h); }
  }
  CtlSetLabel(FrmGetObjectPtr(frm, FrmGetObjectIndex(frm, TextOK)), ok);
  FrmSetFocus(frm, FrmGetObjectIndex(frm, TextField));
  r = FrmDoDialog(frm);
  out[0] = 0;
  if (r == TextOK) { const char *s = FldGetTextPtr(fld); StrNCopy(out, s ? s : "", max - 1); out[max - 1] = 0; }
  FrmDeleteForm(frm);
  WinSetCoordinateSystem(prev);
  PINSetInputAreaState(area);
  return r == TextOK && out[0];
}

// ------------------------------------------------------------------ drawing
static void fit(const char *t, Coord x, Coord y, Coord w) {   // as much as fits, then an ellipsis (current font)
  UInt16 n = StrLen(t);
  if (FntCharsWidth(t, n) <= w) { WinDrawChars(t, n, x, y); return; }
  while (n && FntCharsWidth(t, n) + FntCharsWidth("\x85", 1) > w) n--;
  WinDrawChars(t, n, x, y);
  WinDrawChars("\x85", 1, x + FntCharsWidth(t, n), y);
}
static void dotted(Coord y) { Coord x; for (x = 8; x < W - 8; x += 6) WinDrawPixel(x, y); }
static void wrapText(const char *msg, Coord x, Coord y, Coord w) {
  UInt16 len = StrLen(msg);
  FntSetFont(stdFont);
  while (len) { UInt16 k = FntWordWrap(msg, w); if (!k || k > len) k = len; WinDrawChars(msg, k, x, y); msg += k; len -= k; y += 22; }
}
static void star(Coord sx, Coord sy) {
  static const char *s[10] = { "    ##    ", "    ##    ", "   ####   ", "##########", " ######## ", "  ######  ", "  ######  ", " ###  ### ", " ##    ## ", "##      ##" };
  UInt8 r, c;
  for (r = 0; r < 10; r++) for (c = 0; c < 10; c++) if (s[r][c] == '#') kFill(sx + c * 2, sy + r * 2, 2, 2, true);
}
static void plusBox(Coord sx, Coord sy) { kFrame(sx, sy, 22, 22, 2); kFill(sx + 10, sy + 5, 2, 12, true); kFill(sx + 5, sy + 10, 12, 2, true); }
static void checkBox(Coord x, Coord y, Boolean on) {
  kFrame(x, y, 22, 22, 2);
  if (on) { Coord i; for (i = 0; i < 5; i++) kFill(x + 4 + i, y + 10 + i, 2, 2, true); for (i = 0; i < 9; i++) kFill(x + 8 + i, y + 14 - i, 2, 2, true); }
}
static void folderMark(Coord x, Coord y) { kFrame(x, y + 3, 18, 13, 2); kFill(x, y, 8, 4, true); }
static void savedDot(Coord x, Coord y) { kFill(x + 2, y, 8, 12, true); kFill(x, y + 2, 12, 8, true); }   // ● = kept offline
static void triangle(Coord x, Coord y) { Coord i; for (i = 0; i < 5; i++) kFill(x + i * 3, y + i * 2, 3, 24 - i * 4, true); }
static void speaker(Coord x, Coord y) {   // the little speaker of "Sound to"
  kFill(x, y + 6, 5, 8, true); kFill(x + 5, y + 4, 2, 12, true); kFill(x + 7, y + 2, 2, 16, true); kFill(x + 9, y, 2, 20, true);
  kFill(x + 14, y + 6, 2, 8, true); kFill(x + 18, y + 3, 2, 14, true);
}
#define HEARTW KT_TARGET_MIN   // the heart's target, 22 x 18 drawn in its middle
static void heart(Coord x, Coord y, Boolean full) {   // full: a favorite; an outline: tap it to keep what plays
  static const char *h[9] = { " ###   ### ", "##### #####", "###########", "###########", " ######### ", "  #######  ", "   #####   ", "    ###    ", "     #     " };
  Int16 r, c;
  for (r = 0; r < 9; r++)
    for (c = 0; c < 11; c++) {
      Boolean on = h[r][c] == '#';
      if (on && !full) on = r == 0 || r == 8 || c == 0 || c == 10 || h[r - 1][c] != '#' || h[r + 1][c] != '#' || h[r][c - 1] != '#' || h[r][c + 1] != '#';
      if (on) kFill(x + c * 2, y + r * 2, 2, 2, true);
    }
}

// The trail at the top (it stands where Back was): the places above, in std, each a target that goes there; the place you
// are in, in bold; "›" between. Too long: the places nearest stay, an ellipsis at the left goes to the one before them.
// A Play at its right end plays what the page shows. Places are added with crumb() before crumbLine().
#define MAXC 10
#define CRUMBH 44
static char cLab[MAXC][64];
static UInt16 cEnd[MAXC];   // the library: how much of path[] a place is (0: the top), or one of these:
#define C_NC 0xffff         // Nextcloud's list, from its music folders
#define C_FOLDERS 0xfffe    // the music folders, from choosing one
static UInt8 nC;
static void crumb(const char *t, UInt16 end) {
  if (nC == MAXC) { MemMove(cLab[0], cLab[1], sizeof(cLab[0]) * (MAXC - 1)); MemMove(&cEnd[0], &cEnd[1], sizeof(cEnd[0]) * (MAXC - 1)); nC--; }
  StrNCopy(cLab[nC], t, 63); cLab[nC][63] = 0; cEnd[nC] = end; nC++;
}
static void playGlyph(KButton *k, const char *word) {   // a round button with a play triangle, and a word after it
  Coord tw = word ? kTextW(word, boldFont) + 8 : 0, x = k->r.topLeft.x + (k->r.extent.x - 15 - tw) / 2;
  kDrawButton(k, boldFont);
  triangle(x, k->r.topLeft.y + (k->r.extent.y - 24) / 2);
  if (word) kText(word, x + 15 + 8, k->r.topLeft.y + (k->r.extent.y - 22) / 2, boldFont, false);
}
static Coord crumbLine(Coord y, Boolean play) {
  Coord x = 12, avail = W - 24, sep, ell, w[MAXC], total;
  Int16 first, i;
  if (play) {
    Coord pw = 15 + 8 + kTextW("Play", boldFont) + KBTNPAD;
    KButton *k = kAdd(B_CPLAY, "", W - 12 - pw, y + 2, pw, 40);
    playGlyph(k, "Play");
    avail -= pw + KGAP;
  }
  sep = kTextW("\x9B", stdFont) + 16; ell = kTextW("\x85", stdFont) + 16;
  for (i = 0; i < nC; i++) w[i] = kTextW(cLab[i], i + 1 < nC ? stdFont : boldFont);
  for (first = 0; first < nC - 1; first++) {   // the most places that fit, counted from the right
    for (total = first ? ell + sep : 0, i = first; i < nC; i++) total += w[i] + (i + 1 < nC ? sep : 0);
    if (total <= avail) break;
  }
  if (first) {   // "…": the place before the first one shown
    kAdd((UInt16)(B_CRUMB + first - 1), "", 0, y, x + ell, CRUMBH - 2);
    kText("\x85", x, y + 11, stdFont, false); x += ell - 16;
    kText("\x9B", x + 8, y + 11, stdFont, false); x += sep;
  }
  for (i = first; i < nC; i++) {
    if (i + 1 < nC) {
      Coord tw = w[i] + 12 < 44 ? 44 : w[i] + 12;
      kAdd((UInt16)(B_CRUMB + i), "", x + w[i] / 2 - tw / 2, y, tw, CRUMBH - 2);
      kText(cLab[i], x, y + 11, stdFont, false); x += w[i];
      kText("\x9B", x + 8, y + 11, stdFont, false); x += sep;
    } else { FntSetFont(boldFont); fit(cLab[i], x, y + 11, 12 + avail - x); }
  }
  kFill(0, y + CRUMBH - 2, W, 2, true);
  return y + CRUMBH;
}
#define KBAR 56
static Coord miniY(void) { return H - barH - 52; }
static Coord statusY(void) { return miniY() - 22; }
// the rows that fit from top down to the line of what plays: the bar only when there is something for it, or pages
static void fitRows(Coord top, Boolean barButtons) {
  barH = barButtons ? KBAR : 0;
  perPg = (UInt16)((miniY() - top) / rowH);
  if (!barButtons && nrows > perPg) { barH = KBAR; perPg = (UInt16)((miniY() - top) / rowH); }
  if (!perPg) perPg = 1;
  pages = nrows ? (nrows + perPg - 1) / perPg : 1;
  if (page >= pages) page = pages - 1;
}
static KButton *slot(UInt16 id, Boolean again, Coord x, Coord y, Coord w, Coord h, const char *label) {   // again: the button there already
  KButton *k = again ? kFind(id) : NULL;
  if (!k) return kAdd(id, label, x, y, w, h);
  RctSetRectangle(&k->r, x, y, w, h); k->label = label; k->off = k->on = k->inv = false;
  return k;
}
static Coord miniW(void) { return W - 132 - (heartOn() ? HEARTW + 4 : 0); }   // the text of the line of what plays
static void miniTime(Coord y) {   // the second line: the artist, the time (under the picture: work in progress in their place)
  char t[90], c[12];
  const char *st = picShown() ? shownStatus() : NULL;
  hms(nElapsed, c);
  if (st) StrPrintF(t, "%s%s", !StrNCompare(st, "busy", 4) ? st + 5 : kStatusText(st), !StrNCompare(st, "busy", 4) ? "\x85" : "");
  else StrPrintF(t, "%s \x95 %s", nArtist, c);
  FntSetFont(stdFont); fit(t, 12, y + 27, miniW());
}
// what plays: title, artist, Play/Pause (Stop for an episode that can't pause yet). again: on its own, over what is there
static void drawMini(Boolean again) {
  KButton *k;
  Coord y = miniY();
  Boolean playing = !StrCompare(nState, "play"), ours = exists(LBASE "/playing"), stopOnly = ours && !exists(LBASE "/canresume");
  Boolean hrt = heartOn();
  Coord tw = miniW();
  if (again) {
    if ((k = kFind(B_PLAY)) != NULL) k->off = true;
    if ((k = kFind(B_MINI)) != NULL) k->off = true;
    if ((k = kFind(B_HEART)) != NULL) k->off = true;
    kFill(0, y, W, 52, false);
  }
  kFill(0, y, W, 2, true);
  if (!nTitle[0] || !StrCompare(nState, "stop")) {
    kText(!StrNCompare(aStatus, "error", 5) ? kStatusText(aStatus) : "Nothing playing.", 12, y + 16, stdFont, false);
    return;
  }
  FntSetFont(boldFont); fit(nTitle, 12, y + 6, tw);
  miniTime(y);
  if (hrt) { slot(B_HEART, again, W - 112 - HEARTW, y + 2, HEARTW, KT_TARGET_MIN, ""); heart(W - 112 - HEARTW + (HEARTW - 22) / 2, y + 17, nFav); }
  if (ours || view == V_LIB || view == V_RADIO) slot(B_MINI, again, 0, y + 2, tw + 12, 48, "");   // to the player (under the picture: back to it)
  k = slot(B_PLAY, again, W - 110, y + 6, 98, 40, stopOnly ? "Stop" : playing ? "Pause" : "Play"); k->inv = true; kDrawButton(k, boldFont);
}
// the bar: up to two buttons at the left, the pager at the right (Back is in the trail at the top)
static Coord barX;   // where the bar's buttons end
static Boolean barEq;   // the bar has Sound... after its first button (the players)
static void bottom(const char *a1, const char *a2) {
  KButton *k;
  Coord x = 12, y = H - KBAR + 8;
  barX = x;
  if (!barH) return;
  kFill(0, H - KBAR, W, 2, true);
  if (a1) { Coord w = kTextW(a1, boldFont) + KBTNPAD; k = kAdd(B_A1, a1, x, y, w, 40); kDrawButton(k, boldFont); x += w + KGAP; }
  if (barEq) { Coord w = kTextW("Sound\x85", boldFont) + KBTNPAD; k = kAdd(B_EQ, "Sound\x85", x, y, w, 40); kDrawButton(k, boldFont); x += w + KGAP; }
  if (a2) { Coord w = kTextW(a2, boldFont) + KBTNPAD; k = kAdd(B_A2, a2, x, y, w, 40); kDrawButton(k, boldFont); x += w + KGAP; }
  barX = x;
  if (pages > 1) {
    char pg[12];
    Coord tw;
    StrPrintF(pg, "%u / %u", page + 1, pages); tw = kTextW(pg, boldFont);
    k = kAdd(B_PREV, "\x8B", W - 12 - 48 - KGAP - tw - KGAP - 48, y, 48, 40); k->off = page == 0; kDrawButton(k, boldFont);
    kText(pg, W - 12 - 48 - KGAP - tw, y + 10, boldFont, false);
    k = kAdd(B_NEXT, "\x9B", W - 12 - 48, y, 48, 40); k->off = page + 1 >= pages; kDrawButton(k, boldFont);
  }
}
static void emptyNote(Coord y, const char *msg) { wrapText(msg, 14, y + 10, W - 28); }
static const char *busyOr(const char *st, const char *other) {
  if (!StrNCompare(st, "error", 5) || !StrNCompare(st, "setup", 5)) return kStatusText(st);   // before "waiting": the list may never come
  if (waiting || !StrNCompare(st, "busy", 4)) return "Loading\x85";
  return other;
}
static void statusLine(const char *st) {   // a short line above the player for errors and work in progress
  if (st && isBusy(st)) {
    char t[90];
    StrPrintF(t, "%s", !StrNCompare(st, "busy", 4) ? st + 5 : kStatusText(st));
    if (!StrNCompare(st, "busy", 4)) StrCat(t, "\x85");
    FntSetFont(stdFont); WinDrawTruncChars(t, StrLen(t), 10, statusY(), W - 20);
  }
}
static void savingLine(void) {   // over the line of what plays (Nextcloud, Offline): Saving Blue Room 3/12, or the space
  char t[96];
  if (saving[0]) {
    if (!StrCompare(saving, "starting")) StrCopy(t, "Saving\x85"); else StrPrintF(t, "Saving %s\x85", saving);
  } else if (space[0]) {   // "used free kept", in MB
    char fr[12], kp[8], *p = space;
    UInt16 used = (UInt16)StrAToI(p), k = 0;
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
    while (*p && *p != ' ' && k < sizeof(fr) - 1) fr[k++] = *p++;
    fr[k] = 0; k = 0;
    while (*p == ' ') p++;
    while (*p && *p != ' ' && k < sizeof(kp) - 1) kp[k++] = *p++;
    kp[k] = 0;
    StrPrintF(t, "Offline: %u MB, %s kept \x95 %s MB free", used, kp[0] ? kp : "0", fr[0] ? fr : "?");
  } else return;
  FntSetFont(stdFont); fit(t, 12, statusY(), W - 24);
}
// the library's right ends: Play on a folder, Save on Nextcloud, Remove on a favorite, a copy kept offline or a music
// folder (hit by x in tapRow)
#define PLAYW 48
#define SAVEW 60
static Coord rmW(void) { return kTextW("Remove", stdFont); }
static Boolean hasRemove(void) { return fmode == 1 || (!fmode && (lib == L_FAV || lib == L_LOCAL)); }
static Coord libRight(const Row *r) {   // how much of the row's right side they take
  Boolean dir = r->t == 'd' && (lib == L_NC || lib == L_LOCAL) && !fmode;
  if (fmode == 1) return 12 + rmW() + 8;
  if (fmode) return 16;
  if (lib == L_NC) return 12 + SAVEW + (dir ? KGAP + PLAYW : 0) + 8;
  if (lib == L_LOCAL) return 12 + rmW() + 8 + (dir ? KGAP + PLAYW : 0);
  if (lib == L_FAV) return 12 + rmW() + 8;
  return 16;
}
// the rows: name over info, a right end (drawn by the caller)
static void drawRows(Coord y, Boolean rightEnd) {
  UInt16 i;
  listTop = y; listLeft = 0;
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {
    Row *r = &rows[i];
    Coord x = 12, room;
    if (view == V_LIB && r->t == 'd') { folderMark(12, y + 14); x = 40; }
    if (view == V_LIB && r->t == 'p') { kFill(12, y + 15, 16, 2, true); kFill(12, y + 21, 16, 2, true); kFill(12, y + 27, 10, 2, true); x = 40; }
    if (view == V_POD && psub == P_EPS) {   // a dot for new, a ring for begun, a check for played
      if (r->flag) checkBox(10, y + 13, true);
      else if (r->b) { kFrame(12, y + 16, 16, 16, 2); kFill(16, y + 20, 4, 8, true); }
      else if (r->t == 'n') kFill(14, y + 19, 12, 12, true);
      x = 40;
    }
    room = W - x - (view == V_LIB ? libRight(r) : rightEnd ? 70 : 16);
    FntSetFont(view == V_LIB && r->t == 'd' ? boldFont : (r->info[0] ? boldFont : stdFont));
    fit(r->name, x, y + (r->info[0] ? 4 : 13), room);
    if (r->info[0]) { FntSetFont(stdFont); fit(r->info, x, y + 25, room); }
    dotted(y + rowH - 2);
    y += rowH;
  }
}

// the library's trail: the list at the top, then the folders down to this one. A music folder chosen in Nextcloud is one
// place (audio.sh's "up" goes from it straight to the list of chosen folders); with only one chosen, that folder is the top.
static void libCrumbs(void) {
  UInt16 n = StrLen(path), top = 0, s;
  nC = 0;
  if (fmode) {   // Nextcloud › Music folders (› Files › the folders down to the one shown, while choosing)
    crumb(libName[L_NC], C_NC); crumb("Music folders", C_FOLDERS);
    if (fmode == 1) return;
    crumb("Files", 0);
    for (top = 0; top < n; ) {
      char t[64];
      UInt16 k = 0;
      if (path[top] == '/') top++;
      for (; top < n && path[top] != '/'; top++) if (k < 63) t[k++] = path[top];
      t[k] = 0;
      if (k) crumb(t, top);
    }
    return;
  }
  if (lib == L_FAV || lib == L_QUEUE) { crumb(lib == L_FAV ? "Your favorites" : "Up next", 0); return; }
  if (!path[0]) { crumb(lib == L_NC ? "Your music folders" : "Kept on the Kindle", 0); return; }
  if (lib == L_NC) {
    char *f = readAll(ABASE "/folders"), *p, l[128];
    UInt16 nf = 0;
    for (p = f; p && *p; ) {
      UInt16 len;
      copyField(&p, l, sizeof(l), '\n');
      if (*p == '\n') p++;
      if (!(len = StrLen(l))) continue;
      nf++;
      if (len > top && len <= n && !StrNCompare(path, l, len) && (path[len] == 0 || path[len] == '/')) top = len;
    }
    if (f) MemPtrFree(f);
    if (!nf && !StrNCompare(path, "Music", 5) && (path[5] == 0 || path[5] == '/')) top = 5;   // audio.sh's default
    if (!top) { while (top < n && path[top] != '/') top++; }
    if (nf > 1) crumb(libName[lib], 0);
    s = top;
    while (s && path[s - 1] != '/') s--;
    { char t[64]; UInt16 k = top - s < 63 ? top - s : 63; MemMove(t, path + s, k); t[k] = 0; crumb(t, top); }
  } else crumb(libName[lib], 0);
  while (top < n) {   // the folders below, one place each
    char t[64];
    UInt16 k = 0;
    if (path[top] == '/') top++;
    for (s = top; top < n && path[top] != '/'; top++) if (k < 63) t[k++] = path[top];
    t[k] = 0;
    if (k) crumb(t, top);
    (void)s;
  }
}
static void drawPlayer(Coord y);
// the party jukebox: the code guests scan, and the way to end it (audio.sh "party on"; games/juke.h serves the phones)
static void drawParty(Coord y) {
  char *t = readAll("/PALM/Games/state"), *p = t, on[8], url[64], ssid[48], l[96];
  KButton *k;
  UInt16 len, i;
  char *f[3] = { on, url, ssid };
  UInt16 cap[3] = { sizeof(on), sizeof(url), sizeof(ssid) };
  for (i = 0; i < 3; i++) {
    f[i][0] = 0;
    if (!p || !*p) continue;
    copyField(&p, f[i], cap[i], '\n');
    if (*p == '\n') p++;
    len = StrLen(f[i]); if (len && f[i][len - 1] == '\r') f[i][len - 1] = 0;
  }
  if (t) MemPtrFree(t);
  nC = 0; crumb("Library", 0); crumb("Party", 0);
  y = crumbLine(y, false);
  pages = 1;
  if (!StrCompare(on, "on") && url[0]) {
    Coord side = W - 80, h, end = (nTitle[0] ? miniY() : H - KBAR) - 76;   // the address and the Wi-Fi name stay above the line of what plays
    if (side > end - y) side = end - y;
    wrapText("Guests on your Wi-Fi scan this and add songs from your music.", 14, y + 4, W - 28);
    y += 28;
    StrPrintF(l, "%sjukebox", url);
    h = kQr(l, W / 2, y, side, exists("/PALM/dark"));
    y += h + 2;
    kText(l, (W - kTextW(l, boldFont)) / 2, y, boldFont, false);
    if (ssid[0]) { StrPrintF(l, "Wi-Fi: %s", ssid); kText(l, (W - kTextW(l, stdFont)) / 2, y + 22, stdFont, false); }
  } else emptyNote(y, url[0] ? url : "Opening the table\x85 (Wi-Fi is needed)");
  k = kAdd(B_A1, "End party", 12, H - KBAR + 8, kTextW("End party", boldFont) + KBTNPAD, 40); kDrawButton(k, boldFont);
  kFill(0, H - KBAR, W, 2, true);
}
static void drawLib(Coord y) {
  UInt16 i;
  Boolean canPlay = nrows && lib != L_QUEUE && !fmode;
  KButton k, *b;
  if (party) { drawParty(y); return; }
  libCrumbs();
  if (libPlay) { crumb("Playing", 0); y = crumbLine(y, false); drawPlayer(y); return; }
  fitRows(y + CRUMBH + 4 + (savingShown() ? 22 : 0), true);   // room for the saving line, always (no jumps)
  y = crumbLine(y, canPlay);
  if (!nrows) emptyNote(y, busyOr(aStatus, fmode == 1 ? "No music folders yet: Add folder\x85" :
                                         fmode ? "No folders in here: Use this folder, or go up in the line at the top." :
                                         lib == L_QUEUE ? "Nothing queued: play a song, a folder or a station." :
                                         lib == L_FAV ? "No favorites yet: tap the heart while a song or a station plays." :
                                         lib == L_LOCAL ? "Nothing kept yet: in Nextcloud, tap Save next to an album." : "This folder is empty."));
  drawRows(y, true);
  MemSet(&k, sizeof(k), 0);
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {   // right ends: drawn as buttons, hit by x in tapRow
    Coord ry = y + (i - page * perPg) * rowH, sx = W - 12 - SAVEW;
    Row *r = &rows[i];
    if (lib == L_NC && !fmode) {
      if (r->flag) savedDot(sx + SAVEW / 2 - 6, ry + 18);
      else { RctSetRectangle(&k.r, sx, ry + 5, SAVEW, 38); k.label = "Save"; kDrawButton(&k, stdFont); }
    }
    if (r->t == 'd' && (lib == L_NC || lib == L_LOCAL) && !fmode) {
      RctSetRectangle(&k.r, lib == L_NC ? sx - KGAP - PLAYW : W - 12 - rmW() - KGAP - PLAYW, ry + 5, PLAYW, 38); k.label = "";
      playGlyph(&k, NULL);
    }
    if (hasRemove()) kText("Remove", W - 12 - rmW(), ry + 13, stdFont, false);
  }
  if (savingShown()) savingLine();
  // with pages, the pager needs the room: Done and Cancel are also in the top line (Nextcloud, Music folders)
  if (fmode == 1) bottom("Add folder\x85", pages > 1 ? NULL : "Done");
  else if (fmode) bottom("Use this folder", pages > 1 ? NULL : "Cancel");
  else bottom("Party\x85", NULL);
  if (fmode && (b = kFind(B_A1)) != NULL) { b->off = fmode == 2 && !path[0]; b->inv = !b->off; kDrawButton(b, boldFont); }   // the main one (not the Files root)
}

static void drawRadio(Coord y) {
  KButton *k;
  UInt16 i;
  char t[80];
  if (radPlay) {   // the player, opened by a station (or the line of what plays): the list it came from, then Playing
    nC = 0;
    crumb(psub ? "Stations found" : "Your stations", 0);
    crumb("Playing", 0);
    y = crumbLine(y, false);
    drawPlayer(y);
    return;
  }
  k = kAdd(B_BIG, "Search radio-browser.info\x85", 6, y, W - 12, 38); kDrawButton(k, boldFont);
  y += 46;
  if (psub) {   // the field to search in: name, country, language, tag
    static const char *by[4] = { "Name", "Country", "Language", "Tag" }, *key[4] = { "name", "country", "language", "tag" };
    char q[72], *p = q, field[12];
    Coord cw = (W - 12) / 4;
    firstLine(LBASE "/found.q", q, sizeof(q));
    copyField(&p, field, sizeof(field), '|');
    for (i = 0; i < 4; i++) {
      k = kAdd((UInt16)(B_CHIP + i), by[i], 6 + i * cw, y, cw - 4, 30); k->on = !StrCompare(field, key[i]); kDrawButton(k, stdFont);
    }
    y += 38;
    StrPrintF(t, "\"%s\" \x95 %u found", p, nrows);
  } else StrPrintF(t, "Your stations \x95 %u", nrows);
  nC = 0;
  if (psub) crumb("Your stations", 0);
  crumb(t, 0);
  fitRows(y + CRUMBH + 24, false);
  y = crumbLine(y, false);
  if (!nrows) emptyNote(y, busyOr(lStatus, psub ? "Nothing found: try another word, or search by tag." : "No stations yet: search for one, then tap + to keep it."));
  drawRows(y, true);
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {
    Coord ry = y + (i - page * perPg) * rowH;
    if (psub) plusBox(W - 40, ry + 12); else star(W - 40, ry + 13);
  }
  statusLine(shownStatus());
  bottom(NULL, NULL);
}

static Coord pbY = -1;    // where the player's bar is, for its own small update
static Coord hpY = -1;    // where the player's heart is (-1: none)
static Coord plY = -1, plX = 12;   // the player's second line: the artist, or work in progress (songs being collected) in its place
static char plArtist[64];
static void playerLine(void) {
  const char *st = shownStatus();
  char t[90];
  if (st) StrPrintF(t, "%s%s", !StrNCompare(st, "busy", 4) ? st + 5 : kStatusText(st), !StrNCompare(st, "busy", 4) ? "\x85" : "");
  else StrCopy(t, plArtist);
  FntSetFont(stdFont); fit(t, plX, plY, W - plX - 12);
}
static UInt32 pbSecs;
static void drawPlayerBar(UInt32 el) {
  char a[12], b[12], t[16];
  Coord y = pbY, bw = W - 24;
  if (y < 0) return;
  kFill(12, y, bw, 42, false);
  kFrame(12, y, bw, 14, 2);
  if (pbSecs) kFill(14, y + 2, (Coord)((UInt32)(bw - 4) * (el > pbSecs ? pbSecs : el) / pbSecs), 10, true);
  hms(el, a); kText(a, 12, y + 20, boldFont, false);
  if (pbSecs) { hms(pbSecs > el ? pbSecs - el : 0, b); StrPrintF(t, "-%s", b); kText(t, W - 12 - kTextW(t, boldFont), y + 20, boldFont, false); }
  drawnAt = TimGetSeconds();
}
static void recordMark(Coord cx, Coord cy) {   // a small record: the picture is behind it
  Coord dy;
  for (dy = -9; dy <= 9; dy++) { Int16 dx = isqrt(81 - (Int32)dy * dy); kFill(cx - dx, cy + dy, 2 * dx + 1, 1, true); }
  kFill(cx - 3, cy - 3, 7, 7, false); kFill(cx - 1, cy - 1, 3, 3, true);
}
static void drawPlayer(Coord y) {
  KButton *k;
  char key[12], id[12], title[64], t[80];
  UInt32 secs = 0, el = 0;
  Boolean ours = podPlaying(key, id, &secs, title), resume = exists(LBASE "/canresume"), playing = !StrCompare(nState, "play");
  Boolean pic = view == V_LIB || view == V_RADIO;   // songs and stations have the pictures; an episode has not
  Coord tx = pic ? 36 : 12, sy;
  Boolean twoLines;
  if (!ours) { StrCopy(title, nTitle); }
  if (!ours || !StrCompare(nTitle, title)) el = nElapsed;
  if (!secs) secs = nDur;
  barH = KBAR;
  y += 6;
  hpY = -1;
  if (heartOn()) {   // the heart at the right of the title: in or out of the favorites
    hpY = y + 4;
    kAdd(B_HEART, "", W - 8 - HEARTW, y - 6, HEARTW + 8, 48);
    heart(W - 12 - 22, hpY, nFav);
  }
  if (pic) { recordMark(19, y + 14); kAdd(B_VIS, "", 0, y - 4, hpY >= 0 ? W - 8 - HEARTW : W, 60); }   // the title: a tap shows the picture
  FntSetFont(largeBoldFont); fit(title[0] ? title : "Nothing playing", tx, y, W - tx - 12 - (hpY >= 0 ? HEARTW : 0));
  y += 28;
  { char pn[64]; pn[0] = 0;
    if (ours) {   // the podcast's name, from the list
      char *f = readAll(LBASE "/podcasts"), *p, rid[12];
      if (f) { for (p = f; *p; ) { copyField(&p, rid, sizeof(rid), '|'); if (!StrCompare(rid, id)) { UInt16 k; for (k = 0; k < 5; k++) { char z[16]; copyField(&p, z, sizeof(z), '|'); } copyField(&p, pn, sizeof(pn), '|'); break; } while (*p && *p != '\n') p++; if (*p) p++; } MemPtrFree(f); }
    }
    StrCopy(plArtist, pn[0] ? pn : nArtist); plY = y; plX = tx;
    playerLine(); }
  y += 30;
  pbY = y; pbSecs = secs;
  drawPlayerBar(el);
  y += 46;
  { Coord cx = W / 2;
    Boolean song = !ours && title[0] && StrCompare(nSrc, "radio");   // a song: the one before, the next one
    k = kAdd(B_SKIPB, ours ? "<< 30" : "Previous", cx - 186, y, 110, 48); k->off = ours ? !resume : !song; kDrawButton(k, boldFont);
    k = kAdd(B_PP, resume || !ours ? (playing ? "Pause" : "Play") : (playing ? "Stop" : "Play"), cx - 60, y, 120, 48); k->inv = true; kDrawButton(k, boldFont);
    k = kAdd(B_SKIPF, ours ? "30 >>" : "Next", cx + 76, y, 110, 48); k->off = ours ? !resume : !song; kDrawButton(k, boldFont); }
  y += 54;
  { static const char *sl[4] = { "Off", "15 min", "30 min", "60 min" };
    char e[16];
    UInt32 end = 0;
    UInt16 i;
    Coord x = 130, cw = (W - 136) / 4;
    firstLine(LBASE "/sleep", e, sizeof(e)); end = (UInt32)StrAToI(e);
    kText("Sleep timer", 12, y + 7, boldFont, false);
    for (i = 0; i < 4; i++) {
      k = kAdd((UInt16)(B_SLEEP + i), sl[i], x + i * cw, y, cw - 4, 32);
      k->on = i == 0 ? end == 0 : false; kDrawButton(k, stdFont);
    }
    y += 36;
    if (end > ktzUtc()) { StrPrintF(t, "Stops in %lu min", (end - ktzUtc() + 59) / 60); kText(t, 130, y, stdFont, false); y += 22; } }
  // where the sound goes (a tap on it: the sound window, as Sound... in the bar): set from the bar up, so it never runs
  // into the bar's rule; its second line (where to change the speaker) only when there is room for it
  twoLines = y + 4 <= H - KBAR - 50 && (resume || !ours);   // an episode that can't pause: its note in place of that line
  sy = twoLines ? H - KBAR - 50 : H - KBAR - 28;
  if (sy < y) sy = y;
  if (!resume && ours && sy - y >= 48) wrapText("Episodes can't pause or jump here yet; Stop keeps your place.", 12, y + 2, W - 24);
  { char bt[64], dev[48];
    btDev(dev);
    speaker(12, sy + 2);
    { char air[48]; airName(air);
      if (air[0]) StrPrintF(bt, "Sound to: %s (AirPlay)", air); else StrPrintF(bt, "Sound to: %s", dev[0] ? dev : "no speaker connected"); }
    FntSetFont(stdFont); fit(bt, 42, sy + 1, W - 54);
    kAdd(B_EQ, "", 0, sy - 2, W, 26);
    if (twoLines) { fit("Bluetooth settings  >", 42, sy + 23, W - 54); kAdd(B_BTSET, "", 0, sy + 20, W, 28); } }   // a link: System > Bluetooth
  barEq = true;
  pages = 1; bottom("Stop", pic ? "Picture" : NULL);
}

// The picture instead of the player (visuals.h): the line of what plays under it (or Controls) opens the player again,
// a tap on the picture shows the next one. Moving parts repaint only their own patch (visTick).
static const char *styleName(void) { return vStyle == VS_JUKE ? "Jukebox" : vStyle == VS_VINYL ? "Vinyl" : vStyle == VS_NIGHT ? "Night" : "Spin"; }
static void styleLabel(void) {   // in the bar, right of its buttons
  Coord x = barX + 4;
  kFill(x, H - KBAR + 4, W - x, KBAR - 6, false);
  FntSetFont(boldFont); fit(styleName(), x, H - KBAR + 18, W - 12 - x);
}
static void drawPic(void) {
  Coord y0 = KTITLE + 4;
  barH = KBAR; pages = 1;
  visDraw(y0, miniY() - 2, nIndex);
  kAdd(B_PIC, "", 0, y0, W, miniY() - 2 - y0);
  drawMini(false);
  bottom("Stop", "Controls");
  styleLabel();
}
static void picNext(void) {   // the next picture: only its area and its name, not the page
  Coord y0 = KTITLE + 4;
  vStyle = (UInt8)((vStyle + 1) % VS_N); vShown[0] = 0;
  kFill(0, y0, W, miniY() - 2 - y0, false);
  visDraw(y0, miniY() - 2, nIndex);
  styleLabel();
}

// The sound window: presets and three bands, as in Music (audio.sh applies them; PALM/Audio/eq holds a preset's name
// or "custom BASS MID TREBLE", each -6..6). Bass, Treble and Voice need the second player tool, which audio.sh gets
// once from the store (1.4 MB); without it the sound stays flat.
static const char *kEqKey[] = { "flat", "bass", "treble", "voice" }, *kEqName[] = { "Flat", "Bass", "Treble", "Voice" };
static const Int16 kEqBands[4][3] = { { 0, 0, 0 }, { 6, 0, 0 }, { 0, 0, 6 }, { 0, 4, 0 } };
static Boolean eqOpen;
static Boolean outOpen;     // "Play on": this Kindle or an AirPlay speaker (audio.sh, bin/raopsend)
static UInt32 outSeen;
static Int16 eqVal[3], eqPreset;   // -1: your own
static void eqLoad(void) {
  char t[32], *p;
  UInt16 i, k;
  firstLine(ABASE "/eq", t, sizeof(t));
  eqPreset = 0;
  for (i = 1; i < 4; i++) if (!StrCompare(t, kEqKey[i])) eqPreset = i;
  for (k = 0; k < 3; k++) eqVal[k] = kEqBands[eqPreset][k];
  if (!StrNCompare(t, "custom ", 7)) {
    eqPreset = -1;
    for (k = 0, p = t + 7; k < 3; k++) {
      eqVal[k] = (Int16)StrAToI(p);
      if (eqVal[k] < -6 || eqVal[k] > 6) eqVal[k] = 0;
      while (*p && *p != ' ') p++;
      while (*p == ' ') p++;
    }
  }
}
static void eqSave(void) {
  char line[32];
  if (eqPreset >= 0) StrPrintF(line, "%s\n", kEqKey[eqPreset]);
  else StrPrintF(line, "custom %d %d %d\n", eqVal[0], eqVal[1], eqVal[2]);
  kWriteFile(ABASE, ABASE "/eq", line, StrLen(line));
  areq("eq");
}
#define EQX 12
#define EQY (KTITLE + 8)
#define EQW (W - 2 * EQX)
#define EQP (EQY + 110)         // the presets, under where the sound goes
#define EQC (EQY + 176)         // the columns: seven cells each, +6 at the top
static Coord eqCell(void) { Coord c = (H - 4 - EQY - 248) / 7; return c < 14 ? 14 : c > 24 ? 24 : c; }
#define EQD (EQC + 7 * eqCell() + 30)   // Done
#define EQH (EQD + 42 - EQY)
static void drawEq(void) {
  static const char *band[3] = { "Bass", "Mid", "Treble" };
  Coord pw = (EQW - 20) / 4, cw = EQW / 3, cell = eqCell();
  UInt16 i, k;
  char t[64], dev[48];
  kFill(EQX - 3, EQY - 3, EQW + 6, EQH + 6, true);
  kFill(EQX, EQY, EQW, EQH, false);
  kFill(EQX, EQY, EQW, 30, true);
  kText("Sound", EQX + 10, EQY + 6, boldFont, true);
  btDev(dev);
  { char air[48]; airName(air);
    if (air[0]) StrPrintF(t, "Sound to: %s (AirPlay)", air); else StrPrintF(t, "Sound to: %s", dev[0] ? dev : "no speaker connected"); }
  FntSetFont(boldFont); fit(t, EQX + 10, EQY + 38, EQW - 20);
  if (exists(ABASE "/raop")) {   // AirPlay is installed: two halves
    Coord half = (EQW - 28) / 2;
    char air[48]; airName(air);
    kFrame(EQX + 10, EQY + 58, half, 28, 2); FntSetFont(boldFont); fit("Bluetooth  >", EQX + 18, EQY + 63, half - 16);
    StrPrintF(t, "%s  >", air[0] ? air : "Play on");
    kFrame(EQX + 18 + half, EQY + 58, half, 28, 2); fit(t, EQX + 26 + half, EQY + 63, half - 16);
  } else {
    kFrame(EQX + 10, EQY + 58, EQW - 20, 28, 2);   // the link: System > Bluetooth, where speakers and headphones are added
    kText("Bluetooth settings  >", EQX + 10 + (EQW - 20 - kTextW("Bluetooth settings  >", boldFont)) / 2, EQY + 63, boldFont, false);
  }
  FntSetFont(stdFont); fit("Volume: the adjust icon in the dock.", EQX + 10, EQY + 90, EQW - 20);
  for (i = 0; i < 4; i++) {
    Coord x = EQX + 4 + i * (pw + 4);
    Boolean on = eqPreset == (Int16)i;
    kFrame(x, EQP, pw, 32, 2);
    if (on) kFill(x + 2, EQP + 2, pw - 4, 28, true);
    kText(kEqName[i], x + (pw - kTextW(kEqName[i], boldFont)) / 2, EQP + 7, boldFont, on);
  }
  for (k = 0; k < 3; k++) {
    Coord cx = EQX + k * cw + cw / 2;
    kText(band[k], cx - kTextW(band[k], stdFont) / 2, EQC - 24, stdFont, false);
    for (i = 0; i < 7; i++) {
      Int16 level = 6 - 2 * (Int16)i;
      Coord y = EQC + i * cell;
      Boolean full = level <= eqVal[k];
      if (level == 0) kFill(cx - 34, y + cell / 2 - 1, 68, 3, true);   // the middle line
      if (full) kFill(cx - 24, y + 2, 48, cell - 4, true); else kFrame(cx - 24, y + 2, 48, cell - 4, 1);
    }
    StrPrintF(t, eqVal[k] > 0 ? "+%d" : "%d", eqVal[k]);
    kText(t, cx - kTextW(t, boldFont) / 2, EQC + 7 * cell + 4, boldFont, false);
  }
  kFrame(EQX + EQW / 2 - 50, EQD, 100, 34, 2);
  kText("Done", EQX + EQW / 2 - kTextW("Done", boldFont) / 2, EQD + 8, boldFont, false);
}
// System > Bluetooth, straight from here: the file tells System who to go back to when Done is tapped
static void openBluetooth(void) {
  DmSearchStateType st;
  UInt16 card;
  LocalID id;
  kWriteFile("/PALM", "/PALM/bluetooth", "Klis", 4);
  if (DmGetNextDatabaseByTypeCreator(true, &st, sysFileTApplication, 'Ksys', true, &card, &id) == errNone && id)
    SysUIAppSwitch(card, id, sysAppLaunchCmdNormalLaunch, NULL);
}
// "Play on": this Kindle first, then the speakers audio.sh found (PALM/Audio/speakers "address|port|name")
#define OUTN 5
static UInt16 outList(char who[OUTN][96], char names[OUTN][48]) {
  char *f = readAll(ABASE "/speakers"), *p, a[24], port[8];
  UInt16 n = 0;
  if (!f) return 0;
  for (p = f; *p && n < OUTN; ) {
    copyField(&p, a, sizeof(a), '|'); copyField(&p, port, sizeof(port), '|'); copyField(&p, names[n], 48, '\n');
    if (a[0] && port[0] && names[n][0]) { StrPrintF(who[n], "%s %s %s", a, port, names[n]); n++; }
  }
  MemPtrFree(f);
  return n;
}
static void drawOut(void) {
  static char who[OUTN][96], names[OUTN][48];
  char air[48];
  UInt16 i, n = outList(who, names);
  airName(air);
  kFill(EQX - 3, EQY - 3, EQW + 6, EQH + 6, true);
  kFill(EQX, EQY, EQW, EQH, false);
  kFill(EQX, EQY, EQW, 30, true);
  kText("Play on", EQX + 10, EQY + 6, boldFont, true);
  for (i = 0; i <= n; i++) {
    Coord y = EQY + 40 + i * 40;
    Boolean on = i ? !StrCompare(air, names[i - 1]) : !air[0];
    kFrame(EQX + 10, y, EQW - 20, 34, 2);
    if (on) kFill(EQX + 12, y + 2, EQW - 24, 30, true);
    kText(i ? names[i - 1] : "This Kindle", EQX + 20, y + 8, boldFont, on);
  }
  FntSetFont(stdFont);
  if (!n) fit("No speaker found yet. Tap Search.", EQX + 10, EQY + 90, EQW - 20);
  kFrame(EQX + 10, EQD, 100, 34, 2);
  kText("Search", EQX + 60 - kTextW("Search", boldFont) / 2, EQD + 8, boldFont, false);
  kFrame(EQX + EQW - 110, EQD, 100, 34, 2);
  kText("Done", EQX + EQW - 60 - kTextW("Done", boldFont) / 2, EQD + 8, boldFont, false);
  outSeen = hashOf(ABASE "/speakers", 0);
}
static void openOut(void) {
  outOpen = true;
  areq("airplay scan");   // at once, every time
}
static Boolean outTap(Coord x, Coord y) {   // false when the window closed
  static char who[OUTN][96], names[OUTN][48];
  char line[128];
  UInt16 n = outList(who, names), i;
  if (x < EQX || x >= EQX + EQW || y < EQY || y >= EQY + EQH) return false;
  if (y >= EQD) {
    if (x < EQX + 120) { areq("airplay scan"); return true; }
    return false;
  }
  if (y < EQY + 40) return true;
  i = (y - EQY - 40) / 40;
  if (i > n) return true;
  if (!i) areq("airplay off"); else { StrPrintF(line, "airplay use %s", who[i - 1]); areq(line); }
  return false;
}
// a tap while the window is open: false when it closed (Done, or a tap outside it)
static Boolean eqTap(Coord x, Coord y) {
  Coord pw = (EQW - 20) / 4, cw = EQW / 3, cell = eqCell();
  if (x < EQX || x >= EQX + EQW || y < EQY || y >= EQY + EQH || y >= EQD) return false;
  if (y >= EQY + 58 && y < EQY + 86 && x >= EQX + 10 && x < EQX + EQW - 10) {
    if (x >= EQX + EQW / 2 && exists(ABASE "/raop")) openOut(); else openBluetooth();
    return false;
  }
  if (y >= EQP && y < EQP + 32) {
    UInt16 i = (x - EQX - 4) / (pw + 4), k;
    if (i < 4) { eqPreset = i; for (k = 0; k < 3; k++) eqVal[k] = kEqBands[i][k]; eqSave(); }
  } else if (y >= EQC && y < EQC + 7 * cell) {
    UInt16 k = (x - EQX) / cw;
    if (k < 3) { eqVal[k] = 6 - 2 * (Int16)((y - EQC) / cell); eqPreset = -1; eqSave(); }
  }
  return true;
}

static void drawSync(Coord y) {
  char acct[80], name[40], *p, host[48], s[64], t[128], when[24];
  Boolean on;
  firstLine(LBASE "/sync", s, sizeof(s)); on = !StrCompare(s, "on");
  y += 10;
  kToggleRow(B_BIG, "Sync with Nextcloud", NULL, y, on);
  y += 56;
  wrapText("The same subscriptions on every device, and every device continues where you stopped (GPodderSync on your Nextcloud, as AntennaPod uses it).", 12, y, W - 24);
  y += 92;
  firstLine(LBASE "/acct", acct, sizeof(acct));
  if (acct[0]) { p = acct; copyField(&p, name, sizeof(name), '|'); copyField(&p, host, sizeof(host), '|'); StrPrintF(t, "Account: %s (%s)", name, host); }
  else StrCopy(t, on ? "Account: none yet." : "Account: chosen in Accounts.");
  FntSetFont(boldFont); WinDrawTruncChars(t, StrLen(t), 12, y, W - 24);
  y += 28;
  if (!acct[0]) { wrapText("In Accounts, add your Nextcloud with an app password and switch on Podcasts.", 12, y, W - 24); y += 48; }
  firstLine(LBASE "/synced", s, sizeof(s));
  if (s[0]) { p = s; hmText(numField(&p), when); StrPrintF(t, "Last sync %s \x95 %s", when, p); }
  else StrCopy(t, "Not synced yet.");
  kText(t, 12, y, stdFont, false);
  y += 26;
  if (!StrNCompare(lStatus, "error", 5) || !StrNCompare(lStatus, "setup", 5) || !StrNCompare(lStatus, "busy", 4)) wrapText(busyOr(lStatus, ""), 12, y, W - 24);
  pages = 1; barH = on ? KBAR : 0; bottom(on ? "Sync now" : NULL, NULL);
}

static void drawPod(Coord y) {
  KButton *k;
  UInt16 i;
  char t[80];
  nC = 0;   // the trail: Subscriptions, then where you are
  if (psub != P_LIST) crumb("Subscriptions", 0);
  if (psub == P_ADD || psub == P_FOUND) crumb("Add podcast", 0);
  if (psub == P_PLAYER || psub == P_SYNC) {
    crumb(psub == P_PLAYER ? "Playing" : "Sync", 0);
    y = crumbLine(y, false);
    if (psub == P_PLAYER) drawPlayer(y); else drawSync(y);
    return;
  }
  if (psub == P_ADD) {
    barH = 0; pages = 1;
    y = crumbLine(y, false);
    k = kAdd(B_BIG, "Add by RSS address\x85", 6, y + 6, W - 12, 40); k->inv = true; kDrawButton(k, boldFont);
    { Coord by = y + 56;
      if (exists(LBASE "/cansearch")) { k = kAdd(B_CHIP, "Search the gpodder.net directory\x85", 6, by, W - 12, 40); kDrawButton(k, boldFont); by += 50; }
      k = kAdd(B_CHIP + 1, "Find audiobooks (LibriVox)\x85", 6, by, W - 12, 40); kDrawButton(k, boldFont);   // public domain, a chapter is an episode
      wrapText("Most podcasts show their RSS address on their web page (\"RSS\", \"Feed\" or \"Subscribe\"). Type it in full, with https://. LibriVox books are free recordings of public domain texts; each chapter is an episode and the place you stop is kept.", 12, by + 56, W - 24); }
    statusLine(shownStatus());
    return;
  }
  if (psub == P_LIST) { k = kAdd(B_BIG, "Add podcast\x85", 6, y, W - 12, 38); kDrawButton(k, boldFont); y += 46; }
  if (psub == P_LIST) StrPrintF(t, "Subscriptions \x95 %u", nrows);
  else if (psub == P_EPS) StrCopy(t, podTitle);
  else StrCopy(t, "Found");
  crumb(t, 0);
  fitRows(y + CRUMBH + 24, psub != P_FOUND);
  y = crumbLine(y, false);
  if (!nrows) emptyNote(y, busyOr(lStatus, psub == P_LIST ? "No podcasts yet: Add podcast\x85 with its RSS address." : psub == P_FOUND ? "Nothing found." : "No episodes."));
  if (psub == P_LIST) for (i = 0; i < nrows; i++) {
    Row *r = &rows[i];
    if (r->a) StrPrintF(r->info, "%lu new \x95 %lu episodes", r->a, r->c);
    else if (!r->b && r->c) StrPrintF(r->info, "all played \x95 %lu episodes", r->c);
    else StrPrintF(r->info, "%lu unplayed \x95 %lu episodes", r->b, r->c);
  }
  drawRows(y, psub != P_LIST);
  for (i = page * perPg; i < nrows && i < (page + 1) * perPg; i++) {
    Coord ry = y + (i - page * perPg) * rowH;
    if (psub == P_EPS) checkBox(W - 40, ry + 12, rows[i].flag);
    if (psub == P_FOUND) plusBox(W - 40, ry + 12);
  }
  statusLine(shownStatus());
  if (psub == P_LIST) bottom("Refresh", "Sync\x85");
  else bottom(psub == P_EPS ? "All played" : NULL, NULL);
}

// the pictures on the TV (the screen page, or a television that shows Palm OS): PALM/Audio/visuals holds the style,
// 1 bars, 2 scope, 3 waterfall; no file: none. A tap on the popup's line steps through them.
static const char *tvName[4] = { "TV pictures: off", "TV: bars", "TV: scope", "TV: waterfall" };
static UInt8 tvStyle(void) {
  FileRef f;
  UInt32 got = 0;
  char c = 0;
  if (VFSFileOpen(vol, ABASE "/visuals", vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, 1, &c, &got);
  VFSFileClose(f);
  return got == 1 && c >= '1' && c <= '3' ? (UInt8)(c - '0') : 0;
}
static void tvNext(void) {
  char c = (char)('0' + (tvStyle() + 1) % 4);
  VFSFileDelete(vol, ABASE "/visuals");
  if (c != '0') kWriteFile(ABASE, ABASE "/visuals", &c, 1);
}
static void drawPopup(void) {   // the lists of the library and its music folders, then the sound line and the TV line
  UInt8 i, tv = tvStyle();
  UInt8 n = view == V_LIB ? L_N + 1 : 0;   // the lists of the library, Music folders; the views are tabs
  Coord w = 210, x = W - w - 6, y = KTITLE, h = (H - KTITLE - 8) / (n + 2), tall, sy;
  char dev[48];
  if (h > KT_ROW) h = KT_ROW;
  tall = n * h + (n ? 3 : 0) + 2 * h;
  btDev(dev);
  kListFrame(x, y, w, tall);
  for (i = 0; i < n; i++)   // B_ITEM + L_N is B_FOLDERS
    kListRow((UInt16)(B_ITEM + i), i < L_N ? libName[i] : "Music folders\x85", x, y + i * h, w, h, i < L_N ? i == lib && !fmode : fmode != 0);
  if (n) kFill(x, y + n * h, w, 3, true);
  sy = y + n * h + (n ? 3 : 0);
  kAdd(B_SOUND, "", x, sy, w, h);   // the sound window
  { Coord sx = x + 14 + kTextW("Sound\x85", boldFont) + 6;
    kText("Sound\x85", x + 14, sy + (h - 20) / 2, boldFont, false);
    { char air[48]; airName(air);
      FntSetFont(stdFont); fit(air[0] ? air : dev[0] ? dev : "no speaker", sx, sy + (h - 20) / 2, x + w - 8 - sx); } }
  kListRow(B_TV, tvName[tv], x, sy + h, w, h, tv != 0);   // stays open: a tap again for the next one
}

#include "homeview.h"   // At home: the radios and speakers
// the tab is there when smarthome.sh says a system is set up
static Boolean atHome(void) { return exists("/PALM/SmartHome/available") || view == V_HOME; }

static void draw(void) {
  Coord y;
  kScreen();
  kFill(0, 0, W, H, false);
  kClear();
  pbY = -1; plY = -1; hpY = -1; barH = KBAR; barEq = false;
  if (!playerShown()) vis = false;   // left the player: the next one opens with its controls
  if (!picShown()) lightBack();   // a pulse of the front light (visuals.h) ends with the picture
  kTitle("Listen", NULL);
  { const char *lab = view == V_LIB ? (fmode ? "Folders" : libName[lib]) : "Sound";
    kViewButton(B_TRIGGER, lab); }
  y = KTITLE + 6;
  if (picShown()) drawPic();   // the picture: no tabs, no trail (Controls, or the line of what plays, go back)
  else {
  { UInt8 i, n = atHome() ? V_N : V_HOME; Coord x = 4, rest = W - 4, w;   // the views, as tabs, each as wide as its word needs
    for (i = 0; i < n; i++) rest -= kTextW(viewName[i], stdFont) + 4;
    for (i = 0; i < n; i++) {
      KButton *k;
      w = kTextW(viewName[i], stdFont) + rest / (n - i);
      rest -= rest / (n - i);
      k = kAdd((UInt16)(B_TAB + i), viewName[i], x, y, w, 34);
      k->on = i == view; kDrawButton(k, stdFont);
      x += w + 4;
    }
    y += 42; mOff = 42; }
  perPg = 1;
  if (view == V_SPK) mDrawAll();
  else if (view == V_HOME) hDraw(y);
  else {
    if (view == V_LIB) drawLib(y);
    else if (view == V_RADIO) drawRadio(y);
    else drawPod(y);
    if (!playerShown()) drawMini(false);
  }
  }
  if (popup) { kClear(); drawPopup(); }   // only the list can be hit while it is open
  if (eqOpen) { kClear(); drawEq(); }     // the sound window: its taps are found by place (eqTap)
  if (outOpen) { kClear(); drawOut(); }
  drawnAt = TimGetSeconds();
}
// only the line of what plays and the status line changed: those two, not the page
static void drawChrome(void) {
  if (remoteView()) return;
  if (picShown()) { drawMini(true); return; }   // under the picture: only the line of what plays
  if (playerShown()) {
    if (plY >= 0) { kFill(plX, plY, W - plX - 12, 24, false); playerLine(); }
    if (hpY >= 0) { kFill(W - 12 - 22, hpY, 22, 18, false); heart(W - 12 - 22, hpY, nFav); }
    return;
  }
  drawMini(true);
  if (savingShown()) { kFill(0, statusY(), W, 22, false); savingLine(); }
  if ((view == V_LIB && !libPlay) || (view == V_POD && psub == P_SYNC)) return;   // these have no status line
  kFill(0, statusY(), W, 22, false);
  statusLine(shownStatus());
}

// ------------------------------------------------------------------ taps
static void openView(UInt8 v) {
  view = v; page = 0; pgDepth = 0; popup = false; libPlay = false; radPlay = false; pend = false; fmode = 0; party = false;
  if (v == V_SPK) { mActive(true); mLoad(); } else mActive(false);
  hActive(v == V_HOME); hOpen[0] = 0;
  if (v == V_LIB) areq(libReq[lib]);
  if (v == V_POD && (psub == P_EPS || psub == P_FOUND)) psub = P_LIST;
  if (v == V_RADIO && psub > 1) psub = 0;   // a Podcasts page (Sync, the player) is not the radio search
  loadAll();
}
static void askFolder(const char *p, Boolean pre) {   // a folder was asked for: Loading… with its trail until the list is that folder
  pend = true; pendPre = pre; StrNCopy(pendPath, p, sizeof(pendPath) - 1); pendPath[sizeof(pendPath) - 1] = 0;
  StrCopy(pendStat, aStatus); pendAt = TimGetSeconds();
}
static Boolean listReady(void) {   // the list on file is the one asked for (audio.sh answered): its source, the folder
  char *b = readAll(ABASE "/list"), *q, lp[256], want[16];
  Boolean ok;
  if (!b) return false;
  StrPrintF(want, "#src %s\n", curSrc());
  ok = !StrNCompare(b, want, StrLen(want));
  if (ok && pend) { lp[0] = 0; if ((q = StrStr(b, "\n#path ")) != NULL) { q += 7; copyField(&q, lp, sizeof(lp), '\n'); } ok = samePath(lp); }
  MemPtrFree(b);
  return ok;
}
// what was asked of audio.sh often comes within a moment (it looks every second): wait a little for it, so the page is
// drawn once with the answer and not first with "Loading…" and then again
static void awaitList(void) { UInt16 t; for (t = 0; t < 7 && !listReady(); t++) SysTaskDelay(SysTicksPerSecond() / 10); }
// Nextcloud's music folders (as audio.sh keeps them in PALM/Audio/folders): the list of them, Add folder… chooses one
// in your Files (pick, pick <i>, up, use), Remove stops using one (rmfolder <i>), Done goes back to Nextcloud's list
static void openFolders(void) {
  if (view == V_SPK) mActive(false);
  if (view == V_HOME) hActive(false);
  view = V_LIB; lib = L_NC; fmode = 1; page = 0; pgDepth = 0; libPlay = false; pend = false; nrows = 0;
  areq("folders"); awaitList();
}
static void closeFolders(void) { fmode = 0; page = 0; pgDepth = 0; pend = false; nrows = 0; areq("open nc"); awaitList(); }
static Int16 rowAt(Coord x, Coord y) {   // the row under a tap, -1: none
  UInt16 i;
  if (playerShown() || (view == V_POD && (psub == P_ADD || psub == P_SYNC))) return -1;
  if (y < listTop || y >= listTop + (Coord)perPg * rowH || y >= miniY()) return -1;
  i = page * perPg + (UInt16)((y - listTop) / rowH);
  (void)x;
  return i < nrows ? (Int16)i : -1;
}
static void tapRow(UInt16 i, Boolean rightEnd, Coord x) {
  char line[96];
  Row *r = &rows[i];
  if (view == V_LIB) {
    Boolean folder = r->t == 'd';
    Coord rmX = W - 12 - rmW() - 8, saveX = W - 12 - SAVEW - KGAP / 2, playX = lib == L_NC ? saveX - PLAYW - KGAP : rmX - PLAYW - KGAP / 2;
    (void)rightEnd;
    if (fmode == 1) {   // a music folder: Remove stops using it (nothing is deleted)
      if (x >= rmX && kCustomAlert(FolderAlert, r->name, NULL, NULL) == 0) { StrPrintF(line, "rmfolder %u", i); areq(line); }
      return;
    }
    if (fmode) {   // choosing a music folder: into the folder tapped
      char p[256];
      if (!folder) return;
      StrNCopy(p, path, 190); p[190] = 0; if (p[0]) StrCat(p, "/"); StrCat(p, r->name);
      StrPrintF(line, "pick %u", i); areq(line);
      if (pgDepth < 12) pgStack[pgDepth++] = page;
      page = 0; askFolder(p, StrLen(r->name) >= sizeof(r->name) - 1);
      return;
    }
    if (folder && (lib == L_NC || lib == L_LOCAL)) {   // a folder: in it (the row), or play it all (its Play: also in it)
      Coord endX = lib == L_LOCAL ? rmX : saveX;   // Remove (Offline) or Save (Nextcloud) from here on
      Boolean play = x >= playX && x < endX;
      if (play || x < endX) {
        char p[256];
        if (lib == L_NC && !path[0]) StrCopy(p, r->name);   // the list of chosen folders: their paths
        else { StrNCopy(p, path, 190); p[190] = 0; if (p[0]) StrCat(p, "/"); StrCat(p, r->name); }
        StrPrintF(line, "%s %s %u", play ? "playdir" : "open", libSrc[lib], i); areq(line);
        if (pgDepth < 12) pgStack[pgDepth++] = page;
        page = 0; askFolder(p, StrLen(r->name) >= sizeof(r->name) - 1);
        if (play) { libPlay = true; StrCopy(nTitle, r->name); nArtist[0] = 0; StrCopy(nState, "play"); nElapsed = 0; }
        return;
      }
    }
    if (lib == L_NC && x >= saveX) {
      if (!r->flag) { StrPrintF(line, "save %u", i); areq(line); }
      else if (kCustomAlert(UnsaveAlert, r->name, NULL, NULL) == 0) { StrPrintF(line, "unsave %u", i); areq(line); }
      return;
    }
    if (lib == L_FAV && x >= rmX) { StrPrintF(line, "unfav %u", i); areq(line); return; }
    if (lib == L_LOCAL && x >= rmX) {   // the copy off the Kindle (it stays in Nextcloud)
      if (kCustomAlert(UnsaveAlert, r->name, NULL, NULL) == 0) { StrPrintF(line, "unsave %u", i); areq(line); }
      return;
    }
    // a song (or a playlist): it plays, the rest of the folder after it, and the player opens (as an episode does)
    StrPrintF(line, "play %u", i); areq(line);
    libPlay = true; StrCopy(nTitle, r->name); StrCopy(nState, "play"); nElapsed = 0;
    { const char *s = path + StrLen(path); while (s > path && s[-1] != '/') s--; StrNCopy(nArtist, s, sizeof(nArtist) - 1); nArtist[sizeof(nArtist) - 1] = 0; }
  } else if (view == V_RADIO) {
    if (rightEnd && psub) {   // keep it in your stations (the line as it is: url|name|info|uuid)
      char *f = readAll(LBASE "/found"), *p, *e;
      UInt16 k = 0;
      if (!f) return;
      for (p = f; *p && k < i; p++) if (*p == '\n') k++;
      if (*p) { e = StrChr(p, '\n'); if (e) *e = 0; append(ABASE, ABASE "/stations", p); StrPrintF(line, "Kept %s in your stations.", r->name); kCustomAlert(InfoAlert, line, NULL, NULL); }
      MemPtrFree(f);
    } else if (rightEnd) {   // out of your stations
      if (kCustomAlert(RemoveAlert, r->name, NULL, NULL) == 0) {
        char *f = readAll(ABASE "/stations"), *out, *p;
        UInt32 k = 0;
        UInt16 n = 0;
        if (!f) return;
        if ((out = MemPtrNew(StrLen(f) + 2)) != NULL) {
          for (p = f; *p; n++) {
            char *e = StrChr(p, '\n');
            UInt32 len = e ? (UInt32)(e - p + 1) : StrLen(p);
            if (n != i) { MemMove(out + k, p, len); k += len; if (!e) out[k++] = '\n'; }
            p += len;
          }
          kWriteFile(ABASE, ABASE "/stations", out, k);
          MemPtrFree(out);
        }
        MemPtrFree(f);
      }
    } else { StrPrintF(line, "rplay %s %u", psub ? "found" : "fav", i); lreq(line); StrCopy(nState, "play"); StrCopy(nTitle, r->name); StrCopy(nArtist, "Radio"); nElapsed = 0; nDur = 0; radPlay = true; }
  } else if (view == V_POD) {
    if (psub == P_LIST) { StrCopy(curPod, r->id); StrCopy(podTitle, r->name); StrPrintF(line, "open %s", r->id); lreq(line); psub = P_EPS; page = 0; nrows = 0; }
    else if (psub == P_EPS && rightEnd) { StrPrintF(line, "%s %s %u", r->flag ? "unplayed" : "played", curPod, i); lreq(line); r->flag = !r->flag; }
    else if (psub == P_EPS) { StrPrintF(line, "play %s %u", curPod, i); lreq(line); StrCopy(lastPod, curPod); lastEp = i; psub = P_PLAYER; StrCopy(nTitle, r->name); StrNCopy(nArtist, podTitle, sizeof(nArtist) - 1); nArtist[sizeof(nArtist) - 1] = 0; StrCopy(nState, "play"); nElapsed = r->flag ? 0 : r->b; }
    else if (psub == P_FOUND && rightEnd) { StrPrintF(line, "sub %u", i); lreq(line); StrCopy(lStatus, "busy subscribing"); }
  }
}
static void tap(Coord x, Coord y) {
  KButton *b = kHit(x, y);
  char line[300], words[256], was[8 + 64];
  StrCopy(was, nState); StrCopy(was + 8, nTitle);
  if (outOpen) {
    if ((outOpen = outTap(x, y)) != false) return;
    loadAll(); draw();
    return;
  }
  if (eqOpen) {   // the sound window lies over the page: a tap in it changes it (only it is drawn again), outside or Done closes it
    if ((eqOpen = eqTap(x, y)) != false) { drawEq(); return; }
    loadAll(); draw();
    return;
  }
  if (popup) {
    popup = false;
    if (b && b->id == B_TV) { tvNext(); popup = true; kClear(); drawPopup(); return; }   // the popup stays: tap again for the next
    if (b && b->id >= B_ITEM && b->id < B_ITEM + L_N && view == V_LIB) { lib = (UInt8)(b->id - B_ITEM); party = false; fmode = 0; page = 0; pgDepth = 0; libPlay = false; pend = false; areq(libReq[lib]); nrows = 0; awaitList(); }
    else if (b && b->id == B_FOLDERS && view == V_LIB) openFolders();
    else if (b && b->id == B_SOUND) { eqLoad(); eqOpen = true; }   // the sound window (where the sound goes is in it)
    loadAll(); draw();
    return;
  }
  if (remoteView() && !(b && (b->id == B_TRIGGER || (b->id >= B_TAB && b->id < B_TAB + V_N)))) {
    if (view == V_SPK) mTap(x, y);
    else if (hTap(b)) draw();
    return;
  }
  if (!b) {
    Int16 i = rowAt(x, y);
    if (i < 0) return;
    tapRow((UInt16)i, x >= W - 64, x);
  } else switch (b->id) {
    case B_TRIGGER: popup = true; draw(); return;   // the whole page: the press ring goes with it
    case B_TAB: case B_TAB + 1: case B_TAB + 2: case B_TAB + 3: case B_TAB + 4: if (b->id - B_TAB != view) openView((UInt8)(b->id - B_TAB)); break;
    case B_BTSET: openBluetooth(); return;
    case B_PREV: if (page) page--; break;
    case B_NEXT: if (page + 1 < pages) page++; break;
    case B_PLAY: case B_PP:
      if (b->id == B_PP && !StrCompare(nState, "stop") && view == V_POD && psub == P_PLAYER) {   // play again what was last played
        if (lastPod[0]) { lreq("again"); StrCopy(nState, "play"); }
        else areq("resume");
        break;
      }
      if (exists(LBASE "/playing") && !exists(LBASE "/canresume")) { lreq("stop"); StrCopy(nState, "stop"); }
      else { areq(!StrCompare(nState, "play") ? "pause" : "resume"); StrCopy(nState, !StrCompare(nState, "play") ? "pause" : "play"); }
      break;
    case B_MINI:
      if (picShown()) vis = false;   // under the picture: back to the player
      else if (exists(LBASE "/playing")) { view = V_POD; psub = P_PLAYER; }
      else if (view == V_LIB) libPlay = true;
      else if (view == V_RADIO) radPlay = true;
      break;
    case B_EQ: eqLoad(); eqOpen = true; kClear(); drawEq(); return;   // over the player, which stays as it is
    case B_HEART: {   // what plays into the favorites or out: audio.sh writes "fav: 1" in its now; until then it is hoped
      UInt8 ch;
      areq("fav"); nFav = !nFav;
      hoped = true; hopeNow = hashOf(ABASE "/now", 0); hopeAt = TimGetSeconds();
      if ((ch = loadAll()) == 2) draw(); else if (ch == 1) drawChrome();   // only the heart (and what else changed on its own)
      return; }
    case B_VIS: vis = true; vShown[0] = 0; break;
    case B_PIC: picNext(); return;
    case B_SKIPB: if (!StrCompare(b->label, "Previous")) areq("prev"); else lreq("skip -30"); break;
    case B_SKIPF: if (!StrCompare(b->label, "Next")) areq("next"); else lreq("skip +30"); break;
    case B_CPLAY:   // the Play of the trail: all of this folder (and the folders in it), or all favorites; then the player
      areq(lib == L_FAV ? "play 0" : "playall");
      libPlay = true; StrCopy(nState, "play"); nElapsed = 0;
      if (lib == L_FAV) StrCopy(nTitle, rows[0].name); else { StrCopy(nTitle, cLab[nC - 1]); nArtist[0] = 0; }
      break;
    case B_BIG:
      if (view == V_RADIO) {
        char q[72], *p = q, field[12];
        firstLine(LBASE "/found.q", q, sizeof(q)); copyField(&p, field, sizeof(field), '|');
        if (askText("Find a station:", "Search", p, words, 60)) {
          StrPrintF(line, "find %s %s", psub && field[0] ? field : "name", words); lreq(line);
          psub = 1; page = 0; nrows = 0; StrCopy(lStatus, "busy looking");
        }
      } else if (view == V_POD && psub == P_LIST) { psub = P_ADD; }
      else if (view == V_POD && psub == P_ADD) {
        if (askText("RSS address of the podcast:", "Add", "https://", words, sizeof(words))) {
          if (StrCompare(words, "https://") && StrCompare(words, "http://")) { StrPrintF(line, "add %s", words); lreq(line); psub = P_LIST; StrCopy(lStatus, "busy reading the feed"); } }
      } else if (view == V_POD && psub == P_SYNC) {
        char s[8];
        firstLine(LBASE "/sync", s, sizeof(s));
        if (!StrCompare(s, "on")) kWriteFile(LBASE, LBASE "/sync", "off\n", 4);
        else { kWriteFile(LBASE, LBASE "/sync", "on\n", 3); lreq("sync"); StrCopy(lStatus, "busy syncing"); }
      }
      break;
    case B_A1:
      if (view == V_LIB && party) { areq("party off"); party = false; }
      else if (view == V_LIB && !fmode && !libPlay) { areq("party on"); party = true; partySeen = 0; }
      else if (view == V_LIB && fmode == 1) { fmode = 2; page = 0; pgDepth = 0; nrows = 0; areq("pick"); askFolder("", false); }   // Add folder…
      else if (view == V_LIB && fmode) { if (path[0]) { fmode = 1; page = 0; pgDepth = 0; pend = false; nrows = 0; areq("use"); awaitList(); } }   // Use this folder
      else if ((view == V_LIB && libPlay) || (view == V_RADIO && radPlay)) { areq("stop"); StrCopy(nState, "stop"); }
      else if (view == V_POD && psub == P_LIST) { lreq("refresh"); StrCopy(lStatus, "busy refreshing"); }
      else if (view == V_POD && psub == P_EPS) { StrPrintF(line, "allplayed %s", curPod); lreq(line); }
      else if (view == V_POD && psub == P_PLAYER) { lreq("stop"); StrCopy(nState, "stop"); }
      else if (view == V_POD && psub == P_SYNC) { lreq("sync"); StrCopy(lStatus, "busy syncing"); }
      break;
    case B_A2:
      if (view == V_LIB && fmode == 1) closeFolders();   // Done
      else if (view == V_LIB && fmode) { fmode = 1; page = 0; pgDepth = 0; pend = false; nrows = 0; areq("folders"); awaitList(); }   // Cancel
      else if (view == V_POD && psub == P_LIST) psub = P_SYNC;
      else if (picShown()) vis = false;   // Controls
      else if (playerShown() && view != V_POD) { vis = true; vShown[0] = 0; }   // Picture
      break;
    default:
      if (b->id >= B_CHIP && b->id < B_CHIP + 4) {
        UInt16 c = b->id - B_CHIP;
        if (view == V_LIB) { lib = (UInt8)c; page = 0; pgDepth = 0; areq(libReq[lib]); nrows = 0; }
        else if (view == V_RADIO) {   // the same words, another field
          static const char *key[4] = { "name", "country", "language", "tag" };
          char q[72], *p = q, field[12];
          firstLine(LBASE "/found.q", q, sizeof(q)); copyField(&p, field, sizeof(field), '|');
          if (*p) { StrPrintF(line, "find %s %s", key[c], p); lreq(line); page = 0; nrows = 0; StrCopy(lStatus, "busy looking"); }
        } else if (view == V_POD && psub == P_ADD) {
          if (askText(c == 1 ? "Title or author:" : "Words to look for:", "Search", NULL, words, 60)) { StrPrintF(line, "%s %s", c == 1 ? "books" : "search", words); lreq(line); psub = P_FOUND; page = 0; nrows = 0; StrCopy(lStatus, "busy looking"); }
        }
      } else if (b->id >= B_SLEEP && b->id < B_SLEEP + 4) {
        static const char *m[4] = { "sleep off", "sleep 15", "sleep 30", "sleep 60" };
        lreq(m[b->id - B_SLEEP]);
      } else if (b->id >= B_CRUMB && b->id < B_CRUMB + MAXC) {   // a place of the trail: up to there
        UInt16 k = b->id - B_CRUMB;
        if (view == V_LIB && party) party = false;
        else if (view == V_LIB && cEnd[k] == C_NC) closeFolders();   // from the music folders: back to Nextcloud
        else if (view == V_LIB && cEnd[k] == C_FOLDERS) { if (fmode == 2) { fmode = 1; page = 0; pgDepth = 0; pend = false; nrows = 0; areq("folders"); awaitList(); } }
        else if (view == V_LIB) {
          UInt16 ups = nC - 1 - k - (libPlay ? 1 : 0), u;
          if (libPlay && ups == 0) { libPlay = false; break; }   // the folder under the player: no request
          libPlay = false;
          for (u = 0; u < ups; u++) { areq("up"); page = pgDepth ? pgStack[--pgDepth] : 0; }
          { char p[256]; UInt16 e = cEnd[k] < sizeof(p) - 1 ? cEnd[k] : sizeof(p) - 1; MemMove(p, path, e); p[e] = 0; askFolder(p, false); }
        } else if (view == V_RADIO) {   // from the player: back to the list it came from; else to your stations
          if (radPlay && k + 2 == nC) radPlay = false;
          else { radPlay = false; psub = 0; page = 0; }
        }
        else if (view == V_POD) { psub = k == 1 ? P_ADD : P_LIST; page = 0; }
      }
  }
  if (StrCompare(was, nState) || StrCompare(was + 8, nTitle)) { hoped = true; hopeNow = hashOf(ABASE "/now", 0); hopeAt = TimGetSeconds(); }
  if (pend && view == V_LIB) awaitList();
  loadAll();
  draw();
}

UInt32 PilotMain(UInt16 cmd, MemPtr cmdPBP, UInt16 launchFlags) {
  EventType e;
  UInt16 prev, size;
  UInt32 it = vfsIteratorStart;
  UInt8 saved[3];
  if (cmd != sysAppLaunchCmdNormalLaunch) return 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone) return 0;
  size = sizeof(saved);
  if (PrefGetAppPreferences('Klis', 0, saved, &size, false) != noPreferenceFound && size == sizeof(saved) && saved[0] < V_N && saved[1] < L_N) {
    view = saved[0]; lib = saved[1]; psub = saved[2] == P_SYNC ? P_SYNC : P_LIST;
  } else { view = V_RADIO; lib = L_NC; psub = P_LIST; }
  { char lp[16]; UInt16 n = sizeof(lp);
    if (PrefGetAppPreferences('Klis', 1, lp, &n, false) != noPreferenceFound && n == sizeof(lp)) {
      lp[12] = 0; StrCopy(lastPod, lp); lastEp = (UInt16)((UInt8)lp[13] | ((UInt8)lp[14] << 8)); } }
  { UInt8 v[2]; UInt16 n = sizeof(v);
    if (PrefGetAppPreferences('Klis', 2, v, &n, false) != noPreferenceFound && n == sizeof(v) && v[0] < VS_N) { vStyle = v[0]; vPulse = v[1] != 0; }
    else if ((n = sizeof(v)) != 0 && PrefGetAppPreferences('Kmpd', 1, v, &n, false) != noPreferenceFound && n == sizeof(v) && v[0] < VS_N) { vStyle = v[0]; vPulse = v[1] != 0; } }
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, LBASE); VFSDirCreate(vol, ABASE);
  VFSFileCreate(vol, ABASE "/active");   // audio.sh looks at Bluetooth more often while an app shows it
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
    if (e.eType == frmOpenEvent) { openView(view); draw(); continue; }
    if (e.eType == winDisplayChangedEvent) {   // a new size (the keyboard, turning); the same size again: nothing to do
      Coord w, h;
      WinGetDisplayExtent(&w, &h);
      if (w != W || h != H) draw();
      continue;
    }
    if (e.eType == frmUpdateEvent) { draw(); continue; }
    if (e.eType == nilEvent) {
      if (outOpen) { if (hashOf(ABASE "/speakers", 0) != outSeen) draw(); continue; }
      if (kMenuOpen() || popup || eqOpen) continue;   // nothing is drawn over an open menu, the popup or the sound window
      if (view == V_HOME) { if (hStale()) draw(); continue; }
      if (view == V_SPK) { if (mLoad()) draw(); else if (!showQueue && progY >= 0 && !StrCompare(state, "play") && TimGetSeconds() - progAt >= 15) drawProgress(); }
      else {
        UInt8 ch = loadAll();
        Boolean pic = picShown();
        if (party && view == V_LIB) {   // the code appears once games.sh answers
          UInt32 h = hashOf("/PALM/Games/state", 0);
          if (h != partySeen) { partySeen = h; draw(); }
          else if (ch) drawMini(true);   // only the line of what plays
          continue;
        }
        if (ch == 2) draw();
        else if (ch == 1) drawChrome();
        else if (!StrCompare(nState, "play") && playerShown() && !pic && TimGetSeconds() - drawnAt >= 10) {
          char title[64];
          if (!exists(LBASE "/playing") || (podPlaying(NULL, NULL, NULL, title) && !StrCompare(title, nTitle))) drawPlayerBar(nElapsed);   // only the bar and the times
        } else if (!StrCompare(nState, "play") && (!playerShown() || pic) && nTitle[0] && TimGetSeconds() - drawnAt >= 15) {
          Coord y = miniY();   // only the time in the line of what plays
          kFill(12, y + 27, miniW(), 22, false); miniTime(y); drawnAt = TimGetSeconds();
        } else if (pic) visTick();   // the part of the picture that moves, now and then
      }
      continue;
    }
    if (e.eType == penDownEvent) { tap(e.screenX, e.screenY); continue; }
    if (SysHandleEvent(&e)) continue;
    if (kMenu(&e)) continue;
    if (e.eType == menuEvent) {
      switch (e.data.menu.itemID) {
        case aboutCmd: kAlert(AboutAlert); break;
        case stopCmd: if (exists(LBASE "/playing")) lreq("stop"); else areq("stop"); break;
        case refreshCmd: lreq("refresh"); StrCopy(lStatus, "busy refreshing"); break;
        case syncCmd: view = V_POD; psub = P_SYNC; break;
        case speakersCmd: kAlert(SetupAlert); break;
        case syncMusicCmd: areq("sync"); break;
        case foldersCmd: openFolders(); break;
        case soundCmd: eqLoad(); eqOpen = true; break;
        case pulseOnCmd: vPulse = 1; break;
        case pulseOffCmd: vPulse = 0; lightBack(); break;
        case unsubCmd:
          if (view == V_POD && psub == P_EPS) {
            char line[40];
            if (kCustomAlert(UnsubAlert, podTitle, NULL, NULL) == 0) { StrPrintF(line, "unsub %s", curPod); lreq(line); psub = P_LIST; page = 0; }
          } else kCustomAlert(InfoAlert, "Open a podcast first, then Unsubscribe.", NULL, NULL);
          break;
      }
      loadAll(); draw();
      continue;
    }
    FrmDispatchEvent(&e);
  }
  saved[0] = view; saved[1] = lib; saved[2] = psub;
  PrefSetAppPreferences('Klis', 0, 1, saved, sizeof(saved), false);
  { char lp[16]; MemSet(lp, sizeof(lp), 0); StrCopy(lp, lastPod); lp[13] = (char)(lastEp & 0xff); lp[14] = (char)(lastEp >> 8);
    PrefSetAppPreferences('Klis', 1, 1, lp, sizeof(lp), false); }
  { UInt8 v[2]; v[0] = vStyle; v[1] = vPulse; PrefSetAppPreferences('Klis', 2, 1, v, sizeof(v), false); }
  lightBack();
  VFSFileDelete(vol, ABASE "/active");
  mActive(false);
  hActive(false);
  FrmCloseAllForms();
  WinSetCoordinateSystem(prev);
  return 0;
}
