//! Paula-like sound: 4 channels (0,3 left, 1,2 right), 8 bit samples, cut after N frames. Silent if no audio device.
use crack_core::assets::{Assets, Wav};
use crack_core::{Snd, SoundEvent};

#[cfg(feature = "audio")]
mod imp {
    use super::*;
    use cpal::traits::{DeviceTrait, HostTrait, StreamTrait};
    use std::sync::{Arc, Mutex};

    struct Voice {
        chan: usize,
        data: Arc<Vec<f32>>,
        pos: f64,
        step: f64,
        left: u64, // output samples until the voice is cut
        gain: f32,
    }

    pub struct Audio {
        voices: Arc<Mutex<Vec<Voice>>>,
        samples: Vec<(Snd, Arc<Vec<f32>>, u32)>,
        out_rate: f64,
        _stream: Option<cpal::Stream>,
    }

    fn conv(w: &Wav) -> Arc<Vec<f32>> {
        Arc::new(w.data.iter().map(|&b| (b as f32 - 128.0) / 128.0).collect())
    }

    fn build<T>(device: &cpal::Device, cfg: &cpal::StreamConfig, voices: Arc<Mutex<Vec<Voice>>>) -> Result<cpal::Stream, cpal::BuildStreamError>
    where
        T: cpal::SizedSample + cpal::FromSample<f32>,
    {
        let channels = cfg.channels as usize;
        device.build_output_stream(
            cfg,
            move |out: &mut [T], _| {
                let mut vs = voices.lock().unwrap();
                for frame in out.chunks_mut(channels) {
                    let (mut l, mut r) = (0.0f32, 0.0f32);
                    for v in vs.iter_mut() {
                        if v.left == 0 {
                            continue;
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
                    for (c, o) in frame.iter_mut().enumerate() {
                        let s = if channels == 1 { (l + r) * 0.5 } else if c == 0 { l } else if c == 1 { r } else { 0.0 };
                        *o = T::from_sample(s.clamp(-1.0, 1.0));
                    }
                }
                vs.retain(|v| v.left > 0);
            },
            |e| eprintln!("audio error: {e}"),
            None,
        )
    }

    impl Audio {
        pub fn new(a: &Assets, mute: bool) -> Audio {
            let s = &a.sounds;
            let samples = vec![
                (Snd::Brick, conv(&s.brick), s.brick.rate),
                (Snd::Wall, conv(&s.wall), s.wall.rate),
                (Snd::Paddle, conv(&s.paddle), s.paddle.rate),
                (Snd::Explosion, conv(&s.explosion), s.explosion.rate),
                (Snd::Fanfare, conv(&s.fanfare), s.fanfare.rate),
                (Snd::Shot, conv(&s.shot), s.shot.rate),
            ];
            let voices = Arc::new(Mutex::new(Vec::new()));
            let mut out_rate = 44100.0;
            let mut stream = None;
            if !mute {
                if let Some(device) = cpal::default_host().default_output_device() {
                    if let Ok(cfg) = device.default_output_config() {
                        out_rate = cfg.sample_rate().0 as f64;
                        let sc: cpal::StreamConfig = cfg.clone().into();
                        let r = match cfg.sample_format() {
                            cpal::SampleFormat::F32 => build::<f32>(&device, &sc, voices.clone()),
                            cpal::SampleFormat::I16 => build::<i16>(&device, &sc, voices.clone()),
                            cpal::SampleFormat::U16 => build::<u16>(&device, &sc, voices.clone()),
                            _ => Err(cpal::BuildStreamError::StreamConfigNotSupported),
                        };
                        match r {
                            Ok(s) => {
                                if s.play().is_ok() {
                                    stream = Some(s);
                                }
                            }
                            Err(e) => eprintln!("audio disabled: {e}"),
                        }
                    }
                }
            }
            Audio { voices, samples, out_rate, _stream: stream }
        }

        pub fn play(&self, ev: &SoundEvent) {
            if self._stream.is_none() {
                return;
            }
            let Some((_, data, rate)) = self.samples.iter().find(|s| s.0 == ev.snd) else { return };
            let left = if ev.frames == 0 { u64::MAX } else { ((ev.frames as f64 * 0.02 + 0.01) * self.out_rate) as u64 };
            let v = Voice { chan: ev.chan, data: data.clone(), pos: ev.offset as f64, step: *rate as f64 / self.out_rate, left, gain: ev.gain };
            let mut vs = self.voices.lock().unwrap();
            vs.retain(|o| o.chan != ev.chan); // a new effect on the same channel restarts it
            vs.push(v);
        }
    }
}

#[cfg(not(feature = "audio"))]
mod imp {
    use super::*;
    pub struct Audio;
    impl Audio {
        pub fn new(_a: &Assets, _mute: bool) -> Audio {
            Audio
        }
        pub fn play(&self, _ev: &SoundEvent) {}
    }
}

pub use imp::Audio;
#[allow(dead_code)]
fn _unused(_: &Wav) {}
