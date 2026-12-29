# Code review guide: checks and how to verify them

Instructions for a full code review of the port (core, Amiga, hosts, tools). The aim is a repeatable review: every check
below says **what** is checked, **why**, and **how** it is verified (a command, a grep, a test or a reading rule). The
previous review and its findings: `docs/CODE_REVIEW_2026-12-26.md` (IDs M1..M4, L1..L16; read it first, do not report a
finding again that is listed there as done or deliberately left out, unless it came back).

## How to run the review

1. **Scope and state.** Note the branch and commit reviewed (`git rev-parse --short HEAD`). Review `v2` unless René names
   another ref. Work on a `feature/<name>` branch from `v2`.
2. **Report only.** The review changes no code. Output: `docs/CODE_REVIEW_<date>.md` in the form of the previous one
   (summary, findings table with ID / severity / place `file:line` / what, then one section per finding with the
   failure scenario and a proposed fix). Fixes only after René's OK, per finding.
3. **Severity.** High = memory corruption, crash or data loss reachable from stored files / user input; Medium = the
   same reachable only from damaged data, or a confirmed tool finding (sanitizer, compiler); Low = a latent defect
   (works today, breaks on a plausible change); Info = hygiene, style, missing tooling.
4. **Evidence.** A finding is either *confirmed* (a tool, a test or a reproduction shows it) or *by reading* (say so).
   Prefer adding a test that shows it (sanitizer run, edited input file) over an argument.
5. **Order.** Automated checks first (section A), then the reading checklist per layer (B core, C Amiga, D hosts,
   E tools / CI). Use targeted reads (`rg`, offset/limit); the big files are `cg_game.c`, `port/amiga/game/game.c`.
6. **Do not break behaviour.** A fix proposal must keep headless pixels, `emu_compare.py` and `make amiga-bench`
   unchanged unless the change is the point (see "Regression checks after fixes").

## A. Automated checks (run first, record the output)

