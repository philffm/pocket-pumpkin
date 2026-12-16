#!/usr/bin/env python3
"""The emoji page of the Unicode plug-in: a few pixel pictures at U+E000.. (private use), written as a page font
(unscii_8_E0_high.txt 16x16 at 144 dpi, unscii_8_E0_low.txt 8x8 at 72 dpi) like the Unscii pages.
mail.lua writes these characters for the emoji in emoji.lua's PIC table when the app shows UTF-8.

usage: emoji_page.py DST [ASCENT]"""
import os, sys
dst = sys.argv[1]; asc = int(sys.argv[2]) if len(sys.argv) > 2 else 16
ART = {   # index -> 8x8 picture; the order is the one in emoji.lua's PIC table
 0: ["--####--", "-#----#-", "#-#--#-#", "#------#", "#-#--#-#", "#--##--#", "-#----#-", "--####--"],   # smile
 1: ["--####--", "-#----#-", "#-#--#-#", "#------#", "#-####-#", "#--##--#", "-#----#-", "--####--"],   # grin
 2: ["--####--", "-#----#-", "#-#-##-#", "#------#", "#-#--#-#", "#--##--#", "-#----#-", "--####--"],   # wink
 3: ["--####--", "-#----#-", "#-#--#-#", "#------#", "#--##--#", "#-#--#-#", "-#----#-", "--####--"],   # sad
 4: ["-##--##-", "########", "########", "########", "-######-", "--####--", "---##---", "--------"],   # heart
 5: ["---##---", "---##---", "-#####--", "-######-", "-######-", "-######-", "-######-", "--####--"],   # thumbs up
 6: ["--####--", "-######-", "-######-", "-######-", "-######-", "-#####--", "---##---", "---##---"],   # thumbs down
 7: ["---#----", "---##---", "--###---", "-#####--", "-######-", "-######-", "--####--", "---##---"],   # fire
 8: ["---##---", "---##---", "########", "-######-", "--####--", "-##--##-", "##----##", "--------"],   # star
 9: ["#--##--#", "--####--", "-######-", "########", "########", "-######-", "--####--", "#--##--#"],   # sun
 10: ["--------", "------##", "-----##-", "#---##--", "##-##---", "-###----", "--#-----", "--------"],   # check
 11: ["##----##", "###--###", "-######-", "--####--", "--####--", "-######-", "###--###", "##----##"],   # cross
 12: ["########", "##----##", "#-#--#-#", "#--##--#", "#--##--#", "#------#", "#------#", "########"],   # mail
}
def out(path, rows_by_glyph, scale, ascent):
    t = ['fontType 37376' if 'high' in path else 'fontType 36864', f'ascent {ascent}', 'descent 0', '']
    for g, rows in rows_by_glyph.items():
        t.append(f'GLYPH {g}')
        for r in rows:
            s = ''.join(c * scale for c in r)
            t += [s] * scale
        t.append('')
    open(path, 'w').write('\n'.join(t))
os.makedirs(dst, exist_ok=True)
out(os.path.join(dst, 'unscii_8_E0_high.txt'), ART, 2, asc)
out(os.path.join(dst, 'unscii_8_E0_low.txt'), ART, 1, asc // 2)
