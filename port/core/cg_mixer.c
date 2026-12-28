/* The sound output: see cg_mixer.h. Port of the former Rust mixer.rs and music.rs (same operations, same order). */
#include "cg_mixer.h"

#define PAL_CLOCK 3546895.0   /* Paula's clock (PAL): a sample byte lasts `period` clocks */
#define BASE 0x20000          /* the address the original music file's pointers are for */
#define FOREVER 0xFFFFFFFFFFFFFFFFull
/* master gain of the whole mix (desktop, iOS, web): music and effects reach full scale (the 8-bit samples use their
 * whole range), much louder than other apps' audio at the same device volume; 0.35 = about -9 dB (René 2026-12-24,
 * compared with the music player: 0.2 = -14 dB and 0.28 = -11 dB a bit too low on iPhone, iPad and macOS; before,
 * 2026-12-21: -10 dB too loud on the iPad) */
#define MASTER_GAIN 0.35f
/* v2 (René 2026-12-21): Paula's channels are hard left / right; each side gets a part of the other (as emulators do),
 * an effect placed by the game (CgSound.pan) moves within the same range: left = SIDE_NEAR / SIDE_FAR */
#define SIDE_NEAR 0.75f
#define SIDE_FAR (1.0f - SIDE_NEAR)
static void place(CgVoice *v, int chan, int pan)
{
    float p = pan < 0 ? (chan == 0 || chan == 3 ? 0.0f : 1.0f) : (float)pan / 256.0f;   /* 0 = left .. 1 = right */
    v->pr = SIDE_FAR + (SIDE_NEAR - SIDE_FAR) * p;
    v->pl = 1.0f - v->pr;
}

/* ---------------------------------------------------------------- WAV (8-bit PCM: chunk 'fmt ' rate, 'data') */
static cg_u32 le32(const cg_u8 *p) { return (cg_u32)p[0] | (cg_u32)p[1] << 8 | (cg_u32)p[2] << 16 | (cg_u32)p[3] << 24; }

static int wav(const cg_u8 *b, cg_u32 n, const cg_u8 **data, cg_u32 *len, cg_u32 *rate)
{
    cg_u32 p = 12;
    *rate = 0;
    while (p <= n && n - p >= 8) {   /* (code review L1: no sum that can wrap in 32 bits) */
        cg_u32 sz = le32(b + p + 4), room = n - (p + 8);
        if (b[p] == 'f' && b[p + 1] == 'm' && b[p + 2] == 't' && b[p + 3] == ' ' && p + 16 <= n) *rate = le32(b + p + 12);
        if (b[p] == 'd' && b[p + 1] == 'a' && b[p + 2] == 't' && b[p + 3] == 'a') {
            *data = b + p + 8; *len = sz > room ? room : sz;   /* a cut file: what is there */
            return 1;
        }
        if (sz >= room) break;   /* the next chunk would start past the end */
        p += 8 + sz + (sz & 1);
    }
    return 0;
}

/* ---------------------------------------------------------------- the Paula model (the music) */
static void take(CgMixer *m, int k)   /* channel k takes lc / len (DMA start, end of the sample): its interrupt request */
{
    CgPaulaChan *c = &m->ch[k];
    c->ptr = c->lc;
    c->rem = c->len == 0 ? 0x20000 : (cg_u32)c->len * 2;
    c->pos = 0.0;
    m->intreq |= (cg_u16)(0x80 << k);
}