| # | Check | Command | Pass |
|---|---|---|---|
| A1 | Clean build, all targets | `make clean && make build 2>&1 \| tail -n 35` | exit 0, no warnings in our sources |
| A2 | Tests incl. ASan + UBSan | `make test 2>&1 \| tail -n 35` (runs `flow_test`, `ios_bridge_test` twice: plain and `CBUILD_SANITIZE=1`) | all pass, no sanitizer report |
| A3 | Assets | `make check-assets && make converted && git status --short converted/` | clean |
| A4 | Stricter host warnings on the core | compile `port/core/*.c` once with `-std=c99 -pedantic -Wall -Wextra -Werror -Wshadow -Wconversion -Wsign-conversion -Wcast-qual -Wcast-align -Wstrict-prototypes -Wmissing-prototypes -Wpointer-arith -Wwrite-strings -Wundef -Wvla -Wdouble-promotion -Wfloat-equal -Wswitch-enum -Wimplicit-fallthrough -Wnull-dereference -Wformat=2 -Wframe-larger-than=1024` (clang; for gcc add `-Wstack-usage=1024 -Wduplicated-cond -Wlogical-op -Wjump-misses-init`) into a scratch folder, not into `build/` | list every warning; each is a finding or gets a reason. `-Wconversion` is noisy on purpose: report only conversions that can lose a value that matters |
| A5 | Static analysis (`make lint` runs A5 and A14: `build/work/lint/`) | `clang --analyze -Xanalyzer -analyzer-output=text -Iport/core -Iport/host port/core/*.c port/host/*.c port/desktop/main.c`; if installed: `cppcheck --enable=warning,portability,performance --std=c99 --inline-suppr port/core port/host port/amiga/game` | no new reports |
| A6 | vbcc warnings (Amiga) | rebuild the Amiga sources with all vbcc warnings on (`-warn=-1` added to a copy of the `cc68` line of `port/scripts/amiga.sh`, output into a scratch folder; ~11,000 lines, mostly notes 166 / 306 / 307 / 81 / 167: count by number, read the others) | each warning a finding or a reason |
| A7 | No floating point on the Amiga | `rg -n '\b(float|double)\b|[0-9]\.[0-9]*f?\b' port/core/cg_game.c port/core/cg_music.c` plus the screen files the `cc68` loop compiles, and `port/amiga/game/*.c`; and in the vbcc output: `rg -n '__(add|sub|mul|div|ieee|flt|fix)' build/work/amiga/*.s` (no soft-float helpers referenced) | no hits (comments excepted) |
| A8 | No unsafe C functions | `rg -n '\b(strcpy|strcat|sprintf|vsprintf|gets|strtok|strncpy|atoi|atol|atof|scanf|sscanf|memmove|alloca)\s*\(' port --glob '*.c' --glob '*.h' --glob '*.m'` | no hits in product code; `memcpy` only with sizes that are checked against both buffers (list each) |
| A9 | No libc in the core | `rg -n '#include\s*<' port/core/*.c port/core/*.h` | none (the core is freestanding) |
| A10 | Stack depth, Amiga | the stack (`MEM_STACK` $600..$1000, 2560 bytes) is filled with $A5 at boot: after a bench run, find the lowest long no longer $A5A5A5A5 in $600..$1000. vbench has no dump: build a scratch copy of `vbench.cpp` with a scan after `v.halt()` (`rd32` loop), compiled with the flags of `.buildtools/vamiga-*/build/CMakeFiles/vbench.dir/flags.make` against the built `libVACore.a`; run it on `build/amiga/crack.adf` (15,000 frames idle: intro, menu, demo, hall of fame) and the bench disks. vbcc's `; stacksize=N` lines in `build/work/amiga/*.s` give the frames per function. Last measured 1,022 bytes (2026-12-28, the menu). Run the normal bench, `DEMO=1`, `LASER=1`, `ENEMY=1` and a hall-of-fame entry | high-water mark ≤ 50 % of the stack; report the figure |
| A11 | Stack depth, hosts | A4's `-Wframe-larger-than=1024` (clang) / `-Wstack-usage` (gcc, also `-fstack-usage` per function); recursion check: `cflow`/reading — no function in the core calls itself directly or indirectly | no frame above 1 KB in the core, no recursion |
| A12 | Memory map | `make amiga-build` runs `check_memmap.py`: every screen's regions inside `__arena..LOAD_TOP`, code + data ≤ $24000 | passes; note the free bytes per screen |
| A13 | Frame budget | `make amiga-bench BASE=origin/v2` (needs `Kickstarts/kick13.rom`); read `build/work/bench/summary.txt` | no frame over its limit that was not over before |
| A14 | Scripts | `shellcheck port/scripts/*.sh` (if installed); Python: `python -m pyflakes tools port/tools` | no errors |
| A15 | Swift | build with `SWIFT_TREAT_WARNINGS_AS_ERRORS=YES` once (`make ios-build` with the setting passed to xcodebuild) | no warnings |
| A16 | Web | `wasm-objdump -x build/web/app/crack.wasm \| rg -i import` (only the expected host imports); open the app with the browser console: no errors, no CSP violations | as expected |

Record which checks could not run (tool missing) in the report.

## B. Portable core (`port/core/`)

Rules the core must follow; check each file against them.

### B1. Arrays and bounds
- **Every index into a fixed array is bounded where it is computed** (not only where it is used), by a range check or a
  mask whose result is provably < the array size (`x & 15` into an array of 9 is a bug: L3).
  *Verify:* for each array in the state structs (`cg_game.h` etc.) find the writes (`rg -n 'name\['`), check the bound.
- **Data from outside** (stage files, CGFX containers, enemy.bin, music.bin, WAVs, the iOS game snapshot, the hall of
  fame, settings) is length-checked before any read: `offset + size <= len` written so it cannot wrap
  (`size <= len && offset <= len - size`, never `offset + size <= len` with 32-bit values: L1, L2).
  *Verify:* every parser reads through a bounds-checked reader or checks explicitly; `cg_flow_init` / `cg_valid` /
  `cg_enemy_ok` reject damaged data (flow unchanged, no partial state).
- **Static assertions** for every relationship between sizes that the code relies on: buffer sizes vs. the largest
  picture (`CG_FB_MAX`), table sizes vs. their count constants, struct sizes that the Amiga or a file format depends on.
  Use a C99 form (`typedef char cg_check_name[(cond) ? 1 : -1];`, as the code does), not `_Static_assert` (vbcc
  `-c99`). *Verify:* list the size-dependent code; each relation has a compile-time check or is derived from one
  constant.
