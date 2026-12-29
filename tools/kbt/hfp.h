// Calls: the Kindle as the "phone" of the connected speaker or headset (hands-free profile, audio gateway), on the
// link the music already uses, so nothing is disconnected and the keyboard stays. The voice itself goes through the
// kernel module btcvsd_raw (/dev/btcvsd, CVSD, 8 kHz); the chip is only told to open the voice link.
//   ctl "call MIC SPK [HEARD]"   MIC is written, SPK read: 8 kHz, 16 bit, mono (FIFOs or files). With HEARD (for
//                        talking with a program): each thing said appears as that file, once the speaker pauses.
//   ctl "hangup"
//   DIR/call             "starting", "up", "failed: why" or "off"
// What is written to the music pipe during a call (dial and ringing tones) is mixed into the call.
// Included once, by kbt.c.

enum { C_OFF, C_SDP, C_MUX, C_PN, C_DLC, C_AT, C_SCO, C_UP, C_BATT };
// The same link without a call: headsets and speakers tell their battery over it, in one of two ways (the hands-free
// profile's indicator 2, 0 to 100, or Apple's extension, 0 to 9). It is opened once after connecting and left open.
static struct {
  int state, channel, dlci, credits, given, sco_try, ciev, level_peak, batt_only;
  uint16_t sco;
  link_t *l;
  uint32_t until, level_at;
  int mic_fd, spk_fd, voice_fd;
  cvsd_t dec, enc;
  char at[128];
  int atn, spk_pipe;
  char heard[128];
} call = { .mic_fd = -1, .spk_fd = -1, .voice_fd = -1 };

static struct { uint8_t addr[6]; int level; } bat[4];   // what was told last, for the devices connected now
static void bat_set(const uint8_t *addr, int level) {
  int free_at = -1;
  if (level < 0 || level > 100) return;
  for (int i = 0; i < 4; i++) {
    if (bat[i].level && !memcmp(bat[i].addr, addr, 6)) { free_at = i; break; }
    if (!bat[i].level && free_at < 0) free_at = i;
  }
  if (free_at < 0) return;
  memcpy(bat[free_at].addr, addr, 6); bat[free_at].level = level + 1; dirty = 1;   // 0 = empty slot
  say("battery: %d percent", level);
}
static void bat_forget(const uint8_t *addr) { for (int i = 0; i < 4; i++) if (!memcmp(bat[i].addr, addr, 6)) { bat[i].level = 0; dirty = 1; } }
static void bat_state_write(FILE *f) {   // bat|address|percent
  char a[18];
  for (int i = 0; i < 4; i++) if (bat[i].level) { addr_str(bat[i].addr, a); fprintf(f, "bat|%s|%d\n", a, bat[i].level - 1); }
}

static void call_status(const char *s) {
  char path[256];
  snprintf(path, sizeof(path), "%s/call", dir);
  FILE *f = fopen(path, "w");
  if (f) { fprintf(f, "%s\n", s); fclose(f); }
  say("call: %s", s);
}

// ---- cut the microphone into utterances ----
#define SPEECH 8000
static struct { int16_t pcm[20 * SPEECH], block[160]; int len, loud, quiet, block_len, talking, since_up, spk_quiet; } utt;   // 20 s at most

