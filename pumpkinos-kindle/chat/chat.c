// pumpkin-chat: the XMPP side of the Chat app (apps/Chat). One account, TLS with the certificate checked against the
// address's domain, SASL SCRAM (or PLAIN inside TLS), roster, one-to-one chats and rooms, carbons and the server's
// archive (XEP-0280, XEP-0313). No end-to-end encryption. Started by chat.sh; see docs/CHAT.md.
//
//   pumpkin-chat run   DIR CACHE CAFILE TZMINUTES     while the app is open and the screen is not locked
// DIR is this service's folder, PALM/Chat/xmpp: the app reads every service folder the same way (docs/CHAT.md).
//   pumpkin-chat check CAFILE                         sign in once; prints nothing on success, else why not
// The account comes on standard input, never on the command line: three lines: address, password, server[:port] or empty.
#define _GNU_SOURCE
#include <arpa/inet.h>
#include <arpa/nameser.h>
#include <ctype.h>
#include <errno.h>
#include <netdb.h>
#include <netinet/in.h>
#include <openssl/err.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <openssl/ssl.h>
#include <openssl/x509v3.h>
#include <resolv.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#define MAXC 300
#define MAXSTANZA (256 * 1024)
#define SEEN 512

// ------------------------------------------------------------------ small things
static void die(const char *fmt, ...) {
  va_list ap;
  va_start(ap, fmt);
  vfprintf(stderr, fmt, ap);
  va_end(ap);
  fputc('\n', stderr);
  exit(1);
}
static void copy(char *d, size_t n, const char *s) { snprintf(d, n, "%s", s ? s : ""); }
static void clean(char *s) {   // a field of a view file: one line, no separator
  for (; *s; s++) if (*s == '|' || (unsigned char)*s < 32) *s = ' ';
}
static void bare(const char *jid, char *out, size_t n) {
  size_t i = 0;
  for (; jid && jid[i] && jid[i] != '/' && i < n - 1; i++) out[i] = (char)tolower((unsigned char)jid[i]);
  out[i] = 0;
}
static int jid_ok(const char *j) {
  const char *at = strchr(j, '@');
  if (!at || at == j || !at[1] || strchr(at + 1, '@') || strlen(j) > 120) return 0;
  for (; *j; j++) if ((unsigned char)*j <= 32 || strchr("<>&'\"|\\", *j)) return 0;
  return 1;
}

// ------------------------------------------------------------------ XML: a tree for each child of the stream
typedef struct Node {
  char *name, *attrs, *text;       // attrs: name\0value\0 ... \0
  struct Node *child, *last, *next, *up;
} Node;

static void node_free(Node *n) {
  while (n) {
    Node *next = n->next;
    node_free(n->child);
    free(n->name); free(n->attrs); free(n->text); free(n);
    n = next;
  }
}
static const char *attr(const Node *n, const char *name) {
  const char *p = n && n->attrs ? n->attrs : "";
  while (*p) {
    const char *v = p + strlen(p) + 1;
    if (!strcmp(p, name)) return v;
    p = v + strlen(v) + 1;
  }
  return NULL;
}
static const char *aval(const Node *n, const char *name) { const char *v = attr(n, name); return v ? v : ""; }
static Node *kid(const Node *n, const char *name, const char *ns) {
  Node *c;
  if (!n) return NULL;
  for (c = n->child; c; c = c->next) {
    if (strcmp(c->name, name)) continue;
    if (!ns || !strcmp(aval(c, "xmlns"), ns)) return c;
  }
  return NULL;
}
static const char *text_of(const Node *n) { return n && n->text ? n->text : ""; }

static size_t put_utf8(char *d, unsigned cp) {
  if (cp < 0x80) { d[0] = (char)cp; return 1; }
  if (cp < 0x800) { d[0] = (char)(0xC0 | cp >> 6); d[1] = (char)(0x80 | (cp & 63)); return 2; }
  if (cp < 0x10000) { d[0] = (char)(0xE0 | cp >> 12); d[1] = (char)(0x80 | ((cp >> 6) & 63)); d[2] = (char)(0x80 | (cp & 63)); return 3; }
  d[0] = (char)(0xF0 | cp >> 18); d[1] = (char)(0x80 | ((cp >> 12) & 63)); d[2] = (char)(0x80 | ((cp >> 6) & 63)); d[3] = (char)(0x80 | (cp & 63));
  return 4;
}
static char *unescape(const char *s, size_t n) {   // never longer than the input
  char *out = malloc(n + 1), *d = out;
  size_t i = 0;
  if (!out) die("out of memory");
  while (i < n) {
    if (s[i] == '&') {
      const char *semi = memchr(s + i, ';', n - i < 12 ? n - i : 12);
      if (semi) {
        size_t len = (size_t)(semi - (s + i)) + 1;
        const char *e = s + i + 1;
        unsigned cp = 0;
        if (!strncmp(e, "lt;", 3)) cp = '<';
        else if (!strncmp(e, "gt;", 3)) cp = '>';
        else if (!strncmp(e, "amp;", 4)) cp = '&';
        else if (!strncmp(e, "quot;", 5)) cp = '"';
        else if (!strncmp(e, "apos;", 5)) cp = '\'';
        else if (e[0] == '#') cp = (unsigned)strtoul(e + (e[1] == 'x' ? 2 : 1), NULL, e[1] == 'x' ? 16 : 10);
        if (cp && cp < 0x110000) { d += put_utf8(d, cp); i += len; continue; }
      }
    }
    *d++ = s[i++];
  }
  *d = 0;
  return out;
}

static char rx[MAXSTANZA + 4096];
static size_t rxn;

