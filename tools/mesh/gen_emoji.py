# Makes emo.h from pumpkinos-kindle/emoji_pic.lua: emoji code point -> picture index on the Unicode plug-in's emoji pages
# (shown as U+E000 + index). meshd turns incoming emoji into those and outgoing ones back.  python3 gen_emoji.py > emo.h
import re, sys
t = open(sys.argv[1] if len(sys.argv) > 1 else '../../pumpkinos-kindle/emoji_pic.lua', encoding='utf-8').read()
m = sorted((int(a, 16), int(b)) for a, b in re.findall(r'\[0x([0-9A-Fa-f]+)\] = (\d+)', t))
print('// made by gen_emoji.py from emoji_pic.lua: do not edit')
print('#define NEMO %d' % len(m))
print('static const unsigned emo_cp[NEMO] = {' + ','.join('0x%X' % c for c, _ in m) + '};   // sorted')
print('static const unsigned short emo_ix[NEMO] = {' + ','.join(str(i) for _, i in m) + '};')
