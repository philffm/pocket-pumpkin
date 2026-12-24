#!/usr/bin/env python3
"""Export one board of the design canvas (a *.dc.html file) as a standalone page for docs/spec/.

usage: tools/spec_export.py BOARD.dc.html OUT.html [--ticket "#12"] [--date YYYY-MM-DD]

The boards are plain markup in inline styles; only the canvas wrapper (support.js, the <x-dc> tag, the
logic script) and the Google Fonts link are dropped (no request leaves the reader's browser). The page
scales to the window width. The exported copy is the specification once a ticket points at it.
"""
import html, re, sys, datetime

def main(argv):
    args = [a for a in argv if not a.startswith('--')]
    opts = dict(zip([a for a in argv if a.startswith('--')], [None] * 9))
    ticket = argv[argv.index('--ticket') + 1] if '--ticket' in argv else ''
    day = argv[argv.index('--date') + 1] if '--date' in argv else datetime.date.today().isoformat()
    src, out = [a for a in args if a != ticket and a != day][:2]
    s = open(src, encoding='utf-8').read()
    title = re.search(r'<title>(.*?)</title>', s, re.S).group(1).strip()
    m = re.search(r'<x-dc>(.*?)</x-dc>', s, re.S)
    if not m: sys.exit('no <x-dc> block: not a board file')
    body = re.sub(r'<helmet>.*?</helmet>', '', m.group(1), flags=re.S).strip()
    if re.search(r'<script|\bon[a-z]+=|{{', body): sys.exit('the board has scripts or templates: export by hand')
    name = re.sub(r'\.dc\.html$', '', src.split('/')[-1])
    note = 'Specification, exported %s from the design canvas board <b>%s</b>.' % (day, html.escape(name))
    if ticket: note += ' Ticket %s.' % html.escape(ticket)
    note += ' From now on this file is the specification; the canvas board is only a sketch.'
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
<div class="note">%(note)s <a href="./">All specifications</a></div>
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
''' % dict(title=html.escape(html.unescape(title)), note=note, body=body)
    open(out, 'w', encoding='utf-8').write(page)
    print('wrote %s (%d bytes)' % (out, len(page)))

main(sys.argv[1:])