// the end of the tag that starts at i ('<'), quotes respected; 0: not all there
static size_t tag_end(size_t i) {
  char q = 0;
  for (i++; i < rxn; i++) {
    if (q) { if (rx[i] == q) q = 0; }
    else if (rx[i] == '"' || rx[i] == '\'') q = rx[i];
    else if (rx[i] == '>') return i + 1;
  }
  return 0;
}
static Node *tag_node(size_t a, size_t b) {   // rx[a..b) is "<name attr='v' ...>" or ".../>"
  Node *n = calloc(1, sizeof(*n));
  size_t i = a + 1, j, na = 0, cap;
  if (!n) die("out of memory");
  for (j = i; j < b && !strchr(" \t\r\n/>", rx[j]); j++);
  n->name = strndup(rx + i, j - i);
  cap = b - a + 4;
  n->attrs = calloc(1, cap);
  for (i = j; i < b; ) {
    size_t k, v, e;
    while (i < b && strchr(" \t\r\n/>", rx[i])) i++;
    for (k = i; k < b && rx[k] != '=' && !strchr(" \t\r\n/>", rx[k]); k++);
    if (k >= b || rx[k] != '=') break;
    v = k + 1;
    if (v >= b || (rx[v] != '"' && rx[v] != '\'')) break;
    for (e = v + 1; e < b && rx[e] != rx[v]; e++);
    if (e >= b) break;
    { char *val = unescape(rx + v + 1, e - v - 1); size_t kl = k - i, vl = strlen(val);
      if (na + kl + vl + 3 <= cap) { memcpy(n->attrs + na, rx + i, kl); na += kl + 1; memcpy(n->attrs + na, val, vl); na += vl + 1; }
      free(val); }
    i = e + 1;
  }
  return n;
}
static void add_text(Node *n, const char *s, size_t len) {
  char *t = unescape(s, len);
  if (!n->text) n->text = t;
  else {
    size_t a = strlen(n->text), b = strlen(t);
    char *m = realloc(n->text, a + b + 1);
    if (m) { memcpy(m + a, t, b + 1); n->text = m; }
    free(t);
  }
}
// The next complete child of <stream:stream> (the stream's own opening tag is returned by itself).
// Returns NULL until one is complete. *closed is set on </stream:stream>.
static Node *next_stanza(int *closed) {
  size_t i = 0, e, depth = 0;
  Node *top = NULL, *cur = NULL;
  while (i < rxn) {
    if (rx[i] != '<') {
      size_t j = i;
      while (j < rxn && rx[j] != '<') j++;
      if (j == rxn) break;
      if (cur) add_text(cur, rx + i, j - i);
      i = j; continue;
    }
    if (!(e = tag_end(i))) break;
    if (i + 1 < rxn && (rx[i + 1] == '?' || rx[i + 1] == '!')) {   // the XML declaration; anything else like it is refused
      if (rx[i + 1] == '!') die("the server sent XML that XMPP does not allow");
      i = e; continue;
    }
    if (rx[i + 1] == '/') {
      if (!cur) { *closed = 1; break; }
      cur = cur->up; depth--; i = e;
    } else {
      Node *n = tag_node(i, e);
      int empty = rx[e - 2] == '/';
      if (!top && !strcmp(n->name, "stream:stream")) { memmove(rx, rx + e, rxn - e); rxn -= e; return n; }
      if (!top) top = n;
      else {
        n->up = cur;
        if (cur->last) cur->last->next = n; else cur->child = n;
        cur->last = n;
      }
      if (!empty) { cur = n; if (++depth > 32) die("the server sent XML nested too deep"); }
      i = e;
    }
    if (top && !depth) { memmove(rx, rx + i, rxn - i); rxn -= i; return top; }
  }
  node_free(top);
  if (rxn >= MAXSTANZA) die("the server sent a message larger than %d KB", MAXSTANZA / 1024);
  return NULL;
}

// ------------------------------------------------------------------ the connection
static int sock = -1;
static SSL *ssl;
static SSL_CTX *ctx;
static char me[130], user[130], domain[130], pass[200], host[200], fulljid[260];
static int port;
static const char *cafile;

static void send_raw(const char *s, size_t n) {
  while (n) {
    int w = ssl ? SSL_write(ssl, s, (int)n) : (int)send(sock, s, n, 0);
    if (w <= 0) die("the connection broke");
    s += w; n -= (size_t)w;
  }
}
static void send_str(const char *s) { send_raw(s, strlen(s)); }
typedef struct { char b[20000]; size_t n; } Out;
static void out(Out *o, const char *s) { size_t l = strlen(s); if (o->n + l < sizeof(o->b)) { memcpy(o->b + o->n, s, l); o->n += l; o->b[o->n] = 0; } }
static void esc(Out *o, const char *s) {   // text or attribute; control characters are not XML
  char c[2] = { 0, 0 };
  for (; *s; s++) {
    if (*s == '<') out(o, "&lt;");
    else if (*s == '>') out(o, "&gt;");
    else if (*s == '&') out(o, "&amp;");
    else if (*s == '\'') out(o, "&apos;");
    else if (*s == '"') out(o, "&quot;");
    else if ((unsigned char)*s >= 32 || *s == '\n' || *s == '\t') { c[0] = *s; out(o, c); }
  }
}
// send "fmt" with every %s escaped
static void sendx(const char *fmt, ...) {
  static Out o;
  va_list ap;
  char c[2] = { 0, 0 };
  o.n = 0; o.b[0] = 0;
  va_start(ap, fmt);
  for (; *fmt; fmt++) {
    if (fmt[0] == '%' && fmt[1] == 's') { esc(&o, va_arg(ap, const char *)); fmt++; }
    else { c[0] = *fmt; out(&o, c); }
  }
  va_end(ap);
  send_raw(o.b, o.n);
}

// reads what there is; waits up to ms. 1: got something, 0: nothing, -1: closed
static int fill(int ms) {
  fd_set f;
  struct timeval tv = { ms / 1000, (ms % 1000) * 1000 };
  int r;
  if (rxn >= sizeof(rx) - 1) die("the server sent too much at once");
  if (!(ssl && SSL_pending(ssl))) {
    FD_ZERO(&f); FD_SET(sock, &f);
    r = select(sock + 1, &f, NULL, NULL, &tv);
    if (r <= 0) return 0;
  }
  r = ssl ? SSL_read(ssl, rx + rxn, (int)(sizeof(rx) - 1 - rxn)) : (int)recv(sock, rx + rxn, sizeof(rx) - 1 - rxn, 0);
  if (r > 0) { rxn += (size_t)r; return 1; }
  if (ssl && SSL_get_error(ssl, r) == SSL_ERROR_WANT_READ) return 0;
  return -1;
}
static Node *wait_stanza(int seconds) {   // used while signing in
  time_t end = time(NULL) + seconds;
  int closed = 0;
  for (;;) {
    Node *n = next_stanza(&closed);
    if (n) {
      if (!strcmp(n->name, "stream:error")) die("the server ended the connection (%s)", n->child ? n->child->name : "stream error");
      return n;
    }
    if (closed) die("the server closed the connection");
    if (time(NULL) > end) die("the server did not answer");
    if (fill(1000) < 0) die("the server closed the connection");
  }
}

