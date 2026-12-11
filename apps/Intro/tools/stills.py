import cv2, numpy as np, subprocess, os
W, H = 200, 150
def grab(src, t, crop=None):
    raw = subprocess.run(['ffmpeg','-v','error','-ss',str(t),'-i',src,'-frames:v','1','-f','image2pipe','-vcodec','png','-'], capture_output=True).stdout
    im = cv2.imdecode(np.frombuffer(raw, np.uint8), 0)
    h, w = im.shape
    cw = int(h * 4 / 3); x0 = (w - cw) // 2 if crop is None else crop
    return im[:, x0:x0 + cw]
def sketch(g):
    g = cv2.resize(g, (W * 2, H * 2), interpolation=cv2.INTER_AREA)
    g = cv2.bilateralFilter(g, 9, 40, 9)
    a = cv2.adaptiveThreshold(g, 255, cv2.ADAPTIVE_THRESH_MEAN_C, cv2.THRESH_BINARY, 15, 6)
    dark = (g < 55).astype(np.uint8) * 255   # solid blacks (sweater, hair)
    a[dark > 0] = 0
    a = cv2.resize(a, (W, H), interpolation=cv2.INTER_AREA)
    return (a > 140).astype(np.uint8)
shots = {'resi': ('../flow/resi.mp4', 3.0, None), 'phil': ('../flow/phil_ui.mp4', 5.3, 300), 'smile': ('../flow/phil_ui.mp4', 7.0, None), 'bench': ('../flow/bench.mp4', 5.5, None)}
out = []
for k, (src, t, c) in shots.items():
    b = sketch(grab(src, t, c)); np.save(f'{k}.npy', b); out.append(b * 255)
cv2.imwrite('/tmp/sketch.png', cv2.resize(cv2.hconcat(out), None, fx=2, fy=2, interpolation=cv2.INTER_NEAREST))
