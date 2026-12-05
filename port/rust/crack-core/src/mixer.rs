//! Sound output, platform-free: the C core's mixer (`port/core/cg_mixer.c`: Paula-like effects, 4 channels, 0/3 left,
//! 1/2 right, 8 bit samples, cut after N frames, a new effect on a channel restarts it; and the music, the C music
//! player of the Amiga version on a Paula model, ticked at 50 Hz). The front end owns the audio device and pulls
//! stereo samples with `render`; the desktop app (cpal) and the iOS app (AVAudioEngine through crack-ffi) share it.
//! Until 2026-12-05 this was the mixer in Rust (with music.rs); cg_mixer.c is its port (the same samples).
use crate::assets::Assets;
use crate::intro2::Music;
use crate::SoundEvent;
use std::os::raw::c_int;

#[repr(C)]
struct CgMixer {
    _opaque: [u8; 0],
}
#[repr(C)]
struct CgSound {
    snd: u8,
    chan: u8,
    frames: i16,
    gain: i16,
    period: i16,
    looped: i16,
    offset: i32,
}
extern "C" {
    fn cg_mixer_init(m: *mut CgMixer, wav: *const *const u8, wav_len: *const u32, music: *const u8, music_len: u32, out_rate: f64) -> c_int;
    fn cg_mixer_play(m: *mut CgMixer, ev: *const CgSound);
    fn cg_mixer_song(m: *mut CgMixer, song: c_int);
    fn cg_mixer_volume(m: *mut CgMixer, v: f32);
    fn cg_mixer_stop(m: *mut CgMixer);
    fn cg_mixer_render(m: *mut CgMixer, l: *mut f32, r: *mut f32, n: c_int);
    fn cgx_size() -> usize;
}

pub struct Mixer {
    m: Vec<u64>, // the CgMixer (opaque); it points to 'static asset data only
    l: Vec<f32>,
    r: Vec<f32>,
}

// SAFETY: the CgMixer points to 'static data and to itself (the music callback context: it lives in the Vec's heap
// block, which does not move); used from one thread at a time (the mixer is behind a mutex)
unsafe impl Send for Mixer {}

impl Mixer {
    /// `out_rate`: sample rate of the output device.
    pub fn new(a: &Assets, out_rate: f64) -> Mixer {
        let wav: Vec<*const u8> = a.wavs.iter().map(|w| w.as_ptr()).collect();
        let len: Vec<u32> = a.wavs.iter().map(|w| w.len() as u32).collect();
        let music = crate::assets::music_file();
        let mut m = vec![0u64; unsafe { cgx_size() }.div_ceil(8)];
        let ok = unsafe { cg_mixer_init(m.as_mut_ptr() as *mut CgMixer, wav.as_ptr(), len.as_ptr(), music.as_ptr(), music.len() as u32, out_rate) };
        assert!(ok != 0, "the effect samples are not readable WAV files");
        Mixer { m, l: Vec::new(), r: Vec::new() }
    }
    fn mm(&mut self) -> *mut CgMixer {
        self.m.as_mut_ptr() as *mut CgMixer
    }

    /// Sound effect request of the game (`Flow::take_sounds`).
    pub fn play(&mut self, ev: &SoundEvent) {
        let e = CgSound {
            snd: ev.snd as u8,
            chan: ev.chan as u8,
            frames: ev.frames.min(i16::MAX as u32) as i16,
            gain: (ev.gain * 256.0).round() as i16,
            period: ev.period.min(i16::MAX as u32) as i16,
            looped: ev.looped.map_or(-1, |p| p.min(i16::MAX as u32) as i16),
            offset: ev.offset.min(i32::MAX as usize) as i32,
        };
        unsafe { cg_mixer_play(self.mm(), &e) };
    }

    /// Music request (`Flow::take_music`): the song starts (or changes) at once; `at` is not used (always 0).
    pub fn music(&mut self, m: &Music) {
        match *m {
            Music::Play { song, .. } => unsafe { cg_mixer_song(self.mm(), song.min(1) as c_int) },
            Music::Volume(v) => unsafe { cg_mixer_volume(self.mm(), v) },
            Music::Stop => unsafe { cg_mixer_stop(self.mm()) },
        }
    }

    /// Mix `n` stereo frames; `out(i, left, right)` receives each one (values may exceed -1..1: clamp when storing).
    pub fn render(&mut self, n: usize, mut out: impl FnMut(usize, f32, f32)) {
        self.l.resize(n, 0.0);
        self.r.resize(n, 0.0);
        let (l, r) = (self.l.as_mut_ptr(), self.r.as_mut_ptr());
        unsafe { cg_mixer_render(self.mm(), l, r, n as c_int) };
        for i in 0..n {
            out(i, self.l[i], self.r[i]);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::game::Snd;

    fn loudness(m: &mut Mixer, n: usize) -> f32 {
        let mut e = 0.0;
        m.render(n, |_, l, r| e += l * l + r * r);
        (e / n as f32).sqrt()
    }

    #[test]
    fn effect_is_cut_after_its_frames_and_restarts_per_channel() {
        let a = Assets::load();
        let mut m = Mixer::new(&a, 1000.0);
        m.play(&SoundEvent { snd: Snd::Explosion, frames: 2, chan: 0, offset: 0, gain: 1.0, period: 180, looped: None }); // 2 frames = 50 samples at 1 kHz
        let mut left = Vec::new();
        m.render(100, |_, l, r| {
            left.push(l);
            assert_eq!(r, 0.0); // channel 0 is left only
        });
        assert!(left[..50].iter().any(|&v| v != 0.0));
        assert!(left[50..].iter().all(|&v| v == 0.0));
    }

    #[test]
    fn score_sound_loops_until_stopped() {
        let mut m = Mixer::new(&Assets::load(), 44100.0);
        let ev = |p| SoundEvent { snd: Snd::Score, frames: 0, chan: 0, offset: 0, gain: 0.5, period: 180, looped: Some(p) };
        m.play(&ev(400));
        m.render(44100, |_, _, _| {}); // longer than the sample
        m.play(&ev(390)); // new pitch, same voice
        assert!(loudness(&mut m, 4410) > 0.0);
        m.play(&ev(0));
        assert_eq!(loudness(&mut m, 4410), 0.0);
    }

    #[test]
    fn music_plays_both_songs_fades_and_stops() {
        let mut m = Mixer::new(&Assets::load(), 44100.0);
        assert_eq!(loudness(&mut m, 4410), 0.0); // nothing before a song
        m.music(&Music::Play { song: 0, at: 0.0 });
        assert!(loudness(&mut m, 44100 * 3) > 0.01, "song A silent");
        m.music(&Music::Play { song: 1, at: 0.0 });
        let b = loudness(&mut m, 44100 * 3);
        assert!(b > 0.01, "song B silent");
        m.music(&Music::Volume(0.1));
        m.render(44100 / 25, |_, _, _| {}); // the next ticks take the volume
        assert!(loudness(&mut m, 44100) < b * 0.3, "fade");
        m.music(&Music::Stop);
        assert_eq!(loudness(&mut m, 4410), 0.0);
    }
}