// _xmpp-client._tcp.<domain>: where the domain's XMPP server is
static int srv_lookup(const char *d, char *h, size_t hn, int *p) {
  unsigned char ans[2048];
  char name[300], target[256];
  ns_msg msg;
  ns_rr rr;
  int len, i, best = 1 << 20;
  snprintf(name, sizeof(name), "_xmpp-client._tcp.%s", d);
  len = res_query(name, ns_c_in, ns_t_srv, ans, sizeof(ans));
  if (len <= 0 || ns_initparse(ans, len, &msg)) return 0;
  for (i = 0; i < ns_msg_count(msg, ns_s_an); i++) {
    const unsigned char *r;
    if (ns_parserr(&msg, ns_s_an, i, &rr) || ns_rr_type(rr) != ns_t_srv || ns_rr_rdlen(rr) < 7) continue;
    r = ns_rr_rdata(rr);
    if ((int)ns_get16(r) >= best) continue;
    if (ns_name_uncompress(ns_msg_base(msg), ns_msg_end(msg), r + 6, target, sizeof(target)) < 0 || !target[0] || !strcmp(target, ".")) continue;
    best = (int)ns_get16(r);
    copy(h, hn, target);
    *p = (int)ns_get16(r + 4);
  }
  return best < (1 << 20);
}
static void tcp_connect(void) {
  struct addrinfo hints = { .ai_socktype = SOCK_STREAM }, *res, *a;
  char ps[8];
  snprintf(ps, sizeof(ps), "%d", port);
  if (getaddrinfo(host, ps, &hints, &res)) die("%s was not found (is Wi-Fi on?)", host);
  for (a = res; a; a = a->ai_next) {
    struct timeval tv = { 20, 0 };
    sock = socket(a->ai_family, a->ai_socktype, a->ai_protocol);
    if (sock < 0) continue;
    setsockopt(sock, SOL_SOCKET, SO_SNDTIMEO, &tv, sizeof(tv));
    setsockopt(sock, SOL_SOCKET, SO_RCVTIMEO, &tv, sizeof(tv));
    if (!connect(sock, a->ai_addr, a->ai_addrlen)) break;
    close(sock); sock = -1;
  }
  freeaddrinfo(res);
  if (sock < 0) die("no answer from %s port %d", host, port);
}
static void tls_start(void) {   // the certificate must be for the address's domain, whatever host the SRV record named
  ctx = SSL_CTX_new(TLS_client_method());
  if (!ctx) die("TLS could not start");
  SSL_CTX_set_min_proto_version(ctx, TLS1_2_VERSION);
  if (!SSL_CTX_load_verify_locations(ctx, cafile, NULL)) die("the list of certificates is missing");
  SSL_CTX_set_verify(ctx, SSL_VERIFY_PEER, NULL);
  ssl = SSL_new(ctx);
  SSL_set_fd(ssl, sock);
  SSL_set_tlsext_host_name(ssl, domain);
  SSL_set_hostflags(ssl, X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS);
  if (!SSL_set1_host(ssl, domain)) die("TLS could not start");
  if (SSL_connect(ssl) != 1) {
    long v = SSL_get_verify_result(ssl);
    if (v != X509_V_OK) die("the server's certificate is not good: %s (is the clock right?)", X509_verify_cert_error_string(v));
    die("no encrypted connection with the server");
  }
  rxn = 0;
}
static void open_stream(void) {
  sendx("<?xml version='1.0'?><stream:stream to='%s' version='1.0' xmlns='jabber:client' xmlns:stream='http://etherx.jabber.org/streams'>", domain);
}
static Node *features(void) {
  Node *n = wait_stanza(20);
  if (!strcmp(n->name, "stream:stream")) { node_free(n); n = wait_stanza(20); }
  if (strcmp(n->name, "stream:features")) die("this does not look like an XMPP server");
  return n;
}

// ------------------------------------------------------------------ SASL
static void b64(const unsigned char *in, int n, char *o) { EVP_EncodeBlock((unsigned char *)o, in, n); }
static int unb64(const char *in, unsigned char *o, int max) {
  int n = (int)strlen(in), r, pad = 0;
  if (n % 4 || n / 4 * 3 >= max) return -1;
  r = EVP_DecodeBlock(o, (const unsigned char *)in, n);
  if (r < 0) return -1;
  while (n && in[n - 1] == '=') { pad++; n--; }
  r -= pad; o[r] = 0;
  return r;
}
static void scram(const EVP_MD *md, const char *mech) {
  unsigned char rnd[18], salt[256], sp[64], ck[64], sk[64], stored[64], sig[64], srv[64], buf[1024], proof[64];
  char nonce[32], name[300], first[420], sfirst[600], final[600], auth[1600], enc[1600], expect[128], *p = name;
  unsigned int len = 0;
  int i, n = EVP_MD_size(md), saltn, iter = 0;
  const char *q, *r = NULL, *s = NULL;
  char rv[300] = "", sv[300] = "";
  Node *x;
  for (q = user; *q && p < name + sizeof(name) - 4; q++) {
    if (*q == ',') p = stpcpy(p, "=2C"); else if (*q == '=') p = stpcpy(p, "=3D"); else *p++ = *q;
  }
  *p = 0;
  if (RAND_bytes(rnd, sizeof(rnd)) != 1) die("no random numbers");
  b64(rnd, sizeof(rnd), nonce);
  snprintf(first, sizeof(first), "n=%s,r=%s", name, nonce);
  snprintf(final, sizeof(final), "n,,%s", first);
  b64((unsigned char *)final, (int)strlen(final), enc);
  sendx("<auth xmlns='urn:ietf:params:xml:ns:xmpp-sasl' mechanism='%s'>%s</auth>", mech, enc);
  x = wait_stanza(30);
  if (strcmp(x->name, "challenge") || unb64(text_of(x), buf, sizeof(sfirst)) < 0) die("the server did not accept the address or password");
  copy(sfirst, sizeof(sfirst), (char *)buf);
  node_free(x);
  for (q = sfirst; q && *q; q = strchr(q, ',') ? strchr(q, ',') + 1 : NULL) {
    size_t l = strcspn(q, ",");
    if (q[0] == 'r' && q[1] == '=') { snprintf(rv, sizeof(rv), "%.*s", (int)l - 2, q + 2); r = rv; }
    if (q[0] == 's' && q[1] == '=') { snprintf(sv, sizeof(sv), "%.*s", (int)l - 2, q + 2); s = sv; }
    if (q[0] == 'i' && q[1] == '=') iter = atoi(q + 2);
  }
  if (!r || !s || iter < 1 || iter > 600000 || strncmp(r, nonce, strlen(nonce))) die("the server's sign-in answer is not right");
  saltn = unb64(s, salt, sizeof(salt));
  if (saltn <= 0) die("the server's sign-in answer is not right");
  PKCS5_PBKDF2_HMAC(pass, (int)strlen(pass), salt, saltn, iter, md, n, sp);
  HMAC(md, sp, n, (unsigned char *)"Client Key", 10, ck, &len);
  EVP_Digest(ck, (size_t)n, stored, &len, md, NULL);
  snprintf(final, sizeof(final), "c=biws,r=%s", r);
  snprintf(auth, sizeof(auth), "%s,%s,%s", first, sfirst, final);
  HMAC(md, stored, n, (unsigned char *)auth, strlen(auth), sig, &len);
  for (i = 0; i < n; i++) proof[i] = ck[i] ^ sig[i];
  b64(proof, n, expect);
  { char whole[800]; snprintf(whole, sizeof(whole), "%s,p=%s", final, expect); b64((unsigned char *)whole, (int)strlen(whole), enc); }
  sendx("<response xmlns='urn:ietf:params:xml:ns:xmpp-sasl'>%s</response>", enc);
  HMAC(md, sp, n, (unsigned char *)"Server Key", 10, sk, &len);
  HMAC(md, sk, n, (unsigned char *)auth, strlen(auth), srv, &len);
  b64(srv, n, expect);
  x = wait_stanza(30);
  if (strcmp(x->name, "success")) die("the server did not accept the address or password");
  // the server has to show that it knows the password too
  if (unb64(text_of(x), buf, sizeof(buf)) < 2 || strncmp((char *)buf, "v=", 2) || strncmp((char *)buf + 2, expect, strlen(expect)))
    die("the server could not prove it is the right one");
  node_free(x);
}
static void plain(void) {
  unsigned char msg[400];
  char enc[600];
  size_t u = strlen(user), p = strlen(pass);
  Node *x;
  if (u + p + 2 > sizeof(msg)) die("the address or password is too long");
  msg[0] = 0; memcpy(msg + 1, user, u); msg[1 + u] = 0; memcpy(msg + 2 + u, pass, p);
  b64(msg, (int)(u + p + 2), enc);
  sendx("<auth xmlns='urn:ietf:params:xml:ns:xmpp-sasl' mechanism='PLAIN'>%s</auth>", enc);
  x = wait_stanza(30);
  if (strcmp(x->name, "success")) die("the server did not accept the address or password");
  node_free(x);
}
static int offers(const Node *mechs, const char *m) {
  const Node *c;
  for (c = mechs ? mechs->child : NULL; c; c = c->next) if (!strcmp(text_of(c), m)) return 1;
  return 0;
}

