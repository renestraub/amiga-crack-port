# Handoff (2026-12-13: hall of fame rework merged, #18; token hygiene staged)

Per-PR detail of v2 (#1–#18): the PR descriptions, `docs/GAMEPLAY_IMPROVEMENTS.md` (item numbers, Done section),
the done log in `docs/TODO.md` (#18 in full there), and the long form of this file up to #17 in git
(`git show 7ea2b9f:HANDOFF.md`).

## Current status
- **`main`** = faithful version, released `v1.0.0` (fixes only). **`v2`** at `e24fc0d` (below); last feature `7ea2b9f` "v2: hall of fame scrolls
  through the list when idle, wipes in and out like the menu (item 13) (#18)", pushed. PRs #1–#18 merged (squash).
  Only branches `main`, `v2`; new work on `feature/<name>` from `v2`, PR back (squash).
- All platforms on the one C core; `make build`, `make test` (135 + 35 checks), `make check-assets` pass (after #18).
- `e24fc0d` "Docs: token and context hygiene for Claude sessions" (on `v2`, pushed): `CLAUDE.md` section
  "Token & Context Hygiene", `/handoff` and `/resume` (`.claude/commands/`). This handoff (`HANDOFF.md`,
  `docs/TODO.md`) is uncommitted.
- `docs/GAMEPLAY_IMPROVEMENTS.md`: Priority / High / Medium / Low / Done; items 1–56, numbers fixed, new items → Low.
- Done on v2 (short): ball shadow bob (#1), power tower fade (#2), `make amiga-bench` (#3), menu 320×200 (#4),
  coconut game removed (#6), game screen polish + v2 artwork (#8), new ball model (#9, `docs/BALL_MODEL.md`), make
  target scheme (#11), menu rework with run-time font (#12), intro 2 black (#13), sticky paddle bend (#14), 5°
  minimum angle (#15), smooth display on host apps (#16), armed magnet pulse + iOS magnet zone / left-handed (#17),
  hall of fame idle scroll + wipes + music hand-over + new sky / water (#18).

## Key technical findings (verified, do not re-investigate)
- **Amiga bench** (`make amiga-bench`, 2026-12-11, after #9; not re-run since: #14/#15 logic only, #18 draws only
  in menu / hall of fame):

  | drawing, raster lines (limit 112) | median | 95 % | 99 % | max | over 112 |
  |---|---|---|---|---|---|
  | one ball | 41.1 | 43.8 | 59.7 | 63.8 | 0 % |
  | two balls | 58.9 | 70.3 | 87.7 | 127.3 | 0.04 % |

  Frames over 112 = row-clear brick (type 14) redrawing up to 11 bricks with two balls (item 39 or a brick-redraw
  budget); once 322 of 313 lines in total.
- **Amiga memory:** code + data `$12000..$21C56` (9.0 KB free below `$24000`); BSS `$78000..$7B580` (2.4 KB free
  below `$7BF00`). Menu: block `$40000..$4DB54`, copper `$4E000`, empty-picture copy `$4E800..$5B000`, opening
  screen `MEM_M_SHOW` `$5B000..$64C40`. Hall of fame: screen `$5EC00`, text page `$6D800`, copper `$76B00` (1300
  words, 335 colour events). Game: 124 KB free at `$4D360..$6C400`. Map: `port/amiga/game/memmap.h`,
  `check_memmap.py`.
- **#18 music hand-over:** song B runs on between menu and hall of fame; on the Amiga an exec VBL server
  (`music_irq.s music_vbl_on`) ticks it while the OS loads; `hw.c` leaves audio DMA / interrupts alone.
- **#17 magnet:** iOS paddle finger never holds the button (old docs were wrong) → "Arm Magnet" zone; Amiga pulse =
  4 copper words per frame in `update_copper` (`magnet_values`), no drawing cost.
- **#14:** the original's left-move branch tests `dy` instead of `dx` → moving left always steepened the ball.
- **Dead ends / artefacts:** `vbench` snapshots show row-by-row wipes in ~17-frame jumps (snapshot artefact, not the
  game). `CRACK_TEST_BONUS` once did not reach the headless tool (set `g.hold` directly). `ctool.sh` may not
  rebuild after `git stash` round trips (touch the source). `port/amiga/test/profile_game.py` no longer links
  (helper name collisions since 2026-12-05).
- **Other watchouts:** sprites (enemy, shot, falling bonus) draw in front of ball bobs; falling bonus has no shadow;
  on the Amiga one ball's shadow can darken the other; bonus 15 (door) has no cue (item 46); `gfx.bin` section 8
  and `lcnt` / `cur_d0` are unused leftovers; desktop: one double-wait present every 5–8 s (item 52).
- **Tools:** `vbench` runs any ADF with snapshots (`VBENCH_CLICK=400,1800 .buildtools/vamiga-*/build/vbench
  Kickstarts/kick13.rom build/amiga/crack.adf 3200 <out> 2400,3190` → menu). vAmiga keeps disk writes in its own
  copy; RetroShell reads `-1` as a flag (write `$-1`); vAmiga core is GPL v3, test tool only.

## Not yet seen / confirmed by René
- #16 on web and iOS; the 5° aim jump (#15); magnet pulse in vAmiga (C, M, hold button); #18 on the Amiga
  (openings, wipes, sky / water; only checked in headless vAmiga) and its music across loads by ear (also
  `FASTDISK=0`); iOS tap-to-close on a device; #17 on the iPhone (`make ios-run DEVICE=1 START="game --magnet"`:
  thumb over the power tower, left-handed pad speed, pause / close over the score panel).

## Exact next step
1. René: commit this handoff ("Docs: condensed handoff after #18") and push it when wanted.
2. René picks the next v2 item (Priority section is empty). Open in `docs/TODO.md`: side-wall nudge (probably gone
   with #15 — check in play, then close), remove the laser bonus, DIFFICULTY has no effect yet, menu settings not
   saved, web sound hint; demo Auto paddle with the sticky bend; aim pointer colour.
3. Candidates: High 5 (remove enemies), 7 + 37 (bonus pictures), 22 (power tower warning), **39 (row clear
   animation + sound — also removes the two-ball drawing spike; start in `port/core/cg_game.c` row-clear brick
   type 14 handling and `port/amiga/game/game.c` brick redraw)**, 46 (door cue). Medium: 1, 3, 6, 9, 11, 32, 38.
   Low: 19, 20, 23–30, 51–56.
- Any Amiga drawing change: `make amiga-bench BASE=HEAD` before committing, headless renders via `ctool.sh`, vAmiga.
- Later drawing optimisation (when more bobs come): interleaved bitplanes (1 blit per object) + double buffering;
  each bob ≈ 18 lines.
