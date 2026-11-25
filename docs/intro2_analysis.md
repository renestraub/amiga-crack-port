# Intro 2 analysis (work in progress)

## Graphics (the app files are in port/assets/intro2)
- background          – Intro2_Gfx 320x230x5 (palette at +46000)
- stone               – "CRACK" stone writing (Intro2_Gfx2), verified against screenshots (carved in via CopyListe)
- Herby frames        – 25 Herby frames from HiBobs (3456 bytes each = 8 bytes/line x 72 lines x 6 planes; plane 6 = mask). Frames 0-13 walk, 14-23 vine/crash poses, 24/25 clear/edge.
- scroller mask       – oval mask (amiga/source/maske, 144x20, 18 bytes/line)
- scroller text       – credit text (18 chars/line, hold times 40/80 frames)

## Music (amiga/data/Sound/Music = converted/disk/Crack/Music.raw, loaded at $20000)
Note: `amiga/data/Sound/Intro2_Song.1995` (the file of the 1995 folder) is NOT the player: it has no 68000 code, 76 % zero bytes and renders as
a bitmap (stale graphics dump). The player + song + samples are in Music.raw (the ADF's `Music` file).

Single 112640-byte blob: player code, song/pattern data, samples. Custom tracker-style format (not ProTracker).

Entry table (bra.w):
| addr | function |
|---|---|
| $20000 | `$2d8` stand-alone test: init A, install VBL int + audio int, wait mouse, play A, then B |
| $20004 | init song **A** (track lists $21760/$217e4/$21878/$21934), reset 4 voices, set volume $80, hook audio level-4/5/6 ints ($70 -> $2085e) |
| $20008 | init/switch to song **B** (track lists $2176c/$217f0/$21888/$21940); intro2 calls it when Counter > 1050 |
| $2000c | play tick, to be called at 50 Hz (intro2 calls it from its copper interrupt) |
| $20010 | stop: request fade/stop ($2001a), restore vectors, DMA off |
| $20014 | cleanup: restore $6c/$70 vectors, disable audio ints, DMA off |
| $20018 | master volume word ($80 = full, 64 steps scaling), $2001a = playing flag |

Structure:
- 4 voice structs at $20024, $200c8, $2016c, $20210 (stride $A4); the per-voice track list pointer is at +$96 (start copy at +$92).
  A track list = long pointers to patterns, terminated by 0 (-> song restart) or by the sentinel pattern $20934 = `call $20a10 ; wait $ffff ; end` (song stays silent after the end).
- Pattern = stream of 16-bit commands: 0 = end of pattern (next list entry), 1/2 = start period-modulation table (one-shot / loop; list of (value,duration) pairs, scaled by $8a/$1ac), 3 = start note on another voice (voice, channel), 4 = call a routine in the pattern (instrument set-up: sample pointer $68, length $66, loop $72/$76, volume $64, envelope tables), 5 = wait N ticks, value >= $80 = Paula period for next note.
- Sample playback: voices write AUDxLC/LEN/PER/VOL directly (no mixing); the audio-interrupt handler ($2085e/$2086c) swaps in the loop part of the sample ($72 ptr, $76 len), so each instrument is attack + loop.
- Song A: 2 patterns/voice then sentinel (~15 s). Song B: the long tune (~190 s) ending on the sentinel.

## Rendering
`port/tools/convert/render_music.py` runs the original player code inside a Musashi 68000 core (`pip install machine68k`), traces writes to the Paula registers
(chip registers relocated to $1E0000 for tracing), and renders 4 channels (0,3 left; 1,2 right) at 44.1 kHz.
Output (called by `port/tools/assets/make_intro2.py`, modes A and B; byte-identical to the first rendering, checked 2026-11-25): `build/work/audio/music_songA.wav` (intro stinger) and `music_songB.wav` (main tune).
Verified musically plausible (tonal peaks, steady level); not yet compared with a recording from the real game.

- SoundFX (67584 bytes) and CCNFx (4096 bytes) look like bare signed 8-bit sample banks (offsets in game.s).

## HTML/JS port (port/web/intro2/index.html, assets by port/tools/assets/make_intro2.py)
Self-contained (images index-coded PNG, music as MP3, tables parsed from amiga/source/intro2.S). Everything runs on the original 50 Hz logic:
- Screen = 48-byte-wide pages (384 px) shown through a 320 px window, plane pointer = page+8. Bob dest = y*48 + ((x>>3)&~1) bytes, so x >= 384 wraps to the *next row at the left edge*: this is how Herby 'walks in' from the left (x 384..) and how the vine-Herby crashes into the left edge (x ~ 365: right half of the 64-px bob wraps).
- Boot: black 40 frames -> venetian-blind reveal of the background (odd rows from top, even rows from bottom, 2 rows/iteration, 4 rows/frame) -> main loop (Counter 0..).
- Bobs: three Herbies walk in (start x=320, 1 px/frame, pauses 0/100/160 frames), hammer at x=550/510/470 (screen x 166/126/86), stone rows are revealed at Counter 365..436 in S_ORDER (36 rows, 1 per frame pair), they leave via the jump arcs; at Counter 800 BobList = bob4 (Herby on the vine, one Animcoord entry per frame, image 24 when x==378).
- Vine = hardware sprite 4 (3 px wide, colours 25-27), x = bob4.x-242 (HSTART), VSTART=40, VSTOP=min(y+59,160).
- Copper: COLOR00=$222 from window top, COLOR29 sky gradient ($f..$3 down the screen), COLOR31=$950 from line $76 (scroller text colour), hires 1-plane region from line 264 with COLOR01 gradient for the copyright text.
- Scroller (Counter >= 900): 160x20x5 buffer, scrolled 3 px per frame, a new 8-px glyph (font 10 bytes/char, OR-ed in all 5 planes at x=128) every 2nd frame, pause command (-1,n); displayed through the 144x20 oval mask at screen (80,62), buffer x = window x - 15. Text loops at the 0 terminator.
- Music: song A starts at Counter 466, song B at 1051, ends with fade at Counter 10420 (all as in the source). Note: music is rendered audio (port/assets/intro2/sound), not the live player.
- Source text/palette is the 1995 version ('(c) 1988-95 by René Straub', credits scroller); the screenshots in docs/screenshots/intro2 are from an older release (scroller 'PRESENTS CRACK', '(c) by Rene Straub 1988').
