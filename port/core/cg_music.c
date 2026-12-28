/* The music player of Crack in C: see cg_music.h. Routine names and order as in port/amiga/music/player.s; the
 * 68000's word arithmetic is kept (16-bit wrap, signed / unsigned compares and divisions as there). */
#include "cg_music.h"

#define CH0 0x24                  /* the channel structures in the file (left-over values) */
#define CH_SIZE 0xA4
#define SILENCE 0x2B8             /* offsets in the file (labels of player.s) */
#define TAB_FALL 0x1B3F4
#define TAB_RISE 0x1B4F4
#define TAB_ARP 0x1B5F4
#define TAB_CURVE 0x1B2F4

/* reads from the file (bounds-checked: 0 outside); o must have no side effects */
#if CG_BIG_ENDIAN   /* the file's order: native reads (the 68000: o even, as the original reads it, move.w / .l) */
#define RD16(p, o) ((cg_u32)(o) < (p)->len && (p)->len - (cg_u32)(o) >= 2 ? *(const cg_u16 *)((p)->d + (o)) : (cg_u16)0)
#define RD32(p, o) ((cg_u32)(o) < (p)->len && (p)->len - (cg_u32)(o) >= 4 ? *(const cg_u32 *)((p)->d + (o)) : (cg_u32)0)
#else               /* any byte order: big-endian from the bytes (o near 2^32: outside, no wrap; code review L2) */
#define RD16(p, o) ((cg_u32)(o) < (p)->len && (p)->len - (cg_u32)(o) >= 2 ? (cg_u16)((p)->d[o] << 8 | (p)->d[(o) + 1]) : (cg_u16)0)
#define RD32(p, o) ((cg_u32)(o) < (p)->len && (p)->len - (cg_u32)(o) >= 4 ? (cg_u32)RD16(p, o) << 16 | RD16(p, (o) + 2) : (cg_u32)0)
#endif
static cg_u16 rd16(const CmPlayer *p, cg_u32 o) { return RD16(p, o); }   /* the same as functions (cm_init: small code) */
static cg_u32 rd32(const CmPlayer *p, cg_u32 o) { return RD32(p, o); }
/* a pointer in the file at o, as an offset in the file (0 stays 0); t: a cg_u32 temporary of the caller */
#define PTR(p, o, t) ((t) = RD32(p, o), (t) ? (t) - (p)->base : 0)

/* v / 128 rounded towards zero, as C's division and the original's divs.w #128, without a division routine (the
 * 68000 has none for 32 bits: vbcc calls __divs). Only non-negative values are shifted (>> of a negative value is
 * implementation-defined). Not for v = -2^31; the player's values are within +-2^22. Test: test/div128_test.c */
#define DIV128(v) ((v) < 0 ? -(-(v) >> 7) : (v) >> 7)

/* a 16 x 16 -> 32 bit signed multiplication. vbcc (also with its optimizer) widens both to 32 bits and builds a
 * 32 x 32 multiplication from three mulu.w; on the 68000 a single muls.w does it (inline assembler, no call). */
#if defined(__VBCC__) && defined(__M68K__)
cg_s32 cm_muls16(__reg("d0") cg_s16 a, __reg("d1") cg_s16 b) = "\tmuls.w\td1,d0";
#define MULS16(a, b) cm_muls16(a, b)
cg_u32 cm_mulu16(__reg("d0") cg_u16 a, __reg("d1") cg_u16 b) = "\tmulu.w\td1,d0";
#define MULU16(a, b) cm_mulu16(a, b)
#else
#define MULS16(a, b) ((cg_s32)(cg_s16)(a) * (cg_s16)(b))
#define MULU16(a, b) ((cg_u32)(cg_u16)(a) * (cg_u16)(b))
#endif

