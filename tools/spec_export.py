#!/usr/bin/env python3
"""Export boards of the design canvas (*.dc.html) as standalone specification pages for docs/spec/.

One board:   tools/spec_export.py BOARD.dc.html OUT.html [--title "..."] [--status built|partly|decided] [--ticket "#12"]
All built:   tools/spec_export.py --all CANVAS_PROJECT_DIR docs/spec [--date YYYY-MM-DD]
             (every board whose title in canvas.json starts with a check mark or a half mark; the page goes
              to docs/spec/<area>/<board>.html, the index is rewritten)

Every page has the same two columns: on the left the specification as running text, on the right the
screen as HTML. The text lives in a file next to the page (OUT.md). It is created once, with the texts that
are on the screen as a start, and NEVER overwritten: write the real description there, then run the
exporter again and the page picks it up. A small subset of Markdown works: # headings, paragraphs,
- lists, **bold**, *italic*, `code`, [links](url).

The dock is not part of a page: wherever a board has one, it is replaced by <div data-dock></div> and
docs/spec/dock.js draws the newest dock, so changing dock.js changes every page.

Also dropped: the canvas wrapper, web-font links (no request leaves the reader's browser). Things that look
like a real person's are replaced (REDACT); boards that show a photo of a real device are skipped.
"""
import html, json, os, re, shutil, sys, datetime
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from spec_areas import AREAS, area_of
from html.parser import HTMLParser

REDACT = [
    (r'phil@sipgate\.de', 'name@example.org'),
    (r'\+49 151 \d{7}', '+49 151 000 0000'),
    (r'philffm/kindle-palmos', 'philffm/pocket-pumpkin'),
    (r'kindle-palmos', 'pocket-pumpkin'),
]
SKIP_IMG = re.compile(r'src="/_blob/')
OK, PART = '\u2713', '\u25d0'
# the three generations of the dock found in the boards; all are replaced by the shared one
DOCK_OPEN = re.compile(r'<div style="height:(?:101|125)px;flex-shrink:0;background:#E6E6E6;border-top:2px solid #000')

def slug(s):
    s = re.sub(r'[^a-z0-9]+', '-', s.lower()).strip('-')
    return s[:48].strip('-') or 'board'

def balanced(s, i):
    d = 0
    for m in re.finditer(r'<div\b|</div>', s[i:]):
        d += 1 if m.group() != '</div>' else -1
        if d == 0: return i + m.end()
    raise ValueError('unbalanced markup')

def swap_dock(body):
    n = 0
    while True:
        m = DOCK_OPEN.search(body)
        if not m: return body, n
        body = body[:m.start()] + '<div data-dock></div>' + body[balanced(body, m.start()):]
        n += 1

class Texts(HTMLParser):
    def __init__(self):
        super().__init__(); self.out = []; self.skip = 0
    def handle_starttag(self, t, a):
        if t in ('style', 'script', 'svg', 'title'): self.skip += 1
    def handle_endtag(self, t):
        if t in ('style', 'script', 'svg', 'title') and self.skip: self.skip -= 1
    def handle_data(self, d):
        d = ' '.join(d.split())
        if not self.skip and len(re.sub(r'[\W_]+', '', d)) >= 2: self.out.append(d)

def screen_texts(body, limit=40):
    p = Texts(); p.feed(body); seen, res = set(), []
    for t in p.out:
        if t in seen: continue
        seen.add(t); res.append(t)
    return res[:limit], len(res) > limit

