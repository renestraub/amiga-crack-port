#!/usr/bin/env python3
"""The player model from René's play (v2, René 2026-12-30): reads the desktop app's input recordings
(make desktop-run START=game STAGE=B LEVEL=7 DIFF=normal REC=1 -> build/work/play/*.rec), replays each one in the core
(port/core/test/replay.c), measures how the player plays, and fits the level bot's human player to it
(port/core/test/levelbot.c --human): the bot plays the same levels, is measured with the same code (its --trace gives
the same frame CSV, frame_csv.h), and its parameters are corrected until its figures match the player's.

    .buildtools/venv/bin/python -I port/tools/levels/fit_player.py [FILE.rec ...] [--rounds 3] [--seeds 4]
    make fit-player

Writes build/work/play/:
  <recording>.events.json   per recording: the games, the levels played, every paddle hit, lost ball, reaction,
                            falling bonus and enemy hit
A recording replays exactly only in the build that made it (its header names the commit): an older one is replayed with
replay.c built from its commit in a git worktree, build/work/replay/<commit> (kept for the next run).
  report.txt                the player's figures, the fitted HUMAN= line, the bot's figures with it, the levels played
                            (the player against the bot), and the figures by time of day and by time into the session
  human.txt                 the fitted HUMAN= line (make level-report HUMAN="$(cat build/work/play/human.txt)")

What is measured (frames are 20 ms; px are lores pixels; the hand = where the hand puts the paddle, CgGame.hand_x):
  reaction     frames from a ball's turn (it starts falling, or a brick / enemy turns it) that needs the paddle 25 px or
               more elsewhere until the hand has moved 4 px that way (one ball in play; not when the hand was moving
               that way already)
  speed, acc   95th percentile of the hand's speed (px per frame, moving frames) and of its change per frame
  offset       where the ball meets the paddle: its centre against the paddle's centre (spread, px)
  sweep        the hand's speed at a paddle hit (over the last 4 frames, as the core bends the ball by it): the share
               of the hits with 1 px per frame or more (aimed), and the spread
  lost, lapse  lost balls per approach (hit or lost); a lapse = lost with the paddle 20 px or more off, or a hand that
               hardly moved in the last 25 frames
  launch       frames a waiting ball waits before the player launches it (not the magnet)
  bonus        falling bonuses: caught, and gone for (caught, or the paddle came at least half the way to it)
  enemy        enemy hits on a ball, and whether the player reached the deflected ball (its next landing a hit)
  control      per level: the longest stretch of play without a paddle hit (the ball waiting on the paddle ends one),
               and the share of play in stretches over 10 s: the ball out of the player's hands (A22, René 2026-12-30)
Fitted (levelbot.c --human): react on the reaction's median, tail on its spread (75 % less the median), vmax / acc on
the hand, off on the offset spread, late on the lost balls that are no lapse, lapse on the lapses, sweep / aim on the
sweeps, bonus on the bonuses gone for (only from MIN_FALLS falling bonuses on; below, the default); late only from
MIN_LOST lost balls on (below, the default)"""
import argparse, csv, datetime, glob, json, os, statistics, subprocess, sys, tempfile
from collections import deque
from concurrent.futures import ThreadPoolExecutor

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PLAY = f'{ROOT}/build/work/play'
FIELD_L, PAD_Y0, PAD_Y1, XMAX = 32, 178, 181, 208 - 6
PW = [36, 34, 32, 30, 28, 28]
CG_PLAY, CG_SLIDE = 0, 2
FALL_V0, FALL_V1 = 210, 234
NB, NF, NE = 3, 2, 2
DIFF = 'ENH'
# the level bot's human player (levelbot.c HUMAN) and the fitted parameters
DEFAULTS = {'react': 12, 'vmax': 8.0, 'acc': 1.5, 'gain': 0.35, 'off': 3.0, 'wall': 4.0, 'tremor': 0.6, 'sweep': 0.5,
            'aim': 0.7, 'lapse': 0.015, 'lapse_sd': 20.0, 'launch_lo': 25, 'launch_hi': 100, 'bonus': 0.85,
            'late': 20, 'tail': 4.0}