/* the Paula register writes: W16 a word register, W32 AUDx_LC (v = an offset in the file) */
#if CM_DIRECT   /* straight into the custom chips; LC = the address of the loaded file */
#define W16(p, reg, v) (*(volatile cg_u16 *)(0xDFF000 + (reg)) = (cg_u16)(v))
#define W32(p, reg, v) (*(volatile cg_u32 *)(0xDFF000 + (reg)) = (cg_u32)(p)->d + (v))
#else           /* through the callback */
#define W16(p, reg, v) ((p)->write ? (p)->write((p)->ctx, reg, 1, (cg_u32)(v)) : (void)0)
#define W32(p, reg, v) ((p)->write ? (p)->write((p)->ctx, reg, 2, (cg_u32)(v)) : (void)0)
#endif

/* a Paula channel's registers (AUDx, x = hw): AUD(hw) once per channel, then WA16 / WA32 with the offset of the
 * register (LC 0, LEN 4, PER 6, VOL 8). Direct: a pointer to them (one address register, (d16,An) writes instead of
 * an address computed per write); callback: the register number. */
#if CM_DIRECT
typedef volatile cg_u16 *CmAud;
#define AUD(hw) ((CmAud)(0xDFF000 + CM_AUD + 16 * (hw)))
#define WA16(p, a, off, v) ((a)[(off) >> 1] = (cg_u16)(v))
#define WA32(p, a, off, v) (*(volatile cg_u32 *)((a) + ((off) >> 1)) = (cg_u32)(p)->d + (v))
#else
typedef int CmAud;
#define AUD(hw) (CM_AUD + 16 * (hw))
#define WA16(p, a, off, v) W16(p, (a) + (off), v)
#define WA32(p, a, off, v) W32(p, (a) + (off), v)
#endif

/* ---------------------------------------------------------------- instruments (A0 = the channel) */
static void mods_off(CmChan *c)
{
    c->m[0].on = c->m[1].on = c->m[3].on = c->m[4].on = 0;
    c->m[0].value = c->m[1].value = c->m[3].value = c->m[4].value = 0;
    c->m[0].depth = c->m[1].depth = c->m[3].depth = c->m[4].depth = 0;
}
static void arp_on(CmChan *c)
{
    CmMod *m = &c->m[4];
    m->on = 1; m->once = 0; m->table = TAB_ARP; m->phase = 0; m->depth = 7; m->speed = 400;
}
static void env(CmChan *c, cg_u32 table, cg_s16 speed)   /* env_fall_fast / env_fall_slow / env_curve */
{
    CmMod *m = &c->m[0];
    m->on = 1; m->once = 1; m->table = table; m->phase = 0; m->speed = speed;
}
static void sample(CmChan *c, cg_u32 s, cg_u32 loop, cg_u16 len, cg_u16 looplen)
{
    c->sample = s; c->loop = loop; c->len = len; c->looplen = looplen;
}

