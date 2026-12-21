// Widgets: one list of one-line facts (clock, battery, weather, transit, mesh, music, Claude, node, session timer) that every
// surface shows from the same place. This file is the only place that turns the data files into lines: once a minute it writes
// PALM/Widgets/lines/<id> (one line each, empty or missing: nothing to show). The session screen (term.h) reads them here; the
// lock screen and Home read the same files. "agenda" is written by the Palm apps (Lock, Home, Today): the Date Book is a Palm
// database and cannot be read from here. Which widgets a surface shows, in which order and how often it updates:
// PALM/Widgets/config, lines "<surface> <minutes> <id> <id> ...", surfaces session, lock, home.
#define WD_DIR "vfs/app_card/PALM/Widgets"
#define WD_N 10
static const char *wd_ids[WD_N] = { "clock", "battery", "weather", "transit", "agenda", "mesh", "music", "claude", "node", "timer" };
#define WD_SESSION_DEFAULT "session 15 clock battery weather transit agenda mesh music claude node timer"

static int wd_read(const char *path, char *buf, int max) {
  FILE *fp = fopen(path, "r");
  int n = 0;
  if (fp) { n = (int)fread(buf, 1, max - 1, fp); fclose(fp); }
  buf[n] = 0;
  return fp ? n : -1;
}
static void wd_put(const char *id, const char *text) {   // only when it changed
  char path[128], tmp[136], old[160];
  FILE *fp;
  snprintf(path, sizeof(path), WD_DIR "/lines/%s", id);
  if (wd_read(path, old, sizeof(old)) >= 0 && strcspn(old, "\n") == strlen(text) && !strncmp(old, text, strlen(text))) return;
  snprintf(tmp, sizeof(tmp), "%s.new", path);
  if ((fp = fopen(tmp, "w")) == NULL) { mkdir("vfs/app_card/PALM", 0755); mkdir(WD_DIR, 0755); mkdir(WD_DIR "/lines", 0755); if ((fp = fopen(tmp, "w")) == NULL) return; }
  fprintf(fp, "%s\n", text);
  fclose(fp);
  rename(tmp, path);
}
static int wd_battery(void) {
  static const char *p[] = { "/sys/class/power_supply/max77696-battery/capacity", "/sys/class/power_supply/bd71827_bat/capacity",
    "/sys/class/power_supply/battery/capacity", "/sys/class/power_supply/BAT0/capacity" };
  int i, v = -1;
  for (i = 0; i < 4 && v < 0; i++) {
    FILE *fp = fopen(p[i], "r");
    if (fp) { if (fscanf(fp, "%d", &v) != 1) v = -1; fclose(fp); }
  }
  return v;
}
static void wd_hm(long t, int *h, int *m) { time_t tt = (time_t)t; struct tm *tm = localtime(&tt); *h = tm ? tm->tm_hour : 0; *m = tm ? tm->tm_min : 0; }

