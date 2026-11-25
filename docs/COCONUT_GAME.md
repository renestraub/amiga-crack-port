# Coconut game - state (added 2026-11-15)

René asked on 2026-11-15 to "look for the coconut game now" (it was ignored before). Full analysis: `docs/coconut_game_analysis.md` (read it first).

**Done**
- Analysis of `CCNut` / `CCNInt` in `amiga/source/game.s` (Herby catches falling coconuts for 1583 frames; control, jump table `HupfTab2`, coconut physics, snake, timer/counter sprites, colour cycling, bonus count afterwards).
- Port `port/web/coconut/index.html` (+ `index.js`, `assets/`): generator `port/tools/web/make_coconut_web.py`, template `port/templates/coconut_template.html`; previews `port/tools/convert/ccn_preview.py` -> `converted/images/coconut/preview_*.png`. 320x256 canvas, `?seed=N`; keys arrows / Space; mouse = relative direction per frame, button = jump; click captures the pointer (pointer lock, Esc releases) so movement does not stop at the window edge (René's complaint); P pause, R restart (standalone only), Esc = quit when embedded. Sends `{coconut:'done'|'quit', nuts}` to the parent.
- Single-file demo `port/web/coconut/coconut_standalone.html` (assets inlined, opens from file://): `port/tools/web/make_coconut_standalone.py` (run after make_coconut_web.py).
- Flow: menu key **C** -> `{menu:'COCONUT'}` -> flow page `coconut/` -> result note -> menu (`port/web/index.html`, `port/templates/menu_template.html`; dev bar button too).
- Game: every 3rd level change with the coconut flag on (`LGameCnt`; test `game_demo.html?lgame=2`) -> overlay iframe with the coconut page -> `ccnbonus` phase "ADDING BONUS TO YOUR SCORE" (NutCounter x 25 frames, Score +5 per frame, ScoreSound pitch rising: spe 400, -1 every 4th step, 30 frames pause) -> next level, picture unchanged (`applyLevelChange` / `startCoconut` / `stepCcnBonus` / `finishLevelChange` in `game_anim_template.html`). Verified headless; not yet compared with vAmiga.

**Facts to remember**
- Bob format: 5 colour planes + 1 mask plane per bob (Herby 112x57 x26 frames, snake 80x28 x7, coconut 32x16; image 34 = blank). Sprites: score digits x=211/223, timer strip x=11/23, y=8.
- Score after the game: NutCounter x 25 steps, +5 per step (1250 displayed per coconut), AddLives checked; trigger = every 3rd level change when the menu coconut flag is on. No sound in the shipped source (playback commented out); snake has no collision.
- Bonus screen text positions come from the hiscore copper list (plane pointer Page1+8, 48 bytes per row): text at byte 15 / row 73 -> x=56, score at byte 25 / row 98 -> x=136.

**Next steps**: René to verify feel/timing against vAmiga; flow entry works from the menu flag; remaining: nothing known.
Rust port (desktop, iOS): `port/rust/crack-core/src/coconut.rs`, done 2026-11-24, see `RUST_PORT.md` and `TODO.md`.
