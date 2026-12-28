# Code review 2026-12-26: quality and security, all platforms

State reviewed: `v2` at `8db1a3f` (plus, for the Amiga disk code, `feature/amiga-disk-write`). Report only: nothing
was changed for it. To go through together; the IDs (M1, L3, ...) are for reference.

## Status (2026-12-28)

Worked in on `feature/code-review` (on `v2` at `17e4e81`), René's OK 2026-12-28:

| IDs | Done |
|---|---|
| M1, L15 | `make test` runs `flow_test` and `ios_bridge_test` a second time with ASan + UBSan (`CBUILD_SANITIZE=1`, `build/work/cobj-asan`); M1 fixed; test code with `snprintf`, `emu_trace` options checked |
| M2 | `cg_valid` (`cg_game.c`): the saved game's counters and indices and its picture's brick cells / rubble in range, checked before the copy (refused: the flow unchanged); test: all 900 saves of three played games taken, 400 edited saves (checksum made again) refused or played and drawn without a sanitizer report |
| M3, L9 | desktop: `<file>.tmp` + `fflush` + `fsync` + `rename`; parents created; a cut path not used; `strtol` with ranges |
| L8 | hall of fame (desktop, iOS, web): scores 0..2^31-1, none above the one before |
| L1..L4, L6, L7, L12, L13 | as proposed; `CG_FB_MAX` with a compile-time check of the screens |
| L5 | `CgFlowData` carries every length (`host/flow_data.c` for the built-in data, `wa_file` on the web); `cg_flow_init` checks the stages, the CGFX containers and enemy.bin's v2 tables (`cg_enemy_ok`) |
| L10 | actions pinned to the release commits; the version through `env:` |
| L11 | `extract_tables.py` without `eval` (same `converted/`); test servers on 127.0.0.1; `compare_js_dump.py` + `compare_diff.py` removed |

Not done (left out as proposed, open for René to pick): M4 (the iOS audio lock), L11's pip hashes, L14 (a checksum
over the Amiga's packed files), L16 (CSP, AudioWorklet). Checked: headless pixels the same as `origin/v2` (484 frames,
4 runs), `emu_compare.py` identical (3,000 frames, game and demo), `make amiga-bench BASE=origin/v2` unchanged.

## Summary

The code is in good shape for a game of this kind. The portable core uses no C library, parses with explicit
bounds, keeps its state in fixed-size arrays guarded where they are filled, and the renderers clip every write. The
hosts use `snprintf`, never `strcpy` / `sprintf` / `gets` in product code. Downloads are pinned by SHA-256, the CI runs
with least privilege, the web page writes text with `textContent` only, and the local web server binds to 127.0.0.1.

Found:

| ID | Severity | Where | What |
|---|---|---|---|
| M1 | **Medium, confirmed** (ASan) | `port/ios/CrackCore/crack.c:237` | `crack_resume_entry` reads past the end of a name shorter than 8 characters |
| M2 | Medium | `port/core/cg_flow.c:711` | a restored game snapshot (iOS `game.save`) is checked for damage, not for sane values: its counters index arrays unchecked |
| M3 | Medium | `port/desktop/main.c:83, 107` | the desktop writes `hiscore.json` / `settings.json` in place: a crash or a full disk during the write loses the hall of fame |
| M4 | Medium (quality) | `port/ios/CrackCore/crack.c:313` | the real-time audio thread waits on a mutex the main thread holds during `crack_step` (glitches, priority inversion) |
| L1 | Low | `port/core/cg_mixer.c:26` | WAV chunk size: 32-bit overflow in `p + 8 + sz` |
| L2 | Low | `port/core/cg_music.c:15-19` | the music file reader's bounds check `o + 1 < len` wraps for `o` near 2^32 |
| L3 | Low | `port/core/cg_mixer.c:145` | `snd & 15` used as an index into arrays of 9 (`CG_SND_COUNT`) |
| L4 | Low | `port/core/cg_flow.c:20` | `to_int` lets NaN through to a `(int)` cast (undefined behaviour) |
| L5 | Low | core / web | data containers: only `gfx` is length-checked; the others (stages, enemy, Bahn, intro2, menu, hiscore, demo) get no length at all |
| L6 | Low | `port/web/app/crack.c:26`, `index.html:61` | `wa_alloc` has no overflow check; JS does not check its 0 return |
| L7 | Low | desktop `main.c:211`, web `crack.c:103`, iOS `crack.c:26` | the CRT frame buffers rely on "the largest picture" without a check |
| L8 | Low | `port/host/hiscore_json.c`, web `loadHiscore` | stored scores are not validated (negative, unsorted, out of 32-bit range) |
| L9 | Low | `port/desktop/main.c:51` | data path: `snprintf` truncation unchecked; only one folder level is created |
| L10 | Low | `.github/workflows/*.yml` | actions pinned by tag, not by commit; a job output expanded inside a `run:` script |
| L11 | Low | tools | Python packages pinned without hashes; `eval` in `tools/convert/extract_tables.py`; test servers bound to all interfaces; a stale script |
| L12 | Low | `port/desktop/main.c:294` | `utf8_first` reads up to 3 bytes past a truncated UTF-8 sequence |
| L13 | Low | `port/core/cg_hiscore.c:41` | `wt` does not check `col + k` against the row width |
| L14 | Info | Amiga | `RD16` on the 68000 needs even offsets; `lz_unpack` has no output bound (both: trusted disk data) |
| L15 | Info | build / CI | no sanitizer build in the tests, no `-Werror`; tests use `sprintf` / unchecked `argv[++i]` |
| L16 | Info | web | no Content-Security-Policy; `ScriptProcessorNode` is deprecated (AudioWorklet) |

