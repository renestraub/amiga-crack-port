# Handoff (2026-12-23: PRs #15-#20 merged: clock ducking, brown brick shine, build / tools, menu buttons, game keys,
  name entry)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`, PRs #1-#20), `docs/GAMEPLAY_IMPROVEMENTS.md`, the
done log in `TODO.md` (top folder, git-ignored). Older long forms of this file: `git show 747de73:HANDOFF.md`,
`git show 0d29925:HANDOFF.md` (#1-#14).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `3224189` (#20), no open PRs. New work:
  `feature/<name>` from `v2`, one PR each, base `v2` (no stacked PRs).
- **Merged today:**
  - #15 clock: effects duck 96..48/256 from the first tick, held through the boom, fade back in 23 frames
    (`duck`, `duck_hold`, `WARN_DUCK0/WARN_DUCK/DUCK_IN` in `cg_game.c`; gain 128 avoided: the Amiga reads it as full).
  - #16 brown (type 8) bricks shine once at each game / level start (`create_flash` where play begins).
  - #17 CI: macOS job runs `make converted` and fails if `converted/` changes; vbench / vplay
    `DENISE_FRAME_SKIPPING 0` (a new picture every frame in warp); docs (pixel compare = `main` only).
  - #18 menu: carved previous / next buttons for STAGE + DIFFICULTY (`cg_menu_button_x/_at`, `make_menu.py carve`,
    Amiga `draw_arrows`, iOS `crack_menu_button`); labels without colons x 65, values x 183; kerning FF -1, SY +1,
    AS +1; menu Space = Enter, H = hall of fame, Esc does nothing; intro 2: Esc / Space / Enter skip.
  - #19 game keys: Esc pauses and asks, Esc again quits (ignored in fade-in / explosion / level change; demo quits at
    once); Space = the mouse button (Amiga `key_button`: Space / Return / Enter held); P = pause; cheat second-paddle
    key P -> O; iOS pause sends P. Pause + continue prompt are a box (`cg_box_kind/_text/_line_x/_y`, x 64..184,
    y 112..175, half-brite inside, white rounded frame, 4 lines incl. ANY OTHER KEY / TO CONTINUE); any key but Esc
    (and the button) only resumes / continues (`cg_box_key`; fix: the button no longer ends the auto bonus).
  - #20 name entry: only characters `font.bin` can show (space, `-`, `.`, 0-9, A-Z; `name_glyph` in
    `cg_hiscore.c`, no `?` / `=` in `name_char` and the Amiga `CODES`); the empty name and Backspace are spaces (was
    `........` / `,`); `GAMEPLAY_IMPROVEMENTS.md` item 67. `GetKey` debounce: not ported (decision in `TODO.md`).
- **Last checks** (2026-12-23, on #20's content): `make clean && make build && make test && make check-assets &&
  make converted` pass (79366 + 39 checks), `converted/` clean.

## Key technical findings (verified, do not re-investigate)
- **Pre-PR checks now include** `make converted` + `git status converted/` clean (CLAUDE.md). The macOS CI job runs
  only for tags, workflow / tool-script changes and by hand; GitHub cancels it when no macOS runner is free ("not
  acquired by Runner", 15 min, no steps) - that is not a test failure. The `converted/` step has not run in CI yet.
- **original.sha256** includes the v2 menu (`menu.bin`, `menufont.bin`, `pic.bin`): menu art / kerning changes need
  `port/scripts/check_assets.sh --update-original`.
- **Menu slab** is x 58..274 (black at 57 / 275), wider than art/README's 60..271. Menu font slants 1 px per 2 rows.
- **Amiga text** (`draw_text`) is byte-aligned (x multiple of 8); drawing > ~15 characters in one frame overruns the
  budget: split over frames (see `box_update`). The game box overlaps brick rows 13..15: `box_remove` restores the
  picture and redraws those cells (`drawn_t = 0xff`) + `shade_all`.
- **Game palette:** only colour 1 ($FFF) is the same in every level; 0-7 / 16-30 per picture, 8-13 per line, 13 / 27 /
  28 menu gradient. A fixed yellow would need a copper change.
- **Original `FlashAll`:** `Flashcnt dc.w 1` + `not` alternates 1 / $FFFE, never 0, so it always runs; why René saw no
  level-start flash is unexplained. `smash` / `slow` are never set in `game.s`.
- **vbench colours** now see every frame: whole frame over 313 lines in 7 of 2157 frames (HARD, two balls; known 4th
  sub-step cost, TODO difficulties item). A red border without green (level change) is dropped.
- **vplay recipes:** menu at ~2100 with clicks 400,700,1000,1900; a click at 2300 starts the game (pointer starts on
  START), the game shows by ~3000; keys `f:key:<raw dec>` (Esc 69, Space 64, Return 68, P 25, D 34); crop: texture
  1824 wide = 4 px per lores pixel.
- **Headless:** `--pause F` shows the pause box; seed 7 `--script basic` reaches the continue prompt at frame 1427;
  `--screen menu --events "30:move:x:y"` for hover.
- Older findings (loading times, emulator tests, blitter clipping, vbcc rules, audio channels): `git show 0d29925:HANDOFF.md`.

## Not yet seen / confirmed by René
- Amiga: the continue-prompt box; the box's brick redraw on a level whose bricks reach y >= 112; intro 2 skip by key;
  brown-brick shine on a level with many (22 / 30: drawing time not benched, the bench skips level-start frames).
- iOS: menu button taps, on-screen Esc / pause buttons; Linux arm64 slowness; OS-free boot on a real Amiga.
- #20 name entry (no `?` / `=`, spaces) only tested by `make test`: not typed in an app or on the Amiga yet.

## Exact next step
1. Ask René which item is next. Open candidates (`TODO.md`, Game): remove the double paddle bonus 17 (`twoschl`; decide
   its replacement first), keyboard play (cursor / WASD paddle with acceleration in `cg_flow.c game_key` + core),
   laser items, remember menu settings; Amiga hall of fame save (raw MFM writer, `rawdisk.c`).
2. `git switch -c feature/<name> origin/v2`; show a proposal (preview picture for visual work) first, code after OK.
3. Before a PR: `make clean && make build && make test && make check-assets && make converted` (`converted/` clean);
   Amiga drawing changes: `make amiga-bench BASE=HEAD`.