def md(text):
    def inline(s):
        s = html.escape(s, quote=False)
        s = re.sub(r'`([^`]+)`', r'<code>\1</code>', s)
        s = re.sub(r'\*\*([^*]+)\*\*', r'<b>\1</b>', s)
        s = re.sub(r'(?<![*\w])\*([^*]+)\*(?![*\w])', r'<i>\1</i>', s)
        return re.sub(r'\[([^\]]+)\]\(([^)\s]+)\)', r'<a href="\2">\1</a>', s)
    out, para, items = [], [], []
    def flush():
        nonlocal para, items
        if para: out.append('<p>%s</p>' % inline(' '.join(para))); para = []
        if items: out.append('<ul>%s</ul>' % ''.join('<li>%s</li>' % inline(i) for i in items)); items = []
    for line in text.split('\n'):
        h = re.match(r'(#{1,3})\s+(.*)', line)
        if h: flush(); out.append('<h%d>%s</h%d>' % (len(h.group(1)) + 1, inline(h.group(2)), len(h.group(1)) + 1))
        elif re.match(r'\s*[-*]\s+', line):
            if para: flush()
            items.append(re.sub(r'^\s*[-*]\s+', '', line))
        elif not line.strip(): flush()
        else:
            if items: flush()
            para.append(line.strip())
    flush(); return '\n'.join(out)

PAGE = '''<!doctype html>
<html lang="en">
<head>
<meta charset="utf-8">
<meta name="viewport" content="width=device-width, initial-scale=1">
<title>%(title)s</title>
<style>
body{margin:0;background:#fff;color:#141519;font-family:Inter,system-ui,Arial,sans-serif;line-height:1.55}
button{font:inherit;color:inherit;background:none;border:0;padding:0}
.top{background:#000;color:#fff;font-size:14px;padding:8px 16px;display:flex;gap:8px;align-items:center;flex-wrap:wrap}.top a{color:#fff}.find{margin-left:auto}.find input{font:inherit;font-size:13px;padding:3px 8px;border-radius:6px;border:0;width:210px}
.grid{display:grid;grid-template-columns:minmax(280px,34rem) 1fr;gap:32px;padding:24px 28px;align-items:start}
.grid.wide{grid-template-columns:1fr}
.text h1{font-size:26px;line-height:1.2;margin:0 0 8px}
.text h2{font-size:18px;margin:22px 0 4px}.text h3{font-size:16px;margin:16px 0 2px}
.text p,.text li{font-size:16px}.text ul{padding-left:20px}
.chips{margin:0 0 14px;font-size:13px}.chips span{display:inline-block;border:2px solid #000;border-radius:6px;padding:1px 8px;margin:0 6px 4px 0}
.meta{margin-top:26px;font-size:13px;color:#555;border-top:1px solid #ccc;padding-top:8px}
.screen{position:sticky;top:12px;min-width:0}.wide .screen{position:static}
#fit{transform-origin:0 0}
@media (max-width:900px){.grid{grid-template-columns:1fr}.screen{position:static}}
</style>
</head>
<body>
<div class="top"><a href="%(index)s">All specifications</a> &rsaquo; %(area)s<form action="%(index)s" method="get" class="find"><input type="search" name="q" placeholder="Search all specifications" aria-label="Search"></form></div>
<div class="grid%(wide)s">
<article class="text">
<h1>%(h1)s</h1>
<p class="chips">%(chips)s</p>
%(text)s
<p class="meta">Exported %(day)s from the design canvas board <b>%(board)s</b>. This page, its text file <code>%(mdname)s</code> and the screen are the specification; the canvas board is only a sketch. %(extra)s</p>
</article>
<section class="screen"><div id="wrap"><div id="fit">
%(body)s
</div></div></section>
</div>
<script src="%(dock)s"></script>
<script>
// the screen has a fixed width in pixels: scale it to its column (never up)
(function () {
  var fit = document.getElementById('fit'), wrap = document.getElementById('wrap');
  var first = fit.firstElementChild, w = parseFloat(first && first.style.width) || fit.scrollWidth;
  function go() {
    var k = Math.min(1, wrap.parentNode.clientWidth / w);
    fit.style.transform = 'scale(' + k + ')';
    wrap.style.height = Math.ceil(fit.scrollHeight * k) + 'px';
    wrap.style.overflow = 'hidden';
  }
  window.addEventListener('resize', go); go();
})();
</script>
</body>
</html>
'''