static void sign_in(void) {
  Node *f, *x, *m;
  tcp_connect();
  if (port == 5223) tls_start();
  open_stream();
  f = features();
  if (!ssl) {
    if (!kid(f, "starttls", "urn:ietf:params:xml:ns:xmpp-tls")) die("the server offers no encryption, so the password is not sent");
    node_free(f);
    send_str("<starttls xmlns='urn:ietf:params:xml:ns:xmpp-tls'/>");
    x = wait_stanza(20);
    if (strcmp(x->name, "proceed") || rxn) die("the server would not start encryption");
    node_free(x);
    tls_start();
    open_stream();
    f = features();
  }
  m = kid(f, "mechanisms", "urn:ietf:params:xml:ns:xmpp-sasl");
  if (offers(m, "SCRAM-SHA-256")) scram(EVP_sha256(), "SCRAM-SHA-256");
  else if (offers(m, "SCRAM-SHA-1")) scram(EVP_sha1(), "SCRAM-SHA-1");
  else if (offers(m, "PLAIN")) plain();
  else die("the server asks for a sign-in this app does not have");
  node_free(f);
  rxn = 0;
  open_stream();
  node_free(features());
  send_str("<iq type='set' id='bind'><bind xmlns='urn:ietf:params:xml:ns:xmpp-bind'><resource>kindle</resource></bind></iq>");
  for (;;) {
    x = wait_stanza(20);
    if (!strcmp(x->name, "iq") && !strcmp(aval(x, "id"), "bind")) break;
    node_free(x);
  }
  if (strcmp(aval(x, "type"), "result")) die("the server did not let this Kindle in");
  copy(fulljid, sizeof(fulljid), text_of(kid(kid(x, "bind", NULL), "jid", NULL)));
  node_free(x);
}

// ------------------------------------------------------------------ what is known: contacts, rooms, messages
typedef struct {
  char jid[124], name[64], group[32], status[96], last[160], nick[32];
  int room, unread, inroster;
  char show;   // o online, a away, d do not disturb, x offline
  char res[64];   // the resource the show is from
  time_t when;
} Contact;
static Contact con[MAXC];
static int ncon;
static char dir[300], cache[300], openjid[124], lastid[130], mystatus = 'o', note[200];
static int tzmin, dirty, chatdirty;
static char seen[SEEN][100];
static int seenat;

static Contact *find(const char *jid) {
  int i;
  for (i = 0; i < ncon; i++) if (!strcmp(con[i].jid, jid)) return &con[i];
  return NULL;
}
static Contact *contact(const char *jid) {
  Contact *c = find(jid);
  if (c) return c;
  if (ncon >= MAXC) return NULL;
  c = &con[ncon++];
  memset(c, 0, sizeof(*c));
  copy(c->jid, sizeof(c->jid), jid);
  copy(c->name, sizeof(c->name), jid);
  if (strchr(c->name, '@')) *strchr(c->name, '@') = 0;
  c->show = 'x';
  return c;
}
static int was_seen(const char *key) {
  int i;
  for (i = 0; i < SEEN; i++) if (!strcmp(seen[i], key)) return 1;
  copy(seen[seenat], sizeof(seen[0]), key);
  seenat = (seenat + 1) % SEEN;
  return 0;
}
static void path(char *out_, size_t n, const char *base, const char *leaf) { snprintf(out_, n, "%s/%s", base, leaf); }
static void logpath(char *out_, size_t n, const char *jid) {
  char safe[130];
  size_t i;
  for (i = 0; jid[i] && i < sizeof(safe) - 1; i++) safe[i] = isalnum((unsigned char)jid[i]) || strchr("@.-_+", jid[i]) ? jid[i] : '_';
  safe[i] = 0;
  snprintf(out_, n, "%s/log/%s", cache, safe[0] == '.' ? "_" : safe);
}