MIN_FALLS = 20          # falling bonuses needed to fit the share gone for
MIN_LOST = 20           # lost balls needed to fit late (the losses that are no lapse)
NOHIT_LONG = 500        # frames: a stretch without a paddle hit counted long (levelbot.c NOHIT_LONG)


def tool(name):
    out = subprocess.run([f'{ROOT}/port/scripts/ctool.sh', name], check=True, capture_output=True, text=True).stdout
    return f'{ROOT}/{out.strip().splitlines()[-1]}'


def rows(lines):
    """the frame CSV (frame_csv.h) as lists: numbers, the stage letter at 2, the events last"""
    rd = csv.reader(lines)
    head = next(rd)
    col = {k: i for i, k in enumerate(head)}
    for r in rd:
        v = [float(x) if i not in (2, len(r) - 1) else x for i, x in enumerate(r)]
        yield col, v


def pct(xs, p):
    if not xs: return None
    xs = sorted(xs)
    return xs[min(len(xs) - 1, int(p / 100.0 * len(xs)))]


def med(xs):
    return statistics.median(xs) if xs else None


def sd(xs):
    return statistics.pstdev(xs) if len(xs) > 1 else None


def landing(x, y, vx, vy):
    """the ball's x when its top reaches the paddle line, walls folded; None: not falling (as levelbot.c land)"""
    if vy <= 0.01 or y > PAD_Y1: return None
    t = max(0.0, (PAD_Y0 - y) / vy)
    u, w = x - FIELD_L + vx * t, XMAX - FIELD_L
    while u < 0 or u > w:
        u = -u if u < 0 else w + w - u
    return u + FIELD_L, t


