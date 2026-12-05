//! The music with the C player of the Amiga version (`port/core/cg_music.c`, compiled by build.rs, checked against
//! the original 68000 player write by write) and a model of Paula, the Amiga's sound chip, that plays its register
//! writes: 4 DMA channels reading 8-bit samples from the music file, period and volume per channel, the audio
//! interrupt when a channel takes a new sample (the player then hands it the loop part, `cm_audio_irq`), channels 0/3
//! left, 1/2 right. The mixer (`mixer.rs`) owns it, ticks the player at 50 Hz in its audio thread and pulls samples.
//!
//! Music file: the original (`port/assets/intro2/sound/music.bin` = `amiga/data/Sound/Music`, pointers for $20000).
use std::os::raw::{c_int, c_void};

#[repr(C)]
struct CmPlayer {
    _opaque: [u8; 0],
}
type CmWrite = extern "C" fn(ctx: *mut c_void, reg: c_int, width: c_int, value: u32);
extern "C" {
    fn cm_init(p: *mut CmPlayer, music: *const u8, len: u32, base: u32, write: Option<CmWrite>, ctx: *mut c_void);
    fn cm_song(p: *mut CmPlayer, song: c_int);
    fn cm_tick(p: *mut CmPlayer);
    fn cm_cleanup(p: *mut CmPlayer);
    fn cm_audio_irq(p: *mut CmPlayer, hw: c_int);
    fn cmg_size() -> usize;
    fn cmg_volume(p: *mut CmPlayer, v: u32);
}

const PAL_CLOCK: f64 = 3_546_895.0; // Paula's clock (PAL): a sample byte lasts `period` clocks
const BASE: u32 = 0x20000; // the address the original file's pointers are for
const DMACON: c_int = 0x96;
const INTENA: c_int = 0x9A;
const INTREQ: c_int = 0x9C;
const AUD: c_int = 0xA0;

#[derive(Default, Clone, Copy)]
struct Chan {
    lc: u32, // registers as written: sample start (offset in the file), length in words, period, volume 0..64
    len: u16,
    per: u16,
    vol: u16,
    on: bool,  // DMA running
    ptr: u32,  // the sample being played (taken from lc / len at the start and at each restart)
    rem: u32,  // its length in bytes
    pos: f64,  // position in it (bytes)
}

#[derive(Default)]
struct Paula {
    ch: [Chan; 4],
    intena: u16,
    intreq: u16,
}

impl Paula {
    /// Channel k takes lc / len (DMA start, or the end of the sample): its audio interrupt request.
    fn take(&mut self, k: usize) {
        let c = &mut self.ch[k];
        c.ptr = c.lc;
        c.rem = if c.len == 0 { 0x20000 } else { c.len as u32 * 2 };
        c.pos = 0.0;
        self.intreq |= 0x80 << k;
    }

    fn write(&mut self, reg: c_int, width: c_int, v: u32) {
        let set = v & 0x8000 != 0;
        let bits = (v & 0x7FFF) as u16;
        match reg {
            DMACON => {
                for k in 0..4 {
                    if bits >> k & 1 != 0 {
                        if set && !self.ch[k].on {
                            self.ch[k].on = true;
                            self.take(k);
                        } else if !set {
                            self.ch[k].on = false;
                        }
                    }
                }
            }
            INTENA => self.intena = if set { self.intena | bits } else { self.intena & !bits },
            INTREQ => self.intreq = if set { self.intreq | bits } else { self.intreq & !bits },
            r if (AUD..AUD + 0x40).contains(&r) => {
                let c = &mut self.ch[((r - AUD) / 16) as usize];
                match ((r - AUD) % 16, width) {
                    (0, 2) => c.lc = v,
                    (4, _) => c.len = v as u16,
                    (6, _) => c.per = v as u16,
                    (8, _) => c.vol = (v as u16).min(64),
                    _ => {}
                }
            }
            _ => {}
        }
    }

    /// An audio interrupt is due: enabled (master bit 14 and the channel's bit) and requested.
    fn irq_due(&self) -> bool {
        self.intena & 0x4000 != 0 && self.intena & self.intreq & 0x780 != 0
    }
}

extern "C" fn paula_write(ctx: *mut c_void, reg: c_int, width: c_int, value: u32) {
    // SAFETY: ctx is the Paula of the Inner that called the player; no other reference to it is alive meanwhile
    unsafe { (*(ctx as *mut Paula)).write(reg, width, value) }
}

struct Inner {
    paula: Paula,
    player: Vec<u64>, // the CmPlayer (opaque, cmg_size bytes)
}

/// The music: the C player and Paula. `song` / `volume` / `stop` from the flow's requests, `render` in the audio
/// thread (ticks the player every 1/50 s of output).
pub struct MusicPlayer {
    inner: Box<Inner>, // boxed: the player keeps a pointer to the Paula (its callback context)
    data: &'static [u8],
    out_rate: f64,
    playing: bool,
    to_tick: f64, // output samples until the next tick
}

// SAFETY: the raw pointers inside (the player's pointer to the music file and to the Paula) point into data owned by
// or borrowed for 'static by this struct; it is used from one thread at a time (the mixer is behind a mutex).
unsafe impl Send for MusicPlayer {}