static void utt_reset(void) { utt.talking = utt.len = utt.loud = utt.quiet = utt.block_len = 0; }
static void utt_block(void) {
  int max = 0;
  for (int i = 0; i < 160; i++) if (abs(utt.block[i]) > max) max = abs(utt.block[i]);
  int loud = max > 1200;   // about -29 dB; a headset sends pure silence between words
  if (!utt.talking) {      // keep the last 300 ms, so the first sound isn't cut off
    int keep = 3 * SPEECH / 10;
    if (utt.len >= keep) { memmove(utt.pcm, utt.pcm + 160, (utt.len - 160) * 2); utt.len -= 160; }
  }
  memcpy(utt.pcm + utt.len, utt.block, sizeof(utt.block));
  utt.len += 160;
  if (loud) { utt.talking = 1; utt.loud += 160; utt.quiet = 0; }
  else if (utt.talking) utt.quiet += 160;
  if (!utt.talking || (utt.quiet < 12 * SPEECH / 10 && utt.len + 160 <= 20 * SPEECH)) return;
  if (utt.loud >= SPEECH / 4) {   // shorter than that is a click or a cough
    char tmp[140];
    snprintf(tmp, sizeof(tmp), "%s.new", call.heard);
    int fd = open(tmp, O_WRONLY | O_CREAT | O_TRUNC, 0600);
    if (fd >= 0) { int ok = write(fd, utt.pcm, utt.len * 2) == utt.len * 2; close(fd); if (ok) rename(tmp, call.heard); }
  }
  utt_reset();
}
static void utt_listen(const int16_t *pcm, int samples) {
  utt.since_up += samples;
  // not the click at the start, not our own voice, not while the last one is still being answered
  if (utt.since_up < 3 * SPEECH / 2 || utt.spk_quiet < 4 * SPEECH / 10 || access(call.heard, F_OK) == 0) { utt_reset(); return; }
  for (int i = 0; i < samples; i++) {
    utt.block[utt.block_len++] = pcm[i];
    if (utt.block_len == 160) { utt_block(); utt.block_len = 0; }
  }
}

// ---- RFCOMM, as far as one hands-free channel needs it ----
static uint8_t rfc_fcs(const uint8_t *p, int n) {
  uint8_t crc = 0xff;
  for (int i = 0; i < n; i++) { crc ^= p[i]; for (int b = 0; b < 8; b++) crc = crc & 1 ? crc >> 1 ^ 0xe0 : crc >> 1; }
  return 0xff - crc;
}
static void rfc_send(int dlci, uint8_t control, int credits, const void *data, int n) {
  chan_t *c = chan_of(call.l, PSM_RFCOMM, 0);
  uint8_t p[160];
  int k = 3;
  if (!c || n > 127) return;
  p[0] = dlci << 2 | 3;   // we started the session: C/R set
  p[1] = control;
  p[2] = n << 1 | 1;
  if (control == 0xff) p[k++] = credits;
  if (n) { memcpy(p + k, data, n); k += n; }
  p[k] = rfc_fcs(p, (control & 0xef) == 0xef ? 2 : 3);
  l2_send(call.l, c->dcid, p, k + 1);
}
static void rfc_mux(uint8_t type, const uint8_t *d, int n) {
  uint8_t p[16] = { type, n << 1 | 1 };
  memcpy(p + 2, d, n);
  rfc_send(0, 0xef, 0, p, n + 2);
}
static void at_send(const char *fmt, ...) {
  char line[120], out[126];   // one frame for an answer and its OK: the headset gave us only a few credits
  va_list ap;
  va_start(ap, fmt); vsnprintf(line, sizeof(line), fmt, ap); va_end(ap);
  int n = snprintf(out, sizeof(out), "\r\n%s\r\n", line);
  if (call.credits > 0) call.credits--;
  rfc_send(call.dlci, 0xef, 0, out, n);
}

static void call_end(const char *why);

// the voice link's settings, as the hands-free profile names them: S4, then S1, then plain SCO (HV3)
static const struct { uint16_t latency; uint8_t retransmit; uint16_t packets; } sco_ways[] = {
  { 0x000c, 0x02, 0x0380 }, { 0x0007, 0x01, 0x03c8 }, { 0xffff, 0xff, 0x03c4 },
};
static void sco_setup(void) {
  uint8_t p[17] = { 0 };
  // handle, 8000 bytes a second each way, latency, voice setting (CVSD), retransmission, packet types
  put16(p, call.l->handle); put16(p + 2, 8000); put16(p + 6, 8000);
  put16(p + 10, sco_ways[call.sco_try].latency); put16(p + 12, 0x0060); p[14] = sco_ways[call.sco_try].retransmit;
  put16(p + 15, sco_ways[call.sco_try].packets);
  call.state = C_SCO; call.until = now_ms() + 6000;
  cmd(0x0428, p, 17);
}

