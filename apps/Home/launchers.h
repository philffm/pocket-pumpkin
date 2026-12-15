// The other start screens of Home (System > Settings > Home screen; PALM/launcher holds one word):
//   daily  a sheet like a newspaper: date, weather, next events and To Dos, the book, apps by purpose; "All apps"
//          is a register from A to Z
//   write  one line: write the start of an app's name; below it the apps opened last
//   town   the Kiez, a little town: every house holds a group of apps; apps can move (PALM/town: "CREA" + a letter
//          per app that was moved) and new ones arrive with a removal van (PALM/town_seen: the apps that live here)
// Anything else is the classic grid. All draw in double-density coordinates, below the title bar and above the
// status line; game.c keeps title, battery, network, update card and status line for all of them.
// Included by game.c after its app list; uses kui.h, wxquote.h and agenda.h.

enum { L_CLASSIC, L_DAILY, L_WRITE, L_TOWN };
static const char *launcherWord[] = { "classic", "daily", "write", "town" };
static UInt16 mode;
static Boolean allApps;              // write and town: the grid, until an app was opened or Home tapped
static UInt16 mpage, mpages = 1;     // daily: 0 the sheet, then the register; write: the results
static Int16 house = -1;             // town: the open house
static Boolean moving;               //       its window asks who is to move
static Int16 mover = -1;             //       the app looking for a house
static Int16 closeTown(void) { house = -1; mover = -1; moving = false; mpage = 0; return 0; }

static void readLauncher(void) {
  char w[12];
  UInt16 i, m = L_CLASSIC;
  if (readLine("/PALM/launcher", w, sizeof(w))) for (i = 1; i < 4; i++) if (!StrCompare(w, launcherWord[i])) m = i;
  if (m != mode) { mode = m; closeTown(); allApps = false; }
}
static Boolean ownScreen(void) { return mode != L_CLASSIC && !allApps; }

// ------------------------------------------------------------------ what can be tapped, in double coordinates
enum { H_APP = 1, H_PAGE, H_HOUSE, H_CLOSE, H_MOVE, H_PICK, H_TO, H_VAN };
typedef struct { RectangleType r; UInt8 act; UInt32 arg; } Hit;
#define MAXHIT 96
static Hit hits[MAXHIT];
static UInt16 nhit;
static void hit(Coord x, Coord y, Coord w, Coord h, UInt8 act, UInt32 arg) {
  if (nhit >= MAXHIT) return;
  RctSetRectangle(&hits[nhit].r, x, y, w, h);
  hits[nhit].act = act; hits[nhit].arg = arg; nhit++;
}

// text cut to w
static void cut(const char *s, Coord x, Coord y, Coord w, FontID f) {
  char t[64];
  FontID old = FntSetFont(f);
  StrNCopy(t, s, sizeof(t) - 3); t[sizeof(t) - 3] = 0;
  nowFit(t, w);
  WinDrawChars(t, StrLen(t), x, y);
  FntSetFont(old);
}
static Coord fontH(FontID f) { FontID old = FntSetFont(f); Coord h = FntLineHeight(); FntSetFont(old); return h; }
static void dotted(Coord x, Coord y, Coord w) { Coord i; for (i = x; i < x + w; i += 4) kFill(i, y, 2, 2, true); }
static void round_(Coord x, Coord y, Coord w, Coord h, Coord corner, Boolean black) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  if (black) WinDrawRectangle(&r, corner); else WinEraseRectangle(&r, corner);
}
static void pill(Coord x, Coord y, Coord w, Coord h) { round_(x, y, w, h, h / 2, true); round_(x + 2, y + 2, w - 4, h - 4, h / 2 - 2, false); }

// ------------------------------------------------------------------ daily
static const char *dayName[] = { "Sunday", "Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday" };
static const char *monthName[] = { "", "January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December" };

