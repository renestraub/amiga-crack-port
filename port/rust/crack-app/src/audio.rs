//! Audio output with cpal: the platform-free mixer of the core (`crack_core::mixer`: Paula-like effects + the music,
//! the C player of the Amiga version) pulled by the output stream. Silent if no device.
use crack_core::assets::Assets;
use crack_core::intro2::Music;
use crack_core::SoundEvent;

#[cfg(feature = "audio")]
mod imp {
    use super::*;
    use crack_core::mixer::Mixer;
    use cpal::traits::{DeviceTrait, HostTrait, StreamTrait};
    use std::sync::{Arc, Mutex};

    fn build<T>(device: &cpal::Device, cfg: &cpal::StreamConfig, mixer: Arc<Mutex<Mixer>>) -> Result<cpal::Stream, cpal::BuildStreamError>
    where
        T: cpal::SizedSample + cpal::FromSample<f32>,
    {
        let channels = cfg.channels as usize;
        device.build_output_stream(
            cfg,
            move |out: &mut [T], _| {
                mixer.lock().unwrap().render(out.len() / channels, |k, l, r| {
                    for (c, o) in out[k * channels..(k + 1) * channels].iter_mut().enumerate() {
                        let s = if channels == 1 { (l + r) * 0.5 } else if c == 0 { l } else if c == 1 { r } else { 0.0 };
                        *o = T::from_sample(s.clamp(-1.0, 1.0));
                    }
                });
            },
            |e| eprintln!("audio error: {e}"),
            None,
        )
    }

    pub struct Audio {
        mixer: Arc<Mutex<Mixer>>,
        _stream: Option<cpal::Stream>,
    }

    impl Audio {
        pub fn new(a: &Assets, mute: bool) -> Audio {
            let mut stream = None;
            let mut out_rate = 44100.0;
            let device = if mute { None } else { cpal::default_host().default_output_device() };
            let cfg = device.as_ref().and_then(|d| d.default_output_config().ok());
            if let Some(c) = &cfg {
                out_rate = c.sample_rate().0 as f64;
            }
            let mixer = Arc::new(Mutex::new(Mixer::new(a, out_rate)));
            if let (Some(device), Some(cfg)) = (device, cfg) {
                let sc: cpal::StreamConfig = cfg.clone().into();
                let r = match cfg.sample_format() {
                    cpal::SampleFormat::F32 => build::<f32>(&device, &sc, mixer.clone()),
                    cpal::SampleFormat::I16 => build::<i16>(&device, &sc, mixer.clone()),
                    cpal::SampleFormat::U16 => build::<u16>(&device, &sc, mixer.clone()),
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
            Audio { mixer, _stream: stream }
        }

        /// Intro 2 music request.
        pub fn music(&self, m: &Music) {
            self.mixer.lock().unwrap().music(m);
        }

        pub fn play(&self, ev: &SoundEvent) {
            if self._stream.is_some() {
                self.mixer.lock().unwrap().play(ev);
            }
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
        pub fn music(&self, _m: &Music) {}
    }
}

pub use imp::Audio;
