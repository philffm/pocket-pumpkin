#!/usr/bin/env python3
"""Export boards of the design canvas (*.dc.html) as standalone pages for docs/spec/.

One board:   tools/spec_export.py BOARD.dc.html OUT.html [--ticket "#12"] [--date YYYY-MM-DD]
All built:   tools/spec_export.py --all CANVAS_PROJECT_DIR docs/spec [--date YYYY-MM-DD]
             (every board whose title in canvas.json starts with a check mark or a half mark;
              pages go to docs/spec/<area>/<board>.html and docs/spec/index.html is rewritten)

A board is plain markup in inline styles. Dropped: the canvas wrapper (support.js, <x-dc>, the logic
script) and the web-font links, so no request leaves the reader's browser (the font stacks fall back to
what the system has). The page scales to the window width. Things that must not be public are replaced
(see REDACT) and boards that show a screenshot of a real device are skipped (SKIP_IMG).
"""
import html, json, os, re, shutil, sys, datetime

# mock data that looks like a real person or account
REDACT = [
    (r'phil@sipgate\.de', 'name@example.org'),
    (r'\+49 151 \d{7}', '+49 151 000 0000'),
    (r'philffm/kindle-palmos', 'philffm/pocket-pumpkin'),
    (r'kindle-palmos', 'pocket-pumpkin'),            # the old project name in a mock
]
SKIP_IMG = re.compile(r'src="/_blob/')       # screenshots kept inside the artifact, not in the files
OK, PART = '\u2713', '\u25d0'

def slug(s):
    s = re.sub(r'[^a-z0-9]+', '-', s.lower()).strip('-')
    return s[:48].strip('-') or 'board'

def render(src, name, note, index_href, img_href, extra_css=''):
    s = open(src, encoding='utf-8').read()
    title = re.search(r'<title>(.*?)</title>', s, re.S).group(1).strip()
    m = re.search(r'<x-dc>(.*?)</x-dc>', s, re.S)
    if not m: raise ValueError('no <x-dc> block: not a board file')
    body = re.sub(r'<helmet>.*?</helmet>', '', m.group(1), flags=re.S).strip()
    if re.search(r'<script|\bon[a-z]+\s*=|\{\{', body): raise ValueError('scripts or templates in the board')
    if SKIP_IMG.search(body): raise ValueError('shows a screenshot kept in the artifact')
    body = re.sub(r'<link\b[^>]*>', '', body)        # a web font link inside a board would make a request
    for a, b in REDACT: body = re.sub(a, b, body)
    body = re.sub(r'src="img/', 'src="%s/' % img_href, body)
    page = '''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>%(title)s</title>
<style>
body{margin:0;background:#fff;font-family:Inter,system-ui,Arial,sans-serif}
button{font:inherit;color:inherit;background:none;border:0;padding:0}
.note{background:#000;color:#fff;font-size:14px;padding:8px 14px;line-height:1.4}
.note a{color:#fff}
#fit{transform-origin:0 0}
</style>
</head>
<body>
<div class="note">%(note)s <a href="%(index)s">All specifications</a></div>
<div id="wrap"><div id="fit">
%(body)s
</div></div>
<script>
// the board has a fixed width in pixels: scale it down to the window (never up)
(function () {
  var fit = document.getElementById('fit'), wrap = document.getElementById('wrap');
  var first = fit.firstElementChild, w = parseFloat(first && first.style.width) || fit.scrollWidth;
  function go() {
    var k = Math.min(1, window.innerWidth / w);
    fit.style.transform = 'scale(' + k + ')';
    wrap.style.height = Math.ceil(fit.scrollHeight * k) + 'px';
    wrap.style.overflow = 'hidden';
  }
  window.addEventListener('resize', go); go();
})();
</script>
</body>
</html>
''' % dict(title=html.escape(html.unescape(title)), note=note, index=index_href, body=body)
    return page

