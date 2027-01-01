# Levels: the level bot and its report

v2, René 2026-12-29 (TODO.md "Levels": many levels are barely playable, a rework is needed). Every level of the
stages is played by a program-steered player, as a new game at that level on EASY, MID and HARD, to see which levels
are hard and which cannot be cleared in reasonable time. The report is the base for the decision per level (keep, fix in
`custom/stages/`, replace).

## Design rules for the stages (René 2026-12-30 .. 2027-01-01)
Every new or reworked level follows these; the level report checks what it can (times, control, walled-in bricks).
- **Difficulty rises** from stage to stage (A..E) and from level to level within a stage.
- **Play time rises** along the levels (the normal player's median, `summary.csv`); the first level under 1 minute.
- **New elements step by step**: grey stones not before level 5, brown ones from level 8; the enemies likewise, a new
  one only in a level where nothing else is new.
- **The player keeps control**: no level where the ball spends long stretches out of the paddle's reach (the report's
  "out of control"; A22: 60 % of René's game in stretches of over 10 s without a paddle hit).
- **Easy levels** (the first stage): no level with a single opening, no low-hanging bricks (A7 the bad example); the
  limit is A2, its lowest bricks in row 10 of 16.
- **Mazes and tunnels** that only luck gets through: only in the higher stages and levels.
- **Out of every stage**: A22 and A30 (more or less random, the player has little influence), C10 (a maze: two
  bricks behind a one-cell entrance, out of control for minutes).
- **Tuned for MID** (NORMAL); EASY and HARD follow from the difficulty settings.

The start stage (Stage F, `art/stages/stage_start.json`, 16 levels; later the new Stage A) teaches the play and
keeps the player in the game:
- **Bonuses**: level 1 none, then one bonus brick per level, one new kind per level in this order: auto 2, enlarge 3,
  laser 6, magnet 7, row clear 9, one more ball 10, extra life 12, door 13, two more balls 14; the levels between
  repeat a known one. Combinations of bonuses only in the higher stages. The laser shortens a level a lot (36 bricks:
  60 s -> 47 s): its levels need more bricks.
- **Grey stones** new in level 5, **brown** in 8.
- **Enemies** (the level's own cast per difficulty, `docs/ENEMIES_V2.md` 7.1; the first one after 20 s, `"first"`):
  NORMAL none 1..3, bat (eight) 4..10, + bat (zigzag) 11..14, + swirl 15..16; HARD bat 1..3, + boulder (guard)
  4..10, + bat (zigzag) and hawk 11..14, + beetle 15..16; EASY the difficulty's cast.

Level sources (checked 2026-12-29): the three Crack ADFs (FS-UAE `Crack.adf`, `Crack2.adf`, the old repo's) have the
same stages (they differ only in the hall-of-fame blocks 185-187): A..E real, F..O one template (= A in 31 of 32
levels). Material for new levels: the 1995 folder's F (8 levels of its own) and G (32 of its own, never shipped), and
`_backup/disk12/STAGEA..E, G, Z` (early development disk): drafts of the ADF's D (STAGEA, B, Z) and C (STAGEC, D, E,
G), some levels the same or 1-5 cells apart, many 20-90 of 176, a few with no match (dropped designs).

## Running it
`make level-report` (about 7 s) builds `port/core/test/levelbot.c` (`port/scripts/ctool.sh levelbot`) and runs
`port/tools/levels/level_report.py`, which writes `build/work/levels/` (not in git, made again from the same seeds:
the same results):

| File | Content |
|---|---|
| `report.txt` | the players' parameters; ratings per stage and difficulty; the stuck, the out-of-control, the walled-in, the slowest and the hardest levels |
| `summary.csv` | one line per stage, level and difficulty: rating, the normal player's clears, median time, lives lost, the skilled and the perfect player's clears / time, door exits, game overs, time caps, the longest stretch without a brick change, the share of aimed bounces that hit their brick, control (`nohit_s`, `nohit_share`, `no_control`) |
| `levels.csv` | one line per run (the bot's columns, see `levelbot.c`) |
| `sheet_<S>.png` | per stage its grids (32; Stage F 16) (bricks no ball can reach crossed out in red) with one line per difficulty: rating colour, `!` = out of control, the normal player's cleared / runs, median time, lives lost per run, S = the skilled player's and P = the perfect player's median time |

Options: `STAGES=ABCDEF` (F = the start stage, 16 levels), `SEEDS=10` (runs per human player, level and difficulty), `HUMAN="react=12,lapse=0.015,..."`
(the skilled player's parameters, below; the fitted ones: `HUMAN="$(cat build/work/play/human.txt)"`), `NORMAL_K=1.15`
(the normal player against the skilled one). The bot alone: `build/work/ctools/levelbot --stages A --levels 15 --diffs 1`
(`--bots hnp`: human, normal, perfect).

## The players
Each run: a new game at the level (`CgOptions.level`), the start lives of the difficulty (EASY 5, MID / HARD 3), no
continue. It ends when the level is cleared, the player leaves through the gate (bonus 15, "door"), at the game over or
after 10 minutes of play (the cap). The bot uses only a mouse player's inputs (`cg_pointer`, `cg_button`) and reads
only what a player sees (the balls, the bricks, the falling bonuses); the core is unchanged.

Three players (2026-12-30): **skilled** = the human player of `levelbot.c` with `--human` (the model fitted to René's
play, below; René: a medium to hard player), **normal** = made from it by `level_report.py`: reaction, its spread and
the errors of place and sweep `NORMAL_K` (1.15) times the skilled one's; the levels are **rated by the normal player**
(the design goals speak of a normal player), **perfect** = the lower bound.

| | human (levelbot default; fitted 2026-12-30) | perfect |
|---|---|---|
| sees the balls | 12 frames (240 ms) late: plans from where they were (fitted: 6) | as they are |
| starts a move | at once, or a little later when there is time: an extra wait per turn, exponential, mean 4 frames (fitted: 18); never when it would be late | at once |
| hand | at most 8 px per frame, 1.5 px per frame² (fitted: 9.6, 2.7) | 12 px, 4 px per frame² |
| paddle place under the ball | error 3 px (sd), 4 px more per side wall on the way, until 20 frames before its sweep; then it shrinks to a near error of 3 px (late correction); lapse in 1.5 % of the approaches (20 px) (fitted: 8.5 px, 0.1 %) | exact |
| tremor | 0.6 px every frame | none |
| aims | 70 % of the bounces, sweep error 0.5 px per frame (fitted: 53 %, 2.2) | every bounce |
| launch | after 0.5..2 s (fitted: 0.5..6 s) | after 0.1..1.2 s |
| runs per level and difficulty | 10 (each human player) | 3 |

- **Aiming.** The v2 paddle mirrors the ball and bends it by the hand's speed over the last 4 frames (2 angle steps,
  5°, per px/frame; `check_pad`, `docs/BALL_MODEL.md`). Before each bounce the bot traces, for each sweep it can make
  (human ±3 px per frame, perfect ±4), the ball's way up (side and top walls mirrored, an indestructible brick turns
  it, at most twice) to the first breakable brick; it scores the brick (grey: less, the more hits it needs; bonus:
  more; with 8 bricks or fewer left any hit counts 3) and sweeps through the hit at that speed. The human picks among
  the sweeps within 15 % of the best (a small sweep slightly preferred), the perfect player the best.
- **Bonuses.** It goes for a falling bonus when the hand gets there in its catch window and back before a ball can
  return (the human for 85 % of them). Laser: a shot every 15 frames. It ignores the enemies and does not hold the
  button for the magnet.
- **Gate.** Open, it goes through when no ball can be back before the hand is there (a player takes the way out);
  "door" in the results, counted as cleared.

## Rating (per level and difficulty, from the normal player's runs)
- **stuck**: no run of any player cleared it within the cap (cannot be cleared in reasonable time);
- **red**: the normal player cleared under 60 % of its runs, or needs more than 6 minutes (median), or **loses
  control**: the median of the runs' longest stretch without a paddle hit is over 20 s, or over 15 % of the play is in
  stretches over 10 s (the ball out of the player's hands, trapped above; the ball waiting on the paddle ends a
  stretch);
- **yellow**: the normal player failed a run, needs more than 3 minutes, or loses 1 life or more per run;
- **green**: the rest.

Control (2026-12-30): René called A22 "unplayable" although he cleared it (8.6 min): 60 % of his game was in stretches
without a paddle hit (82 s, 73 s, 60 s ...), his other levels at most 7 s and 0 %. A bot does not get bored, so time and
lives alone rated A22 clearable; the control figure catches it (and A18, A30, B30 ...).

Static check (no play): a breakable brick that is not connected to the open field below the bricks through cells
without an indestructible brick (side by side, not diagonally) can never be hit: "walled in".

**Calibration:** fitted 2026-12-30 to René's first 6 games (A1, A2, A5, A7, A11, A22 on MID, 21 minutes), passed with
`HUMAN=` (no rebuild); they go into `levelbot.c` as the defaults once they hold. Too few lost balls (4) and falling
bonuses (7) to fit `late` and `bonus` yet (from 20 each), and `NORMAL_K` is a choice: 1.0 rates Stage A MID 19 green /
10 yellow / 3 red, 1.15 9 / 17 / 6, 1.3 2 / 14 / 16.

## The player model: recording your play
```
make desktop-run START=game STAGE=B LEVEL=7 DIFF=normal REC=1   # play; each run of the app = one recording (session)
make fit-player                                                  # all recordings -> build/work/play/report.txt
make desktop-run REPLAY=build/work/play/<file>.rec               # watch a recording (saves nothing)
```
`STAGE` / `LEVEL` / `DIFF` work without `REC` too (`START=game`: straight into the level).

- **Recording** (`--record DIR`, `port/host/play_rec.h`): only the input, in the order the app gives it to the flow,
  between the 20 ms steps (mouse, buttons, keys incl. the cheat keys, the window's size), plus the start (options,
  seed, the menu's settings, the stored hall of fame). About 30 KB per minute. The header line holds the build, the local
  date and time and the start level; every 5 s a check (wall clock, a hash of the game's state); the end time when the
  app ends. File: `build/work/play/<date>_<time>_<stage><level>_<difficulty>.rec`, not in git.
- **Replay** (`port/core/test/replay.c`, `ctool.sh replay`): the flow is deterministic, so the same start and the same
  input give the same game: every ball, bonus and event comes back from the replay, none is stored. A recording
  replays only in the build that made it, so `fit_player.py` replays each one with that build: the header's `build`
  names its commit (`version.sh`: `…+20.g4b1a3f0`), and for an older commit `replay.c` is built from it in a git
  worktree `build/work/replay/<commit>` (once, ~15 s; kept for the next run, `make clean` removes it). The checks still
  find one that goes another way (a build with uncommitted changes, `.dirty`, or `+custom`): `fit_player.py` then uses
  it up to the last check that was the same. The values measured from it stay in `<recording>.events.json`.
  `replay --selftest FILE` records a scripted player and replays it (all checks the same = the format holds).
- **Measured** (`port/tools/levels/fit_player.py`, from the replay's frame CSV, `frame_csv.h`): reaction time, hand
  speed and acceleration, where the ball meets the paddle, the sweep at a hit (aimed hits), lost balls and lapses, the
  launch wait, falling bonuses (caught, gone for), enemy hits (the deflected ball reached or not); per level played:
  play time, lives lost, the result, control (the longest stretch without a paddle hit, the share of play in stretches
  over 10 s). Also by time of day and by time into the session.
- **Fit:** the bot's human player plays the levels René played (`levelbot --trace`, the same frame CSV, measured by the
  same code), and its parameters are corrected until its figures match: react on the reaction's median, tail on its
  spread (75 % less the median), vmax / acc on the hand, off on the offset spread, sweep / aim on the sweeps, lapse on
  the lapses, late on the lost balls that are no lapse (only from 20 lost balls), bonus on the bonuses gone for (only
  from 20 falling bonuses); the launch wait taken directly; 3 rounds (`--rounds`, `--seeds`). `report.txt` shows René, the fitted bot and the default bot side by
  side, then each level René played against the fitted bot (cleared, minutes, lives, control). `human.txt`: the `HUMAN=` line
  for `make level-report`.

## Results (2026-12-29, the stages A..E as converted, default parameters)
The first run: one human player with the default parameters, no control figure. With the fitted player (2026-12-30,
rated by the normal player, `NORMAL_K` 1.15) Stage A MID is 9 green, 17 yellow, 6 red; out of control: A18, A22, A30
(and B30, more in `report.txt`); stuck: B32 (MID, HARD), C19 (HARD).
480 cases (5 stages x 32 levels x 3 difficulties): 343 green, 99 yellow, 33 red, 5 stuck.

| Stage | green E / M / H | yellow | red | stuck |
|---|---|---|---|---|
| A | 28 / 24 / 26 | 4 / 6 / 4 | 0 / 2 / 2 | 0 / 0 / 0 |
| B | 25 / 23 / 19 | 5 / 5 / 11 | 1 / 4 / 1 | 1 / 0 / 1 |
| C | 23 / 23 / 23 | 8 / 6 / 8 | 1 / 2 / 0 | 0 / 1 / 1 |
| D | 23 / 18 / 19 | 8 / 11 / 9 | 1 / 2 / 4 | 0 / 1 / 0 |
| E | 25 / 23 / 21 | 4 / 5 / 5 | 3 / 4 / 6 | 0 / 0 / 0 |

Levels red or stuck on at least one difficulty (rating, human cleared / runs, median time to clear):

| Level | EASY | MID | HARD |
|---|---|---|---|
| A22 | yellow 8/10 5:45 | **red** 1/10 1:58 | **red** 3/10 3:13 |
| A30 | yellow 9/10 3:32 | **red** 5/10 8:08 | **red** 7/10 8:03 |
| B9 | **red** 5/10 6:58 | **red** 9/10 6:20 | **red** 8/10 6:37 |
| B29 | yellow 10/10 5:42 | **red** 6/10 6:46 | yellow 9/10 5:45 |
| B30 | green 10/10 2:28 | **red** 1/10 5:10 | yellow 8/10 1:21 |
| B32 | **stuck** 0/10 | **red** 0/10 | **stuck** 0/10 |
| C14 | yellow 9/10 3:04 | **red** 9/10 6:00 | yellow 7/10 0:54 |
| C19 | **red** 1/10 7:59 | **stuck** 0/10 | **stuck** 0/10 |
| C30 | yellow 9/10 5:46 | **red** 5/10 6:15 | yellow 6/10 4:43 |
| D12 | yellow 10/10 4:25 | yellow 9/10 5:38 | **red** 5/10 2:08 |
| D22 | green 10/10 1:18 | yellow 10/10 4:07 | **red** 3/10 0:58 |
| D26 | yellow 10/10 3:00 | **red** 5/10 3:16 | **red** 0/10 |
| D29 | yellow 6/10 3:26 | **red** 4/10 3:59 | yellow 7/10 3:40 |
| D32 | **red** 5/10 3:55 | **stuck** 0/10 | **red** 1/10 5:56 |
| E14 | **red** 6/10 6:57 | **red** 5/10 8:52 | **red** 6/10 6:06 |
| E25 | **red** 5/10 9:26 | **red** 0/10 | **red** 0/10 |
| E29 | green 10/10 1:44 | **red** 7/10 6:59 | **red** 3/10 1:58 |
| E30 | **red** 9/10 7:15 | yellow 6/10 5:36 | **red** 3/10 6:21 |
| E31 | yellow 9/10 4:04 | **red** 7/10 6:08 | **red** 5/10 4:41 |
| E32 | yellow 10/10 3:02 | yellow 10/10 3:02 | **red** 4/10 3:54 |

Findings:
- **A15**: 9 coloured bricks completely walled in by indestructible ones; the only brick reachable from outside is
  the gate bonus B15: the level is left through the gate (all runs: "door"). The only level with walled-in bricks.
- **Bricks behind narrow openings** (indestructible bricks with gaps of one cell): the players clear the open part
  fast, then hit next to nothing for minutes (the longest stretch without a brick change up to 8 minutes); the core's
  loop breaker turns the ball up to ~200 times a run.
  - mazes: B32 (the inner bricks behind a diamond with narrow gaps), C19 (one long corridor), E24 (a zigzag; the gate
    bonus lies in the bottom row: whoever hits it early leaves in seconds, else the zigzag takes longer than the cap),
    A22, A30;
  - chambers or pockets with a one-cell entrance: E25 (chambers joined through the middle column), E14 (pockets open to
    the middle), D32 (nine 8-hit grey bricks in a pocket reached only through a shaft at the right edge).
- **HARD** costs lives mostly in the levels where the ball comes back fast from low bricks (E29, E30, D22, D26):
  game overs rather than time caps.

Limits: the player model is fitted to one player's 6 games; enemies ignored (on HARD they turn the ball, the bot
reacts to it only through the delayed view); no magnet use; the rating thresholds (3 / 6 minutes) are a choice.
