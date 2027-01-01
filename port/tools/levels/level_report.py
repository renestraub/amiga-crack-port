#!/usr/bin/env python3
"""The level report (v2, René 2026-12-29): every level of the stages played by the level bot
(port/core/test/levelbot.c: two human-like players and a perfect one, each level a new game on EASY / MID / HARD), plus
a static check of the grids (bricks no ball can reach: walled in by indestructible ones). The players (2026-12-30):
  skilled  --human, the player model fitted to René's play (make fit-player -> build/work/play/human.txt; René: a
           medium to hard player); without it levelbot's default human
  normal   made from the skilled one: reaction, its spread (tail), the place's errors and the sweep's error NORMAL_K
           times (1.15) theirs; the levels are rated by this one (the design goals: a normal player)
  perfect  no delay, no error: the lower bound of the time to clear
Writes build/work/levels/:
  levels.csv         one line per run (levelbot's columns)
  summary.csv        one line per stage, level and difficulty (the rating and its figures)
  report.txt         the overview: ratings per stage, the stuck and the walled-in levels, the slowest, the hardest
  sheet_<S>.png      per stage its grids (32; Stage F 16) with their rating per difficulty (green / yellow / red, grey = stuck)

    .buildtools/venv/bin/python port/tools/levels/level_report.py [--stages ABCDEF] [--seeds 10] [--cap 30000]
        [--human react=12,...] (levelbot's --human) [--normal-k 1.15]   make level-report [HUMAN=...] [NORMAL_K=...]

Rating of a level and difficulty, from the normal player's runs (cleared = cleared or left through the door):
  stuck   no run of any player cleared it within the cap (3 perfect, 10 per human: cannot be cleared in reasonable time)
  red     the normal player cleared under 60 % of its runs, or needs more than 6 minutes (median), or loses control:
          the ball out of its hands (no paddle hit, the waiting ball ends a stretch) longer than NOHIT_MAX_S (20 s,
          median of the runs' longest stretch) or for more than NOHIT_SHARE (15 %) of the play in stretches over 10 s
          (A22, René 2026-12-30: "unplayable": 82 s, 60 %; his other levels at most 7 s, 0 %)
  yellow  the normal player failed a run, or needs more than 3 minutes, or loses 1 life or more on average
  green   the rest"""
import argparse, csv, json, os, statistics, subprocess, sys
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
OUT = f'{ROOT}/build/work/levels'
DIFFS = [('E', 'EASY'), ('N', 'MID'), ('H', 'HARD')]
RED_S, YELLOW_S = 360, 180            # median seconds to clear
NOHIT_MAX_S, NOHIT_SHARE = 20, 0.15   # control: the longest stretch without a paddle hit, the share in long ones
NORMAL_K = 1.15                       # the normal player against the skilled one
# levelbot.c HUMAN (= fit_player.py DEFAULTS): the skilled player without --human
DEFAULTS = {'react': 12, 'vmax': 8.0, 'acc': 1.5, 'gain': 0.35, 'off': 3.0, 'wall': 4.0, 'tremor': 0.6, 'sweep': 0.5,
            'aim': 0.7, 'lapse': 0.015, 'lapse_sd': 20.0, 'launch_lo': 25, 'launch_hi': 100, 'bonus': 0.85,
            'late': 20, 'tail': 4.0}


def normal_of(human, k=NORMAL_K):
    """the normal player's --normal line from the skilled one's --human line (empty: the defaults)"""
    par = dict(DEFAULTS)
    for kv in filter(None, human.split(',')):
        n, v = kv.split('=')
        par[n] = float(v)
    for n in ('react', 'tail', 'off', 'wall', 'sweep'):
        par[n] *= k
    par['react'] = min(62, round(par['react']))
    return ','.join(f'{n}={round(v, 3)}' for n, v in par.items())
COLOURS = {'green': (60, 170, 70), 'yellow': (225, 190, 40), 'red': (210, 60, 50), 'stuck': (120, 120, 120)}


def run_bot(exe, stage, a):
    cmd = [exe, '--stages', stage, '--seeds', str(a.seeds), '--cap', str(a.cap), '--bots', 'hnp',
           '--normal', normal_of(a.human, a.normal_k)]
    if a.human: cmd += ['--human', a.human]
    out = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
    return list(csv.DictReader(out.splitlines()))