static Boolean currentBook(char *out, UInt16 max) {   // the book Reader has open: "Title  .  41 %"
  char buf[128], pos[32], path[48], *tab, *title;
  UInt32 at = 0, total = 0;
  char *p;
  if (!readLine("/PALM/Reader/book", buf, sizeof(buf)) || (tab = StrChr(buf, '\t')) == NULL) return false;
  *tab = 0; title = tab + 1;
  if ((tab = StrChr(title, '\t')) != NULL) *tab = 0;
  if (!title[0]) return false;
  StrPrintF(path, "/PALM/Reader/pos/%s", buf);
  if (readLine(path, pos, sizeof(pos))) {
    for (p = pos; *p >= '0' && *p <= '9'; p++) at = at * 10 + *p - '0';
    while (*p == ' ') p++;
    for (; *p >= '0' && *p <= '9'; p++) total = total * 10 + *p - '0';
  }
  StrNCopy(out, title, max - 12); out[max - 12] = 0;
  if (total && at <= total) StrPrintF(out + StrLen(out), "  \xB7  %d %%", (int)(at / ((total + 99) / 100)));
  return true;
}

static const UInt32 forRead[] = { 'Kbks', 'Kwik', 'Khlt', 'Knws', 0 };
static const UInt32 forOut[] = { 'Kdep', 'Ktrv', 'Krid', 'Ktdy', 0 };
static const UInt32 forPlan[] = { 'date', 'addr', 'todo', 'NCdk', 'memo', 0 };
static const UInt32 forPlay[] = { 'KmjH', 'T48k', 'KfcL', 'KngR', 'LtOt', 'F4Rw', 0 };

// "Read   Reader . Wiki . News": each name opens its app
static Boolean appLine(const char *label, const UInt32 *list, Coord y) {
  Coord x = 74;
  const UInt32 *l;
  for (l = list; *l && findCreator(*l) < 0; l++) ;
  if (!*l) return false;
  cut(label, 8, y + 2, 64, boldFont);
  for (; *list; list++) {
    Int16 i = findCreator(*list);
    Coord w;
    if (i < 0) continue;
    w = kTextW(apps[i].name, stdFont);
    if (x + w > W - 4) break;
    kText(apps[i].name, x, y + 2, stdFont, false);
    hit(x - 6, y - 3, w + 12, 28, H_APP, i);
    x += w + 16;
  }
  return true;
}

static void sheet(Coord top, Coord bottom) {
  DateTimeType dt;
  DateType today;
  char t[128], u[64];
  Coord y = top, half = W / 2;
  Weather wx;
  NextEvent ev[MAXNEXT];
  OpenTodo td[3];
  UInt16 nev, ntd, total, i, shownEv = 0;
  UInt32 days;
  Boolean evening;
  TimeFormatType fmt = (TimeFormatType)PrefGetPreference(prefTimeFormat);

  TimSecondsToDateTime(TimGetSeconds(), &dt);
  evening = dt.hour >= 18;
  today.year = dt.year - firstYear; today.month = dt.month; today.day = dt.day;
  days = DateToDays(today);
  StrPrintF(t, "%s, %d %s", dayName[DayOfWeek(dt.month, dt.day, dt.year)], dt.day, monthName[dt.month]);
  cut(t, 8, y, W - 16, largeBoldFont);
  y += fontH(largeBoldFont) + 1;
  if (readWeather(&wx)) {
    StrPrintF(t, "%d\xB0 %s  \xB7  %d\xB0 / %d\xB0", wx.temp, wxText(wx.code), wx.max, wx.min);
    cut(t, 8, y, W - 16, boldFont);
    y += 22;
  }
  if (depLine(t)) { cut(t, 8, y, W - 16, stdFont); y += 22; }
  dotted(8, y + 2, W - 16);
  y += 8;

  // next events (in the evening: from tomorrow) and the open To Dos
  nev = nextEvents(ev);
  ntd = openTodos(td, 3, &total);
  kText(evening ? "Coming up" : "Next", 8, y, boldFont, false);
  StrPrintF(t, "To do  (%u)", total);
  kText(t, half + 8, y, boldFont, false);
  y += 23;
  for (i = 0; i < nev && shownEv < 3; i++) {
    UInt32 d = DateToDays(ev[i].date);
    char when[24];
    Coord ww;
    if (evening && d == days) continue;
    if (d != days) StrCopy(when, kDay[DayOfWeek(ev[i].date.month, ev[i].date.day, ev[i].date.year + firstYear)]);
    else if (ev[i].start.hours != 0xff) TimeToAscii(ev[i].start.hours, ev[i].start.minutes, fmt, when);
    else StrCopy(when, "today");
    ww = kTextW(when, boldFont);
    kText(when, 8, y + shownEv * 22, boldFont, false);
    cut(ev[i].title, 16 + ww, y + shownEv * 22, half - 24 - ww, stdFont);
    shownEv++;
  }
  if (!shownEv) kText("Nothing planned", 8, y, stdFont, false);
  for (i = 0; i < ntd; i++) {
    kFrame(half + 9, y + i * 22 + 5, 11, 11, 2);
    cut(td[i].text, half + 28, y + i * 22, half - 34, stdFont);
  }
  if (!ntd) kText("All done", half + 8, y, stdFont, false);
  { Int16 c = findCreator('date'); if (c >= 0) hit(0, y - 23, half, 92, H_APP, c); c = findCreator('todo'); if (c >= 0) hit(half, y - 23, half, 92, H_APP, c); }
  y += 68;
  dotted(8, y, W - 16);
  y += 7;

  if (currentBook(u, sizeof(u)) && y + 46 <= bottom) {
    Int16 c = findCreator('Kbks');
    kText("Continue reading", 8, y, stdFont, false);
    cut(u, 8, y + 20, W - 16, boldFont);
    if (c >= 0) hit(0, y, W, 44, H_APP, c);
    y += 46;
    dotted(8, y, W - 16);
    y += 7;
  }
  if (y + 27 <= bottom && appLine("Read", forRead, y)) y += 27;
  if (y + 27 <= bottom && appLine("Out", forOut, y)) y += 27;
  if (y + 27 <= bottom && appLine("Plan", forPlan, y)) y += 27;
  if (y + 27 <= bottom && appLine("Play", forPlay, y)) y += 27;
  if (y + 24 <= bottom) {
    StrPrintF(t, "All apps from A to Z: %u  >", napps);
    kText(t, 8, y + 2, boldFont, false);
    hit(0, y - 2, W, 28, H_PAGE, 1);
  }
}

