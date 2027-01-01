/* Crack game core in C (prototype, branch c-core): the game screen logic of the former Rust port/rust/crack-core/src/game.rs,
 * function by function (names follow game.rs / port/web/game/game_demo.html / game.s).
 *
 * Portable C99 without system headers, no malloc, no floating point: compiles with the host compiler (desktop,
 * iOS, tests) and with vbcc for the Amiga (68000). The core draws no pixels; it keeps the display model
 * (brick grid, flash frames, sprite positions, power tower colours, hole frame, counters) and reports sound
 * events. A platform renders the model (software renderer or the Amiga custom chips).
 *
 * Int sizes: char 8, short 16, int 32 bits (true for the Mac/iOS compilers and for vbcc m68k). */
#ifndef CG_GAME_H
#define CG_GAME_H

/* v2: stages A..E of the original only; its menu offers A..O, but on its disk F..O are copies of one template (the 1995
 * folder's F and G were never shipped; René 2026-12-29). v2 (René 2027-01-01): F = the start stage
 * (art/stages/stage_start.json, stages/Start.raw), 16 levels with their own enemies */
#define CG_STAGES 6
#define CG_STAGE_LAST ('A' + CG_STAGES - 1)
/* v2: background pictures, shown in turn (the original: 8); tools/assets/make_game.py PICS */
#define CG_PICS 12
#define CG_NEXT_PIC(n) ((n) >= CG_PICS ? 1 : (n) + 1)

typedef signed char cg_s8;
typedef unsigned char cg_u8;
typedef short cg_s16;
typedef unsigned short cg_u16;
typedef int cg_s32;
typedef unsigned int cg_u32;

/* The byte order of the target: CG_BIG_ENDIAN 1 (the 68000) or 0 (the Mac, iOS: little-endian). GCC and Clang
 * give it with __BYTE_ORDER__; vbcc has no such macro (only __M68K__, the 68000 is big-endian). Unknown: 0, the
 * byte-wise code (correct on any target). -DCG_BIG_ENDIAN=0/1 overrides it. */
#ifndef CG_BIG_ENDIAN
#if defined(__BYTE_ORDER__) && defined(__ORDER_BIG_ENDIAN__)
#define CG_BIG_ENDIAN (__BYTE_ORDER__ == __ORDER_BIG_ENDIAN__)
#elif defined(__M68K__) || defined(__mc68000__) || defined(__BIG_ENDIAN__)
#define CG_BIG_ENDIAN 1
#else
#define CG_BIG_ENDIAN 0
#endif
#endif

/* game data, provided by the platform (files of build/assets/game) */
typedef struct {
    const cg_u8 *stages[CG_STAGES]; /* Stage_A..E.raw, Start.raw: 32 levels x 190 bytes (+64; cg_stage_levels) */
    const cg_u8 *demo;       /* v2: stages/Demo.raw, the level the demo plays (190 bytes; 0 = the stage's level) */
    const cg_u8 *bahn;       /* bin/Bahn.raw: enemy flight paths */
    const cg_u8 *enemy;      /* bin/enemy.bin: enemy types and frames (see make_game.py) */
    const cg_s32 *hiscore;   /* 100 scores (score / 10) of the hall of fame, best first */
} CgAssets;

typedef struct {
    char stage;       /* 'A'..CG_STAGE_LAST */
    cg_s32 level;     /* 1..32 (the stage's levels, cg_stage_levels) */
    cg_s32 pic;       /* 1..8 */
    cg_u32 seed;
    cg_u8 cheat, demo;   /* v2: no coconut game (the original: coconut switch, LGameCnt start) */
    cg_u8 difficulty;    /* v2: CG_DIFF_* (the menu's DIFFICULTY); out of range = NORMAL */
    cg_u8 bonus_s;       /* v2, for tests: seconds of a timed bonus, 1..59; 0 = the full 60 s */
} CgOptions;

/* v2 difficulties (René 2026-12-13), set up in cg_init (cg_game.c set_difficulty):
 *   EASY   paddle size 2 (32 px; enlarged 36), ball 3.0 px per frame, auto launch after 10 s, no enemies
 *   NORMAL paddle size 3 (30 px), ball 3.0 px per frame, auto launch after 5 s, no enemies
 *   HARD   paddle size 4 (28 px), ball 3.4 px per frame, auto launch after 5 s, enemies
 * v2 enemies (CG_ENEMY2, docs/ENEMIES_V2.md): a cast per difficulty instead: EASY only the loop breaker, NORMAL the
 * friendly ones, HARD the challengers */
enum { CG_DIFF_EASY, CG_DIFF_NORMAL, CG_DIFF_HARD };

/* v2: the grey brick (type 7) shows cracks by the damage it has taken (René 2026-12-22: a new crack step on every hit, and
 * not the same crack on every brick): z[366 + cell] = the tile it is drawn with, 7 while intact, else CG_CRACK_TILE +
 * CG_CRACK_STAGES * pattern + stage - 1 (make_game.py: CG_CRACK_PATS patterns of CG_CRACK_STAGES growing stages). The
 * pattern goes by the cell and the level (column + 2 row + level, & 3: neighbours differ; no rnd()), the stage by the
 * share of its hits taken (the last one = 1 hit left); kept by brick_hit, the hits taken in z[190 + cell]. CgView.z
 * holds the hits taken in bits 5..7 of a grey cell (a change = a redraw), CgView.fade_t its tile.
 * Every hit that leaves it shows a white flash, CG_HIT_N steps of CG_HIT_F frames: the step 1..CG_HIT_N (0 = none) is in
 * fkeep[cell], the pixels of cg_hit_mask[step][y] (bit 15 - x) are colour 1 (white), as the glint of the bonus bricks. The
 * next step waits for a step in which no other brick changed (as the fade: one redraw per frame, never on top of a hit). */
#define CG_CRACK_TILE 23   /* v2 2027-01-01: 23 (was 22) with the 10th bonus symbol (18, the slow ball) */
#define CG_CRACK_PATS 4
#define CG_CRACK_STAGES 7
#define CG_HIT_N 3
#define CG_HIT_F 2
#define CG_HIT_MAX 8      /* grey bricks flashing at the same time; a hit on one more shows no flash */
extern const cg_u16 cg_hit_mask[CG_HIT_N + 1][8];
/* v2: a destroyed brick (not a row cleared by type 14: the rubble below) fades out over CG_FADE_F frames: z[542 + cell] counts down from CG_FADE_F
 * (0 = no fade); the cell is empty (z = 0) for the game. It is drawn as its tile z[366 + cell] (grey: the last stage of its crack pattern) with the pixels in cg_fade_mask[f - 1][(y + cell) & 7] (bit 15 - x set = kept;
 * f = (count + 1) >> 1 = 5..1; a random order of the pixels, the masks nest; the row shift makes the bricks differ); the rest
 * shows the picture. */
