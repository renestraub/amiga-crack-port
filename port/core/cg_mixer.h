/* The sound output of the desktop, iOS and web versions (not the Amiga, which has Paula): Paula-like effect voices
 * (4 channels, 0/3 left, 1/2 right (v2: softened, effects placed by CgSound.pan), 8-bit samples, cut after N frames, a new effect on a channel restarts it, the
 * looping score sound) plus the music: the C music player (cg_music.c) on a model of Paula that plays its register
 * writes and raises the audio interrupt (cm_audio_irq), ticked every 1/50 s of output. Port of the former Rust
 * mixer.rs / music.rs, the same floating point operations in the same order (compile with -ffp-contract=off).
 * The front end owns the audio device and pulls stereo samples with cg_mixer_render. */
#ifndef CG_MIXER_H
#define CG_MIXER_H
#include "cg_game.h"
#include "cg_music.h"

#define CG_MIX_VOICES 8

typedef struct {
    int chan, snd;
    double pos, step, loop_start;
    unsigned long long left;   /* output samples until the voice is cut */
    float gain;
    float pl, pr;              /* v2: its share of the left / right output (place in cg_mixer.c) */
    cg_u8 looping;
} CgVoice;

typedef struct {   /* one Paula channel of the model */
    cg_u32 lc, ptr, rem;       /* registers as written (offset in the file), the sample being played, its bytes */
    cg_u16 len, per, vol;
    cg_u8 on;
    double pos;
} CgPaulaChan;

typedef struct {
    const cg_u8 *smp[CG_SND_COUNT];       /* the effect samples (8-bit unsigned PCM), in CG_SND_* order */
    cg_u32 smp_len[CG_SND_COUNT], smp_rate[CG_SND_COUNT];
    double out_rate;
    CgVoice v[CG_MIX_VOICES];
    int nv;
    /* the music */
    const cg_u8 *music;
    cg_u32 music_len;
    CmPlayer player;
    CgPaulaChan ch[4];
    cg_u16 intena, intreq;
    cg_u8 playing;
    double to_tick;
} CgMixer;

/* wav[i], wav_len[i]: the effect samples as WAV files (8-bit PCM) in CG_SND_* order; music: the original music file
 * (pointers for $20000); returns 0 when a WAV is not readable */
int cg_mixer_init(CgMixer *m, const cg_u8 *const *wav, const cg_u32 *wav_len, const cg_u8 *music, cg_u32 music_len,
                  double out_rate);
void cg_mixer_play(CgMixer *m, const CgSound *ev);   /* a sound request of the game */
void cg_mixer_song(CgMixer *m, int song);            /* the music: start (or change to) song 0 (A) / 1 (B) */
void cg_mixer_volume(CgMixer *m, float v);           /* its master volume 0..1 */
void cg_mixer_stop(CgMixer *m);
/* n stereo frames into l, r (values may exceed -1..1: clamp when storing) */
void cg_mixer_render(CgMixer *m, float *l, float *r, int n);

#endif
