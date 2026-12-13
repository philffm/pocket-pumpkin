// depline.h: the next connection, one line for Home and the lock screen ("To work 7:42 S8 +3  -  there 7:57").
// Reads what departures.sh keeps (PALM/Departures/trip_work before noon, trip_home after); live data while it
// is fresh, else the saved timetable. Nothing to show: false.
static Boolean depFrom(const char *path, char *out, Boolean fresh) {
  UInt16 vol;
  UInt32 it = vfsIteratorStart, got = 0, t, leaves;
  FileRef f;
  char *buf, *p, *q, label[12];
  DateTimeType d;
  Boolean found = false;
  if (VFSVolumeEnumerate(&vol, &it) != errNone || VFSFileOpen(vol, path, vfsModeRead, &f) != errNone) return false;
  if ((buf = MemPtrNew(8000)) == NULL) { VFSFileClose(f); return false; }
  VFSFileRead(f, 7999, buf, &got);
  VFSFileClose(f);
  buf[got] = 0;
  t = TimGetSeconds() - 2082844800UL;
  label[0] = 0;
  if (buf[0] == '#' && (!fresh || t - (UInt32)StrAToI(buf + 1) < 600) && (p = StrChr(buf, '\t')) != NULL) {
    UInt16 i;
    for (i = 0, p++; i < sizeof(label) - 1 && *p && *p != '\t' && *p != '\n'; i++) label[i] = *p++;
    label[i] = 0;
    for (p = StrChr(p, '\n'); p && p[1] && !found; p = StrChr(p + 1, '\n')) {
      char *col[7];
      UInt16 c, len;
      leaves = StrAToI(p + 1);
      if (leaves + 30 < t) continue;
      q = p + 1;
      for (c = 0; c < 7 && q; c++) { col[c] = q; q = StrChr(q, '\t'); if (q) q++; }
      if (c < 7) break;
      TimSecondsToDateTime(leaves + 2082844800UL, &d);
      StrPrintF(out, "%s %d:%02d ", label, d.hour, d.minute);
      for (len = StrLen(out), q = col[2]; *q && *q != '\t' && len < 40; q++) out[len++] = *q;
      out[len] = 0;
      if (StrAToI(col[1]) > 0) StrPrintF(out + StrLen(out), " +%d", (int)StrAToI(col[1]));
      if (col[6][0] == 'C') StrCat(out, " cancelled");
      else if (StrAToI(col[4]) > 0) {
        TimSecondsToDateTime((UInt32)StrAToI(col[4]) + 2082844800UL, &d);
        StrPrintF(out + StrLen(out), "  \xB7  there %d:%02d", d.hour, d.minute);
      }
      found = true;
    }
  }
  MemPtrFree(buf);
  return found;
}
static Boolean depLine(char *out) {
  DateTimeType now;
  { UInt16 vol; UInt32 it = vfsIteratorStart; FileRef f;   // Departures > menu: line off
    if (VFSVolumeEnumerate(&vol, &it) == errNone && VFSFileOpen(vol, "/PALM/Departures/quiet", vfsModeRead, &f) == errNone) { VFSFileClose(f); return false; } }
  const char *trip;
  char path[48];
  TimSecondsToDateTime(TimGetSeconds(), &now);
  trip = now.hour < 12 ? "work" : "home";
  StrPrintF(path, "/PALM/Departures/trip_%s", trip);
  if (depFrom(path, out, true)) return true;
  StrCat(path, ".off");
  return depFrom(path, out, false);
}
