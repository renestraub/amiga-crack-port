//! Hall of fame (`ListScore`, `DoHiScore`, `GetName` of game.s): the C core's hall of fame (`port/core/cg_hiscore.c`,
//! state and rules shared with the Amiga version, and its software renderer `cg_hiscore_render.c`) behind a Rust
//! interface for the flow. Screen 320x200: the list scrolls in a masked 176x160 window of the picture; a new high
//! score lets Herby walk in and chisel the name into the sign.
//! Until 2026-12-05 this file was the hall of fame in Rust (port of `port/web/hiscore/index.html`); cg_hiscore.c is
//! its port. The input conversion stays here: mouse / drag / wheel distances become whole mouse counts.
use crate::assets::HiscoreAssets;
use std::cell::RefCell;
use std::os::raw::c_int;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 200;
/// Mouse pixels per mouse-counter step (same scale as the HTML page).
pub const COUNT_PX: f64 = 2.5;
/// The scrolling list window in the 320x200 picture: x, y, width, height (CopyToPic: 176x160 at 144,13).
pub const LIST_RECT: (f64, f64, f64, f64) = (144.0, 13.0, 176.0, 160.0);
/// Attract display (idle from the menu): closed after 15 s.
pub const ATTRACT_FRAMES: u32 = 750;

