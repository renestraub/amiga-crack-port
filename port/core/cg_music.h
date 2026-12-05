/* The music player of Crack in C (intro 2: song A, then B; menu and hall of fame: song B). A port of the original
 * 68000 player, port/amiga/music/player.s (the documented, byte-identical reconstruction), routine by routine.
 *
 * The song data is the original music file (amiga/data/Sound/Music, or player.s assembled for another address):
 * patterns, pattern lists, the note sequence, the modulator tables and the samples are read from it; its pointers
 * are absolute (`base`: $20000 for the original file). The 20 instruments (68000 code in the file) are C functions
 * here. The left-over values of the channel structures in the file are taken over at cm_init (CH_SAMPLE_OLD and
 * CH_TIE_OLD are read before they are written: they decide how the first instrument of a channel starts).
 *
 * Output: the player's Paula register writes, in the order of the original, through a callback (reg = offset from
 * $DFF000: DMACON $96, INTENA $9A, INTREQ $9C, AUDx LC/LEN/PER/VOL $A0/$A4/$A6/$A8 + 16 x; an LC value is an offset
 * into the music file). The Amiga writes them to the chips; a software mixer models Paula with them. When Paula has
 * taken a new sample (its audio interrupt), call cm_audio_irq: it hands Paula the loop part, as the original's
 * level 4 interrupt does.
 * Checked against the original in the 68000 emulator, write by write: port/core/test/compare_music.py. */
#ifndef CG_MUSIC_H
#define CG_MUSIC_H
#include "cg_game.h"   /* cg_u8 ... */

/* CM_DIRECT 1: the player writes the Paula registers itself (the Amiga; an LC value is then the address of the
 * loaded file + the offset, the callback is not used); 0: through the callback. Default: direct for vbcc on the
 * 68000 (the Amiga build), the callback elsewhere; -DCM_DIRECT=0/1 overrides it. */
#ifndef CM_DIRECT
#if defined(__VBCC__) && defined(__M68K__)
#define CM_DIRECT 1
#else
#define CM_DIRECT 0
#endif
#endif

typedef void (*CmWrite)(void *ctx, int reg, int width, cg_u32 value);   /* width 1 = word, 2 = long */

enum { CM_DMACON = 0x96, CM_INTENA = 0x9A, CM_INTREQ = 0x9C, CM_AUD = 0xA0 };   /* + 16 x channel: LC 0, LEN 4, PER 6, VOL 8 */

typedef struct {                  /* a modulator (MOD_ in player.s) */
    cg_u8 on, once;
    cg_u16 phase;                 /* in 1/16 table entries, $1000 = the end */
    cg_u32 table;                 /* offset of the 256-byte table in the file */
    cg_s16 speed, depth, base, value;
} CmMod;

typedef struct {                  /* a channel (CH_ in player.s) */
    CmMod m[5];                   /* M0 envelope -> vol, M1 vibrato -> per, M2 (unused), M3 level -> M0 base,
                                   * M4 period / shimmer -> M1 base */
    cg_s16 vol, per, m2_out;
    cg_u32 sample, sample_old, loop;   /* offsets in the file */
    cg_u16 len, looplen;               /* in words */
    cg_u8 trig, tie, tie_old, hw, irq_src;
    cg_u8 seq, seq_trig;
    cg_u32 seq_start, seq_pos;
    cg_u16 seq_mul, seq_wait;
    cg_u32 list, list_pos, pat_pos;    /* offsets in the file */
    cg_u16 wait;
} CmChan;

typedef struct {
    const cg_u8 *d;               /* the music file */
    cg_u32 len, base;
    cg_u16 volume;                /* master volume, $80 = full (word +$18 of the original) */
    cg_u16 fading;
    CmChan ch[4];
    CmWrite write;
    void *ctx;
    int error;                    /* a bad pattern command (the original hangs): the player stops */
} CmPlayer;

void cm_init(CmPlayer *p, const cg_u8 *music, cg_u32 len, cg_u32 base, CmWrite write, void *ctx);
void cm_song(CmPlayer *p, int song);   /* 0 = song A (init_a), 1 = song B (init_b) */
void cm_tick(CmPlayer *p);             /* one 50 Hz step */
void cm_cleanup(CmPlayer *p);          /* audio interrupts and DMA off */
void cm_audio_irq(CmPlayer *p, int hw);   /* Paula channel hw has taken its sample: the loop part next */

#endif
