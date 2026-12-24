// Family sync: the merge of the op logs of the family's Kindles. No Palm calls in here, so it can be tested on a computer.
// A log line: "<seconds> <op> <hash8> <payload>"; op a = the entry exists (payload who|kind|list|day|mins|pad|text),
// d = it is gone, c = ticked (payload 0 or 1). The hash is the identity of an entry (its content). The newest line of a
// hash wins, separately for "exists" and "ticked". Every Kindle appends to its own log (ops-<id>.log); the others' logs
// are read as one text (remote.txt). Clocks of the Kindles should be right (they are set from the network).
#ifndef FAMSYNC_H
#define FAMSYNC_H
#define FS_MAX 300
typedef struct {
  UInt32 hash, stampE, stampC, day;
  UInt16 mins, pad;
  UInt8 exist, done, inDb, kind, list;
  char name[14], text[64];
} FsEnt;

static void fsClean(char *s) { for (; *s; s++) if (*s == '|' || *s == '\n' || *s == '\r') *s = ' '; }

static UInt32 fsHash(UInt8 kind, const char *name, UInt8 list, UInt32 day, UInt16 mins, UInt16 pad, const char *text) {
  UInt32 h = 2166136261u;
  char t[200];
  const char *p;
  StrPrintF(t, "%u|%s|%u|%lu|%u|%u|%s", kind, name, list, (unsigned long)day, mins, pad, text);
  for (p = t; *p; p++) { h ^= (UInt8)*p; h *= 16777619u; }
  return h;
}

static UInt32 fsNum(const char **p) {
  UInt32 v = 0;
  while (**p >= '0' && **p <= '9') { v = v * 10 + (UInt32)(**p - '0'); (*p)++; }
  return v;
}
static UInt32 fsHex(const char **p) {
  UInt32 v = 0;
  for (;; (*p)++) {
    char c = **p;
    if (c >= '0' && c <= '9') v = v * 16 + (UInt32)(c - '0');
    else if (c >= 'a' && c <= 'f') v = v * 16 + (UInt32)(c - 'a' + 10);
    else break;
  }
  return v;
}

static FsEnt *fsFind(FsEnt *t, UInt16 *n, UInt32 hash, Boolean make) {
  UInt16 i;
  for (i = 0; i < *n; i++) if (t[i].hash == hash) return &t[i];
  if (!make || *n >= FS_MAX) return NULL;
  MemSet(&t[*n], sizeof(FsEnt), 0);
  t[*n].hash = hash;
  return &t[(*n)++];
}

// one line (without its newline)
static void fsLine(FsEnt *t, UInt16 *n, const char *l) {
  UInt32 stamp, hash;
  char op;
  FsEnt *e;
  const char *p = l;
  stamp = fsNum(&p);
  if (*p != ' ') return;
  op = *++p;
  if (*++p != ' ') return;
  p++;
  hash = fsHex(&p);
  if (*p == ' ') p++;
  if (op == 'a') {
    UInt16 k;
    e = fsFind(t, n, hash, true);
    if (!e || stamp < e->stampE) return;
    e->stampE = stamp; e->exist = 1;
    for (k = 0; *p && *p != '|' && k < sizeof(e->name) - 1; p++) e->name[k++] = *p;
    e->name[k] = 0;
    if (*p == '|') p++;
    e->kind = (UInt8)fsNum(&p); if (*p == '|') p++;
    e->list = (UInt8)fsNum(&p); if (*p == '|') p++;
    e->day = fsNum(&p); if (*p == '|') p++;
    e->mins = (UInt16)fsNum(&p); if (*p == '|') p++;
    e->pad = (UInt16)fsNum(&p); if (*p == '|') p++;
    for (k = 0; *p && k < sizeof(e->text) - 1; p++) e->text[k++] = *p;
    e->text[k] = 0;
  } else if (op == 'd') {
    e = fsFind(t, n, hash, true);
    if (e && stamp >= e->stampE) { e->stampE = stamp; e->exist = 0; }
  } else if (op == 'c') {
    e = fsFind(t, n, hash, true);
    if (e && stamp >= e->stampC) { e->stampC = stamp; e->done = (UInt8)(*p == '1'); }
  }
}

// a whole text, lines cut at newlines (the text is changed: the newlines become zeros)
static void fsParse(FsEnt *t, UInt16 *n, char *buf, UInt32 len) {
  UInt32 i, start = 0;
  for (i = 0; i <= len; i++) {
    if (i == len || buf[i] == '\n') {
      if (i < len) buf[i] = 0;
      if (i > start) fsLine(t, n, buf + start);
      start = i + 1;
    }
  }
}
#endif
