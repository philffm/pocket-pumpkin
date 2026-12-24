// Widgets: one list of one-line facts (clock, battery, weather, transit, mesh, music, agents (id claude), node, session timer) that every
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
// Styles: a token in the config may be "<id>:<style>" (clock:words, weather:number); System > Widgets > Style writes them. The id
// alone is the default look. A style only changes how the same facts are put into the one line; "quiet" ones leave the line empty
// until there is something to say, so the panel is not refreshed for nothing.
static char wd_sty[WD_N][12];
static int wd_idx(const char *id) { int i; for (i = 0; i < WD_N; i++) if (!strcmp(id, wd_ids[i])) return i; return -1; }
static void wd_load_styles(void) {
  static char buf[1024];
  char *line, *save, *tok;
  int i, k;
  for (i = 0; i < WD_N; i++) wd_sty[i][0] = 0;
  if (wd_read(WD_DIR "/config", buf, sizeof(buf)) <= 0) return;
  for (line = strtok_r(buf, "\n", &save); line; line = strtok_r(NULL, "\n", &save)) {
    char copy[256], *s2;
    snprintf(copy, sizeof(copy), "%s", line);
    strtok_r(copy, " ", &s2); strtok_r(NULL, " ", &s2);   // the surface and the minutes
    while ((tok = strtok_r(NULL, " ", &s2)) != NULL) {
      char *c = strchr(tok, ':');
      if (!c) continue;
      *c = 0;
      k = wd_idx(tok);
      if (k >= 0 && !wd_sty[k][0]) snprintf(wd_sty[k], sizeof(wd_sty[k]), "%s", c + 1);
    }
  }
}
static int wd_is(const char *id, const char *style) { int k = wd_idx(id); return k >= 0 && !strcmp(wd_sty[k], style); }
static void wd_words(char *out, int max, int h, int m) {   // "ABOUT A QUARTER PAST SEVEN": to the nearest quarter
  static const char *hw[12] = { "TWELVE", "ONE", "TWO", "THREE", "FOUR", "FIVE", "SIX", "SEVEN", "EIGHT", "NINE", "TEN", "ELEVEN" };
  int q = (m + 7) / 15, hh = h;
  const char *about = m % 15 ? "ABOUT " : "";
  if (q == 4) { q = 0; hh = h + 1; }
  if (q == 0) snprintf(out, max, "%s%s O'CLOCK", about, hw[hh % 12]);
  else if (q == 1) snprintf(out, max, "%sA QUARTER PAST %s", about, hw[hh % 12]);
  else if (q == 2) snprintf(out, max, "%sHALF PAST %s", about, hw[hh % 12]);
  else snprintf(out, max, "%sA QUARTER TO %s", about, hw[(hh + 1) % 12]);
}
static const char *wd_part(int h) {
  return h < 5 ? "NIGHT" : h < 9 ? "EARLY MORNING" : h < 12 ? "MORNING" : h < 14 ? "NOON" : h < 18 ? "AFTERNOON" : h < 22 ? "EVENING" : "NIGHT";
}
static void wd_make(void) {
  static char buf[8000];
  char line[160];
  struct stat st;
  long now = (long)time(NULL);
  int h, m, v, a, b, c, d, e, f, n;
  char *p;
  wd_hm(now, &h, &m);
  wd_load_styles();
  { static const char *dn[] = { "SUN", "MON", "TUE", "WED", "THU", "FRI", "SAT" }, *mn[] = { "JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC" };
    time_t tt = (time_t)now; struct tm *tm = localtime(&tt);
    char date[24];
    snprintf(date, sizeof(date), "%s %d %s", tm ? dn[tm->tm_wday] : "", tm ? tm->tm_mday : 0, tm ? mn[tm->tm_mon] : "");
    if (wd_is("clock", "words")) { wd_words(line, sizeof(line) - 24, h, m); snprintf(line + strlen(line), sizeof(line) - strlen(line), "  %s", date); }
    else if (wd_is("clock", "part")) snprintf(line, sizeof(line), "%s  %s", wd_part(h), date);
    else snprintf(line, sizeof(line), "%02d:%02d %s", h, m, date);
    wd_put("clock", line); }
  v = wd_battery();
  if (v >= 0) { snprintf(line, sizeof(line), "BATTERY %d %%", v); wd_put("battery", line); }
  if (wd_read("vfs/app_card/PALM/Weather/now", buf, sizeof(buf)) > 0 && sscanf(buf, "%d %d %d %d %d %d", &a, &b, &c, &d, &e, &f) == 6) {   // code temp max min rain-hour fetched
    if (wd_is("weather", "number")) snprintf(line, sizeof(line), "%d C", b);
    else if (wd_is("weather", "today")) snprintf(line, sizeof(line), "TODAY %d C  HIGH %d  LOW %d", b, c, d);
    else {
      snprintf(line, sizeof(line), "WEATHER %d C  %d / %d", b, c, d);
      if (e >= 0) snprintf(line + strlen(line), sizeof(line) - strlen(line), "  RAIN %d H", e);
    }
    if (wd_is("weather", "matters") && !(e >= 0 || b <= 0 || b >= 30)) line[0] = 0;   // only rain, frost or heat
    wd_put("weather", line);
  } else wd_put("weather", "");
  line[0] = 0;
  if (stat("vfs/app_card/PALM/Departures/quiet", &st) != 0) {
    if (!wd_transit_from("vfs/app_card/PALM/Departures/trip_next", line, sizeof(line), 1)) { line[0] = 0; wd_transit_from("vfs/app_card/PALM/Departures/trip_next.off", line, sizeof(line), 0); }
  }
  if (wd_is("transit", "one") && (p = strstr(line, "  there")) != NULL) *p = 0;
  if (wd_is("transit", "matters") && !strstr(line, " +") && !strstr(line, "cancelled")) line[0] = 0;   // only when late or cancelled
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
    int needs = 0, running = 0, pct = -1, nd = 0;
    char dots[16] = "";
    for (p = buf; p && *p; p = strchr(p, '\n') ? strchr(p, '\n') + 1 : NULL) {
      if (!strncmp(p, "s|", 2)) { char *q = strchr(p + 2, '|'); if (q) { if (!strncmp(q + 1, "needs", 5)) needs++; else if (!strncmp(q + 1, "running", 7)) running++;
        if (nd < 12) dots[nd++] = !strncmp(q + 1, "needs", 5) ? '*' : !strncmp(q + 1, "running", 7) ? 'o' : '-'; dots[nd] = 0; } }
      else if (!strncmp(p, "u|", 2) && pct < 0) { char *q = strchr(p + 2, '|'); if (q) pct = atoi(q + 1); }
    }
    if (wd_is("claude", "dots")) snprintf(line, sizeof(line), "AGENTS %s", nd ? dots : "-");
    else if (wd_is("claude", "number")) { if (needs) snprintf(line, sizeof(line), "AGENTS %d", needs); }
    else {
      if (needs) snprintf(line, sizeof(line), needs == 1 ? "AGENTS 1 NEEDS YOU" : "AGENTS %d NEED YOU", needs);
      else if (running) snprintf(line, sizeof(line), "AGENTS %d RUNNING", running);
      else snprintf(line, sizeof(line), "AGENTS IDLE");
      if (pct >= 0) snprintf(line + strlen(line), sizeof(line) - strlen(line), "  USED %d %%", pct);
      if (stat("vfs/app_card/PALM/Claude/feed.txt", &st) == 0 && now - st.st_mtime > 3600) strcat(line, "  (OLD)");
      if (wd_is("claude", "needs") && !needs) line[0] = 0;   // only when one waits for you
    }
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
      while ((tok = strtok_r(NULL, " ", &s2)) != NULL && n < max) { char *cs; snprintf(ids[n], 16, "%s", tok); if ((cs = strchr(ids[n], ':')) != NULL) *cs = 0; n++; }
    }
  }
  return n;
}