# ---------------------------------------------------------------- the measurement (one game at a time)
class Game:
    def __init__(self, num, t0):
        self.num, self.t0 = num, t0      # t0: the wall clock at step 0 of the recording (None: a bot run)
        self.hits, self.misses, self.reacts, self.falls, self.enemy, self.launches, self.levels = [], [], [], [], [], [], []
        self.speeds, self.accs = [], []
        self.hand = deque(maxlen=64)
        self.prev = None
        self.ball_prev = [None] * NB      # (on, x, y, vx, vy)
        self.at_line = [None] * NB        # the ball where it crossed the paddle line: (cx, paddle centre, half width)
        self.land_prev = None
        self.probe = None
        self.kept_n = None
        self.fall_rec = [None] * NF
        self.pending_enemy = [None] * NB
        self.seg = None
        self.first_step = None

    def wall(self, step):
        return None if self.t0 is None else self.t0 + step * 0.02

    @staticmethod
    def close_nohit(s):
        n = s['nohit']
        if n > s['max_nohit']: s['max_nohit'] = n
        if n > NOHIT_LONG: s['nohit_long'] += n
        s['nohit'] = 0

    def end_seg(self, result):
        if self.seg:
            self.close_nohit(self.seg)
            del self.seg['nohit']
            self.seg['result'] = result
            self.levels.append(self.seg)
            self.seg = None

    def frame(self, c, v):
        g = lambda k: v[c[k]]
        step, ev = int(g('step')), v[-1]
        if self.first_step is None: self.first_step = step
        key = (v[2], int(g('level')), int(g('diff')))
        play = g('phase') == CG_PLAY and g('paused') == 0
        if self.seg is None or self.seg['key'] != key:
            if self.seg is not None:
                self.end_seg('clear' if self.seg['bricks_end'] == 0 or key[1] > self.seg['key'][1] else
                             'door' if self.seg['slide'] else 'changed')
            self.seg = {'key': key, 'stage': key[0], 'level': key[1], 'diff': DIFF[key[2]], 'start_step': step,
                        'wall': self.wall(step), 'play_frames': 0, 'lives_lost': 0, 'bricks0': int(g('bricks')),
                        'bricks_end': int(g('bricks')), 'slide': False, 'paddle_hits': 0, 'max_nohit': 0,
                        'nohit_long': 0, 'nohit': 0}
        s = self.seg
        s['bricks_end'] = int(g('bricks'))
        if g('phase') == CG_SLIDE: s['slide'] = True
        if 'X' in ev: s['lives_lost'] += 1
        if 'P' in ev: s['paddle_hits'] += 1
        if play:
            s['play_frames'] += 1
            if 'P' in ev or g('kept') == 1: self.close_nohit(s)   # as levelbot.c: a paddle hit or the waiting ball
            else: s['nohit'] += 1
        hand, size = g('hand'), int(g('size'))
        half = PW[size] / 2.0
        pc = g('pad') + FIELD_L + half          # the paddle's centre, screen px
        if not play:
            self.prev = None
            self.probe = None
            self.hand.clear()
            return
        # the hand
        if self.hand:
            dv = hand - self.hand[-1]
            if abs(dv) >= 1: self.speeds.append(abs(dv))
            if len(self.hand) >= 2:
                dv0 = self.hand[-1] - self.hand[-2]
                if abs(dv) >= 1 or abs(dv0) >= 1: self.accs.append(abs(dv - dv0))
        self.hand.append(hand)
        sweep = (hand - self.hand[-5]) / 4.0 if len(self.hand) >= 5 else 0.0
        # the launch of a waiting ball
        if g('kept') == 1 and g('magnet') == 0:
            self.kept_n = 0 if self.kept_n is None else self.kept_n + 1
        elif self.kept_n is not None:
            if g('kept') == 0: self.launches.append(self.kept_n)
            self.kept_n = None
        balls = []
        for i in range(NB):
            b = f'b{i}'
            balls.append((g(b + 'on'), g(b + 'x'), g(b + 'y'), g(b + 'vx'), g(b + 'vy')))
        # paddle hits and lost balls
        for i, (on, x, y, vx, vy) in enumerate(balls):
            p = self.ball_prev[i]
            if on and p and p[0] and p[2] < PAD_Y0 <= y:
                self.at_line[i] = (x + 3, pc, half)
            if 'P' in ev and on and p and p[0] and p[4] > 0 and vy < 0 and y > 150:
                h = {'step': step, 'ball': i, 'offset': round(x + 3 - pc, 2), 'sweep': round(sweep, 2), 'size': size}
                self.hits.append(h)
                if self.pending_enemy[i]:
                    self.pending_enemy[i]['reached'] = True
                    self.pending_enemy[i] = None
            if p and p[0] and p[4] > 0 and p[2] <= 190 < y:
                cx, pcl, hw = self.at_line[i] or (x + 3, pc, half)
                gap = abs(cx - pcl) - hw - 3
                moved = max(self.hand) - min(self.hand) if len(self.hand) >= 25 else 99
                still = max(list(self.hand)[-25:]) - min(list(self.hand)[-25:]) if len(self.hand) >= 25 else moved
                self.misses.append({'step': step, 'ball': i, 'gap': round(gap, 1), 'lapse': gap >= 20 or still < 2})
                if self.pending_enemy[i]:
                    self.pending_enemy[i]['reached'] = False
                    self.pending_enemy[i] = None
        # enemy hits
        for k in range(NB):
            if f'H{k}' in ev:
                p = self.ball_prev[k] or balls[k]
                rec = {'step': step, 'ball': k, 'before': [p[3], p[4]], 'after': [balls[k][3], balls[k][4]],
                       'reached': None}
                self.enemy.append(rec)
                self.pending_enemy[k] = rec
        # reaction: one ball in play
        live = [b for b in balls if b[0]]
        if len(live) == 1:
            on, x, y, vx, vy = live[0]
            L = landing(x, y, vx, vy)
            if L and (self.land_prev is None or abs(L[0] - self.land_prev) > 24):
                target = L[0] + 3 - FIELD_L - half
                need = target - hand
                d = 1 if need > 0 else -1
                before = (hand - self.hand[-5]) * d if len(self.hand) >= 5 else 0
                if abs(need) > 25 and before <= 2 and L[1] > 8:
                    self.probe = {'t0': step, 'h0': hand, 'dir': d, 'until': step + min(60, L[1])}
                else:
                    self.probe = None
            self.land_prev = L[0] if L else None
        else:
            self.land_prev = None
            self.probe = None
        if self.probe:
            pr = self.probe
            if (hand - pr['h0']) * pr['dir'] >= 4:
                self.reacts.append(step - pr['t0'])
                self.probe = None
            elif step > pr['until']:
                self.probe = None
        # falling bonuses
        for i in range(NF):
            t, fx, fv = int(g(f'f{i}type')), g(f'f{i}x'), g(f'f{i}v')
            r = self.fall_rec[i]
            if r and (t == 0 or t != r['type'] or abs(fx - r['x']) > 1):
                r['caught'] = t == 0 and FALL_V0 - 6 <= r['v'] <= FALL_V1
                r['went'] = r['caught'] or r['min_dist'] <= 0.5 * r['dist0']
                self.falls.append(r)
                self.fall_rec[i] = r = None
            if t and r is None:
                d0 = abs(fx + 8 - pc)
                self.fall_rec[i] = r = {'step': step, 'type': t, 'x': fx, 'v': fv, 'dist0': round(d0, 1), 'min_dist': d0}
            if r:
                r['v'] = fv
                r['min_dist'] = min(r['min_dist'], abs(fx + 8 - pc))
        self.ball_prev = balls

    def finish(self):
        self.end_seg('end')
        for r in self.falls: r['min_dist'] = round(r['min_dist'], 1)