#define CG_FADE_F 10
#define CG_FADE_MAX 8     /* bricks fading at the same time; one more vanishes at once */
extern const cg_u16 cg_fade_mask[5][8];
/* v2 (René 2026-12-20, items 37 / 38): the bonus bricks (types 9..18) show a symbol (tile type + CG_BONUS_TILE), and a white glint
 * runs over one of them at a time, in the order of the cells: every brick once in CG_GLINT_PERIOD frames, the bricks spread
 * evenly, but a new glint at most every CG_GLINT_MIN frames (more than 10 bricks: the round takes longer). Its step
 * 1..CG_GLINT_N (0 = none, CG_GLINT_F frames each) is in fkeep[cell]: the pixels of cg_glint_mask[step][y] (bit 15 - x) are colour 1
 * (white). */
#define CG_BONUS_TILE 4
#define CG_BONUS_LAST 18   /* v2 (René 2027-01-01): 18 = the slow ball (was 17) */
#define CG_IS_BONUS(t) ((t) >= 9 && (t) <= CG_BONUS_LAST)
/* v2 (item 7): the falling bonus is a round coin, 16 x CG_FALL_H, with the brick's symbol: its left screen pixel (exactly over
 * the brick; the original's coin 1 px further right), its top is v - 44. It turns evenly, half a turn in CG_FALL_HALF
 * frames, from the face on (cg_fall_pic); the symbol is on both sides */
#define CG_FALL_X(fh) (2 * (fh) - 130)
#define CG_FALL_H 16
#define CG_FALL_HALF 40
/* v2 (item 3, René 2026-12-20): up to two fall at once; a coin falls at half the vertical speed the ball had at the hit, so
 * it arrives about when the ball, played meanwhile, is up at the brick again */
#define CG_FALLS 2
#define CG_LOOP_RING 32   /* v2 loop breaker: ball states kept (reflections; a power of 2) */
typedef struct {
    cg_s16 type, h, v;             /* bonus type (0 = no coin), sprite coordinates */
    cg_s16 y, dy;                  /* v and the speed per frame, in 1/64 px */
    cg_s16 t;                      /* the frame of its half turn */
} CgFall;
/* v2 (René 2026-12-23): up to three balls: ball 1 = b of CgGame, the others in xb (xballs of
 * them). Bonus 16 adds two, bonus 17 one, up to three in all; catching another bonus keeps them */
#define CG_XBALLS 2
typedef struct {
    cg_s32 x, y;                   /* the top-left screen pixel in CG_FIX units (CG_BALL_X / CG_BALL_Y: whole pixels) */
    cg_s16 vx, vy;                 /* velocity per sub-step (CgGame.ball_sub sub-steps per frame) */
    cg_u8 slow, acc, base;         /* v2: slowed by slow / 8 sub-steps per frame (acc: the eighths carried over), never
                                    * below base (several balls: 90 / 80 / 70 % speed, add_balls); low_slow in cg_game.c */
    cg_u8 dent;                    /* v2: the ball dent: the frames it still shows << 4 | the shape drawn now (CG_DENT;
                                    * ready for the Amiga's drawing: one AND, no per-frame choice). One byte: the struct
                                    * stays 16 bytes, pointer differences shifts */
} CgXBall;
/* v2 (René 2026-12-31): the ball dent, a spring. A ball reflected by a brick or the paddle (not walls or enemies) is drawn
 * squeezed for CG_DENT_T frames: 2 px, an ellipse 6 x 4 (hit on the top / bottom) or 4 x 6 (left / right), on the hit's
 * frame against the brick / paddle (CG_DENT_AT; only within its frame the contact is known), then where it is, moving
 * off; its last CG_DENT_MILD_T frames 1 px (6 x 5 / 5 x 6, shape side + CG_DENT_MILD); then round. The ellipses are the round ball less rows / columns. Only
 * drawn: nothing in the logic reads it. cg_ball_col: the ball's colours per shape (CG_DENT: 0 round, sides 1..4 the
 * squeeze, 5..8 the mild one), rows and columns from the visible ball's top-left pixel, 0xff = not the ball; cg_render.c
 * and the Amiga's game.c draw it, at cg_ball_dent_at */
enum { CG_DENT_NONE, CG_DENT_TOP, CG_DENT_BOTTOM, CG_DENT_LEFT, CG_DENT_RIGHT, CG_DENT_SIDES };
#define CG_DENT_MILD 4
#define CG_DENTS (CG_DENT_SIDES + CG_DENT_MILD)
#define CG_DENT_T 7        /* frames in all (at most 15: 4 bits) */
#define CG_DENT_MILD_T 4   /* the last ones of them: 1 px, the spring back */
/* the dent byte (CgXBall.dent): frames left << 4 | the shape; a hit sets CG_DENT_HIT(side), the frame's end counts
 * down and switches the shape (cg_game.c, dent_tick): side + CG_DENT_MILD at CG_DENT_MILD_T frames left, 0 at none */
