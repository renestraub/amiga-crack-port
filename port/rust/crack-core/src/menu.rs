//! Main menu (`MainMenu` of game.s): the C core's menu (`port/core/cg_menu.c`, the state and rules, shared with the
//! Amiga version, and its software renderer `cg_menu_render.c`) behind a Rust interface for the flow.
//! Screen 320x256; copper colour bars mark the selected item; the stage letter is sprite 4.
//! The pointer position selects the item (absolute mode of the HTML page).
//! Until 2026-12-05 this file was the menu in Rust (port of `port/web/menu/index.html`); cg_menu.c is its port.
use crate::assets::MenuAssets;
use std::os::raw::{c_char, c_int};
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 256;
/// Title bar ("CRACK CRACK CRACK"), rows 0..30: a left click starts the coconut game (test, not in the original).
pub const TITLE_H: f64 = 30.0;
/// Name entry test area (ground, bottom right): x >= HITEST_X, y >= HITEST_Y (HTML `inHiTest`).
pub const HITEST_X: f64 = 272.0;
pub const HITEST_Y: f64 = 212.0;
/// MenuCnt limit: 4800 frames = 96 s, as in the original.
pub const IDLE_FRAMES: u32 = 4800;

/// What the menu returns (HTML: `{menu:'ONE'|...}`); the order of CG_M_* (cg_menu.h).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Choice {
    Edit,
    One,
    Two,
    Battle,
    Hisc,
    Coconut,
    Demo,
    /// Test area at the bottom right (not in the original): new high score entry with the score of list entry 99.
    HiTest,
}
const CHOICES: [Choice; 8] = [Choice::Edit, Choice::One, Choice::Two, Choice::Battle, Choice::Hisc, Choice::Coconut, Choice::Demo, Choice::HiTest];

#[derive(Clone, Copy, Debug)]
pub struct MenuResult {
    pub choice: Choice,
    pub stage: char,
    pub joystick: bool, // player 2 device: joystick (true) or mouse
    pub coconut: bool,
    pub idle: bool, // MenuCnt ran out
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Button {
    Left,
    Middle, // also Enter
    Right,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum MenuKey {
    Up,
    Down,
    Hisc,    // Space (original) or H
    Coconut, // C (not in the original)
    Enter,
}

/// Menu settings kept by the flow between two menu visits.
#[derive(Clone, Copy, Debug)]
pub struct MenuOptions {
    pub stage: char,
    pub joystick: bool,
    pub coconut: bool,
    pub idle_next: Choice, // Demo or Hisc (FromMenu toggle)
    pub idle_frames: u32,  // 0 = off
}

impl Default for MenuOptions {
    fn default() -> Self {
        MenuOptions { stage: 'A', joystick: true, coconut: true, idle_next: Choice::Demo, idle_frames: IDLE_FRAMES }
    }
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
struct CgMenuOpt {
    stage: c_char,
    joystick: u8,
    coconut: u8,
    idle_next: u8,
    idle_frames: i32,
}
#[repr(C)]
struct CgMenu {
    _opaque: [u8; 0],
}
extern "C" {
    fn cg_menu_init(m: *mut CgMenu, o: *const CgMenuOpt);
    fn cg_menu_step(m: *mut CgMenu);
    fn cg_menu_pointer(m: *mut CgMenu, x: c_int, y: c_int);
    fn cg_menu_down(m: *mut CgMenu, b: c_int, x: c_int, y: c_int);
    fn cg_menu_up(m: *mut CgMenu, b: c_int);
    fn cg_menu_key(m: *mut CgMenu, k: c_int);
    fn cg_menu_set_stage(m: *mut CgMenu, letter: c_char);
    fn cg_menu_result(m: *const CgMenu, choice: *mut c_int, s: *mut CgMenuOpt, idle: *mut c_int) -> c_int;
    fn cg_menu_render(m: *const CgMenu, bin: *const u8, out: *mut u32);
    fn cgm_size() -> usize;
    fn cgm_selected(m: *const CgMenu) -> c_int;
}

/// A menu pixel coordinate for C: rounded down (the bands and areas have integer limits).
fn px(v: f64) -> c_int {
    v.floor().clamp(-1e6, 1e6) as c_int
}
fn button(b: Button) -> c_int {
    match b {
        Button::Left => 0,
        Button::Middle => 1,
        Button::Right => 2,
    }
}

pub struct Menu {
    a: Arc<MenuAssets>,
    m: Vec<u64>, // the CgMenu (opaque)
}

impl Menu {
    pub fn new(a: Arc<MenuAssets>, opt: MenuOptions) -> Menu {
        let o = CgMenuOpt {
            stage: opt.stage as u8 as c_char,
            joystick: opt.joystick as u8,
            coconut: opt.coconut as u8,
            idle_next: CHOICES.iter().position(|&c| c == opt.idle_next).unwrap_or(6) as u8,
            idle_frames: opt.idle_frames.min(i32::MAX as u32) as i32,
        };
        let mut m = vec![0u64; unsafe { cgm_size() }.div_ceil(8)];
        unsafe { cg_menu_init(m.as_mut_ptr() as *mut CgMenu, &o) };
        Menu { a, m }
    }
    fn mp(&self) -> *const CgMenu {
        self.m.as_ptr() as *const CgMenu
    }
    fn mm(&mut self) -> *mut CgMenu {
        self.m.as_mut_ptr() as *mut CgMenu
    }

    /// Set after the wipe-out (EndMenu): the choice and the menu settings.
    pub fn result(&self) -> Option<MenuResult> {
        let (mut c, mut s, mut idle) = (0 as c_int, CgMenuOpt::default(), 0 as c_int);
        if unsafe { cg_menu_result(self.mp(), &mut c, &mut s, &mut idle) } == 0 {
            return None;
        }
        Some(MenuResult { choice: CHOICES[c as usize & 7], stage: s.stage as u8 as char, joystick: s.joystick != 0, coconut: s.coconut != 0, idle: idle != 0 })
    }
    /// Front end (touch): set the stage letter 'A'..='O' directly, instead of holding a mouse button on the STAGE column.
    pub fn set_stage(&mut self, letter: char) {
        if letter.is_ascii() {
            unsafe { cg_menu_set_stage(self.mm(), letter as u8 as c_char) };
        }
    }
    pub fn selected(&self) -> usize {
        unsafe { cgm_selected(self.mp()) as usize }
    }
    /// Pointer moved (menu pixel coordinates).
    pub fn pointer(&mut self, x: f64, y: f64) {
        unsafe { cg_menu_pointer(self.mm(), px(x), px(y)) };
    }
    pub fn mouse_down(&mut self, b: Button, x: f64, y: f64) {
        unsafe { cg_menu_down(self.mm(), button(b), px(x), px(y)) };
    }
    pub fn mouse_up(&mut self, b: Button) {
        unsafe { cg_menu_up(self.mm(), button(b)) };
    }
    pub fn key(&mut self, k: MenuKey) {
        let c = match k {
            MenuKey::Up => 0,
            MenuKey::Down => 1,
            MenuKey::Hisc => 2,
            MenuKey::Coconut => 3,
            MenuKey::Enter => 4,
        };
        unsafe { cg_menu_key(self.mm(), c) };
    }
    /// One 50 Hz frame.
    pub fn step(&mut self) {
        unsafe { cg_menu_step(self.mm()) };
    }
    /// Render into `out` (320x256, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        assert!(out.len() >= W * H);
        unsafe { cg_menu_render(self.mp(), self.a.bin.as_ptr(), out.as_mut_ptr()) };
    }
}