static char initial(UInt16 i) {
  char c = apps[i].name[0];
  if (c >= 'a' && c <= 'z') c -= 'a' - 'A';
  return c >= 'A' && c <= 'Z' ? c : '#';
}
// every app as text, two columns, with letters to jump by at the right
static void regist(Coord top, Coord bottom) {
  Coord colW = (W - 28) / 2 - 2, rowsR = (bottom - top) / 28, k, x, y, lx;
  UInt16 per, i, first, n;
  char last = 0, s[2] = { 0, 0 };
  if (rowsR < 1) rowsR = 1;
  per = rowsR * 2;
  mpages = 1 + (napps + per - 1) / per;
  if (mpage >= mpages) mpage = mpages - 1;
  first = (mpage - 1) * per;
  for (i = first, k = 0; i < napps && k < per; i++, k++) {
    x = 4 + (k / rowsR) * (colW + 4);
    y = top + (k % rowsR) * 28;
    if (k % rowsR == 0) last = 0;
    s[0] = initial(i);
    if (s[0] != last) { kText(s, x + 2, y + 1, largeBoldFont, false); last = s[0]; }
    cut(apps[i].name, x + 24, y + 3, colW - 24, stdFont);
    hit(x, y, colW, 28, H_APP, i);
  }
  // the letters: as many as fit, each jumps to its page
  for (i = 0, n = 0, last = 0; i < napps; i++) if (initial(i) != last) { last = initial(i); n++; }
  { Coord step = n ? (bottom - top) / n : 20;
    if (step > 22) step = 22;
    lx = W - 20;
    for (i = 0, k = 0, last = 0; i < napps; i++) if (initial(i) != last) {
      last = s[0] = initial(i);
      if (step >= 14) { kText(s, lx, top + k * step, step >= 18 ? boldFont : stdFont, false); hit(lx - 8, top + k * step, 26, step, H_PAGE, 1 + i / per); }
      k++;
    }
  }
}

// ------------------------------------------------------------------ write
#define NRECENT 4
static char typed[42];        // what the line holds, as drawn
static UInt16 found[8], nfound;