def page(src, out, name, title, area, status, day, index_href, img_href, dock_href, extra=''):
    s = open(src, encoding='utf-8').read()
    m = re.search(r'<x-dc>(.*?)</x-dc>', s, re.S)
    if not m: raise ValueError('no <x-dc> block: not a board file')
    body = re.sub(r'<helmet>.*?</helmet>', '', m.group(1), flags=re.S).strip()
    if re.search(r'<script|\bon[a-z]+\s*=|\{\{', body): raise ValueError('scripts or templates in the board')
    if SKIP_IMG.search(body): raise ValueError('shows a screenshot kept in the artifact')
    body = re.sub(r'<link\b[^>]*>', '', body)
    for a, b in REDACT: body = re.sub(a, b, body)
    body = re.sub(r'src="img/', 'src="%s/' % img_href, body)
    body, docks = swap_dock(body)
    first = re.search(r'width:(\d+)px', body)
    wide = bool(first and int(first.group(1)) > 1100)
    mdpath = os.path.splitext(out)[0] + '.md'
    if not os.path.exists(mdpath):
        texts, cut = screen_texts(body)
        st = {'built': 'built', 'partly': 'only partly built', 'decided': 'decided'}[status]
        stub = '# %s\n\nThis screen is part of **%s** and is %s (checked against the code on %s).\n\n' % (title, area, st, day)
        if texts: stub += '## What is on the screen\n\n%s%s\n\n' % (' · '.join(texts), ' …' if cut else '')
        stub += '## Behaviour\n\n*Not written yet.* Describe here, in running text, what the person sees first, what a tap does, which states there are (empty, loading, error) and what must be true for it to count as done.\n'
        open(mdpath, 'w', encoding='utf-8').write(stub)
    text = open(mdpath, encoding='utf-8').read()
    text = re.sub(r'\A#\s+[^\n]*\n+', '', text)               # the page has its own h1
    chips = '<span>%s</span><span>%s</span>' % ({'built': 'Built', 'partly': 'Partly built', 'decided': 'Decided'}[status], html.escape(area))
    open(out, 'w', encoding='utf-8').write(PAGE % dict(
        title=html.escape(title), h1=html.escape(title), area=html.escape(area), chips=chips, text=md(text),
        day=day, board=html.escape(name), mdname=os.path.basename(mdpath), extra=extra, body=body,
        index=index_href, dock=dock_href, wide=' wide' if wide else ''))
    plain = re.sub(r'[#*`\[\]()]+', ' ', text)
    plain = ' '.join((plain + ' ' + ' '.join(screen_texts(body, 400)[0])).split())
    return docks, plain[:2500]

def write_dock_js(path, proj):
    """dock.js is kept by hand once it exists; it is only created (from the newest dock in the boards) when missing"""
    if os.path.exists(path): return
    import glob
    best = None
    for f in glob.glob(os.path.join(proj, '*.dc.html')):
        t = open(f, encoding='utf-8').read(); i = t.find('<div style="height:101px;flex-shrink:0;background:#E6E6E6;border-top:2px solid #000;display:flex;flex-direction:column">')
        if i >= 0 and 'aria-label="Memo Pad"' in t[i:i + 8000]: best = t[i:balanced(t, i)]; break
    if not best: sys.exit('no dock found to make dock.js from')
    bar = re.search(r'<span style="display:flex;gap:2px;align-items:center">(?:<span style="width:11px[^>]*></span>){10}</span>', best)
    parts = [best[:bar.start()], best[bar.end():]]
    open(path, 'w', encoding='utf-8').write('''// The dock of every specification page. Edit it HERE and every page shows the change.
// <div data-dock></div> becomes the dock; data-level="0..10" sets the brightness bar (default 7).
(function () {
  function bar(n) {
    var s = '<span style="display:flex;gap:2px;align-items:center">';
    for (var i = 0; i < 10; i++) s += '<span style="width:11px;height:18px;border:1.5px solid #000;box-sizing:border-box;background:' + (i < n ? '#000' : '#fff') + '"></span>';
    return s + '</span>';
  }
  var before = %s, after = %s;
  var docks = document.querySelectorAll('[data-dock]');
  for (var i = 0; i < docks.length; i++) {
    var l = docks[i].getAttribute('data-level');
    docks[i].outerHTML = before + bar(l === null ? 7 : +l) + after;
  }
})();
''' % (json.dumps(parts[0]), json.dumps(parts[1])))