#define CG_DENT_HIT(side) ((CG_DENT_T << 4) | (side))
#define CG_DENT_OF(d) ((d) & 15)                     /* the shape of a dent byte */
#define CG_DENT_AT_OF(d) ((d) >= (CG_DENT_T << 4))   /* the hit's frame: drawn against the brick / paddle */
#define CG_DENT(b) CG_DENT_OF((b)->dent)
#define CG_DENT_AT(b) CG_DENT_AT_OF((b)->dent)
extern const cg_u8 cg_ball_col[CG_DENTS][6][6];
void cg_ball_dent_at(int shape, int *x, int *y);   /* a dented ball's drawn position (shape != CG_DENT_NONE) */
/* v2 (René 2026-12-23): more than one laser shot in flight. Held button: a shot every CG_SHOT_GAP frames; a shot flies
 * 6 px per frame from v 226 to 52 (30 frames), so up to CG_SHOTS at once, oldest (highest) first. The Amiga shows them
 * all with sprite 6, one control word pair each down the screen (at least one line between them: 60 px here).
 * v2 (René 2027-01-01, second version; before: a stop at a heat of 250 until it cooled to 150): the laser's
 * temperature T (las_heat >> 8: 0 cold .. 255, not shown: the power tower shows only the timed bonuses) rises by
 * CG_LASER_SHOT / 256 per shot; fired nonstop at the full rate (CG_SHOT_GAP, 5 a second) it reaches CG_LASER_KNEE (192)
 * after 10 s. From there the gap between shots grows linearly with T, to CG_LASER_GAP_MAX frames at 255 (1 shot every
 * 1.5 s; laser_gap). Every frame on which it could fire but does not (button released, CG_SHOTS in flight) it cools by
 * CG_LASER_COOL / 256: from 255 to 0 in 10 s; the wait for the next shot does not cool it. Fired nonstop for 60 s:
 * about 91 shots (50 in the first 10 s, then 17 while it slows down, 255 after about 23.6 s). On NORMAL / HARD the
 * laser is a timed bonus as the enlarged paddle (60 s on the tower, clock, gong); on EASY no time limit and no heat
 * (always 10 frames) */
#define CG_SHOTS 3
#define CG_SHOT_GAP 10
#define CG_LASER_SHOT 983                  /* 192 * 256 / 50: 192 after 50 shots */
#define CG_LASER_COOL 131                  /* 255 * 256 / 500: from 255 to 0 in 500 frames */
#define CG_LASER_KNEE 192
#define CG_LASER_MAX (255 << 8)
#define CG_LASER_GAP_MAX (CG_SHOT_GAP + 65)   /* laser_gap at T 255: d 63 + (64 >> 5) */
typedef struct { cg_s16 v, h; } CgShot;   /* sprite coordinates (the shot's top row, as the original's shot_v / h) */
#define CG_GLINT_PERIOD 500
#define CG_GLINT_MIN 50
#define CG_GLINT_N 6
#define CG_GLINT_F 2
extern const cg_u16 cg_glint_mask[CG_GLINT_N + 1][8];

/* v2 item 39 (René 2026-12-20): the falling rubble of a row cleared by type 14, while the game goes on. From the hit brick outwards
 * every brick of the row turns white, cracks and breaks (state st[column], 2 frames each, at most two bricks change per frame) into
 * pieces that fall straight down. For the game the row is gone at the hit (score, balls and shots pass); its cells stay in z as a
 * neutral brick until they break. A piece is visible only over cells without a brick (it falls behind the others) and above row
 * CG_RUB_END. Is the row the last of the level, the game waits for the end of the effect (CG_RUB_HALT).
 * CG_RUB_WIDE 0: 4 pieces of 8 x 4 pixels per brick, each moving every 2nd frame; 1 (the Amiga: drawing time): 2 of 16 x 4, every 3rd
 * frame. It changes CgGame: the same for all files of a program. Piece i: column CG_RUB_COL; the lower ones come first (the upper ones
 * move into the rows they leave). */
#ifndef CG_RUB_WIDE
#if defined(__VBCC__) && defined(__M68K__)
#define CG_RUB_WIDE 1
#else
#define CG_RUB_WIDE 0
#endif
#endif
#if CG_RUB_WIDE
#define CG_RUB_PER 2               /* pieces per brick */
#define CG_RUB_W 16                /* their width */
#define CG_RUB_EVERY 3             /* a piece moves every .. frames */
#define CG_RUB_COL(i) ((i) >> 1)
#define CG_RUB_UP(i) ((i) & 1)     /* the upper half of the brick */
#define CG_RUB_RIGHT(i) 0          /* the right half */
#else
#define CG_RUB_PER 4
#define CG_RUB_W 8
#define CG_RUB_EVERY 2
#define CG_RUB_COL(i) ((i) >> 2)
#define CG_RUB_UP(i) ((i) & 2)
#define CG_RUB_RIGHT(i) ((i) & 1)
#endif
#define CG_RUB_N (11 * CG_RUB_PER)
#define CG_RUB_HALT(g) ((g)->rub.on && (g)->pending_next && (g)->phase == CG_PLAY)
#define CG_RUB_END 176
enum { CG_RUB_WAIT, CG_RUB_WHITE, CG_RUB_CRACK, CG_RUB_GONE };   /* GONE: broken, or no brick of the effect */
typedef struct {
    cg_s16 y, v, a;                /* the place (1/128 px), speed and acceleration per move (CG_RUB_EVERY frames) */
    cg_u8 top, n, skip, live;      /* what is visible: n rows (0 = nothing) from screen row top on, the piece's rows from skip on */
} CgPiece;
typedef struct {
    cg_u8 on, row, hit, snd;       /* snd: the last distance from the hit brick that sounded */
    cg_u8 turn, air;               /* whose turn it is to move, 0 .. CG_RUB_EVERY - 1; pieces in the air */
    cg_s16 h;                      /* frame of the effect, 0 = the step of the hit */
    cg_u8 st[11], nx[11], tile[11];   /* per column: state, the frame of the next change, the brick's tile */
    cg_u8 nchg, chg[2];            /* the columns whose state changed in this step */
    CgPiece p[CG_RUB_N];
} CgRubble;

enum {
    CG_PLAY, CG_EXPLODE, CG_SLIDE, CG_FLASHALL, CG_PDOWN, CG_PRESTORE, CG_LFADE, CG_HELL, CG_GAMEOVER,
    CG_FADE, CG_BLACK,
    CG_CONTINUE   /* v2 (item 23): the continue prompt after the game over, EASY / NORMAL (CgGame.cont_n, cont_f; a box, CG_BOX_*) */
};
enum { CG_SND_BRICK, CG_SND_WALL, CG_SND_PADDLE, CG_SND_EXPLOSION, CG_SND_FANFARE, CG_SND_SHOT, CG_SND_SCORE, CG_SND_PLOPP,
       CG_SND_CLOCK,   /* v2: the warning tick (byte 0), tock (2800) and the boom at the end (5600), art/clock_tick.wav */
       CG_SND_COUNT };