static void instr_A10(CmChan *c) { mods_off(c); sample(c, SILENCE, SILENCE, 16, 16); c->m[3].base = 0; c->tie = 1; }
static void instr_A60(CmChan *c) { mods_off(c); sample(c, 0x2F34, 0x2F80, 1597, 1559); c->m[3].base = 40; c->tie = 1; arp_on(c); }
static void instr_A3C(CmChan *c)
{
    instr_A60(c); env(c, TAB_FALL, 200);
    c->m[0].table = TAB_RISE; c->m[3].base = 20; c->m[0].depth = 21; c->m[0].speed = 100;
}
static void instr_A92(CmChan *c) { sample(c, 0x19B4, SILENCE, 2752, 16); c->m[3].base = 54; c->tie = 1; arp_on(c); }
static void instr_AC0(CmChan *c) { env(c, TAB_FALL, 40); c->m[0].table = TAB_RISE; c->m[3].base = 15; c->m[0].depth = 16; }
static void instr_ADA(CmChan *c) { env(c, TAB_FALL, 200); c->m[0].table = TAB_RISE; c->m[3].base = 54; c->m[0].depth = 10; }
static void instr_AF4(CmChan *c) { env(c, TAB_FALL, 40); c->m[3].base = 15; c->m[0].depth = 16; }
static void instr_B06(CmChan *c)
{
    mods_off(c); sample(c, 0x3BAE, 0x3BBE, 9843, 9835); env(c, TAB_FALL, 40);
    c->m[0].table = TAB_RISE; c->m[3].base = 20; c->m[0].depth = 21; c->tie = 1;
}
static void instr_B46(CmChan *c) { instr_B06(c); c->m[3].base = 32; c->m[0].depth = 33; }
static void instr_B58(CmChan *c) { mods_off(c); sample(c, 0x197D1, 0x14668, 3473, 13894); c->tie = 0; c->m[3].base = 40; }
static void instr_B86(CmChan *c) { mods_off(c); sample(c, 0x11C94, 0x11CEE, 5313, 5268); c->m[3].base = 64; c->tie = 0; }
static void instr_BB2(CmChan *c) { mods_off(c); sample(c, 0xFCFE, SILENCE, 4043, 16); c->m[3].base = 64; c->tie = 0; }
static void instr_BDE(CmChan *c) { mods_off(c); sample(c, 0xD036, SILENCE, 5732, 16); c->m[3].base = 64; c->tie = 0; }
static void instr_C0A(CmChan *c) { mods_off(c); sample(c, 0x8892, SILENCE, 1897, 16); c->m[3].base = 64; c->tie = 0; }
static void instr_C36(CmChan *c) { instr_C0A(c); c->m[3].base = 35; }
static void instr_C42(CmChan *c)
{
    mods_off(c); sample(c, 0xC85E, 0xC88E, 1004, 980); c->tie = 0; env(c, TAB_FALL, 200);
    c->m[3].base = 44; c->m[0].depth = 20;
}
static void instr_C78(CmChan *c)
{
    mods_off(c); sample(c, 0xBF76, 0xBFAA, 1140, 1114); c->tie = 0; env(c, TAB_FALL, 200);
    c->m[3].base = 44; c->m[0].depth = 20;
}
static void instr_CBA(CmChan *c)
{
    mods_off(c); sample(c, 0xB300, 0xBDF6, 1595, 192); c->tie = 0; env(c, TAB_FALL, 40);
    c->m[3].base = 15; c->m[0].depth = 10;
}
static void instr_CAE(CmChan *c) { instr_CBA(c); c->m[3].base = 25; }
static void instr_CF0(CmChan *c) { instr_CBA(c); c->m[3].base = 20; c->m[0].depth = 15; }
static void instr_D02(CmChan *c)
{
    mods_off(c); sample(c, 0xA1A2, 0xA1FC, 2223, 2178); c->tie = 0; env(c, TAB_FALL, 200);
    c->m[3].base = 20; c->m[0].depth = 15;
}
static void instr_D38(CmChan *c)
{
    mods_off(c); sample(c, 0x9764, 0x9812, 1311, 1224); c->tie = 0; env(c, TAB_FALL, 200);
    c->m[3].base = 30; c->m[0].depth = 25;
}

/* the instrument at file offset o (the pointer of a p_instr command); 0 = unknown */
static int instrument(CmChan *c, cg_u32 o)
{
    switch (o) {
    case 0xA10: instr_A10(c); break;
    case 0xA3C: instr_A3C(c); break;
    case 0xA60: instr_A60(c); break;
    case 0xA92: instr_A92(c); break;
    case 0xAC0: instr_AC0(c); break;
    case 0xADA: instr_ADA(c); break;
    case 0xAF4: instr_AF4(c); break;
    case 0xB06: instr_B06(c); break;
    case 0xB46: instr_B46(c); break;
    case 0xB58: instr_B58(c); break;
    case 0xB86: instr_B86(c); break;
    case 0xBB2: instr_BB2(c); break;
    case 0xBDE: instr_BDE(c); break;
    case 0xC0A: instr_C0A(c); break;
    case 0xC36: instr_C36(c); break;
    case 0xC42: instr_C42(c); break;
    case 0xC78: instr_C78(c); break;
    case 0xCAE: instr_CAE(c); break;
    case 0xCBA: instr_CBA(c); break;
    case 0xCF0: instr_CF0(c); break;
    case 0xD02: instr_D02(c); break;
    case 0xD38: instr_D38(c); break;
    default: return 0;
    }
    return 1;
}