// one message of a chat: kept in the cache, shown in the list
static void add_message(Contact *c, int mine, const char *who, const char *body, time_t when) {
  char p[500], text[2001], w[64], *s;
  FILE *f;
  copy(text, sizeof(text), body);
  for (s = text; *s; s++) if (*s == '\t' || *s == '\r' || *s == '\n') *s = ' ';
  copy(w, sizeof(w), who);
  clean(w);
  logpath(p, sizeof(p), c->jid);
  if (when <= c->when && (f = fopen(p, "r"))) {   // an older one, out of an archive that repeats itself: already here?
    char line[2300], want[2100];
    int there = 0;
    snprintf(want, sizeof(want), "%ld\t%c\t%s\t%s\n", (long)when, mine ? 'o' : 'i', w, text);
    while (!there && fgets(line, sizeof(line), f)) there = !strcmp(line, want);
    fclose(f);
    if (there) return;
  }
  if ((f = fopen(p, "a"))) { fprintf(f, "%ld\t%c\t%s\t%s\n", (long)when, mine ? 'o' : 'i', w, text); fclose(f); }
  if (when >= c->when) {
    c->when = when;
    snprintf(c->last, sizeof(c->last), "%s%s%s%.120s", mine ? "You: " : c->room ? w : "", !mine && c->room ? ": " : "", "", text);
    clean(c->last);
  }
  if (mine) c->unread = 0;
  else if (strcmp(openjid, c->jid)) c->unread++;
  if (!strcmp(openjid, c->jid)) chatdirty = 1;
  dirty = 1;
}

// state kept across starts
static void save_state(void) {
  char p[400], t[410];
  FILE *f;
  int i;
  path(p, sizeof(p), cache, "state");
  snprintf(t, sizeof(t), "%s.tmp", p);
  if (!(f = fopen(t, "w"))) return;
  fprintf(f, "L\t%s\nS\t%c\n", lastid, mystatus);
  for (i = 0; i < ncon; i++) {
    Contact *c = &con[i];
    if (c->when || c->room || c->unread) fprintf(f, "%c\t%s\t%ld\t%d\t%s\t%s\t%s\n", c->room ? 'R' : 'C', c->jid, (long)c->when, c->unread, c->nick, c->name, c->last);
  }
  fclose(f);
  rename(t, p);
}
static void load_state(void) {
  char p[400], line[500], *fld[7], *s;
  FILE *f;
  int i;
  path(p, sizeof(p), cache, "state");
  if (!(f = fopen(p, "r"))) return;
  while (fgets(line, sizeof(line), f)) {
    line[strcspn(line, "\n")] = 0;
    for (i = 0, s = line; i < 7; i++) fld[i] = s ? strsep(&s, "\t") : "";
    if (!strcmp(fld[0], "L")) copy(lastid, sizeof(lastid), fld[1]);
    else if (!strcmp(fld[0], "S") && fld[1][0]) mystatus = fld[1][0];
    else if ((fld[0][0] == 'R' || fld[0][0] == 'C') && jid_ok(fld[1])) {
      Contact *c = contact(fld[1]);
      if (!c) continue;
      c->room = fld[0][0] == 'R'; c->when = atol(fld[2]); c->unread = atoi(fld[3]);
      copy(c->nick, sizeof(c->nick), fld[4]); copy(c->name, sizeof(c->name), fld[5]); copy(c->last, sizeof(c->last), fld[6]);
    }
  }
  fclose(f);
}

// ------------------------------------------------------------------ the files the app reads
static int utf8_files(void) { char p[400]; path(p, sizeof(p), dir, "../utf8"); return !access(p, F_OK); }
static const unsigned short cp1252[32] = { 0x20AC, 0, 0x201A, 0x192, 0x201E, 0x2026, 0x2020, 0x2021, 0x2C6, 0x2030, 0x160, 0x2039, 0x152, 0, 0x17D, 0,
                                           0, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014, 0x2DC, 0x2122, 0x161, 0x203A, 0x153, 0, 0x17E, 0x178 };
static void to_app(const char *s, FILE *f) {   // UTF-8 as it is, or Windows-1252 with ? for the rest
  if (utf8_files()) { fputs(s, f); return; }
  while (*s) {
    unsigned char c = (unsigned char)*s++;
    unsigned cp = c;
    int more = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0, i;
    if (more) cp = c & (0x3F >> more);
    for (i = 0; i < more && (*s & 0xC0) == 0x80; i++) cp = cp << 6 | (*s++ & 0x3F);
    if (cp < 0x80 || (cp >= 0xA0 && cp < 0x100)) fputc((int)cp, f);
    else if (cp >= 0xFE00 && cp <= 0xFE0F) continue;
    else {
      for (i = 0; i < 32 && cp1252[i] != cp; i++);
      fputc(i < 32 ? 0x80 + i : '?', f);
    }
  }
}
static void from_app(const char *s, char *o, size_t n) {
  size_t k = 0;
  if (utf8_files()) { copy(o, n, s); return; }
  for (; *s && k + 4 < n; s++) {
    unsigned c = (unsigned char)*s;
    if (c >= 0x80 && c < 0xA0 && cp1252[c - 0x80]) c = cp1252[c - 0x80];
    k += put_utf8(o + k, c);
  }
  o[k] = 0;
}
static void stamp(time_t when, char *o, size_t n) {   // 09:41 today, else 24.12.
  time_t local = when + tzmin * 60, now = time(NULL) + tzmin * 60;
  struct tm a, b;
  o[0] = 0;
  if (!when) return;
  gmtime_r(&local, &a); gmtime_r(&now, &b);
  if (a.tm_year == b.tm_year && a.tm_yday == b.tm_yday) snprintf(o, n, "%02d:%02d", a.tm_hour, a.tm_min);
  else snprintf(o, n, "%02d.%02d.", a.tm_mday, a.tm_mon + 1);
}
static FILE *view_open(const char *name, char *p, char *t, size_t n) {
  path(p, n, dir, name);
  snprintf(t, n + 8, "%s.tmp", p);
  return fopen(t, "w");
}
static void status(const char *s) {
  char p[400], t[408];
  FILE *f = view_open("status", p, t, sizeof(p));
  if (!f) return;
  to_app(s, f); fputc('\n', f); fclose(f); rename(t, p);
}
static void status_ok(void) {
  char s[400];
  snprintf(s, sizeof(s), "ok %s|%c|%s", me, mystatus, note);
  status(s);
}
static int by_time(const void *a, const void *b) { const Contact *x = *(Contact *const *)a, *y = *(Contact *const *)b; return x->when < y->when ? 1 : x->when > y->when ? -1 : strcasecmp(x->name, y->name); }
static int by_group(const void *a, const void *b) {
  const Contact *x = *(Contact *const *)a, *y = *(Contact *const *)b;
  int r = x->room - y->room;
  if (!r) r = strcasecmp(x->group, y->group);
  return r ? r : strcasecmp(x->name, y->name);
}
static void write_lists(void) {   // convs: jid|name|time|unread|room|show|last|seconds     roster: jid|name|group|show|status|unread
  char p[400], t[408], line[600], when[16];
  Contact *v[MAXC];
  FILE *f;
  int i, n = 0;
  for (i = 0; i < ncon; i++) if (con[i].when) v[n++] = &con[i];
  qsort(v, (size_t)n, sizeof(v[0]), by_time);
  if ((f = view_open("convs", p, t, sizeof(p)))) {
    for (i = 0; i < n; i++) {
      stamp(v[i]->when, when, sizeof(when));
      snprintf(line, sizeof(line), "%s|%s|%s|%d|%d|%c|%s|%ld\n", v[i]->jid, v[i]->name, when, v[i]->unread, v[i]->room, v[i]->show, v[i]->last, (long)v[i]->when);
      to_app(line, f);
    }
    fclose(f); rename(t, p);
  }
  for (i = n = 0; i < ncon; i++) if (con[i].inroster || con[i].room) v[n++] = &con[i];
  qsort(v, (size_t)n, sizeof(v[0]), by_group);
  if ((f = view_open("roster", p, t, sizeof(p)))) {
    for (i = 0; i < n; i++) {
      snprintf(line, sizeof(line), "%s|%s|%s|%c|%s|%d\n", v[i]->jid, v[i]->name, v[i]->room ? "Rooms" : v[i]->group[0] ? v[i]->group : "Contacts", v[i]->show, v[i]->status, v[i]->unread);
      to_app(line, f);
    }
    fclose(f); rename(t, p);
  }
}
static void write_chat(void) {   // first line jid|name|room|show|status, then time|i or o|who|text, newest last
  char p[400], t[408], lp[500], line[2600], when[16];
  static char ring[100][2300];
  Contact *c = openjid[0] ? find(openjid) : NULL;
  FILE *f, *log;
  int n = 0, i;
  if (!c) return;
  logpath(lp, sizeof(lp), c->jid);
  if ((log = fopen(lp, "r"))) {
    while (fgets(ring[n % 100], sizeof(ring[0]), log)) n++;
    fclose(log);
  }
  if (!(f = view_open("chat", p, t, sizeof(p)))) return;
  snprintf(line, sizeof(line), "%s|%s|%d|%c|%s\n", c->jid, c->name, c->room, c->show, c->status);
  to_app(line, f);
  for (i = n > 100 ? n - 100 : 0; i < n; i++) {
    char *s = ring[i % 100], *w, *dirc, *who;
    s[strcspn(s, "\n")] = 0;
    w = strsep(&s, "\t"); dirc = strsep(&s, "\t"); who = strsep(&s, "\t");
    if (!s || !w || !dirc || !who) continue;
    stamp(atol(w), when, sizeof(when));
    snprintf(line, sizeof(line), "%s|%s|%s|%s\n", when, dirc, who, s);
    to_app(line, f);
  }
  fclose(f); rename(t, p);
}

