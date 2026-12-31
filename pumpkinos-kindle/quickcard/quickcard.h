// kindle-palmos: the quick settings as a card above the dock's key, on the roomy resolutions. Drawn by the system over
// the app in front (like the apps list), so nothing is started: the card is painted, taps change the same files the
// System app writes, and closing puts the saved screen back. Included by SystemMgr.c (quickcard.patch).
// System still runs for the gear buttons and "Settings", and on small screens for the whole quick settings.
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#define QC_PALM  "vfs/app_card/PALM/"
#define QC_W     368
#define QC_TW    ((QC_W - 24) / 2)   // a tile
#define QC_TH    52
#define QC_GEAR  46

typedef struct {
  int wifi, flight, bt, noBT, noLight, hasWarm, quiet, dark, saving, light, warm, volume, turn;   // wifi: connected; bt: -1 unknown
  char bt_name[32];
  int hasAir; char air[40];   // AirPlay is installed; the chosen speaker, "" for this Kindle
} qc_state_t;

static int qc_line(const char *name, char *out, int max) {   // the first line of a file under PALM
  char path[80];
  FILE *f;
  int n = 0, c;
  snprintf(path, sizeof(path), QC_PALM "%s", name);
  out[0] = 0;
  if ((f = fopen(path, "r")) == NULL) return 0;
  while (n < max - 1 && (c = fgetc(f)) != EOF && c != '\n') out[n++] = c;
  out[n] = 0;
  fclose(f);
  return 1;
}

static int qc_value(const char *name, const char *key, char *out, int max) {   // "key value" lines
  char path[80], line[96];
  size_t k = strlen(key);
  FILE *f;
  int found = 0;
  snprintf(path, sizeof(path), QC_PALM "%s", name);
  out[0] = 0;
  if ((f = fopen(path, "r")) == NULL) return 0;
  while (!found && fgets(line, sizeof(line), f))
    if (!strncmp(line, key, k) && line[k] == ' ') {
      line[strcspn(line, "\r\n")] = 0;
      snprintf(out, max, "%s", line + k + 1);
      found = 1;
    }
  fclose(f);
  return found;
}

static int qc_there(const char *name) {
  char v[2];
  return qc_line(name, v, sizeof(v));
}

static void qc_put(const char *name, const char *text, const char *mode) {
  char path[80];
  FILE *f;
  snprintf(path, sizeof(path), QC_PALM "%s", name);
  if ((f = fopen(path, mode)) == NULL) return;
  fputs(text, f);
  fclose(f);
}

static void qc_number(const char *name, int v) {
  char t[16];
  snprintf(t, sizeof(t), "%d\n", v);
  qc_put(name, t, "w");
}

static void qc_toggle(const char *name) {
  char path[80];
  snprintf(path, sizeof(path), QC_PALM "%s", name);
  if (qc_there(name)) remove(path);
  else qc_put(name, "", "w");
}

static void qc_ask(const char *line) {   // a request for audio.sh (Bluetooth, Wi-Fi, volume)
  char t[48];
  snprintf(t, sizeof(t), "%s\n", line);
  qc_put("Audio/request", t, "a");
}

static int qc_level(const char *name, const char *now, int max) {
  char v[12];
  int n;
  if (!qc_line(name, v, sizeof(v)) || !v[0]) qc_line(now, v, sizeof(v));
  n = atoi(v);
  return n < 0 ? 0 : n > max ? max : n;
}