// ---- what the headset says ----
static void at_line(const char *s) {
  say("call: heard %.*s", (int)strcspn(s, "=?"), s);   // the command's name only: never a number
  if (!strncmp(s, "AT+BRSF=", 8)) at_send(call.batt_only ? "+BRSF: 1024\r\n\r\nOK" : "+BRSF: 0\r\n\r\nOK");   // 1024: we take indicators
  else if (!strncmp(s, "AT+BIND=?", 9)) at_send("+BIND: (2)\r\n\r\nOK");
  else if (!strncmp(s, "AT+BIND?", 8)) at_send("+BIND: 2,1\r\n\r\nOK");
  else if (!strncmp(s, "AT+BIEV=2,", 10)) { bat_set(call.l->addr, atoi(s + 10)); at_send("OK"); }
  else if (!strncmp(s, "AT+XAPL=", 8)) at_send("+XAPL=iPhone,2\r\n\r\nOK");
  else if (!strncmp(s, "AT+IPHONEACCEV=", 15)) {   // count, then pairs of key and value; key 1 is the battery
    const char *q = strchr(s + 15, ',');
    for (int k = atoi(s + 15); q && k > 0; k--) {
      int key = atoi(q + 1);
      if (!(q = strchr(q + 1, ','))) break;
      if (key == 1) bat_set(call.l->addr, (atoi(q + 1) + 1) * 10);
      q = strchr(q + 1, ',');
    }
    at_send("OK");
  }
  else if (!strncmp(s, "AT+XEVENT=BATTERY,", 18)) {   // Plantronics and others, as Android reads it: level,levels; the level counts from 0
    int v = atoi(s + 18), of = 0;
    const char *q = strchr(s + 18, ',');
    if (q) of = atoi(q + 1);
    if (of > 1 && v >= 0 && v < of) bat_set(call.l->addr, v * 100 / (of - 1));
    at_send("OK");
  }
  else if (!strncmp(s, "AT+CIND=?", 9)) {
    at_send("+CIND: (\"service\",(0,1)),(\"call\",(0,1)),(\"callsetup\",(0-3))\r\n\r\nOK");
  } else if (!strncmp(s, "AT+CIND?", 8)) at_send("+CIND: 1,0,0\r\n\r\nOK");
  else if (!strncmp(s, "AT+CMER=", 8)) {
    at_send("OK");
    if (call.state != C_AT) return;
    if (call.batt_only) call.state = C_BATT;   // that is all: no call, no voice link
    else { at_send("+CIEV: 2,1"); sco_setup(); }   // the link is ready: a call is on, open the voice
  } else if (!strncmp(s, "AT+CHUP", 7)) { at_send("OK"); call_end("the headset hung up"); }
  else at_send("OK");
}

