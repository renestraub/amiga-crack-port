"""C core intro 1/2 vs HTML port: pixel comparison, frame by frame.

    python3 port/tools/compare/compare_intro.py intro1 0:760:2              [--click F] [--out DIR]
    python3 port/tools/compare/compare_intro.py intro2 0:10600:25           [--click F]

Frames: start:end:step (or a,b,c). Run from the project root; needs playwright (+ Google Chrome), pillow, numpy and cc.
The HTML page is driven without its requestAnimationFrame loop: frame f = state after f calls of tick() (like the C
headless example). Hires buffers are compared: lores canvas scaled x2 + the hires copyright canvas on top.
"""
import argparse, base64, io, os, subprocess, sys, tempfile, time
import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright

ap = argparse.ArgumentParser()
ap.add_argument('screen', choices=['intro1', 'intro2'])
ap.add_argument('frames')
ap.add_argument('--click', type=int, default=-1)
ap.add_argument('--out', default=tempfile.mkdtemp(prefix='crack_intro_'))
ap.add_argument('--port', type=int, default=8766)
a = ap.parse_args()
if ':' in a.frames:
    s, e, st = map(int, a.frames.split(':')); frames = list(range(s, e + 1, st))
else:
    frames = [int(x) for x in a.frames.split(',')]
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
W, H = (712, 284) if a.screen == 'intro1' else (640, 230)

# --- C core (headless tool, port/core/test/headless.c)
cmd = [f'{root}/scripts/ctool.sh', 'headless', '--run', '--screen', a.screen,
       '--frames', ','.join(map(str, frames)), '--out', f'{a.out}/c']
if a.click >= 0: cmd += ['--click', str(a.click)]
subprocess.run(cmd, cwd=root, check=True, stdout=subprocess.DEVNULL)

# --- HTML
CAP = f'''() => {{ const o=document.createElement('canvas'); o.width={W}; o.height={H}; const x=o.getContext('2d');
  x.imageSmoothingEnabled=false; x.drawImage(document.getElementById('c'),0,0,{W},{H});
  const t=document.getElementById('t'); if(t.style.visibility!=='hidden') x.drawImage(t,0,0);
  return o.toDataURL('image/png'); }}'''
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(a.port), '-d', f'{os.path.dirname(root)}/build/web'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
js = {}
try:
    with sync_playwright() as p:
        b = p.chromium.launch(channel='chrome', args=['--autoplay-policy=no-user-gesture-required'])
        pg = b.new_page()
        pg.on('pageerror', lambda e: print('page error:', e))
        pg.add_init_script('window.requestAnimationFrame = () => 0;')   # no free-running loop: we drive tick()
        pg.goto(f'http://localhost:{a.port}/{a.screen}/index.html')
        if a.screen == 'intro1':
            pg.wait_for_function('typeof herbySheet!=="undefined" && herbySheet', polling=100, timeout=20000)
            step = 'if(phase!=="done") tick()'
            press = 'pressed=true'; release = 'pressed=false'
        else:
            pg.wait_for_function('typeof bobD!=="undefined" && bobD', polling=100, timeout=20000)
            pg.evaluate('started=true; reset(); initBg()')
            step = 'tick()'
            press = 'if(phase==="main") startFade()'; release = ''
        last = max(frames); f = 0
        while f <= last:
            if f == a.click: pg.evaluate(press)
            if f == a.click + 2 and release: pg.evaluate(release)
            if f in frames:
                pg.evaluate('render()')
                js[f] = pg.evaluate(CAP)
                pg.evaluate(step); f += 1
            else:   # run up to the next interesting frame in one call
                nxt = min([x for x in frames if x > f] + [a.click if a.click > f else last + 1, a.click + 2 if a.click + 2 > f else last + 1])
                n = nxt - f
                pg.evaluate(f'for(let i=0;i<{n};i++){{ {step}; }}'); f = nxt
        b.close()
finally:
    srv.kill()

# --- diff
bad = 0
for f in frames:
    h = np.array(Image.open(io.BytesIO(base64.b64decode(js[f].split(',')[1]))).convert('RGB')).astype(int)
    r = np.array(Image.open(f'{a.out}/c_{f}.png').convert('RGB')).astype(int)
    d = abs(h - r).sum(2) > 0
    if d.sum():
        bad += 1
        ys, xs = np.nonzero(d)
        Image.fromarray(h.astype(np.uint8)).save(f'{a.out}/html_{f}.png')
        print(f'frame {f}: {d.sum()} differing pixels, bbox x{xs.min()}-{xs.max()} y{ys.min()}-{ys.max()}')
print(f'{a.screen}: {len(frames)} frames compared, {bad} with differences (dumps in {a.out})')