static void qc_read(qc_state_t *s) {
  char v[32], radio[8];
  uint32_t until, now = TimGetSeconds() - 2082844800UL;
  memset(s, 0, sizeof(*s));
  qc_value("System/info", "wifi", v, sizeof(v));
  qc_value("System/info", "radio", radio, sizeof(radio));
  s->flight = qc_there("flightmode");
  s->wifi = !strcmp(v, "CONNECTED") && strcmp(radio, "0");
  s->noBT = qc_value("System/caps", "bluetooth", v, sizeof(v)) && v[0] == '0';
  s->noLight = qc_value("System/caps", "frontlight", v, sizeof(v)) && v[0] == '0';
  s->hasWarm = qc_value("System/caps", "warmlight", v, sizeof(v)) && v[0] == '1';
  s->bt = qc_value("Audio/bt", "enabled", v, sizeof(v)) ? atoi(v) : -1;
  qc_value("Audio/bt", "connected", s->bt_name, sizeof(s->bt_name));
  qc_line("quiet", v, sizeof(v));
  until = (uint32_t)strtoul(v, NULL, 10);
  s->quiet = until > now;
  s->dark = qc_there("dark");
  s->saving = qc_there("powersave");
  s->light = qc_level("light", "light_now", 24);
  s->warm = qc_level("warm", "warm_now", 24);
  s->volume = qc_line("Audio/volume", v, sizeof(v)) && v[0] ? atoi(v) : 60;
  if (s->volume > 100) s->volume = 100;
  s->turn = screenTurn();
  s->hasAir = qc_there("Audio/raop");
  { char t[112], *p;   // "address|port|name"
    if (qc_line("Audio/airplay", t, sizeof(t)) && (p = strchr(t, '|')) != NULL && (p = strchr(p + 1, '|')) != NULL)
      snprintf(s->air, sizeof(s->air), "%s", p + 1); }
}

static void qc_box(Coord x, Coord y, Coord w, Coord h, int filled) {   // rounded; an outline 2 thick unless filled
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  WinDrawRectangle(&r, 8);
  if (!filled) {
    RctSetRectangle(&r, x + 2, y + 2, w - 4, h - 4);
    WinEraseRectangle(&r, 6);
  }
}

static void qc_bar(Coord x, Coord y, Coord w, Coord h, int white) {
  RectangleType r;
  RctSetRectangle(&r, x, y, w, h);
  if (white) WinEraseRectangle(&r, 0); else WinDrawRectangle(&r, 0);
}

static void qc_text(const char *s, Coord x, Coord y, Coord width, FontID font, int white) {   // cut with "..."
  char t[40];
  int n = strlen(s);
  FntSetFont(font);
  if (n > 36) n = 36;
  memcpy(t, s, n);
  t[n] = 0;
  while (n > 1 && FntCharsWidth(t, strlen(t)) > width) { n--; strcpy(t + n, "..."); }
  if (white) WinDrawInvertedChars(t, strlen(t), x, y);
  else WinDrawChars(t, strlen(t), x, y);
}

static void qc_tile(Coord x, Coord y, const char *name, const char *value, int on, int gear) {
  Coord tw = gear ? QC_TW - QC_GEAR : QC_TW, gx = x + tw;
  int k;
  qc_box(x, y, QC_TW, QC_TH, on);
  qc_text(name, x + 8, y + 5, tw - 14, boldFont, on);
  qc_text(value, x + 8, y + 28, tw - 14, stdFont, on);
  if (!gear) return;
  qc_bar(gx, y + 7, 2, QC_TH - 14, on);   // the dividing line
  for (k = 0; k < 3; k++) {   // sliders: a line with a knob on it
    Coord ly = y + 12 + k * 12;
    qc_bar(gx + 10, ly + 2, 26, 2, on);
    qc_bar(gx + 12 + (k == 1 ? 12 : k == 2 ? 4 : 18), ly - 1, 6, 8, on);
  }
}

static void qc_sliders(Coord gx, Coord y, int on) {
  int k;
  qc_bar(gx, y + 7, 2, QC_TH - 14, on);
  for (k = 0; k < 3; k++) {
    Coord ly = y + 12 + k * 12;
    qc_bar(gx + 10, ly + 2, 26, 2, on);
    qc_bar(gx + 12 + (k == 1 ? 12 : k == 2 ? 4 : 18), ly - 1, 6, 8, on);
  }
}