/// How the hall of fame is opened (HTML: `?score=N`, `?attract=1` or plain).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Mode {
    Browse,
    Attract,
    /// After a game: score in displayed units (game score x 10).
    NewScore(i64),
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum HiResult {
    /// The list was closed (Esc; attract: any key/button or the 15 s timeout).
    Closed { timeout: bool },
    /// The score does not make the list.
    NoEntry,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum HiKey {
    Char(char),
    Backspace,
    Enter,
    Esc,
    Up,
    Down,
    PageUp,
    PageDown,
    Home,
    End,
    Other,
}

/// GetPosition: list position 1..100 for a score (score/10, as stored in the list), 0 = below the list.
pub fn get_position(list: &[(String, i64)], score: i64) -> usize {
    (1..=list.len().min(100)).find(|&d2| list[d2 - 1].1 <= score).unwrap_or(0)
}

/// DoHiScore: does a score (displayed units, game score x 10) make the list? Position 0 or 100 does not,
/// and then the original returns at once: the hall of fame is not shown at all.
pub fn qualifies(list: &[(String, i64)], shown: i64) -> bool {
    let pos = get_position(list, shown.div_euclid(10));
    pos != 0 && pos < 100
}

#[repr(C)]
#[derive(Clone, Copy)]
struct CgHiEntry {
    name: [u8; 8],
    score: i32,
}
#[repr(C)]
struct CgHiscore {
    _opaque: [u8; 0],
}
extern "C" {
    fn cg_hiscore_init(h: *mut CgHiscore, anim: *const u8, stored: *const CgHiEntry, mode: c_int, shown: i32, seed: u32);
    fn cg_hiscore_step(h: *mut CgHiscore);
    fn cg_hiscore_key(h: *mut CgHiscore, key: c_int, ch: c_int);
    fn cg_hiscore_mouse_down(h: *mut CgHiscore);
    fn cg_hiscore_scroll(h: *mut CgHiscore, counts: c_int);
    fn cg_hiscore_can_close(h: *const CgHiscore) -> c_int;
    fn cg_hiscore_entering_name(h: *const CgHiscore) -> c_int;
    fn cg_hiscore_section(bin: *const u8, i: c_int) -> *const u8;
    fn cg_hiscore_render(h: *const CgHiscore, bin: *const u8, r: *mut u8, out: *mut u32);
    fn cgh_size() -> usize;
    fn cghr_size() -> usize;
    fn cgh_result(h: *const CgHiscore) -> c_int;
    fn cgh_cheat(h: *const CgHiscore) -> c_int;
    fn cgh_closed(h: *const CgHiscore) -> c_int;
    fn cgh_img_x(h: *const CgHiscore) -> c_int;
    fn cgh_set_blink(h: *mut CgHiscore, on: c_int);
    fn cgh_take_saved(h: *mut CgHiscore) -> c_int;
    fn cgh_entries(h: *const CgHiscore) -> *const CgHiEntry;
}

// CG_HK_* of cg_hiscore.h
const K_CHAR: c_int = 0;
const K_BACKSPACE: c_int = 1;
const K_ENTER: c_int = 2;
const K_ESC: c_int = 3;
const K_UP: c_int = 4;
const K_DOWN: c_int = 5;
const K_PGUP: c_int = 6;
const K_PGDOWN: c_int = 7;
const K_HOME: c_int = 8;
const K_END: c_int = 9;
const K_OTHER: c_int = 11;

/// A typed character for the name (CodeTabelle of game.s): A-Z, 0-9, '-', '=', ' ', '?'; '.' and ',' give '.',
/// '/' gives '?'; 0 = not accepted.
fn name_char(c: char) -> c_int {
    let c = c.to_ascii_uppercase();
    if c.is_ascii_uppercase() || c.is_ascii_digit() || matches!(c, '-' | '=' | ' ' | '?') {
        c as c_int
    } else if c == '.' || c == ',' {
        '.' as c_int
    } else if c == '/' {
        '?' as c_int
    } else {
        0
    }
}

pub struct Hiscore {
    a: Arc<HiscoreAssets>,
    h: Vec<u64>,               // the CgHiscore (opaque)
    scratch: RefCell<Vec<u8>>, // the CgHiscoreRender (text page, picture)
    acc: f64,                  // the mouse counts not yet whole
    pub blink: bool,           // eye blink by random number (off for pixel comparisons)
}

impl Hiscore {
    /// The default list (amiga/data/Datas/Hiscore), used when nothing is stored.
    pub fn default_list(a: &HiscoreAssets) -> &[(String, i64)] {
        &a.data.entries
    }

    /// `stored`: the saved list (100 x (name, score/10)), None = the default list.
    pub fn new(a: Arc<HiscoreAssets>, stored: Option<Vec<(String, i64)>>, mode: Mode, seed: u32) -> Hiscore {
        let list = match stored {
            Some(s) if s.len() == 100 => s,
            _ => a.data.entries.clone(),
        };
        let entries: Vec<CgHiEntry> = list
            .iter()
            .map(|(n, s)| {
                let mut name = [b' '; 8];
                for (d, c) in name.iter_mut().zip(n.bytes()) {
                    *d = c;
                }
                CgHiEntry { name, score: (*s).clamp(i32::MIN as i64, i32::MAX as i64) as i32 }
            })
            .collect();
        let (m, shown) = match mode {
            Mode::Browse => (0, 0),
            Mode::Attract => (1, 0),
            Mode::NewScore(s) => (2, s.clamp(i32::MIN as i64, i32::MAX as i64) as i32),
        };
        let mut h = vec![0u64; unsafe { cgh_size() }.div_ceil(8)];
        unsafe { cg_hiscore_init(h.as_mut_ptr() as *mut CgHiscore, cg_hiscore_section(a.bin.as_ptr(), 0), entries.as_ptr(), m, shown, seed) };
        let scratch = RefCell::new(vec![0u8; unsafe { cghr_size() }]);
        Hiscore { a, h, scratch, acc: 0.0, blink: true }
    }
    fn hp(&self) -> *const CgHiscore {
        self.h.as_ptr() as *const CgHiscore
    }
    fn hm(&mut self) -> *mut CgHiscore {
        self.h.as_mut_ptr() as *mut CgHiscore
    }

    pub fn result(&self) -> Option<HiResult> {
        match unsafe { cgh_result(self.hp()) } {
            1 => Some(HiResult::Closed { timeout: false }),
            2 => Some(HiResult::Closed { timeout: true }),
            3 => Some(HiResult::NoEntry),
            _ => None,
        }
    }
    /// The list after a name was entered (to be stored, SaveHiScore).
    pub fn take_saved(&mut self) -> Option<Vec<(String, i64)>> {
        if unsafe { cgh_take_saved(self.hm()) } == 0 {
            return None;
        }
        let e = unsafe { std::slice::from_raw_parts(cgh_entries(self.hp()), 100) };
        Some(e.iter().map(|x| (String::from_utf8_lossy(&x.name).into_owned(), x.score as i64)).collect())
    }
    /// True when the name AMIGA 88 was entered (Cheat=1).
    pub fn cheat(&self) -> bool {
        unsafe { cgh_cheat(self.hp()) != 0 }
    }
    /// Esc closes the hall of fame now (not while Herby walks in, the name is typed or he jumps away; `key`).
    pub fn can_close(&self) -> bool {
        unsafe { cg_hiscore_can_close(self.hp()) != 0 }
    }
    pub fn entering_name(&self) -> bool {
        unsafe { cg_hiscore_entering_name(self.hp()) != 0 }
    }

    /// Key press (no auto repeat).
    pub fn key(&mut self, k: HiKey) {
        let (key, ch) = match k {
            HiKey::Char(c) => (K_CHAR, name_char(c)),
            HiKey::Backspace => (K_BACKSPACE, 0),
            HiKey::Enter => (K_ENTER, 0),
            HiKey::Esc => (K_ESC, 0),
            HiKey::Up => (K_UP, 0),
            HiKey::Down => (K_DOWN, 0),
            HiKey::PageUp => (K_PGUP, 0),
            HiKey::PageDown => (K_PGDOWN, 0),
            HiKey::Home => (K_HOME, 0),
            HiKey::End => (K_END, 0),
            HiKey::Other => (K_OTHER, 0),
        };
        unsafe { cg_hiscore_key(self.hm(), key, ch) };
    }
    pub fn mouse_down(&mut self) {
        unsafe { cg_hiscore_mouse_down(self.hm()) };
    }
    /// Vertical mouse movement in pixels (JOY0DAT vertical counter, 1 count = 3 rows).
    pub fn mouse_motion(&mut self, dy: f64) {
        self.scroll_counts(dy / COUNT_PX);
    }
    /// Touch drag by `dy` lores pixels (positive = finger moves down): the list follows the finger
    /// (1 count = 3 rows, finger up = later entries).
    pub fn drag(&mut self, dy: f64) {
        self.scroll_counts(-dy / 3.0);
    }
    /// Scroll position (counts, 0 = top of the list), for tests.
    #[doc(hidden)]
    pub fn list_pos(&self) -> i32 {
        unsafe { cgh_img_x(self.hp()) }
    }
    /// Wheel, in browser `deltaY` pixels (positive = down).
    pub fn wheel(&mut self, dy: f64) {
        self.scroll_counts(dy / 40.0);
    }
    fn scroll_counts(&mut self, c: f64) {
        if unsafe { cgh_closed(self.hp()) } != 0 {
            return;
        }
        self.acc += c;
        let n = self.acc.trunc();
        if n != 0.0 {
            self.acc -= n;
            unsafe { cg_hiscore_scroll(self.hm(), n.clamp(-1e6, 1e6) as c_int) };
        }
    }

    /// One 50 Hz frame (HiscoreInt).
    pub fn step(&mut self) {
        let blink = self.blink as c_int;
        unsafe {
            cgh_set_blink(self.hm(), blink);
            cg_hiscore_step(self.hm());
        }
    }
    /// Render into `out` (320x200, 0x00RRGGBB): copper colour changes per line.
    pub fn render(&self, out: &mut [u32]) {
        assert!(out.len() >= W * H);
        let mut scratch = self.scratch.borrow_mut();
        unsafe { cg_hiscore_render(self.hp(), self.a.bin.as_ptr(), scratch.as_mut_ptr(), out.as_mut_ptr()) };
    }
}