enum {
    CG_KEY_PAUSE, CG_KEY_LOSELIFE, CG_KEY_ENLARGE, CG_KEY_NORMAL, CG_KEY_RESTART, CG_KEY_SOUND, CG_KEY_DOOR,
    CG_KEY_SIZE0, CG_KEY_SIZE1, CG_KEY_SIZE2, CG_KEY_SIZE3, CG_KEY_SIZE4, CG_KEY_SIZE5,
    CG_KEY_CHEAT, CG_KEY_NEXTLEVEL, CG_KEY_PREVLEVEL, CG_KEY_QUIT, CG_KEY_ENEMY,
    CG_KEY_MAGNET,  /* v2 test key (cheat mode): the hold (magnet) bonus 12 on */
    CG_KEY_BALLS,   /* v2 test key (cheat mode): three balls (as bonus 16) */
    CG_KEY_HISCORE, /* v2 test key (cheat mode): the score makes place 99 of the hall of fame; the end goes there */
    CG_KEY_LASER    /* v2 test key (cheat mode): the laser bonus 9 on */
};
/* v2 (René 2026-12-23): Esc asks first. In the play, CG_KEY_QUIT pauses with "ESC TO QUIT" under "GAME PAUSED"; a
 * second Esc ends the game, the mouse button (a click, Space, Enter) goes back to it. At the continue prompt Esc ends
 * the game, the button continues. Elsewhere (fade in, explosion, level change) Esc does nothing; the demo ends at
 * once. CG_KEY_PAUSE (P; was Space, now the button) pauses / resumes. */
/* v2 (René 2026-12-23): the pause and the continue prompt are a box: x CG_BOX_X0..X1, y CG_BOX_Y0..Y1, the inside at
 * half brightness (the EHB shadow bit), a white frame (colour 1, the same in every level) with rounded corners (the
 * corner pixel left out, the one diagonally inside set), four lines of white text (cg_box_text, cg_box_line_x / _y).
 * Any key but Esc (and the mouse button) ends the pause / continues, the key's own action is dropped (cg_box_key). */
#define CG_BOX_X0 64
#define CG_BOX_X1 184
#define CG_BOX_Y0 112
#define CG_BOX_Y1 175
#define CG_BOX_LINES 4
enum { CG_BOX_NONE, CG_BOX_PAUSE, CG_BOX_CONTINUE };
int cg_box_kind(int phase, int paused);   /* CG_BOX_* of a game phase and its pause flag */
/* line i of box kind k; the continue prompt's first line "CONTINUE n" is drawn with the digit at its index 9 */
const char *cg_box_text(int kind, int line);
int cg_box_line_x(int line);              /* left edge (a multiple of 8: the Amiga draws text by bytes) */
int cg_box_line_y(int line);              /* the letters' top row */
enum { CG_END_NONE, CG_END_QUIT, CG_END_OVER, CG_END_DEMO };

/* sound request like SoundOn* of game.s (Rust SoundEvent): looped = -1 one-shot, else the Paula period (0 = stop) */
typedef struct {
    cg_u8 snd, chan;
    cg_s16 frames;   /* cut after this many 50 Hz frames, 0 = to the end */
    cg_s16 gain;     /* 256 = 1.0 */
    cg_s16 period;   /* Paula period of a one-shot effect (180 = sample rate) */
    cg_s16 looped;
    cg_s16 pan;      /* v2: the place on the screen, 0 = left .. 256 = right; -1 = the channel's side (0/3 left,
                      * 1/2 right). For the mixer of desktop, iOS and web; the Amiga plays the channel (Paula) */
    cg_s32 offset;   /* start offset in sample bytes */
} CgSound;

#define CG_FIX 256   /* pointer positions: 1/256 game pixel */
/* v2 ball model (docs/BALL_MODEL.md): the ball is 6 x 6; its position is the top-left screen pixel x CG_FIX */
#define CG_BALL_SUB 3                       /* sub-steps per frame, at most 1 px each: speed 3.0 px per frame (EASY,
                                               NORMAL; CgGame.ball_sub: HARD 4 sub-steps of 0.85 px) */
#define CG_AIM_OFF 127                      /* cg_aim / CgView.aim_k: no start aim pointer */
#define CG_BALL_X(g) ((cg_s32)((g)->b.x >> 8))   /* whole screen pixels of ball 1 (xb[k].x / .y the same for the others) */
#define CG_BALL_Y(g) ((cg_s32)((g)->b.y >> 8))
#define CG_LIFE_F 18                        /* v2 item 58: frames a life icon takes to rise into / sink from its place */
/* rows below its place (9 = below the screen) of the moving icon: m = life_move, > 0 rising, < 0 sinking */
#define CG_LIFE_DY(m) ((m) > 0 ? ((m) + 1) >> 1 : (m) < 0 ? (CG_LIFE_F + (m)) >> 1 : 0)
#define CG_MAXSND 16
#define CG_MAXDIRTY 24

/* v2 enemies (docs/ENEMIES_V2.md, René 2026-12-26): CG_ENEMY2 1 = the new enemies (a cast per difficulty, paths of
 * segments, a bounce that never sends a ball down, hit points and points; tools/assets/enemies.json, the v2 block of
 * enemy.bin); 0 = the original's enemies. Default 1 on every target (the Amiga since 2026-12-26: sprites 2 + 3, game.c
 * foe_sprites); -DCG_ENEMY2=0 overrides it (the same for all files of a program: it changes CgGame). */
