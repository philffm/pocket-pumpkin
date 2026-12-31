// homeview.h: Listen's "At home" tab: the radios and speakers of the smart home layer (smarthome.h). Included by
// listen.c after its drawing helpers. Ids from 600.
#define HMAX 12
#define H_ROW 600
#define H_PWR 620
#define H_LIST 640
#define H_VDN 641
#define H_VUP 642
#define H_MUTE 643
#define H_PREV 644
#define H_NEXT 645
#define H_MODE 650   // + k
#define H_PRE 660    // + k

typedef struct { char what[8], key[8], label[40], flag[48]; } HLine;
static ShDevice hDev[HMAX];
static UInt16 hN, hPage;
static char hOpen[56];          // the speaker shown on its own, "" for the list
static HLine hLine[40];         // its modes and stations
static UInt16 hFirst;           // the first station shown
static Coord hVolY;
static UInt32 hTapped;          // a command was sent: the page is drawn again soon, answered or not
static void hVolume(const ShDevice *d) {
  char t[48];
  StrPrintF(t, "Volume %s / %s", d->value, d->max[0] ? d->max : "100");
  kFill(70, hVolY, W - 230, 40, false);
  kText(t, 76, hVolY + 11, boldFont, false);
}
static Boolean hStale(void) {   // the helper wrote something new, or a tap had no answer
  if (!shChanged() && !(hTapped && TimGetSeconds() - hTapped >= 6)) return false;
  hTapped = 0;
  return true;
}
static UInt16 hNL;
static char hNow[64], hText[64];
static Boolean hMuted;

static void hReadDetail(const ShDevice *d) {
  char *s = shRead(SH_DIR "/detail"), *p, src[12], id[56];
  HLine l;
  hNL = 0; hNow[0] = hText[0] = 0; hMuted = false;
  if (!s) return;
  for (p = s; *p; ) {
    p = shField(p, src, sizeof(src)); p = shField(p, id, sizeof(id)); p = shField(p, l.what, sizeof(l.what));
    p = shField(p, l.key, sizeof(l.key)); p = shField(p, l.label, sizeof(l.label)); p = shField(p, l.flag, sizeof(l.flag));
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (StrCompare(src, d->source) || StrCompare(id, d->id)) continue;
    if (!StrCompare(l.what, "now")) { StrCopy(hNow, l.label); StrNCopy(hText, l.flag, sizeof(hText) - 1); hText[sizeof(hText) - 1] = 0; }
    else if (!StrCompare(l.what, "mute")) hMuted = l.flag[0] == '1';
    else if (hNL < 40) hLine[hNL++] = l;
  }
  MemPtrFree(s);
}
static void hActive(Boolean on) { if (on || shVol == vol) shOpen(vol, on); if (on) hPage = 0; }
static void hLoad(void) {
  UInt16 i, n = 0;
  hN = shDevices(hDev, HMAX);
  for (i = 0; i < hN; i++) if (!StrCompare(hDev[i].kind, "speaker")) hDev[n++] = hDev[i];   // lights and the like are Home Control's
  hN = n;
}
static ShDevice *hChosen(void) {
  UInt16 i;
  for (i = 0; i < hN; i++) if (!StrCompare(hDev[i].id, hOpen)) return &hDev[i];
  return NULL;
}
static const char *hState(const ShDevice *d) { return !StrCompare(d->state, "on") ? "On" : !StrCompare(d->state, "off") ? "Off" : "Not reachable"; }

static void hDrawList(Coord y) {
  KButton *k;
  UInt16 i;
  char t[120], st[12];
  if (!hN) {
    char *s = shRead(SH_DIR "/status");
    st[0] = 0;
    if (s) { StrNCopy(st, s, sizeof(st) - 1); st[sizeof(st) - 1] = 0; MemPtrFree(s); }
    emptyNote(y, !st[0] ? "Looking\x85" : !StrNCompare(st, "setup", 5) ? "No smart home system is set up yet (docs/SMARTHOME.md)."
                 : !StrNCompare(st, "error", 5) ? "It didn't answer: is the server running, and the Kindle on your Wi-Fi?" : "No radios or speakers found.");
    return;
  }
  for (i = 0; i < hN && y + 62 <= H; i++) {
    ShDevice *d = &hDev[i];
    hReadDetail(d);
    FntSetFont(boldFont); fit(d->name, 12, y + 8, W - 110);
    if (!StrCompare(d->state, "on") && (hNow[0] || hText[0])) StrPrintF(t, "%s%s%s", hNow, hNow[0] && hText[0] ? " \x95 " : "", hText);
    else StrCopy(t, hState(d));
    FntSetFont(stdFont); fit(t, 12, y + 34, W - 110);
    kAdd(H_ROW + i, "", 0, y, W - 96, 62);
    if (shCan(d, "power")) {
      k = kAdd(H_PWR + i, hState(d), W - 90, y + 11, 78, 40); k->inv = !StrCompare(d->state, "on"); kDrawButton(k, boldFont);
    }
    dotted(y + 63);
    y += 66;
  }
}