- **Dynamic assertions:** the core has no `assert` (freestanding, no abort on the Amiga). Instead: clamp or reject at
  the input boundary, and in test builds a `CG_DEBUG`-style check may trap (`__builtin_trap` on hosts). Proposed only;
  if added, it must compile to nothing in release and on the Amiga. *Verify:* the sanitizer test run (A2) plus edited
  input files (as for M2: truncated, oversized counts, out-of-range indices) exercise the boundaries.
- **Renderers clip every write** (`cg_*render.c`): x/y checked against 320 × 200/256 before the pixel store, also for
  sprites partly off screen and for the shadow offset (+2/+3). *Verify:* reading; headless with balls / enemies at the
  edges.
- No variable-length arrays (`-Wvla`), no flexible tricks with pointer arithmetic past an array's end other than the
  one-past-end pointer.

### B2. Integers
- Signed overflow is undefined: counters that may wrap must be unsigned (`cg_u8` / `cg_u16` / `cg_u32`), with the wrap
  intended (main: the 8-bit ball state wraps on purpose: the cast must be explicit, `(cg_u8)(x + d)`).
- No shift of a negative value, no shift by ≥ width (`1 << 31` on a 32-bit int: use `1u`).
- Mixed signed / unsigned compares (`-Wsign-compare`): each one checked for a negative value.
- `int` is 32 bits on all targets (vbcc 68000 included), but the code must not assume `long` = 64: state that is
  stored or compared across targets uses the fixed `cg_*` types.
- Division / multiplication (code the Amiga runs): `runtime.s __divs` is one `divu.w` (~270 cycles with the call and
  checks) when the divisor and quotient fit 16 bits, else a 32-step loop (~1,000). Per-frame code with operands known
  to fit uses `cg_divu16` (one inline `divu.w`; the reason the operands fit stated at the call: `divu.w` gives garbage
  otherwise); no division in the drawing; `div10 = x*205>>11` (exact to 1028; any use beyond that range is a bug). No
  multiplication in the Amiga drawing paths (CLAUDE.md cost rules). *Verify:* `jsr __divs` per function in
  `build/work/amiga/*.s`; for each per-frame one, its operand ranges. Logic cost: `emu_compare.py --steps` before /
  after (rebuild `build/assets` first when a `CRACK_TEST_LEVEL` is used; not `make amiga-bench`, whose game differs
  between builds).
- `CG_FIX` arithmetic: the product of two fixed values is shifted back before it can overflow 32 bits.

### B3. Floating point
- None in code the Amiga compiles (`cg_game.c`, `cg_music.c`, the screen files in `amiga.sh`'s `cc68` loop, all of
  `port/amiga/`). *Verify:* A7.
- Host-only core files (`cg_flow.c`: pointer input, `cg_mixer.c`: volume / pan) may use it at the host boundary only:
  every float → int conversion is NaN-safe and clamped before the cast (`to_int`, L4). Nothing float-derived enters the
  game state except through such a conversion; the step result must be identical on every host (headless pixels vs.
  `emu_compare.py`). Build flag `-ffp-contract=off` stays.
- `cg_crt` (colour curve): tables, no float at run time if it is used on the Amiga in future.

### B4. Determinism
- The **number and order of `rnd()` calls** define behaviour and tests: a change in a branch that calls `rnd()` is a
  behaviour change; flag it. *Verify:* `emu_compare.py` identical, headless pixels identical.
- No reads of uninitialised state (see B6), no dependence on struct padding, no pointer comparisons of unrelated
  objects, no address-dependent behaviour.

### B5. Memory: no allocation in the core
- The core has no `malloc`: all state lives in the caller's structs and fixed arrays. *Verify:* `rg -n 'alloc' port/core`.
- Memory the core gets from the host (frame buffers, data blobs) comes with its size; the core checks the size before
  use and refuses (returns an error, leaves the flow unchanged) when it is too small.
- **On error: abort the screen, not the program.** A failed check while entering a screen (data missing or damaged, a
  buffer too small) ends that screen cleanly: the flow goes to a defined fallback (menu or an error screen per host),
  never runs on with partial state. *Verify:* reading of each `*_init` / `*_enter`; a test with each data blob
  truncated.