FAMILY_TEXT = 'Family what we build in what order must should could wont offline today for everyone calendar per person lists chores pinned note lock card'

INDEX = r"""<!doctype html>
<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1">
<title>Specifications</title>
<style>body{font-family:Inter,system-ui,Arial,sans-serif;max-width:760px;margin:40px auto;padding:0 16px;line-height:1.5}
h2{margin:28px 0 6px;border-bottom:3px solid #000;font-size:20px}h2 small{font-weight:400;font-size:14px}li{margin:3px 0;font-size:15px}em{color:#555}
#q{font:inherit;width:100%%;box-sizing:border-box;padding:10px 12px;border:3px solid #000;border-radius:10px;font-size:17px}
#hits li{margin:12px 0}#hits small{display:block;color:#555}mark{background:#000;color:#fff;padding:0 2px}.n{color:#555;font-size:14px}</style></head>
<body>
<h1>Specifications</h1>
<p>Each page has the description on the left and the screen on the right. The pages under the areas are what was built (checked against the code on %(day)s); some are only partly built. Decided designs that wait to be built are at the top. Boards that show a photo of a real device are not here.</p>
<input id="q" type="search" placeholder="Search titles, areas, descriptions and the texts on the screens" autofocus aria-label="Search">
<p class="n" id="n"></p>
<ul id="hits" style="list-style:none;padding:0"></ul>
<div id="all">%(groups)s</div>
<script id="data" type="application/json">%(data)s</script>
<script>
(function () {
  var data = JSON.parse(document.getElementById('data').textContent);
  var q = document.getElementById('q'), hits = document.getElementById('hits'), all = document.getElementById('all'), n = document.getElementById('n');
  function esc(s) { return s.replace(/[&<>"]/g, function (c) { return {'&':'&amp;','<':'&lt;','>':'&gt;','"':'&quot;'}[c]; }); }
  function mark(s, words) {
    s = esc(s);
    words.forEach(function (w) { s = s.replace(new RegExp('(' + w.replace(/[.*+?^${}()|[\]\\]/g, '\\$&') + ')', 'ig'), '<mark>$1</mark>'); });
    return s;
  }
  function run() {
    var words = q.value.toLowerCase().split(/\s+/).filter(Boolean);
    if (!words.length) { hits.innerHTML = ''; n.textContent = ''; all.style.display = ''; return; }
    all.style.display = 'none';
    var res = [];
    data.forEach(function (d) {
      var hay = (d.t + ' ' + d.a + ' ' + d.s).toLowerCase(), score = 0;
      for (var i = 0; i < words.length; i++) {
        if (hay.indexOf(words[i]) < 0) return;
        if (d.t.toLowerCase().indexOf(words[i]) >= 0) score += 3;
        if (d.a.toLowerCase().indexOf(words[i]) >= 0) score += 1;
      }
      res.push([score, d]);
    });
    res.sort(function (a, b) { return b[0] - a[0]; });
    n.textContent = res.length + (res.length === 1 ? ' page' : ' pages');
    hits.innerHTML = res.slice(0, 80).map(function (r) {
      var d = r[1], at = d.s.toLowerCase().indexOf(words[0]), snip = '';
      if (at >= 0) snip = (at > 50 ? '\u2026' : '') + d.s.substr(Math.max(0, at - 50), 140) + '\u2026';
      return '<li><a href="' + d.u + '">' + mark(d.t, words) + '</a>' + (d.p ? ' <em>(partly built)</em>' : '') +
        '<small>' + esc(d.a) + (snip ? ' \u00b7 ' + mark(snip, words) : '') + '</small></li>';
    }).join('');
  }
  q.addEventListener('input', run);
  var m = /[?&]q=([^&]*)/.exec(location.search);
  if (m) { q.value = decodeURIComponent(m[1].replace(/\+/g, ' ')); }
  document.addEventListener('keydown', function (e) { if (e.key === '/' && document.activeElement !== q) { e.preventDefault(); q.focus(); } });
  run();
})();
</script>
</body></html>
"""

