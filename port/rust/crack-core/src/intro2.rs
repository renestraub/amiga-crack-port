//! Intro 2 (Herby Stone carves the logo, `intro2.S`): the C core's intro 2 (`port/core/cg_intro2.c`, state and rules
//! shared with the Amiga version, and its software renderer `cg_intro2_render.c`) behind a Rust interface for the flow.
//! Screen: 320x230 (208 lores rows + a hires copyright line below); `render` writes 640x230 (each lores pixel twice).
//! The music is played by the front end (the mixer): `take_music()` returns the requests.
//! Until 2026-12-05 this file was intro 2 in Rust (port of `port/web/intro2/index.html`); cg_intro2.c is its port.
use crate::assets::Intro2Assets;
use std::cell::RefCell;
use std::os::raw::c_int;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 230;
pub const FB_W: usize = 2 * W; // render buffer is hires

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Phase {
    Boot,
    Reveal,
    Main,
    Fade,
    Done,
}
const PHASES: [Phase; 5] = [Phase::Boot, Phase::Reveal, Phase::Main, Phase::Fade, Phase::Done];

/// Music request for the front end (HTML: two `<audio>` elements).
#[derive(Clone, Copy, PartialEq, Debug)]
pub enum Music {
    /// Start song 0 (A) or 1 (B) at `at` seconds; the other song stops.
    Play { song: usize, at: f64 },
    /// Volume 0..1 of the playing song.
    Volume(f32),
    Stop,
}

#[repr(C)]
struct CgIntro2 {
    _opaque: [u8; 0],
}
extern "C" {
    fn cg_intro2_init(s: *mut CgIntro2, anim: *const u8, scroll: *const u8, font: *const u8);
    fn cg_intro2_reset(s: *mut CgIntro2);
    fn cg_intro2_step(s: *mut CgIntro2);
    fn cg_intro2_click(s: *mut CgIntro2);
    fn cg_intro2_take_music(s: *mut CgIntro2, out: *mut [i16; 2], max: c_int) -> c_int;
    fn cg_intro2_section(bin: *const u8, i: c_int) -> *const u8;
    fn cg_intro2_render(s: *const CgIntro2, bin: *const u8, r: *mut u8, out: *mut u32);
    fn cgi2_size() -> usize;
    fn cgi2r_size() -> usize;
    fn cgi2_phase(s: *const CgIntro2) -> c_int;
    fn cgi2_counter(s: *const CgIntro2) -> c_int;
}

pub struct Intro2 {
    a: Arc<Intro2Assets>,
    s: Vec<u64>,                // the CgIntro2 (opaque)
    scratch: RefCell<Vec<u8>>, // the CgIntro2Render (the picture)
}

impl Intro2 {
    pub fn new(a: Arc<Intro2Assets>) -> Intro2 {
        let mut s = vec![0u64; unsafe { cgi2_size() }.div_ceil(8)];
        let b = a.bin.as_ptr();
        unsafe { cg_intro2_init(s.as_mut_ptr() as *mut CgIntro2, cg_intro2_section(b, 0), cg_intro2_section(b, 1), cg_intro2_section(b, 2)) };
        let scratch = RefCell::new(vec![0u8; unsafe { cgi2r_size() }]);
        Intro2 { a, s, scratch }
    }
    fn sp(&self) -> *const CgIntro2 {
        self.s.as_ptr() as *const CgIntro2
    }
    fn sm(&mut self) -> *mut CgIntro2 {
        self.s.as_mut_ptr() as *mut CgIntro2
    }
    pub fn reset(&mut self) {
        unsafe { cg_intro2_reset(self.sm()) };
    }
    pub fn phase(&self) -> Phase {
        PHASES[unsafe { cgi2_phase(self.sp()) } as usize % 5]
    }
    pub fn counter(&self) -> i32 {
        unsafe { cgi2_counter(self.sp()) }
    }
    pub fn done(&self) -> bool {
        self.phase() == Phase::Done
    }
    pub fn take_music(&mut self) -> Vec<Music> {
        let mut ev = [[0i16; 2]; 8];
        let n = unsafe { cg_intro2_take_music(self.sm(), ev.as_mut_ptr(), 8) }.max(0) as usize;
        ev[..n]
            .iter()
            .map(|e| match e[0] {
                0 => Music::Play { song: e[1] as usize, at: 0.0 },
                1 => Music::Volume(e[1] as u16 as f32 / 16384.0), // (v / 128) squared
                _ => Music::Stop,
            })
            .collect()
    }
    /// Left mouse button: quits the intro (main loop: btst #6,$bfe001 -> Break -> DelScr fade-out).
    pub fn click(&mut self) {
        unsafe { cg_intro2_click(self.sm()) };
    }
    /// One 50 Hz frame.
    pub fn step(&mut self) {
        unsafe { cg_intro2_step(self.sm()) };
    }
    /// Render into `out` (640x230, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        assert!(out.len() >= FB_W * H);
        let mut scratch = self.scratch.borrow_mut();
        unsafe { cg_intro2_render(self.sp(), self.a.bin.as_ptr(), scratch.as_mut_ptr(), out.as_mut_ptr()) };
    }
}
