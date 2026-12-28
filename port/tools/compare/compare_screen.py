"""C core menu / hall of fame vs HTML port: pixel comparison with scripted input, frame by frame.

    python3 port/tools/compare/compare_screen.py menu 0:200:1 --events "10:move:100.5:58.5,20:down:L:100.5:58.5"
    python3 port/tools/compare/compare_screen.py hiscore 0:400:2 --score 50000 --events "260:key:A,262:key:Enter"

Frames: start:end:step (or a,b,c). Events (comma separated `frame:action:args`, menu pixel coordinates):
`move:x:y`, `down:L|M|R:x:y`, `up:L|M|R`, `key:NAME` (KeyboardEvent.key; `Space` = ' '), `wheel:dy`.
Per frame, like the page: capture, events, tick(). The page's setInterval loop is disabled; Math.random() is
fixed (no eye blink in the hall of fame, `blink=0` on the C side). Run from the project root; needs
playwright (+ Google Chrome), pillow, numpy and cc.
"""
import argparse, base64, io, os, subprocess, sys, tempfile, time
import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright

ap = argparse.ArgumentParser()
ap.add_argument('screen', choices=['menu', 'hiscore'])
ap.add_argument('frames')
ap.add_argument('--events', default='')
ap.add_argument('--score', type=int, default=-1)
ap.add_argument('--url', default='', help='extra page parameters, e.g. "idle=2000"')
ap.add_argument('--out', default=tempfile.mkdtemp(prefix='crack_screen_'))
ap.add_argument('--port', type=int, default=8768)
a = ap.parse_args()
if ':' in a.frames:
    s, e, st = map(int, a.frames.split(':')); frames = list(range(s, e + 1, st))
else:
    frames = [int(x) for x in a.frames.split(',')]
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
W, H = (320, 256) if a.screen == 'menu' else (320, 200)
events = {}
for ev in filter(None, a.events.split(',')):
    p = ev.split(':'); events.setdefault(int(p[0]), []).append(p[1:])

# --- C core (headless tool, port/core/test/headless.c)
cmd = [f'{root}/scripts/ctool.sh', 'headless', '--run', '--screen', a.screen,
       '--frames', ','.join(map(str, frames)), '--out', f'{a.out}/c', '--events', a.events]
if a.score >= 0: cmd += ['--score', str(a.score)]
subprocess.run(cmd, cwd=root, check=True, stdout=subprocess.DEVNULL)

# --- HTML
BTN = {'L': 0, 'M': 1, 'R': 2}
def js_event(e):
    act = e[0]
    xy = lambda x, y: f'const r=document.getElementById("c").getBoundingClientRect(); const cx=r.left+{x}*r.width/{W}, cy=r.top+{y}*r.height/{H};'
    if act == 'move':
        return xy(e[1], e[2]) + 'document.dispatchEvent(new MouseEvent("mousemove",{clientX:cx,clientY:cy,bubbles:true}));'
    if act == 'down':
        return xy(e[2], e[3]) + f'document.getElementById("c").dispatchEvent(new MouseEvent("mousedown",{{clientX:cx,clientY:cy,button:{BTN[e[1]]},bubbles:true}}));'
    if act == 'up':
        return f'document.dispatchEvent(new MouseEvent("mouseup",{{button:{BTN[e[1]]},bubbles:true}}));'
    if act == 'key':
        k = ' ' if e[1] == 'Space' else e[1]
        return f'document.dispatchEvent(new KeyboardEvent("keydown",{{key:{k!r},bubbles:true}}));'
    if act == 'wheel':
        return f'document.dispatchEvent(new WheelEvent("wheel",{{deltaY:{e[1]},bubbles:true,cancelable:true}}));'
    raise SystemExit('unknown event ' + ':'.join(e))

srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(a.port), '--bind', '127.0.0.1', '-d', f'{os.path.dirname(root)}/build/web'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
js = {}
try:
    with sync_playwright() as p:
        b = p.chromium.launch(channel='chrome')
        pg = b.new_page(viewport={'width': 1280, 'height': 1024})
        pg.on('pageerror', lambda e: print('page error:', e))
        pg.add_init_script('window.setInterval = () => 0; Math.random = () => 0.5;')   # we drive tick(); no eye blink
        q = []
        if a.score >= 0: q.append(f'score={a.score}')
        if a.url: q.append(a.url)
        pg.goto(f'http://127.0.0.1:{a.port}/{a.screen}/index.html?' + '&'.join(q))
        ready = 'typeof idx!=="undefined" && idx' if a.screen == 'menu' else 'typeof base0!=="undefined" && base0'
        pg.wait_for_function(ready, polling=100, timeout=20000)
        last = max(frames); f = 0
        while f <= last:
            if f in frames:
                js[f] = pg.evaluate('document.getElementById("c").toDataURL("image/png")')
            for e in events.get(f, []):
                pg.evaluate('()=>{' + js_event(e) + '}')
            if f in frames or f in events or f + 1 in frames or f + 1 in events:
                pg.evaluate('tick()'); f += 1
            else:   # run up to the next interesting frame in one call
                nxt = min([x for x in frames if x > f] + [x for x in events if x > f] + [last + 1])
                pg.evaluate(f'for(let i=0;i<{nxt - f};i++) tick();'); f = nxt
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
