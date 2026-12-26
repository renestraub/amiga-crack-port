# game.s – first look (1995 source, 10363 lines)

## Program flow
Main -> OpenScr, InitCopper2, InitTask, LoadHiScore -> loop: Menu (returns 'HISC' / 'EDIT' / start game)
Start: vol1=60, Score=0, Lives=2 -> LoadScr, LoadStage, InitCopper, InitMouse, BuildLevel, ClearBonus, ClearSpr, install MainIntStruct (50 Hz interrupt server).
Interrupt (MainInt): MouseHandler, MoveSpr (ball movement), ColorCycle1, Soundi (sound channel timeouts).
Main loop Haupt: WaitTOF, DrawSchlaeger, HandleSchlaeger, Flash, DoLaser, CheckColl (sprite collision -> Zitter + sound), MoveShoot, MoveFSpr/MoveF2Spr (falling bonus sprites), DoLoch, MakeBlitz, MakeLives, AllesGeloescht (level cleared -> NextLevel), Explosion (Power > 240), power gauge.
Keys: cursor l/r = volume, Help = pause, $75 = exit, $35/$37 = cheat next/prev level. Modes: demo, two-player/Battle. Paddle states: 4 normal, 5 laser.
Level cleared: NextLevel stops interrupt, plays Harve sample on all 4 channels, picks next stage/background. Coconut bonus game: CCNut (line 7445).
End: DoHiScore (3904).

## Resources
| File | Size | Used for | Status |
|---|---|---|---|
| amiga/data/Gfx/Rahmen.1995 | 40064 | play-field frame, Screen1 (6 planes 40x200); the folder's 1995 version with its palette, read by no tool (the released frame, used by the ports: `Gfx/Rahmen`, from the disk; an IFF copy `Rahmen.iff` was removed 2026-12-06, in the git history) | PNG exists |
| amiga/data/Gfx/Back | 40000 | paddle + brick graphics, Screen2 | to convert |
| amiga/data/Gfx/BackPic1..8 | 25284 crunched / 23552 | level backgrounds (Decruncher), palette from plane-6 data | removed on v2 (2026-12-26) |
| amiga/data/Stages/Stage_A..M | 6144 | level data -> HtoZ -> 11x16 block map (low 5 bits = block type) | to decode |
| amiga/data/Datas/Bahn | 5120 | ball flight path tables Bahn1..10 | to decode |
| amiga/data/Datas/Hiscore | 1536 | high-score list | trivial |
| amiga/data/Gfx/HiPic, HiBobs | 18944 / 29696 | high-score screen (Decru) | HiBobs = Herby frames |
| amiga/data/Gfx/MenuGfx | 40448 | menu picture (Decru), palette at +$c800, menu sprites | PNG exists |
| amiga/data/Gfx/CCNGfx, CCNBobs, CCNDigits | 51200 / 45568 / 512 | Coconut game background, bobs (26*4788+7*1680+5*384), digits | to slice |
| amiga/data/Sound/SoundFX | 67584 | sample bank (below) | to convert to WAV |
| amiga/data/Sound/CCNFx | 4096 | coconut game samples | to convert |
| Music (amiga/data/Sound/Music, recovered from the ADF) | 112640 | tracker player + songs, loaded at $20000 | music calls are commented out in this source |

SoundFX layout (in order): BallStein 4764, BallHolz 2332, BallStock 5024, StockZerfall 7852, Schuss 7984, SpritePlopp 8434, ScoreSound 2626, Harve 26978, NussFangen 1590 (bytes, 8-bit signed, Paula).
Playback: SoundOn=BallStein (p180), SoundOn2=BallHolz (ch1), SoundOn3=BallStock, SoundOn4/5/6=SpritePlopp (p180/250/120), SoundOn7=Harve (p170), Schuss for laser (line 897), StockZerfall for paddle destruction (Explosion, 3716), ScoreSound at 1672.
Ball/brick/paddle hit sounds are triggered from collision code (5992, 6169, 6191), bonus pick-up at 2707-3139.

## Not needed for the port
OpenTrd/LoadGame/Protect/InitTask (disk code), old disk offsets, Test_File. constr.s / Constr_Pic belong to the Construction editor.

