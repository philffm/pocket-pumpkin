// mapreq.h: asking the map helper (maps.sh): a line appended to PALM/Offgrid/mapreq ("list", "get <id>",
// "area <lat> <lon>", "remove <id>", "stop"); the helper takes the file whole. The app has "static UInt16 vol".
#ifndef KMAPREQ_H
#define KMAPREQ_H
static void mapRequest(const char *line) {
  FileRef f;
  UInt32 size = 0;
  if (vol == 0xffff) return;
  VFSDirCreate(vol, "/PALM"); VFSDirCreate(vol, "/PALM/Offgrid");
  if (VFSFileOpen(vol, "/PALM/Offgrid/mapreq", vfsModeReadWrite, &f) != errNone) {
    if (VFSFileCreate(vol, "/PALM/Offgrid/mapreq") != errNone || VFSFileOpen(vol, "/PALM/Offgrid/mapreq", vfsModeReadWrite, &f) != errNone) return;
  }
  VFSFileSize(f, &size);
  VFSFileSeek(f, vfsOriginBeginning, size);
  VFSFileWrite(f, StrLen(line), line, NULL);
  VFSFileClose(f);
}
#endif