#ifndef CG_ENEMY2
#define CG_ENEMY2 1
#endif
#define CG_FOE_N 2                 /* enemies at once (CgGame.foe) */
#define CG_FOE_NO_CELL 255          /* CgFoe.cell: no brick */
#define CG_FOE_SOLID_Y 134         /* an enemy collides only while its centre is above this row (rule 4) */
enum { CG_FOE_OFF, CG_FOE_PEEK, CG_FOE_FLY, CG_FOE_LEAVE, CG_FOE_BREAK };   /* CgFoe.on */
enum { CG_LOOK_NONE, CG_LOOK_SOLID, CG_LOOK_GHOST, CG_LOOK_WHITE };       /* CgView.foe[].look */
typedef struct {
    cg_u8 on, type, path, seg;     /* CG_FOE_*, the type and path (indices of the v2 block), the segment flown */
    cg_u8 hp, pic, anim, flash;    /* hit points left, the picture, its timer, frames of the white flash after a hit */
    cg_u8 ign[1 + CG_XBALLS];      /* frames ball 1 / xb[0] / xb[1] ignores it after a hit */
    cg_s8 pkd[1 + CG_XBALLS];      /* the wisp: the angle (step) towards the nearest brick per ball, 127 = none (foe_pull) */
    cg_u8 phit[1 + CG_XBALLS];     /* the wisp: 1 = the ball's path hits a breakable brick anyway, no pull (path_brick) */
    cg_s16 pvx[1 + CG_XBALLS], pvy[1 + CG_XBALLS];   /* the wisp: the ball's velocity that path was traced with */
    cg_u8 rep, loop, always, st;   /* JUMP repeats left (0 = not started); the loop breaker (1 on its way, 2 hovering);
                                    * a test level's enemy that comes again at once; the segment's sub-state */
    cg_u8 bounce, swoop;           /* the beetle's facing at its scaffold (BUILD); the
                                    * hawk in its swoop (AIM st 1: a ball it reaches counts, even one flying away) */
    cg_u8 sit, cell;               /* v2 (René 2026-12-31): the helper wisp (MAGNET) sits on its brick (st 1: a ball
                                    * passes through it); its brick's cell, CG_FOE_NO_CELL = none */
    cg_s16 x, y, tx, ty;           /* the centre and the target, 1/16 screen px */
    cg_s16 t, ang, rate, left;     /* frames; ARC: the angle (4096 per turn) and its step per frame; what is left of
                                    * the segment (frames, or ARC: angle) */
    cg_s16 bx0, bx1, by0, by1;     /* where a ball's centre can touch it (1/16 px; foe_step: a cheap test per sub-step) */
} CgFoe;

/* CG_VIEW 1: the core keeps a snapshot of what is drawn (CgView) at the points where the Rust core composed its
 * picture, for the software renderer (cg_render.c: desktop, iOS, web); 0: none (the Amiga draws from the state, game.c;
 * the copy would cost cycles). Default: 0 for vbcc on the 68000, else 1; -DCG_VIEW=0/1 overrides it (the same for all
 * files of a program: it changes CgGame). */
#ifndef CG_VIEW
#if defined(__VBCC__) && defined(__M68K__)
#define CG_VIEW 0
#else
#define CG_VIEW 1
#endif
#endif

/* v2 item 46: the door to the next level is a gate in the right bamboo (screen x 208..214). door_k / 2 = rows open
 * above and below CG_DOOR_Y; each cut end gets a copy of the picture's node (3 rows from CG_DOOR_NODE). Fully open
 * (CG_DOOR_ROWS each way, rows 178..191) a '>' in colour 31 (copper cycling) marks the way out. */
#define CG_DOOR_ROWS 7
#define CG_DOOR_OPEN (2 * CG_DOOR_ROWS)
#define CG_DOOR_Y 185
#define CG_DOOR_NODE 161

/* what the picture shows (compose of the Rust core): taken at the compose points, so a renderer called after the step
 * draws the state the Rust core drew (the explosion frame before exp_k counts on, the slide before slide_x moves ...).
 * The colours (palette, fades, power tower, colour cycling) are taken from CgGame when rendering, as in Rust. */
typedef struct {
    cg_s16 phase, slide_x, pad_x, size;
    CgShot shot[CG_SHOTS];         /* v2: the laser shots in flight (shot_n of them), oldest first */
    cg_u8 shot_n;
    struct { cg_s16 h, v, pic; } fall[CG_FALLS];   /* the falling bonuses, h = 0: none */
    cg_s16 en_v, en_h, en_t, en_data_t, en_data_f, bx, by, exp_k,   /* ball 1: screen pixels, top-left */ exp_x, lives, cur_d0, hole_frame;
    cg_s16 xbx[CG_XBALLS], xby[CG_XBALLS];   /* the other balls (xballs of them), as bx, by */
    cg_u8 bdent, xbdent[CG_XBALLS];          /* v2: the balls' shapes (CG_DENT, cg_ball_col) */
    cg_u8 dent_at;                           /* v2: bit n: ball n (0 = ball 1, then xb) against its brick (CG_DENT_AT) */
    cg_s16 level_no, pic_no;
    cg_u8 lv_slide, en_on, en_data_on, xballs, game_paused;
    cg_s16 aim_k;                  /* v2: the start aim pointer's angle index (cg_aim_dots), CG_AIM_OFF = none */
    cg_s16 mark[2];                /* v2 item 71 (EASY): the brick cells (0..175) the waiting ball would hit first, a
                                    * marked (cg_aim_mark: -1 = none; darkened, a white outline) */
    cg_u8 magnet;                  /* v2: the hold bonus is on (the paddle's blue / red ends) */
    cg_u8 laser;                   /* v2: the laser bonus is on (the same paddle picture, the ends in the laser colours) */
    cg_u8 kept;                    /* the ball waits on the paddle (it moves with the paddle: never blended) */
    cg_s16 door_k;                 /* v2 item 46: the gate, 0 closed .. CG_DOOR_OPEN */
    cg_s16 cont_n;                /* v2 item 23: the continue countdown digit (phase CG_CONTINUE) */
    cg_s32 points, score, hi_score, place;
    cg_u8 frozen;                  /* v2: the score is frozen (a continued game): its HUD digits in colour 7 */
    cg_u8 z[176], fkeep[176], fade[176], fade_t[176];   /* the brick cells (z[14..189] of CgGame), their kept flash frames, fade counters (z[542..]) and tiles (z[366..]) */
    CgRubble rub;                  /* v2 item 39 */
    struct { cg_s16 x, y; cg_u8 type, pic, look; cg_s16 bcell; cg_u8 bstage; } foe[CG_FOE_N];   /* v2 enemies: the centre
                                    * (screen px), CG_LOOK_*; the mason beetle's scaffold: its cell 0..175 (-1 none), stage 0..2 */
} CgView;

typedef struct {
    cg_s16 v, h, t, path, ps;
    cg_s32 scnt;                   /* & 0xffff compared with Speed: keep the full range */
    cg_u8 shapi;
} CgEnemy;