## Open questions
- Music is disabled in the 1995 source; the 1988 release played it. Decide whether to use Music.raw songs in-game.
- Exact brick types / bonus meanings still to be read from DrawBlock (3543), CheckBlock (6089), SetBlockCols (3194).
- Ball physics: MoveSpr (1103+) with Bahn tables, paddle reflection in CheckBlock/schlaeger code.

## amiga/data/Gfx/Back layout (verified from blit code; `tools/convert/slice_back.py` -> `build/previews/back/`)
Sheet is 320x200, 5 bitplanes (8000 bytes each). Cookie-cut (minterm $fca) uses the mask from plane 0 only.
- Bricks: 16x8 at x=16*type, y=0 (`DrawBlock`; type 0 = erase from background copy in Screen3). 1-6 normal (green = palette placeholder, colours set per level by `SetBlockCols`), 7 grey stone (flashes, see `CreateFlash`), 8 flashing type, 9 = bonus/special brick (types >8 clamp to 9).
- Flash/hit frames: 16x8 at x=176+16*n, y=0 (`DrawFlash`), n=1..8; frames 1-6 show the arrows moving outwards.
- Second row y=8, x=16*n: green bricks with white arrows (`brickanim_n`); the code that uses it is not located yet.
- Life icon 16x8 at x=160,y=0, mask at x=176 (`DrawLive`).
- Paddles: size s=0..5 (s=4 normal, s=5 laser), 48x8 at x=48*s, y=26; mask at y=34 (same x); shadow shape at y=16 (plane 0 only), drawn into Screen1 plane 6 (the EHB/half-bright plane) 3 rows below the paddle. Laser cannon end pieces 32x16 at (96,42) and (160,42).
- Paddle explosion: 15 frames 48x16 (`expltable`: byte offsets 2280.. -> y=57/81/105, x step 48), mask 72 rows below each frame; 18 steps in total (last 3 = empty frame at x=240,y=105).
- Hole ("Loch", `DrawLoch`): 11 frames 48x7 at x=272, y=42+8*n (frame 0 = the closed border), blitted to the top border at x=96, y=0 (see "Enemies").
- Drops (`MakeBlitz`, confirmed by screenshot 015): two drops fall vertically in the openings at the bottom left/right edge of the playfield. Texture column at x=288 (left) / x=304 (right), y=131..178, scrolled by `lcnt` (0..32) through a 15-row window; masks 16x16 at (0,43) left / (16,43) right. Exported as `drop_tex_*`, `drop_mask_*`.
- Lives are shown as small paddles (`live_icon`) at the bottom right of the playfield, right-aligned, 16 px apart (`DrawLive`, Screen1+40*192+24, minus 2*lives bytes).