def measure(lines, t0=None, upto=None):
    games, cur = [], None
    for c, v in rows(lines):
        if upto and v[c['step']] >= upto: break
        n = int(v[c['game']])
        if cur is None or cur.num != n:
            if cur: cur.finish()
            cur = Game(n, t0)
            games.append(cur)
        cur.frame(c, v)
    if cur: cur.finish()
    return games


def figures(games):
    hits = [h for g in games for h in g.hits]
    misses = [m for g in games for m in g.misses]
    falls = [f for g in games for f in g.falls]
    enemy = [e for g in games for e in g.enemy]
    reacts = [r for g in games for r in g.reacts]
    launches = [x for g in games for x in g.launches]
    appr = len(hits) + len(misses)
    sweeps = [h['sweep'] for h in hits]
    return {
        'approaches': appr, 'hits': len(hits), 'lost': len(misses), 'reactions': len(reacts),
        'react_med': med(reacts), 'react_p25': pct(reacts, 25), 'react_p75': pct(reacts, 75),
        'react_tail': pct(reacts, 75) - med(reacts) if reacts else None,
        'speed_p95': pct([s for g in games for s in g.speeds], 95),
        'acc_p95': pct([a for g in games for a in g.accs], 95),
        'offset_sd': sd([h['offset'] for h in hits]),
        'sweep_share': (sum(1 for s in sweeps if abs(s) >= 1.0) / len(sweeps)) if sweeps else None,
        'sweep_sd': sd(sweeps),
        'lost_rate': len(misses) / appr if appr else None,
        'lapse_rate': sum(1 for m in misses if m['lapse']) / appr if appr else None,
        'lapse_gap': med([m['gap'] for m in misses if m['lapse']]),
        'launch_p10': pct(launches, 10), 'launch_p50': pct(launches, 50), 'launch_p90': pct(launches, 90),
        'falls': len(falls), 'caught': (sum(f['caught'] for f in falls) / len(falls)) if falls else None,
        'went_for': (sum(f['went'] for f in falls) / len(falls)) if falls else None,
        'enemy_hits': len(enemy),
        'enemy_reached': (sum(1 for e in enemy if e['reached']) / sum(1 for e in enemy if e['reached'] is not None))
        if any(e['reached'] is not None for e in enemy) else None,
    }


# ---------------------------------------------------------------- the recordings
def rec_head(path):
    """The recording's header, None if there is none yet (a recording still being written)."""
    with open(path, 'rb') as fp:
        parts = fp.readline().decode(errors='replace').split(' ', 2)
    if len(parts) < 3 or parts[0] != 'CRACKREC':
        return None
    try:
        return json.loads(parts[2])
    except json.JSONDecodeError:
        return None