static void remember(UInt32 creator) {   // PALM/recent: the creators opened from Home, newest first
  char old[64], line[64], c[5];
  UInt16 i, n = 1;
  if (!creator) return;
  c[0] = creator >> 24; c[1] = creator >> 16; c[2] = creator >> 8; c[3] = creator; c[4] = 0;
  if (!readLine("/PALM/recent", old, sizeof(old))) old[0] = 0;
  StrCopy(line, c);
  for (i = 0; i + 4 <= StrLen(old) && n < NRECENT; i += 4)
    if (StrNCompare(old + i, c, 4)) { StrNCat(line, old + i, StrLen(line) + 5); n++; }
  writeLine(NULL, "/PALM/recent", line);
}
static Boolean startsWith(const char *name, const char *q) {   // the start of the name or of a word in it
  UInt16 n = StrLen(q);
  const char *p = name;
  while (*p) {
    if (!StrNCaselessCompare(p, q, n)) return true;
    while (*p && *p != ' ') p++;
    while (*p == ' ') p++;
  }
  return false;
}
static void search(void) {
  UInt16 i;
  nfound = 0;
  if (typed[0]) {
    for (i = 0; i < napps && nfound < 8; i++) if (startsWith(apps[i].name, typed)) found[nfound++] = i;
    return;
  }
  { char old[64];
    if (!readLine("/PALM/recent", old, sizeof(old))) return;
    for (i = 0; i + 4 <= StrLen(old) && nfound < NRECENT; i += 4) {
      UInt32 c = ((UInt32)(UInt8)old[i] << 24) | ((UInt32)(UInt8)old[i + 1] << 16) | ((UInt32)(UInt8)old[i + 2] << 8) | (UInt8)old[i + 3];
      Int16 a = findCreator(c);
      if (a >= 0) found[nfound++] = a;
    }
  }
}
#define RESULTS 102   // where the list starts, double coordinates
static void results(Coord bottom) {
  Coord y = RESULTS, i;
  search();
  kFill(0, RESULTS, W, bottom - RESULTS, false);
  nhit = 0;
  kText(typed[0] ? "Apps" : "Opened last", 8, y, stdFont, false);
  y += 24;
  for (i = 0; i < nfound && y + 34 <= bottom; i++, y += 36) {
    if (i == 0 && typed[0]) { round_(4, y, W - 8, 34, 8, true); FntSetFont(largeBoldFont); WinDrawInvertedChars(apps[found[i]].name, StrLen(apps[found[i]].name), 14, y + 4); FntSetFont(stdFont); }
    else { pill(4, y, W - 8, 34); cut(apps[found[i]].name, 16, y + 2, W - 32, largeBoldFont); }
    hit(4, y, W - 8, 34, H_APP, found[i]);
  }
  if (!nfound && y + 24 <= bottom) kText(typed[0] ? "No app starts with that" : "Write the first letters of an app", 8, y, stdFont, false);
}

// ------------------------------------------------------------------ town
enum { T_LIBRARY, T_TOWER, T_HALL, T_POST, T_CAFE, T_WORKSHOP, T_HOME, T_ARCADE, T_MARKET, T_STATION, NHOUSE };
static const char *houseName[NHOUSE] = { "Library", "Clock tower", "Town hall", "Post", "Caf\xE9", "Workshop", "Home", "Arcade", "Market", "Station" };
static const UInt32 lives[NHOUSE][10] = {
  { 'Kbks', 'Kwik', 'Khlt', 'Knws' },
  { 'Kclk', 'date', 'Ktdy' },
  { 'Ksys', 'Kbtm', 'pref', 'Khct' },
  { 'KClu', 'Kmst', 'Kphn', 'FfmW', 'NCsy' },
  { 'Kmpd', 'NCdk' },
  { 0 },   // the workshop takes everyone without a house
  { 'addr', 'todo', 'memo', 'Kbdy', 'Kint', 'Kemg' },
  { 'F4Rw', 'LtOt', 'T48k', 'mine', 'SGTp', 'Vexd', 'SnrG', 'KfcL', 'KmjH', 'KngR' },
  { 'Kshf' },
  { 'Kdep', 'Ktrv', 'Krid' },
};
static char moved[64 * 5 + 2], seen[64 * 4 + 2];
static void code(UInt32 c, char *out) { out[0] = c >> 24; out[1] = c >> 16; out[2] = c >> 8; out[3] = c; out[4] = 0; }
static char *entry(char *list, UInt16 size, UInt32 creator) {
  char c[5];
  UInt16 i;
  code(creator, c);
  for (i = 0; i + size <= StrLen(list); i += size) if (!StrNCompare(list + i, c, 4)) return list + i;
  return NULL;
}
static void readHomes(void) {
  UInt16 a;
  if (!readLine("/PALM/town", moved, sizeof(moved))) moved[0] = 0;
  if (readLine("/PALM/town_seen", seen, sizeof(seen))) return;
  // the first visit: everyone installed already lives here
  seen[0] = 0;
  for (a = 0; a < napps; a++) if (apps[a].creator && StrLen(seen) + 4 < sizeof(seen)) code(apps[a].creator, seen + StrLen(seen));
  writeLine(NULL, "/PALM/town_seen", seen);
}
static Int16 newcomer(void) {   // the first app that has not found its house yet, or -1
  UInt16 a;
  for (a = 0; a < napps; a++) if (apps[a].creator && !entry(seen, 4, apps[a].creator)) return a;
  return -1;
}
static UInt16 houseOf(UInt16 a);
static void moveTo(UInt16 a, UInt16 h) {
  char *e = entry(moved, 5, apps[a].creator);
  if (!e && StrLen(moved) + 5 < sizeof(moved)) { e = moved + StrLen(moved); code(apps[a].creator, e); e[5] = 0; }
  if (e) e[4] = 'A' + h;
  writeLine(NULL, "/PALM/town", moved);
  if (!entry(seen, 4, apps[a].creator) && StrLen(seen) + 4 < sizeof(seen)) {
    code(apps[a].creator, seen + StrLen(seen));
    writeLine(NULL, "/PALM/town_seen", seen);
  }
}
static UInt16 houseOf(UInt16 a) {
  UInt16 h, i;
  char *e;
  if (apps[a].dbID == 0) return T_WORKSHOP;
  if ((e = entry(moved, 5, apps[a].creator)) != NULL && e[4] >= 'A' && e[4] < 'A' + NHOUSE) return e[4] - 'A';
  for (h = 0; h < NHOUSE; h++) for (i = 0; i < 10 && lives[h][i]; i++) if (lives[h][i] == apps[a].creator) return h;
  return apps[a].cat == 2 ? T_ARCADE : T_WORKSHOP;
}