static void qc_step(Coord x, Coord y, const char *name, int val, int max, int steps) {   // "-", a bar, "+"
  Coord w = QC_W - 16, bx = x + 52, bw = w - 104, sx, i;
  char t[16];
  snprintf(t, sizeof(t), "%d / %d", val, max);
  FntSetFont(boldFont);
  WinDrawChars(name, strlen(name), x, y + 2);
  WinDrawChars(t, strlen(t), x + w - FntCharsWidth(t, strlen(t)), y + 2);
  qc_box(x, y + 22, 44, 36, 0);
  qc_box(x + w - 44, y + 22, 44, 36, 0);
  qc_bar(x + 15, y + 39, 14, 3, 0);
  qc_bar(x + w - 29, y + 39, 14, 3, 0);
  qc_bar(x + w - 23, y + 33, 3, 14, 0);
  for (i = 0; i < steps; i++) {
    sx = bx + (Coord)((Int32)bw * i / steps);
    qc_box(sx, y + 29, (Coord)((Int32)bw * (i + 1) / steps) - (sx - bx) - 3, 22, (Int32)i * max < (Int32)val * steps);
  }
}

static Coord qc_height(const qc_state_t *s) {
  return 8 + (3 + (s->hasAir ? 1 : 0)) * (QC_TH + 6) + (s->noLight ? 0 : s->hasWarm ? 128 : 64) + 64 + 36 + 8;
}

static void qc_draw(const qc_state_t *s, Coord cx, Coord cy) {
  Coord x1 = cx + 8, x2 = x1 + QC_TW + 8, y = cy + 8;
  char t[16];
  RectangleType r;
  UInt16 prev = WinSetCoordinateSystem(kCoordinatesDouble);

  pumpkin_dirty_region_mode(dirtyRegionBegin);   // one refresh for the whole card
  qc_box(cx, cy, QC_W, qc_height(s), 1);
  RctSetRectangle(&r, cx + 3, cy + 3, QC_W - 6, qc_height(s) - 6);
  WinEraseRectangle(&r, 6);
  qc_tile(x1, y, "Wi-Fi", s->flight ? "Flight mode" : s->wifi ? "Connected" : "Offline", s->wifi, 1);
  if (!s->noBT) qc_tile(x2, y, "Bluetooth", s->bt == 0 ? "Off" : s->bt_name[0] ? s->bt_name : "On", s->bt != 0, 1);
  y += QC_TH + 6;
  qc_tile(x1, y, "Flight mode", s->flight ? "On" : "Off", s->flight, 0);
  qc_tile(x2, y, "Quiet hour", s->quiet ? "On" : "Off", s->quiet, 0);
  y += QC_TH + 6;
  qc_tile(x1, y, "Dark mode", s->dark ? "On" : "Off", s->dark, 0);
  qc_tile(x2, y, "Power saving", s->saving ? "On" : "Off", s->saving, 0);
  y += QC_TH + 6;
  if (s->hasAir) {   // one wide tile: where the sound plays, with the sliders to the speakers
    int on = s->air[0] != 0;
    qc_box(x1, y, QC_W - 16, QC_TH, on);
    qc_text("Play on", x1 + 8, y + 5, QC_W - 16 - QC_GEAR - 14, boldFont, on);
    qc_text(on ? s->air : "This Kindle", x1 + 8, y + 28, QC_W - 16 - QC_GEAR - 14, stdFont, on);
    qc_sliders(x1 + QC_W - 16 - QC_GEAR, y, on);
    y += QC_TH + 6;
  }
  if (!s->noLight) {
    qc_step(x1, y, "Light", s->light, 24, 12); y += 64;
    if (s->hasWarm) { qc_step(x1, y, "Warmth", s->warm, 24, 6); y += 64; }
  }
  qc_step(x1, y, "Volume", s->volume, 100, 10); y += 64;
  snprintf(t, sizeof(t), "Turn %d\260", s->turn);
  qc_box(x1, y, QC_TW, 36, 0);
  qc_box(x2, y, QC_TW, 36, 1);
  FntSetFont(boldFont);
  WinDrawChars(t, strlen(t), x1 + (QC_TW - FntCharsWidth(t, strlen(t))) / 2, y + (36 - FntCharHeight()) / 2);
  WinDrawInvertedChars("Settings", 8, x2 + (QC_TW - FntCharsWidth("Settings", 8)) / 2, y + (36 - FntCharHeight()) / 2);
  pumpkin_dirty_region_mode(dirtyRegionEnd);
  WinSetCoordinateSystem(prev);   // the pen is read in standard coordinates
}

