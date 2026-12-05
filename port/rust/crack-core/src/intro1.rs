//! Intro 1 (Linel logo, `intro1.S`): the C core's intro 1 (`port/core/cg_intro1.c`, state and rules shared with the
//! Amiga version, and its software renderer `cg_intro1_render.c`) behind a Rust interface for the flow.
//! Screen: 356x284 lores (PAL overscan) plus a hires copyright line; `render` writes 712x284 (each lores pixel twice).
//! Until 2026-12-05 this file was intro 1 in Rust (port of `port/web/intro1/index.html`); cg_intro1.c is its port.
use crate::assets::Intro1Assets;
use std::cell::RefCell;
use std::os::raw::c_int;
use std::sync::Arc;

pub const W: usize = 356; // visible frame, lores
pub const H: usize = 284;
pub const FB_W: usize = 2 * W; // render buffer is hires
/// Copyright line: 0 = disk version (the HTML default), 1 = 1995 source.
pub const TEXTS: [&str; 2] = ["© 1988 by LINEL Switzerland", "© 1988-95 by René Straub"];

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Phase {
    Fade,
    Main,
    Presents,
    Delay,
    Wait,
    FadeOut,
    Done,
}
const PHASES: [Phase; 7] = [Phase::Fade, Phase::Main, Phase::Presents, Phase::Delay, Phase::Wait, Phase::FadeOut, Phase::Done];

#[repr(C)]
struct CgIntro1 {
    _opaque: [u8; 0],
}
extern "C" {
    fn cg_intro1_init(s: *mut CgIntro1, tab: *const u8);
    fn cg_intro1_step(s: *mut CgIntro1);
    fn cg_intro1_button(s: *mut CgIntro1, down: c_int);
    fn cg_intro1_click(s: *mut CgIntro1);
    fn cg_intro1_tables(bin: *const u8) -> *const u8;
    fn cg_intro1_render(s: *const CgIntro1, bin: *const u8, text: c_int, r: *mut u8, out: *mut u32);
    fn cgi1_size() -> usize;
    fn cgi1r_size() -> usize;
    fn cgi1_phase(s: *const CgIntro1) -> c_int;
}

pub struct Intro1 {
    a: Arc<Intro1Assets>,
    s: Vec<u64>,  // the CgIntro1 (opaque)
    scratch: RefCell<Vec<u8>>, // the CgIntro1Render (the page with the bobs)
    pub text: usize,
}

impl Intro1 {
    pub fn new(a: Arc<Intro1Assets>) -> Intro1 {
        let s = vec![0u64; unsafe { cgi1_size() }.div_ceil(8)];
        let scratch = RefCell::new(vec![0u8; unsafe { cgi1r_size() }]);
        let mut i = Intro1 { a, s, scratch, text: 0 };
        i.reset();
        i
    }
    fn sp(&self) -> *const CgIntro1 {
        self.s.as_ptr() as *const CgIntro1
    }
    fn sm(&mut self) -> *mut CgIntro1 {
        self.s.as_mut_ptr() as *mut CgIntro1
    }
    pub fn reset(&mut self) {
        let tab = unsafe { cg_intro1_tables(self.a.bin.as_ptr()) };
        unsafe { cg_intro1_init(self.sm(), tab) };
    }
    pub fn phase(&self) -> Phase {
        PHASES[unsafe { cgi1_phase(self.sp()) } as usize % 7]
    }
    pub fn done(&self) -> bool {
        self.phase() == Phase::Done
    }
    /// Mouse button, as in intro1.S: ends the animation (-> PRESENTS) or the final wait (-> fade-out); ignored in the
    /// fade-in, PRESENTS, the delay and the fade-out.
    pub fn button(&mut self, down: bool) {
        unsafe { cg_intro1_button(self.sm(), down as c_int) };
    }
    /// Key as a click (not in the original): Esc, Space, Enter.
    pub fn click(&mut self) {
        unsafe { cg_intro1_click(self.sm()) };
    }
    /// One 50 Hz frame.
    pub fn step(&mut self) {
        unsafe { cg_intro1_step(self.sm()) };
    }
    /// Render into `out` (712x284, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        assert!(out.len() >= FB_W * H);
        let mut scratch = self.scratch.borrow_mut();
        unsafe { cg_intro1_render(self.sp(), self.a.bin.as_ptr(), self.text.min(1) as c_int, scratch.as_mut_ptr(), out.as_mut_ptr()) };
    }
}