static void rfc_data(const uint8_t *d, int n) {
  if (n < 4 || call.state == C_OFF) return;
  int dlci = d[0] >> 2, control = d[1], len = d[2] >> 1, k = 3;
  if ((control & 0xef) != 0xef) say("call: rfcomm %02x on %d, step %d", control, dlci, call.state);
  if (!(d[2] & 1)) { len |= d[3] << 7; k = 4; }
  if (control == 0x73) {   // UA: what we asked to open is open
    if (dlci == 0 && call.state == C_MUX) {
      uint8_t pn[8] = { call.dlci, 0xf0, 0, 0, 127, 0, 0, 7 };
      call.state = C_PN; rfc_mux(0x83, pn, 8);
    } else if (dlci == call.dlci && call.state == C_DLC) {
      uint8_t msc[2] = { call.dlci << 2 | 3, 0x8d };
      rfc_mux(0xe3, msc, 2);
      rfc_send(call.dlci, 0xff, 24, NULL, 0);   // more credits right away, as phones do: some headsets say nothing until then
      call.state = C_AT; call.until = now_ms() + 8000;
    }
    return;
  }
  if (control == 0x1f || control == 0x0f) { if (dlci == call.dlci || dlci == 0) call_end("refused the hands-free link"); return; }
  if ((control & 0xef) == 0x43) { uint8_t ua[4] = { dlci << 2 | 1, 0x73, 1 }; chan_t *c = chan_of(call.l, PSM_RFCOMM, 0); ua[3] = rfc_fcs(ua, 3); if (c) l2_send(call.l, c->dcid, ua, 4); call_end("the headset closed the link"); return; }
  if ((control & 0xef) != 0xef) return;
  if (control & 0x10) { call.credits += d[k]; k++; }
  if (k + len > n) return;
  if (call.batt_only && call.state != C_BATT && len) say("call: %d bytes on %d, first %02x, step %d", len, dlci, dlci ? 0 : d[k], call.state);
  const uint8_t *p = d + k;
  if (dlci == 0) {
    if (len < 2) return;
    int type = p[0], m = p[1] >> 1;
    if (m + 2 > len) return;
    if (type == 0x81 && call.state == C_PN && m >= 8) {   // parameters agreed
      call.credits = p[9] & 7;
      call.state = C_DLC; rfc_send(call.dlci, 0x3f, 0, NULL, 0);
    } else if (type == 0xe3 && m >= 2) rfc_mux(0xe1, p + 2, m);   // modem status: the same back
    return;
  }
  if (dlci != call.dlci) return;
  for (int i = 0; i < len; i++) {
    if (p[i] == '\r') { call.at[call.atn] = 0; if (call.atn) at_line(call.at); call.atn = 0; }
    else if (p[i] != '\n' && call.atn < (int)sizeof(call.at) - 1) call.at[call.atn++] = p[i];
  }
  if (len && ++call.given >= 4 && call.state != C_OFF) { rfc_send(call.dlci, 0xff, call.given, NULL, 0); call.given = 0; }
}

// ---- which RFCOMM channel the headset listens on ----
static void call_sdp_ask(chan_t *c) {
  // ServiceSearchAttributeRequest: class Handsfree, attribute ProtocolDescriptorList
  static const uint8_t q[] = { 0x06, 0x00, 0x01, 0x00, 0x0d, 0x35, 0x03, 0x19, 0x11, 0x1e, 0x03, 0xf0, 0x35, 0x03, 0x09, 0x00, 0x04, 0x00 };
  l2_send(c->l, c->dcid, q, sizeof(q));
}
static void call_sdp_answer(chan_t *c, const uint8_t *d, int n) {
  if (call.state != C_SDP || n < 8 || d[0] != 0x07) return;
  call.channel = 0;
  for (int i = 5; i + 4 < n; i++) if (d[i] == 0x19 && d[i + 1] == 0x00 && d[i + 2] == 0x03 && d[i + 3] == 0x08) { call.channel = d[i + 4]; break; }
  uint8_t bye[4];
  put16(bye, c->dcid); put16(bye + 2, c->scid);
  sig(c->l, 6, next_id++, bye, 4); c->used = 0;
  if (!call.channel) { call_end("it has no hands-free service"); return; }
  say("call: hands-free on channel %d", call.channel);
  call.dlci = call.channel << 1;
  call.state = C_MUX; call.until = now_ms() + 8000;
  l2_connect(call.l, PSM_RFCOMM, 0);
}