def git(*args):
    p = subprocess.run(['git', '-C', ROOT] + list(args), capture_output=True, text=True)
    return p.stdout.strip() if p.returncode == 0 else None


def build_commit(build):
    """the commit a build text (port/scripts/version.sh) names: 2.0.0-beta.1+20.g4b1a3f0[.dirty] -> 4b1a3f0, a release
    2.0.0-beta.1 -> its tag; None: not known (+custom, +unknown, a commit not in this repository)"""
    if not build: return None
    rest = build.split('+', 1)[1] if '+' in build else ''
    ref = 'v' + build if not rest else next((x[1:] for x in rest.split('.') if x.startswith('g') and len(x) > 4), None)
    return git('rev-parse', '--verify', '--quiet', f'{ref}^{{commit}}') if ref else None


def replay_tool(head, current, cache, notes):
    """the replay tool of the build that made a recording: a recording replays exactly only in its own build (the game
    changes from commit to commit). The current one when the recording names this checkout's commit (or no known
    commit); else replay.c built from that commit in a git worktree build/work/replay/<commit> (kept for the next run;
    make clean removes it with build/)"""
    commit = build_commit(head.get('build'))
    if commit is None or commit == git('rev-parse', 'HEAD'):
        return current
    if commit in cache:
        return cache[commit]
    wt = f'{ROOT}/build/work/replay/{commit[:12]}'
    exe = f'{wt}/build/work/ctools/replay'
    if not os.path.isfile(exe):
        git('worktree', 'prune')   # (a worktree make clean removed)
        if not os.path.isdir(wt) and git('worktree', 'add', '--detach', wt, commit) is None:
            notes.append(f"build {head.get('build')}: no worktree of {commit[:12]}, replayed with this build")
            cache[commit] = current
            return current
        if not os.path.exists(f'{wt}/.buildtools'):
            os.symlink(f'{ROOT}/.buildtools', f'{wt}/.buildtools')
        print(f"building the replay of build {head.get('build')} in {os.path.relpath(wt, ROOT)} ...", flush=True)
        p = subprocess.run([f'{wt}/port/scripts/ctool.sh', 'replay'], capture_output=True, text=True,
                           env={k: v for k, v in os.environ.items() if not k.startswith('CRACK_TEST_')})
        if p.returncode != 0 or not os.path.isfile(exe):
            notes.append(f"build {head.get('build')}: its replay did not build, replayed with this build")
            cache[commit] = current
            return current
    cache[commit] = exe
    return exe


def read_rec(replay, path):
    head = rec_head(path)
    p = subprocess.run([replay, path, '--frames'], capture_output=True, text=True)
    note = p.stderr.strip().splitlines()[-1] if p.stderr.strip() else ''
    upto = None
    if p.returncode == 1 and 'different (first at step' in note:
        first = int(note.split('first at step ')[1].split(')')[0])
        upto = first - 250 if first > 250 else 1   # the last check that was still the same
    elif p.returncode != 0:
        return head, None, note
    t0 = head.get('unix')
    games = measure(p.stdout.splitlines(), t0, upto)
    return head, games, note


def local(t):
    return datetime.datetime.fromtimestamp(t) if t else None


# ---------------------------------------------------------------- the bot with a parameter set
def human_arg(par):
    return ','.join(f'{k}={round(v, 3) if isinstance(v, float) else v}' for k, v in par.items())


def bot_games(levelbot, levels, par, seeds, cap):
    def one(lv):
        stage, level, diff = lv
        with tempfile.NamedTemporaryFile(suffix='.csv', delete=False) as tf:
            tpath = tf.name
        cmd = [levelbot, '--stages', stage, '--levels', str(level), '--diffs', str(DIFF.index(diff)), '--seeds',
               str(seeds), '--bots', 'h', '--cap', str(cap), '--human', human_arg(par), '--trace', tpath]
        out = subprocess.run(cmd, check=True, capture_output=True, text=True).stdout
        with open(tpath) as fp:
            games = measure(fp)
        os.unlink(tpath)
        return lv, list(csv.DictReader(out.splitlines())), games
    with ThreadPoolExecutor() as ex:
        return list(ex.map(one, levels))