typedef struct {
    const CgAssets *a;
    CgOptions opt;
    /* v2 difficulty (set_difficulty): the normal paddle size, ball sub-steps per frame and velocity table, frames
     * before the auto launch, enemies on */
    cg_u8 pad_base, ball_sub, enemies;
    cg_s16 wait_auto;
    const cg_s16 (*vel)[2];
    /* level */
    cg_u8 z[800];
    cg_s16 stage, level_no, pic_no;
    cg_u8 cleared, pending_next, lv_slide, bricks_dirty;
    /* display model: cells (0..175) changed since the platform last drew the bricks; dirty_all = redraw all
     * (level start, or more changes than CG_MAXDIRTY). The platform clears it (dirty_n = 0, dirty_all = 0). */
    cg_u8 dirty_all;
    cg_s16 dirty_n, dirty[CG_MAXDIRTY];
    cg_s16 lv_dir;
    /* copper cycling and drops (display) */
    cg_s16 c1cnt, c2cnt, lcnt, cur_d0;
    /* flash */
    cg_u8 fl[176], fkeep[176];
    cg_u8 bfade_n, fade_c[CG_FADE_MAX];   /* v2: the cells fading out (fade_step) */
    cg_u8 hit_n, hit_c[CG_HIT_MAX], hit_t[CG_HIT_MAX];   /* v2: the grey bricks flashing (hit_step): cell, frames of the step */
    CgRubble rub;                  /* v2 item 39: the row clear's falling rubble */
    cg_u8 fl_any;                  /* some fl[] entry may be set (flash_step skips the loop otherwise) */
    /* v2: the glint over the bonus bricks (glint_step): its step (0 = none) and the frames of the step; the bricks left (cells,
     * in order), when each glinted last, how many, which one is next; the clock (frames of play), the next start, the last start */
    cg_u8 glint_k, glint_t, glint_c[176];
    cg_u16 glint_last[176], glint_now, glint_at, glint_prev;
    cg_s16 glint_n, glint_i;
    cg_u8 cell_chg;                /* v2: a brick cell changed in this step (dirty) */
    cg_s16 fa_k;
    /* paddle / mouse */
    cg_s16 size, mous_x, pad_x, ext, ex_cnt, slide_x, slide_k, door_k;
    cg_s16 dist, mhist[4], mh_i;   /* hand movement over the last 4 frames (hand_x now - 4 frames ago, > 0 = right) */
    cg_s16 hand_x;                 /* v2: the paddle where the hand puts it; mous_x = hand_x + pull (clamped) */
    cg_s16 pull, pull_prev;        /* v2 EASY: the paddle's pull towards a ball about to miss (px, signed), and its
                                    * value one frame ago (pull_step in cg_game.c) */
    cg_s16 aim_k, aim_d, aim_t, aim_mx;   /* v2 start aim: signed angle index, swing direction, frame count, MousX seen */
    cg_s16 mark[2];                /* v2 item 71 (EASY): the brick cells (0..175) the waiting ball would hit first if
                                    * launched now (aim_trace in cg_game.c; two when its side enters two), -1 = none */
    cg_s32 mk_x;                   /* the trace's ball x and velocity (mk_ok: its result in mark still holds for them) */
    cg_s16 mk_vx, mk_vy;
    cg_u8 mk_ok;
    /* v2 loop breaker (loop_turn in cg_game.c): frames of play since the last progress (a brick changed, an aimed
     * paddle hit, a start) and frames until the time fallback may turn again; the ring's next slot and the turns since
     * the progress; the ball states at the last CG_LOOP_RING wall / brick reflections (0 = empty); the angle (size,
     * 0..24) the last paddle hit sent the ball off at (another one is progress) */
    cg_u16 loop_t, loop_w;
    cg_u8 loop_i, loop_n;
    cg_u32 loop_h[CG_LOOP_RING];
    cg_s16 pad_k;
    cg_s32 raw_x, gx;              /* CG_FIX units */
    cg_u8 door;
    cg_s16 door_n, door_f;         /* v2 item 46: the timed door (NORMAL / HARD), as big_n / big_f; 0 = no limit */
    /* ball 1 (v2 ball model, docs/BALL_MODEL.md; the others: xb). v2: a CgXBall as the others, so move_ball works on
     * any ball through a pointer (before: each other ball was swapped into ball 1's fields and back, twice a frame) */
    CgXBall b;
    const CgXBall *mb;             /* the ball move_ball is moving (0 outside it): begin takes the coin's speed from it */
    cg_s16 demo_rnd, demo_t, demo_pv;   /* demo_t: frames the demo has run (DEMO_T ends it); demo_pv: the demo
                                                   * paddle's speed (CG_FIX per frame) */
    /* v2 (three balls on the Amiga): the box around the remaining bricks, screen pixels (bb_y0 > bb_y1: none; move_ball,
     * bricks_left), from rows bb_t..bb_b and columns bb_l..bb_r; bb_state 0 = from the whole field again (a new level,
     * code writing z directly sets it: nbrk counted anew too), 1 = shrink (a cell changed: dirty), 2 = right, 3 = from
     * the whole field, nbrk right (v2 2026-12-31: a dirty_all, a built brick) */
    cg_s16 bb_x0, bb_x1, bb_y0, bb_y1, bb_t, bb_b, bb_l, bb_r;
    cg_u8 bb_state;
    /* v2 (René 2026-12-31): the cells with a brick that can go (z != 0, type not 8; a waiting cell of the rubble row,
     * z = 1, counts), kept by every write of the core to z (cell_put), counted anew with the brick box from the whole
     * field (bb_state 0): bricks_left and foe_few without a scan */
    cg_u8 nbrk;
    /* v2 (René 2026-12-23): after the pause box the game stands still (only the paddle moves) for resume_t frames, then
     * the balls speed up from a quarter of their speed over wake_n frames: wake = the slowing every ball has at least */
    cg_u8 was_paused, resume_t, wake_n, wake;
    /* v2 (René 2026-12-27): the gentle launch: ball 1 leaving the paddle (start, auto launch, magnet) speeds up from half
     * its speed over launch_n frames: launch_w = the slowing ball 1 has at least (move_ball) */
    cg_u8 launch_n, launch_w;
    cg_s32 waiter;                 /* counts while the button is held: keep the full range */
    cg_u8 kept, demo, pressed, btn, lost, held;
    cg_u8 mag_t;                   /* v2 item 50: frames the magnet has been armed, 1..32 cycling (0 = not armed) */
    /* bonuses */
    cg_u8 smash, hold, autop, laser;
    cg_u8 xballs;                  /* v2: balls in play besides ball 1 (0..CG_XBALLS), in xb */
    CgXBall xb[CG_XBALLS];
    /* v2 (René 2026-12-23): the paddle glides instead of jumping: glide 1 = to the ball (auto bonus 13 started), 2 = back
     * under the absolute pointer (auto ended by a click), 0 = none; glide_v its speed (CG_FIX per frame); abs_ptr: the
     * last pointer input was absolute (cg_pointer), not relative (cg_pointer_rel) */
    cg_u8 glide, abs_ptr;
    cg_s16 glide_v;
    /* v2 keyboard play (René 2026-12-24): keys the paddle keys held (CG_KEYS_*, cg_keys), key_v the paddle's speed from
     * them (CG_FIX per frame, key_paddle), key_moved: the keys moved it since the last absolute pointer input */
    cg_u8 keys, key_moved, key_t;   /* key_t: frames held at the start speed (key_paddle) */
    cg_s16 key_v;
    CgFall fall[CG_FALLS];
    cg_s16 big_n, big_f;            /* v2 item 60: the timed enlarged paddle: tower steps left (0 = none), frames of
                                     * this one */
    cg_s16 duck, duck_hold;         /* v2: the other effects' gain is 256 - duck while a timed bonus ticks; frames it
                                     * stays after the boom before it fades out */
    CgShot shot[CG_SHOTS];         /* v2: the laser shots in flight, oldest (highest) first */
    cg_u8 shot_n, shot_t;          /* shots in flight; frames since the last one was fired (255: long ago) */
    cg_u16 las_heat;               /* v2: the laser's temperature in 1/256 (0..CG_LASER_MAX) */
    cg_s16 las_n, las_f;           /* v2: the laser's timer as big_n / big_f */
    cg_s16 auto_n, auto_f;         /* v2: the auto bonus's timer as big_n / big_f (30 s, all difficulties) */
    cg_s16 slo_n, slo_f;           /* v2 (René 2027-01-01): the slow ball's timer as big_n / big_f (30 s, EASY 60 s); slo_n 0:
                                    * slo_f counts the frames to the next step of the speeding up */
    cg_u8 slo;                     /* v2: the slow ball: the slowing in eighths every ball has at least (as wake) */
    /* enemies */
    cg_u8 away, en_on, en_data_on, en_col_on;
    cg_s16 loch_cnt, loch_dir, hole_frame, f2cnt, old_shap, en_data_t, en_data_f, en_c1, en_c2;
    CgEnemy en;
#if CG_ENEMY2
    /* v2 enemies (cg_game.c foe_*): the enemies; on (not the demo); how many may be out at once; frames until the next
     * one comes (counted in play while the ball flies); the x of the last paddle hit for the boulder's guard and its
     * flag (new this frame); the loop breaker's wait for a bat on its way and its flag (tried for this loop); the
     * enemies' own random numbers (the game's rnd() sequence stays as it was); a test level's enemies (-1 = the cast,
     * else how many of its list; tools/assets/levels.py); the loop ring's positions (screen px of the ball's centre)
     * and velocities at each reflection, and whether it was a wall's (the bat flies into the loop there) */
    CgFoe foe[CG_FOE_N];
    cg_u8 foes, foe_max, foe_tnew, foe_lt, foe_tloop;   /* foe_tloop: a test level's "loop" (the breaker always due) */
    cg_s16 foe_wait, foe_tx, foe_lw;
    cg_u16 foe_tofs;   /* the level's test entry: offset of its enemy list in the FOE2 block (foe_force >= 0) */
    cg_u8 foe_built;   /* bricks the mason beetle built in this level */
    cg_u8 foe_help;    /* v2: the helper comes in this level (its difficulty, no test level's list; foe_helper) */
    cg_s16 foe_hc;     /* v2: the helper's state: -2 = count the bricks, -1 = more left than its bricks (counted again
                        * when a brick changes), > 0 frames of play to wait, 0 = due (it comes, again after a lost life) */
    cg_s8 foe_force;
    cg_u32 foe_seed;
    cg_u32 foe_bo;     /* the v2 block's offset in the enemy asset (cg_game.c foe_find; 0 = none) */
    cg_s16 foe_ux0, foe_ux1, foe_uy0, foe_uy1;   /* the union of the flying enemies' boxes (cg_game.c foe_union) */
    cg_s16 loop_x[CG_LOOP_RING], loop_y[CG_LOOP_RING], loop_vx[CG_LOOP_RING], loop_vy[CG_LOOP_RING];
    cg_u8 loop_wall[CG_LOOP_RING];
#endif
    /* state */
    cg_s16 phase;
    cg_u8 game_paused, cheat, quitting, finished, by_lives, sound_on, score_cheat;   /* score_cheat: CG_KEY_HISCORE used */
    cg_u8 frozen;                  /* v2: continued (item 23): the score grows no more, the HUD shows it grey */
    cg_s16 lives, stc, place;
    cg_s16 life_move;              /* v2 item 58: frames left of a life icon's move: > 0 the newest rises, < 0 the
                                    * lost one (at index lives) sinks, 0 none */
    cg_s16 cont_n, cont_f;         /* v2 item 23: the continue countdown digit 9..0, frames left of it */
    cg_s32 score, hi_score, points, pos_score;   /* pos_score: score of place/points (cache) */
    cg_s16 pw_d0;                  /* the band level pw_col shows (power_step cache), -1 = recompute */
    /* power: v2 the frames of the level end (CG_PDOWN); 0 in play */
    cg_s16 power, pw_col[25], rp_k, rp_next, fade_n, hell_play, exp_k, exp_x, go_wait, black_wait;
    cg_u32 seed, frame;
    cg_s32 hi[100];
    /* sound events since the last cg_take_sounds */
    CgSound snd[CG_MAXSND];
    cg_s16 nsnd;
#if CG_VIEW
    CgView view;                   /* the last composed picture */
    CgView prev;                   /* item 40: the picture of the step before (cg_render_at blends the two) */
    cg_u32 view_frame, prev_frame; /* frame number + 1 of view and prev (blended only when they are neighbours) */
#endif
} CgGame;
/* 16-bit fields where the values allow it (bytes, small counters): on the 68000 a 32-bit access costs two bus
 * cycles, and every access to chip RAM can be delayed by the display DMA. 32 bits: scores, pointer positions,
 * seed, frame, waiter, ShapCNT. */

