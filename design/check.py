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
    lines.append('#endif')
    return '\n'.join(lines) + '\n'

out = os.path.join(root, 'apps', 'ktokens.h')
if '--write' in sys.argv:
    open(out, 'w').write(header()); print('wrote', out); sys.exit(0)

bad = 0
kui = open(os.path.join(root, 'apps', 'kui.h')).read()
for macro, path in tok['kui_h'].items():
    m = re.search(r'#define\s+%s\s+(\d+)' % macro, kui)
    want = dig(path)
    if not m: print('kui.h: %s not found' % macro); bad += 1
    elif int(m.group(1)) != want: print('kui.h: %s is %s, tokens say %s (%s)' % (macro, m.group(1), want, path)); bad += 1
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