// a tap inside the card; x, y from its top left corner. 0: stays open; 'w', 'b', 's': open that page of System; 'x': close
static int qc_tap(qc_state_t *s, Coord x, Coord y) {
  int left = x < 8 + QC_TW + 4, tx = left ? x - 8 : x - 16 - QC_TW, gear = tx >= QC_TW - QC_GEAR, row, v, k;
  Coord w = QC_W - 16, bx = x - 8 - 52, bw = w - 104;
  uint32_t now;
  char t[24];

  y -= 8;
  if (y < 0) return 0;
  if (y < 3 * (QC_TH + 6)) {
    row = y / (QC_TH + 6);
    if (row == 0 && left) {
      if (gear) return 'w';
      if (s->flight) { remove(QC_PALM "flightmode"); qc_ask("wifi on"); }
      else qc_ask(s->wifi ? "wifi off" : "wifi on");
      qc_put("Update/request", "info\n", "a");
    } else if (row == 0 && !s->noBT) {
      if (gear) return 'b';
      qc_ask(s->bt == 0 ? "bt on" : "bt off");
    } else if (row == 1 && left) {
      qc_toggle("flightmode");
    } else if (row == 1) {   // off, then 30, 60, 120 minutes, off (as on System's page)
      uint32_t end, rest, mins;
      qc_line("quiet", t, sizeof(t));
      end = (uint32_t)strtoul(t, NULL, 10);
      now = TimGetSeconds() - 2082844800UL;
      rest = end > now ? end - now : 0;
      mins = !rest ? 30 : rest <= 31 * 60 ? 60 : rest <= 61 * 60 ? 120 : 0;
      if (!mins) remove(QC_PALM "quiet");
      else { snprintf(t, sizeof(t), "%u", (unsigned)(now + mins * 60)); qc_put("quiet", t, "w"); }
    } else if (row == 2 && left) {
      qc_toggle("dark");
    } else if (row == 2) {
      qc_toggle("powersave");
      if (qc_there("powersave")) remove(QC_PALM "touchwake");
    }
    return 0;
  }
  y -= 3 * (QC_TH + 6);
  if (s->hasAir) {
    if (y < QC_TH + 6) {
      if (!s->air[0] || x - 8 >= QC_W - 16 - QC_GEAR) return 'a';   // to the speakers, the search runs at once
      qc_ask("airplay off");
      remove(QC_PALM "Audio/airplay");
      return 0;
    }
    y -= QC_TH + 6;
  }
  for (k = 0; k < 3; k++) {   // 0 light, 1 warmth, 2 volume
    int max = k == 2 ? 100 : 24, steps = k == 0 ? 12 : k == 1 ? 6 : 10, d = k == 2 ? 10 : 2;
    if ((k == 0 && s->noLight) || (k == 1 && (s->noLight || !s->hasWarm))) continue;
    if (y >= 64) { y -= 64; continue; }
    v = k == 0 ? s->light : k == 1 ? s->warm : s->volume;
    if (bx < 0) v -= d;
    else if (bx >= bw) v += d;
    else v = ((Int32)bx * steps / bw + 1) * (max / steps);
    v = v < 0 ? 0 : v > max ? max : v;
    if (k == 0) qc_number("light", v);
    else if (k == 1) { qc_number("warm", v); if (v > 0) qc_number("warm_was", v); }
    else { snprintf(t, sizeof(t), "volume %d", v); qc_ask(t); s->volume = v; }
    return 0;
  }
  if (y < 44) {
    if (!left) return 's';
    snprintf(t, sizeof(t), "%d\n", (s->turn + 90) % 360);
    qc_put("rotate", t, "w");
    return 'x';
  }
  return 0;
}