void cg_init(CgGame *g, const CgAssets *a, const CgOptions *o);
int cg_enemy_ok(const cg_u8 *enemy, cg_u32 len);   /* 1: enemy.bin's tables inside its len bytes (cg_flow_init) */
/* v2 (René 2027-01-01): the levels of a stage file (6144 bytes): the new stage form has "STG2" and the count (a word,
 * 1..32) at CG_STG2_AT, where the original's tail is (tools/assets/levels.py); any other file: 32 */
#define CG_STG2_AT (32 * 190)
int cg_stage_levels(const cg_u8 *stage);
/* CG_SNAPSHOT 1: cg_relink and cg_hold for the host apps' save and resume (item 24, cg_flow.h CgFlowSnap); 0 for vbcc on
 * the 68000 (the Amiga version saves no game). -DCG_SNAPSHOT=0/1 overrides it. */
#ifndef CG_SNAPSHOT
#if defined(__VBCC__) && defined(__M68K__)
#define CG_SNAPSHOT 0
#else
#define CG_SNAPSHOT 1
#endif
#endif
#if CG_SNAPSHOT
/* v2 item 24 (iOS save and resume, cg_flow_restore): after a CgGame was copied in as raw bytes of the same build, its
 * pointers set again (a; the velocity table of its difficulty; no ball in move_ball) */
