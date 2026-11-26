//! Sound output, platform-free: Paula-like effects (4 channels, 0/3 left, 1/2 right, 8 bit samples, cut after N
//! frames, a new effect on a channel restarts it) plus the intro 2 music (decoded PCM). The front end owns the audio
//! device and pulls stereo samples with `render`; the desktop app (cpal) and the iOS app (AVAudioEngine through
//! crack-ffi) share this code. Moved here from crack-app/src/audio.rs (2026-11-20), same output.
use crate::assets::{Assets, Wav};
use crate::intro2::Music;
use crate::{Snd, SoundEvent};
use std::sync::Arc;

/// Decoded song: interleaved 16 bit PCM.
pub struct Song {
    pub rate: f64,
    pub ch: usize,
    pub data: Vec<i16>,
}

struct Voice {
    chan: usize,
    data: Arc<Vec<f32>>,
    pos: f64,
    step: f64,
    left: u64, // output samples until the voice is cut
    gain: f32,
    loop_start: Option<f64>, // looping voice: back to here at the end of the sample
}

pub struct Mixer {
    samples: Vec<(Snd, Arc<Vec<f32>>, u32)>,
    out_rate: f64,
    voices: Vec<Voice>,
    songs: [Option<Arc<Song>>; 2], // set by the front end once decoded
    cur: Option<usize>,
    pos: f64, // seconds; stays at its start value until the song is decoded
    vol: f32,
}

fn conv(w: &Wav) -> Arc<Vec<f32>> {
    Arc::new(w.data.iter().map(|&b| (b as f32 - 128.0) / 128.0).collect())
}

impl Mixer {
    /// `out_rate`: sample rate of the output device.
    pub fn new(a: &Assets, out_rate: f64) -> Mixer {
        let s = &a.sounds;
        let samples = vec![
            (Snd::Brick, conv(&s.brick), s.brick.rate),
            (Snd::Wall, conv(&s.wall), s.wall.rate),
            (Snd::Paddle, conv(&s.paddle), s.paddle.rate),
            (Snd::Explosion, conv(&s.explosion), s.explosion.rate),
            (Snd::Fanfare, conv(&s.fanfare), s.fanfare.rate),
            (Snd::Shot, conv(&s.shot), s.shot.rate),
            (Snd::Score, conv(&s.score), s.score.rate),
            (Snd::Plopp, conv(&s.plopp), s.plopp.rate),
        ];
        Mixer { samples, out_rate, voices: Vec::new(), songs: [None, None], cur: None, pos: 0.0, vol: 1.0 }
    }

    /// A decoded intro 2 song (0 = A, 1 = B).
    pub fn set_song(&mut self, i: usize, s: Song) {
        if i < 2 {
            self.songs[i] = Some(Arc::new(s));
        }
    }

    /// Sound effect request of the game (`Flow::take_sounds`).
    pub fn play(&mut self, ev: &SoundEvent) {
        let Some((_, data, rate)) = self.samples.iter().find(|s| s.0 == ev.snd) else { return };
        if let Some(period) = ev.looped {
            // ScoreSound: loops with a changing Paula period (the sample rate stands for period 180) until period 0
            if period == 0 {
                self.voices.retain(|o| o.chan != ev.chan || o.loop_start.is_none());
                return;
            }
            let step = *rate as f64 / self.out_rate * 180.0 / period as f64;
            if let Some(v) = self.voices.iter_mut().find(|v| v.chan == ev.chan && v.loop_start.is_some()) {
                v.step = step;
                return;
            }
            let pos = ev.offset as f64;
            self.voices.retain(|o| o.chan != ev.chan);
            self.voices.push(Voice { chan: ev.chan, data: data.clone(), pos, step, left: u64::MAX, gain: ev.gain, loop_start: Some(pos) });
            return;
        }
        let left = if ev.frames == 0 { u64::MAX } else { ((ev.frames as f64 * 0.02 + 0.01) * self.out_rate) as u64 };
        let v = Voice { chan: ev.chan, data: data.clone(), pos: ev.offset as f64, step: *rate as f64 / self.out_rate * 180.0 / ev.period.max(1) as f64, left, gain: ev.gain, loop_start: None };
        self.voices.retain(|o| o.chan != ev.chan); // a new effect on the same channel restarts it
        self.voices.push(v);
    }

    /// Intro 2 music request (`Flow::take_music`).
    pub fn music(&mut self, m: &Music) {
        match *m {
            Music::Play { song, at } => {
                self.cur = Some(song.min(1));
                self.pos = at;
                self.vol = 1.0;
            }
            Music::Volume(v) => self.vol = v,
            Music::Stop => {
                self.cur = None;
                self.vol = 1.0;
            }
        }
    }