// Shows the card and handles it until it is closed. -1: the screen is too small for it; else 0, or the System page wanted
static int quickCard(void) {
  qc_state_t s, n;
  UInt16 prev, err, nl = 0, i;
  Coord W, H, x, y, h;
  RectangleType r;
  WinHandle old, bits;
  EventType e, later[12];
  uint32_t idle;
  int go = 0, down = 0;

  prev = WinSetCoordinateSystem(kCoordinatesStandard);
  old = WinSetDrawWindow(WinGetDisplayWindow());
  WinPushDrawState();
  WinGetDisplayExtent(&W, &H);
  RctSetRectangle(&r, 0, 0, W, H);
  WinSetClip(&r);
  WinSetCoordinateSystem(kCoordinatesDouble);
  WinGetDisplayExtent(&W, &H);
  qc_read(&s);
  h = qc_height(&s);
  if (W < 500 || H < h + 8) {
    go = -1;
  } else {
    WinSetCoordinateSystem(kCoordinatesStandard);
    RctSetRectangle(&r, 0, 0, W / 2, H / 2);
    bits = WinSaveBits(&r, &err);
    WinSetCoordinateSystem(kCoordinatesDouble);
    RctSetRectangle(&r, 0, 0, W, H);
    WinSetClip(&r);
    x = qc_there("lefthand") ? 4 : W - QC_W - 4;
    y = H - h - 4;
    WinSetCoordinateSystem(kCoordinatesStandard);
    qc_draw(&s, x, y);

    for (idle = TimGetTicks(); !go && TimGetTicks() - idle < 30 * SysTicksPerSecond();) {
      EvtGetEvent(&e, SysTicksPerSecond());
      if (e.eType == penDownEvent) {
        Coord px = e.screenX * 2, py = e.screenY * 2;
        idle = TimGetTicks();
        down = 1;
        if (px < x || px >= x + QC_W || py < y) go = 'x';   // beside the card
        else go = qc_tap(&s, px - x, py - y);
        if (!go) { qc_read(&n); n.volume = s.volume; qc_draw(&n, x, y); s = n; }   // the volume is applied by audio.sh, a moment later
        continue;
      }
      if (e.eType == penUpEvent) { down = 0; continue; }
      if (e.eType == penMoveEvent) continue;
      if (e.eType == nilEvent) {   // what the helpers changed meanwhile (Wi-Fi connected, a headset)
        qc_read(&n);
        if (TimGetTicks() - idle < 8 * SysTicksPerSecond()) n.volume = s.volume;
        if (memcmp(&n, &s, sizeof(s))) { s = n; qc_draw(&s, x, y); }
        continue;
      }
      if (e.eType == keyDownEvent && (e.data.keyDown.chr == vchrHard6 || e.data.keyDown.chr == 0x1F81)) break;   // the key again, or Esc
      if (nl < 12) later[nl++] = e;
      if (e.eType == appStopEvent || e.eType == keyDownEvent) break;
    }
    // the app must not see the rest of the closing tap
    for (idle = TimGetTicks(); down && TimGetTicks() - idle < SysTicksPerSecond();) {
      EvtGetEvent(&e, 10);
      if (e.eType == penUpEvent) down = 0;
    }
    WinSetCoordinateSystem(kCoordinatesStandard);
    if (bits) WinRestoreBits(bits, 0, 0);
    if (go == 'x') go = 0;
  }
  WinPopDrawState();
  WinSetDrawWindow(old);
  WinSetCoordinateSystem(prev);
  for (i = 0; i < nl; i++) EvtAddEventToQueue(&later[i]);
  return go;
}

#include "appstree.h"