// the next connection (Departures/trip_next, kept by departures.sh): "To work 7:42 S8 +3  there 7:57"
static int wd_transit_from(const char *path, char *out, int max, int fresh) {
  static char buf[8000];
  char label[32], *p, *q;
  long now = (long)time(NULL), t0;
  int i;
  if (wd_read(path, buf, sizeof(buf)) <= 0 || buf[0] != '#') return 0;
  t0 = atol(buf + 1);
  if (fresh && now - t0 >= 2100) return 0;
  if ((p = strchr(buf, '\t')) == NULL) return 0;
  for (i = 0, p++; i < (int)sizeof(label) - 1 && *p && *p != '\t' && *p != '\n'; i++) label[i] = *p++;
  label[i] = 0;
  for (p = strchr(p, '\n'); p && p[1]; p = strchr(p + 1, '\n')) {
    char *col[7];
    int c, h, m;
    long leaves = atol(p + 1);
    if (leaves + 30 < now) continue;
    q = p + 1;
    for (c = 0; c < 7 && q; c++) { col[c] = q; q = strchr(q, '\t'); if (q) q++; }
    if (c < 7) return 0;
    wd_hm(leaves, &h, &m);
    snprintf(out, max, "%s %d:%02d ", label, h, m);
    for (i = (int)strlen(out), q = col[2]; *q && *q != '\t' && i < 40; q++) out[i++] = *q;
    out[i] = 0;
    if (atoi(col[1]) > 0) snprintf(out + strlen(out), max - strlen(out), " +%d", atoi(col[1]));
    if (col[6][0] == 'C') snprintf(out + strlen(out), max - strlen(out), " cancelled");
    else if (atol(col[4]) > 0) { wd_hm(atol(col[4]), &h, &m); snprintf(out + strlen(out), max - strlen(out), "  there %d:%02d", h, m); }
    return 1;
  }
  return 0;
}
static void wd_make(void) {
  static char buf[8000];
  char line[160];
  struct stat st;
  long now = (long)time(NULL);
  int h, m, v, a, b, c, d, e, f, n;
  char *p;
  wd_hm(now, &h, &m);
  { static const char *dn[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" }, *mn[] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
    time_t tt = (time_t)now; struct tm *tm = localtime(&tt);
    snprintf(line, sizeof(line), "%02d:%02d %s %d %s", h, m, tm ? dn[tm->tm_wday] : "", tm ? tm->tm_mday : 0, tm ? mn[tm->tm_mon] : ""); wd_put("clock", line); }
  v = wd_battery();
  if (v >= 0) { snprintf(line, sizeof(line), "BATTERY %d %%", v); wd_put("battery", line); }
  if (wd_read("vfs/app_card/PALM/Weather/now", buf, sizeof(buf)) > 0 && sscanf(buf, "%d %d %d %d %d %d", &a, &b, &c, &d, &e, &f) == 6) {   // code temp max min rain-hour fetched
    snprintf(line, sizeof(line), "WEATHER %d C  %d / %d", b, c, d);
    if (e >= 0) snprintf(line + strlen(line), sizeof(line) - strlen(line), "  RAIN %d H", e);
    wd_put("weather", line);
  } else wd_put("weather", "");
  line[0] = 0;
  if (stat("vfs/app_card/PALM/Departures/quiet", &st) != 0) {
    if (!wd_transit_from("vfs/app_card/PALM/Departures/trip_next", line, sizeof(line), 1)) { line[0] = 0; wd_transit_from("vfs/app_card/PALM/Departures/trip_next.off", line, sizeof(line), 0); }
  }
  wd_put("transit", line);
  n = 0;
  if (wd_read("vfs/app_card/PALM/Mesh/unread", buf, 16) > 0) n = atoi(buf);
  if (n > 0) snprintf(line, sizeof(line), "MESH %d NEW", n); else line[0] = 0;
  wd_put("mesh", line);
  line[0] = 0;
  if (wd_read("vfs/app_card/PALM/Audio/now", buf, sizeof(buf)) > 0 && (strstr(buf, "state: play") || strstr(buf, "state: pause"))) {
    char title[64] = "", artist[48] = "";
    if ((p = strstr(buf, "title: ")) != NULL) { p += 7; for (n = 0; *p && *p != '\n' && n < 63; p++) title[n++] = *p; title[n] = 0; }
    if ((p = strstr(buf, "artist: ")) != NULL) { p += 8; for (n = 0; *p && *p != '\n' && n < 47; p++) artist[n++] = *p; artist[n] = 0; }
    if (title[0]) snprintf(line, sizeof(line), "%s %s%s%s", strstr(buf, "state: play") ? "PLAYING" : "PAUSED", title, artist[0] && strcmp(artist, "Radio") ? " - " : "", strcmp(artist, "Radio") ? artist : "");
  }
  wd_put("music", line);
  line[0] = 0;
  if (wd_read("vfs/app_card/PALM/Claude/feed.txt", buf, sizeof(buf)) > 0) {   // s|name|state|percent|text and u|label|percent|note
    int needs = 0, running = 0, pct = -1;
    for (p = buf; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
      if (!strncmp(p, "s|", 2)) { char *q = strchr(p + 2, '|'); if (q) { if (!strncmp(q + 1, "needs", 5)) needs++; else if (!strncmp(q + 1, "running", 7)) running++; } }
      else if (!strncmp(p, "u|", 2) && pct < 0) { char *q = strchr(p + 2, '|'); if (q) pct = atoi(q + 1); }
    }
    if (needs) snprintf(line, sizeof(line), "CLAUDE %d NEEDS YOU", needs);
    else if (running) snprintf(line, sizeof(line), "CLAUDE %d RUNNING", running);
    else snprintf(line, sizeof(line), "CLAUDE IDLE");
    if (pct >= 0) snprintf(line + strlen(line), sizeof(line) - strlen(line), "  USED %d %%", pct);
    if (stat("vfs/app_card/PALM/Claude/feed.txt", &st) == 0 && now - st.st_mtime > 3600) strcat(line, "  (OLD)");
  }
  wd_put("claude", line);
  line[0] = 0;
  if (wd_read("vfs/app_card/PALM/Mesh/sensors", buf, sizeof(buf)) > 0 && stat("vfs/app_card/PALM/Mesh/sensors", &st) == 0 && now - st.st_mtime < 900) {
    double pr = -1, te = -1000;
    for (p = buf; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
      char name[24]; double val;
      if (sscanf(p, "m|%*d|%23[^|]|%lf", name, &val) == 2) { if (!strcmp(name, "pressure")) pr = val; else if (!strcmp(name, "temperature")) te = val; }
    }
    if (pr > 0) snprintf(line, sizeof(line), "NODE %d HPA", (int)(pr + 0.5));
    if (te > -1000) snprintf(line + strlen(line), sizeof(line) - strlen(line), "%s%d C", line[0] ? "  " : "NODE ", (int)(te + (te < 0 ? -0.5 : 0.5)));
  }
  wd_put("node", line);
}

// config: the line of a surface; fills the minutes and the ids in order. Returns the number of ids.
static int wd_config(const char *surface, int *every, char ids[][16], int max) {
  static char buf[1024];
  char *line, *save, *tok;
  int n = 0, found = 0, pass;
  *every = 15;
  for (pass = 0; pass < 2 && !found; pass++) {   // the file, then the default
    if (pass == 0) { if (wd_read(WD_DIR "/config", buf, sizeof(buf)) <= 0) continue; }
    else { snprintf(buf, sizeof(buf), "%s", WD_SESSION_DEFAULT); }
    for (line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
      char copy[256], *s2;
      snprintf(copy, sizeof(copy), "%s", line);
      tok = strtok_r(copy, " ", &s2);
      if (!tok || strcmp(tok, surface)) continue;
      found = 1;
      if ((tok = strtok_r(NULL, " ", &s2)) != NULL) *every = atoi(tok);
      while ((tok = strtok_r(NULL, " ", &s2)) != NULL && n < max) { snprintf(ids[n], 16, "%s", tok); n++; }
    }
  }
  return n;
}
