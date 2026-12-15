// Text size for reading (Reader and Wiki): Palm's large font, or one of two larger sizes made from DejaVu
// (apps/readfonts, their FONTFAMILY resources come with each of the two apps). One setting for both,
// PALM/textsize (0, 1, 2), changed with the "Aa" button. Needs kui.h before it.
#define RF_FILE "/PALM/textsize"
#define RF_BASE 9200     // nfnt resources: size 1 plain, size 1 bold, size 2 plain, size 2 bold
#define RF_ID   140      // the font ids they become
static UInt8 rfSize, rfHave;

static void rfLoad(void) {   // once, at the start of the app
  UInt16 n;
  FileRef f;
  char c = '0';
  UInt32 got = 0, it = vfsIteratorStart;
  UInt16 card;
  rfHave = 0;
  for (n = 0; n < 4; n++) {
    MemHandle h = DmGetResource(fontExtRscType, RF_BASE + n);
    if (h && FntDefineFont((FontID)(RF_ID + n), (FontPtr)MemHandleLock(h)) == errNone) rfHave++;
  }
  if (VFSVolumeEnumerate(&card, &it) == errNone && VFSFileOpen(card, RF_FILE, vfsModeRead, &f) == errNone) { VFSFileRead(f, 1, &c, &got); VFSFileClose(f); }
  rfSize = got && c >= '0' && c <= '2' ? (UInt8)(c - '0') : 0;
}
static FontID rfFont(Boolean heading) {
  if (!rfSize || rfHave < 4) return heading ? largeBoldFont : largeFont;
  return (FontID)(RF_ID + (rfSize - 1) * 2 + (heading ? 1 : 0));
}
static void rfNext(void) {
  char s[2];
  rfSize = (UInt8)((rfSize + 1) % 3);
  s[0] = (char)('0' + rfSize); s[1] = 0;
  kWriteFile("/PALM", RF_FILE, s, 1);
}
