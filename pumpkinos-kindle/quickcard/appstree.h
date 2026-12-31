// kindle-palmos: the dock's apps key: the four dock apps and "All apps", which opens the categories to the left and, left of
// those, the apps of one. Drawn over the app in front like the quick settings card (this is included by quickcard.h and
// uses its drawing helpers). A tap opens the app, a tap elsewhere or the key again closes it.
#define AT_MAX 96
#define AT_ROW 40
typedef struct { UInt32 creator; char name[dmDBNameLength]; UInt8 cat; } at_app_t;

static void hardButton(UInt16 n);
static void buttonApp(UInt32 creator);

static const char *at_cat[3] = { "Apps", "Games", "Sync" };   // Home's categories (apps/Home/game.c): the same lists

static int at_in(const UInt32 *l, UInt32 c) {
  for (; *l; l++) if (*l == c) return 1;
  return 0;
}

static int at_scan(at_app_t *a) {   // every app, sorted by name
  static const UInt32 games[] = { 'F4Rw', 'LtOt', 'T48k', 'mine', 'SGTp', 'Vexd', 'FfmW', 'SnrG', 0 };
  static const UInt32 sync[] = { 'date', 'addr', 'todo', 'memo', 'NCdk', 'NCsy', 0 };
  DmSearchStateType st;
  UInt16 card, attr;
  LocalID id;
  UInt32 type, creator;
  Boolean first = true;
  DmOpenRef ref;
  MemHandle h;
  char *p;
  int n = 0, i, j;
  while (n < AT_MAX && DmGetNextDatabaseByTypeCreator(first, &st, sysFileTApplication, 0, false, &card, &id) == errNone) {
    first = false;
    if (DmDatabaseInfo(card, id, a[n].name, &attr, NULL, NULL, NULL, NULL, NULL, NULL, NULL, &type, &creator) != errNone) continue;
    if ((attr & dmHdrAttrHidden) || creator == 'Khom' || creator == sysFileCLauncher || creator == 'Klck') continue;
    a[n].creator = creator;
    a[n].cat = at_in(games, creator) ? 1 : at_in(sync, creator) ? 2 : 0;
    if ((ref = DmOpenDatabase(card, id, dmModeReadOnly)) != NULL) {
      if ((h = DmGet1Resource(ainRsc, 1000)) != NULL) {
        if ((p = MemHandleLock(h)) != NULL) { StrNCopy(a[n].name, p, dmDBNameLength - 1); a[n].name[dmDBNameLength - 1] = 0; MemHandleUnlock(h); }
        DmReleaseResource(h);
      }
      DmCloseDatabase(ref);
    }
    if (creator == 'NCsy') StrCopy(a[n].name, "Sync");
    n++;
  }
  for (i = 1; i < n; i++) for (j = i; j > 0 && StrCaselessCompare(a[j - 1].name, a[j].name) > 0; j--) { at_app_t t = a[j]; a[j] = a[j - 1]; a[j - 1] = t; }
  return n;
}

static void at_panel(Coord x, Coord y, Coord w, int rows) {
  RectangleType r;
  qc_box(x, y, w, rows * AT_ROW + 8, 1);
  RctSetRectangle(&r, x + 2, y + 2, w - 4, rows * AT_ROW + 4);
  WinEraseRectangle(&r, 6);
}

static void at_row(Coord x, Coord y, Coord w, int i, const char *text, int on) {   // the i-th row of a panel at x, y
  Coord ry = y + 4 + i * AT_ROW;
  if (on) qc_box(x + 4, ry + 1, w - 8, AT_ROW - 2, 1);
  else if (i) qc_bar(x + 10, ry, w - 20, 1, 0);
  FntSetFont(largeBoldFont);
  qc_text(text, x + 10, ry + (AT_ROW - 18) / 2 - 1, w - 16, FntCharsWidth(text, strlen(text)) > w - 16 ? boldFont : largeBoldFont, on);
}

