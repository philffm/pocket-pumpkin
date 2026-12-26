# Makes apps/emoji.h from pumpkinos-kindle/emoji_pic.lua: emoji code point -> picture index on the Unicode plug-in's emoji pages
# (shown as U+E000 + index). meshd turns incoming emoji into those and outgoing ones back.  python3 gen_emoji.py > ../../apps/emoji.h
import re, sys
t = open(sys.argv[1] if len(sys.argv) > 1 else '../../pumpkinos-kindle/emoji_pic.lua', encoding='utf-8').read()
m = sorted((int(a, 16), int(b)) for a, b in re.findall(r'\[0x([0-9A-Fa-f]+)\] = (\d+)', t))
print('// made by tools/mesh/gen_emoji.py from emoji_pic.lua: do not edit. The one place that knows which emoji has a picture')
print('// on the Unicode plug-in\'s pages (shown as U+E000 + picture number): used by the plug-in, apps and helpers.')
print('#define NEMO %d' % len(m))
print('static const unsigned emo_cp[NEMO] = {' + ','.join('0x%X' % c for c, _ in m) + '};   // sorted')
print('static const unsigned short emo_ix[NEMO] = {' + ','.join(str(i) for _, i in m) + '};')
print("""static inline int emo_find(unsigned cp) {   // the picture's number, -1: none
  int lo = 0, hi = NEMO - 1;
  while (lo <= hi) { int mid = (lo + hi) / 2; if (emo_cp[mid] == cp) return emo_ix[mid]; if (emo_cp[mid] < cp) lo = mid + 1; else hi = mid - 1; }
  return -1;
}
static inline unsigned emo_back(unsigned cp) {   // a picture code point to the emoji it stands for; others stay
  if (cp >= 0xE000 && cp < 0xE000 + 1000) for (int i = 0; i < NEMO; i++) if (emo_ix[i] == cp - 0xE000) return emo_cp[i];
  return cp;
}""")
