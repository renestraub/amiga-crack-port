#!/usr/bin/env python3
"""Report of the Amiga frame bench (vbench output), for one run or two side by side (make amiga-bench BASE=...).

Reads <dir>/sections.csv (beam stamps: colour clocks per section of the drawing, balls drawn) and <dir>/frames.csv
(timing colours: whole frame) and prints, in raster lines:
  - the drawing over all frames and per number of balls drawn: frames, average, median, 95 %, 99 %, max, over 112;
  - the average of each section of the drawing;
  - the whole frame: median, 95 %, 99 %, max, frames over 313.
With a base run a third column gives new - base (less is better everywhere).

Usage: report.py <dir> [<base dir>]
"""
import csv
import os
import sys

CLK = 227          # colour clocks per raster line
LIMIT = 112        # lines from the start of the drawing (line 245) to the first picture line
SECTIONS = ['put back under the balls', 'bricks', 'paddle / explosion restores', 'hole', 'drops',
            'pause, explosion', 'save under the balls, shadows', 'paddles', 'balls', 'lives, HUD']


def pct(v, p):
    return v[min(len(v) - 1, int(p * len(v)))] if v else None


def load(d):
    rows = list(csv.DictReader(open(os.path.join(d, 'sections.csv'))))
    frames = list(csv.DictReader(open(os.path.join(d, 'frames.csv'))))
    return rows, frames


def stats(values, limit):
    v = sorted(values)
    if not v:
        return {}
    return {'frames': len(v), 'average': sum(v) / len(v), 'median': pct(v, 0.5), '95 %': pct(v, 0.95),
            '99 %': pct(v, 0.99), 'max': v[-1], f'over {limit} (%)': 100.0 * sum(x > limit for x in v) / len(v)}


def summary(d):
    rows, frames = load(d)
    out = {}
    tot = [int(r['total']) / CLK for r in rows]
    out['drawing, all frames'] = stats(tot, LIMIT)
    has_balls = 'balls' in (rows[0] if rows else {}) and any(int(r['balls']) for r in rows)
    if has_balls:
        for n in sorted({int(r['balls']) for r in rows}):
            label = {0: 'no ball', 1: '1 ball'}.get(n, f'{n} balls')
            out[f'drawing, {label}'] = stats([int(r['total']) / CLK for r in rows if int(r['balls']) == n], LIMIT)
    out['sections (average)'] = {name: sum(int(r[f's{k}']) for r in rows) / CLK / max(1, len(rows))
                                 for k, name in enumerate(SECTIONS)}
    out['whole frame (colours)'] = stats([int(f['whole']) for f in frames], 313)
    return out, has_balls


def fmt(x, key):
    if x is None:
        return '-'
    if key == 'frames' or (isinstance(x, int) and not key.startswith('over')):
        return f'{x}'
    return f'{x:.1f}' if not key.startswith('over') else f'{x:.2f}'


def main():
    if len(sys.argv) not in (2, 3):
        sys.exit(__doc__)
    new, new_balls = summary(sys.argv[1])
    base, base_balls = summary(sys.argv[2]) if len(sys.argv) == 3 else (None, True)
    cols = ['new', 'base', 'diff'] if base else ['']
    print(f'Amiga frame bench (raster lines; drawing limit {LIMIT}, frame 313): {sys.argv[1]}'
          + (f' vs base {sys.argv[2]}' if base else ''))
    if base and not base_balls:
        print('  (the base disk does not publish the ball count: per-ball rows for the new run only)')
    groups = list(new) + [g for g in (base or {}) if g not in new]
    for g in groups:
        print(f'{g + ":":34s}' + ''.join(f'{c:>10}' for c in cols) if base else f'{g}:')
        keys = list((new.get(g) or {}) or (base or {}).get(g, {}))
        for k in keys:
            a = new.get(g, {}).get(k)
            if not base:
                print(f'  {k:32s}{fmt(a, k):>10}')
                continue
            b = base.get(g, {}).get(k)
            diff = '-' if a is None or b is None or k == 'frames' else f'{a - b:+.1f}' if not k.startswith('over') \
                else f'{a - b:+.2f}'
            print(f'  {k:32s}{fmt(a, k):>10}{fmt(b, k):>10}{diff:>10}')


if __name__ == '__main__':
    main()
