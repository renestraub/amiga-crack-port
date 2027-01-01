"""The level JSON (v2, René 2026-12-24): the one format of the stage files (converted/stages/Stage_A..O.json, written by
tools/convert/copy_data.py from amiga/data/Stages), the demo level (art/demo_level.json) and the test levels
(tools/assets/test_levels/<name>.json). tools/assets/make_game.py turns them back into the bytes the game reads
(docs/game_analysis.md "Level format"): a level = 190 bytes, the word hits, 6 colour words $0RGB, 16 rows x 11 cells;
a stage file = 32 levels + 64 bytes after them (6144 bytes).

    {"version": 1, "stage": "A",
     "levels": [{"level": 1, "hits": 4, "colours": ["f44", "fa0", "ff0", "4d4", "4af", "c4f"],
                 "grid": ["X  .  1  1  1  1  1  1  1  .  X", ...]}, ...],
     "tail": "<the 64 bytes after the levels, hex>"}

v2 (René 2027-01-01), the new stage form (art/stages/, the start stage = the game's Stage F): no "tail", 1..32 levels
(numbered 1..n in order), each with the test levels' "enemies" (the dict per difficulty), "first" and "loop" (not
"difficulty"). Its stage file has the same 6144 bytes: the n levels, zeros, then at STG2_AT (the old tail's place)
"STG2" and n (a word), zeros; the levels' enemies go into enemy.bin (make_game.py). The core reads n there
(cg_game.c stage_levels; a file without "STG2": 32 levels).

stage: "A".."O", "demo", or a test level's name; tail: the converted stage files only. hits: the editor's setting, unused by the game
(kept: the files give back the original bytes). grid: up to 16 rows of 11 cells, top row first (missing rows are
empty), cells separated by spaces:
    .      empty
    1..6   a coloured brick (the colours 1..6)
    X      indestructible (type 8)
    G<n>   grey stone with n hits, 1..8 (type 7, the hits in bits 5..7, 8 = 0; EASY halves the hits)
    B<n>   bonus brick of type n, 9..18 (11 = enlarge the paddle, the only bonus the demo catches; 18 = the slow ball,
           v2 2027-01-01)
    #hh    any other byte (hex; none in the original stages)
Test levels only (v2, docs/ENEMIES_V2.md 7.1; read by make_game.py, not part of the 190 bytes): "difficulty": "EASY" |
"NORMAL" | "HARD" (played at it whatever the menu says) and "enemies": [{"type": "bat", "path": "eight", "always": true},
...] (the level's enemies instead of the cast; types and paths of tools/assets/enemies.json; always: one comes again 1 s
after it left or broke; v2 2027-01-01, the start stage: {"NORMAL": [...], "HARD": [...]} = the level's own cast per
difficulty, picked at random with the difficulty's gap, number at once and helper; a difficulty left out: its cast;
"first": n = its first enemy after n s, 0..255); "loop": true (the loop breaker is due from the launch: the bat flies to the ball's next
reflection, no real loop needed; again whenever no enemy is out). A test level is level 1; a test set
(test_levels/enemies.json) has several of Stage A's levels ("level" 1..32, each once; "difficulty" on level 1 only, set
at the game start), and a level without "grid" (and without "hits" / "colours") keeps Stage A's bricks.

    python3 tools/assets/levels.py --check FILE.json ...   read each file and write it again: the same text"""
import json, sys

VERSION = 1
LEVEL = 190          # bytes of one level
LEVELS = 32          # levels of a stage file
TAIL = 64            # bytes after them
STG2_AT = LEVELS * LEVEL   # v2: the new stage form's "STG2" and level count, where the tail was
ROWS, COLS = 16, 11


def cell_text(v):
    """the cell code of a grid byte"""
    t, h = v & 31, v >> 5
    if v == 0: return '.'
    if 1 <= v <= 6: return str(v)
    if v == 8: return 'X'
    if t == 7: return f'G{h or 8}'
    if 9 <= v <= 18: return f'B{v}'
    return f'#{v:02x}'