/* ---------------------------------------------------------------- the player */
static void chan_init(CmPlayer *p)
{
    int d0, k;
    for (d0 = 3; d0 >= 0; d0--) {
        CmChan *c = &p->ch[d0];
        for (k = 0; k < 5; k++) { c->m[k].on = 0; c->m[k].value = 0; }
        c->m[2].base = 0; c->m[3].base = 0; c->m[4].base = 400;
        c->m[0].once = 1; c->m[1].once = 1; c->m[2].once = 0; c->m[3].once = 0; c->m[4].once = 0;
        c->seq = 0;
        instr_A10(c);
        c->trig = 0;
        c->irq_src = (cg_u8)d0;
        c->hw = (cg_u8)d0;
    }
}

static void rewind_lists(CmPlayer *p)
{
    int k;
    for (k = 0; k < 4; k++) { p->ch[k].wait = 0; p->ch[k].list_pos = p->ch[k].list; }
}

static int next_pattern(CmPlayer *p, int d0);
static void rewind_all(CmPlayer *p)
{
    int d0 = 3;
    rewind_lists(p);
    do d0 = next_pattern(p, d0); while (--d0 >= 0);
}

/* channel d0: the next pattern of its list; the end of the list (0): every channel starts again, returns 4 */
static int next_pattern(CmPlayer *p, int d0)
{
    CmChan *c = &p->ch[d0];
    cg_u32 a = c->list_pos, pat = RD32(p, a);
    if (pat == 0) { rewind_all(p); chan_init(p); return 4; }
    c->pat_pos = pat - p->base;
    c->list_pos = a + 4;
    return d0;
}

static void note_on(CmChan *c)
{
    c->m[0].phase = 0; c->m[1].phase = 0;
    c->trig = c->tie ? 0x80 : 1;
}

static void do_patterns(CmPlayer *p)
{
    int d0;
    CmChan *c;   /* steps down with d0: no index x size */
restart:
    c = p->ch + 4;
    for (d0 = 3; d0 >= 0; d0--) {
        cg_u32 a, t;
        cg_u16 cmd;
        c--;
    count:
        if (c->wait) { c->wait--; continue; }
        a = c->pat_pos;
        for (;;) {
            cmd = RD16(p, a);
            a += 2;
            if (cmd == 0) {   /* end of the pattern */
                if (next_pattern(p, d0) == 4) goto restart;
                a = c->pat_pos;
                continue;
            }
            if (cmd == 1 || cmd == 2) {   /* note sequence */
                c->seq_trig = cmd == 2;
                c->seq = 1;
                c->seq_start = c->seq_pos = PTR(p, a, t);
                c->seq_mul = RD16(p, a + 4);
                a += 6;
                c->seq_wait = 0;
                note_on(c);
            } else if (cmd == 4) {   /* instrument; a new sample starts (tied: without the tick of silence) */
                if (!instrument(c, PTR(p, a, t))) { p->error = 1; return; }
                a += 4;
                if (c->sample != c->sample_old) {
                    c->sample_old = c->sample;
                    c->trig = c->tie_old ? 0x80 : 1;
                }
                c->tie_old = c->tie;
            } else if (cmd == 5) {   /* wait */
                c->wait = RD16(p, a);
                a += 2;
                c->pat_pos = a;
                goto count;
            } else if (cmd == 3) {   /* channel x plays on Paula channel y */
                int x = p->d[a], y = p->d[a + 1];
                a += 2;
                p->ch[x].trig = 1;
                W16(p, CM_DMACON, (cg_u32)1 << y);
                p->ch[x].hw = (cg_u8)y;
                p->ch[y].irq_src = (cg_u8)x;
            } else if (cmd & 0xFF80) {   /* a note: the period into the M4 base */
                c->m[4].base = (cg_s16)cmd;
                c->seq = 0;
                note_on(c);
            } else {   /* bad_command: the original hangs here */
                p->error = 1;
                return;
            }
        }
    }
}

