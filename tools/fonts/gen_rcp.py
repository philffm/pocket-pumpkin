#!/usr/bin/env python3
"""Make the resource.rcp of the Unicode plug-in from page files.

usage: gen_rcp.py DIR PAGE...   (PAGE = two hex digits: the high byte of the characters, e.g. 04 = Cyrillic)

DIR holds, for every page, <prefix>_XX_low.txt (72 dpi) and <prefix>_XX_high.txt (144 dpi), in the font text format
of PumpkinOS's pilrc (the Unscii pages in PumpkinOS's src/unscii are in it; hex2pages.py makes the same from a
GNU Unifont .hex). Pages that are missing are left out. Prints the rcp."""
import os, sys
d, pages = sys.argv[1], sys.argv[2:]
prefix = "unscii_8"
n = 0
for p in pages:
    low, high = f"{prefix}_{p}_low.txt", f"{prefix}_{p}_high.txt"
    if not (os.path.exists(os.path.join(d, low)) and os.path.exists(os.path.join(d, high))):
        sys.stderr.write(f"page {p}: no files, left out\n"); continue
    print(f'FONTFAMILY ID {0x3000 + int(p, 16)} FONTID {128 + n % 100}\nBEGIN\n  FONT "{low}" DENSITY 72\n  FONT "{high}" DENSITY 144\nEND\n')
    n += 1