static void appsTree(void) {
  static const UInt32 defaults[] = { 'date', 'addr', 'todo', 'memo' };
  static at_app_t apps[AT_MAX];
  char dock[4][dmDBNameLength];
  int napps, i, k, n, cat = -1, open = 0, page = 0, pages = 1, per = 1, shown[24], nshown = 0, sel = -1;
  UInt32 pick = 0, start;
  UInt16 prev, err, nl = 0;
  Coord W, H, bottom, x1, x2, x3, w1, w2, w3, y1, y2, y3 = 0;
  int rows3 = 0, left;
  RectangleType r;
  WinHandle old, bits;
  EventType e, later[12];

  napps = at_scan(apps);
  for (i = 0; i < 4; i++) {
    UInt32 c = PrefGetPreference(prefHard1CharAppCreator + i);
    if (!c) c = defaults[i];
    StrCopy(dock[i], "?");
    for (k = 0; k < napps; k++) if (apps[k].creator == c) StrCopy(dock[i], apps[k].name);
  }

  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  old = WinSetDrawWindow(WinGetDisplayWindow());
  WinPushDrawState();
  WinGetDisplayExtent(&W, &H);
  RctSetRectangle(&r, 0, 0, W, H);
  WinSetClip(&r);
  bits = WinSaveBits(&r, &err);
  WinSetCoordinateSystem(kCoordinatesDouble);
  WinGetDisplayExtent(&W, &H);
  RctSetRectangle(&r, 0, 0, W, H);
  WinSetClip(&r);

  w1 = 196; w2 = 132; w3 = 196;
  if (w1 + w2 + w3 + 8 > W) { w2 = (Coord)((Int32)W * 112 / 530); w1 = (W - 8 - w2) / 2; w3 = W - 8 - w1 - w2; }   // narrow: the categories are short words
  left = qc_there("lefthand");   // mirrored: from the left edge to the right
  x1 = left ? 4 : W - w1 - 4;
  x2 = left ? x1 + w1 - 2 : x1 - w2 + 2;
  x3 = left ? x2 + w2 - 2 : x2 - w3 + 2;
  bottom = H - 6;
  y1 = bottom - (5 * AT_ROW + 8);
  y2 = bottom - (3 * AT_ROW + 8);

  for (start = TimGetTicks(); ; ) {
    pumpkin_dirty_region_mode(dirtyRegionBegin);   // one refresh a step
    if (cat >= 0) {
      int count = 0, most = (bottom - 8 - 4) / AT_ROW;
      for (k = 0; k < napps; k++) if (apps[k].cat == cat) count++;
      if (most > 12) most = 12;
      per = count > most ? most - 1 : most;
      pages = count > most ? (count + per - 1) / per : 1;
      if (page >= pages) page = 0;
      nshown = 0;
      for (k = 0, n = 0; k < napps; k++) if (apps[k].cat == cat) {
        if (n >= page * per && n < (page + 1) * per && nshown < 24) shown[nshown++] = k;
        n++;
      }
      rows3 = (nshown ? nshown : 1) + (pages > 1 ? 1 : 0);
      y3 = bottom - (rows3 * AT_ROW + 8);
      at_panel(x3, y3, w3, rows3);
      for (i = 0; i < nshown; i++) at_row(x3, y3, w3, i, apps[shown[i]].name, 0);
      if (!nshown) at_row(x3, y3, w3, 0, "Nothing here", 0);
      if (pages > 1) at_row(x3, y3, w3, rows3 - 1, "More\x85", 0);
    }
    if (open) {
      at_panel(x2, y2, w2, 3);
      for (i = 0; i < 3; i++) at_row(x2, y2, w2, i, at_cat[i], i == cat);
    }
    at_panel(x1, y1, w1, 5);
    for (i = 0; i < 4; i++) at_row(x1, y1, w1, i, dock[i], 0);
    at_row(x1, y1, w1, 4, left ? "All apps \x9B" : "\x8B All apps", open);
    pumpkin_dirty_region_mode(dirtyRegionEnd);
    WinSetCoordinateSystem(kCoordinatesStandard);

    sel = -2;   // wait for a tap or the key
    while (sel == -2 && TimGetTicks() - start < 20 * SysTicksPerSecond()) {
      EvtGetEvent(&e, SysTicksPerSecond());
      if (e.eType == nilEvent || e.eType == penUpEvent || e.eType == penMoveEvent) continue;
      if (e.eType == penDownEvent) {
        Coord px = e.screenX * 2, py = e.screenY * 2;
        UInt32 until = TimGetTicks() + SysTicksPerSecond();
        do { EvtGetEvent(&e, 10); } while (e.eType != penUpEvent && TimGetTicks() < until);   // the app must not see this tap
        start = TimGetTicks();
        sel = -1;
        if (px >= x1 && px < x1 + w1 && py >= y1 + 4 && py < bottom - 4) {
          i = (py - y1 - 4) / AT_ROW;
          if (i < 4) sel = i;
          else if (!open) { open = 1; sel = -3; }
          else sel = -3;
        } else if (open && px >= x2 && px < x2 + w2 && py >= y2 + 4 && py < bottom - 4) {
          i = (py - y2 - 4) / AT_ROW;
          if (i > 2) i = 2;
          if (i != cat) page = 0;
          cat = i; sel = -3;
        } else if (cat >= 0 && px >= x3 && px < x3 + w3 && py >= y3 + 4 && py < bottom - 4) {
          i = (py - y3 - 4) / AT_ROW;
          if (i < nshown) { pick = apps[shown[i]].creator; sel = -4; }
          else { if (pages > 1 && i == rows3 - 1) page = (page + 1) % pages; sel = -3; }
        }
        continue;
      }
      if (e.eType == keyDownEvent && (e.data.keyDown.chr == 0x1F84 || e.data.keyDown.chr == vchrHard6)) { sel = -1; break; }
      if (nl < 12) later[nl++] = e;
      if (e.eType == appStopEvent || e.eType == keyDownEvent) { sel = -1; break; }
    }
    if (sel != -3) break;
    // another category or page: the third column back to what was under it, then drawn anew
    WinSetCoordinateSystem(kCoordinatesStandard);
    if (cat >= 0 && bits) { RctSetRectangle(&r, x3 / 2, 0, w3 / 2, H / 2); WinCopyRectangle(bits, NULL, &r, r.topLeft.x, r.topLeft.y, winPaint); }
    WinSetCoordinateSystem(kCoordinatesDouble);
  }

  WinSetCoordinateSystem(kCoordinatesStandard);
  if (bits) WinRestoreBits(bits, 0, 0);
  WinPopDrawState();
  WinSetDrawWindow(old);
  WinSetCoordinateSystem(prev);
  for (i = 0; i < nl; i++) EvtAddEventToQueue(&later[i]);
  if (sel >= 0) hardButton(sel);
  else if (sel == -4) buttonApp(pick);
}