def fit(levelbot, levels, target, rounds, seeds, cap, log):
    par = dict(DEFAULTS)
    if target['launch_p10'] is not None:
        par['launch_lo'] = max(1, int(target['launch_p10']))
        par['launch_hi'] = max(par['launch_lo'], int(target['launch_p90']))
    best = None
    for rnd in range(rounds + 1):
        res = bot_games(levelbot, levels, par, seeds, cap)
        fb = figures([g for _, _, gs in res for g in gs])
        log.append((rnd, dict(par), fb))
        best = (dict(par), fb, res)
        if rnd == rounds: break
        def ratio(k):
            return target[k] / fb[k] if target[k] and fb[k] else 1.0
        if target['react_med'] is not None and fb['react_med'] is not None:
            par['react'] = int(min(62, max(0, round(par['react'] + target['react_med'] - fb['react_med']))))
        if target['react_tail'] is not None and fb['react_tail'] is not None:
            par['tail'] = min(40.0, max(0.0, par['tail'] + target['react_tail'] - fb['react_tail']))
        # the losses that are no lapse: the place's error near the hit (late correction: a longer one, fewer losses)
        t_nl = (target['lost_rate'] or 0) - (target['lapse_rate'] or 0)
        b_nl = (fb['lost_rate'] or 0) - (fb['lapse_rate'] or 0)
        if target['lost'] >= MIN_LOST and t_nl > 0 and b_nl > 0:
            par['late'] = int(min(60, max(0, round(max(par['late'], 4) * b_nl / t_nl))))
        par['vmax'] = min(40.0, max(1.0, par['vmax'] * ratio('speed_p95')))
        par['acc'] = min(20.0, max(0.2, par['acc'] * ratio('acc_p95')))
        par['off'] = min(20.0, max(0.0, par['off'] * ratio('offset_sd')))
        par['sweep'] = min(5.0, max(0.0, par['sweep'] * ratio('sweep_sd')))
        if target['sweep_share'] is not None and fb['sweep_share'] is not None:
            par['aim'] = min(1.0, max(0.0, par['aim'] + target['sweep_share'] - fb['sweep_share']))
        if target['lapse_rate'] is not None:
            par['lapse'] = min(0.5, max(0.0, par['lapse'] * ratio('lapse_rate') if fb['lapse_rate'] else
                                        par['lapse'] + target['lapse_rate']))
        if target['lapse_gap']: par['lapse_sd'] = min(80.0, max(5.0, target['lapse_gap'] * 1.25))
        if target['falls'] >= MIN_FALLS and target['went_for'] is not None and fb['went_for'] is not None:
            par['bonus'] = min(1.0, max(0.0, par['bonus'] + target['went_for'] - fb['went_for']))
    return best


# ---------------------------------------------------------------- the report
def fmt(x, n=2):
    if x is None: return '-'
    if isinstance(x, float): return f'{x:.{n}f}'
    return str(x)


FIG_ROWS = [('approaches', 'approaches (hits + lost balls)', 0), ('react_med', 'reaction, median (frames)', 1),
            ('react_p25', '  25 %', 0), ('react_p75', '  75 %', 0), ('speed_p95', 'hand speed, 95 % (px/frame)', 2),
            ('acc_p95', 'hand acceleration, 95 %', 2), ('offset_sd', 'hit offset spread (px)', 2),
            ('sweep_share', 'aimed hits (sweep >= 1 px/frame)', 2), ('sweep_sd', 'sweep spread (px/frame)', 2),
            ('lost_rate', 'lost balls per approach', 3), ('lapse_rate', 'lapses per approach', 3),
            ('lapse_gap', 'lapse: paddle off by (px, median)', 1), ('launch_p50', 'launch wait, median (frames)', 0),
            ('falls', 'falling bonuses', 0), ('caught', '  caught', 2), ('went_for', '  gone for', 2),
            ('enemy_hits', 'enemy hits on a ball', 0), ('enemy_reached', '  deflected ball reached', 2)]