### B6. The usual C checks (core, Amiga and host C)
- **switch:** every `case` ends in `break` / `return` / or a marked intended fall-through (`/* fall through */`,
  `-Wimplicit-fallthrough`); every switch on an enum handles all values or has a `default` that does something
  defined (`-Wswitch-enum`).
- **Uninitialised variables:** every local is set on every path before use (`-Wmaybe-uninitialized` with gcc -O2,
  clang `--analyze`); structs filled field by field are first cleared, also on early-return paths; the state struct is
  fully reset on screen entry (no leftover of the previous game / demo).
- **volatile:** every hardware register access goes through a `volatile` pointer (`custom`, CIA, `$DFF...`); every
  variable shared between an interrupt (`music_irq.s`, the vertical blank) and the main loop is `volatile`, and a
  multi-word value shared that way is read / written so that a half update cannot be seen (one 32-bit `move.l` on the
  68000 is atomic against interrupts; two word moves are not). Busy-wait loops (`BWAIT`, beam waits) read through
  `volatile`. *Verify:* `rg -n 'volatile' port/amiga`; list the shared variables of the IRQ code and check each.
- `const` on every pointer to data that is not written (tables, asset blobs); no cast that drops `const`
  (`-Wcast-qual`).
- No implicit function declarations, every non-static function has a prototype in a header, everything file-local is
  `static`.
- Macros: arguments and bodies in parentheses, no macro that evaluates an argument twice with side effects
  (`MIN(x++, y)`), multi-statement macros in `do { } while (0)`.