## Enemies (`DoLoch`, `DrawLoch`, `MoveF2Spr`, `CheckColl`; ported 2026-11-26, HTML + Rust)
One player only (Battle: `Sp5` and the bombs `fspr3` are not ported). Main loop order: CheckColl, MoveShoot, MoveFSpr, MoveF2Spr, DoLoch, MakeBlitz; none of them runs during `WaitStart` (Paused=3) or a held ball (`WaitBall`).
- **Hole**: with no enemy (`Away`=0) and the hole closed (`LochDir`=0), `(Rnd&$7f)=4` and then `(Rnd&3)=0` opens it (about once per 512 frames = 10 s). `LochCnt` runs 0..10..0, one step per frame; each step blits hole frame `LochCnt` (48x7, Back sheet x=272, y=42+8n) to `Screen1+13`. The blitter ignores bit 0 of the address, so it lands at byte 12 = x 96 (frame 0 is pixel-identical to the border there). The hole stays in the screen bitmap: a level change only redraws the picture (`CopyPic`) and the bricks, not the border.
- **Start**: when `LochCnt` is 10 at the start of `DoLoch`: path k = `Rnd&15` (`Bahnen_tabelle`: Bahn1..10, the 5120 bytes of `Datas/Bahn` loaded to consecutive buffers), type = `Bahnen_tabelle2[k]` list (b9: sp1 sp2 sp8 sp8 sp1 sp2 sp2 sp8, b10: sp3 sp3 sp6 sp3 sp6 sp6 sp3 sp6) entry `Rnd&7`. Header words: ytest1, ytest2, height, colour 21, colour 22, hstart (122), vstart (16..30), Speed. Colours 21/22 are written into `fsprcol` of the copper list - these are also picture colours (`CopyPic` writes the picture palette to colours 0-7, 16-30), so the background changes colour until the next level. Colour 23 is the picture colour.
- **Sprite**: hardware sprite 2 (`fspr2`, colours 21..23), same position bytes as the ball (screen x = 2*hstart-129, y = vstart-44), clipped by the display window.
- **Move** (`MoveF2Spr`, `Dan`): f2cnt += 2; vstart >= 240 -> gone (`Away`=0); else add the difference of path points (x,y bytes) f2cnt and f2cnt+2, hstart clamped to 76..161. All 10 paths reach vstart 240 inside their own data (path 10 = straight down). Animation: on the first move (`Shapi`) and then every `Speed` frames the next entry of the frame list (wraps; Speed -1 = never). The frame is copied into the sprite only when the list entry differs from `oldshap`, so on the start frame the sprite still holds the last copied frame (only visible for the man, sp6: vstart 16 + 42 rows reaches line 44).
- **Paddle**: ytest1 < vstart <= ytest2 and hstart over the paddle (same test as the falling bonus, then MousX2): PowerSoll +30, enemy gone, `SoundOn6` (SpritePlopp, period 120, 8 frames), `ClearBonus`. Also in the demo.
- **Ball** (`CheckColl`): CLXDAT bit 9 = sprites 0/1 against 2/3 (CLXCON = $f208 in the copper list enables the odd sprites), so both balls collide. `Zitter`: both balls get dx,dy from `shake_table[Rnd&7]` (dy always up), `SoundOn4` (SpritePlopp, period 180, 15 frames), enemy gone. Ports: pixel overlap of ball and enemy at the positions of the frame just shown, applied after the ball moved (the hardware latch is read once per main loop).
- `Explosion` removes the enemy sprite (Away stays set), `WaitStart` and `NextLevel` clear `Away` (`ClearSpr`). LochCnt/LochDir are never reset.
- Shipped ADF vs 1995 source: all tables, frame lists, frame data and header values are identical except the colours (ADF: sp1 $a75/$ca8, sp2 $aaa/$666, sp3 $aaa/$a75, sp6 $555/$a75, sp8 $aaa/$666; source: $c97/$fca, $ccc/$888, $ccc/$c97, $777/$c97, $ccc/$888). Since 2026-12-05 the ports use the shipped colours (René: "Shipped disk"; `SHIPPED_ENEMY_COLOURS` in `tools/assets/make_game.py`, which checks the source values).
- Not ported: Battle bombs (`fspr3`: +40 power at the bottom, +50 when shot), `Sp5`; `Rnd` is hardware noise, the two calls of one frame are correlated in the original, the ports use independent LCG values.

## In-game hardware sprites (`tools/convert/slice_sprites.py` -> `converted/sprites/`: one indexed PNG sheet per set, `sprites.json`)
Sprite line = 2 words (A, B), colour = A + 2*B, 16 px wide. Slots (InitCopper): spr0 `sprite1` (ball), spr1 `sprite2` (2nd ball), spr2 `fspr2` (enemy), spr3 `fspr3` (bomb), spr6 `shoot1` (laser shot), spr7 `fspr1` (bonus). Colours: ball 17-19 = $ddd/$aaa/$113; enemies 21-23 (set per enemy type by `DoLoch`, colour 23 = $640); spr6/7 29-31 = $a71/$d93/$fff ($1be is copper-cycled per line).
- `balls` (`sprite1`, `sprite2`): 8 rows (6 px ball). `shot` (laser). `bomb`: brown diamond dropped by enemies in Battle mode.
- `bonus` (`fspr1`, `fs2`..`fs11`): falling bonus, 11 frames (`fcounter` 0..10 ping-pong) of a white ring turning edge-on and back.
- Enemies (flying enemies) come out of the top gate (`DoLoch`), fly along a `amiga/data/Datas/Bahn` path (`Bahnen_tabelle`) and are chosen from `Bahnen_tabelle2` (lists b9/b10 -> sp1..sp8): `blatt` 1-6 (leaf, 20 rows, ping-pong), `crack` 1-29 (the letters C,R,A,C,K turning around, 16 rows, from the game font), `lanze` (spear, 33 rows), `gkugel`, `kugel` (balls), `man` 1-2 (Herby on a liane, 42 rows), `rotate` 1-10 (red ring, Battle mode only). Per-struct values: ytest1/ytest2 (hit window), height, colours, start x/y, animation speed.
- Note: `Sprites.i` (included at game.s line 8473) was missing in the project; the frame data was recovered from `_backup/disk1/game.S` into `amiga/source/Sprites.i`.
- Checked (René): R and A upside down is correct - the original sprite sheet `_backup/disk3/Sprites` shows CRACK rotating around the horizontal axis, the back side of the coin shows the letters upside down. The frames in `Sprites.i` match.

