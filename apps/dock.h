// The four dock buttons open whatever Palm's own preferences say (prefHard1CharAppCreator...). Palm OS writes
// preferences only when it shuts down cleanly, so the choice is also kept in PALM/dock (four creator codes,
// one a line): System writes it, Home applies it at every start.
static const UInt32 kDockDefault[4] = { 'date', 'addr', 'todo', 'memo' };

static void kDockSet(const UInt32 *c) {
  UInt16 i;
  for (i = 0; i < 4; i++) PrefSetPreference(prefHard1CharAppCreator + i, c[i]);
}
static void kDockWrite(UInt16 vol, const UInt32 *c) {
  char t[21];
  FileRef f;
  UInt16 i, j;
  UInt32 n;
  for (i = 0; i < 4; i++) { for (j = 0; j < 4; j++) t[i * 5 + j] = (char)(c[i] >> (24 - 8 * j)); t[i * 5 + 4] = '\n'; }
  VFSDirCreate(vol, "/PALM");
  VFSFileDelete(vol, "/PALM/dock");
  if (VFSFileCreate(vol, "/PALM/dock") != errNone || VFSFileOpen(vol, "/PALM/dock", vfsModeWrite, &f) != errNone) return;
  VFSFileWrite(f, 20, t, &n);
  VFSFileClose(f);
}
static void kDockApply(UInt16 vol) {   // nothing chosen yet (no file, or a broken one): leave things alone
  UInt32 c[4], got = 0;
  char t[21];
  FileRef f;
  UInt16 i, j;
  if (VFSFileOpen(vol, "/PALM/dock", vfsModeRead, &f) != errNone) return;
  VFSFileRead(f, 20, t, &got);
  VFSFileClose(f);
  if (got != 20) return;
  for (i = 0; i < 4; i++) {
    if (t[i * 5 + 4] != '\n') return;
    for (c[i] = 0, j = 0; j < 4; j++) c[i] = (c[i] << 8) | (UInt8)t[i * 5 + j];
  }
  kDockSet(c);
}
