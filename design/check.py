#!/usr/bin/env python3
"""Keeps the code and the design language in step.
  python3 design/check.py          print the compliance list; exit 1 if apps/kui.h disagrees with tokens.json
  python3 design/check.py --write  regenerate apps/ktokens.h from tokens.json
"""
import json, os, re, sys
here = os.path.dirname(os.path.abspath(__file__))
root = os.path.dirname(here)
tok = json.load(open(os.path.join(here, 'tokens.json')))
apps = json.load(open(os.path.join(here, 'apps.json')))

def dig(path):
    v = tok
    for k in path.split('.'): v = v[k]
    return v

def header():
    s, z, c, k = tok['size'], tok['space'], tok['stroke'], tok['check']
    lines = ['// Generated from design/tokens.json (language %s). Do not edit; run: python3 design/check.py --write' % tok['version'],
             '#ifndef KTOKENS_H', '#define KTOKENS_H']
    for name, val in [('KT_TITLE_H', s['title_h']), ('KT_TITLE_RULE', s['title_rule']), ('KT_TARGET_MIN', s['target_min']), ('KT_BUTTON_H', s['button_h']),
                      ('KT_ROW', s['row']), ('KT_ROW_RICH', s['row_rich']), ('KT_SECTION_H', s['section_head']), ('KT_BAR_H', s['bar_h']), ('KT_BAR_RULE', s['bar_rule']),
                      ('KT_MARGIN', z['margin']), ('KT_GAP', z['gap']), ('KT_GAP_MIN', z['gap_min']), ('KT_STROKE', c['line']),
                      ('KT_DOT', tok['dotted_rule']['dot']), ('KT_DOT_EVERY', tok['dotted_rule']['every']),
                      ('KT_CHECK_BOX', k['box']), ('KT_CHECK_STROKE', k['stroke']), ('KT_CHECK_TICK', k['tick']),
                      ('KT_CHECK_X0', k['tick_from'][0]), ('KT_CHECK_Y0', k['tick_from'][1]), ('KT_CHECK_X1', k['tick_turn'][0]), ('KT_CHECK_Y1', k['tick_turn'][1]),
                      ('KT_CHECK_X2', k['tick_to'][0]), ('KT_CHECK_Y2', k['tick_to'][1]), ('KT_CHECK_TOP', k['top_in_row']), ('KT_CHECK_RIGHT', k['right'])]:
        lines.append('#define %s %d' % (name, val))
    for name, key in [('KT_GRAY_INK', 'ink'), ('KT_GRAY_PAPER', 'paper'), ('KT_GRAY_SURFACE', 'surface'), ('KT_GRAY_DIMMED', 'dimmed_arrow')]:
        lines.append('#define %s 0x%02X   /* color.%s as one gray byte (red = green = blue) */' % (name, int(tok['color'][key][1:3], 16), key))
    lines.append('#endif')
    return '\n'.join(lines) + '\n'

def hexv(h): return int(h[1:3], 16)   # a gray token: its red byte

def dark_header():
    c, d = tok['color'], tok['color_dark']
    pts = {0: hexv(d['ink']), hexv(c['dimmed_arrow']): hexv(d['dimmed_arrow']), hexv(c['surface']): hexv(d['surface']), 255: hexv(d['paper'])}
    pts[d['ink_plateau']] = hexv(d['ink'])      # the ink end stays flat up to here
    pts[d['paper_plateau']] = hexv(d['paper'])  # the paper end stays flat from here
    xs = sorted(pts)
    lut = []
    for g in range(256):
        lo = max(x for x in xs if x <= g); hi = min(x for x in xs if x >= g)
        lut.append(pts[lo] if lo == hi else int(round(pts[lo] + (pts[hi] - pts[lo]) * (g - lo) / (hi - lo))))
    rows = [', '.join('%3d' % v for v in lut[i:i + 16]) for i in range(0, 256, 16)]
    return ('// Generated from design/tokens.json color_dark (language %s). Do not edit; run: python3 design/check.py --write\n'
            '// Dark mode: the gray a light-mode pixel gets when it is drawn dark.\n'
            'static const uint8_t dark_lut[256] = {\n  ' % tok['version']) + ',\n  '.join(rows) + '\n};\n'

out = os.path.join(root, 'apps', 'ktokens.h')
dout = os.path.join(root, 'pumpkinos-kindle', 'libkindle', 'dark_lut.h')
if '--write' in sys.argv:
    open(out, 'w').write(header()); open(dout, 'w').write(dark_header()); print('wrote', out, dout); sys.exit(0)

bad = 0
kui = open(os.path.join(root, 'apps', 'kui.h')).read()
for macro, path in tok['kui_h'].items():
    m = re.search(r'#define\s+%s\s+(\d+)' % macro, kui)
    want = dig(path)
    if not m: print('kui.h: %s not found' % macro); bad += 1
    elif int(m.group(1)) != want: print('kui.h: %s is %s, tokens say %s (%s)' % (macro, m.group(1), want, path)); bad += 1
if not os.path.exists(dout) or open(dout).read() != dark_header():
    print('libkindle/dark_lut.h is missing or out of date: run python3 design/check.py --write'); bad += 1
if not os.path.exists(out) or open(out).read() != header():
    print('apps/ktokens.h is missing or out of date: run python3 design/check.py --write'); bad += 1
dirs = sorted(d for d in os.listdir(os.path.join(root, 'apps')) if os.path.exists(os.path.join(root, 'apps', d, 'Makefile')))
print('language %s' % tok['version'])
print('%-12s %-5s %-8s %s' % ('app', 'work', 'checked', 'deviates'))
for name, a in sorted(apps['apps'].items()):
    print('%-12s %-5s %-8s %s' % (name, a['size'], a['checked'] or '-', a['deviates']))
unlisted = [d for d in dirs if d not in apps['apps'] and d not in ('Template',)]
if unlisted: print('\nnot in apps.json yet (%d): %s' % (len(unlisted), ', '.join(unlisted)))
sys.exit(1 if bad else 0)