// ------------------------------------------------------------------ stanzas
static time_t when_of(const Node *delay) {   // XEP-0203: 2026-12-26T09:41:00Z or with .123 or +01:00
  struct tm tm = { 0 };
  const char *s = attr(delay, "stamp"), *z;
  int oh = 0, om = 0;
  time_t t;
  if (!s || sscanf(s, "%d-%d-%dT%d:%d:%d", &tm.tm_year, &tm.tm_mon, &tm.tm_mday, &tm.tm_hour, &tm.tm_min, &tm.tm_sec) != 6) return time(NULL);
  tm.tm_year -= 1900; tm.tm_mon--;
  t = timegm(&tm);
  z = strlen(s) > 19 ? strpbrk(s + 19, "+-") : NULL;
  if (z && sscanf(z + 1, "%d:%d", &oh, &om) == 2) t -= (*z == '+' ? 1 : -1) * (oh * 3600 + om * 60);
  return t;
}

// a message, live, carried over from another of my devices (mine: sent by me) or out of the archive
static void message(const Node *m, time_t when, const char *archive_id) {
  const char *type = aval(m, "type"), *body = text_of(kid(m, "body", NULL)), *id = aval(m, "id");
  char from[130], to[130], key[200], nick[64] = "";
  const char *slash;
  const Node *sid, *delay;
  Contact *c;
  int mine;
  if (!strcmp(type, "error")) return;
  if (kid(m, "encrypted", "eu.siacs.conversations.axolotl") || kid(m, "encryption", "urn:xmpp:eme:0")) body = "[encrypted: this app cannot read it]";
  if (!body[0]) return;
  bare(aval(m, "from"), from, sizeof(from));
  bare(aval(m, "to"), to, sizeof(to));
  if (!from[0]) return;
  if ((delay = kid(m, "delay", "urn:xmpp:delay"))) when = when_of(delay);
  sid = kid(m, "stanza-id", "urn:xmpp:sid:0");
  if (!strcmp(type, "groupchat")) {
    c = find(from);
    if (!c || !c->room) return;
    slash = strchr(aval(m, "from"), '/');
    if (!slash) return;
    copy(nick, sizeof(nick), slash + 1);
    mine = !strcmp(nick, c->nick);
    snprintf(key, sizeof(key), "%.60s|%.20s|%.90s", from, nick, sid && !strcmp(aval(sid, "by"), from) ? aval(sid, "id") : id[0] ? id : body);
    if (was_seen(key)) return;
    if (delay && when <= c->when) return;   // room history that is already here
    add_message(c, mine, mine ? "You" : nick, body, when);
    return;
  }
  mine = !strcmp(from, me);
  if (!archive_id && sid && !strcmp(aval(sid, "by"), me)) archive_id = aval(sid, "id");
  if (archive_id && archive_id[0]) {
    snprintf(key, sizeof(key), "A%.90s", archive_id);
    if (was_seen(key)) return;
    copy(lastid, sizeof(lastid), archive_id);
  }
  if (id[0]) {
    snprintf(key, sizeof(key), "%c%.40s|%.50s", mine ? 'o' : 'i', mine ? to : from, id);
    if (was_seen(key)) return;
  }
  c = contact(mine ? to : from);
  if (!c || !c->jid[0] || c->room) return;
  add_message(c, mine, mine ? "You" : c->name, body, when);
}

static void roster_item(const Node *it) {
  char jid[130];
  const char *sub = aval(it, "subscription");
  Contact *c;
  bare(aval(it, "jid"), jid, sizeof(jid));
  if (!jid[0] || strlen(jid) > 120 || strchr(jid, '|')) return;
  if (!strcmp(sub, "remove")) { if ((c = find(jid))) c->inroster = 0; dirty = 1; return; }
  if (!(c = contact(jid))) return;
  c->inroster = 1;
  if (aval(it, "name")[0]) copy(c->name, sizeof(c->name), aval(it, "name"));
  copy(c->group, sizeof(c->group), text_of(kid(it, "group", NULL)));
  clean(c->name); clean(c->group);
  dirty = 1;
}