static void roof(Coord x, Coord y, Coord w, Coord h) {   // a filled gable ending at y
  Coord i;
  for (i = 0; i < h; i++) { Coord in = (w / 2) * (h - i) / h; kFill(x + in, y - h + i, w - 2 * in, 1, true); }
}
static void windows(Coord x, Coord y, Coord w, Coord n) {
  Coord i, step = w / n;
  for (i = 0; i < n; i++) kFill(x + i * step + (step - 10) / 2, y, 10, 12, true);
}
// a house standing on the ground line at y+h: its body, a door, the sign
static void building(UInt16 id, Coord x, Coord y, Coord w, Coord h) {
  Coord body = h > 110 ? 84 : h - 26, by = y + h - body, tw = kTextW(houseName[id], stdFont) + 16, sx;
  if (id == T_TOWER) {
    Coord tx = x + w / 2 - 17, ty = y + 8;
    DateTimeType dt;
    roof(tx - 3, ty + 4, 40, 14);
    kFrame(tx, ty + 4, 34, y + h - ty - 4, 2);
    round_(tx + 5, ty + 9, 24, 24, 12, true); round_(tx + 7, ty + 11, 20, 20, 10, false);
    TimSecondsToDateTime(TimGetSeconds(), &dt);
    { Coord cx = tx + 17, cy = ty + 21;   // two hands, to the nearest eighth of a turn
      static const Int8 dx[8] = { 0, 6, 9, 6, 0, -6, -9, -6 }, dy[8] = { -9, -6, 0, 6, 9, 6, 0, -6 };
      UInt16 m = ((dt.minute * 2 + 7) / 15) % 8, hr = (((dt.hour % 12) * 2 + 1) / 3) % 8;
      WinDrawLine(cx, cy, cx + dx[m], cy + dy[m]);
      WinDrawLine(cx, cy, cx + dx[hr] * 2 / 3, cy + dy[hr] * 2 / 3); WinDrawLine(cx + 1, cy, cx + 1 + dx[hr] * 2 / 3, cy + dy[hr] * 2 / 3);
    }
  } else if (id == T_MARKET) {   // a stall: striped awning on two posts
    Coord i;
    kFill(x + 4, by, w - 8, 6, true);
    for (i = x + 4; i < x + w - 12; i += 16) kFill(i, by + 6, 8, 10, true);
    kFill(x + 8, by + 6, 3, body - 6, true); kFill(x + w - 11, by + 6, 3, body - 6, true);
    kFrame(x + 16, by + body - 20, w - 32, 20, 2);
  } else {
    if (id == T_HALL || id == T_LIBRARY || id == T_STATION) { kFill(x, by - 6, w, 6, true); if (id == T_HALL) kFill(x + w / 2 - 3, by - 18, 6, 12, true); }
    else roof(x, by, w, 18);
    kFrame(x + 3, by, w - 6, body, 2);
    { Coord wy, n = w > 90 ? 5 : w > 60 ? 3 : 2;   // rows of windows, down to the sign
      for (wy = by + 10; wy + 14 < y + h - 24; wy += 24) windows(x + 8, wy, w - 16, n); }
  }
  sx = x + (w - tw) / 2;
  pill(sx, y + h - 24, tw, 24);
  kText(houseName[id], sx + 8, y + h - 23, stdFont, false);
  hit(x, y, w, h, H_HOUSE, id);
}
static void road(Coord y) { Coord x; kFill(0, y, W, 2, true); for (x = 4; x < W; x += 24) kFill(x, y + 7, 12, 2, true); kFill(0, y + 14, W, 2, true); }