## Main menu (`tools/convert/render_menu.py` -> `build/previews/menu/`)
- Picture: `amiga/data/Gfx/MenuGfx` (crunched, 5 planes 320x256 + 32-colour palette at +$c800). The text of all menu items is part of the picture.
- Background gradient (blue -> purple -> red -> orange) is colour 13 changed by the copper list `copperl3` every 4 lines (all copper events in `menu_copper.json`). The ground below the gradient is colour 13 = palette value again.
- Item highlighting is copper too: each text row band uses colour 26 (`much`..`much5`), the STAGE text colour 27 (`stagecol`), MOUSE/JOYSTICK/ON/OFF colours 28-31. Dark = $965, selected/active = $ECA. MousePos 0..6 = EDITOR, ONE PLAYER, TWO PLAYER, BATTLE MODE, ... STAGE.
- Stage letter: hardware sprite 4 (colour 27), built by `Printl` from the game font `Font` (8x7 pixel glyphs, 10 bytes per char from ASCII 32, rows 1-7), every pixel doubled in x and y -> 16x14 sprite at x=239, y=79. Exported: `stage_letter_A..M.png`, `font_8x7.png` (all 59 glyphs ' '..'Z'), `menu_preview.png` (composite, ONE PLAYER selected, mouse, coconut on).
- The cavemen, their hands and the title are part of the picture (confirmed by the author); the stage letter is the only sprite in the menu.
- Menu music/sound calls are commented out in this source.

## Sound
- In-game music = the same two songs as in intro 2 (confirmed by the author): `build/assets/intro2/sound/music_songA|B.mp3`. The calls in this 1995 source are commented out, the port should play them.
- `amiga/data/Sound/SoundFX` sample bank converted to `converted/sound/*.wav` (8-bit mono, rate = 3546895/period, mostly period 180 = 19705 Hz; Harve 170). Lengths as in the table above (they match the word counts used by the SoundOn routines).

## Stages N and O
The stage selector in the menu goes from A to O. Stage_N and Stage_O exist in the ADF right after Stage_M (blocks 1603 and 1615, 12 blocks each, just before SoundFX); `extract_disk.py` extracts them to `build/work/disk/Stage_N.raw|Stage_O.raw` (recovered into `amiga/data/Stages/`). Stage_H..O are byte-identical copies of Stage_A (md5 df05cbd1), i.e. only A-G are distinct levels.

## Menu port (`port/web/menu/index.html`, assets by `tools/assets/make_menu.py`)
Picture + copper gradient + highlighting + stage letter sprite as described above. Input as in the original: relative vertical mouse movement in 8 zones (original 32 counts, port 80 px per zone, constant ZONE) (zone 7 -> 6; pointer lock after the first click), left/right click starts (points 0-3), toggles (4, 5) or changes the stage (6, with the 5-frame start delay speeding up to 1). Extra: arrow keys select, Enter starts, SPACE = high score. The result is reported via `postMessage` / the status line as {menu, stage, player2, coconut}. Not ported yet: idle timer (4800 frames -> hiscore/demo), ESC fast exit, music. Exit wipe (`DelScrLine`, ported): the stage sprite is removed, then 128 iterations clear (all 5 planes, colour 0) one even line from the top (0,2,4..254) and one odd line from the bottom (255,253..1) per iteration, with one WaitTOF per 2 iterations = 64 frames = 1.28 s; the result is only returned afterwards (ESC `FastExit` skips it).