static void presence(const Node *p) {
  const char *type = aval(p, "type"), *from = aval(p, "from"), *slash = strchr(from, '/'), *show, *res = slash ? slash + 1 : "";
  char jid[130];
  Contact *c;
  bare(from, jid, sizeof(jid));
  c = find(jid);
  if (!strcmp(type, "subscribe")) {
    if (c && c->inroster) sendx("<presence to='%s' type='subscribed'/>", jid);
    else snprintf(note, sizeof(note), "%.90s wants to add you: add them to accept", jid);
    dirty = 1; return;
  }
  if (!c) return;
  if (c->room) {
    if (!strcmp(type, "error")) { snprintf(note, sizeof(note), "%.90s did not let you in", c->name); c->show = 'x'; dirty = 1; return; }
    if (!strcmp(res, c->nick)) { c->show = !strcmp(type, "unavailable") ? 'x' : 'o'; dirty = 1; }
    return;
  }
  if (!strcmp(type, "unavailable")) {
    if (!strcmp(res, c->res)) { c->show = 'x'; c->status[0] = 0; dirty = 1; }
    return;
  }
  if (type[0]) return;
  show = text_of(kid(p, "show", NULL));
  c->show = !strcmp(show, "dnd") ? 'd' : !strcmp(show, "away") || !strcmp(show, "xa") ? 'a' : 'o';
  copy(c->res, sizeof(c->res), res);
  copy(c->status, sizeof(c->status), text_of(kid(p, "status", NULL)));
  clean(c->status);
  dirty = 1;
}

static void send_presence(void) {
  const char *show = mystatus == 'a' ? "away" : mystatus == 'd' ? "dnd" : NULL;
  if (show) sendx("<presence><show>%s</show></presence>", show);
  else send_str("<presence/>");
}
static void join_room(Contact *c) {
  char to[200], since[32];
  time_t t = c->when ? c->when : time(NULL) - 2 * 86400;
  struct tm tm;
  if (!c->nick[0]) copy(c->nick, sizeof(c->nick), user);
  gmtime_r(&t, &tm);
  strftime(since, sizeof(since), "%Y-%m-%dT%H:%M:%SZ", &tm);
  snprintf(to, sizeof(to), "%s/%s", c->jid, c->nick);
  sendx("<presence to='%s'><x xmlns='http://jabber.org/protocol/muc'><history maxstanzas='50' since='%s'/></x></presence>", to, since);
}
static void ask_archive(void) {   // what came while this Kindle was away; the first time, the newest 50
  if (lastid[0]) sendx("<iq type='set' id='mam'><query xmlns='urn:xmpp:mam:2' queryid='c'><set xmlns='http://jabber.org/protocol/rsm'><max>100</max><after>%s</after></set></query></iq>", lastid);
  else send_str("<iq type='set' id='mam'><query xmlns='urn:xmpp:mam:2' queryid='c'><set xmlns='http://jabber.org/protocol/rsm'><max>50</max><before/></set></query></iq>");
}

static void handle(const Node *n) {
  char from[130];
  bare(aval(n, "from"), from, sizeof(from));
  if (!strcmp(n->name, "stream:error")) die("the server ended the connection (%s)", n->child ? n->child->name : "stream error");
  if (!strcmp(n->name, "presence")) { presence(n); return; }
  if (!strcmp(n->name, "message")) {
    const Node *r = kid(n, "result", "urn:xmpp:mam:2"), *cr = kid(n, "received", "urn:xmpp:carbons:2"), *cs = kid(n, "sent", "urn:xmpp:carbons:2");
    // only my own server may hand me an archived or carried-over message: anyone else could otherwise make one up
    if (r || cr || cs) {
      const Node *fw, *inner;
      if (from[0] && strcmp(from, me)) return;
      fw = kid(r ? r : cr ? cr : cs, "forwarded", "urn:xmpp:forward:0");
      inner = kid(fw, "message", NULL);
      if (!inner) return;
      if (r) message(inner, when_of(kid(fw, "delay", "urn:xmpp:delay")), aval(r, "id"));
      else message(inner, time(NULL), NULL);
      return;
    }
    message(n, time(NULL), NULL);
    return;
  }
  if (!strcmp(n->name, "iq")) {
    const char *type = aval(n, "type"), *id = aval(n, "id");
    const Node *q = kid(n, "query", "jabber:iq:roster");
    if (q && (!from[0] || !strcmp(from, me))) {
      const Node *it;
      for (it = q->child; it; it = it->next) if (!strcmp(it->name, "item")) roster_item(it);
      if (!strcmp(type, "set")) sendx("<iq type='result' id='%s'/>", id);
      return;
    }
    if (!strcmp(id, "mam")) {
      const Node *fin = kid(n, "fin", "urn:xmpp:mam:2");
      if (!strcmp(type, "error") && lastid[0]) { lastid[0] = 0; ask_archive(); return; }   // the id is gone from the archive
      if (fin) {
        const char *last = text_of(kid(kid(fin, "set", NULL), "last", NULL));
        if (last[0]) copy(lastid, sizeof(lastid), last);
        if (strcmp(aval(fin, "complete"), "true") && last[0]) { static int rounds; if (++rounds < 10) ask_archive(); }
      }
      return;
    }
    if (!strcmp(type, "get") && kid(n, "ping", "urn:xmpp:ping")) { sendx("<iq type='result' id='%s' to='%s'/>", id, aval(n, "from")); return; }
    if (!strcmp(type, "get") || !strcmp(type, "set"))
      sendx("<iq type='error' id='%s' to='%s'><error type='cancel'><service-unavailable xmlns='urn:ietf:params:xml:ns:xmpp-stanzas'/></error></iq>", id, aval(n, "from"));
  }
}

