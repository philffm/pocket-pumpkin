# Renders story D of the design canvas for the Kindle Intro app: 402x450 (the app area with Graffiti hidden,
# double density), Press Start 2P snapped to 8 px, then 1-bit with Atkinson dithering for the grays.
# Usage: python3 render.py <design-canvas project folder with IntroD1..9.dc.html>; then pack.py writes ../intro_data.h
import re, sys, os, numpy as np, cv2
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from style import atkinson
from playwright.sync_api import sync_playwright
SRC = sys.argv[1] if len(sys.argv) > 1 else 'project'
def fix(html):
    def sz(m):
        n = float(m.group(1)); return 'font-size:%.3fpx' % (10.667 if n <= 13 else 21.333)
    html = re.sub(r'font-size:(\d+(?:\.\d+)?)px', sz, html)
    html = html.replace('background:#8a8a8a;color:#000">1996', 'background:#000;color:#fff">1996')
    return html.replace('<style>', '<style>*{-webkit-font-smoothing:none;font-smooth:never}', 1)
out = []
with sync_playwright() as p:
    b = p.chromium.launch(); pg = b.new_page(viewport={'width': 536, 'height': 600}, device_scale_factor=0.75)
    for j in range(1, 10):
        h = fix(open(f'{SRC}/IntroD{j}.dc.html').read())
        open(f'{SRC}/_render.html', 'w').write(h)
        pg.goto(f'file://{SRC}/_render.html'); pg.wait_for_timeout(1200)
        pg.screenshot(path=f'raw{j}.png')
        g = cv2.imread(f'raw{j}.png', 0)
        bw = atkinson(g.astype(np.float64))   # 1 = white
        cv2.imwrite(f'd{j}.png', (bw * 255).astype(np.uint8))
        out.append(bw)
    b.close()
np.save('frames.npy', np.array(out, dtype=np.uint8))
print(out[0].shape)
