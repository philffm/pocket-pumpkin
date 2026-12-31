// smarthome.h: what an app needs for the smart home layer (docs/SMARTHOME.md). smarthome.sh does the network and writes
// PALM/SmartHome/{sources,devices,detail,status}; the app reads them and appends to PALM/SmartHome/request. An app shows
// devices by kind and by what they can do, never by which system they come from.
//   shOpen(vol, true)  while the devices are on screen (the helper only works then); shOpen(vol, false) on the way out
//   shChanged()        true once when something was written since the last call
//   shDevices(d, max), shSet(&d, "power", "toggle")
#ifndef SMARTHOME_H
#define SMARTHOME_H

#define SH_DIR "/PALM/SmartHome"

typedef struct {
  char source[12], id[56], kind[8], room[28], name[40], state[14], value[20], max[8], can[32];
} ShDevice;

static UInt16 shVol;
static UInt32 shSum;

static char *shRead(const char *path) {
  FileRef f;
  UInt32 size = 0, got = 0;
  char *p;
  if (VFSFileOpen(shVol, path, vfsModeRead, &f) != errNone) return NULL;
  VFSFileSize(f, &size);
  if ((p = MemPtrNew(size + 1)) != NULL) { VFSFileRead(f, size, p, &got); p[got] = 0; }
  VFSFileClose(f);
  return p;
}

static void shRequest(const char *line) {   // one line for the helper
  FileRef f;
  UInt32 size = 0;
  const char *path = SH_DIR "/request";
  if (VFSFileOpen(shVol, path, vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(shVol, path) != errNone || VFSFileOpen(shVol, path, vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileWrite(f, 1, "\n", NULL);
  VFSFileClose(f);
}

static void shOpen(UInt16 vol, Boolean on) {
  shVol = vol;
  shSum = 0;
  VFSDirCreate(vol, "/PALM");
  VFSDirCreate(vol, SH_DIR);
  if (on) VFSFileCreate(vol, SH_DIR "/active"); else VFSFileDelete(vol, SH_DIR "/active");
}

static Boolean shChanged(void) {
  static const char *file[4] = { SH_DIR "/devices", SH_DIR "/detail", SH_DIR "/sources", SH_DIR "/status" };
  UInt32 h = 1;
  UInt16 i;
  char *s, *p;
  for (i = 0; i < 4; i++) if ((s = shRead(file[i])) != NULL) {
    for (p = s; *p; p++) h = h * 31 + (UInt8)*p;
    h = h * 31 + 7;
    MemPtrFree(s);
  }
  if (h == shSum) return false;
  shSum = h;
  return true;
}

// the next field of a line "a|b|c"; stops at the end of the line
static char *shField(char *p, char *out, UInt16 max) {
  UInt16 i = 0;
  while (*p && *p != '|' && *p != '\n' && *p != '\r') { if (i < max - 1) out[i++] = *p; p++; }
  out[i] = 0;
  if (*p == '|') p++;
  return p;
}

static UInt16 shDevices(ShDevice *d, UInt16 max) {
  char *s = shRead(SH_DIR "/devices"), *p;
  UInt16 n = 0;
  if (!s) return 0;
  for (p = s; *p && n < max; ) {
    ShDevice *e = &d[n];
#define SH_GET(f) p = shField(p, e->f, sizeof(e->f))
    SH_GET(source); SH_GET(id); SH_GET(kind); SH_GET(room); SH_GET(name); SH_GET(state); SH_GET(value); SH_GET(max); SH_GET(can);
#undef SH_GET
    while (*p && *p != '\n') p++;
    if (*p) p++;
    if (e->id[0]) n++;
  }
  MemPtrFree(s);
  return n;
}

static Boolean shCan(const ShDevice *d, const char *what) {   // "what" is one of the words in "can"
  const char *p = d->can;
  UInt16 n = StrLen(what);
  while (*p) {
    if (!StrNCompare(p, what, n) && (p[n] == ',' || !p[n])) return true;
    while (*p && *p != ',') p++;
    if (*p) p++;
  }
  return false;
}

static void shSet(const ShDevice *d, const char *what, const char *value) {
  char line[96];
  StrPrintF(line, "set %s %s %s %s", d->source, d->id, what, value);
  shRequest(line);
}

#endif