static void call_close(void);
static void call_start(const char *mic, const char *spk, const char *heard) {
  if (call.state != C_OFF && !call.batt_only) return;
  if (call.state != C_OFF) { call_close(); call.batt_only = 0; }   // the battery's link gives way to the call
  if (!av.l || !av.l->used || !av.l->encrypted) { call_status("failed: no speaker or headset is connected"); return; }
  const char *test = getenv("KBT_SCO");
  if (test) {
    struct sockaddr_un u = { .sun_family = AF_UNIX };
    snprintf(u.sun_path, sizeof(u.sun_path), "%s", test);
    call.voice_fd = socket(AF_UNIX, SOCK_STREAM, 0);
    if (call.voice_fd >= 0 && connect(call.voice_fd, (struct sockaddr *)&u, sizeof(u))) { close(call.voice_fd); call.voice_fd = -1; }
    if (call.voice_fd >= 0) fcntl(call.voice_fd, F_SETFL, O_NONBLOCK);
  } else call.voice_fd = open("/dev/btcvsd", O_RDWR | O_NONBLOCK);   // before the link: this turns its interrupt on
  if (call.voice_fd < 0) { call_status("failed: no voice device (btcvsd_raw)"); return; }
  struct stat st;
  call.mic_fd = open(mic, O_RDWR | O_NONBLOCK | O_CREAT | O_TRUNC, 0600);
  if (call.mic_fd >= 0 && !fstat(call.mic_fd, &st) && S_ISFIFO(st.st_mode)) fcntl(call.mic_fd, 1031 /* F_SETPIPE_SZ */, 4096);   // no seconds of delay
  call.spk_fd = open(spk, O_RDWR | O_NONBLOCK);
  call.spk_pipe = call.spk_fd >= 0 && !fstat(call.spk_fd, &st) && S_ISFIFO(st.st_mode);
  snprintf(call.heard, sizeof(call.heard), "%s", heard ? heard : "");
  if (heard) unlink(call.heard);
  utt_reset(); utt.since_up = 0; utt.spk_quiet = SPEECH;
  cvsd_init(&call.dec); cvsd_init(&call.enc);
  call.l = av.l; call.sco = 0; call.sco_try = 0; call.credits = call.given = call.atn = 0;
  call.state = C_SDP; call.until = now_ms() + 8000;
  call_status("starting");
  if (av.state == 4 || av.state == 3) { uint8_t s = av.remote_seid << 2; av.state = 5; av.quiet_ms = 0; avdtp_cmd(9, &s, 1); }   // the music waits
  xm_close();   // one RFCOMM session to a headset: the call goes first
  l2_connect(call.l, PSM_SDP, 0);
}

static void call_close(void) {   // everything but the status
  if (call.sco) cmd_handle(0x0406, call.sco, 0x13);
  if (call.l && call.l->used) {
    chan_t *c = chan_of(call.l, PSM_RFCOMM, 0);
    if (c && c->state == 4) {
      uint8_t bye[4];
      rfc_send(call.dlci, 0x53, 0, NULL, 0);
      rfc_send(0, 0x53, 0, NULL, 0);
      put16(bye, c->dcid); put16(bye + 2, c->scid);
      sig(call.l, 6, next_id++, bye, 4);
    }
    if (c) c->used = 0;
  }
  if (call.voice_fd >= 0) close(call.voice_fd);
  if (call.mic_fd >= 0) close(call.mic_fd);
  if (call.spk_fd >= 0) close(call.spk_fd);
  call.voice_fd = call.mic_fd = call.spk_fd = -1;
  call.sco = 0; call.l = NULL; call.state = C_OFF;
  unlink("/tmp/btvoice.level");
}
static void call_end(const char *why) {
  char s[96];
  if (call.state == C_OFF) return;
  snprintf(s, sizeof(s), "%s%s", why ? "failed: " : "off", why ? why : "");
  int quiet = call.batt_only;
  call_close();
  call.batt_only = 0;
  if (quiet) say("battery: %s", why ? why : "closed");
  else call_status(s);
}

// a few seconds after a speaker or headset is there: ask it to tell us its battery. One that stays silent (it may still be
// settling down after connecting) is asked again half a minute and two minutes later.
static int bat_known(const uint8_t *addr) { for (int i = 0; i < 4; i++) if (bat[i].level && !memcmp(bat[i].addr, addr, 6)) return 1; return 0; }
static int xm_is_buds(const char *name);
static void batt_tick(void) {
  static link_t *seen;
  static uint32_t at;
  static int tries;
  uint32_t now = now_ms();
  link_t *l = av.l && av.l->used && av.l->encrypted && av.state >= 2 ? av.l : NULL;
  if (l != seen) { seen = l; at = now + 3000; tries = 0; }
  if (!l || tries >= 3 || call.state != C_OFF || (int32_t)(now - at) < 0 || (tries && bat_known(l->addr))) return;
  dev_t_ *d = dev_find(l->addr);
  tries++; at = now + (tries == 1 ? 30000 : 120000);
  if (!d || xm_is_buds(d->name) || (aap.c && aap.c->l == l && (aap.level[0] >= 0 || aap.level[1] >= 0))) return;   // those tell it their own way
  call.batt_only = 1; call.l = l; call.sco = 0; call.credits = call.given = call.atn = 0;
  call.state = C_SDP; call.until = now + 8000;
  say("battery: asking %s over hands-free", d->name);
  l2_connect(l, PSM_SDP, 0);
}