static void hDrawOne(ShDevice *d, Coord y) {
  KButton *k;
  UInt16 i, m = 0, np = 0, shown = 0, rows, per, pages;
  Coord x;
  hReadDetail(d);
  k = kAdd(H_LIST, "All", 8, y, 60, 36); kDrawButton(k, stdFont);
  FntSetFont(boldFont); fit(d->name, 78, y + 9, W - 180);
  if (shCan(d, "power")) { k = kAdd(H_PWR, hState(d), W - 90, y, 82, 36); k->inv = !StrCompare(d->state, "on"); kDrawButton(k, boldFont); }
  y += 46;
  if (StrCompare(d->state, "on")) {
    emptyNote(y, !StrCompare(d->state, "off") ? "Off. Switch it on to choose what plays." : "Not reachable.");
    return;
  }
  if (hNow[0]) { FntSetFont(boldFont); fit(hNow, 12, y, W - 24); y += 22; }
  if (hText[0]) { FntSetFont(stdFont); fit(hText, 12, y, W - 24); y += 22; }
  y += 8;
  if (shCan(d, "volume")) {
    k = kAdd(H_VDN, "-", 12, y, 52, 40); kDrawButton(k, boldFont);
    hVolY = y; hVolume(d);
    k = kAdd(H_VUP, "+", W - 156, y, 52, 40); kDrawButton(k, boldFont);
    if (shCan(d, "mute")) { k = kAdd(H_MUTE, "Mute", W - 94, y, 82, 40); k->inv = hMuted; kDrawButton(k, boldFont); }
    y += 50;
  }
  for (x = 12, i = 0; i < hNL; i++) {
    Coord w;
    if (StrCompare(hLine[i].what, "mode")) { if (!StrCompare(hLine[i].what, "preset")) np++; continue; }
    if (m >= 8) continue;
    w = kTextW(hLine[i].label, stdFont) + 24;
    if (x + w > W - 12 && x > 12) { x = 12; y += 40; }
    k = kAdd(H_MODE + m, hLine[i].label, x, y, w, 34); k->inv = hLine[i].flag[0] == '1'; kDrawButton(k, stdFont);
    x += w + 8; m++;
  }
  if (m) y += 46;
  if (!np) return;
  rows = (UInt16)((H - y - 48) / 42); if (rows > 6) rows = 6; if (!rows) rows = 1;
  per = rows * 2; if (per > 12) per = 12;
  pages = (np + per - 1) / per;
  if (hPage >= pages) hPage = pages - 1;
  hFirst = hPage * per;
  for (i = 0, m = 0; i < hNL; i++) {
    if (StrCompare(hLine[i].what, "preset")) continue;
    if (m >= hPage * per && m < (hPage + 1) * per) {
      k = kAdd(H_PRE + shown, hLine[i].label, 12 + (shown % 2) * ((W - 24) / 2 + 2), y + (shown / 2) * 42, (W - 28) / 2, 36);
      k->inv = hLine[i].flag[0] == '1'; kDrawButton(k, stdFont);
      shown++;
    }
    m++;
  }
  if (pages > 1) {
    k = kAdd(H_PREV, "\x8B", W - 112, H - 40, 48, 34); k->off = hPage == 0; kDrawButton(k, boldFont);
    k = kAdd(H_NEXT, "\x9B", W - 60, H - 40, 48, 34); k->off = hPage + 1 >= pages; kDrawButton(k, boldFont);
  }
}

static void hDraw(Coord y) {
  ShDevice *d;
  hLoad();
  d = hOpen[0] ? hChosen() : NULL;
  if (d) hDrawOne(d, y); else { hOpen[0] = 0; hDrawList(y); }
}

// the key of the n-th line of a kind ("mode", "preset")
static const char *hKey(const char *what, UInt16 n) {
  UInt16 i;
  for (i = 0; i < hNL; i++) if (!StrCompare(hLine[i].what, what) && !n--) return hLine[i].key;
  return NULL;
}
static void hPower(ShDevice *d) {
  Boolean on = !StrCompare(d->state, "on");
  if (StrCompare(d->state, "on") && StrCompare(d->state, "off")) return;
  shSet(d, "power", on ? "0" : "1");
  StrCopy(d->state, on ? "off" : "on");   // shown at once; the helper reads it back in a moment
}
static Boolean hTap(KButton *b) {   // true: draw again
  ShDevice *d = hChosen();
  Int16 v, max;
  char t[12];
  const char *key;
  if (!b || b->off) return false;
  if (!d) {
    if (b->id >= H_ROW && b->id < H_ROW + hN) { StrCopy(hOpen, hDev[b->id - H_ROW].id); hPage = 0; return true; }
    if (b->id >= H_PWR && b->id < H_PWR + hN) { hTapped = TimGetSeconds(); hPower(&hDev[b->id - H_PWR]); b->label = "\x85"; b->inv = false; kDrawButton(b, boldFont); }
    return false;   // what the helper reads back draws the list again
  }
  if (b->id == H_LIST) { hOpen[0] = 0; return true; }
  if (b->id == H_PREV) { if (hPage) hPage--; return true; }
  if (b->id == H_NEXT) { hPage++; return true; }
  hTapped = TimGetSeconds();
  if (b->id == H_PWR) { hPower(d); }
  else if (b->id == H_MUTE) { shSet(d, "mute", hMuted ? "0" : "1"); }
  else if (b->id == H_VDN || b->id == H_VUP) {
    max = d->max[0] ? (Int16)StrAToI(d->max) : 100;
    v = (Int16)StrAToI(d->value) + (b->id == H_VUP ? 1 : -1) * (max > 40 ? max / 20 : 1);
    v = v < 0 ? 0 : v > max ? max : v;
    StrPrintF(t, "%d", v);
    shSet(d, "volume", t);
    StrCopy(d->value, t);
    hVolume(d);
    return false;
  }
  else if (b->id >= H_MODE && b->id < H_MODE + 8) { if ((key = hKey("mode", b->id - H_MODE)) != NULL) shSet(d, "mode", key); }
  else if (b->id >= H_PRE && b->id < H_PRE + 12) {
    if ((key = hKey("preset", (UInt16)(hFirst + b->id - H_PRE))) != NULL) shSet(d, "preset", key);
  }
  else return false;
  b->inv = true; kDrawButton(b, b->id >= H_MODE ? stdFont : boldFont);   // taken; the page follows when the helper has read it back
  return false;
}