impl MusicPlayer {
    pub fn new(data: &'static [u8], out_rate: f64) -> MusicPlayer {
        let words = unsafe { cmg_size() }.div_ceil(8);
        let mut inner = Box::new(Inner { paula: Paula::default(), player: vec![0u64; words] });
        let ctx = &mut inner.paula as *mut Paula as *mut c_void;
        unsafe { cm_init(inner.player.as_mut_ptr() as *mut CmPlayer, data.as_ptr(), data.len() as u32, BASE, Some(paula_write), ctx) };
        MusicPlayer { inner, data, out_rate, playing: false, to_tick: 0.0 }
    }

    fn p(&mut self) -> *mut CmPlayer {
        self.inner.player.as_mut_ptr() as *mut CmPlayer
    }

    /// The pending audio interrupts, as the Amiga's level 4 handler (`runtime.s` music_level4): the first requested
    /// channel (0 first, also one whose interrupt is off, as the original) to `cm_audio_irq`, until none is due.
    fn service(&mut self) {
        for _ in 0..8 {
            if !self.inner.paula.irq_due() {
                return;
            }
            let req = self.inner.paula.intreq >> 7 & 0xF;
            let k = req.trailing_zeros() as c_int;
            let p = self.p();
            unsafe { cm_audio_irq(p, k) };
        }
    }

    /// Start (or change to) song 0 (A) or 1 (B), master volume full. The player state goes on from the last song (as on
    /// the Amiga, where it is initialised only when the file is loaded).
    pub fn song(&mut self, song: usize) {
        if !self.playing {
            for c in self.inner.paula.ch.iter_mut() {
                c.vol = 0; // hw.c music_start: the volumes 0 before the song
            }
            self.to_tick = 0.0;
        }
        self.playing = true;
        let p = self.p();
        unsafe { cm_song(p, song.min(1) as c_int) };
        self.service();
    }

    /// Master volume 0..1 (the player's $80 = 1).
    pub fn volume(&mut self, v: f32) {
        let p = self.p();
        unsafe { cmg_volume(p, (v.clamp(0.0, 1.0) * 128.0 + 1e-4) as u32) };
    }

    pub fn stop(&mut self) {
        if self.playing {
            let p = self.p();
            unsafe { cm_cleanup(p) };
            for c in self.inner.paula.ch.iter_mut() {
                c.on = false; // hw.c music_stop: audio DMA and volumes off
                c.vol = 0;
            }
            self.playing = false;
        }
    }

    /// Add `n` output samples to `l` / `r` (`out(i, left, right)`, values of one channel up to 0.5).
    pub fn render(&mut self, n: usize, mut out: impl FnMut(usize, f32, f32)) {
        if !self.playing {
            return;
        }
        let per_tick = self.out_rate / 50.0;
        for i in 0..n {
            if self.to_tick <= 0.0 {
                let p = self.p();
                unsafe { cm_tick(p) };
                self.service();
                self.to_tick += per_tick;
            }
            self.to_tick -= 1.0;
            let (mut l, mut r) = (0.0f32, 0.0f32);
            for k in 0..4 {
                let c = self.inner.paula.ch[k];
                if !c.on || c.per == 0 {
                    continue;
                }
                let at = c.ptr as usize + c.pos as usize;
                let s = self.data.get(at).map_or(0.0, |&b| b as i8 as f32 / 128.0) * c.vol as f32 / 64.0 * 0.5;
                if k == 0 || k == 3 {
                    l += s;
                } else {
                    r += s;
                }
                let c = &mut self.inner.paula.ch[k];
                c.pos += PAL_CLOCK / c.per as f64 / self.out_rate;
                if c.pos >= c.rem as f64 {
                    let over = c.pos - c.rem as f64;
                    self.inner.paula.take(k); // the end of the sample: the registers again, an interrupt request
                    let c = &mut self.inner.paula.ch[k];
                    c.pos = over.min(c.rem as f64 - 1.0).max(0.0);
                    self.service();
                }
            }
            out(i, l, r);
        }
    }
}

#[cfg(test)]
mod tests {
    use super::*;

    fn music() -> &'static [u8] {
        include_bytes!(concat!(env!("CARGO_MANIFEST_DIR"), "/../../assets/intro2/sound/music.bin"))
    }

    fn loudness(m: &mut MusicPlayer, n: usize) -> f32 {
        let mut e = 0.0;
        m.render(n, |_, l, r| e += l * l + r * r);
        (e / n as f32).sqrt()
    }

    #[test]
    fn plays_both_songs_fades_and_stops() {
        let mut m = MusicPlayer::new(music(), 44100.0);
        assert_eq!(loudness(&mut m, 4410), 0.0); // nothing before a song
        m.song(0);
        let a = loudness(&mut m, 44100 * 3);
        assert!(a > 0.01, "song A silent: {a}");
        m.song(1);
        let b = loudness(&mut m, 44100 * 3);
        assert!(b > 0.01, "song B silent: {b}");
        m.volume(0.1);
        m.render(44100 / 25, |_, _, _| {}); // the next ticks take the volume
        let quiet = loudness(&mut m, 44100);
        assert!(quiet < b * 0.3, "fade: {quiet} vs {b}");
        m.stop();
        assert_eq!(loudness(&mut m, 4410), 0.0);
    }

    #[test]
    fn audio_interrupt_gives_the_loop_part() {
        // song B: after its first ticks every started channel has taken its sample and got its loop part (the
        // interrupt request served and disabled again)
        let mut m = MusicPlayer::new(music(), 44100.0);
        m.song(1);
        m.render(44100, |_, _, _| {});
        let pa = &m.inner.paula;
        assert!(pa.ch.iter().any(|c| c.on));
        assert_eq!(pa.intena & pa.intreq & 0x780, 0, "an audio interrupt left pending");
    }
}
