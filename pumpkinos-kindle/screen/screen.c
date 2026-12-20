// pumpkin-screen: the Kindle's screen as a web page on the local network (System > Connections > Screen in browser).
// With SCREEN_CONTROL set, clicks and typing on the page go to the Kindle through the pipe libkindle reads.
// Usage: SCREEN_CODE=123456 pumpkin-screen port [picture.pgm]   (the picture file stands in for /dev/fb0 in tests)
// A new picture is sent only when the screen changed. After 30 wrong codes nothing is served any more, and after
// 30 minutes with nobody looking it ends. GPL-3.0.
#define _GNU_SOURCE
#include <fcntl.h>
#include <linux/fb.h>
#include <netinet/in.h>
#include <signal.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/wait.h>
#include <time.h>
#include <unistd.h>

#define IDLE_END (30 * 60)
#define MAX_WRONG 30
#define MAX_KIDS 6

static int W, H, stride, control;
static const uint8_t *screen;
static const char *code, *pgm;
static struct { volatile int wrong; volatile time_t used; } *shared;

static int open_screen(void) {
  if (pgm) {
    FILE *f = fopen(pgm, "rb");
    int max;
    static uint8_t *p;
    if (!f || fscanf(f, "P5 %d %d %d", &W, &H, &max) != 3 || W <= 0 || H <= 0 || W > 4096 || H > 4096) return 0;
    fgetc(f);
    p = malloc((size_t)W * H);
    if (!p || fread(p, 1, (size_t)W * H, f) != (size_t)W * H) return 0;
    fclose(f);
    screen = p; stride = W;
    return 1;
  }
  struct fb_var_screeninfo v;
  struct fb_fix_screeninfo x;
  int fd = open("/dev/fb0", O_RDONLY);
  if (fd < 0 || ioctl(fd, FBIOGET_VSCREENINFO, &v) || ioctl(fd, FBIOGET_FSCREENINFO, &x) || v.bits_per_pixel != 8) return 0;
  uint8_t *m = mmap(NULL, x.smem_len, PROT_READ, MAP_SHARED, fd, 0);
  if (m == MAP_FAILED) return 0;
  W = v.xres; H = v.yres; stride = x.line_length;
  screen = m + (size_t)v.yoffset * stride + v.xoffset;
  return 1;
}

static uint32_t hash_screen(void) {
  uint32_t h = 2166136261u;
  if (pgm) open_screen();
  for (int y = 0; y < H; y++) {
    const uint8_t *p = screen + (size_t)y * stride;
    int x = 0;
    for (; x + 4 <= W; x += 4) { uint32_t w; memcpy(&w, p + x, 4); h = (h ^ w) * 16777619u; h ^= h >> 15; }
    for (; x < W; x++) h = (h ^ p[x]) * 16777619u;
  }
  return h ? h : 1;
}

