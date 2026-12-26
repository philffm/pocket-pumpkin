// kim.h: a picture made by bin/imgdither ("KIM1", width, height (16 bit), bits per pixel, a zero, then the rows of a
// Palm bitmap), read from a file's bytes and drawn. The same layout the Reader draws.
static Boolean kimDrawData(const char *d, UInt32 len, Coord W, Coord top) {   // centred; false: not a whole picture
  Coord w, h;
  UInt8 depth, *bits;
  UInt16 rowb, rb2 = 0, err, r;
  BitmapType *bmp;
  if (len < 10 || MemCmp(d, "KIM1", 4)) return false;
  w = (Coord)((UInt8)d[4] << 8 | (UInt8)d[5]);
  h = (Coord)((UInt8)d[6] << 8 | (UInt8)d[7]);
  depth = (UInt8)d[8];
  if (w <= 0 || h <= 0 || w > W || h > 1000 || (depth != 1 && depth != 4)) return false;
  rowb = depth == 1 ? ((w + 15) / 16) * 2 : ((w + 3) / 4) * 2;
  if (len < 10 + (UInt32)rowb * h) return false;
  if (!(bmp = BmpCreate3(w, h, 0, kDensityDouble, depth, false, 0, NULL, &err))) return false;
  bits = (UInt8 *)BmpGetBits(bmp);
  BmpGetDimensions(bmp, NULL, NULL, &rb2);
  if (bits && rb2 > 0) {   // the bitmap's rows are as long as its pixels need, the file's are padded to an even number
    for (r = 0; r < h; r++) MemMove(bits + (UInt32)r * rb2, d + 10 + (UInt32)r * rowb, rb2 < rowb ? rb2 : rowb);
    WinDrawBitmap(bmp, (W - w) / 2, top);
  }
  BmpDelete(bmp);
  return true;
}