def one(argv):
    args = [a for a in argv if not a.startswith('--')]
    ticket = argv[argv.index('--ticket') + 1] if '--ticket' in argv else ''
    day = argv[argv.index('--date') + 1] if '--date' in argv else datetime.date.today().isoformat()
    args = [a for a in args if a not in (ticket, day)]
    src, out = args[:2]
    name = re.sub(r'\.dc\.html$', '', os.path.basename(src))
    note = 'Specification, exported %s from the design canvas board <b>%s</b>.' % (day, html.escape(name))
    if ticket: note += ' Ticket %s.' % html.escape(ticket)
    note += ' From now on this file is the specification; the canvas board is only a sketch.'
    open(out, 'w', encoding='utf-8').write(render(src, name, note, './', 'img'))
    print('wrote', out)

def everything(argv):
    args = [a for a in argv if not a.startswith('--')]
    day = argv[argv.index('--date') + 1] if '--date' in argv else datetime.date.today().isoformat()
    args = [a for a in args if a != day]
    proj, outdir = args[:2]
    canvas = json.load(open(os.path.join(proj, 'canvas.json'), encoding='utf-8'))
    pages = {p['id']: p['name'] for p in canvas['pages']}
    groups, skipped = {}, []
    for fn, b in sorted(canvas['boards'].items()):
        t = b['title']
        if t[:1] not in (OK, PART): continue
        name = re.sub(r'\.dc\.html$', '', fn)
        area = pages.get(b['page'], b['page'])
        label = t[1:].strip()
        folder = slug(area)
        os.makedirs(os.path.join(outdir, folder), exist_ok=True)
        out = os.path.join(outdir, folder, '%s-%s.html' % (name.lower(), slug(label)))
        note = 'Specification, exported %s from the design canvas board <b>%s</b> (%s). %s From now on this file is the specification; the canvas board is only a sketch.' % (
            day, html.escape(name), html.escape(area), 'Partly built.' if t[0] == PART else 'Built.')
        try:
            open(out, 'w', encoding='utf-8').write(render(os.path.join(proj, fn), name, note, '../', '../img'))
        except ValueError as e:
            skipped.append((area, label, str(e))); continue
        groups.setdefault(area, []).append((label, os.path.relpath(out, outdir), t[0] == PART))
    imgdir = os.path.join(outdir, 'img'); os.makedirs(imgdir, exist_ok=True)
    for f in ('home-launcher.png', 'lock.png'):
        p = os.path.join(proj, 'img', f)
        if os.path.exists(p): shutil.copy(p, imgdir)
    # the index
    li = []
    li.append('<li><a href="family-priorities.html">Family: what we build, in what order</a></li>' if os.path.exists(os.path.join(outdir, 'family-priorities.html')) else '')
    parts = ['<h2>Decided</h2><ul>%s</ul>' % ''.join(li)]
    total = 0
    for area in sorted(groups, key=lambda a: a.lower()):
        items = groups[area]; total += len(items)
        parts.append('<h2>%s <small>%d</small></h2><ul>%s</ul>' % (html.escape(area), len(items), ''.join(
            '<li><a href="%s">%s</a>%s</li>' % (p, html.escape(html.unescape(l)), ' <em>(partly built)</em>' if part else '') for l, p, part in items)))
    open(os.path.join(outdir, 'index.html'), 'w', encoding='utf-8').write('''<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Specifications</title>
<style>body{font-family:Inter,system-ui,Arial,sans-serif;max-width:760px;margin:40px auto;padding:0 16px;line-height:1.5}
h2{margin:28px 0 6px;border-bottom:3px solid #000;font-size:20px}h2 small{font-weight:400;font-size:14px}li{margin:3px 0;font-size:15px}em{color:#555}</style></head>
<body>
<h1>Specifications</h1>
<p>Each page shows how a part of Pocket Pumpkin looks and behaves. The pages under the areas are what was built (checked against the code on %s); some are only partly built, and a few differ from the first sketch. Decided designs that wait to be built are at the top. Boards that show a photo of a real device are not here.</p>
%s
</body></html>
''' % (day, ''.join(parts)))
    print('boards: %d exported, %d skipped, %d areas' % (total, len(skipped), len(groups)))
    for s in skipped: print('  skipped:', s)

if '--all' in sys.argv[1:]: everything([a for a in sys.argv[1:] if a != '--all'])
else: one(sys.argv[1:])
