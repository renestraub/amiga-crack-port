"""Rust coconut game vs HTML page: pixel comparison, frame by frame.

    python3 rust/tools/compare_coconut.py 0:1640:3 --seed 7              # the coconut game, scripted input
    python3 rust/tools/compare_coconut.py 0:600:3 --seed 7 --bonus 2     # main game: cheat X at frame 30, the coconut game
                                                                         # ends at once with 2 coconuts, bonus count, next level
Frames: start:end:step (or a,b,c). Run from the project root; needs playwright (+ Google Chrome), pillow, numpy, cargo.
"""
import argparse, base64, io, os, subprocess, sys, tempfile, time
import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright

ap = argparse.ArgumentParser()
ap.add_argument('frames')
ap.add_argument('--seed', type=int, default=7)
ap.add_argument('--bonus', type=int, default=-1)
ap.add_argument('--out', default=tempfile.mkdtemp(prefix='crack_coconut_'))
ap.add_argument('--port', type=int, default=8774)
a = ap.parse_args()
if ':' in a.frames:
    s, e, st = map(int, a.frames.split(':')); frames = list(range(s, e + 1, st))
else:
    frames = [int(x) for x in a.frames.split(',')]
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
game = a.bonus >= 0
os.makedirs(a.out, exist_ok=True)
cmd = ['cargo', 'run', '-q', '-p', 'crack-core', '--release', '--example', 'headless', '--', '--seed', str(a.seed),
       '--frames', ','.join(map(str, frames)), '--out', f'{a.out}/rust']
cmd += ['--lgame', '2', '--nuts', str(a.bonus), '--next', '30'] if game else ['--screen', 'coconut']
info = subprocess.run(cmd, cwd=f'{root}/rust', check=True, capture_output=True, text=True).stdout.splitlines()

INPUT = '''f=>{ const k=Math.floor(f/70), dir=(k*7+k*k)%5, mouse=k%3===2, d=N.x-(H.x+21+(H.img>=10?50:0)), blind=k%5===4,
  r=blind?(dir===0||dir===3):(N.img===33&&d>8), l=blind?(dir===1||dir===4):(N.img===33&&d<-8);
  keyR=r&&!mouse; keyL=l&&!mouse; keyJ=f%390===320; if(mouse) dxAcc+=r?3:l?-3:0; }'''   # same formulas as the headless example
# the coconut page is replaced by an immediate {coconut:'done', nuts} (the body of the message handler)
NUTS = '''n=>{ startCoconut=()=>{ if(n>0){ phase='ccnbonus'; ccnB={left:n*25,lc:1,spe:400,shown:score,wait:0,stopped:false}; } else finishLevelChange(); }; }'''
ptr = {3: 100, 60: 150, 120: 70, 200: 110, 400: 60, 600: 130}
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(a.port), '-d', f'{os.path.dirname(root)}/build/web'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
js = {}
try:
    with sync_playwright() as p:
        b = p.chromium.launch(channel='chrome')
        pg = b.new_page()
        pg.on('pageerror', lambda e: print('page error:', e))
        pg.add_init_script('window.setInterval = () => 0;')   # no free-running loop
        if game:
            pg.goto(f'http://localhost:{a.port}/game/game_demo.html?seed={a.seed}&coconut=1&lgame=2')
            pg.wait_for_function('typeof step==="function" && idx!==null', polling=100, timeout=20000)
            pg.evaluate('paused=true'); pg.evaluate(NUTS, a.bonus)
        else:
            pg.goto(f'http://localhost:{a.port}/coconut/index.html?seed={a.seed}')
            pg.wait_for_function('typeof NUT!=="undefined" && NUT', polling=100, timeout=20000)
        for f in range(max(frames) + 1):
            if f in frames:
                js[f] = pg.evaluate('document.getElementById("c").toDataURL("image/png")')
            if game:
                if f in ptr: pg.evaluate(f'gx={ptr[f]};setRaw(rv(gx-32-PW[4]/2))')
                if f == 10: pg.evaluate('btn=true;pressed=true;auto=0')
                if f == 12: pg.evaluate('btn=false')
                if f == 30: pg.evaluate('cheat=true; startSlide(1)')
            else:
                pg.evaluate(INPUT, f)
            pg.evaluate('step()')
        state = pg.evaluate('phase+" level "+levelNo+" pic "+picNo+" score "+score' if game else '"nuts "+nutCounter+" done "+done')
        b.close()
finally:
    srv.kill()

bad = 0
for f in frames:
    h = np.array(Image.open(io.BytesIO(base64.b64decode(js[f].split(',')[1]))).convert('RGB')).astype(int)
    r = np.array(Image.open(f'{a.out}/rust_{f}.png').convert('RGB')).astype(int)
    h = h[:r.shape[0], :r.shape[1]]
    d = abs(h - r).sum(2) > 0
    if d.sum():
        bad += 1
        ys, xs = np.nonzero(d)
        print(f'frame {f}: {d.sum()} differing pixels, bbox x{xs.min()}-{xs.max()} y{ys.min()}-{ys.max()}')
print('last html state:', state, '| rust:', info[-1] if info else '')
print(f'coconut: {len(frames)} frames compared, {bad} with differences (dumps in {a.out})')