# ---------------------------------------------------------------- the static check
def cell_kind(c):
    """'.' empty, 'X' indestructible, 'G' grey, 'B' bonus (with its type), '1'..'6' coloured"""
    return c[0] if c[0] in 'XGB#' else c


def sealed(grid):
    """the breakable bricks no ball can reach: not connected (side by side, not diagonally) to the open field below
    the bricks through cells that are not indestructible (a ball enters from below; a breakable brick opens once hit)"""
    rows = [r.split() for r in grid] + [['.'] * 11] * (16 - len(grid))
    seen, todo = set(), [(16, c) for c in range(11)]   # row 16: the open field above the paddle
    while todo:
        r, c = todo.pop()
        if (r, c) in seen: continue
        seen.add((r, c))
        for nr, nc in ((r - 1, c), (r + 1, c), (r, c - 1), (r, c + 1)):
            if 0 <= nr <= 16 and 0 <= nc < 11 and (nr == 16 or rows[nr][nc] != 'X') and (nr, nc) not in seen:
                todo.append((nr, nc))
    return [(r, c) for r in range(16) for c in range(11) if rows[r][c] not in ('.', 'X') and (r, c) not in seen]


def door_reachable(grid, cells_sealed):
    rows = [r.split() for r in grid]
    return any(v == 'B15' and (r, c) not in cells_sealed for r, row in enumerate(rows) for c, v in enumerate(row))


# ---------------------------------------------------------------- the rating
def rate(runs):
    """runs of one level and difficulty -> dict of the figures and the rating"""
    hum = [x for x in runs if x['bot'] == 'normal']
    ski = [x for x in runs if x['bot'] == 'human']
    per = [x for x in runs if x['bot'] == 'perfect']
    ok = lambda x: x['result'] in ('clear', 'door')
    done = [x for x in hum if ok(x)]
    secs = [int(x['frames']) / 50 for x in done]
    med = statistics.median(secs) if secs else None
    lives = sum(int(x['lives_lost']) for x in hum) / len(hum)
    s_done = [int(x['frames']) / 50 for x in ski if ok(x)]
    p_done = [int(x['frames']) / 50 for x in per if ok(x)]
    nohit = statistics.median(int(x['max_nohit']) / 50 for x in hum) if hum else 0.0
    frames = sum(int(x['frames']) for x in hum)
    share = sum(int(x['nohit_long']) for x in hum) / frames if frames else 0.0
    p_s = statistics.median(p_done) if p_done else None
    aimed = sum(int(x['aimed']) for x in hum)
    hits = sum(int(x['aim_hits']) for x in hum)
    r = {'cleared': len(done), 'runs': len(hum), 'median_s': med, 'lives': lives, 'perfect_s': p_s,
         'door': sum(1 for x in hum + per if x['result'] == 'door'),
         'over': sum(1 for x in hum if x['result'] == 'over'),
         'timeout': sum(1 for x in hum if x['result'] == 'timeout'),
         'max_idle_s': max(int(x['max_idle']) for x in hum + per) / 50,
         'perfect_cleared': len(p_done), 'perfect_runs': len(per), 'aim_hit': hits / aimed if aimed else 0.0,
         'skilled_cleared': len(s_done), 'skilled_runs': len(ski),
         'skilled_s': statistics.median(s_done) if s_done else None,
         'nohit_s': nohit, 'nohit_share': share, 'no_control': nohit > NOHIT_MAX_S or share > NOHIT_SHARE}
    n = len(hum)
    if not p_done and not done and not s_done: r['rating'] = 'stuck'
    elif len(done) < (3 * n + 4) // 5 or med is None or med > RED_S or r['no_control']: r['rating'] = 'red'
    elif len(done) < n or med > YELLOW_S or lives >= 1.0: r['rating'] = 'yellow'
    else: r['rating'] = 'green'
    return r


def mmss(s): return '-' if s is None else f'{int(s) // 60}:{int(s) % 60:02d}'


# ---------------------------------------------------------------- the picture sheets
def stage_json(s):
    """the level JSON of the game's stage s (v2 2027-01-01: F = the start stage, art/stages/; cg_game.h CG_STAGES)"""
    return f'{ROOT}/art/stages/stage_start.json' if s == 'F' else f'{ROOT}/converted/stages/Stage_{s}.json'