// ------------------------------------------------------------------ what the app asks
static void new_id(char *o, size_t n) {
  unsigned char r[8];
  if (RAND_bytes(r, sizeof(r)) != 1) memset(r, 7, sizeof(r));
  snprintf(o, n, "k%02x%02x%02x%02x%02x%02x%02x%02x", r[0], r[1], r[2], r[3], r[4], r[5], r[6], r[7]);
}
static void request(char *line) {
  char *cmd = strsep(&line, " "), jid[130], id[24], body[4000];
  Contact *c;
  if (!strcmp(cmd, "close")) { openjid[0] = 0; return; }
  if (!strcmp(cmd, "status") && line && strchr("oad", line[0])) { mystatus = line[0]; send_presence(); dirty = 1; return; }
  if (!line) return;
  cmd = cmd ? cmd : "";
  { char *a = strsep(&line, " "); bare(a, jid, sizeof(jid)); }
  if (!jid_ok(jid)) { snprintf(note, sizeof(note), "that is not an address (name@server)"); dirty = 1; return; }
  note[0] = 0;
  if (!strcmp(cmd, "open")) {
    if (!(c = contact(jid))) return;
    copy(openjid, sizeof(openjid), jid);
    c->unread = 0; dirty = chatdirty = 1;
  } else if (!strcmp(cmd, "send") && line && line[0]) {
    if (!(c = contact(jid))) return;
    from_app(line, body, sizeof(body));
    new_id(id, sizeof(id));
    if (c->room) {
      sendx("<message to='%s' type='groupchat' id='%s'><body>%s</body></message>", jid, id, body);   // the room sends it back
    } else {
      char key[200];
      sendx("<message to='%s' type='chat' id='%s'><body>%s</body><origin-id xmlns='urn:xmpp:sid:0' id='%s'/></message>", jid, id, body, id);
      snprintf(key, sizeof(key), "o%.40s|%.50s", jid, id);
      was_seen(key);
      add_message(c, 1, "You", body, time(NULL));
    }
  } else if (!strcmp(cmd, "add")) {
    if (!(c = contact(jid))) return;
    c->inroster = 1;
    new_id(id, sizeof(id));
    sendx("<iq type='set' id='%s'><query xmlns='jabber:iq:roster'><item jid='%s'/></query></iq>", id, jid);
    sendx("<presence to='%s' type='subscribed'/>", jid);
    sendx("<presence to='%s' type='subscribe'/>", jid);
    dirty = 1;
  } else if (!strcmp(cmd, "join")) {
    if (!(c = contact(jid))) return;
    c->room = 1; join_room(c); dirty = 1;
  } else if (!strcmp(cmd, "leave")) {
    if (!(c = find(jid)) || !c->room) return;
    sendx("<presence to='%s' type='unavailable'/>", jid);
    c->room = 0; c->show = 'x'; dirty = 1;
  }
}
static void requests(void) {
  char p[400], run[408], line[4100];
  FILE *f;
  path(p, sizeof(p), dir, "request");
  snprintf(run, sizeof(run), "%s.run", p);
  if (access(p, F_OK) || rename(p, run)) return;
  if ((f = fopen(run, "r"))) {
    while (fgets(line, sizeof(line), f)) { line[strcspn(line, "\r\n")] = 0; if (line[0]) request(line); }
    fclose(f);
  }
  unlink(run);
}

// ------------------------------------------------------------------ running
static int wanted(void) {   // the app is open and the screen is not locked
  char p[400];
  path(p, sizeof(p), dir, "../active");
  if (access(p, F_OK)) return 0;
  path(p, sizeof(p), dir, "../../asleep");
  if (!access(p, F_OK)) return 0;
  path(p, sizeof(p), dir, "on");   // switched on in Chat > Services
  return !access(p, F_OK);
}
static void on_exit_note(void) { save_state(); }
static void run(void) {
  Node *n;
  time_t lastrx, lastping = time(NULL);
  int i, closed = 0;
  char p[400];
  path(p, sizeof(p), cache, "log");
  mkdir(cache, 0700); mkdir(p, 0700);
  load_state();
  status("busy connecting");
  sign_in();
  atexit(on_exit_note);
  send_str("<iq type='get' id='roster'><query xmlns='jabber:iq:roster'/></iq>");
  send_str("<iq type='set' id='carbons'><enable xmlns='urn:xmpp:carbons:2'/></iq>");
  ask_archive();
  send_presence();
  for (i = 0; i < ncon; i++) if (con[i].room) join_room(&con[i]);
  dirty = 1;
  lastrx = time(NULL);
  while (wanted()) {
    requests();
    while ((n = next_stanza(&closed))) { handle(n); node_free(n); }
    if (closed) die("the server closed the connection");
    if (dirty || chatdirty) {
      write_lists();
      if (chatdirty) write_chat();
      save_state();
      status_ok();
      dirty = chatdirty = 0;
    }
    i = fill(700);
    if (i < 0) die("the server closed the connection");
    if (i > 0) lastrx = time(NULL);
    if (time(NULL) - lastrx > 150) die("the connection went silent");
    if (time(NULL) - lastping > 60) { lastping = time(NULL); send_str("<iq type='get' id='ping'><ping xmlns='urn:xmpp:ping'/></iq>"); }
  }
  send_str("<presence type='unavailable'/></stream:stream>");
}

static void account(void) {
  char jid[200], srv[200], *at, *colon;
  if (!fgets(jid, sizeof(jid), stdin) || !fgets(pass, sizeof(pass), stdin)) die("no account");
  if (!fgets(srv, sizeof(srv), stdin)) srv[0] = 0;
  jid[strcspn(jid, "\r\n")] = 0; pass[strcspn(pass, "\r\n")] = 0; srv[strcspn(srv, "\r\n")] = 0;
  bare(jid, me, sizeof(me));
  if (!jid_ok(me)) die("the address should look like name@server");
  if (!pass[0]) die("the password is missing");
  at = strchr(me, '@');
  snprintf(user, sizeof(user), "%.*s", (int)(at - me), me);
  copy(domain, sizeof(domain), at + 1);
  port = 5222;
  if (srv[0]) {
    copy(host, sizeof(host), srv);
    if ((colon = strrchr(host, ':'))) { *colon = 0; port = atoi(colon + 1); }
    if (!host[0] || port < 1 || port > 65535) die("the server should be a name or name:port");
  } else if (!srv_lookup(domain, host, sizeof(host), &port)) copy(host, sizeof(host), domain);
}

int main(int argc, char **argv) {
  signal(SIGPIPE, SIG_IGN);
  umask(077);
  if (argc == 3 && !strcmp(argv[1], "check")) {
    cafile = argv[2];
    account();
    sign_in();
    send_str("</stream:stream>");
    return 0;
  }
  if (argc != 6 || strcmp(argv[1], "run")) die("usage: pumpkin-chat run DIR CACHE CAFILE TZMINUTES | check CAFILE");
  copy(dir, sizeof(dir), argv[2]);
  copy(cache, sizeof(cache), argv[3]);
  cafile = argv[4];
  tzmin = atoi(argv[5]);
  account();
  run();
  return 0;
}