## Level format - verified with screenshots 015, 019, 020, 021
Stage file = 32 levels x 190 bytes (+64 bytes junk). Level = word 'hits' (editor setting, unused by the game) + 6 colour words (brick types 1-6, $0RGB) + grid 16 rows x 11 columns (byte = row*11+col). Grid byte: low 5 bits = type (0 empty, 1-6 coloured, 7 grey stone, 8 flash, >=9 hidden bonus, drawn like 9), upper 3 bits = hit count of stone bricks.
- The ports keep the levels as level JSON (v2, 2026-12-24): `converted/stages/Stage_A..O.json` (made from
  `amiga/data/Stages` by `copy_data.py`), `art/demo_level.json`, `tools/assets/test_levels/*.json`; one grid row per
  line, a cell = `.`, `1`..`6`, `X` (8), `G<n>` (7, n hits), `B<n>` (9..17) or `#hh`; `hits` and the 64 bytes after the
  levels (`tail`) are kept, so `tools/assets/make_game.py` builds the same bytes (`tools/assets/levels.py`).
- 015/021 = amiga/data/Stages/Stage_A level 1 (stone design, 5 columns, bonus brick type 14 at column 6 of the top row) - matches.
- 020 = Stage_C level 1 (checkerboard orange/green) - matches.
- 019 = the original Stage_A level 1 from the ADF (6 full rows of types 4,4,1,1,3,3) - matches.
- Stage files differ between sources: the `Stage_A` of the 1995 folder was the filler level set (md5 df05cb = `Stage_H`..`_O`: Stage A with another level 1); the original Stage_A (md5 65cbf7, from the ADF) is in `amiga/data/Stages/` since 2026-11-25. B-E are identical everywhere. F and G in the folder (Feb 1995) are newer than the ADF (where F, G, H-O are the template). Template = stone design on all 32 levels.
- So the real level set is: Stage A from the ADF, B-E, and F, G from the folder; H-O are filler (Stage A with another level 1).

## Game screen composition (`tools/convert/render_game.py` -> preview PNG, by default in the temp folder)
Reproduces `LoadScr`/`CopyPic`/`BuildLevel`/`DrawBlock`/`Shadow`/`DrawSchlaeger`/`Print` and the copper list `copperl`:
- Screen1 = 320x200, 6 bitplanes (EHB: plane 6 = shadow plane, shadow pixels show the colour at half brightness). Planes 0-4 = `Rahmen` (frame + HUD).
- Background picture `BackPic1..8` (removed on v2 2026-12-26; the preview has none now; 208x194, 5 planes, palette 32 words at the end) copied to x=16,y=6 after clearing 2 rows (rows 1-2, bytes 2-23) and masking bits 6/5 of byte 2 of every row. Its palette supplies colours 0-7 and 16-30; colours 8-13 come from the level header (brick types 1-6); 14/15/31 from the copper list. Which BackPic is used follows `piccounter` (incremented with every level loaded, wraps 8 -> 1).
- Bricks: Back x=16*type,y=0 blitted to x=32+16*col, y=7+8*row. Shadows: exact port of `Shadow`/`ShadowAll` (plane 6 word/byte masks). Paddle at x=32+MousX, y=179 (size 4 = 48 px; cookie cut with mask at y+8 rows in Back; shadow from Back y=16 into plane 6, 3 rows lower). Lives: icon at x=192-16*i, y=192.
- HUD digits are the 8x10 `Font` glyphs written into all 5 planes (colour 31), copper changes colour 31 (digits) and colour 5 (power gauge) per line. Positions: points 1876, level 3711, place 3717, score 5556, hiscore 7396 (byte offsets in Screen1, rightmost digit).
- Verified against screenshots 019/020/021 (removed on v2 with the pictures they showed): brick layout, colours, shadows, HUD and gauge match; backgrounds differ only because of the piccounter state.

## Copper colour cycling (`port/web/game/cycle_demo.html`, old experiment)
`ColorCycle1` (called from MainInt at 50 Hz) writes 9 values from `cyclelist1` into the colour-5 copper entries at the bottom (lines $e0-$e8, the small bar at the lower left) and 23 values from `cyclelist2` into the colour-31 entries (the digit colour, $2e..$c8 lines). Pointers `c1cnt`/`c2cnt` count down by 2 (reset 178/182), so the colours run as a moving rainbow. Note: cyclelist1's end label is directly followed by cyclelist2 in memory, so the wrap reads one word of cyclelist2 (ported exactly). The power gauge (colour 5, `Powerturm`, lines $2e-$c8) is static in this demo.