def group_figs(games, keyf):
    groups = {}
    for g in games:
        k = keyf(g)
        if k is not None: groups.setdefault(k, []).append(g)
    return {k: figures(v) for k, v in sorted(groups.items())}


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument('files', nargs='*', help='recordings (default: build/work/play/*.rec)')
    ap.add_argument('--rounds', type=int, default=3, help='fit rounds (the bot plays the levels each round)')
    ap.add_argument('--seeds', type=int, default=4, help='bot runs per level and round')
    ap.add_argument('--cap', type=int, default=30000, help='frames per bot run')
    a = ap.parse_args()
    files = a.files or sorted(glob.glob(f'{PLAY}/*.rec'))
    if not files:
        sys.exit(f'no recordings: make desktop-run START=game STAGE=A LEVEL=1 REC=1 (-> {PLAY})')
    os.makedirs(PLAY, exist_ok=True)
    replay, levelbot = tool('replay'), tool('levelbot')
    all_games, sessions, notes, builds = [], [], [], {}
    for path in files:
        name = os.path.basename(path)
        rec = rec_head(path)
        if rec is None:
            notes.append(f'{name}: no header yet (still being recorded?), skipped')
            continue
        head, games, note = read_rec(replay_tool(rec, replay, builds, notes), path)
        if games is None:
            notes.append(f'{name}: not replayed ({note})')
            continue
        if 'different' in note and ' 0 different' not in note:
            notes.append(f'{name}: the replay went another way, used up to the last same check ({note})')
        for g in games:
            g.session, g.rec = len(sessions), name
            g.session_t0 = head.get('unix')
        sessions.append((name, head, games))
        all_games += games
        with open(path[:-4] + '.events.json', 'w') as fp:
            json.dump({'recording': name, 'header': head, 'replay': note,
                       'games': [{'game': g.num, 'levels': [{k: v for k, v in s.items() if k != 'key'} for s in g.levels],
                                  'hits': g.hits, 'lost': g.misses, 'reactions': g.reacts, 'launches': g.launches,
                                  'falls': g.falls, 'enemy_hits': g.enemy} for g in games]}, fp, indent=1)
    if not all_games:
        sys.exit('\n'.join(notes) or 'no games in the recordings')
    target = figures(all_games)
    # the levels played (each once in the bot's set)
    played = {}
    for g in all_games:
        for s in g.levels:
            if s['play_frames'] >= 250: played.setdefault((s['stage'], s['level'], s['diff']), []).append(s)
    levels = sorted(played)
    log = []
    par, fb, res = fit(levelbot, levels, target, a.rounds, a.seeds, a.cap, log)
    line = human_arg(par)
    with open(f'{PLAY}/human.txt', 'w') as fp:
        fp.write(line + '\n')

    out = []
    w = out.append
    w(f'Player model from {len(sessions)} recording(s), {len(all_games)} game(s), '
      f'{sum(s["play_frames"] for g in all_games for s in g.levels) / 3000:.1f} minutes of play')
    for n in notes: w('  note: ' + n)
    if target['approaches'] < 60:
        w(f'  few approaches ({target["approaches"]}): the figures are rough; play more for a steady fit')
    if target['lost'] < MIN_LOST:
        w(f'  {target["lost"]} lost balls (fewer than {MIN_LOST}): late (the correction) is not fitted, the default kept')
    if target['falls'] < MIN_FALLS:
        w(f'  {target["falls"]} falling bonuses (fewer than {MIN_FALLS}): the bonus share is not fitted, the default kept')
    w('')
    w(f'HUMAN="{line}"')
    w('  (make level-report HUMAN="$(cat build/work/play/human.txt)")')
    w('')
    w(f'{"":38} {"player":>9} {"bot, fitted":>12} {"bot, default":>13}')
    f0 = log[0][2]
    for k, label, n in FIG_ROWS:
        w(f'{label:38} {fmt(target[k], n):>9} {fmt(fb[k], n):>12} {fmt(f0[k], n):>13}')
    w('')
    w('Levels played: the player against the bot with the fitted parameters (bot: median of its runs);')
    w('  no hit: the longest stretch without a paddle hit (s) / the share of play in stretches over 10 s')
    w(f'{"level":8} {"player: result":14} {"min":>5} {"lives":>5} {"no hit":>9}   {"bot: cleared":>12} {"min":>5} '
      f'{"lives":>5} {"no hit":>9}')
    bot_by = {lv: rows_ for lv, rows_, _ in res}
    for lv in levels:
        segs = played[lv]
        br = bot_by.get(lv, [])
        cl = sum(1 for r in br if r['result'] in ('clear', 'door'))
        bmin = med([int(r['frames']) / 3000 for r in br if r['result'] in ('clear', 'door')])
        blives = med([int(r['lives_lost']) for r in br])
        bnh = med([int(r['max_nohit']) / 50 for r in br])
        bfr = sum(int(r['frames']) for r in br)
        bsh = sum(int(r['nohit_long']) for r in br) / bfr if bfr else 0.0
        for s in segs:
            sh = s['nohit_long'] / s['play_frames'] if s['play_frames'] else 0.0
            w(f'{lv[0]}{lv[1]:<2} {lv[2]:4} {s["result"]:14} {s["play_frames"] / 3000:5.1f} {s["lives_lost"]:5d} '
              f'{s["max_nohit"] / 50:4.0f} {sh:3.0%}   {f"{cl}/{len(br)}":>12} {fmt(bmin, 1):>5} {fmt(blives, 1):>5} '
              f'{fmt(bnh, 0):>4} {bsh:3.0%}')
    w('')
    w('By time of day (the hour a game started)')
    def band(g):
        t = local(g.wall(g.first_step or 0))
        if not t: return None
        return 'morning (before 12)' if t.hour < 12 else 'afternoon (12-18)' if t.hour < 18 else 'evening (from 18)'
    def into(g):
        t = g.wall(g.first_step or 0)
        if t is None or g.session_t0 is None: return None
        m = (t - g.session_t0) / 60
        return 'first 10 min' if m < 10 else '10-20 min' if m < 20 else 'after 20 min'
    for title, keyf in (('', band), ('By time into the session (minutes since the recording started)', into)):
        if title:
            w('')
            w(title)
        gf = group_figs(all_games, keyf)
        w(f'{"":22} {"games":>5} {"appr.":>6} {"react":>6} {"offset":>7} {"lost":>6} {"lapse":>6}')
        for k, f in gf.items():
            ng = sum(1 for g in all_games if keyf(g) == k)
            w(f'{k:22} {ng:5d} {f["approaches"]:6d} {fmt(f["react_med"], 1):>6} {fmt(f["offset_sd"], 1):>7} '
              f'{fmt(f["lost_rate"], 3):>6} {fmt(f["lapse_rate"], 3):>6}')
    w('')
    w('Fit rounds (the bot on the levels played, %d runs each)' % a.seeds)
    for rnd, p, f in log:
        w(f'  {rnd}: react {p["react"]} vmax {p["vmax"]:.2f} acc {p["acc"]:.2f} off {p["off"]:.2f} aim {p["aim"]:.2f} '
          f'sweep {p["sweep"]:.2f} lapse {p["lapse"]:.3f} bonus {p["bonus"]:.2f} late {p["late"]} tail {p["tail"]:.1f} '
          f'-> react {fmt(f["react_med"], 1)} p75 {fmt(f["react_p75"], 0)} '
          f'speed {fmt(f["speed_p95"])} offset {fmt(f["offset_sd"])} lost {fmt(f["lost_rate"], 3)}')
    with open(f'{PLAY}/report.txt', 'w') as fp:
        fp.write('\n'.join(out) + '\n')
    print('\n'.join(out))
    print(f'\n-> {PLAY}/report.txt, human.txt, *.events.json')


if __name__ == '__main__':
    main()
