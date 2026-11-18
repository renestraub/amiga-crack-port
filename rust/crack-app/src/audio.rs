//! Paula-like sound: 4 channels (0,3 left, 1,2 right), 8 bit samples, cut after N frames. Silent if no audio device.
//! Plus the intro 2 music: the two MP3s of the HTML port, decoded in a background thread at start.
use crack_core::assets::{Assets, Wav};
use crack_core::intro2::Music;
use crack_core::SoundEvent;

#[cfg(feature = "audio")]
mod imp {
    use super::*;
    use crack_core::Snd;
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

    /// Decoded song: interleaved 16 bit PCM.
    pub(crate) struct Song {
        pub(crate) rate: f64,
        pub(crate) ch: usize,
        pub(crate) data: Vec<i16>,
    }

    /// Music player state (HTML: two `<audio>` elements, one plays at a time).
    #[derive(Default)]
    struct MusicState {
        songs: [Option<Arc<Song>>; 2], // filled by the decoder thread
        cur: Option<usize>,
        pos: f64, // seconds; stays at its start value until the song is decoded
        vol: f32,
    }

    pub(crate) fn decode_mp3(bytes: &'static [u8]) -> Option<Song> {
        use symphonia::core::{audio::SampleBuffer, codecs::DecoderOptions, errors::Error, formats::FormatOptions, io::MediaSourceStream, meta::MetadataOptions, probe::Hint};
        let mss = MediaSourceStream::new(Box::new(std::io::Cursor::new(bytes)), Default::default());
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

    pub struct Audio {
        music: Arc<Mutex<MusicState>>,
        voices: Arc<Mutex<Vec<Voice>>>,
        samples: Vec<(Snd, Arc<Vec<f32>>, u32)>,
        out_rate: f64,
        _stream: Option<cpal::Stream>,
    }

    fn conv(w: &Wav) -> Arc<Vec<f32>> {
        Arc::new(w.data.iter().map(|&b| (b as f32 - 128.0) / 128.0).collect())
    }

    fn build<T>(device: &cpal::Device, cfg: &cpal::StreamConfig, voices: Arc<Mutex<Vec<Voice>>>, music: Arc<Mutex<MusicState>>) -> Result<cpal::Stream, cpal::BuildStreamError>
    where
        T: cpal::SizedSample + cpal::FromSample<f32>,
    {
        let channels = cfg.channels as usize;
        let dt = 1.0 / cfg.sample_rate.0 as f64;
        device.build_output_stream(
            cfg,
            move |out: &mut [T], _| {
                let mut vs = voices.lock().unwrap();
                let mut ms = music.lock().unwrap();
                let song = ms.cur.and_then(|i| ms.songs[i].clone());
                for frame in out.chunks_mut(channels) {
                    let (mut l, mut r) = (0.0f32, 0.0f32);
                    if let Some(sg) = &song {
                        let i = (ms.pos * sg.rate) as usize * sg.ch;
                        if i + sg.ch <= sg.data.len() {
                            let a = sg.data[i] as f32 / 32768.0 * ms.vol;
                            let b = sg.data[i + sg.ch - 1] as f32 / 32768.0 * ms.vol;
                            l += a;
                            r += b;
                            ms.pos += dt;
                        }
                    }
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
        pub fn new(a: &Assets, songs: [&'static [u8]; 2], mute: bool) -> Audio {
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
            let music = Arc::new(Mutex::new(MusicState { vol: 1.0, ..Default::default() }));
            let mut out_rate = 44100.0;
            let mut stream = None;
            if !mute {
                if let Some(device) = cpal::default_host().default_output_device() {
                    if let Ok(cfg) = device.default_output_config() {
                        out_rate = cfg.sample_rate().0 as f64;
                        let sc: cpal::StreamConfig = cfg.clone().into();
                        let r = match cfg.sample_format() {
                            cpal::SampleFormat::F32 => build::<f32>(&device, &sc, voices.clone(), music.clone()),
                            cpal::SampleFormat::I16 => build::<i16>(&device, &sc, voices.clone(), music.clone()),
                            cpal::SampleFormat::U16 => build::<u16>(&device, &sc, voices.clone(), music.clone()),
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
            if stream.is_some() {
                let (m, songs) = (music.clone(), songs);
                std::thread::spawn(move || {
                    for (i, bytes) in songs.into_iter().enumerate() {
                        match decode_mp3(bytes) {
                            Some(s) => m.lock().unwrap().songs[i] = Some(Arc::new(s)),
                            None => eprintln!("music {i}: MP3 decoding failed"),
                        }
                    }
                });
            }
            Audio { music, voices, samples, out_rate, _stream: stream }
        }

        /// Intro 2 music request.
        pub fn music(&self, m: &Music) {
            let mut ms = self.music.lock().unwrap();
            match *m {
                Music::Play { song, at } => {
                    ms.cur = Some(song.min(1));
                    ms.pos = at;
                    ms.vol = 1.0;
                }
                Music::Volume(v) => ms.vol = v,
                Music::Stop => {
                    ms.cur = None;
                    ms.vol = 1.0;
                }
            }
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
        pub fn new(_a: &Assets, _songs: [&'static [u8]; 2], _mute: bool) -> Audio {
            Audio
        }
        pub fn play(&self, _ev: &SoundEvent) {}
        pub fn music(&self, _m: &Music) {}
    }
}

pub use imp::Audio;

#[cfg(all(test, feature = "audio"))]
mod tests {
    #[test]
    fn intro_music_decodes() {
        let a = crack_core::assets::Intro2Assets::load();
        for (bytes, min_s) in [(a.music_a, 10.0), (a.music_b, 150.0)] {
            let t = std::time::Instant::now();
            let s = super::imp::decode_mp3(bytes).expect("decode");
            let secs = s.data.len() as f64 / s.ch as f64 / s.rate;
            println!("{} Hz, {} ch, {:.1} s, decoded in {:?}", s.rate, s.ch, secs, t.elapsed());
            assert!(secs > min_s && s.data.iter().any(|&v| v != 0));
        }
    }
}
#[allow(dead_code)]
fn _unused(_: &Wav) {}