## Hall of fame screen (DoHiScore / ListScore, ported in port/web/hiscore)
- Data: `amiga/data/Datas/Hiscore` = 1536 bytes = 128 entries x 12 bytes (8 name chars + 32-bit big-endian score); 100 are used (`max_entry`), 99 are shown. The score is displayed as 5 digits + a fixed '0' (9900 -> 099000). René's screenshot 023 matches the ADF original `Hiscore` (`build/work/disk/Hiscore.raw` after `extract_disk.py`) (AXXESS, D.M.A. ...); the folder's `amiga/data/Datas/Hiscore` is a 1995 working copy with test names.
- Picture: `amiga/data/Gfx/HiPic` (decrunched 43584 bytes) = mask 22x160 bytes | 5 planes 320x200 | 32-word palette. `DoPic` copies the palette into the copper list (`CopCol5`), the mask to Page3 and the planes to Page1 (48-byte rows, display starts at +8).
- Text page (Page4): 22 bytes wide, 8x10 `Font` bytes. Rows: 'HALL OF FAME' row 40 col 5; entry k (1..99) at row 70+12(k-1): number col 2, name col 5, score col 14; hidden credits (HUAText) from row 1400.
- `CopyToPic`: blitter cookie-cut into planes 3 and 4 of the window x=144..319, y=13..172: D = mask ? text : picture. So text pixels = colour 24 (planes 3+4 set) and the beam of the picture hides text through the mask. Colour 24 follows a copper gradient (every 4 lines), colour 20 changes too.
- Scrolling: `MouseHandler` with `FromList` reads the vertical mouse counter into `imgX`; `ListcNT2 = imgX*66` bytes = 3 rows per count, limited to $6408 (HELP key + right button: $81f0, shows the credits). The list closes on left button, ESC or after 1000 idle frames.
- Herby on the left: the sign text is printed with `PrintName` (plane 3, x=40, y=41); the screenshot shows ' CRACK  '. The eyes (8x4 px at x=72, y=25) blink when `Rnd` returns 0 (CloseEye: colour 12 for 5 frames). Name entry: see the next section.


## New high score (DoHiScore, ShowScore, GetName)
- `GetPosition(Score)`: first entry whose score is not greater than the new one (1..100); 0 or 100 = not in the list (99 shown). `ListcNT=(pos-1)*264` scrolls so the new row sits at window y=70 (screen y=83). `InsertScore` shifts the list down and inserts '........' + score; `LoadAll` writes 8 spaces (`OverWrite`) at row 58+pos*12, col 5. Cheat mode or demo: no entry.
- HiBobs.dec = 25 frames of 3456 bytes (5 planes + mask, each plane 8 bytes x 72 rows); frames 0..22 used. Blit: cookie-cut D=mask?img:dest over 5 planes, 4 words wide, shift = x&15 (right edge clipped), page is 48 bytes wide, screen = page x - 64.
- `Bob1`: starts x=0 (off screen), y=64, delay 4 frames per anim step, moves 1 px/frame towards `AnimCoord1` (244,64) with `AnimSeq1` (walk 13 frames x4, then 0..7,13,14). Per vblank: DrawBobs (restore, copy the sign name, draw, animation step), then MoveBobs. Interrupt `HiscoreInt` also blinks the eye.
- DrawBobs also copies plane 3 of the sign (10 rows x 10 bytes at page byte 12, y=41) into planes 3+4 at page byte 30, y=83, i.e. the typed name appears live in the new list row (colour 24).
- `GetName`: only starts when Herby x==244. Keys through `CodeTabelle` (raw code -> A-Z 0-9 - = . ? space; $FF backspace, $FD enter). Any valid key switches Herby to `AnimSeq2` (chisel, frames 14..18). Max 8 chars (extra ignored); backspace writes ',' (44, not '.'). `AMIGA 88` becomes ' CRACK  ' and sets `Cheat`.
- After Enter: wait 51 frames, `AnimSeq3`/`AnimCoord3` (Herby jumps off to the right on an arc, 55 positions, frames 19..22), wait 76 frames, then `ListScore` with `NoPrint` (no bobs): normal list at the new position, then `SaveHiScore`.
- Port: `port/web/hiscore/index.html`, `tools/assets/make_hiscore.py` (embeds HiBobs frames 0..22 and parses the Anim tables from game.s).
