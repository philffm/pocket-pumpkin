// meshsvc.h: the radio mesh (Meshtastic, MeshCore) as one of Chat's services. The files are the ones of PALM/Mesh that
// meshd writes (tools/mesh/meshd.c): status, channels, nodes, msgs; "send KEY TEXT" goes to request; "active" keeps
// meshd running while Chat is open. seen (read up to) and marks (your names, hidden nodes) are shared with the Mesh app.
// Included by chat.c after its readAll, fields and copy.

#define MDIR "/PALM/Mesh"
#define MMAXCH 40
#define MMAXCV 80
#define MMAXND 200

typedef struct { char key[16], name[40], line[60]; UInt16 unread; UInt32 at; } MeshConv;
typedef struct { char key[16], name[40]; Boolean hidden; } MeshNode;
static Boolean meshOn;             // set up in Mesh (PALM/Mesh/account is there)
static MeshConv meshCv[MMAXCV];
static UInt16 nmeshCv, nmeshNd, meshMax = 200;
static MeshNode *meshNd;
static char meshState[16], meshWhy[96];
static char *meshMsgs, *meshWork;  // the msgs file as read, and the copy that is split for the open chat
static UInt32 meshSum;             // the status file: meshd counts it up with every change

static Boolean meshThere(const char *path) {
  FileRef f;
  if (vol == 0xffff || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  VFSFileClose(f);
  return true;
}
static MeshConv *meshConvOf(const char *key, const char *name) {
  UInt16 i;
  for (i = 0; i < nmeshCv; i++) if (!StrCompare(meshCv[i].key, key)) return &meshCv[i];
  if (nmeshCv == MMAXCV) return NULL;
  MemSet(&meshCv[nmeshCv], sizeof(MeshConv), 0);
  copy(meshCv[nmeshCv].key, key, 16); copy(meshCv[nmeshCv].name, name, 40);
  return &meshCv[nmeshCv++];
}
static const char *meshNodeName(const char *key) {
  UInt16 i;
  for (i = 0; i < nmeshNd; i++) if (!StrCompare(meshNd[i].key, key)) return meshNd[i].name;
  return NULL;
}
// "chat|id" lines: what was read, as the Mesh app keeps it
static char meshSeen[64 * 28 + 8];
static UInt32 meshSeenOf(const char *key) {
  const char *p = meshSeen;
  UInt16 n = StrLen(key);
  while (*p) {
    if (!StrNCompare(p, key, n) && p[n] == '|') return StrAToI(p + n + 1);
    while (*p && *p != '\n') p++;
    if (*p) p++;
  }
  return 0;
}
static void meshSeenMark(const char *key, UInt32 id) {
  static char out[sizeof(meshSeen)];
  const char *p = meshSeen;
  UInt16 n = StrLen(key), k = 0, lines = 0;
  if (id <= meshSeenOf(key)) return;
  k = StrPrintF(out, "%s|%lu\n", key, id);
  while (*p && lines < 63 && k < sizeof(out) - 32) {   // the other chats as they were
    const char *e = p;
    while (*e && *e != '\n') e++;
    if (StrNCompare(p, key, n) || p[n] != '|') { MemMove(out + k, p, e - p); k += e - p; out[k++] = '\n'; lines++; }
    p = *e ? e + 1 : e;
  }
  out[k] = 0;
  StrCopy(meshSeen, out);
  kWriteFile(MDIR, MDIR "/seen", out, k);
  meshSum = 0;   // the unread counts change
}
// reads the mesh again when meshd changed something; true then
static Boolean meshLoad(void) {
  UInt32 h = 5381, dummy = 0;
  char *st, *p, *f[8];
  UInt16 i;
  meshOn = meshThere(DIR "/meshon") && meshThere(MDIR "/account");   // switched on here, set up in Mesh
  st = readAll(MDIR "/status", &h);
  if (!meshOn) { if (st) MemPtrFree(st); nmeshCv = nmeshNd = 0; meshState[0] = 0; if (meshSum) { meshSum = 0; return true; } return false; }
  if (h == meshSum) { if (st) MemPtrFree(st); return false; }
  meshSum = h;
  meshState[0] = meshWhy[0] = 0; meshMax = 200;
  for (p = st; fields(&p, f, 1); ) {
    char *v = StrChr(f[0], ' ');
    if (!v) continue;
    *v++ = 0;
    if (!StrCompare(f[0], "state")) copy(meshState, v, sizeof(meshState));
    else if (!StrCompare(f[0], "why")) copy(meshWhy, v, sizeof(meshWhy));
    else if (!StrCompare(f[0], "max")) meshMax = StrAToI(v);
  }
  if (st) MemPtrFree(st);
  nmeshNd = 0;
  if ((st = readAll(MDIR "/nodes", &dummy)) != NULL) {
    for (p = st; nmeshNd < MMAXND && fields(&p, f, 3); ) {
      MeshNode *n = &meshNd[nmeshNd++];
      copy(n->key, f[0], 16); copy(n->name, f[1], 40); n->hidden = false;
    }
    MemPtrFree(st);
  }
  if ((st = readAll(MDIR "/marks", &dummy)) != NULL) {   // key|star|hidden|your own name
    for (p = st; fields(&p, f, 4); ) for (i = 0; i < nmeshNd; i++) if (!StrCompare(meshNd[i].key, f[0])) { meshNd[i].hidden = f[2][0] == '1'; if (f[3][0]) copy(meshNd[i].name, f[3], 40); break; }
    MemPtrFree(st);
  }
  meshSeen[0] = 0;
  if ((st = readAll(MDIR "/seen", &dummy)) != NULL) { copy(meshSeen, st, sizeof(meshSeen)); MemPtrFree(st); }
  nmeshCv = 0;
  if ((st = readAll(MDIR "/channels", &dummy)) != NULL) {
    for (p = st; nmeshCv < MMAXCH && fields(&p, f, 2); ) if (f[0][0]) meshConvOf(f[0], f[1]);
    MemPtrFree(st);
  }
  if (meshMsgs) MemPtrFree(meshMsgs);
  meshMsgs = readAll(MDIR "/msgs", &dummy);
  if (meshMsgs && (p = MemPtrNew(StrLen(meshMsgs) + 1)) != NULL) {   // id|chat|from|state|time|text
    char *work = p;
    StrCopy(work, meshMsgs);
    while (fields(&p, f, 6)) {
      MeshConv *c;
      const char *nm;
      if (!f[1][0] || !f[5][0]) continue;
      nm = f[1][0] == 'd' ? meshNodeName(f[1]) : NULL;
      if (!(c = meshConvOf(f[1], nm ? nm : f[2][0] ? f[2] : f[1]))) continue;
      c->at = StrAToI(f[4]);
      StrNCopy(c->line, f[2][0] ? f[2] : "You", 20); c->line[19] = 0;
      StrCat(c->line, ": ");
      copy(c->line + StrLen(c->line), f[5], sizeof(c->line) - StrLen(c->line));
      if (!StrCompare(f[3], "in") && StrAToI(f[0]) > meshSeenOf(f[1])) c->unread++;
    }
    MemPtrFree(work);
  }
  return true;
}
static void meshAgo(UInt32 at, char *out) {   // the files carry Unix time
  Int32 d = (Int32)ktzUtc() - (Int32)at;
  if (!at) out[0] = 0;
  else if (d < 90) StrCopy(out, "now");
  else if (d < 3600) StrPrintF(out, "%ld min", d / 60);
  else if (d < 86400) StrPrintF(out, "%ld h", d / 3600);
  else StrPrintF(out, "%ld d", d / 86400);
}
static void meshRequest(const char *cmd, const char *arg, const char *text) {   // one line, appended
  static char line[300];
  FileRef f;
  UInt32 size = 0;
  StrCopy(line, cmd);
  StrCat(line, " "); StrNCat(line, arg, 40);
  if (text) { StrCat(line, " "); StrNCat(line, text, sizeof(line) - 2); }
  StrCat(line, "\n");
  if (VFSFileOpen(vol, MDIR "/request", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, MDIR "/request") != errNone || VFSFileOpen(vol, MDIR "/request", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