def one(argv):
    args = [a for a in argv if not a.startswith('--')]
    opt = lambda k, d='': argv[argv.index(k) + 1] if k in argv else d
    title, status, ticket = opt('--title'), opt('--status', 'decided'), opt('--ticket')
    args = [a for a in args if a not in (title, status, ticket, opt('--date'))]
    src, out = args[:2]
    name = re.sub(r'\.dc\.html$', '', os.path.basename(src))
    day = opt('--date', datetime.date.today().isoformat())
    n, _ = page(src, out, name, title or name, 'Decided designs', status, day, './', 'img', 'dock.js',
                extra=('Ticket %s.' % html.escape(ticket)) if ticket else '')
    print('wrote', out, '(dock swapped: %d)' % n)

def everything(argv):
    args = [a for a in argv if not a.startswith('--')]
    day = argv[argv.index('--date') + 1] if '--date' in argv else datetime.date.today().isoformat()
    args = [a for a in args if a != day]
    proj, outdir = args[:2]
    canvas = json.load(open(os.path.join(proj, 'canvas.json'), encoding='utf-8'))
    pages = {p['id']: p['name'] for p in canvas['pages']}
    write_dock_js(os.path.join(outdir, 'dock.js'), proj)
    groups, skipped, docks, records = {}, [], 0, []
    for fn, b in sorted(canvas['boards'].items()):
        t = b['title']
        if t[:1] not in (OK, PART): continue
        name = re.sub(r'\.dc\.html$', '', fn)
        area = area_of(pages.get(b['page'], b['page']), t)
        label = html.unescape(t[1:].strip())
        folder = slug(area)
        os.makedirs(os.path.join(outdir, folder), exist_ok=True)
        out = os.path.join(outdir, folder, '%s-%s.html' % (name.lower(), slug(label)))
        try:
            d, plain = page(os.path.join(proj, fn), out, name, label, area, 'partly' if t[0] == PART else 'built', day, '../', '../img', '../dock.js')
            docks += d
        except ValueError as e:
            skipped.append((area, label, str(e))); continue
        groups.setdefault(area, []).append((label, os.path.relpath(out, outdir), t[0] == PART))
        records.append({'t': label, 'a': area, 'u': os.path.relpath(out, outdir), 'p': t[0] == PART, 's': plain})
    imgdir = os.path.join(outdir, 'img'); os.makedirs(imgdir, exist_ok=True)
    for f in ('home-launcher.png', 'lock.png'):
        p = os.path.join(proj, 'img', f)
        if os.path.exists(p): shutil.copy(p, imgdir)
    li = '<li><a href="family-priorities.html">Family: what we build, in what order</a></li>' if os.path.exists(os.path.join(outdir, 'family-priorities.html')) else ''
    parts = ['<h2>Decided</h2><ul>%s</ul><h2>System</h2><ul><li><a href="system/README.md">System components: what runs underneath the screens</a></li></ul>' % li]; total = 0
    blurb = dict(AREAS)
    for area in [a for a, _ in AREAS if a in groups]:
        items = sorted(groups[area], key=lambda r: r[0].lower()); total += len(items)
        parts.append('<h2 id="%s">%s <small>%d</small></h2><p class="n">%s</p><ul>%s</ul>' % (slug(area), html.escape(area), len(items), html.escape(blurb.get(area, '')), ''.join(
            '<li><a href="%s">%s</a>%s</li>' % (p, html.escape(l), ' <em>(partly built)</em>' if part else '') for l, p, part in items)))
    fam = {'t': 'Family: what we build, in what order', 'a': 'Decided', 'u': 'family-priorities.html', 'p': False, 's': FAMILY_TEXT}
    data = json.dumps([fam] + records, ensure_ascii=False).replace('</', '<\\/')
    open(os.path.join(outdir, 'index.html'), 'w', encoding='utf-8').write(INDEX % dict(day=day, groups=''.join(parts), data=data))
    print('boards: %d exported, %d skipped, %d areas, %d docks now shared' % (total, len(skipped), len(groups), docks))
    for s in skipped: print('  skipped:', s)

if '--all' in sys.argv[1:]: everything([a for a in sys.argv[1:] if a != '--all'])
else: one(sys.argv[1:])