static void do_sequences(CmPlayer *p)
{
    CmChan *c = p->ch + 4;   /* channels 3..0: a pointer stepping down (no index x size) */
    while (c != p->ch) {
        cg_u32 q;
        c--;
        if (!c->seq) continue;
        if (c->seq_wait == 0) {
            while (RD16(p, c->seq_pos) == 0) c->seq_pos = c->seq_start;
            q = (cg_u32)RD16(p, c->seq_pos) * c->seq_mul;
            {   cg_u32 r = (cg_u32)((cg_s32)(q >> 2) / 107);   /* q / 428 (428 = 4 x 107; no unsigned division for vbcc) */
                c->m[4].base = (cg_s16)(r > 0xFFFF ? q : r); }   /* divu overflow: the register stays */
            c->seq_wait = RD16(p, c->seq_pos + 2);
            c->seq_pos += 4;
            if (c->seq_trig) note_on(c);
        }
        c->seq_wait--;
    }
}

/* one modulator step (m: a CmMod *, no side effects): when on (and a one-shot not at its end), the next table value
 * x depth / 128; then base + value into the target. A macro: the 5 steps per channel unrolled, each with its fixed
 * target (chan_init), without a loop counter and a switch on it. */
#define MOD_STEP(p, m_, mod, target) do { \
        m_ = (mod);   /* once into the caller's pointer m_: vbcc -O=1 recomputes &c->m[k] per use, and \
                       * gives a pointer declared per step a register of its own */ \
        if (m_->on && ((cg_s16)m_->phase < 0x1000 || !m_->once)) { \
            cg_u32 o_; \
            cg_s32 v_; \
            if ((cg_s16)m_->phase >= 0x1000) m_->phase = (cg_u16)(m_->phase - 0x1000); \
            o_ = m_->table + (m_->phase >> 4); \
            v_ = MULS16(o_ < (p)->len ? (signed char)(p)->d[o_] : 0, m_->depth); \
            m_->value = (cg_s16)DIV128(v_); \
            m_->phase = (cg_u16)(m_->phase + m_->speed); \
        } \
        (target) = (cg_s16)(m_->base + m_->value); \
    } while (0)

static void do_modulators(CmPlayer *p)
{
    CmChan *c = p->ch + 4;   /* channels 3..0: a pointer stepping down; modulators 4..0 as in the original */
    CmMod *m;
    while (c != p->ch) {
        c--;
        MOD_STEP(p, m, &c->m[4], c->m[1].base);   /* period / shimmer -> the vibrato's base */
        MOD_STEP(p, m, &c->m[3], c->m[0].base);   /* level -> the envelope's base */
        /* M2 is skipped: never on (the file, chan_init; no instrument turns it on), its output CH_M2_OUT unread */
        MOD_STEP(p, m, &c->m[1], c->per);         /* vibrato -> period */
        MOD_STEP(p, m, &c->m[0], c->vol);         /* envelope -> volume */
    }
}

static void do_paula(CmPlayer *p)
{
    CmChan *c = p->ch + 4;   /* channels 3..0: a pointer stepping down */
    while (c != p->ch) {
        int hw = (--c)->hw;
        CmAud aud = AUD(hw);
        cg_u32 bit = (cg_u32)1 << hw, q;
        if (c->trig) {
            if (!(c->trig & 0x80)) {   /* a tick of silence before the new sample */
                c->trig = 0x80;
                W16(p, CM_DMACON, bit);
                W16(p, CM_INTENA, bit << 7);
                WA16(p, aud, 8, 0);
                continue;
            }
            c->trig = 0;   /* the sample into Paula, its audio interrupt on */
            WA16(p, aud, 4, 0x8000);
            W16(p, CM_INTREQ, bit << 7);
            W16(p, CM_INTENA, 0x8000 | bit << 7);
            WA16(p, aud, 4, c->len);
            WA32(p, aud, 0, c->sample);
            WA16(p, aud, 6, (cg_u16)c->per);
        }
        W16(p, CM_DMACON, 0x8000 | bit);
        q = MULU16(c->vol, p->volume);
        WA16(p, aud, 8, (cg_u16)((q >> 7) > 0xFFFF ? q : q >> 7));   /* divu #128 (overflow: the register stays) */
        WA16(p, aud, 6, (cg_u16)c->per);
    }
}

