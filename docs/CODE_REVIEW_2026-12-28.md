# Code review 2026-12-28: checks of `docs/CODE_REVIEW_GUIDE.md`, all platforms

State reviewed: `feature/code-review` at `605cfdd` (= `v2` `17e4e81` + the fixes of the review of 2026-12-26). Report
only: nothing in the code was changed for it. Findings already listed in `CODE_REVIEW_2026-12-26.md` (done or left out
there: M4, L11 pip hashes, L14, L16) are not repeated. IDs go on from that report (L17, ...).

## Status (2026-12-29)

Fixed on `feature/code-review`, René's OK 2026-12-29:

| ID | Done |
|---|---|
| L17 | `cop_begin(list, n)` before each copper list (black, game, hall of fame, intro 2, menu and pages via `menu_cop_head`); `cmove` and the new `cop_wait` (every WAIT written by hand before) halt with `$F0F` before a word past the array; `COP_END` checks before its write |
| L18 | the guard is in `disk_write` (`hw.c`), not in `rd_write`: only `HL_TRACK1` / `HL_TRACK2`, any other track `RD_E_BUSY` before the drive is touched. `rd_write` stays generic: the load test writes tracks 20, 150 and 151 of its own disk |
| L19 | `picture()` (`cg_info_render.c`) and `draw_pic()` (`info.c`) skip a pixel value above the picture's colour count; `cg_info_pic` refuses a picture taller than `CG_MENU_H`. The four pages (headless, ABOUT + HOW TO PLAY 1..3) render identically before and after |
| L22 | `music_on`, `music_auto_on` `volatile` |
| L23 | `build.yml`: `DeveloperIDG2CA.cer` checked by SHA-256 (`f16cd3c5...`, the same as the G2 certificate in macOS's keychain; valid to 2031-09-17). Tested only by the next manual signing run |
| L24 | desktop: a failed `SDL_CreateTexture` printed once (`SDL_GetError`), no update of a NULL texture |
| L21 | `foe_toward`: `cg_divu16` (`cg_game.c`), on the Amiga one `divu.w` in place (a vbcc inline-assembly function, `__VBCC__` + `__M68000`), elsewhere C's division; magnitudes divided, the sign put back (rounded towards zero as before); `d` above 65535 (damaged data only) divides as C; `cg_enemy_ok` refuses a type faster than 255/16 px per frame (`FOE_SPEED_MAX`; the types 12..24). Measured with `emu_compare.py --steps` on the test level `enemy_bench` (`CRACK_TEST_LEVEL`, assets rebuilt first: `emu_compare.py` reads `build/assets` as they are), median `cg_step` new / old: 26,794 / 27,182 (seed 3), 27,066 / 27,354 (7), 26,632 / 27,082 (11): ~300..450 cycles (about 1 raster line) less per frame, 95 % and 99 % alike; 68000 and host identical in all runs, game and demo too. Tried first: a 6-step shift-and-subtract loop, ~600 cycles **slower** (variable shifts; `runtime.s __divs` already takes one `divu.w` when the divisor and quotient fit 16 bits, about 270 cycles of call and checks around it). `make amiga-bench ENEMY=1 BASE=...` is no measure for a logic change: on the Amiga the game starts from the timing, so another build plays another game. The other 19 `__divs` calls (once per event or screen) stay |
| L20 | `port/core/cg_data.c` (new): each count-led format checked once against its section's length: counts × record sizes, inner offsets, texts ending in a 0, image numbers below the images there are, event registers below 32, the colour cycle's indices, the pages' button places (carve and triangle are not clipped). Hosts: `cg_flow_init` (`data_ok`: `gfx_ok`, `intro2_ok`, `hiscore_ok`, `menu_ok` with the fixed sizes the renderers read; the fonts with their real length). Amiga: after each block load (`menu_data_ok`, `i2_data_ok`, `hi_data_ok`, `game_data_ok`; `hw.c` `block_len`, `block_sizes_ok`, `boxes_ok` for the bobs' box tables, `data_check` → the error screen as a block of another layout); the game block's own formats (events: at most the 80 slots of `ev_val`, which had no bound; cycle; explosion table; samples) and `cg_enemy_ok`, now built on the Amiga too. The Amiga's `menu_text` skips a glyph outside x 0..287 (real texts: 67..263). Code + data +4.5 KB (14,028 bytes left on the disk). `flow_test` `data_contents_checked`: every count-led section cut (16 lengths each) and 20 single wrong values refused |
| L27 (tools) | `make lint` (`port/scripts/lint.sh`): A5 (clang --analyze with SDL's flags, Cppcheck) and A14 (ShellCheck, pyflakes) into `build/work/lint/`, exit 1 on any report; the tools pinned in `.buildtools/` by `port/scripts/lint_tools.sh` (ShellCheck 0.12.0 release binary, sha256 = GitHub's digests; Cppcheck 2.23.0 built from its source archive with the pinned CMake; pyflakes 4.1.0 into the venv), run by `make setup` outside CI. Not in CI. First run: see "make lint, first run" below |
| L25, L26 | comments: `hilist.h` (scores 0..2^31-1), `memmap.h` (stack 1,022 bytes) |
| L27 | unused `p` (`hiscore_run`) and `c` (`scan`) removed, brackets at `rawdisk.c:312`, `getenv` once (`desktop/main.c`), the shadowed names renamed (`cg_render.c`: `ca`, the box block uses `compose`'s `i` / `x`; `cg_intro2_render.c`: `vk`). Left: `atoi` in the test tools, `eval` in `faulttest.py`, a vbcc `-dontwarn` list |

Checked for L20: `make test` (incl. sanitizers; also `ORIGINAL=1`: the data accepted, its 3 failures are the v2 walker
tests, which its data cannot pass), `make amiga-build`, `make amiga-bench BASE=HEAD` identical, `make amiga-faulttest`
passed, the normal disk 40,000 frames idle in vbench (intro 2, menu, demo, hall of fame shown: every block accepted).
Not run on the Amiga: a damaged block (the checks are the hosts' functions, tested in `flow_test`).

Checked for L23..L27: `make build` (no warnings), `make test`, headless pictures identical before / after (game, pause
box, demo, intro 2: 13 pictures; the four info pages for L19), vbcc output of `rawdisk.c` identical, `make amiga-bench
BASE=HEAD` identical, `make amiga-faulttest` passed.

Checked: `make amiga-build`, `make test`, `make amiga-faulttest` (all passed, incl. the saves), `make amiga-bench
BASE=HEAD` identical, the normal disk 15,000 frames idle (intro 2, menu, demo: no halt; stack 996 bytes). The ABOUT / HOW TO
PLAY pages checked by René in vAmiga (2026-12-29): ok.

### make lint, first run (2026-12-29): 48 reports, sorted

clang --analyze: none. Real, small (fixed 2026-12-29, René's OK; `make lint` now 42 reports):
- `setup.sh:64` (`xcrun simctl list runtimes | grep -q '^iOS'`), `check_tools.sh:39, 54` (ffmpeg encoders, Xcode
  simulator runtimes): `grep -q` under `pipefail` ends the pipe early; the writer's SIGPIPE can fail the pipe, so
  setup could download a runtime that is there, check_tools report a tool missing (SC2337). Fixed: here-strings
  (`grep -q ... <<<"$(cmd)"`), in check_tools the runtime line kept in a variable.
- `tools/convert/ccn_preview.py:11`: `pal = [...c...] if False else None`: a dead line with an undefined name. Deleted.
- `cg_game.c:1748` (`(x0 - FIELD_L) >> 4` with x0 left of the field: a right shift of a negative number is
  implementation-defined; every compiler here shifts arithmetically, the result is only compared). Note, no change.
Nits: unused imports / variables (pyflakes: `make_game.py` `re`, `math`; `make_coconut.py`, `make_hiscore.py` `re`;
`make_menu.py` `heads`, `blob`; `adf_extract.py` `rahmen_pal`; `make_gamedata.py` `subprocess`); unchecked `malloc`
/ `fopen` in the test tools `headless.c`, `emu_trace.c` (11 reports); `cbuild.sh` has no shebang (sourced: a
`# shellcheck shell=bash` line); unquoted words in `desktop.sh`, `ctool.sh`, `cbuild.sh` (lists meant to split).
False positives (to suppress inline once accepted): `hw.c:154, 250, 268` (the vector table at address 0 is meant),
`hw.c:566` (the loop stops at the string's end), `cg_game.c:325` (returns before the index reaches 8),
`cg_info_render.c:68` (the arrays are filled by the call in the argument list before `points` reads them),
`release.sh:29` (`version= dry=` sets both empty), `web.sh:89` (globs meant to expand, already annotated),
`ios_device.sh:43` (single quotes on purpose), `ctool.sh` / `desktop.sh` SC1091 (sourced file not followed).

## Summary

No High or Medium finding. All automated checks that could run pass. The core has no floating point, no C library,
no allocation and no unsafe string function. The vbcc output calls no soft-float helpers. The Amiga stack uses 40 % at
most. The frame bench is unchanged against `origin/v2`.

The findings are about defences that are still missing, not about faults seen in a run:
- Three checks come too late or not at all. The copper lists are checked for overflow only after they are written
  (L17). The disk write takes any track (L18). A picture's colour index is not checked (L19).
- Section contents are read without their length (L20).
- The rule "no runtime 32-bit division on the Amiga" is not kept in 21 places, two of them every frame (L21).
- Two flags that the music interrupt reads are not `volatile` (L22).
- Smaller items: L23..L27.

## A. Automated checks

| # | Check | Result |
|---|---|---|
| A1 | `make clean && make build` | pass: no warning in our sources (one Xcode note about AppIntents metadata, not ours) |
| A2 | `make test` (incl. ASan + UBSan) | pass: 83,815 + 980 checks, sanitizers clean, `disksave_test` passed |
| A3 | `make check-assets`, `make converted`, `git status converted/` | pass, clean |
| A4 | strict clang warnings on `port/core/*.c`, `port/host/*.c` (the guide's set plus `-Wcomma -Wunreachable-code`) | 30 warnings: 20 `-Wimplicit-int-conversion` in `cg_game.c` (s32 → s16; each value is clamped or bounded where it is set, checked by reading: no loss), 3 `-Wsign-conversion` (`cg_flow.c:349`, `cg_music.c:370, 373`: offsets from data that is already checked), 4 `-Wshadow` (`cg_intro2_render.c:112`, `cg_render.c:533, 646`: harmless, nit), 3 `-Wframe-larger-than` (see A11). No `-Wimplicit-fallthrough`, `-Wswitch-enum`, `-Wvla`, `-Wcast-qual`, `-Wcomma` |
| A5 | `clang --analyze` on the core, host, desktop, web, iOS bridge | 1 report, a false positive: `desktop/main.c:482` calls `getenv` twice (the analyser cannot know that the second call returns the same pointer). Nit: call it once. cppcheck is not installed: not run |
| A6 | vbcc with `-warn=-1` (the option is right; all warnings) | 11,253 lines. Most are expected: 2,075 × 166 (explicit narrowing casts), 1,104 × 307 / 301 × 306 (alignment and padding notes for 32-bit members; the 68000 needs only even addresses), 490 × 81 (hardware addresses cast to pointers), 106 × 167 (`RD16` casts, L14). Real ones, all nits: unused variables `p` in `hiscore_run` (`amiga/game/hiscore.c:265`) and `c` in `scan` (`amiga/game/rawdisk.c:203`); `&&` inside `\|\|` without brackets (`rawdisk.c:312`, correct as written) |
| A7 | no floating point on the Amiga | pass: no `float` / `double` in the files the Amiga compiles; no soft-float helper in `build/work/amiga/*.s`. Floating point only in host-only `cg_flow.c` / `cg_mixer.c`, NaN-safe (`to_int`) |
| A8 | no unsafe C functions | pass in product code. `atoi` / `atol` / `atof` only in test tools (`core/test/headless.c`, `emu_trace.c`, `flow_trace.c`, `music_trace.c`), nit. `memcpy` in product code: `host/hiscore_json.c:46` (8 bytes into `name[8]`), `ios/CrackCore/crack.c:278` (`sizeof *s`, the length checked against it before): both safe |
| A9 | no libc in the core | pass: no `#include <...>` in `port/core` |
| A10 | Amiga stack high-water mark (with a scratch build of vbench that scans `$600..$1000` for the `$A5A5A5A5` fill) | **1,022 of 2,560 bytes (40 %)**: normal disk, 15,000 frames idle (intro 2, menu, demo, hall of fame), deepest in the menu (`menu_run`; frames: `cg_menu_font_width` 404 bytes, `menu_text` 376). The game: 816 bytes (BENCH, LASER=1, ENEMY=1, 20,000 frames each). Pass (≤ 50 %). `memmap.h:37` still says 752 bytes (L26). Not covered: the name entry after a real game (no bench path for it) |
| A11 | stack frames on the hosts, recursion | frames over 1 KB: `cg_hiscore_render` 2,928, `cg_info_render` 2,640, `cg_render_at` 2,016 bytes (host-only renderers; the web stack is 256 KB, `build_web.py:125`; fine, Info). No recursion found in the core (by reading) |
| A12 | memory map | pass: code + data `$1000..$1F5CC` (18,996 bytes free on the disk), free per screen: intro2 45,840, menu 54,608, hiscore 58,952, game 99,816 |
| A13 | `make amiga-bench BASE=origin/v2` | pass: identical (whole frame median 191, 99 % 291, max 388, frames over 313: 79 vs 79). The logic loses frames under bench stress: normal 143, LASER 255, ENEMY 330 of ~18,600 frames (`summary.txt`, see L21) |
| A14 | shellcheck, pyflakes | not installed: not run. By grep: every script has `set -euo pipefail` except `cbuild.sh` (sourced) and `check_tools.sh` (`-uo` on purpose: it collects what is missing); no `eval` in shell. One `eval` in Python: `port/tools/amiga/faulttest.py:49`, on expressions from its own table (a test tool, nit) |
| A15 | iOS with `SWIFT_TREAT_WARNINGS_AS_ERRORS=YES GCC_TREAT_WARNINGS_AS_ERRORS=YES` | pass: `BUILD SUCCEEDED` |
| A16 | web | pass: `crack.wasm` has no import section (it imports nothing); `-Wall -Wextra`, 256 KB stack. CSP still open (L16 of the last review). Browser console not checked (no browser run) |

## B.–E. Reading checklist: findings

| ID | Severity | Where | What |
|---|---|---|---|
| L17 | Low | `port/amiga/game/hw.h:109` (`COP_END`), `info.c:135`, `menu.c:167` | copper list overflow is detected only after the words are written past the end |
| L18 | Low | `port/amiga/game/rawdisk.c:479` | `rd_write` accepts any track 0..159; only the two list tracks should ever be written |
| L19 | Low | `port/core/cg_info_render.c:29`, `port/amiga/game/info.c:31` | a picture's pixel value is used as a colour index without a check against `ncol` |
| L20 | Low | `port/core/cg_info.c:8, 159`; the section readers of all screens | `cgfx_ok` proves that each section starts inside the file, not that it is long enough for what is read from it |
| L21 | Low | `port/core/cg_game.c:2306` (`foe_toward`), 20 more calls of `__divs` | runtime 32-bit division on the Amiga, two per moving enemy per frame; against the documented rule |
| L22 | Low | `port/amiga/game/hw.c:10, 16` | `music_on`, `music_auto_on` are read by the interrupt code but are not `volatile` |
| L23 | Low | `.github/workflows/build.yml:131` | Apple's intermediate certificate is downloaded without a hash check and imported into the signing keychain |
| L24 | Info | `port/desktop/main.c:255` | `SDL_CreateTexture` result not checked |
| L25 | Info | `port/amiga/game/hilist.h:12` | the comment says the scores of a good copy are 0..999999; `hl_check` accepts 0..2^31-1 |
| L26 | Info | `port/amiga/game/memmap.h:37` | stack figure stale: 752 bytes noted, 1,022 measured |
| L27 | Info | build / tools | nits of A4–A6, A8, A14 (shadowed names, unused variables, brackets, `getenv` twice, `atoi` in tests, `eval` in `faulttest.py`); cppcheck / shellcheck / pyflakes not in `make setup` |

### L17: copper lists checked after the write (Low)

`COP_END(p, list, n)` writes the end word, then halts with `$F0F` if `p` has passed `list + n`. Any `cmove` past the
end has by then already overwritten the next region of the memory map. For the pages' list (`info_copper`) the worst
case is above the room: header 134 words, the gradient up to 240 (60 entries of `MD_COP_HOWTO`, each with a wait), up
to 160 for the 40 extra moves, plus about 12, while `MCOP_N` = 520 words. The current pages need about 450 (by reading:
3 enemy pictures with 3 colours each), so nothing overflows today; a page with more pictures or gradient lines would
overflow before the halt.
*Proposal:* check before each write in `cmove` / `menu_cwait` (a limit pointer in a static, `halt` before the write),
or a build-time check in `make_menu.py`: the gradient entries + 4 × the pictures' colours in 14..16 stay below a limit
derived from `MCOP_N`.

### L18: `rd_write` takes any track (Low)

The one caller (`main.c list_save`) passes `HL_TRACK1` / `HL_TRACK2`, but the function itself checks only
`0 <= track <= 159`. A wrong argument (a bug, a corrupted variable) would overwrite the boot block or game data on the
player's disk without any recovery.
*Proposal:* `if (track != HL_TRACK1 && track != HL_TRACK2) return RD_E_BUSY;` (two compares; the fault test's
write tracks are the same two).

### L19: colour index of the info pictures (Low)

`picture()` / `draw_pic()` read `p.rgb[2 * (k - 1)]` / `p.amiga[k - 1]` with `k` = the pixel value (1..255), without
`k <= p.ncol`. With the shipped data `k` is always in range. A damaged picture reads up to 255 entries past the palette
(on the Amiga it writes the colour number into the bitplanes only, `menu_plot` clips). `cg_info_pic` also leaves `h`
unbounded (only `0 < w <= 32`).
*Proposal:* `if (!k || k > p.ncol) continue;` in both, and `p->h <= 200` in `cg_info_pic`.

### L20: section contents without length (Low)

Since L5 every container is checked so that its section offsets are in order and inside the file. The readers then
take counts and offsets from inside a section without its end: `cg_info_items` (`rw(lay)` pages, `n` items of 16
bytes, text offsets that must end in a 0), `cg_info_pic`, `info_copper` (`c[0]` gradient entries), the font and
picture sections of the other screens. All this data is built by our own generators, and on the web it is fetched
from the same origin, so this is defence in depth.
*Proposal:* give `cg_*_section` a length (the next section's offset or the file end) and check counts against it in
the `*_init` of each screen, aborting the screen as for L5 (guide B5).

### L21: runtime 32-bit division on the Amiga (Low)

CLAUDE.md: "No runtime 32-bit division on the Amiga". The vbcc output has 21 calls of `__divs` (`runtime.s`) in
`cg_game` (13), `cg_hiscore` (2: `div10` at line 32), `cg_menu` (3: `% 3`, `% CG_MENU_ITEMS`), `cg_music` (2: the
`/ 107` and `/ CH_SIZE` of lines 290, 390), `cg_intro2` (1), `intro2.c` (1: `e->chan % 3`). Most run once per event.
The ones that run every frame:
- `foe_toward` (`cg_game.c:2311-2312`): `dx * sp / d` and `dy * sp / d`, once per moving v2 enemy per frame.
- `vec_ang` (`% 144`): on each ball–enemy bounce.

The ENEMY bench's logic is the slowest of the three (average 128 lines vs 112, 330 lost frames vs 143), though how much
of that is the division is not measured.
*Proposal:* measure first (`ENEMY=1` with `foe_toward` using a shift-subtract quotient like the existing helper at
`cg_game.c:918`). Either replace the per-frame ones or reword the rule to "none in the drawing and per-frame paths".

### L22: interrupt-shared flags not `volatile` (Low)

`music_tick_irq` (called from the level 3 handler) reads `music_on`; `music_stop` clears it and then disables the
interrupt. Both are plain `static int`. vbcc keeps the order today, but nothing in C forces the store of `music_on`
before the volatile `INTENA` write. Guide B6 asks for `volatile` on every variable shared with an interrupt.
`music_player` is shared too: `cm_song` (from `intro2.c:429`) rewrites the channel state while the level 4 audio
interrupt may read `irq_src` / `loop` / `looplen`. Each field is written in one instruction, so at worst a channel
plays one loop with the old song's pointer: a click, no memory fault, the same as the original player.
*Proposal:* `static volatile int music_on, music_auto_on;`; optionally clear the audio bits of `INTENA` around
`cm_song` in `music_song`.

### L23: unpinned certificate download in CI (Low)

The manual signing run (`workflow_dispatch` only; pull requests never get the secrets) downloads
`DeveloperIDG2CA.cer` with `curl -sSfL` over HTTPS and imports it into the signing keychain. Every other download in
the repository is pinned by SHA-256.
*Proposal:* check its SHA-256 as `amiga_tools.sh` does.

### L24..L27 (Info)

- L24: if `SDL_CreateTexture` fails, `SDL_UpdateTexture` / `SDL_RenderCopy` reject the NULL texture, and the next frame
  tries again (`!tex`). Nothing crashes, but there is no message: check it and print `SDL_GetError()` once.
- L25: fix the comment (the game can store scores above 999999, `num()` / `digits()` show the last digits). No code
  change.
- L26: update the figure to 1,022 bytes (2026-12-28, the menu).
- L27: the nits listed in A4–A6, A8 and A14. Add a `-dontwarn=` list for vbcc's notes 166 / 306 / 307 / 81 / 167, so
  that the real warnings stand out if `-warn=-1` becomes part of the build.

## Checked, no finding

- B1 renderers clip every pixel (`plot`, `menu_plot`). `cg_info_path` / `cg_info_arrow` stop at `max`. Indices into
  the state arrays were reviewed for L3 and M2 and are unchanged. `cg_info_version` stays inside its buffers.
- B2 the s32 → s16 narrowings in `cg_game.c` (A4) are all clamped values (level 1..32, `mous_x` clamped, places
  0..100, `cur_d0` 0..32). No signed overflow found in `foe_toward` (`dx * sp` well inside 32 bits) or `vec_ang`.
- B5 / D1 every `malloc` / `calloc` of the iOS bridge is checked. The desktop exits with a message if the window or
  renderer cannot be made. The core allocates nothing.
- B6 `switch` statements have no fall-through without a `break` (A4). Hardware registers go through `volatile` (`REG`,
  `bptr`, CIA macros). The bench counters are `volatile`.
- C1 / C7 the interrupt handlers save d0/d1/a0/a1 (vbcc's scratch registers) and their C runs on the main stack
  (included in A10).
- C5 disk writes: write protection, disk change before / during / after, DMA timeout, then each copy is read back from
  the disk (the track cache is cleared first) and compared (`hl_equal`). A failed copy leaves the other one intact.
- D2 Swift: the force unwraps are on constants (`"c".asciiValue!`, a non-empty literal). The `fatalError`s are only in
  `init?(coder:)`. The buffer sizes passed to `crack_font_text` match.
- D3 web: `'use strict'`, no `innerHTML` / `eval`. URL parameters and localStorage reach the core as numbers that it
  clamps (stage, level). `JSON.parse` is in `try`.
- E CI: `permissions: contents: read` at the top. Secrets only in the `workflow_dispatch` signing step. Actions pinned
  by commit (L10).

## Recommended order

L18 (two lines, protects the player's disk), L19, L22 (one line each), L17, then L21 (measure first), L20 and L23 in
one pass, L24..L27 with any of them. Regression checks after fixes: guide section "Regression checks after fixes".