static void town(Coord top, Coord bottom) {
  Coord rh = (bottom - top - 44) / 3, y = top;
  Weather wx;
  readHomes();
  building(T_LIBRARY, 6, y, 108, rh);
  building(T_TOWER, 122, y, 78, rh);
  building(T_HALL, 214, y, 108, rh);
  if (readWeather(&wx)) {   // a cloud with the temperature
    char t[16];
    Coord cx = 334;
    round_(cx, y + 12, 58, 20, 10, true); round_(cx + 14, y + 2, 30, 26, 13, true);
    round_(cx + 2, y + 14, 54, 16, 8, false); round_(cx + 16, y + 4, 26, 22, 11, false);
    StrPrintF(t, "%d\xB0", wx.temp);
    kText(t, cx + (58 - kTextW(t, boldFont)) / 2, y + 8, boldFont, false);
  }
  road(y + rh);
  y += rh + 16;
  building(T_POST, 6, y, 90, rh);
  building(T_CAFE, 104, y, 90, rh);
  building(T_WORKSHOP, 208, y, 100, rh);
  building(T_HOME, 316, y, 80, rh);
  road(y + rh);
  y += rh + 16;
  building(T_ARCADE, 6, y, 126, rh);
  building(T_MARKET, 140, y, 108, rh);
  building(T_STATION, 258, y, 138, rh);
  { Coord x, ry = y + rh + 2;   // the line out of town
    for (x = 2; x < W - 6; x += 12) kFill(x, ry, 3, 10, true);
    kFill(0, ry + 2, W, 2, true); kFill(0, ry + 7, W, 2, true); }
  if (newcomer() >= 0) {   // somebody is moving in: the van waits before the market
    Coord vx = 160, vy = y + rh - 24 - 34;
    kFill(vx - 3, vy - 3, 74, 34, false);
    kFrame(vx, vy, 46, 24, 3);
    kFill(vx + 46, vy + 8, 18, 16, true); kFill(vx + 50, vy + 11, 9, 6, false);
    round_(vx + 6, vy + 20, 11, 11, 5, true); round_(vx + 46, vy + 20, 11, 11, 5, true);
    kText("new", vx + 8, vy + 2, stdFont, false);
    hit(vx - 8, vy - 8, 84, 46, H_VAN, 0);
    { Hit t = hits[nhit - 1]; UInt16 i; for (i = nhit - 1; i > 0; i--) hits[i] = hits[i - 1]; hits[0] = t; }   // before the market's own
  }
}

