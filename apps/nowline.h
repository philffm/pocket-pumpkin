// What plays (audio.sh, started from Listen), for Home and the lock screen. Reads PALM/Audio/now, which audio.sh keeps ("key: value").
// 0 nothing, 1 playing, 2 paused; out: "Title - Artist" (a station: its name), at least 64 long.
static void nowField(const char *all, const char *key, char *out, UInt16 max) {
  const char *p = StrStr(all, key);
  UInt16 n = 0;
  if (p) for (p += StrLen(key); *p && *p != '\n' && n < max - 1; p++) out[n++] = *p;
  out[n] = 0;
}
static UInt16 nowLine(char *out, UInt16 max) {
  UInt16 vol, state = 0;
  UInt32 it = vfsIteratorStart, got = 0;
  FileRef f;
  char all[400], title[80], artist[48];
  out[0] = 0;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, "/PALM/Audio/now", vfsModeRead, &f) != errNone) return 0;
  VFSFileRead(f, sizeof(all) - 1, all, &got);
  VFSFileClose(f);
  all[got] = 0;
  if (StrStr(all, "state: play")) state = 1;
  else if (StrStr(all, "state: pause")) state = 2;
  nowField(all, "title: ", title, sizeof(title));
  nowField(all, "artist: ", artist, sizeof(artist));
  if (!state || !title[0]) return 0;
  StrNCopy(out, title, max - 1); out[max - 1] = 0;
  if (artist[0] && StrCompare(artist, "Radio") && StrLen(out) + StrLen(artist) + 4 < max) { StrCat(out, " - "); StrCat(out, artist); }
  return state;
}
// cut to w in the current font (WinDrawTruncChars doesn't in double density); s needs 2 spare bytes
static void nowFit(char *s, Coord w) {
  UInt16 len = StrLen(s);
  if (FntCharsWidth(s, len) <= w) return;
  while (len && FntCharsWidth(s, len) + FntCharsWidth("..", 2) > w) len--;
  StrCopy(s + len, "..");
}