// ---------------------------------------------------------------- a small PNG writer: fixed Huffman codes, and only
// two kinds of repeat (the byte before, the row above), which is what a page of text mostly is
static uint8_t *out;
static size_t olen;
static uint32_t bitbuf;
static int bitcount;
static void bits(uint32_t v, int n) {   // least significant bit first
  bitbuf |= v << bitcount;
  bitcount += n;
  while (bitcount >= 8) { out[olen++] = bitbuf; bitbuf >>= 8; bitcount -= 8; }
}
static void huff(uint32_t c, int n) {   // Huffman codes go in most significant bit first
  uint32_t r = 0;
  for (int i = 0; i < n; i++) r |= ((c >> i) & 1) << (n - 1 - i);
  bits(r, n);
}
static void literal(int s) {
  if (s < 144) huff(0x30 + s, 8);
  else if (s < 256) huff(0x190 + s - 144, 9);
  else if (s < 280) huff(s - 256, 7);
  else huff(0xC0 + s - 280, 8);
}
static void match(int len, int dist) {
  static const int lbase[] = { 3,4,5,6,7,8,9,10,11,13,15,17,19,23,27,31,35,43,51,59,67,83,99,115,131,163,195,227,258 };
  static const int lext[] = { 0,0,0,0,0,0,0,0,1,1,1,1,2,2,2,2,3,3,3,3,4,4,4,4,5,5,5,5,0 };
  static const int dbase[] = { 1,2,3,4,5,7,9,13,17,25,33,49,65,97,129,193,257,385,513,769,1025,1537,2049,3073,4097,6145,8193,12289,16385,24577 };
  static const int dext[] = { 0,0,0,0,1,1,2,2,3,3,4,4,5,5,6,6,7,7,8,8,9,9,10,10,11,11,12,12,13,13 };
  int i = 28, d = 29;
  while (lbase[i] > len) i--;
  while (dbase[d] > dist) d--;
  literal(257 + i); bits(len - lbase[i], lext[i]);
  huff(d, 5); bits(dist - dbase[d], dext[d]);
}
static uint32_t crc(const uint8_t *p, size_t n) {
  static uint32_t t[256];
  uint32_t c = 0xFFFFFFFFu;
  if (!t[1]) for (int i = 0; i < 256; i++) { uint32_t k = i; for (int j = 0; j < 8; j++) k = k & 1 ? 0xEDB88320u ^ (k >> 1) : k >> 1; t[i] = k; }
  while (n--) c = t[(c ^ *p++) & 255] ^ (c >> 8);
  return ~c;
}
static void be32(uint32_t v) { out[olen++] = v >> 24; out[olen++] = v >> 16; out[olen++] = v >> 8; out[olen++] = v; }
static size_t chunk_start(const char *type) { be32(0); memcpy(out + olen, type, 4); olen += 4; return olen - 4; }
static void chunk_end(size_t at) {
  uint32_t n = olen - at - 4;
  out[at - 4] = n >> 24; out[at - 3] = n >> 16; out[at - 2] = n >> 8; out[at - 1] = n;
  be32(crc(out + at, olen - at));
}
static size_t png(void) {
  size_t row = (size_t)W + 1, n = row * H;
  uint8_t *raw = malloc(n);
  out = malloc(n + n / 4 + 1024);   // fixed codes grow a byte to 9 bits at worst
  if (!raw || !out) return 0;
  if (pgm) open_screen();
  for (int y = 0; y < H; y++) { raw[y * row] = 0; memcpy(raw + y * row + 1, screen + (size_t)y * stride, W); }
  memcpy(out, "\x89PNG\r\n\x1a\n", 8); olen = 8; bitbuf = 0; bitcount = 0;
  size_t at = chunk_start("IHDR");
  be32(W); be32(H); out[olen++] = 8; out[olen++] = 0; out[olen++] = 0; out[olen++] = 0; out[olen++] = 0;
  chunk_end(at);
  at = chunk_start("IDAT");
  out[olen++] = 0x78; out[olen++] = 0x01;
  bits(1, 1); bits(1, 2);   // one last block, fixed codes
  uint32_t a = 1, b = 0;
  for (size_t i = 0; i < n; i++) { a += raw[i]; if (a >= 65521) a -= 65521; b += a; if (b >= 65521) b -= 65521; }
  for (size_t i = 0; i < n;) {
    int max = n - i < 258 ? (int)(n - i) : 258, one = 0, up = 0;
    if (i) while (one < max && raw[i + one] == raw[i + one - 1]) one++;
    if (i >= row && row <= 32768) while (up < max && raw[i + up] == raw[i + up - row]) up++;
    if (up >= 3 && up > one) { match(up, row); i += up; }
    else if (one >= 3) { match(one, 1); i += one; }
    else literal(raw[i++]);
  }
  literal(256);
  if (bitcount) bits(0, 8 - bitcount);
  be32(b << 16 | a);
  chunk_end(at);
  at = chunk_start("IEND"); chunk_end(at);
  free(raw);
  return olen;
}

