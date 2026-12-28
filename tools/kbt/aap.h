// AirPods: what Apple's own accessory protocol tells and takes, on L2CAP channel 0x1001, which we open ourselves
// once the link is encrypted. The bytes are those described by the LibrePods project (docs/AAP Definitions.md,
// GPL-3.0, github.com/librepods-org/librepods); the code is ours. Read: battery of each bud and the case, which
// buds are in the ears, the listening mode, conversational awareness. Set: mode and awareness, which the AirPods
// themselves keep (an iPhone sees the change too). Taking a bud out pauses the Audio app, putting it back resumes.
static struct {
  chan_t *c;
  int asked, level[3], charge[3], mode, aware, ear[2];   // level and charge: left, right, case; -1: not told yet
  int paused;                                            // how many buds were in when we paused the music; 0: we did not
  uint8_t seen[32];                                      // message kinds already logged as unknown
} aap;

static int aap_auto(void) {   // unless DIR/noautopause is there
  char path[300];
  snprintf(path, sizeof(path), "%s/noautopause", dir);
  return access(path, F_OK) != 0;
}
static void aap_reset(chan_t *c) {
  memset(&aap, 0, sizeof(aap));
  aap.c = c;
  for (int i = 0; i < 3; i++) aap.level[i] = aap.charge[i] = -1;
  aap.mode = aap.aware = aap.ear[0] = aap.ear[1] = -1;
  dirty = 1;
}
static void aap_open(chan_t *c) {
  static const uint8_t hello[16] = { 0, 0, 4, 0, 1, 0, 2 };
  aap_reset(c);
  l2_send(c->l, c->dcid, hello, sizeof(hello));
}
static void aap_closed(chan_t *c) { if (aap.c == c) aap_reset(NULL); }

static void aap_ears(int first, int second) {   // 0: in the ear (1 out, 2 in the case, 3 seen for one that is away)
  int was = (aap.ear[0] == 0) + (aap.ear[1] == 0), known = aap.ear[0] >= 0;
  aap.ear[0] = first; aap.ear[1] = second;
  dirty = 1;
  int in = (first == 0) + (second == 0);
  if (!known || in == was || !av.l || !aap.c || av.l != aap.c->l) return;   // only when the music goes to them
  char now[32];
  audio_file("now", now, sizeof(now));
  if (in < was && aap_auto() && !strncmp(now, "state: play", 11)) { audio_line(NULL, "pause"); aap.paused = was; }
  else if (aap.paused && in >= aap.paused) {
    if (!strncmp(now, "state: pause", 12)) audio_line(NULL, "resume");   // not if it was stopped meanwhile
    aap.paused = 0;
  }
}
static void on_aap(chan_t *c, const uint8_t *d, int n) {
  if (aap.c != c) return;
  // As LibrePods does it: after their answer to the greeting, say what we can take, then ask to be told what
  // changes. Once more when they confirm the first of these, if no battery has come by then.
  static const uint8_t can[14] = { 4, 0, 4, 0, 0x4d, 0, 0xd7 };
  static const uint8_t tell[11] = { 4, 0, 4, 0, 0x0f, 0, 0xff, 0xff, 0xff, 0xff, 0xff };
  if (!aap.asked) {
    l2_send(c->l, c->dcid, can, sizeof(can));
    l2_send(c->l, c->dcid, tell, sizeof(tell));
    aap.asked = 1;
    say("airpods: talking");
  } else if (aap.asked == 1 && n >= 6 && d[0] == 4 && d[4] == 0x2b && aap.level[0] < 0 && aap.level[1] < 0) {
    l2_send(c->l, c->dcid, tell, sizeof(tell));
    aap.asked = 2;
  }
  if (n < 7 || d[0] != 4 || d[2] != 4) return;
  int what = d[4];
  if (what == 0x04 || what == 0x06 || what == 0x09) {   // the few short reports, as they came: for firmware the notes do not cover
    char hex[3 * 24 + 1];
    for (int i = 0; i < n && i < 24; i++) sprintf(hex + 3 * i, " %02x", d[i]);
    say("airpods:%s", hex);
  }
  if (what == 0x04) {
    for (int i = 0; i < d[6] && 7 + 5 * i + 5 <= n; i++) {
      const uint8_t *b = d + 7 + 5 * i;   // part, 1, percent, status, 1
      int part = b[0] == 4 ? 0 : b[0] == 2 ? 1 : b[0] == 8 ? 2 : -1;
      if (part < 0 || b[3] == 4) { if (part >= 0) aap.level[part] = aap.charge[part] = -1; continue; }   // 4: not there
      aap.level[part] = b[2] > 100 ? -1 : b[2];
      aap.charge[part] = b[3] == 1;
    }
    dirty = 1;
  } else if (what == 0x06 && n >= 8) {
    aap_ears(d[6], d[7]);
  } else if (what == 0x09 && d[6] == 0x0d && n >= 8) {
    aap.mode = d[7]; dirty = 1;
  } else if (what == 0x09 && d[6] == 0x28 && n >= 8) {
    aap.aware = d[7] == 1; dirty = 1;
  } else if (what != 0x09 && !(aap.seen[what / 8] >> what % 8 & 1)) {
    aap.seen[what / 8] |= 1 << what % 8;
    say("airpods: message %02x, %d bytes", what, n);
  }
}
// "aap anc 1|2|3" (off, noise cancelling, transparency), "aap aware 0|1", "aap auto 0|1"
static void aap_command(const char *arg) {
  char what[8];
  int v;
  if (sscanf(arg, "%7s %d", what, &v) != 2) return;
  if (!strcmp(what, "auto") && (v == 0 || v == 1)) {
    char path[300];
    snprintf(path, sizeof(path), "%s/noautopause", dir);
    if (v) unlink(path); else { FILE *f = fopen(path, "w"); if (f) fclose(f); aap.paused = 0; }
    dirty = 1;
    return;
  }
  int id = !strcmp(what, "anc") && v >= 1 && v <= 3 ? 0x0d : !strcmp(what, "aware") && (v == 0 || v == 1) ? 0x28 : 0;
  if (!id || !aap.c || aap.c->state != 4) return;
  uint8_t p[11] = { 4, 0, 4, 0, 9, 0, id, id == 0x28 ? (v ? 1 : 2) : v };
  l2_send(aap.c->l, aap.c->dcid, p, sizeof(p));
}
static void aap_state_write(FILE *f) {   // ap|address|left|charging|right|charging|case|charging|mode|aware|ear|ear|autopause
  char a[18];
  if (!aap.c || !aap.asked) return;
  addr_str(aap.c->l->addr, a);
  fprintf(f, "ap|%s|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d|%d\n", a, aap.level[0], aap.charge[0], aap.level[1], aap.charge[1],
          aap.level[2], aap.charge[2], aap.mode, aap.aware, aap.ear[0], aap.ear[1], aap_auto());
}
