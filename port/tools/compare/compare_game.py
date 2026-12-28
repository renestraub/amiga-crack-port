"""C game core vs HTML game page: pixel comparison, frame by frame (the local version of the former cloud scripts compare_js_dump.py + compare_diff.py).

    python3 port/tools/compare/compare_game.py 0:1000:5 --seed 7                       # scripted pointer moves + launch click
    python3 port/tools/compare/compare_game.py 0:3000:5 --seed 7 --demo --level 3      # demo mode, no input

Frames: start:end:step (or a,b,c). Run from the project root; needs playwright (+ Google Chrome), pillow, numpy, cc.
The page is driven with paused=true + step(); the scripted input is the one of the headless example.
"""
import argparse, base64, io, os, subprocess, sys, tempfile, time
import numpy as np
from PIL import Image
from playwright.sync_api import sync_playwright

ap = argparse.ArgumentParser()
ap.add_argument('frames')
ap.add_argument('--seed', type=int, default=7)
ap.add_argument('--stage', default='A')
ap.add_argument('--level', type=int, default=1)
ap.add_argument('--demo', action='store_true')
ap.add_argument('--next', type=int, default=-1, help='frame: cheat on + next level (key X)')
ap.add_argument('--script', default='basic', choices=['basic', 'catch', 'catch-even'], help='catch: follow the ball, catch falling bonuses, click every 300 frames; catch-even: even MousX at the catch (bonus 17 = second paddle)')
ap.add_argument('--out', default=tempfile.mkdtemp(prefix='crack_game_'))
ap.add_argument('--port', type=int, default=8772)
a = ap.parse_args()
if ':' in a.frames:
    s, e, st = map(int, a.frames.split(':')); frames = list(range(s, e + 1, st))
else:
    frames = [int(x) for x in a.frames.split(',')]
root = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))

cmd = [f'{root}/scripts/ctool.sh', 'headless', '--run', '--seed', str(a.seed), '--stage', a.stage,
       '--level', str(a.level), '--frames', ','.join(map(str, frames)), '--out', f'{a.out}/c'] + (['--demo'] if a.demo else []) + (['--next', str(a.next)] if a.next >= 0 else []) + ['--script', a.script]
info = subprocess.run(cmd, cwd=root, check=True, capture_output=True, text=True).stdout.splitlines()

ptr = {} if a.demo or a.script.startswith('catch') else {3: 100, 60: 150, 120: 70, 200: 110, 400: 60, 600: 130}
CATCH = '''([f,even])=>{ if(f===10||(f>=300&&f%300===0)){btn=true;pressed=true;auto=0;} if(f===12||(f>=302&&f%300===2)) btn=false;
  if(f>=3){ const T2=[19,18,17,16,15,15], off=[0,4,-4,8,-8][Math.floor(f/250)%5];
    const t=(fall&&fh>0&&(by<150||(fv>190&&by<195)))?((2*(fh-74)-T2[size])&(even?~1:~0)):2*bx-162+off, g=(revers?148-t:t)+46;
    if(!auto){ gx=g; setRaw(rv(gx-32-PW[4]/2)); } } }'''   # = the mousemove handler (ignored while Auto); same formulas as the headless example
srv = subprocess.Popen([sys.executable, '-m', 'http.server', str(a.port), '--bind', '127.0.0.1', '-d', f'{os.path.dirname(root)}/build/web'], stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
time.sleep(1)
js = {}
try:
    with sync_playwright() as p:
        b = p.chromium.launch(channel='chrome')
        pg = b.new_page()
        pg.on('pageerror', lambda e: print('page error:', e))
        pg.add_init_script('window.setInterval = () => 0;')   # no free-running loop before paused=true (it would run the colour cycling ahead)
        pg.goto(f'http://127.0.0.1:{a.port}/game/game_demo.html?seed={a.seed}&coconut=0&stage={a.stage}&level={a.level}' + ('&demo=1' if a.demo else ''))
        pg.wait_for_function('typeof step==="function" && idx!==null', polling=100, timeout=20000)
        pg.evaluate('paused=true')
        last = max(frames)
        for f in range(last + 1):
            if f in ptr: pg.evaluate(f'gx={ptr[f]};setRaw(rv(gx-32-PW[4]/2))')
            if a.script.startswith('catch') and not a.demo: pg.evaluate(CATCH, [f, a.script == 'catch-even'])
            elif not a.demo and f == 10: pg.evaluate('btn=true;pressed=true;auto=0')
            elif not a.demo and f == 12: pg.evaluate('btn=false')
            if f == a.next: pg.evaluate('cheat=true; startSlide(1)')
            if f in frames:
                js[f] = (pg.evaluate('document.getElementById("c").toDataURL("image/png")'), pg.evaluate('phase+" lives "+lives+" level "+levelNo+" score "+score+" bonus "+bonusMsg'))
            pg.evaluate('step()')
        b.close()
finally:
    srv.kill()

bad = 0
for f in frames:
    h = np.array(Image.open(io.BytesIO(base64.b64decode(js[f][0].split(',')[1]))).convert('RGB')).astype(int)[:200, :320]
    r = np.array(Image.open(f'{a.out}/c_{f}.png').convert('RGB')).astype(int)
    d = abs(h - r).sum(2) > 0
    if d.sum():
        bad += 1
        ys, xs = np.nonzero(d)
        print(f'frame {f}: {d.sum()} differing pixels, bbox x{xs.min()}-{xs.max()} y{ys.min()}-{ys.max()}   html: {js[f][1]}')
print('last html state:', js[max(frames)][1], '| c:', info[-1] if info else '')
print(f'game: {len(frames)} frames compared, {bad} with differences (dumps in {a.out})')