/* ---------------------------------------------------------------- interface */
void cm_init(CmPlayer *p, const cg_u8 *music, cg_u32 len, cg_u32 base, CmWrite write, void *ctx)
{
    int k, i;
    p->d = music; p->len = len; p->base = base; p->write = write; p->ctx = ctx; p->error = 0;
    p->volume = 0x80; p->fading = 0;
    for (k = 0; k < 4; k++) {   /* the left-over values of the file */
        CmChan *c = &p->ch[k];
        cg_u32 o = CH0 + CH_SIZE * k, s;
        for (i = 0; i < 5; i++) {
            CmMod *m = &c->m[i];
            cg_u32 f = o + 0x14 * i;
            m->on = music[f]; m->once = music[f + 1]; m->phase = rd16(p, f + 2);
            m->table = rd32(p, f + 4) - base;
            m->speed = (cg_s16)rd16(p, f + 8); m->depth = (cg_s16)rd16(p, f + 10);
            m->base = (cg_s16)rd16(p, f + 12); m->value = (cg_s16)rd16(p, f + 14);
        }
        c->vol = (cg_s16)rd16(p, o + 0x64); c->per = (cg_s16)rd16(p, o + 0x66);
        c->sample = rd32(p, o + 0x68) - base; c->sample_old = rd32(p, o + 0x6C) - base;
        c->len = rd16(p, o + 0x70); c->loop = rd32(p, o + 0x72) - base; c->looplen = rd16(p, o + 0x76);
        c->trig = music[o + 0x78]; c->tie = music[o + 0x79]; c->tie_old = music[o + 0x7A];
        c->hw = music[o + 0x80]; c->m2_out = (cg_s16)rd16(p, o + 0x82);
        c->seq = music[o + 0x84]; c->seq_trig = music[o + 0x85];
        c->seq_start = rd32(p, o + 0x86) - base; c->seq_mul = rd16(p, o + 0x8A);
        c->seq_pos = rd32(p, o + 0x8C) - base; c->seq_wait = rd16(p, o + 0x90);
        c->list = rd32(p, o + 0x92) - base; c->list_pos = rd32(p, o + 0x96) - base;
        c->pat_pos = rd32(p, o + 0x9A) - base; c->wait = rd16(p, o + 0x9E);
        s = rd32(p, o + 0xA0) - base - CH0;
        c->irq_src = (cg_u8)(s < 4 * CH_SIZE ? (cg_s32)s / CH_SIZE : k);
    }
}

void cm_song(CmPlayer *p, int song)   /* init_a / init_b, song_start */
{
    static const cg_u32 LISTS[2][4] = {{0x1760, 0x17E4, 0x1878, 0x1934}, {0x176C, 0x17F0, 0x1888, 0x1940}};
    int k;
    for (k = 0; k < 4; k++) p->ch[k].list = LISTS[song ? 1 : 0][k];
    p->volume = 0x80;
    p->fading = 0;
    rewind_all(p);
    chan_init(p);
    W16(p, CM_INTENA, 0xC780);   /* audio_hook */
}

void cm_tick(CmPlayer *p)
{
    if (p->error) return;
    do_patterns(p);
    if (p->error) return;
    do_sequences(p);
    do_modulators(p);
    do_paula(p);
}

void cm_cleanup(CmPlayer *p)
{
    W16(p, CM_INTENA, 0x0780);
    W16(p, CM_DMACON, 0x000F);
}

void cm_audio_irq(CmPlayer *p, int hw)   /* audio_int_work */
{
    const CmChan *s = &p->ch[p->ch[hw & 3].irq_src & 3];
    int reg = CM_AUD + 16 * (hw & 3);
    cg_u32 bit = (cg_u32)1 << (hw & 3);
    W16(p, reg + 4, s->looplen);
    W32(p, reg, s->loop);
    W16(p, CM_INTREQ, bit << 7);
    W16(p, CM_INTENA, bit << 7);
}