// ---------------------------------------------------------------- the web side
static const char PAGE[] =
  "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Palm OS screen</title>"
  "<style>body{margin:0;background:#222;display:flex;justify-content:center;align-items:center;height:100vh}"
  "img{max-width:100%;max-height:100vh;background:#fff}p{position:fixed;top:4px;left:8px;color:#ccc;font:14px sans-serif}</style>"
  "<img id=s alt=''><p id=m></p><script>"
  "var q=location.search,h=0,u;function next(){var x=new XMLHttpRequest();x.open('GET','/f'+q+'&h='+h);x.responseType='blob';x.timeout=40000;"
  "x.onload=function(){if(x.status==200){h=x.getResponseHeader('X-Hash');var n=URL.createObjectURL(x.response),i=document.getElementById('s');"
  "i.onload=function(){if(u)URL.revokeObjectURL(u);u=n};i.src=n}document.getElementById('m').textContent='';"
  "setTimeout(next,x.status==200||x.status==204?100:3000)};"
  "x.onerror=x.ontimeout=function(){document.getElementById('m').textContent='No answer from the Kindle';setTimeout(next,3000)};x.send()}next();"
  // control: the pointer and the keys, sent in order, one request at a time
  "var i=document.getElementById('s'),line=[],busy=0,down=0,moved=0;"
  "function flush(){if(busy||!line.length)return;busy=1;var x=new XMLHttpRequest();x.open('POST','/i'+q);x.timeout=5000;"
  "x.onloadend=function(){busy=0;flush()};x.send(line.splice(0,20).join('\\n')+'\\n')}"
  "function send(s){if(line.length<200)line.push(s);flush()}"
  "function at(e){var r=i.getBoundingClientRect(),X=Math.floor((e.clientX-r.left)*i.naturalWidth/r.width),Y=Math.floor((e.clientY-r.top)*i.naturalHeight/r.height);"
  "return Math.max(0,Math.min(i.naturalWidth-1,X))+' '+Math.max(0,Math.min(i.naturalHeight-1,Y))}"
  "i.style.touchAction='none';i.draggable=false;"
  "i.onpointerdown=function(e){e.preventDefault();down=1;i.setPointerCapture(e.pointerId);send('d '+at(e))};"
  "i.onpointermove=function(e){if(down&&Date.now()-moved>80){moved=Date.now();send('m '+at(e))}};"
  "i.onpointerup=i.onpointercancel=function(e){if(down){down=0;send('u '+at(e))}};"
  "var N={Enter:'enter',Backspace:'back',Delete:'back',Tab:'tab',ArrowLeft:'left',ArrowRight:'right',ArrowUp:'up',ArrowDown:'down',PageUp:'up',PageDown:'down',Escape:'esc',Home:'home',ContextMenu:'menu'};"
  "document.onkeydown=function(e){var k=e.key,c;"
  "if((e.ctrlKey||e.metaKey)&&!e.altKey){c=k.toLowerCase();if(c==' ')k='find';else if(c=='m')k='menu';else if(/^[a-z]$/.test(c)&&c!='r')k='cmd '+c;else return}"
  "else if(N[k])k=N[k];else if(k.length==1&&k.charCodeAt(0)<256)k=k.charCodeAt(0);else return;"
  "e.preventDefault();send('k '+k)}</script>";

static const char ASK[] =
  "<!doctype html><meta charset=utf-8><meta name=viewport content='width=device-width'><title>Palm OS screen</title>"
  "<body style='font:20px sans-serif;text-align:center;margin-top:20vh'><p>The code shown on the Kindle:</p>"
  "<form><input name=c inputmode=numeric maxlength=6 autofocus style='font-size:32px;width:7em;text-align:center'> <button style='font-size:24px'>Show</button></form>";

static void send_all(int fd, const void *p, size_t n) {
  const char *c = p;
  while (n) { ssize_t k = write(fd, c, n); if (k <= 0) _exit(0); c += k; n -= k; }
}
static void reply(int fd, const char *status, const char *type, const char *extra, const void *body, size_t n) {
  char h[320];
  int k = snprintf(h, sizeof(h), "HTTP/1.1 %s\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\n"
    "Referrer-Policy: no-referrer\r\nConnection: close\r\n%s\r\n", status, type, n, extra);
  send_all(fd, h, k);
  send_all(fd, body, n);
}

// only well formed lines reach the pipe
static void input_lines(char *body) {
  char out[1024], *l, *save = NULL;
  int n = 0, fd = open("/tmp/pumpkin-remote", O_WRONLY | O_NONBLOCK);
  if (fd < 0) return;
  for (l = strtok_r(body, "\n", &save); l && n < (int)sizeof(out) - 40; l = strtok_r(NULL, "\n", &save)) {
    size_t len = strlen(l);
    if (len < 3 || len > 24 || l[1] != ' ' || !strchr("dmuk", l[0]) || strspn(l, " abcdefghijklmnopqrstuvwxyz0123456789") != len) continue;
    n += sprintf(out + n, "%s\n", l);
  }
  if (n && write(fd, out, n) != n) { /* the pipe is full: these are dropped */ }
  close(fd);
}

