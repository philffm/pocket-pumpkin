#!/usr/bin/env python3
"""page.html -> page.h: the phone page as a C string (static const char PAGE[]). Run before building games.c."""
import os
here = os.path.dirname(os.path.abspath(__file__))
html = open(os.path.join(here, 'page.html'), 'rb').read()
out = ['// Generated from page.html by mkpage.py. Do not edit.', 'static const char PAGE[] =']
for line in html.split(b'\n'):
    s = line.decode('utf-8').replace('\\', '\\\\').replace('"', '\\"')
    out.append('  "%s\\n"' % s)
out.append(';')
open(os.path.join(here, 'page.h'), 'w', encoding='utf-8').write('\n'.join(out) + '\n')
print('page.h:', len(html), 'bytes')
