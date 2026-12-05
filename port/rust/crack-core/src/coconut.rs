//! Coconut game (CCNut / CCNInt of game.s, 1987 Christian Haller, graphics Orlando): the C core's coconut game
//! (`port/core/cg_coconut.c`, state and rules shared with the Amiga version, and its software renderer
//! `cg_coconut_render.c`) behind a Rust interface for the flow. Herby Stone catches falling coconuts in his bowl for
//! 1583 frames; 320x256. Additions (not in the HTML page): visible pause text, a click ends the pause, clicks between
//! two frames count.
//! Until 2026-12-05 this file was the coconut game in Rust (port of `port/web/coconut/index.html`); cg_coconut.c is
//! its port.
use crate::assets::CoconutAssets;
use std::cell::RefCell;
use std::os::raw::c_int;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 256;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Key {
    Left,
    Right,
    Jump,
}

#[repr(C)]
struct CgCoconut {
    _opaque: [u8; 0],
}
extern "C" {
    fn cg_coconut_init(c: *mut CgCoconut, hupf: *const u8, anim: *const u8, mv: *const u8, pal: *const u8, digits: *const u8, seed: u32);
    fn cg_coconut_step(c: *mut CgCoconut);
    fn cg_coconut_result(c: *const CgCoconut) -> c_int;
    fn cg_coconut_quit(c: *mut CgCoconut);
    fn cg_coconut_toggle_pause(c: *mut CgCoconut);
    fn cg_coconut_mouse(c: *mut CgCoconut, dx: i32);
    fn cg_coconut_button(c: *mut CgCoconut, down: c_int);
    fn cg_coconut_key(c: *mut CgCoconut, key: c_int, down: c_int);
    fn cg_coconut_section(bin: *const u8, i: c_int) -> *const u8;
    fn cg_coconut_render(c: *const CgCoconut, bin: *const u8, r: *mut u8, out: *mut u32);
    fn cgc_size() -> usize;
    fn cgc_nuts(c: *const CgCoconut) -> c_int;
    fn cgc_paused(c: *const CgCoconut) -> c_int;
    fn cgc_probe(c: *const CgCoconut, out: *mut c_int);
    fn cgcr_size() -> usize;
}

pub struct Coconut {
    a: Arc<CoconutAssets>,
    c: Vec<u64>,               // the CgCoconut (opaque)
    scratch: RefCell<Vec<u8>>, // the CgCoconutRender (the picture)
}

impl Coconut {
    /// `_font`: the game font (the pause text now comes from coconut.bin).
    pub fn new(a: Arc<CoconutAssets>, _font: &[u8], seed: u32) -> Coconut {
        let mut c = vec![0u64; unsafe { cgc_size() }.div_ceil(8)];
        let b = a.bin.as_ptr();
        unsafe {
            let sec = |i| cg_coconut_section(b, i);
            cg_coconut_init(c.as_mut_ptr() as *mut CgCoconut, sec(0), sec(1), sec(2), sec(3), sec(4), seed);
        }
        let scratch = RefCell::new(vec![0u8; unsafe { cgcr_size() }]);
        Coconut { a, c, scratch }
    }
    fn cp(&self) -> *const CgCoconut {
        self.c.as_ptr() as *const CgCoconut
    }
    fn cm(&mut self) -> *mut CgCoconut {
        self.c.as_mut_ptr() as *mut CgCoconut
    }

    /// Set when the game is over (NutCounter) or was left with Esc (0 coconuts count).
    pub fn result(&self) -> Option<i32> {
        let r = unsafe { cg_coconut_result(self.cp()) };
        if r < 0 {
            None
        } else {
            Some(r)
        }
    }
    pub fn nuts(&self) -> i32 {
        unsafe { cgc_nuts(self.cp()) }
    }
    /// Esc: leave the game.
    pub fn quit(&mut self) {
        unsafe { cg_coconut_quit(self.cm()) };
    }
    pub fn is_paused(&self) -> bool {
        unsafe { cgc_paused(self.cp()) != 0 }
    }
    pub fn toggle_pause(&mut self) {
        unsafe { cg_coconut_toggle_pause(self.cm()) };
    }
    /// Raw horizontal mouse movement: only its direction per frame counts (AskMouse). In 1/65536 pixels for C.
    pub fn mouse_motion(&mut self, dx: f64) {
        unsafe { cg_coconut_mouse(self.cm(), (dx * 65536.0).round().clamp(-1e9, 1e9) as i32) };
    }
    /// Mouse button / tap: jump (ends a pause).
    pub fn button(&mut self, down: bool) {
        unsafe { cg_coconut_button(self.cm(), down as c_int) };
    }
    pub fn key(&mut self, k: Key, down: bool) {
        let key = match k {
            Key::Left => 0,
            Key::Right => 1,
            Key::Jump => 2,
        };
        unsafe { cg_coconut_key(self.cm(), key, down as c_int) };
    }
    /// For test scripts: (Herby x, image, coconut x, image).
    #[doc(hidden)]
    pub fn probe(&self) -> (i32, i32, i32, i32) {
        let mut o = [0 as c_int; 4];
        unsafe { cgc_probe(self.cp(), o.as_mut_ptr()) };
        (o[0], o[1], o[2], o[3])
    }
    /// One 50 Hz frame (one CCNInt call).
    pub fn step(&mut self) {
        unsafe { cg_coconut_step(self.cm()) };
    }
    /// Render into `out` (320x256, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        assert!(out.len() >= W * H);
        let mut scratch = self.scratch.borrow_mut();
        unsafe { cg_coconut_render(self.cp(), self.a.bin.as_ptr(), scratch.as_mut_ptr(), out.as_mut_ptr()) };
    }
}