def cell_byte(c, where):
    """the grid byte of a cell code"""
    if c == '.': return 0
    if c in ('1', '2', '3', '4', '5', '6'): return int(c)
    if c == 'X': return 8
    if c[0] == 'G' and c[1:].isdigit() and 1 <= int(c[1:]) <= 8: return 7 + ((int(c[1:]) & 7) << 5)
    if c[0] == 'B' and c[1:].isdigit() and 9 <= int(c[1:]) <= 18: return int(c[1:])
    if c[0] == '#' and len(c) == 3:
        try: return int(c[1:], 16)
        except ValueError: pass
    raise SystemExit(f'{where}: unknown cell {c!r}')


def level_to_obj(b, n):
    """level n (1..) of 190 bytes -> its JSON object"""
    grid = []
    for r in range(ROWS):
        cells = [cell_text(v) for v in b[14 + r * COLS:14 + (r + 1) * COLS]]
        grid.append(' '.join(c.ljust(2) for c in cells).rstrip())
    return {'level': n, 'hits': int.from_bytes(b[0:2], 'big'),
            'colours': [f'{int.from_bytes(b[2 + 2 * i:4 + 2 * i], "big"):03x}' for i in range(6)], 'grid': grid}


def level_bytes(lv, where):
    """a level's JSON object -> its 190 bytes"""
    out = bytearray(LEVEL)
    hits, cols, grid = lv.get('hits', 0), lv.get('colours'), lv.get('grid')
    if not (isinstance(hits, int) and 0 <= hits < 0x10000): raise SystemExit(f'{where}: hits 0..65535')
    if not (isinstance(cols, list) and len(cols) == 6): raise SystemExit(f'{where}: 6 colours "rgb"')
    if not (isinstance(grid, list) and 1 <= len(grid) <= ROWS): raise SystemExit(f'{where}: 1..16 grid rows')
    out[0:2] = hits.to_bytes(2, 'big')
    for i, c in enumerate(cols):
        try: v = int(c, 16)
        except (TypeError, ValueError): v = -1
        if not (isinstance(c, str) and len(c) == 3 and 0 <= v < 0x1000): raise SystemExit(f'{where}: colour {c!r}, "rgb"')
        out[2 + 2 * i:4 + 2 * i] = v.to_bytes(2, 'big')
    for r, row in enumerate(grid):
        cells = row.split() if isinstance(row, str) else []
        if len(cells) != COLS: raise SystemExit(f'{where}: row {r + 1}: 11 cells (has {len(cells)})')
        out[14 + r * COLS:14 + (r + 1) * COLS] = bytes(cell_byte(c, f'{where}: row {r + 1}') for c in cells)
    return bytes(out)


def load(path):
    """a level JSON file -> its object (the version and the levels checked)"""
    obj = json.load(open(path, encoding='utf-8'))
    if not isinstance(obj, dict) or obj.get('version') != VERSION:
        raise SystemExit(f'{path}: not a level file of version {VERSION}')
    if not (isinstance(obj.get('levels'), list) and obj['levels']): raise SystemExit(f'{path}: no levels')
    return obj


def stage_bytes(path):
    """a stage file's JSON -> the stage file (32 levels + the tail; the new form: n levels, zeros, "STG2", n, zeros)"""
    obj = load(path)
    if 'tail' not in obj: return new_stage_bytes(path, obj)
    if len(obj['levels']) != LEVELS: raise SystemExit(f'{path}: {LEVELS} levels (has {len(obj["levels"])})')
    tail = bytes.fromhex(obj.get('tail', ''))
    if len(tail) != TAIL: raise SystemExit(f'{path}: tail of {TAIL} bytes')
    for n, lv in enumerate(obj['levels']):   # v2: the enemies of a level and its difficulty are for test levels only
        if 'enemies' in lv or 'difficulty' in lv or 'loop' in lv or 'first' in lv:
            raise SystemExit(f'{path}: level {n + 1}: "enemies" / "difficulty" / "loop" / "first" only in test levels')
    return b''.join(level_bytes(lv, f'{path}: level {n + 1}') for n, lv in enumerate(obj['levels'])) + tail