// the chip's answer about the voice link
static void call_sco_failed(int why) {
  say("call: voice link try %d failed (%d)", call.sco_try + 1, why);
  if (++call.sco_try < 3) sco_setup();
  else call_end("voice link refused");
}
static void call_sco_complete(const uint8_t *p) {
  if (call.state != C_SCO || !call.l || memcmp(p + 3, call.l->addr, 6)) return;
  if (p[0]) { call_sco_failed(p[0]); return; }
  call.sco = le16(p + 1) & 0x0fff;
  call.state = C_UP;
  call_status("up");
}

// music pipe (44.1 kHz stereo) into n samples at 8 kHz: the tones played while a call is being set up or runs
static void tones_into(int16_t *pcm, int n) {
  static int16_t in[2 * 2700];
  int want = n * 441 / 80;
  if (want > 2700) want = 2700;
  int got = audio_fd >= 0 ? read(audio_fd, in, want * 4) : 0;
  if (got <= 0) return;
  got /= 4;
  for (int i = 0; i < n; i++) {
    int j = i * 441 / 80;
    if (j >= got) break;
    int v = pcm[i] + (((in[2 * j] + in[2 * j + 1]) / 2 * volume) >> 8);
    pcm[i] = v > 32767 ? 32767 : v < -32768 ? -32768 : v;
  }
}

// for every byte of voice that arrives one goes out, so both directions keep the headset's pace
static void call_voice(void) {
  uint8_t in[480], out[480];
  int16_t pcm[480];
  int n = read(call.voice_fd, in, sizeof(in));
  if (n <= 0) return;
  int samples = cvsd_decode(&call.dec, in, n, pcm);
  for (int i = 0; i < samples; i++) if (abs(pcm[i]) > call.level_peak) call.level_peak = abs(pcm[i]);
  if (call.mic_fd >= 0 && samples && write(call.mic_fd, pcm, samples * 2) < 0 && errno != EAGAIN) { close(call.mic_fd); call.mic_fd = -1; }
  if (call.heard[0] && samples) utt_listen(pcm, samples);
  int waiting = 0;   // never more than 100 ms of the far end waiting (of a live one: not of a file or an answer)
  while (call.spk_pipe && !call.heard[0] && ioctl(call.spk_fd, FIONREAD, &waiting) == 0 && waiting > 1600) if (read(call.spk_fd, pcm, sizeof(pcm)) <= 0) break;
  memset(pcm, 0, n * 2);
  int got = call.spk_fd >= 0 ? read(call.spk_fd, pcm, n * 2) : 0;
  if (got > 0) utt.spk_quiet = 0;
  else if (utt.spk_quiet < SPEECH) utt.spk_quiet += n;
  audio_volume();
  tones_into(pcm, n);
  cvsd_encode(&call.enc, pcm, n, out);
  if (write(call.voice_fd, out, n) < 0 && errno != EAGAIN) call_end("voice write");
}

static void call_tick(void) {
  if (call.state == C_OFF) return;
  if (call.state != C_UP && call.state != C_BATT && (int32_t)(now_ms() - call.until) > 0) { call_end(call.state == C_AT ? "the headset did not finish the hands-free link" : "no answer from the headset"); return; }
  if (call.state != C_UP) return;
  if ((int32_t)(now_ms() - call.level_at) >= 0) {   // 0..10, for the level meter of the Phone app
    int level = call.level_peak ? (int)((20 * log10f(call.level_peak / 32768.0f) + 40) / 3.6f + 0.5f) : 0;
    call.level_peak = 0; call.level_at = now_ms() + 800;
    FILE *f = fopen("/tmp/btvoice.level.new", "w");
    if (f) { fprintf(f, "%d\n", level < 0 ? 0 : level > 10 ? 10 : level); fclose(f); rename("/tmp/btvoice.level.new", "/tmp/btvoice.level"); }
  }
}