def sheet(stage, levels, summ, path):
    from PIL import Image, ImageDraw
    CW, CH, PAD, TXT = 16, 8, 8, 46
    gw, gh = 11 * CW, 16 * CH
    bw, bh = gw + 2 * PAD, gh + TXT + 2 * PAD
    img = Image.new('RGB', (8 * bw, (len(levels) + 7) // 8 * bh + 24), (24, 24, 28))
    d = ImageDraw.Draw(img)
    d.text((PAD, 6), f'Stage {stage}: normal player cleared / runs, median time, lives lost per run; S = skilled, P = perfect'
                     f' player\'s time; ! = out of control; green / yellow / red / grey = stuck', fill=(220, 220, 220))
    for i, lv in enumerate(levels):
        x0, y0 = (i % 8) * bw + PAD, (i // 8) * bh + 24 + PAD
        cols = [tuple(int(ch, 16) * 17 for ch in c) for c in lv['colours']]
        cut = set(sealed(lv['grid']))
        d.rectangle([x0 - 1, y0 - 1, x0 + gw, y0 + gh], outline=(70, 70, 80), fill=(0, 0, 0))
        for r, row in enumerate(lv['grid']):
            for c, v in enumerate(row.split()):
                if v == '.': continue
                k = cell_kind(v)
                fill = (90, 90, 95) if k == 'X' else (170, 170, 170) if k == 'G' else (235, 200, 60) if k == 'B' \
                    else cols[int(k) - 1] if k in '123456' else (255, 0, 255)
                bx, by = x0 + c * CW, y0 + r * CH
                d.rectangle([bx, by, bx + CW - 2, by + CH - 2], fill=fill)
                if (r, c) in cut: d.line([bx, by, bx + CW - 2, by + CH - 2], fill=(255, 0, 0), width=2)
        d.text((x0, y0 + gh + 3), f'{stage}{lv["level"]}' + ('  walled in: %d' % len(cut) if cut else ''),
               fill=(255, 120, 120) if cut else (230, 230, 230))
        for j, (dk, dn) in enumerate(DIFFS):
            s = summ[(lv['level'], dk)]
            t = (f'{dk}{"!" if s["no_control"] else " "}{s["cleared"]}/{s["runs"]} {mmss(s["median_s"])} '
                 f'{s["lives"]:.1f} S {mmss(s["skilled_s"])} P {mmss(s["perfect_s"])}')
            ty = y0 + gh + 15 + 10 * j
            d.rectangle([x0, ty + 2, x0 + 6, ty + 8], fill=COLOURS[s['rating']])
            d.text((x0 + 10, ty), t, fill=(210, 210, 210))
    img.save(path)


def main():
    ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
    ap.add_argument('--stages', default='ABCDEF')
    ap.add_argument('--seeds', type=int, default=10)
    ap.add_argument('--cap', type=int, default=30000)
    ap.add_argument('--human', default='')
    ap.add_argument('--normal-k', type=float, default=NORMAL_K, help='the normal player against the skilled one')
    a = ap.parse_args()
    os.makedirs(OUT, exist_ok=True)
    exe = subprocess.run([f'{ROOT}/port/scripts/ctool.sh', 'levelbot'], check=True, capture_output=True,
                         text=True).stdout.strip().splitlines()[-1]
    exe = f'{ROOT}/{exe}'
    with ThreadPoolExecutor(max_workers=len(a.stages)) as ex:
        runs = dict(zip(a.stages, ex.map(lambda s: run_bot(exe, s, a), a.stages)))
    with open(f'{OUT}/levels.csv', 'w', newline='') as fp:
        w = None
        for s in a.stages:
            for x in runs[s]:
                if w is None: w = csv.DictWriter(fp, fieldnames=list(x)); w.writeheader()
                w.writerow(x)
    rep, summ_rows = [], []
    counts = {}
    stuck, walled, slow, hard, lost_ctl = [], [], [], [], []
    for s in a.stages:
        levels = json.load(open(stage_json(s)))['levels']
        tlevel = os.environ.get('CRACK_TEST_LEVEL', '')
        if s == 'A' and tlevel and not tlevel.isdigit():   # a test level / set: its grids over Stage A's, as the build does
            for tl in json.load(open(f'{ROOT}/tools/assets/test_levels/{tlevel}.json'))['levels']:
                if 'grid' in tl:
                    levels[tl['level'] - 1] = {**levels[tl['level'] - 1], 'grid': tl['grid'], 'colours': tl['colours']}
        summ = {}
        for lv in levels:
            n = lv['level']
            cut = sealed(lv['grid'])
            if cut: walled.append((s, n, len(cut), door_reachable(lv['grid'], set(cut))))
            for dk, dn in DIFFS:
                r = rate([x for x in runs[s] if int(x['level']) == n and x['difficulty'] == dk])
                summ[(n, dk)] = r
                counts[(s, dk, r['rating'])] = counts.get((s, dk, r['rating']), 0) + 1
                summ_rows.append({'stage': s, 'level': n, 'difficulty': dn, **r})
                if r['rating'] == 'stuck': stuck.append((s, n, dn, r))
                if r['no_control']: lost_ctl.append((s, n, dn, r))
                if r['median_s'] is not None: slow.append((r['median_s'], s, n, dn))
                hard.append((r['cleared'] - r['lives'] / 10, s, n, dn, r))
        sheet(s, levels, summ, f'{OUT}/sheet_{s}.png')
    with open(f'{OUT}/summary.csv', 'w', newline='') as fp:
        w = csv.DictWriter(fp, fieldnames=list(summ_rows[0]))
        w.writeheader()
        w.writerows(summ_rows)
    rep.append(f'Level report: stages {a.stages}, {a.seeds} normal + {a.seeds} skilled + 3 perfect runs per level and '
               f'difficulty, cap {mmss(a.cap / 50)} of play; rated by the normal player\n'
               f'  skilled: {a.human or "levelbot default"}\n  normal ({a.normal_k} x the skilled one\'s reaction and '
               f'errors): {normal_of(a.human, a.normal_k)}\n')
    rep.append('Ratings (levels of the stage):     green  yellow  red  stuck')
    for s in a.stages:
        for dk, dn in DIFFS:
            c = [counts.get((s, dk, k), 0) for k in ('green', 'yellow', 'red', 'stuck')]
            rep.append(f'  Stage {s} {dn:<5}                    {c[0]:5}  {c[1]:6}  {c[2]:3}  {c[3]:5}')
    rep.append('\nStuck (no run cleared it within the cap):')
    rep += [f'  {s}{n} {dn}: the longest stretch without a brick change {mmss(r["max_idle_s"])}'
            for s, n, dn, r in stuck] or ['  none']
    rep.append(f'\nOut of control (normal player: the longest stretch without a paddle hit over {NOHIT_MAX_S} s, median, '
               f'or over {NOHIT_SHARE:.0%} of the play in stretches over 10 s):')
    rep += [f'  {s}{n} {dn}: longest {r["nohit_s"]:.0f} s, {r["nohit_share"]:.0%} of the play'
            for s, n, dn, r in sorted(lost_ctl, key=lambda x: -x[3]['nohit_share'])] or ['  none']
    rep.append('\nWalled in (breakable bricks no ball can reach; the door bonus B15 reachable: the way out):')
    rep += [f'  {s}{n}: {k} bricks' + (', the door bonus can be reached' if door else ', NO door bonus to reach')
            for s, n, k, door in walled] or ['  none']
    rep.append('\nSlowest (the normal player\'s median time to clear):')
    rep += [f'  {s}{n} {dn}: {mmss(t)}' for t, s, n, dn in sorted(slow, reverse=True)[:15]]
    rep.append('\nHardest (fewest normal-player clears, then lives lost):')
    rep += [f'  {s}{n} {dn}: cleared {r["cleared"]}/{r["runs"]}, lives lost {r["lives"]:.1f} per run, game over '
            f'{r["over"]}, time cap {r["timeout"]}' for _, s, n, dn, r in sorted(hard, key=lambda x: x[0])[:15]]
    text = '\n'.join(rep) + '\n'
    open(f'{OUT}/report.txt', 'w').write(text)
    print(text, end='')
    print(f'-> {os.path.relpath(OUT, ROOT)}/ (report.txt, summary.csv, levels.csv, sheet_<stage>.png)')


if __name__ == '__main__':
    sys.exit(main())
