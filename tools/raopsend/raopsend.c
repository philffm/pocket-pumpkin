// raopsend: play raw sound (16-bit little-endian stereo, stdin) on an AirPlay speaker that asks for no password and no
// encryption (classic AirPlay audio, "RAOP": shairport-sync and many speakers). Not for HomePod, Apple TV or Macs.
//   raopsend [-r 48000] [-v <dB -30..0>] [-f <file>] <host> <port>
//     -f: a file holding the volume as 0..100, looked at once a second (0 is mute)
//   raopsend -l          looks for speakers on the network: lines "address|port|name", only those without password
//                        and encryption
//   raopsend -b <type>   looks for any service, for example _home-assistant._tcp: "address|port|name"
// The sound goes out as Apple Lossless frames that are not compressed. It arrives about 2 seconds later.
// Build: cc -O2 -o raopsend raopsend.c        Kindle: zig cc -target arm-linux-musleabihf -Os -static -s ...
#include <arpa/inet.h>
#include <netdb.h>
#include <poll.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/socket.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>

#define FRAMES 352                 // sound frames in a packet
#define RATE 44100
#define LATENCY (2 * RATE)         // the speaker plays this far behind
#define KEEP 1024                  // packets kept for the speaker to ask again (8 s)
#define PKT (12 + 3 + FRAMES * 4 + 2)

static int tcp = -1, data = -1, ctrl = -1, timing = -1, cseq;
static struct sockaddr_storage peer; static socklen_t peerlen;
static char url[128], localIp[64], peerIp[64], session[64], instance[17];
static uint8_t ring[KEEP][PKT]; static int ringLen[KEEP]; static uint16_t ringSeq[KEEP];
static volatile sig_atomic_t stop;
static void onSignal(int s) { (void)s; stop = 1; }

