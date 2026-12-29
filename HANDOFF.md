# Handoff (2026-12-29: both code reviews done and closed, make lint clean, PRs #104..#112 merged; next: René picks a v2 item)

Per-PR detail: the PR descriptions (`renestraub/amiga-crack-port`), `docs/`, the done log in `TODO.md` (top folder,
git-ignored). Older forms of this file: `git log -p -- HANDOFF.md` (release flow and earlier findings: `17e4e81`).

## Current status
- **Repo:** `~/prj/amiga-crack-port`, `origin` = public `renestraub/amiga-crack-port`; rulesets protect `main` / `v2`
  and `v*` tags. `~/prj/amiga-crack-port-old` = old private repo: never push from there.
- **Branches:** `main` = faithful `v1.0.0`; `v2` = improved, `origin/v2` = `dc9c033` (#112). New work:
  `feature/<name>` from `origin/v2`, one PR each, base `v2` (squash merge). **No commit / push / PR without René's
  OK.** Before a push: the full check sequence of CLAUDE.md; a branch whose PR is merged gets a new branch. No open
  PRs, no local feature branches left.
- **Done 2026-12-29** (all merged):
  - #104 L20 (`cg_data.c`: data checked against section lengths) and `make lint`; #105 cppcheck findings (fixed or
    suppressed with a reason); #106 shellcheck and pyflakes findings. `make lint`: clang, cppcheck, shellcheck,
    pyflakes all 0.
  - Code review 2026-12-26 rest: #107 M4 (iOS sound requests through a lock-free queue, no mutex in the audio
    thread); #108 L16 CSP meta tag (`app/app.js`, `app/app.css`, no inline code) + L11 pip hashes
    (`--require-hashes`, `tools/pip_hashes.py`); #109 L14 (16-byte packed-file header with a checksum, `lz_sum`,
    error 97; faulttest `menu-damaged`, `pic-damaged`); #110 L16 web sound in an AudioWorklet (`app/audio.js`, its own
    wasm instance; `test_wasm.py --worklet`). René checked: sound fine in all browsers, desktop, iPad.
  - Review 2026-12-28 nits (`atoi` in tests, `eval` in faulttest, vbcc `-dontwarn`): closed, not done (René).
  - #111 the stack's high-water mark in `make amiga-bench` (`summary.txt` / `report.txt`; `STACK=1` = the normal
    disk); #112 CI without the signing step; René deleted all 7 signing secrets: the repository has no secrets.
- Released 2026-12-27: `v2.0.0-beta.1` (release flow: `docs/BUILD.md` "Making a release", `make release`; signing
  and notarization on the Mac only).

## Key technical findings (verified, do not re-investigate)
- **`__divs` (`port/amiga/runtime.s`) has a `divu.w` fast path** (divisor and quotient fit 16 bits): ~270 cycles with
  the call, not ~1,000. For per-frame code with known operand ranges: `cg_divu16` (vbcc inline asm).
- **vbcc 0.9i `-O=1` and constants:** `x * 2^n` compiles to the same `lsl` as `<<`; signed `x / 2^n` calls `__divs`
  (rounding toward zero; keep `>>`), unsigned `/ 2^n` is `lsr`; `x * 11` (any other constant) is three `mulu.w`
  (~200 cycles): keep the shift forms. René: leave the existing shifts as they are. `_Bool` only half works in vbcc
  (no `sizeof(_Bool)`), no `<stdbool.h>`: no `bool` in the core.
- **Logic cost:** `emu_compare.py --steps` (deterministic 68000 cycles per `cg_step`); compare with a base by running
  it in a worktree of `HEAD` (symlink `.buildtools` and `build/assets`). **`make amiga-bench` cannot compare logic
  changes** (another build plays another game).
- **Amiga stack** ($600..$1000): `make amiga-bench` prints it now. 2026-12-29: game 816, DEMO 564, LASER / ENEMY 816,
  RUBBLE 844, `STACK=1` (intro, menu, demo, hall of fame) 1,008 of 2,560 bytes (guide limit 50 %).
- **Packed files** (v2 since #109): header unpacked size, packed size, need, checksum; data padded to longs. A changed
  byte on the ADF (sectors still good) gives READ ERROR TRACK after 4 tries.
- **Web:** the CSP needs `'wasm-unsafe-eval'` for WebAssembly; `build_web.py` fills `@CRACK_VERSION@` into `.html`
  and `.js`. `test_wasm.py` needs `wasmtime`, which is not in `.buildtools/venv` (hash-pinned): use a scratch venv.
  Headless Chrome stopped loading pages in the agent's environment on 2026-12-29 (even a plain file): browser checks
  are René's.
- **iOS bridge:** the mixer belongs to the audio thread; `crack_step` only fills the queue (512 entries, the last 16
  kept for music requests). `ios_bridge_test` runs on the Mac (also with ASan/UBSan).
- Do not run two `make amiga-*` at once: both relink `.buildtools/amiga` tools (`ln: File exists`).
- zsh does not word-split `$VAR` and fails on an unmatched glob (`tools/*/x.py`): use bash scripts or plain paths.
  `ctool.sh headless` needs `--run`, writes `<out>_<frame>.png`.
- Code style (René): explicit comparisons (`c == 0`, not `!c`), simple readable steps over compact tricks.
- Earlier findings (GitHub runners, Xcode 26, iOS upload, Bash 3.2, enemy profiling): `git show 17e4e81:HANDOFF.md`.

## Exact next step
René picks a v2 item from `TODO.md` "Open", e.g.: the levels (many barely playable: a rework or recreation), score
field widths (the hall of fame list wraps above 999,990 points), TestFlight testers, the Android APK idea, real-Amiga
tests (the OS-free boot on Kickstart 2+/3, the hall of fame save), the AppImage on a real Linux desktop.