static void paula_write(void *ctx, int reg, int width, cg_u32 v)
{
    CgMixer *m = (CgMixer *)ctx;
    int set = (v & 0x8000) != 0, k;
    cg_u16 bits = (cg_u16)(v & 0x7FFF);
    if (reg == CM_DMACON) {
        for (k = 0; k < 4; k++)
            if ((bits >> k) & 1) {
                if (set && !m->ch[k].on) { m->ch[k].on = 1; take(m, k); }
                else if (!set) m->ch[k].on = 0;
            }
    } else if (reg == CM_INTENA) m->intena = (cg_u16)(set ? m->intena | bits : m->intena & ~bits);
    else if (reg == CM_INTREQ) m->intreq = (cg_u16)(set ? m->intreq | bits : m->intreq & ~bits);
    else if (reg >= CM_AUD && reg < CM_AUD + 0x40) {
        CgPaulaChan *c = &m->ch[(reg - CM_AUD) / 16];
        int r = (reg - CM_AUD) % 16;
        if (r == 0 && width == 2) c->lc = v;
        else if (r == 4) c->len = (cg_u16)v;
        else if (r == 6) c->per = (cg_u16)v;
        else if (r == 8) c->vol = (cg_u16)((cg_u16)v > 64 ? 64 : (cg_u16)v);
    }
}

/* the pending audio interrupts, as the Amiga's level 4 handler (runtime: music_level4): the first requested channel
 * (0 first, also one whose interrupt is off, as the original) to cm_audio_irq, until none is due */
static void service(CgMixer *m)
{
    int n, k;
    for (n = 0; n < 8; n++) {
        int req;
        if (!((m->intena & 0x4000) && (m->intena & m->intreq & 0x780))) return;
        req = (m->intreq >> 7) & 0xF;
        for (k = 0; k < 4 && !((req >> k) & 1); k++) {}
        cm_audio_irq(&m->player, k);
    }
}

void cg_mixer_song(CgMixer *m, int song)
{
    int k;
    if (!m->playing) {
        for (k = 0; k < 4; k++) m->ch[k].vol = 0;   /* hw.c music_start: the volumes 0 before the song */
        m->to_tick = 0.0;
    }
    m->playing = 1;
    cm_song(&m->player, song > 1 ? 1 : song);
    service(m);
}

void cg_mixer_volume(CgMixer *m, float v)
{
    float c = v < 0.0f ? 0.0f : v > 1.0f ? 1.0f : v;
    m->player.volume = (cg_u16)(cg_u32)(c * 128.0f + 1e-4f);
}

void cg_mixer_stop(CgMixer *m)
{
    int k;
    if (!m->playing) return;
    cm_cleanup(&m->player);
    for (k = 0; k < 4; k++) { m->ch[k].on = 0; m->ch[k].vol = 0; }   /* hw.c music_stop: audio DMA and volumes off */
    m->playing = 0;
}

/* ---------------------------------------------------------------- effects */
int cg_mixer_init(CgMixer *m, const cg_u8 *const *wavs, const cg_u32 *wav_len, const cg_u8 *music, cg_u32 music_len,
                  double out_rate)
{
    unsigned char *p = (unsigned char *)m;
    unsigned int i;
    for (i = 0; i < sizeof(*m); i++) p[i] = 0;
    for (i = 0; i < CG_SND_COUNT; i++)
        if (!wav(wavs[i], wav_len[i], &m->smp[i], &m->smp_len[i], &m->smp_rate[i])) return 0;
    m->out_rate = out_rate;
    m->music = music; m->music_len = music_len;
    cm_init(&m->player, music, music_len, BASE, paula_write, m);
    return 1;
}

static void remove_voice(CgMixer *m, int i)   /* keeps the order of the others (the order of the sum) */
{
    for (; i + 1 < m->nv; i++) m->v[i] = m->v[i + 1];
    m->nv--;
}

static void push_voice(CgMixer *m, const CgVoice *v)
{
    if (m->nv < CG_MIX_VOICES) m->v[m->nv++] = *v;
}

