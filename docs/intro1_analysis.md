# Intro 1 – Linel logo (`amiga/source/intro1.S`, 1771 lines)

Screenshots: `docs/screenshots/intro1/000-004.png`.

## What the player sees (matches the screenshots)
1. Dark screen, a large magenta/pink calligraphic **"L"** (Linel) is already drawn (`Intro1_Gfx`, 512x230, 5 planes). The text line "© 1988 by LINEL Switzerland" sits bottom right (the 1995 source prints "© 1988-95 by René Straub" instead – the screenshots show the original disk version; in them the line was replaced on 2026-12-22 by intro 2's "(c) by Rene Straub 1988", copied from `docs/screenshots/intro2/007.png`).
2. **Sparkle stars** (a hardware sprite, 25 lines high, 9 animation phases) flash one after another on points of the L at fixed frames: 10, 40, 80, 100, 120, 190, 210, 230, 280 (`Starlist`: frame, x, y).
3. Around frame ~50 a **Herby Stone bob** (Intro1_Bobs, 96x72) pushes the **"LinEL" logo bob** (172x50) in from the left edge. Herby cycles through walk frames 0-12 five times, then a push/stop sequence (frames 13-15).
4. At frame 332 (or mouse button) the main loop ends, the word **"PRESENTS"** fades in (`FadeInLogo`, 10 colour steps, `c5` table), 2 s delay (`ShortDelay`), wait max 250 frames or left mouse button, then all 32 colours fade to $222 (`FadeOut`, 25 steps) and the program exits. Total about 15 s with the default waits (30 + 331 + 10 + 100 + 250 + 25 frames at 50 Hz); a mouse click shortens the wait phases.

## Program flow
`Main` → open libs (dos/graphics/intuition) → open dummy screen/window (takes over OS) → `LoadView(NULL)`, Topaz-8 prefs → print copyright text with `Text()` into 100x20 1-plane bitmap (`page3`, own copper section `plane2/plane4`) → load + ByteKiller-decrunch `amiga/data/Gfx/Intro1_Bobs` (to `bobs2`/`bobs`) and `amiga/data/Gfx/Intro1_Gfx` (to `page1`) → `InitBobList`, `SetPages` (bitplane pointers into copper list) → fade the L in over 15 steps (`o1` colour table, 8 colours each) → install VBlank copper interrupt (`AddIntServer`, INTB_COPER via `$009c`) → wait for `endit` → fade/exit, restore original copper list and view.

## Per-frame work (`VBlankInt`)
- `Cnt++`; start a star when `Cnt >= Starlist.frame` (writes sprite header x/y), advance star phase every 2 frames.
- `Cnt == 332` or mouse button → `endit=1`.
- else `SetPages` → `DrawBobs` → `MoveBobs`.

## Bob engine ("Bob Master Routine (c) 1987 by Chris")
Blitter based, single buffered with background save:
- 72-byte bob structure: next, width/height (px), x/y, old x/y (2x), image number, BltSize, modulo, save buffers, plane length, mask offset, anim speed/counter/offset, anim list (`animseq`, -1 = restart, -3 = stop), move list, pause, move speed/counter, dx/dy.
- Draw order: restore old backgrounds in reverse bob order (A→D copy `$9f0`), then for each bob save background, then cookie-cut (`BltCon0 = $0fca | shift`: D = A·B + ¬A·C; A=mask, B=bob, C=background) into every bitplane.
- Bob image = 5 planes + 1 mask plane: Herby frame = 12 bytes x 72 lines x 6 = **5184 bytes (`BobLen`)**, 16 frames at `bobs` (82944 bytes); logo = 22 bytes x 50 x 6 = 6600 bytes at `bobs2` (image no. 16).
- Move lists: pairs (x,y) = target, -1,n = pause n ticks, -2,x,y = jump. `animcoord1 = pause 53, then to (563,10)`; `animcoord2 = to (616,10)` (x in 512 px page coordinates, y=10 = `YPos`).

## Graphics / hardware used
- Playfield: 512 px wide (`PageWidth` 64 bytes) x 230, 5 planes, 32 colours; copper list `copperl` with DIWSTRT/DDFSTRT, bitplane pointers (`BitmapPtr`), colour fades done by rewriting colour words in the copper list (`fadecol`, `prescol`) plus the text section.
- Sprite 0 = sparkle star (`Star`, `stern0..7`), others point to `DummySprite`.
- Files: `amiga/data/Gfx/Intro1_Bobs` (ByteKiller, end pointer +21900), `amiga/data/Gfx/Intro1_Gfx` (ByteKiller, +7484). Decoded with `tools/convert/adf_decode_gfx.py` (`Intro1_Bobs.dec` 89544 bytes, `Intro1_Gfx.dec` 73600 bytes).

## Porting notes (macOS/iOS)
- Replace blitter with CPU/GPU sprite drawing; no background save needed – redraw the scene each frame from the original image, draw bobs with alpha from the mask plane.
- Needed assets: decoded `Intro1_Gfx` (palette = `ColorMap` and fade tables from the source), Herby frames 0-15 + logo from `Intro1_Bobs.dec`, star sprite frames `stern0-7` (16x25, 2 bitplanes, from source tables).
- Timing: 50 Hz PAL frame counter; the whole intro can be reimplemented as a frame-indexed timeline (stars at the frames above, bobs per move lists, end at 332 + fades).
- Skip: library/screen/prefs handling, `LoadView`, interrupt server, `LoadFile`, decruncher (convert assets offline).
- Open points: exact x origin mapping of the bobs to the visible screen (copper `DDFSTRT` / `DIWSTRT`, 320 px window of the 512 px page – screenshots show the pair arriving from the left edge at the top left); palette of the L comes from `ColorMap` (`$0182…`) and `o1` fade table.

## Resolution: why 512x230 and not 320x256?
Three different sizes are involved (they are independent on the Amiga):
- **Bitmap in memory:** 512 x 230, 5 planes (64 bytes per line, `PageWidth`/`PageHeight`).
- **Fetched by the display hardware:** `DDFSTRT=$30`, `DDFSTOP=$dc` = 22 words = 352 px per line; modulo `$108/$10a = 20` bytes (22*2 + 20 = 64). Bitplane pointers start 20 bytes (160 px) into each line (`page1+n*PageSize+20`).
- **Visible window:** `DIWSTRT=$3881`, `DIWSTOP=$16c1` = 320 px wide (H 129..449), 222 lines (V 56..278). The standard PAL lores frame is 320 x 256; this intro simply uses 320 x 222 inside it.
The extra width is deliberate: bob x coordinates (352 -> 563/616) are larger than 512, so the blitter writes past the end of a line and wraps to the left edge of the next line. This is why Herby and the logo seem to slide in from the left edge (screenshot 2) – a cheap way to get an off-screen entry. (Inference from the code + screenshots; to be confirmed when the animation is reimplemented.)
For the port: use a 320 x 222 viewport, bob positions `x mod 512` (minus nothing, since the +20 byte offset is the origin), `y + (x div 512)`.

## Verified geometry (from the screenshots)
- Screenshots are 4x a ~356 x 284 frame. Frame (0,0) = bitmap pixel (154,-30); bob positions: bitmap x = (160 + x) mod 512, row = y + (160 + x) div 512 (wrap-around), sprite stars: frame x = 2*x - 107, y = y - 26.
- Bob timeline: logo moves 1 px/frame from x=352 starting at frame 1; Herby waits 53 frames, then moves 1 px/frame from x=352; both arrive at frame ~264 (logo 616, Herby 563). Herby animation = 4 frames per image: 66 walk images (264 frames), then push images 13,13,14,14,15,15,14,14,13,13, finally image 1.

## HTML/JS version
`port/web/intro1/index.html` (assets by `tools/assets/make_intro1.py`; `make web-run PAGE=intro1`). Palette-indexed rendering with the original colour fades.

## Copyright text font
The text is printed with `Text()` in Topaz 8 into a **hires** (640 px) 1-plane bitmap, so each glyph is 8x8 hires pixels = 4 lores pixels wide. The HTML version draws it on a second canvas at double horizontal resolution (712 px) with real bitmap glyphs. The glyphs for "© 1988 by LINEL Switzerland" were extracted pixel-exact from `docs/screenshots/intro1/000.png` (hires pixel = 2 x 4 screenshot pixels, text origin hires x=465, line 242); `-`, `5`, `R`, `é`, `u` (only needed for the 1995 text) are hand-drawn in the same style and should be checked against a real Topaz 8 screenshot. Colour per text line comes from the copper list (colour 1 changes each line, pale blue-white to blue).