static void serve(int fd) {
  static char req[4096];
  char *q, *c, *end, *body = NULL;
  size_t got = 0, want = 0;
  int post;
  while (got < sizeof(req) - 1) {
    ssize_t k = read(fd, req + got, sizeof(req) - 1 - got);
    if (k <= 0) break;
    got += k; req[got] = 0;
    if (!body && (end = strstr(req, "\r\n\r\n")) != NULL) {
      char *cl = strcasestr(req, "\nContent-Length:");
      body = end + 4;
      want = cl && cl < end ? strtoul(cl + 16, NULL, 10) : 0;
      if (want > 2000) return;
    }
    if (body && got >= (size_t)(body - req) + want) break;
  }
  req[got] = 0;
  post = !strncmp(req, "POST /", 6);
  if (!post && strncmp(req, "GET /", 5)) return;
  char *path = req + (post ? 5 : 4);
  if ((end = strchr(path, ' ')) != NULL) *end = 0;
  q = strchr(path, '?');
  c = q ? strstr(q, "c=") : NULL;
  if (shared->wrong >= MAX_WRONG) { reply(fd, "403 Forbidden", "text/plain", "", "Too many wrong codes. Turn it off and on again on the Kindle.\n", 61); return; }
  if (!c || strncmp(c + 2, code, strlen(code)) || (c[2 + strlen(code)] && c[2 + strlen(code)] != '&')) {
    if (c) { __sync_add_and_fetch(&shared->wrong, 1); sleep(1); }
    reply(fd, "200 OK", "text/html", "", ASK, sizeof(ASK) - 1);
    return;
  }
  shared->used = time(NULL);
  if (post) {
    if (strncmp(path, "/i?", 3) || !body) return;
    if (!control) { reply(fd, "403 Forbidden", "text/plain", "", "", 0); return; }
    input_lines(body);
    reply(fd, "204 No Content", "text/plain", "", "", 0);
    return;
  }
  if (strncmp(path, "/f?", 3)) { reply(fd, "200 OK", "text/html", "", PAGE, sizeof(PAGE) - 1); return; }
  char *hp = strstr(q, "&h=");
  uint32_t have = hp ? strtoul(hp + 3, NULL, 10) : 0, now = 0;
  for (int i = 0; i < 200; i++) {   // up to 20 s for a change, looked for ten times a second
    now = hash_screen();
    if (now != have) break;
    usleep(100000);
  }
  if (now == have) { reply(fd, "204 No Content", "text/plain", "", "", 0); return; }
  usleep(60000);   // let a redraw that has just started finish
  now = hash_screen();
  size_t n = png();
  char extra[64];
  snprintf(extra, sizeof(extra), "X-Hash: %u\r\n", now);
  if (n) reply(fd, "200 OK", "image/png", extra, out, n);
}

int main(int argc, char **argv) {
  int port = argc > 1 ? atoi(argv[1]) : 0, on = 1, kids = 0;
  code = getenv("SCREEN_CODE");
  control = getenv("SCREEN_CONTROL") != NULL;
  pgm = argc > 2 ? argv[2] : NULL;
  if (port <= 0 || !code || strlen(code) < 6) { fprintf(stderr, "usage: SCREEN_CODE=123456 pumpkin-screen port [picture.pgm]\n"); return 2; }
  if (!open_screen()) { fprintf(stderr, "no screen to read\n"); return 1; }
  shared = mmap(NULL, sizeof(*shared), PROT_READ | PROT_WRITE, MAP_SHARED | MAP_ANONYMOUS, -1, 0);
  if (shared == MAP_FAILED) return 1;
  shared->used = time(NULL);
  signal(SIGPIPE, SIG_IGN);
  int s = socket(AF_INET, SOCK_STREAM, 0);
  struct sockaddr_in a = { .sin_family = AF_INET, .sin_port = htons(port) };
  setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &on, sizeof(on));
  if (s < 0 || bind(s, (struct sockaddr *)&a, sizeof(a)) || listen(s, 8)) { perror("listen"); return 1; }
  for (;;) {
    fd_set r;
    struct timeval t = { 5, 0 };
    while (kids && waitpid(-1, NULL, WNOHANG) > 0) kids--;
    if (time(NULL) - shared->used > IDLE_END) return 0;
    FD_ZERO(&r); FD_SET(s, &r);
    if (select(s + 1, &r, NULL, NULL, &t) <= 0) continue;
    int fd = accept(s, NULL, NULL);
    if (fd < 0) continue;
    while (kids && waitpid(-1, NULL, WNOHANG) > 0) kids--;
    if (kids >= MAX_KIDS) { close(fd); continue; }
    pid_t p = fork();
    if (p == 0) {
      struct timeval io = { 10, 0 };
      close(s);
      setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &io, sizeof(io));
      setsockopt(fd, SOL_SOCKET, SO_SNDTIMEO, &io, sizeof(io));
      alarm(45);
      serve(fd);
      close(fd);
      _exit(0);
    }
    if (p > 0) kids++;
    close(fd);
  }
}