void cg_relink(CgGame *g, const CgAssets *a);
int cg_valid(const CgGame *g, const CgAssets *a);   /* 1: a snapshot's counters and indices in their ranges (cg_flow_restore) */
/* v2 item 24: the restored game waits for the player: paused as by P (the box as soon as it is in play, so a level
 * change or an explosion runs on to it; not in the game over's wait); at the continue prompt its countdown starts
 * again at 9; no button or paddle key held. No rnd() call, no sound */
void cg_hold(CgGame *g);
#endif
void cg_step(CgGame *g);                          /* one 50 Hz frame */
void cg_pointer(CgGame *g, cg_s32 gx);            /* absolute pointer, game pixels x CG_FIX */
void cg_pointer_rel(CgGame *g, cg_s32 dx);        /* relative paddle movement, game pixels x CG_FIX */
void cg_button(CgGame *g, int down);
/* v2 keyboard play (René 2026-12-24): the paddle keys held now (CG_KEYS_LEFT | CG_KEYS_RIGHT; the host sends every
 * change, key repeat is not needed). In the play the paddle moves 1 px per frame for 6 frames, then accelerates by
 * 0.5 px per frame to at most 6 px per frame, brakes by 3 px per frame when no key (or both) is held or the other one is, and stops at the field's
 * edge; the demo and the auto bonus ignore it, as the mouse. After a key move an absolute pointer move glides the paddle
 * back under the pointer. */
#define CG_KEYS_LEFT 1
#define CG_KEYS_RIGHT 2
void cg_keys(CgGame *g, int held);
void cg_key(CgGame *g, int key);
int cg_box_key(CgGame *g);   /* v2: a key but Esc while the box shows: the pause ends / it continues; 1 = taken */
int cg_row_clear(CgGame *g, int row, int col);    /* v2 item 39: starts the rubble of a brick row (0..15) from column col; 0 = one is running */
/* v2 (2026-12-18): the screen fades (hall of fame, menu, intro 2) work on the 4-bit colour components as the Amiga's colour
 * registers: in, every component rises by 1 per frame until it is its value (up = the frame: min(c, up)); out, every
 * component falls by 1 per frame to 0 (down = the frame: max(c - down, 0)); both when leaving during the fade in. This
 * keeps the dithered colours (one step apart) apart for most of the fade out. cg_fade_rgb: the same on a 0x00RRGGBB
 * colour whose components are multiples of 17 (a 12-bit colour as the software renderers have it). */
int cg_fade_comp(int c, int up, int down);
cg_u32 cg_fade_rgb(cg_u32 rgb, int up, int down);
int cg_fall_pic(const CgFall *f);   /* v2: the falling bonus' picture: (type - 9) * 5 + 0..4 = 16 .. 8 px wide, 50..52 = 6, 4, 2 px (all types) */
int cg_result(const CgGame *g, cg_s32 *score, int *finished, cg_s32 *hi_level);   /* CG_END_* */
cg_s32 cg_take_sounds(CgGame *g, CgSound *out, cg_s32 max);
/* v2 start aim pointer: CG_AIM_DOTS dots of 2 x 2 pixels; dot i's top-left = (centre x + dx[i] - 1, centre y - dy[i] - 1)
 * with the ball's centre (bx + 3, by + 3); all dots lie in the 16 x 16 box from (cx - 1 or cx - 15 for k < 0, cy - 19) */
#define CG_AIM_DOTS 4
void cg_aim_dots(cg_s32 k, cg_s16 dx[CG_AIM_DOTS], cg_s16 dy[CG_AIM_DOTS]);
cg_s32 cg_aim(const CgGame *g);   /* the pointer's angle index now, CG_AIM_OFF = not shown (never with a laser shot) */
/* v2 item 71 (EASY): brick cell i (0, 1; 0..175 = row * 11 + column) to mark now: the brick the waiting ball would hit
 * first if launched at the pointer's angle (the second when its side enters two at once); -1 = none, or no pointer.
 * The mark (René 2026-12-25): the brick's inside darkened (halfbrite) and its edge pixels (16 x 8) white (colour 1),
 * steady (no blinking); cg_render.c, the Amiga game.c mark_paint */
cg_s32 cg_aim_mark(const CgGame *g, int i);
cg_s32 cg_magnet_glow(const CgGame *g);   /* v2 (item 50): the armed magnet's pulse, 0 = plain ends .. 8 = brightest */
cg_s32 cg_laser_flash(const CgGame *g);   /* v2: the laser paddle's muzzle flash, 0 = the steady laser ends .. 8 = brightest */
cg_s32 cg_mix_col(cg_s32 a, cg_s32 b, cg_s32 t);   /* $RGB colour a .. b by t / 8 (t 0..8) */
#if CG_ENEMY2
/* the type record of the v2 block (13 words: w, h, frames, anim, hp, body e, body r, speed, flags, colours 1..3,
 * frames offset; make_game.py foe_block) and the sprite words of picture pic (per 16 px column group h rows of 2
 * words); 0 = none. For the renderers. */
const cg_u8 *cg_foe_type(const CgGame *g, int type);
const cg_u8 *cg_foe_pic(const CgGame *g, int type, int pic);
/* enemy i's look now (CG_LOOK_*) and the mason beetle's scaffold: cell (-1 = none), stage 0..2 */
int cg_foe_look(const CgGame *g, int i, int *bcell, int *bstage);
#endif
#if CG_VIEW
void cg_view(const CgGame *g, CgView *v);         /* the drawn state now (also used for g->view at compose) */
#endif

#endif