    /// Mix `n` stereo frames; `out(i, left, right)` receives each one (values may exceed -1..1: clamp when storing).
    pub fn render(&mut self, n: usize, mut out: impl FnMut(usize, f32, f32)) {
        let dt = 1.0 / self.out_rate;
        let song = self.cur.and_then(|i| self.songs[i].clone());
        for k in 0..n {
            let (mut l, mut r) = (0.0f32, 0.0f32);
            if let Some(sg) = &song {
                let i = (self.pos * sg.rate) as usize * sg.ch;
                if i + sg.ch <= sg.data.len() {
                    l += sg.data[i] as f32 / 32768.0 * self.vol;
                    r += sg.data[i + sg.ch - 1] as f32 / 32768.0 * self.vol;
                    self.pos += dt;
                }
            }
            for v in self.voices.iter_mut() {
                if v.left == 0 {
                    continue;
                }
                if let Some(s) = v.loop_start {
                    if v.pos >= v.data.len() as f64 {
                        v.pos -= v.data.len() as f64 - s;
                    }
                }
                let i = v.pos as usize;
                if i >= v.data.len() {
                    v.left = 0;
                    continue;
                }
                let s = v.data[i] * v.gain * 0.6;
                if v.chan == 0 || v.chan == 3 {
                    l += s;
                } else {
                    r += s;
                }
                v.pos += v.step;
                v.left -= 1;
            }
            out(k, l, r);
        }
        self.voices.retain(|v| v.left > 0);
    }
}

/// MP3 -> PCM (feature `mp3`, symphonia; the two intro 2 songs: ~160 ms on a Mac, run it off the main thread).
#[cfg(feature = "mp3")]
pub fn decode_mp3(bytes: &[u8]) -> Option<Song> {
    use symphonia::core::{audio::SampleBuffer, codecs::DecoderOptions, errors::Error, formats::FormatOptions, io::MediaSourceStream, meta::MetadataOptions, probe::Hint};
    let mss = MediaSourceStream::new(Box::new(std::io::Cursor::new(bytes.to_vec())), Default::default());
    let mut hint = Hint::new();
    hint.with_extension("mp3");
    let probed = symphonia::default::get_probe().format(&hint, mss, &FormatOptions::default(), &MetadataOptions::default()).ok()?;
    let mut format = probed.format;
    let track = format.default_track()?;
    let tid = track.id;
    let rate = track.codec_params.sample_rate? as f64;
    let mut dec = symphonia::default::get_codecs().make(&track.codec_params, &DecoderOptions::default()).ok()?;
    let (mut data, mut ch) = (Vec::new(), 1);
    loop {
        let packet = match format.next_packet() {
            Ok(p) => p,
            Err(_) => break, // end of stream
        };
        if packet.track_id() != tid {
            continue;
        }
        match dec.decode(&packet) {
            Ok(buf) => {
                let spec = *buf.spec();
                ch = spec.channels.count();
                let mut sb = SampleBuffer::<i16>::new(buf.capacity() as u64, spec);
                sb.copy_interleaved_ref(buf);
                data.extend_from_slice(sb.samples());
            }
            Err(Error::DecodeError(_)) => continue,
            Err(_) => break,
        }
    }
    Some(Song { rate, ch, data })
}

#[cfg(test)]
mod tests {
    use super::*;
    use crate::game::Snd;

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
        m.play(&SoundEvent { snd: Snd::Brick, frames: 0, chan: 1, offset: 0, gain: 1.0, period: 180, looped: None });
        m.play(&SoundEvent { snd: Snd::Wall, frames: 0, chan: 1, offset: 0, gain: 1.0, period: 180, looped: None });
        assert_eq!(m.voices.len(), 1); // same channel: restarted
    }

    #[test]
    fn score_sound_loops_until_stopped() {
        let mut m = Mixer::new(&Assets::load(), 44100.0);
        let ev = |p| SoundEvent { snd: Snd::Score, frames: 0, chan: 0, offset: 0, gain: 0.5, period: 180, looped: Some(p) };
        m.play(&ev(400));
        m.render(44100, |_, _, _| {}); // longer than the sample
        m.play(&ev(390)); // new pitch, same voice
        assert_eq!(m.voices.len(), 1);
        let mut loud = false;
        m.render(4410, |_, l, _| loud |= l != 0.0);
        assert!(loud);
        m.play(&ev(0));
        assert!(m.voices.is_empty());
    }
}