- No comma operator for side effects (`a = 1, b = 2;`): separate statements (René's rule).
- Pointers: no arithmetic past one-past-end, no cast between function and data pointers, alignment kept (see C3).
- Copies: no own copy loop over overlapping buffers without saying which direction is safe; avoid `memmove`-style
  overlap entirely (copy into a separate buffer).
- Dead code, unused parameters / statics (`-Wunused`), magic numbers that duplicate a constant.

## C. Amiga version (`port/amiga/`, `start.s`, `runtime.s`, `music_irq.s`, `link.ld`)

- **C1 Stack:** 2560 bytes, no recursion, no big locals (arrays on the stack > 64 bytes are a finding: make them
  `static` or move them into the screen's region). High-water mark measured (A10). Interrupt code uses the same stack:
  count its depth on top of the deepest main-loop frame.
- **C2 Memory map:** every region from `memmap.h` used only by its screen; no write past a region's size (check each
  loader call: `load_block` / `load_packed` target size ≥ the block's unpacked size, taken from the disk table, L14:
  `lz_unpack` has no output bound — a check against the region size is the fix if proposed). Code + data ≤ $24000;
  BSS cleared by `start.s` (`__bsslen`); nothing assumes memory above $7FF00 (counters) or outside 512 KB chip.
- **C3 Alignment:** word / long accesses only at even addresses (68000 address error): `RD16` / `RD32` on data from the
  disk, struct members, blitter / copper / sprite buffers (bitplanes and sprite data on even addresses, copper lists
  on even, blitter-touched memory in chip RAM). *Verify:* `rg -n 'RD16|RD32|\(cg_u16 \*\)|\(cg_u32 \*\)' port/amiga`
  and check each offset's parity.
- **C4 Hardware access:** registers written in the documented order (DMACON / INTENA set/clear bit, blitter wait before
  every blitter register write — `BWAIT` —, copper lists ended with `$FFFFFFFE`), interrupts acknowledged (INTREQ
  written twice on fast CPUs is not needed on the 68000 but harmless), no read-modify-write of write-only registers.
- **C5 Allocation / loading errors:** every disk read checks its result (track loader: sync found, checksum, retries);
  a failed load aborts the screen to a defined state (error colour / retry), never runs with half-loaded data.
  *Verify:* `make amiga-loadtest`-style fault test (`FAULT=1`, `RD_FAULT`, `faulttest.py`).
- **C6 Frame budget:** every drawing change measured (`make amiga-bench BASE=...`); deferral limits respected; the
  vbcc rules (no multiplications, no indexed loops in drawing, pointer-heavy loops in their own function).
- **C7 Interrupt code (asm):** saves and restores every register it uses (`movem`), keeps the stack even, returns with
  `rte`, does not call C code that is not reentrant, touches only `volatile`-declared shared data.
- **C8 Startup / takeover:** VBR assumed 0 only on the 68000 (document), caches / 68010+ not assumed; the boot code's
  state (DMA, interrupts) fully set, not inherited.

## D. Hosts

### D1. Host C (desktop `main.c`, `port/host/`, web `crack.c`, iOS `CrackCore`)
- Every `malloc` / `calloc` / `realloc` / SDL create call checked; on failure a message and a clean exit (or the
  screen aborted), no use of NULL. `realloc` into a temporary. Size computations overflow-checked (`wa_alloc`, L6).
- Strings: `snprintf` with the result checked for truncation (L9), no unbounded copies (A8), UTF-8 decoding never
  reads past the end (L12).
- Files: written atomically (`.tmp` + `fflush` + `fsync` + `rename`, M3), read with a size limit, parsed with
  `strtol` + range checks, never trusted (hall of fame scores 0..2^31-1, sorted, L8).
- Threads: the audio callback does not wait on a lock the main thread holds for long (M4, open); shared data either
  locked briefly or handed over lock-free.
- Same warning set as A4 for host C; sanitizer run (A2) covers what the tests reach: new host code gets a test.

### D2. iOS (Swift)
- No force unwrap (`!`), `try!`, `as!` on data that can fail (files, decoding, optional UI lookups); `fatalError` only
  for programmer errors.
- `UnsafePointer` / `withUnsafe…` buffers not used outside their closure; C buffer sizes passed with every call into
  `crack.h`.
- Main-thread rules for UIKit; the audio render thread does no allocation, no locks held long, no Swift runtime work.
- Saved files (`game.save`, settings) written atomically (`.atomic`), read with a size check; the C side validates
  (`cg_valid`).
- `Local.xcconfig` never committed; no personal data in the project.

### D3. Web (JS + WebAssembly)
- `"use strict"` / modules; text into the DOM only with `textContent` (no `innerHTML` with data); no `eval` /
  `new Function`; URL parameters and localStorage values validated (types, ranges) before use.
- Every `wa_alloc` result checked in JS (0 = failure); typed-array views re-created after memory growth.
- WASM stack size known (`-z stack-size=` in the link) and enough for the deepest core frame.
- CSP and the deprecated `ScriptProcessorNode` (L16, open).

## E. Tools, scripts, CI

- Shell: `set -euo pipefail`, variables quoted, no `eval`, temp files via `mktemp`, nothing deleted outside `build/`
  (never `_backup/`).
- Python: no `eval` / `exec` / `pickle` on data, `subprocess` without `shell=True`, input files size- and
  format-checked; generators deterministic (same input → same bytes: `make check-assets`).
- Downloads pinned by SHA-256 (`amiga_tools.sh`, `wasi.sh`, `sdl.sh`); Python requirements pinned (hashes: L11, open).
- CI: actions pinned by commit, least-privilege `permissions:`, no untrusted value expanded inside `run:` (use `env:`),
  secrets only in the release job.
- Generated files (`converted/`, `build/`, the Xcode project) not hand-edited: changes go to generators / `custom/`.

## Regression checks after fixes (when René approves fixes)

1. `make clean && make build && make test && make check-assets && make converted`, `git status converted/` clean.
2. Headless pixels identical to the reviewed base (`port/scripts/ctool.sh headless` runs, as in the 2026-12-26
   status: game, demo, several seeds and scripts; compare the PNGs).
3. `emu_compare.py` identical (68000 vs host, 3,000 frames game and demo).
4. `make amiga-bench BASE=<reviewed commit>`: no frame newly over its limit; the stack high-water mark (A10) noted.
5. Update the review report's status table (as in `CODE_REVIEW_2026-12-26.md`), give a commit message draft; no
   commit / push / PR without René's OK.

## Ideas for later (not part of a review run; propose separately)

- `make lint` (since 2026-12-29: A5, A14) extended by A4, A7, A8, A9, failing on new hits only (a baseline file for accepted ones).
- A stack-measure step in `make amiga-bench` (`summary.txt`: stack bytes used), so A10 needs no manual dump.
- A fuzz harness (libFuzzer on the host) for the data parsers: stage files, CGFX, enemy.bin, music.bin, WAV, the game
  snapshot, hiscore / settings JSON.
- `-Werror` on the core's host build once A4 is clean.