// the open house: a window with its apps
static void visit(Coord top, Coord bottom) {
  UInt16 list[64], n = 0, i, per, first;
  Coord rowsH, h, y, x = 16, w = W - 32, bw = (W - 32 - 24) / 2, k;
  for (i = 0; i < napps && n < 64; i++) if (houseOf(i) == house) list[n++] = i;
  rowsH = (bottom - top - 90) / 36;
  if (rowsH < 1) rowsH = 1;
  per = rowsH * 2;
  mpages = n ? (n + per - 1) / per : 1;
  if (mpage >= mpages) mpage = 0;
  first = mpage * per;
  k = n - first > per ? per : n - first;
  if (mpages > 1) k = per;
  h = 34 + ((k + 1) / 2) * 36 + 46;
  if (!n) h = 110;
  y = top + (bottom - top - h) / 2;
  nhit = 0;   // only the window can be tapped
  kFill(x - 4, y - 4, w + 8, h + 8, false);
  kFrame(x, y, w, h, 3);
  kFill(x, y, w, 30, true);
  kText(moving ? "Who is to move?" : houseName[house], x + 12, y + 4, largeBoldFont, true);
  for (i = first; i < n && i < first + per; i++) {
    Coord bx = x + 8 + ((i - first) % 2) * (bw + 8), ry = y + 36 + ((i - first) / 2) * 36;
    pill(bx, ry, bw, 32);
    cut(apps[list[i]].name, bx + 14, ry + 5, bw - 24, boldFont);
    hit(bx, ry, bw, 32, moving ? H_PICK : H_APP, list[i]);
  }
  if (n && !moving) {
    pill(x + 10, y + h - 40, 98, 32);
    kText("Move\x85", x + 59 - kTextW("Move\x85", boldFont) / 2, y + h - 35, boldFont, false);
    hit(x + 10, y + h - 40, 98, 32, H_MOVE, 0);
  }
  if (!n) kText("Nobody lives here yet", x + 12, y + 40, stdFont, false);
  pill(x + w - 108, y + h - 40, 98, 32);
  kText("Close", x + w - 59 - kTextW("Close", boldFont) / 2, y + h - 35, boldFont, false);
  hit(x + w - 108, y + h - 40, 98, 32, H_CLOSE, 0);
}

// where an app is to live: the ten houses
static void choose(Coord top, Coord bottom) {
  Coord x = 16, w = W - 32, h = 34 + 24 + 5 * 36 + 46, y = top + (bottom - top - h) / 2, bw = (W - 32 - 24) / 2;
  UInt16 i, now = houseOf(mover);
  char t[64];
  if (y < top) y = top;
  nhit = 0;
  kFill(x - 4, y - 4, w + 8, h + 8, false);
  kFrame(x, y, w, h, 3);
  kFill(x, y, w, 30, true);
  StrPrintF(t, entry(seen, 4, apps[mover].creator) ? "%s moves" : "%s moves in", apps[mover].name);
  FntSetFont(largeBoldFont); WinDrawInvertedChars(t, StrLen(t), x + 12, y + 4); FntSetFont(stdFont);
  kText("Where shall it live?", x + 12, y + 34, stdFont, false);
  for (i = 0; i < NHOUSE; i++) {
    Coord bx = x + 8 + (i % 2) * (bw + 8), by = y + 58 + (i / 2) * 36;
    if (i == now) {   // where it lives now, or where it is expected
      round_(bx, by, bw, 32, 16, true);
      FntSetFont(boldFont); WinDrawInvertedChars(houseName[i], StrLen(houseName[i]), bx + 14, by + 5); FntSetFont(stdFont);
    } else { pill(bx, by, bw, 32); cut(houseName[i], bx + 14, by + 5, bw - 24, boldFont); }
    hit(bx, by, bw, 32, H_TO, i);
  }
  pill(x + w - 108, y + h - 40, 98, 32);
  kText("Cancel", x + w - 59 - kTextW("Cancel", boldFont) / 2, y + h - 35, boldFont, false);
  hit(x + w - 108, y + h - 40, 98, 32, H_CLOSE, 0);
}

// ------------------------------------------------------------------ the mode's screen, between title and status line
static Coord modeBottom;   // standard coordinates
static void drawMode(Coord bottomStd) {
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);
  Coord top = 32, bottom;
  FontID old = FntSetFont(stdFont);
  modeBottom = bottomStd;
  WinGetDisplayExtent(&W, &H);
  bottom = bottomStd * 2 - 4;
  nhit = 0;
  if (mode == L_DAILY) {
    if (mpage == 0) sheet(top, bottom); else regist(top + 4, bottom);
    if (mpage == 0) mpages = 1 + (napps + ((bottom - 36) / 28) * 2 - 1) / (((bottom - 36) / 28) * 2);
  } else if (mode == L_WRITE) {
    mpages = 1;
    kText("Where to?", 8, top, largeBoldFont, false);
    kFrame(4, 62, W - 8, 36, 2);
    results(bottom);
  } else {
    mpages = 1;
    town(top, bottom);
    if (mover >= 0) choose(top, bottom); else if (house >= 0) visit(top, bottom);
  }
  FntSetFont(old);
  WinSetCoordinateSystem(prev);
}