def new_stage_bytes(path, obj):
    """the new stage form (v2 2027-01-01, no "tail") -> its 6144 bytes"""
    lvs = obj['levels']
    if len(lvs) > LEVELS: raise SystemExit(f'{path}: 1..{LEVELS} levels (has {len(lvs)})')
    for n, lv in enumerate(lvs):
        if lv.get('level') != n + 1: raise SystemExit(f'{path}: entry {n + 1}: "level" {n + 1} (the levels in order)')
        if 'difficulty' in lv: raise SystemExit(f'{path}: level {n + 1}: "difficulty" only in test levels')
        if 'enemies' in lv and not isinstance(lv['enemies'], dict):
            raise SystemExit(f'{path}: level {n + 1}: "enemies" per difficulty ({{"NORMAL": [...], ...}})')
    out = bytearray(LEVELS * LEVEL + TAIL)
    for n, lv in enumerate(lvs): out[n * LEVEL:(n + 1) * LEVEL] = level_bytes(lv, f'{path}: level {n + 1}')
    out[STG2_AT:STG2_AT + 6] = b'STG2' + len(lvs).to_bytes(2, 'big')
    return bytes(out)


def one_level_bytes(path):
    """a file of one level (the demo, a test level) -> its 190 bytes"""
    obj = load(path)
    if len(obj['levels']) != 1: raise SystemExit(f'{path}: one level (has {len(obj["levels"])})')
    return level_bytes(obj['levels'][0], f'{path}: level 1')


def test_levels(path):
    """a test level (one level, number 1) or a test set (several of Stage A's levels 1..32, CRACK_TEST_LEVEL=<name>)
    -> [(level number, its 190 bytes, or None: no "grid", Stage A's own bricks and colours stay)]"""
    obj = load(path)
    out, seen = [], set()
    for k, lv in enumerate(obj['levels']):
        n = lv.get('level')
        if not (isinstance(n, int) and 1 <= n <= LEVELS) or n in seen:
            raise SystemExit(f'{path}: entry {k + 1}: "level" 1..{LEVELS}, each once')
        if 'difficulty' in lv and n != 1:   # set when the game starts (at Stage A level 1)
            raise SystemExit(f'{path}: level {n}: "difficulty" only on level 1')
        seen.add(n)
        out.append((n, level_bytes(lv, f'{path}: level {n}') if 'grid' in lv else None))
    return out


def dumps(obj):
    """the file text: one key per line, one grid row per line"""
    out = ['{', f'  "version": {obj["version"]},', f'  "stage": {json.dumps(obj["stage"])},', '  "levels": [']
    for i, lv in enumerate(obj['levels']):
        keys = [f'      "level": {lv["level"]}']   # a test set's level without "grid": Stage A's bricks (no hits / colours)
        if 'hits' in lv: keys.append(f'      "hits": {lv["hits"]}')
        if 'colours' in lv: keys.append(f'      "colours": {json.dumps(lv["colours"])}')
        if 'difficulty' in lv: keys.append(f'      "difficulty": {json.dumps(lv["difficulty"])}')
        if 'enemies' in lv: keys.append(f'      "enemies": {json.dumps(lv["enemies"])}')
        if 'first' in lv: keys.append(f'      "first": {lv["first"]}')
        if 'loop' in lv: keys.append(f'      "loop": {json.dumps(lv["loop"])}')
        if 'grid' in lv:
            keys.append('\n'.join(['      "grid": [']
                                  + [f'        {json.dumps(r)}' + (',' if k < len(lv['grid']) - 1 else '') for k, r in enumerate(lv['grid'])]
                                  + ['      ]']))
        out += ['    {', ',\n'.join(keys), '    }' + (',' if i < len(obj['levels']) - 1 else '')]
    out.append('  ]' + (',' if 'tail' in obj else ''))
    if 'tail' in obj: out.append(f'  "tail": {json.dumps(obj["tail"])}')
    return '\n'.join(out + ['}']) + '\n'


def stage_text(data, stage):
    """a stage file's bytes -> its JSON text"""
    assert len(data) == LEVELS * LEVEL + TAIL, f'stage {stage}: {len(data)} bytes'
    return dumps({'version': VERSION, 'stage': stage,
                  'levels': [level_to_obj(data[n * LEVEL:(n + 1) * LEVEL], n + 1) for n in range(LEVELS)],
                  'tail': data[LEVELS * LEVEL:].hex()})


if __name__ == '__main__':
    if sys.argv[1:2] != ['--check'] or len(sys.argv) < 3: raise SystemExit(__doc__.split('\n\n')[-1])
    bad = [p for p in sys.argv[2:] if dumps(load(p)) != open(p, encoding='utf-8').read()]
    print('level files: written as levels.py writes them' if not bad else f'different from levels.py: {bad}')
    sys.exit(1 if bad else 0)