void cg_mixer_play(CgMixer *m, const CgSound *ev)
{
    int i, chan = ev->chan, snd = ev->snd;
    double rate;
    CgVoice v;
    if (snd < 0 || snd >= CG_SND_COUNT) return;   /* (code review L3: was snd & 15 into arrays of CG_SND_COUNT) */
    rate = (double)m->smp_rate[snd];
    if (ev->looped >= 0) {   /* ScoreSound: loops with a changing Paula period (the rate stands for 180) until period 0 */
        double step, pos;
        if (ev->looped == 0) {
            for (i = m->nv - 1; i >= 0; i--) if (m->v[i].chan == chan && m->v[i].looping) remove_voice(m, i);
            return;
        }
        step = rate / m->out_rate * 180.0 / (double)ev->looped;
        for (i = 0; i < m->nv; i++) if (m->v[i].chan == chan && m->v[i].looping) { m->v[i].step = step; return; }
        pos = (double)(ev->offset < 0 ? 0 : ev->offset);
        for (i = m->nv - 1; i >= 0; i--) if (m->v[i].chan == chan) remove_voice(m, i);
        v.chan = chan; v.snd = snd; v.pos = pos; v.step = step; v.left = FOREVER; v.gain = (float)ev->gain / 256.0f;
        v.loop_start = pos; v.looping = 1;
        place(&v, chan, ev->pan);
        push_voice(m, &v);
        return;
    }
    v.chan = chan; v.snd = snd;
    v.pos = (double)(ev->offset < 0 ? 0 : ev->offset);
    v.left = ev->frames <= 0 ? FOREVER : (unsigned long long)(((double)ev->frames * 0.02 + 0.01) * m->out_rate);
    v.step = rate / m->out_rate * 180.0 / (double)(ev->period < 1 ? 1 : ev->period);
    v.gain = (float)ev->gain / 256.0f;
    v.loop_start = 0.0; v.looping = 0;
    place(&v, chan, ev->pan);
    for (i = m->nv - 1; i >= 0; i--) if (m->v[i].chan == chan) remove_voice(m, i);   /* a new effect restarts the channel */
    push_voice(m, &v);
}

/* ---------------------------------------------------------------- output */
static void music_frame(CgMixer *m, float *l, float *r)
{
    int k;
    if (m->to_tick <= 0.0) {
        cm_tick(&m->player);
        service(m);
        m->to_tick += m->out_rate / 50.0;
    }
    m->to_tick -= 1.0;
    for (k = 0; k < 4; k++) {
        CgPaulaChan *c = &m->ch[k];
        cg_u32 at;
        float s;
        if (!c->on || c->per == 0) continue;
        at = c->ptr + (cg_u32)c->pos;
        s = (at < m->music_len ? (float)(signed char)m->music[at] / 128.0f : 0.0f) * (float)c->vol / 64.0f * 0.5f;
        if (k == 0 || k == 3) { *l += s * SIDE_NEAR; *r += s * SIDE_FAR; } else { *l += s * SIDE_FAR; *r += s * SIDE_NEAR; }
        c->pos += PAL_CLOCK / (double)c->per / m->out_rate;
        if (c->pos >= (double)c->rem) {
            double over = c->pos - (double)c->rem, lim;
            take(m, k);   /* the end of the sample: the registers again, an interrupt request */
            lim = (double)c->rem - 1.0;
            c->pos = over < lim ? over : lim;
            if (c->pos < 0.0) c->pos = 0.0;
            service(m);
        }
    }
}

void cg_mixer_render(CgMixer *m, float *l, float *r, int n)
{
    int i, k;
    for (i = 0; i < n; i++) {
        float ml = 0.0f, mr = 0.0f;
        if (m->playing) music_frame(m, &ml, &mr);
        for (k = 0; k < m->nv; k++) {
            CgVoice *v = &m->v[k];
            cg_u32 len = m->smp_len[v->snd];
            cg_u32 j;
            float s;
            if (v->left == 0) continue;
            if (v->looping && v->pos >= (double)len) v->pos -= (double)len - v->loop_start;
            j = (cg_u32)v->pos;
            if (v->pos >= (double)len) { v->left = 0; continue; }
            s = ((float)m->smp[v->snd][j] - 128.0f) / 128.0f * v->gain * 0.6f;
            ml += s * v->pl; mr += s * v->pr;
            v->pos += v->step;
            v->left--;
        }
        l[i] = ml * MASTER_GAIN; r[i] = mr * MASTER_GAIN;
    }
    for (k = m->nv - 1; k >= 0; k--) if (m->v[k].left == 0) remove_voice(m, k);
}