static void die(const char *what) { fprintf(stderr, "raopsend: %s\n", what); exit(1); }
static void be16(uint8_t *p, uint16_t v) { p[0] = v >> 8; p[1] = v; }
static void be32(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static double mono(void) { struct timespec t; clock_gettime(CLOCK_MONOTONIC, &t); return t.tv_sec + t.tv_nsec / 1e9; }
static void ntp(uint8_t *p) {
  struct timeval t; gettimeofday(&t, NULL);
  be32(p, (uint32_t)t.tv_sec + 2208988800u); be32(p + 4, (uint32_t)(((uint64_t)t.tv_usec << 32) / 1000000));
}

// one request and its answer; the answer's headers are left in reply
static char reply[2048];
static int rtsp(const char *method, const char *headers, const char *type, const char *body) {
  char req[2048];
  int n = snprintf(req, sizeof(req), "%s %s RTSP/1.0\r\nCSeq: %d\r\nUser-Agent: raopsend\r\nClient-Instance: %s\r\nDACP-ID: %s\r\n%s",
                   method, url, ++cseq, instance, instance, headers);
  if (session[0]) n += snprintf(req + n, sizeof(req) - n, "Session: %s\r\n", session);
  if (body) n += snprintf(req + n, sizeof(req) - n, "Content-Type: %s\r\nContent-Length: %zu\r\n", type, strlen(body));
  n += snprintf(req + n, sizeof(req) - n, "\r\n%s", body ? body : "");
  if (n >= (int)sizeof(req) || send(tcp, req, n, 0) != n) return -1;
  int got = 0;
  struct pollfd f = { tcp, POLLIN, 0 };
  while (got < (int)sizeof(reply) - 1) {
    if (poll(&f, 1, 5000) <= 0) return -1;
    int r = recv(tcp, reply + got, sizeof(reply) - 1 - got, 0);
    if (r <= 0) return -1;
    got += r; reply[got] = 0;
    if (strstr(reply, "\r\n\r\n")) break;
  }
  int code = 0;
  sscanf(reply, "RTSP/1.0 %d", &code);
  return code;
}
static int replyPort(const char *name) { const char *p = strstr(reply, name); return p ? atoi(p + strlen(name)) : 0; }

static int udp(int *port) {
  int s = socket(peer.ss_family, SOCK_DGRAM, 0);
  struct sockaddr_storage a; socklen_t len = peerlen;
  memset(&a, 0, sizeof(a)); a.ss_family = peer.ss_family;
#ifdef __APPLE__
  a.ss_len = len;
#endif
  if (s < 0 || bind(s, (struct sockaddr *)&a, len) || getsockname(s, (struct sockaddr *)&a, &len)) die("no UDP socket");
  *port = ntohs(a.ss_family == AF_INET ? ((struct sockaddr_in *)&a)->sin_port : ((struct sockaddr_in6 *)&a)->sin6_port);
  return s;
}
static struct sockaddr_storage at(int port) {
  struct sockaddr_storage a = peer;
  if (a.ss_family == AF_INET) ((struct sockaddr_in *)&a)->sin_port = htons(port);
  else ((struct sockaddr_in6 *)&a)->sin6_port = htons(port);
  return a;
}

// what the speaker asks: the time, and packets it lost
static void serve(int ctrlPort) {
  uint8_t b[128], out[PKT + 4];
  struct sockaddr_storage from; socklen_t len = sizeof(from);
  ssize_t n;
  while ((n = recvfrom(timing, b, sizeof(b), MSG_DONTWAIT, (struct sockaddr *)&from, &len)) >= 32) {
    uint8_t r[32] = { 0x80, 0xd3, 0x00, 0x07 };
    memcpy(r + 8, b + 24, 8); ntp(r + 16); ntp(r + 24);
    sendto(timing, r, 32, 0, (struct sockaddr *)&from, len);
    len = sizeof(from);
  }
  while ((n = recv(ctrl, b, sizeof(b), MSG_DONTWAIT)) >= 8) {
    if ((b[1] & 0x7f) != 0x55) continue;
    uint16_t first = b[4] << 8 | b[5], count = b[6] << 8 | b[7];
    struct sockaddr_storage to = at(ctrlPort);
    for (int i = 0; i < count && i < KEEP; i++) {
      uint16_t q = first + i; int k = q % KEEP;
      if (!ringLen[k] || ringSeq[k] != q) continue;
      out[0] = 0x80; out[1] = 0xd6; be16(out + 2, 1); memcpy(out + 4, ring[k], ringLen[k]);
      sendto(ctrl, out, ringLen[k] + 4, 0, (struct sockaddr *)&to, peerlen);
    }
  }
}
static void syncPacket(int ctrlPort, uint32_t ts, int first) {
  uint8_t p[20] = { first ? 0x90 : 0x80, 0xd4, 0x00, 0x07 };
  struct sockaddr_storage to = at(ctrlPort);
  be32(p + 4, ts - LATENCY); ntp(p + 8); be32(p + 16, ts);
  sendto(ctrl, p, sizeof(p), 0, (struct sockaddr *)&to, peerlen);
}

// ------------------------------------------------------------------ looking for speakers (multicast DNS)
// A name in a packet, dots between the parts. Returns the place after it, -1 if the packet is broken. All of it is
// read from the network: every step is checked.
static int dnsName(const uint8_t *p, int len, int at, char *out, int max) {
  int end = -1, hops = 0, o = 0;
  while (at >= 0 && at < len) {
    int c = p[at];
    if (!c) { out[o] = 0; return end >= 0 ? end : at + 1; }
    if ((c & 0xc0) == 0xc0) {
      if (at + 1 >= len || ++hops > 16) return -1;
      if (end < 0) end = at + 2;
      at = (c & 0x3f) << 8 | p[at + 1];
      continue;
    }
    if (c > 63 || at + 1 + c > len || o + c + 2 > max) return -1;
    if (o) out[o++] = '.';
    memcpy(out + o, p + at + 1, c); o += c; at += 1 + c;
  }
  return -1;
}
typedef struct { char inst[256], target[256], ip[20]; int port, open; } Speaker;
typedef struct { char name[256], ip[20]; } Host;
static int list(const char *type) {   // NULL: speakers
  static Speaker sp[24]; static Host hosts[32]; static int nsp, nh;
  int s = socket(AF_INET, SOCK_DGRAM, 0);
  struct sockaddr_in to = { .sin_family = AF_INET, .sin_port = htons(5353) };
  inet_pton(AF_INET, "224.0.0.251", &to.sin_addr);
  uint8_t q[64] = { 0, 0, 0, 0, 0, 1 };
  int n = 12;
  char full[96], suffix[100];
  snprintf(full, sizeof(full), "%s.local", type ? type : "_raop._tcp");
  snprintf(suffix, sizeof(suffix), ".%s", full);
  for (const char *a = full; *a; ) {
    int l = strcspn(a, ".");
    if (l < 1 || l > 63 || n + l + 6 > (int)sizeof(q)) return 1;
    q[n++] = l; memcpy(q + n, a, l); n += l; a += l; if (*a == '.') a++;
  }
  q[n++] = 0; be16(q + n, 12); be16(q + n + 2, 0x8001); n += 4;   // PTR, "answer me directly"
  double end = mono() + 3, again = 0;
  while (mono() < end) {
    if (mono() >= again) { sendto(s, q, n, 0, (struct sockaddr *)&to, sizeof(to)); again = mono() + 1; }
    struct pollfd f = { s, POLLIN, 0 };
    if (poll(&f, 1, 200) <= 0) continue;
    uint8_t p[4096];
    int len = recv(s, p, sizeof(p), 0), at = 12;
    if (len < 12) continue;
    int questions = p[4] << 8 | p[5], records = (p[6] << 8 | p[7]) + (p[8] << 8 | p[9]) + (p[10] << 8 | p[11]);
    char name[256], other[256];
    while (questions-- > 0 && at >= 0) { at = dnsName(p, len, at, name, sizeof(name)); if (at >= 0) at += 4; }
    while (records-- > 0 && at >= 0 && at < len) {
      at = dnsName(p, len, at, name, sizeof(name));
      if (at < 0 || at + 10 > len) break;
      int type = p[at] << 8 | p[at + 1], size = p[at + 8] << 8 | p[at + 9];
      at += 10;
      if (at + size > len) break;
      if (type == 1 && size == 4 && nh < 32) {
        snprintf(hosts[nh].name, sizeof(hosts[nh].name), "%s", name);
        snprintf(hosts[nh].ip, sizeof(hosts[nh].ip), "%u.%u.%u.%u", p[at], p[at + 1], p[at + 2], p[at + 3]);
        nh++;
      } else if (type == 33 || type == 16) {   // SRV, TXT: of one speaker
        if (strstr(name, suffix)) {
          int i = 0;
          while (i < nsp && strcmp(sp[i].inst, name)) i++;
          if (i == nsp && nsp < 24) { snprintf(sp[i].inst, sizeof(sp[i].inst), "%s", name); sp[i].open = -1; nsp++; }
          if (i < nsp && type == 33 && size > 6 && dnsName(p, len, at + 6, other, sizeof(other)) >= 0) {
            sp[i].port = p[at + 4] << 8 | p[at + 5]; snprintf(sp[i].target, sizeof(sp[i].target), "%s", other);
          }
          if (i < nsp && type == 16) {
            int plain = 0, pw = 0, apple = 0;
            for (int k = at; k < at + size; k += p[k] + 1) {
              int l = p[k]; char kv[256];
              if (k + 1 + l > at + size) break;
              memcpy(kv, p + k + 1, l); kv[l] = 0;
              if (!strncmp(kv, "et=", 3)) plain = strchr(kv + 3, '0') != NULL;
              if (!strcmp(kv, "pw=true")) pw = 1;
              if (!strncmp(kv, "pk=", 3)) apple = 1;   // Macs, HomePod, Apple TV: they want a sign-in
            }
            sp[i].open = plain && !pw && !apple;
          }
        }
      }
      at += size;
    }
  }
  close(s);
  for (int i = 0; i < nsp; i++) {
    if ((!type && sp[i].open != 1) || !sp[i].port) continue;
    for (int k = 0; k < nh; k++) {
      if (strcmp(hosts[k].name, sp[i].target) || !strcmp(hosts[k].ip, "127.0.0.1")) continue;
      char *nm = strchr(sp[i].inst, '@'), *tail;
      nm = nm ? nm + 1 : sp[i].inst;
      if ((tail = strstr(nm, suffix)) != NULL) *tail = 0;
      for (char *c = nm; *c; c++) if (*c == '|' || (unsigned char)*c < 32) *c = ' ';   // it goes into a shell's line
      printf("%s|%d|%.60s\n", hosts[k].ip, sp[i].port, nm);
      break;
    }
  }
  return 0;
}
static double dbOf(int percent) { return percent <= 0 ? -144 : -30 + (percent > 100 ? 100 : percent) * 0.3; }
static int readVolume(const char *file) {
  FILE *f = fopen(file, "r"); int v = -1;
  if (f) { if (fscanf(f, "%d", &v) != 1) v = -1; fclose(f); }
  return v;
}

// ------------------------------------------------------------------ sound from stdin, at any rate
static int inRate = RATE, eofIn;
static int16_t inBuf[4096 * 2]; static int inHave; static double inPos;
static void fill(void) {   // without waiting for more than there is
  static uint8_t odd[4]; static int nodd;
  struct pollfd f = { 0, POLLIN, 0 };
  while (!eofIn && inHave < 2048 && poll(&f, 1, 0) > 0) {
    uint8_t raw[4096];
    memcpy(raw, odd, nodd);
    ssize_t r = read(0, raw + nodd, sizeof(raw) - nodd);
    if (r <= 0) { eofIn = 1; break; }
    int total = nodd + r, frames = total / 4;
    for (int i = 0; i < frames * 2; i++) inBuf[inHave * 2 + i] = (int16_t)(raw[i * 2] | raw[i * 2 + 1] << 8);
    inHave += frames; nodd = total - frames * 4; memcpy(odd, raw + frames * 4, nodd);
  }
}
// FRAMES frames at 44.1 kHz; silence where the input has nothing
static void take(int16_t *out) {
  double step = (double)inRate / RATE;
  for (int i = 0; i < FRAMES; i++) {
    if (inPos + 1 >= inHave) {
      int used = (int)inPos < inHave ? (int)inPos : inHave;
      memmove(inBuf, inBuf + used * 2, (inHave - used) * 4); inHave -= used; inPos -= used;
      fill();
    }
    int k = (int)inPos;
    if (k + 1 >= inHave) { out[i * 2] = out[i * 2 + 1] = 0; continue; }
    double w = inPos - k;
    for (int c = 0; c < 2; c++) out[i * 2 + c] = (int16_t)(inBuf[k * 2 + c] * (1 - w) + inBuf[k * 2 + 2 + c] * w);
    inPos += step;
  }
}
// an Apple Lossless frame that holds the samples as they are
static int alac(uint8_t *out, const int16_t *s) {
  uint32_t acc = 0; int bits = 0, n = 0;
#define PUT(v, c) do { acc = acc << (c) | (uint32_t)(v); bits += (c); while (bits >= 8) { bits -= 8; out[n++] = acc >> bits; } acc &= (1u << bits) - 1; } while (0)
  PUT(1, 3); PUT(0, 4); PUT(0, 8); PUT(0, 4); PUT(0, 1); PUT(0, 2); PUT(1, 1);   // stereo, full length, not compressed
  for (int i = 0; i < FRAMES * 2; i++) PUT((uint16_t)s[i], 16);
  PUT(7, 3);   // end
  if (bits) out[n++] = acc << (8 - bits);
  return n;
}

int main(int argc, char **argv) {
  double volume = -15;
  const char *volFile = NULL;
  int o, percent = -1;
  while ((o = getopt(argc, argv, "r:v:f:lb:")) != -1) {
    if (o == 'r') inRate = atoi(optarg); else if (o == 'v') volume = atof(optarg); else if (o == 'f') volFile = optarg;
    else if (o == 'l') return list(NULL); else if (o == 'b') return list(optarg); else die("usage: raopsend [-r rate] [-v dB] [-f file] host port");
  }
  if (volFile && (percent = readVolume(volFile)) >= 0) volume = dbOf(percent);
  if (argc - optind != 2 || inRate < 8000 || inRate > 192000) die("usage: raopsend [-r rate] [-v dB] host port");
  signal(SIGPIPE, SIG_IGN); signal(SIGINT, onSignal); signal(SIGTERM, onSignal);

  struct addrinfo hint = { .ai_socktype = SOCK_STREAM, .ai_family = AF_INET }, *res, *ai;
  if (getaddrinfo(argv[optind], argv[optind + 1], &hint, &res)) die("unknown host");
  for (ai = res; ai; ai = ai->ai_next) {
    tcp = socket(ai->ai_family, ai->ai_socktype, 0);
    if (tcp >= 0 && !connect(tcp, ai->ai_addr, ai->ai_addrlen)) break;
    if (tcp >= 0) close(tcp);
  }
  if (!ai) die("the speaker does not answer");
  memcpy(&peer, ai->ai_addr, ai->ai_addrlen); peerlen = ai->ai_addrlen; freeaddrinfo(res);
  struct sockaddr_storage me; socklen_t melen = sizeof(me);
  getsockname(tcp, (struct sockaddr *)&me, &melen);
  getnameinfo((struct sockaddr *)&me, melen, localIp, sizeof(localIp), NULL, 0, NI_NUMERICHOST);
  getnameinfo((struct sockaddr *)&peer, peerlen, peerIp, sizeof(peerIp), NULL, 0, NI_NUMERICHOST);

  srand(time(NULL) ^ getpid());
  uint32_t sid = rand(), ssrc = rand(), ts = rand();
  uint16_t seq = rand();
  snprintf(instance, sizeof(instance), "%08X%08X", rand(), rand());
  snprintf(url, sizeof(url), "rtsp://%s/%u", localIp, sid);
  char sdp[512], h[256];
  snprintf(sdp, sizeof(sdp), "v=0\r\no=iTunes %u 0 IN IP4 %s\r\ns=iTunes\r\nc=IN IP4 %s\r\nt=0 0\r\nm=audio 0 RTP/AVP 96\r\n"
           "a=rtpmap:96 AppleLossless\r\na=fmtp:96 %d 0 16 40 10 14 2 255 0 0 %d\r\n", sid, localIp, peerIp, FRAMES, RATE);
  int code = rtsp("ANNOUNCE", "", "application/sdp", sdp);
  if (code == 453) die("the speaker is in use");
  if (code == 401 || code == 403) die("the speaker asks for a password or a sign-in");
  if (code != 200) die("the speaker refused (ANNOUNCE)");
  int myCtrl, myTiming;
  data = udp(&o); ctrl = udp(&myCtrl); timing = udp(&myTiming);
  snprintf(h, sizeof(h), "Transport: RTP/AVP/UDP;unicast;interleaved=0-1;mode=record;control_port=%d;timing_port=%d\r\n", myCtrl, myTiming);
  if (rtsp("SETUP", h, NULL, NULL) != 200) die("the speaker refused (SETUP)");
  int dataPort = replyPort("server_port="), ctrlPort = replyPort("control_port=");
  const char *s = strstr(reply, "Session:");
  if (s) sscanf(s, "Session: %63[^\r\n;]", session);
  if (!dataPort) die("the speaker named no port");
  serve(ctrlPort);
  snprintf(h, sizeof(h), "Range: npt=0-\r\nRTP-Info: seq=%u;rtptime=%u\r\n", seq, ts);
  if (rtsp("RECORD", h, NULL, NULL) != 200) die("the speaker refused (RECORD)");
  char vol[48];
  snprintf(vol, sizeof(vol), "volume: %.6f\r\n", volume);
  rtsp("SET_PARAMETER", "", "text/parameters", vol);

  struct sockaddr_storage to = at(dataPort);
  double start = mono();
  long sent = 0, after = 0;
  int first = 1;
  pid_t parent = getppid();   // gone with the one that started it: a pipe held open would never end
  while (!stop && after < LATENCY / FRAMES + 40) {   // after the end of the input: until the speaker has played it
    serve(ctrlPort);
    if (getppid() != parent) stop = 1;
    double due = start + (double)sent * FRAMES / RATE, now = mono();
    if (due > now) {
      struct pollfd f[3] = { { timing, POLLIN, 0 }, { ctrl, POLLIN, 0 }, { tcp, POLLIN, 0 } };
      poll(f, 3, (int)((due - now) * 1000) + 1);
      if (f[2].revents) { char c; if (recv(tcp, &c, 1, MSG_DONTWAIT) == 0) die("the speaker closed the connection"); }
      continue;
    }
    if (now - due > 1.0) start += now - due;   // the computer slept or stalled: go on from here, no burst
    if (sent % (RATE / FRAMES) == 0) {
      syncPacket(ctrlPort, ts, first);
      int v;
      if (volFile && (v = readVolume(volFile)) >= 0 && v != percent) {
        percent = v; snprintf(vol, sizeof(vol), "volume: %.6f\r\n", dbOf(v));
        rtsp("SET_PARAMETER", "", "text/parameters", vol);
      }
    }
    int16_t pcm[FRAMES * 2];
    take(pcm);
    if (eofIn && inPos + 1 >= inHave) after++;
    int k = seq % KEEP;
    uint8_t *p = ring[k];
    p[0] = 0x80; p[1] = first ? 0xe0 : 0x60; be16(p + 2, seq); be32(p + 4, ts); be32(p + 8, ssrc);
    ringLen[k] = 12 + alac(p + 12, pcm); ringSeq[k] = seq;
    sendto(data, p, ringLen[k], 0, (struct sockaddr *)&to, peerlen);
    seq++; ts += FRAMES; sent++; first = 0;
  }
  rtsp("TEARDOWN", "", NULL, NULL);
  return 0;
}
