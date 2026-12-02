/* Crack game core in C (prototype, branch c-core): the game screen logic of port/rust/crack-core/src/game.rs,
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

typedef signed char cg_s8;
typedef unsigned char cg_u8;
typedef short cg_s16;
typedef unsigned short cg_u16;
typedef int cg_s32;
typedef unsigned int cg_u32;

/* game data, provided by the platform (files of port/assets/game) */
typedef struct {
    const cg_u8 *stages[15]; /* Stage_A..O.raw: 32 levels x 190 bytes (+64) */
    const cg_u8 *bahn;       /* bin/Bahn.raw: enemy flight paths */
    const cg_u8 *enemy;      /* bin/enemy.bin: enemy types and frames (see make_game.py) */
    const cg_s32 *hiscore;   /* 100 scores (score / 10) of the hall of fame, best first */
} CgAssets;

typedef struct {
    char stage;       /* 'A'..'O' */
    cg_s32 level;     /* 1..32 */
    cg_s32 pic;       /* 1..8 */
    cg_u32 seed;
    cg_u8 cheat, demo, coconut;
    cg_s32 lgame;
} CgOptions;

enum {
    CG_PLAY, CG_EXPLODE, CG_SLIDE, CG_FLASHALL, CG_PDOWN, CG_PRESTORE, CG_LFADE, CG_HELL, CG_GAMEOVER,
    CG_FADE, CG_BLACK, CG_COCONUT, CG_CCNBONUS
};
enum { CG_SND_BRICK, CG_SND_WALL, CG_SND_PADDLE, CG_SND_EXPLOSION, CG_SND_FANFARE, CG_SND_SHOT, CG_SND_SCORE, CG_SND_PLOPP };
enum {
    CG_KEY_PAUSE, CG_KEY_LOSELIFE, CG_KEY_ENLARGE, CG_KEY_NORMAL, CG_KEY_RESTART, CG_KEY_SOUND, CG_KEY_DOOR,
    CG_KEY_SIZE0, CG_KEY_SIZE1, CG_KEY_SIZE2, CG_KEY_SIZE3, CG_KEY_SIZE4, CG_KEY_SIZE5,
    CG_KEY_CHEAT, CG_KEY_NEXTLEVEL, CG_KEY_PREVLEVEL, CG_KEY_QUIT, CG_KEY_ENEMY
};
enum { CG_END_NONE, CG_END_QUIT, CG_END_OVER, CG_END_DEMO };

/* sound request like SoundOn* of game.s (Rust SoundEvent): looped = -1 one-shot, else the Paula period (0 = stop) */
typedef struct {
    cg_u8 snd, chan;
    cg_s16 frames;   /* cut after this many 50 Hz frames, 0 = to the end */
    cg_s16 gain;     /* 256 = 1.0 */
    cg_s16 period;   /* Paula period of a one-shot effect (180 = sample rate) */
    cg_s16 looped;
    cg_s32 offset;   /* start offset in sample bytes */
} CgSound;

#define CG_FIX 256   /* pointer positions: 1/256 game pixel */
#define CG_MAXSND 16

typedef struct {
    cg_s32 v, h, t, path, ps, scnt;
    cg_u8 shapi;
} CgEnemy;

typedef struct {
    const CgAssets *a;
    CgOptions opt;
    /* level */
    cg_u8 z[800];
    cg_s32 stage, level_no, pic_no;
    cg_u8 cleared, pending_next, lv_slide, bricks_dirty;
    cg_s32 lv_dir, lgame_cnt;
    cg_s32 ccn_left, ccn_lc, ccn_spe, ccn_shown, ccn_wait;
    /* copper cycling and drops (display) */
    cg_s32 c1cnt, c2cnt, lcnt, cur_d0;
    /* flash */
    cg_u8 fl[176], fkeep[176];
    cg_u8 fl_any;                  /* some fl[] entry may be set (flash_step skips the loop otherwise) */
    cg_s32 fa_k;
    /* paddle / mouse */
    cg_s32 size, mous_x, pad_x, ext, ex_cnt, out_level, slide_dir, slide_x, slide_k, dist, prev_m;
    cg_s32 raw_x, gx;              /* CG_FIX units */
    cg_u8 door;
    /* ball */
    cg_s32 bx, by, bdx, bdy, x, y, ch, waiter, demo_rnd, pw_cnt2;
    cg_u8 changed, kept, demo, pressed, btn, lost, held;
    /* bonuses */
    cg_u8 smash, hold, autop, laser, revers, twoschl, twoball, fall;
    cg_s32 b2x, b2y, b2dx, b2dy, fh, fv, fcnt, fdir, bonus_type, shot_v, shot_e, shot_h;
    /* enemies */
    cg_u8 away, en_on, en_data_on, en_col_on;
    cg_s32 loch_cnt, loch_dir, hole_frame, f2cnt, old_shap, en_data_t, en_data_f, en_c1, en_c2;
    CgEnemy en;
    /* state */
    cg_s32 phase;
    cg_u8 game_paused, cheat, quitting, finished, by_lives, sound_on;
    cg_s32 lives, score, hi_score, stc, place, points, pos_score;   /* pos_score: score of place/points (cache) */
    cg_s32 pw_d0;                  /* power/10 that pw_col shows (power_step cache), -1 = recompute */
    cg_s32 power, power_soll, pw_col[25], rp_k, rp_next, fade_n, exp_k, exp_x, go_wait, black_wait;
    cg_u32 seed, frame;
    cg_s32 hi[100];
    /* sound events since the last cg_take_sounds */
    CgSound snd[CG_MAXSND];
    cg_s32 nsnd;
} CgGame;

void cg_init(CgGame *g, const CgAssets *a, const CgOptions *o);
void cg_step(CgGame *g);                          /* one 50 Hz frame */
void cg_pointer(CgGame *g, cg_s32 gx);            /* absolute pointer, game pixels x CG_FIX */
void cg_pointer_rel(CgGame *g, cg_s32 dx);        /* relative paddle movement, game pixels x CG_FIX */
void cg_button(CgGame *g, int down);
void cg_key(CgGame *g, int key);
void cg_coconut_done(CgGame *g, cg_s32 nuts);
int cg_result(const CgGame *g, cg_s32 *score, int *finished, cg_s32 *hi_level);   /* CG_END_* */
cg_s32 cg_take_sounds(CgGame *g, CgSound *out, cg_s32 max);

#endif