Recommended order: M1 (a one-line fix), L15 (a sanitizer run in `make test`, it found M1), M3, M2, then the Lows in
one pass. No finding allows code execution from outside: the only inputs from outside the program are the
stored files (hall of fame, settings, the iOS game snapshot and name entry, the web's localStorage) and, on the web,
the URL parameters. All are either parsed safely or only reachable by someone who can already change the app's own
files.

## Method

- Read: everything that handles input from outside the program (`port/host/*_json.c`, the desktop's file I/O and
  arguments, the web host `port/web/app/{crack.c,index.html}`, the iOS bridge `port/ios/CrackCore/crack.c` and the
  Swift file / pointer code), the data parsers in the core (`cg_render_init`, `cg_mixer` WAV, `cg_music` reads,
  `cg_flow_init`, the snapshot), the array-heavy parts of `cg_game.c` (level load, fades, flashes, glints, dirty
  list, enemies, laser), `cg_hiscore.c`, the renderer's drawing helpers, the Amiga's sprite buffers, copper lists,
  loader and unpacker, the CI workflows and the setup scripts.
- Built and ran the host tests with AddressSanitizer + UndefinedBehaviorSanitizer (`-fsanitize=address,undefined`):
  `flow_test` clean (83,317 checks), `ios_bridge_test` stopped at M1 (with recovery: M1 is the only report).
- Fuzzed `hiscore_from_json` / `settings_from_json` under the sanitizers (2 million mutated inputs: changed bytes,
  cuts, insertions, JSON punctuation): no report.
- Grepped for unsafe functions and JS sinks (`strcpy`, `sprintf`, `gets`, `system`, `innerHTML`, `eval`, ...).
- Not done: a line-by-line audit of all of `cg_game.c` (2,364 lines) and of the Amiga drawing code; Swift UI code
  beyond file and pointer handling.

## Findings in detail

### M1: `crack_resume_entry` reads past a short name (confirmed)
`port/ios/CrackCore/crack.c:237-240`:
```c
for (k = 0; k < 8; k++) {
    if (!name[k]) end = 1;
    n[k] = end ? ' ' : name[k];
}
```
`name[k]` is read in every pass, also after the terminating 0. With `"ABC"` it reads `name[4..7]`, past the string.
ASan: `global-buffer-overflow ... READ of size 1 ... in crack_resume_entry crack.c:238` (from
`ios_bridge_test.c:122`). In the app the name comes from `entry.json` through Swift's `withCString`: a short temporary
buffer, so up to 4 bytes beyond it are read (no crash in practice, but undefined behaviour). Fix: test `end` first:
`if (!end && !name[k]) end = 1;` (or stop reading once the 0 is seen).

### M2: the game snapshot is trusted after its checksum
`cg_flow_restore` (`port/core/cg_flow.c:711`) checks magic, version, size, layout, a checksum and the build text, then
copies the whole `CgGame` from the file. That protects against a damaged or foreign file, not against an edited one
(the checksum can be recomputed). Counters and indices in `CgGame` are then used as array bounds without a check,
for example `bfade_n` (loops over `fade_c[CG_FADE_MAX]`), `hit_n`, `dirty_n`, `glint_n` / `glint_i`, `shot_n`,
`xballs` (`xb[CG_XBALLS]`), `stage` (indexes `a->stages[]`), `level_no` (offset into a stage), `en.t` / `en_data_t`
(enemy type tables), `ps` / paddle size (renderer tables). Who can reach it: only someone who can write the app's
container (`Application Support/game.save`), so the risk is low; but it is the one place where a file becomes raw
program state. Fix: after the copy, a `cg_game_valid()` that range-checks every counter and index (and refuses the
snapshot otherwise), plus a fuzz test that restores mutated snapshots with a recomputed checksum under ASan.

### M3: desktop files written in place
`save_hiscore` / `save_settings` (`port/desktop/main.c:83, 107`) open the file with `"wb"` (truncate) and write. A
crash, power loss or full disk in between leaves an empty or cut file, and `hiscore_from_json` then falls back to the
original list: the player's hall of fame is gone. iOS already writes atomically (`.atomic`); the web's localStorage is
atomic too. Fix: write `hiscore.json.tmp`, `fflush` + `fsync` (POSIX), then `rename` over the old file (on Windows
`MoveFileEx(..., MOVEFILE_REPLACE_EXISTING)`); check `fclose`'s result.

### M4: a mutex in the audio render path (iOS)
`crack_audio_render` (`port/ios/CrackCore/crack.c:306`) runs on the real-time audio thread and locks `a->lock`; the
main thread holds the same lock during `crack_step`'s sound and music requests. If the main thread is preempted
while holding it, the audio thread waits: dropouts, and the classic priority inversion Apple warns about for
`AVAudioSourceNode` render blocks. The desktop has the same pattern through `SDL_LockAudioDevice` (SDL's own lock
around the callback), which is common and less critical there. Fix (iOS): a lock-free single-producer /
single-consumer queue of `CgSound` / `CgFlowMusic` requests that the render function drains, or at least
`pthread_mutex_trylock` and render silence when it fails.

### L1: WAV chunk size overflow
`wav()` (`port/core/cg_mixer.c:26`): `p + 8 + sz` and `p += 8 + sz + (sz & 1)` overflow in 32 bits for a large `sz`;
`end` can then be smaller than `p + 8` and `len = end - (p + 8)` wraps to a huge length (reads past the sample in
`cg_mixer_render`), or the loop goes back. The WAVs are built-in or same-origin data, so this needs a broken file.
Fix: `if (sz > n - (p + 8)) sz = n - (p + 8);` before using it, and stop when `p + 8 + sz` would overflow.

### L2: the music reader's bound check wraps
`RD16` / `RD32` (`port/core/cg_music.c:15-19`) test `(cg_u32)(o) + 1 < len`. An offset from `PTR` is `t - base`; a
pointer value below `base` gives an offset near 2^32, `o + 1` wraps to 0 and passes, and `d[o]` reads far outside
(on a 64-bit host a crash). The original music file never does this. Fix: `(o) < len && len - (o) >= 2` (and `>= 4`).

### L3: sound index masked with 15, arrays of 9
`cg_mixer_play` (`port/core/cg_mixer.c:145`): `snd = ev->snd & 15`, then `m->smp_rate[snd]`, `m->smp[snd]`,
`m->smp_len[snd]` with `CG_SND_COUNT` = 9 entries. The core only sends valid ids, but the mask suggests a bound it does
not give. Fix: `if ((unsigned)ev->snd >= CG_SND_COUNT) return;`.

### L4: NaN through `to_int`
`to_int` (`port/core/cg_flow.c:20`) clamps to ±lim, but NaN fails both comparisons and reaches `(int)x`: undefined
behaviour (on x86 / ARM it gives INT_MIN / 0, so harmless in practice). A NaN can come from a host (JS `undefined`
movement, a 0 / 0). `hi_acc` would also stay NaN for good. Fix: `if (x != x) return 0;` first; in `hi_scroll` ignore a
non-finite `c`.

### L5: data containers without lengths
Only `gfx` comes with a length (`cg_render_init` checks the header and the section offsets, not the sections'
contents). The stage files, `enemy.bin`, `Bahn.raw`, `intro2.bin`, `menu.bin`, `hiscore.bin` and the demo level are
used without any length; `cg_*_section` reads offsets from the data unchecked. Built-in data (desktop, iOS) is
generated and hashed by the build, so this matters for the web, where the files are fetched at run time: a cut or
wrong file (a proxy error page with status 200) leads to reads outside the file inside the WASM memory (wrong
pictures, no crash). Fix: pass every length (`wa_file` has it), check magic, section count and offsets once in
`cg_flow_init`, and refuse the data; `menu.bin` already has `cg_menu_render_check`.

### L6: `wa_alloc` and its caller
`wa_alloc` (`port/web/app/crack.c:26`): `end = p + n` can wrap in 32-bit WASM; `heap_top` would then move backwards. JS
(`index.html:61`) does not check for 0 (memory could not grow) and would copy the file to address 0, over the start of
the WASM data. Fix: `if (n > ~0ul - p) return 0;` and in JS `if (!p) throw new Error('out of memory')`.

### L7: frame buffers sized by assumption
The CRT conversion writes `fw * fh` pixels into `crt[CG_I2_FB_W * CG_I2_H]` (desktop `main.c:211`, web `crack.c:103`,
iOS `crack.c:26`): correct for every screen today (the largest is 640 × 200), but a future screen with more pixels
would overflow silently. Fix: a check `if ((unsigned)(fw * fh) > sizeof crt / sizeof *crt)` (skip or clamp), or a
`CG_FB_MAX` constant in `cg_flow.h` with a compile-time check against every screen's size.

### L8: stored scores not validated
`hiscore_from_json` (and the web's `loadHiscore`) take any score: negative, unsorted, or beyond 32 bits
(`strtol` → `long` → `cg_s32`). Nothing unsafe follows (positions and digits are bounded), but a hand-edited file
can give a list the game never makes (a new score inserted at a strange place). Fix: as the Amiga's `hl_check`
(`port/amiga/game/hilist.c`, new): scores `>= 0` and not rising (names in the font's characters), else the original
list.

### L9: desktop data path
`data_path` (`port/desktop/main.c:51`) ignores `snprintf`'s result: a very long `HOME` / `XDG_DATA_HOME` gives a cut
path (another file or folder is used). `make_dir` creates one level only, so on Linux without `~/.local/share` the
list is never saved (the comment says so). Fix: check `snprintf`'s return; create the parents (`mkdir -p` loop).
Also `atoi` for `--level` / `--pic` / `--timer` (`main.c:438-443`): undefined on overflow; `strtol` with a range check.

### L10: CI workflows
- `uses: actions/checkout@v7` etc.: a tag can be moved by the action's owner (or an attacker who takes over the
  repository). Pinning to the commit SHA (with the tag as a comment) is the GitHub hardening recommendation.
- `.github/workflows/build.yml` release job: `--title "Crack ${{ needs.macos.outputs.version }}"` is expanded into the
  shell script before it runs. The version comes from the tag (`v*-*` allows any text after the dash), so a tag name
  with `"` or `$(...)` would run as shell code. Only people with push rights can push tags: low. Fix: pass it as an
  environment variable (`env: VERSION: ...`, then `"Crack $VERSION"`).
- Good: `permissions: contents: read` by default, `contents: write` only for the release job; no
  `pull_request_target`; no other event data in scripts.

### L11: tools
- `tools/requirements.txt` pins versions, not hashes (`pip install --require-hashes` with `--hash=sha256:...` would
  stop a replaced package on PyPI).
- `tools/convert/extract_tables.py:53, 88, 140`: `eval` on expressions from the original assembler source. The input
  is the repository's own, but `ast.literal_eval` or a tiny `+ - * /` parser is the safe habit.
- `port/tools/compare/compare_intro.py:39`, `compare_js_dump.py:4`: `http.server` without `--bind 127.0.0.1`
  (serves the folder to the network while it runs). `compare_js_dump.py` has a hard-coded path from another machine
  (`/mnt/user-data/...`): stale, remove or fix.
- `port/tools/amiga/faulttest.py` `ev()`: `eval` of the case table's own expressions (test tool, fixed input): fine.

### L12: `utf8_first`
`port/desktop/main.c:294`: for a lead byte of a 2- / 3- / 4-byte sequence it reads the following bytes without
checking for the terminating 0. SDL's text is a fixed 32-byte buffer, so the reads stay inside it; the result is
only a wrong character. Fix: stop at a 0 byte or a byte that is not `10xxxxxx`.

### L13: `wt` row width
`wt` (`port/core/cg_hiscore.c:41`) checks the row against `CG_HI_TH` but not `col + k` against `CG_HI_TW` (22): a
text longer than the row would run into the next row, on the last row past the page. All callers pass constants that
fit (the longest, the hidden credits' lines, end at column 21). Fix: `k < n && col + k < CG_HI_TW`.

### L14: Amiga notes (information)
- `RD16` / `RD32` with `CG_BIG_ENDIAN` (`cg_music.c:15`) read words natively: an odd offset from a corrupt music file
  is an address error on the 68000 (the original player behaves the same).
- `lz_unpack` (`port/amiga/runtime.s:46`) checks the end only between tokens and has no bound on literal or match
  lengths: a corrupt packed file can write past its destination. Its input passed the sectors' checksums and the
  callers check the sizes in the header (`raw_try_packed`, `bg_poll`: error 98); whoever can change the disk can
  change the program as well, so this is no security issue. A checksum over the packed file in its header would turn
  a damaged one into READ ERROR instead of a crash.
- The new hall of fame copies (`feature/amiga-disk-write`) are validated before use (`hl_check`: magic, length,
  checksum, names in the font's characters, scores falling).
- Copper lists stop with a magenta screen when overrun (`COP_END`); the enemy sprite buffer clamps the height to 64
  (`game.c:1522`). Good.

### L15: build and tests (information)
- Host builds use `-Wall -Wextra` without `-Werror`; the test programs are not built with sanitizers. A
  `make test-asan` (the same tests with `-fsanitize=address,undefined -fno-sanitize-recover=all`) costs seconds and
  found M1 at once; worth adding to `make test` or the Linux CI job. The new `disksave_test` already runs that way.
- Test code: `sprintf` into fixed buffers (`ios_bridge_test.c:66-153`), `argv[++i]` without a bound
  (`emu_trace.c:101-106`, `headless.c`): harmless in tests, but `snprintf` keeps the warnings away (Apple's SDK marks
  `sprintf` deprecated).

### L16: web page (information)
- No Content-Security-Policy. The page loads only its own files; a `<meta http-equiv="Content-Security-Policy"
  content="default-src 'self'; script-src 'self' 'sha256-...'; ...">` (the inline script by hash, or moved to a file)
  would limit damage from any future injection. GitHub Pages cannot set headers, the meta tag works.
- `createScriptProcessor` (`index.html:185`) is deprecated and runs on the main thread (dropouts when the page is
  busy); `AudioWorklet` is the replacement.
- Good: `textContent` everywhere, JSON from localStorage parsed in `try`, shape-checked before use.

## What was checked and found fine
- JSON parsers: bounded, fuzzed clean; writers with escaping and `snprintf`.
- Core arrays filled with bounds (`fade_start`, `hit_start`, `dirty`, sprite and shot lists, falls), brick indices
  range-checked (`brick_hit`), level and stage numbers clamped at start and at level changes, the renderers clip
  every pixel, the mixer bound-checks music samples (`at < music_len`).
- iOS: files written atomically into Application Support; `crack_font_text` bounded by the caller's `w × h`; the
  audio handle reference-counted (no use after free when the flow and the audio end in either order).
- Web: URL parameters clamped by the core (`stage`, `level`), `loadHiscore` checks the shape, no HTML sinks.
- Desktop: scancodes stay inside `held[SDL_NUM_SCANCODES]`, file reads bounded with a terminating 0.
- Supply chain: SDL, wasi-sdk, vbcc / vasm / vlink, CMake, vAmiga, XcodeGen and the AppImage runtime are downloaded
  with a pinned SHA-256; `port/ios/Local.xcconfig` (signing) is git-ignored.
