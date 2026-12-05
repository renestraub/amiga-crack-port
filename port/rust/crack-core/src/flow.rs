//! Screen flow: the C core's flow (`port/core/cg_flow.c`) behind a Rust interface for the desktop app and crack-ffi.
//! Like `web/index.html`: intro 1 -> intro 2 -> menu -> game -> hall of fame (only when the score makes the list,
//! DoHiScore; name entry) -> menu, with a short black loading pause between the screens (the Amiga loaded each part
//! from floppy). An idle menu shows the demo and the hall of fame in turns.
//! Until 2026-12-05 this file was the flow in Rust; cg_flow.c is its port (checked side by side).
//!
//! The platform front end:
//! * calls `step()` 50 times per second and `frame()` to get the picture (`Frame`: pixels, size, hires factor),
//!   and shows it at `layout()` (scale and offset of a lores pixel in the viewport, letterboxed);
//! * reports the viewport size (`set_viewport`) and the input in viewport coordinates (`pointer`, `button`, `key`,
//!   `wheel`, `mouse_motion`);
//! * plays `take_sounds()` / `take_music()`, stores `take_saved()` (the hall of fame list) and passes the stored list
//!   back to `Flow::new`; shows the system pointer when `cursor_visible()`; ends when `quit_requested()`.
use crate::assets::{Assets, CoconutAssets, HiscoreAssets, Intro1Assets, Intro2Assets, MenuAssets};
use crate::game::{Options, Snd, SoundEvent};
use crate::intro2::Music;
use std::os::raw::{c_char, c_int};
use std::sync::Arc;

/// Black pause between the screens (web/index.html: LOADMS = 800 ms).
pub const LOAD_FRAMES: u32 = 40;

/// Extra margin (lores pixels) around the hall of fame list in which a touch drag still scrolls it.
pub const DRAG_MARGIN: f64 = 16.0;

/// The first screen.
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Start {
    Intro1,
    Intro2,
    Menu,
    Game,
    Demo,
    Hiscore,
    Coconut,
}

/// Which screen is shown (for the front end and tests).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum ScreenKind {
    Intro1,
    Intro2,
    Menu,
    Game,
    Demo,
    Hiscore,
    Loading,
    Coconut,
}
const KINDS: [ScreenKind; 8] = [
    ScreenKind::Intro1,
    ScreenKind::Intro2,
    ScreenKind::Menu,
    ScreenKind::Game,
    ScreenKind::Demo,
    ScreenKind::Hiscore,
    ScreenKind::Loading,
    ScreenKind::Coconut,
];

/// Mouse buttons (touch: Left).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum PointerButton {
    Left,
    Middle,
    Right,
}

/// Keys, as typed (logical keys; letters and digits as `Char`).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum FlowKey {
    Escape,
    Enter,
    Space,
    Backspace,
    Up,
    Down,
    Left,
    Right,
    PageUp,
    PageDown,
    Home,
    End,
    Char(char),
}

/// The current picture: `w` x `h` pixels (0x00RRGGBB); `xdiv` = pixels per lores pixel horizontally (2 = hires).
pub struct Frame<'a> {
    pub pixels: &'a [u32],
    pub w: usize,
    pub h: usize,
    pub xdiv: usize,
}

#[repr(C)]
struct CgFlowData {
    stages: [*const u8; 15],
    bahn: *const u8,
    enemy: *const u8,
    gfx: *const u8,
    gfx_len: u32,
    intro1: *const u8,
    intro2: *const u8,
    menu: *const u8,
    hiscore: *const u8,
    coconut: *const u8,
}
#[repr(C)]
struct CgOptions {
    stage: c_char,
    level: i32,
    pic: i32,
    seed: u32,
    cheat: u8,
    demo: u8,
    coconut: u8,
    lgame: i32,
}
#[repr(C)]
#[derive(Clone, Copy)]
struct CgHiEntry {
    name: [u8; 8],
    score: i32,
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
struct CgSound {
    snd: u8,
    chan: u8,
    frames: i16,
    gain: i16,
    period: i16,
    looped: i16,
    offset: i32,
}
#[repr(C)]
#[derive(Clone, Copy, Default)]
struct CgFlowMusic {
    ev: c_int,
    song: c_int,
    vol: f32,
}
#[repr(C)]
struct CgFlow {
    _opaque: [u8; 0],
}
extern "C" {
    fn cg_flow_init(f: *mut CgFlow, d: *const CgFlowData, opt: *const CgOptions, start: c_int, stored: *const CgHiEntry) -> c_int;
    fn cg_flow_step(f: *mut CgFlow);
    fn cg_flow_frame(f: *mut CgFlow, w: *mut c_int, h: *mut c_int, xdiv: *mut c_int) -> *const u32;
    fn cg_flow_set_viewport(f: *mut CgFlow, w: f64, h: f64);
    fn cg_flow_layout(f: *const CgFlow, s: *mut f64, ox: *mut f64, oy: *mut f64);
    fn cg_flow_pointer(f: *mut CgFlow, x: f64, y: f64);
    fn cg_flow_pointer_move(f: *mut CgFlow, dx: f64);
    fn cg_flow_button(f: *mut CgFlow, b: c_int, down: c_int);
    fn cg_flow_wheel(f: *mut CgFlow, dy: f64);
    fn cg_flow_drag_begin(f: *mut CgFlow, x: f64, y: f64);
    fn cg_flow_drag(f: *mut CgFlow, dy: f64);
    fn cg_flow_mouse_motion(f: *mut CgFlow, dx: f64, dy: f64);
    fn cg_flow_key(f: *mut CgFlow, key: c_int, ch: c_int, down: c_int, repeat: c_int);
    fn cg_flow_set_menu_stage(f: *mut CgFlow, letter: c_int);
    fn cg_flow_take_sounds(f: *mut CgFlow, out: *mut CgSound, max: c_int) -> c_int;
    fn cg_flow_take_music(f: *mut CgFlow, out: *mut CgFlowMusic, max: c_int) -> c_int;
    fn cg_flow_take_saved(f: *mut CgFlow) -> *const CgHiEntry;
    fn cg_flow_screen(f: *const CgFlow) -> c_int;
    fn cg_flow_quit_requested(f: *const CgFlow) -> c_int;
    fn cg_flow_cursor_visible(f: *const CgFlow) -> c_int;
    fn cg_flow_esc_enabled(f: *const CgFlow) -> c_int;
    fn cg_flow_name_entry(f: *const CgFlow) -> c_int;
    fn cg_flow_game_paused(f: *const CgFlow) -> c_int;
    fn cg_flow_hi_level(f: *const CgFlow) -> c_int;
    fn cg_flow_hiscore_list_pos(f: *const CgFlow) -> c_int;
    fn cgf_size() -> usize;
}

const SNDS: [Snd; 8] = [Snd::Brick, Snd::Wall, Snd::Paddle, Snd::Explosion, Snd::Fanfare, Snd::Shot, Snd::Score, Snd::Plopp];

fn entries(list: &[(String, i64)]) -> Vec<CgHiEntry> {
    list.iter()
        .map(|(n, s)| {
            let mut name = [b' '; 8];
            for (d, c) in name.iter_mut().zip(n.bytes()) {
                *d = c;
            }
            CgHiEntry { name, score: (*s).clamp(i32::MIN as i64, i32::MAX as i64) as i32 }
        })
        .collect()
}

pub struct Flow {
    assets: Arc<Assets>,
    _keep: (Arc<Intro1Assets>, Arc<Intro2Assets>, Arc<MenuAssets>, Arc<HiscoreAssets>, Arc<CoconutAssets>),
    f: Vec<u64>, // the CgFlow (opaque, about 1.5 MB); it points to 'static asset data only
}

// SAFETY: the CgFlow points to 'static asset data and into itself (its heap block does not move)
unsafe impl Send for Flow {}

impl Flow {
    /// `opt`: game options (stage, level, seed, cheat ...); `stored`: the saved hall of fame (100 x (name, score/10)).
    pub fn new(opt: Options, start: Start, stored: Option<Vec<(String, i64)>>) -> Flow {
        let assets = Arc::new(Assets::load());
        let keep = (
            Arc::new(Intro1Assets::load()),
            Arc::new(Intro2Assets::load()),
            Arc::new(MenuAssets::load()),
            Arc::new(HiscoreAssets::load()),
            Arc::new(CoconutAssets::load()),
        );
        let mut stages = [std::ptr::null(); 15];
        for (d, s) in stages.iter_mut().zip(&assets.stages) {
            *d = s.as_ptr();
        }
        let d = CgFlowData {
            stages,
            bahn: assets.bahn.as_ptr(),
            enemy: assets.enemy_bin.as_ptr(),
            gfx: assets.gfx.as_ptr(),
            gfx_len: assets.gfx.len() as u32,
            intro1: keep.0.bin.as_ptr(),
            intro2: keep.1.bin.as_ptr(),
            menu: keep.2.bin.as_ptr(),
            hiscore: keep.3.bin.as_ptr(),
            coconut: keep.4.bin.as_ptr(),
        };
        let o = CgOptions {
            stage: opt.stage as u8 as c_char,
            level: opt.level,
            pic: opt.pic,
            seed: opt.seed,
            cheat: opt.cheat as u8,
            demo: opt.demo as u8,
            coconut: opt.coconut as u8,
            lgame: opt.lgame,
        };
        let st = match start {
            Start::Intro1 => 0,
            Start::Intro2 => 1,
            Start::Menu => 2,
            Start::Game => 3,
            Start::Demo => 4,
            Start::Hiscore => 5,
            Start::Coconut => 6,
        };
        let stored = stored.filter(|l| l.len() == 100).map(|l| entries(&l));
        let sp = stored.as_ref().map_or(std::ptr::null(), |l| l.as_ptr());
        let mut f = vec![0u64; unsafe { cgf_size() }.div_ceil(8)];
        let ok = unsafe { cg_flow_init(f.as_mut_ptr() as *mut CgFlow, &d, &o, st, sp) };
        assert!(ok != 0, "hiscore/bin/hiscore.bin without the default list");
        Flow { assets, _keep: keep, f }
    }
    fn fp(&self) -> *const CgFlow {
        self.f.as_ptr() as *const CgFlow
    }
    fn fm(&mut self) -> *mut CgFlow {
        self.f.as_mut_ptr() as *mut CgFlow
    }

    // ---------------------------------------------------------------- outputs
    /// The game data (sound samples for the audio front end).
    pub fn assets(&self) -> &Arc<Assets> {
        &self.assets
    }
    pub fn take_sounds(&mut self) -> Vec<SoundEvent> {
        let mut s = [CgSound::default(); 256];
        let n = unsafe { cg_flow_take_sounds(self.fm(), s.as_mut_ptr(), 256) }.max(0) as usize;
        s[..n]
            .iter()
            .map(|e| SoundEvent {
                snd: SNDS[e.snd as usize & 7],
                frames: e.frames.max(0) as u32,
                chan: e.chan as usize,
                offset: e.offset.max(0) as usize,
                gain: e.gain as f32 / 256.0,
                period: e.period.max(0) as u32,
                looped: if e.looped < 0 { None } else { Some(e.looped as u32) },
            })
            .collect()
    }
    pub fn take_music(&mut self) -> Vec<Music> {
        let mut m = [CgFlowMusic::default(); 256];
        let n = unsafe { cg_flow_take_music(self.fm(), m.as_mut_ptr(), 256) }.max(0) as usize;
        m[..n]
            .iter()
            .map(|e| match e.ev {
                0 => Music::Play { song: e.song.max(0) as usize, at: 0.0 },
                1 => Music::Volume(e.vol),
                _ => Music::Stop,
            })
            .collect()
    }
    /// The hall of fame list after a name entry: to be stored by the platform (SaveHiScore).
    pub fn take_saved(&mut self) -> Option<Vec<(String, i64)>> {
        let p = unsafe { cg_flow_take_saved(self.fm()) };
        if p.is_null() {
            return None;
        }
        let e = unsafe { std::slice::from_raw_parts(p, 100) };
        Some(e.iter().map(|x| (String::from_utf8_lossy(&x.name).into_owned(), x.score as i64)).collect())
    }
    /// Esc in the menu (not in the original): the program should end.
    pub fn quit_requested(&self) -> bool {
        unsafe { cg_flow_quit_requested(self.fp()) != 0 }
    }
    /// The system pointer is only used in the menu.
    pub fn cursor_visible(&self) -> bool {
        unsafe { cg_flow_cursor_visible(self.fp()) != 0 }
    }
    pub fn screen(&self) -> ScreenKind {
        KINDS[unsafe { cg_flow_screen(self.fp()) } as usize % 8]
    }
    /// Esc has an effect now: always in the game and the coconut game, in the hall of fame only when it closes it
    /// (touch front end: the close button is dimmed otherwise).
    pub fn esc_enabled(&self) -> bool {
        unsafe { cg_flow_esc_enabled(self.fp()) != 0 }
    }
    /// New high score: Herby stands in front of the list and the name can be typed (touch front end: soft keyboard).
    pub fn name_entry(&self) -> bool {
        unsafe { cg_flow_name_entry(self.fp()) != 0 }
    }
    /// Touch front end: set the menu's stage letter (A..O); ignored when the menu is not shown.
    pub fn set_menu_stage(&mut self, letter: char) {
        unsafe { cg_flow_set_menu_stage(self.fm(), letter as u32 as c_int) };
    }
    /// Read-only: the real game (not the demo) or the coconut game is shown and paused.
    pub fn game_paused(&self) -> bool {
        unsafe { cg_flow_game_paused(self.fp()) != 0 }
    }
    /// HiStufe: the level the demo starts at.
    pub fn hi_level(&self) -> i32 {
        unsafe { cg_flow_hi_level(self.fp()) }
    }
    /// Scale and offset (x, y) of a lores pixel in the viewport (letterboxed, centred).
    pub fn layout(&self) -> (f64, f64, f64) {
        let (mut s, mut x, mut y) = (0.0, 0.0, 0.0);
        unsafe { cg_flow_layout(self.fp(), &mut s, &mut x, &mut y) };
        (s, x, y)
    }
    /// Render the current screen.
    pub fn frame(&mut self) -> Frame<'_> {
        let (mut w, mut h, mut xdiv) = (0 as c_int, 0 as c_int, 0 as c_int);
        let p = unsafe { cg_flow_frame(self.fm(), &mut w, &mut h, &mut xdiv) };
        let (w, h) = (w.max(0) as usize, h.max(0) as usize);
        let pixels = unsafe { std::slice::from_raw_parts(p, w * h) };
        Frame { pixels, w, h, xdiv: xdiv.max(1) as usize }
    }

    // ---------------------------------------------------------------- layout and screens
    /// Size of the area the picture is shown in (same units as the pointer coordinates).
    pub fn set_viewport(&mut self, w: f64, h: f64) {
        unsafe { cg_flow_set_viewport(self.fm(), w, h) };
    }
    /// One 50 Hz frame of the current screen, then the flow.
    pub fn step(&mut self) {
        unsafe { cg_flow_step(self.fm()) };
    }

    // ---------------------------------------------------------------- input
    /// Pointer moved (viewport coordinates).
    pub fn pointer(&mut self, x: f64, y: f64) {
        unsafe { cg_flow_pointer(self.fm(), x, y) };
    }
    /// Relative pointer movement, horizontal, in viewport units (touch control in the game: the paddle moves by the
    /// finger's movement, wherever the finger is). Other screens ignore it.
    pub fn pointer_move(&mut self, dx: f64) {
        unsafe { cg_flow_pointer_move(self.fm(), dx) };
    }
    /// Mouse button (touch: Left) at the last pointer position.
    pub fn button(&mut self, b: PointerButton, down: bool) {
        let b = match b {
            PointerButton::Left => 0,
            PointerButton::Middle => 1,
            PointerButton::Right => 2,
        };
        unsafe { cg_flow_button(self.fm(), b, down as c_int) };
    }
    /// Wheel, in browser `deltaY` pixels (positive = down, about 100 per notch): scrolls the hall of fame.
    pub fn wheel(&mut self, dy: f64) {
        unsafe { cg_flow_wheel(self.fm(), dy) };
    }
    /// Touch start (viewport units): the following drags scroll the hall of fame only if it starts on the list
    /// window plus `DRAG_MARGIN` lores pixels (to the right without limit: the window ends at the picture edge).
    pub fn drag_begin(&mut self, x: f64, y: f64) {
        unsafe { cg_flow_drag_begin(self.fm(), x, y) };
    }
    /// Touch drag, vertical, in viewport units (positive = finger down): the hall of fame list follows the finger,
    /// if the touch started on the list (`drag_begin`).
    pub fn drag(&mut self, dy: f64) {
        unsafe { cg_flow_drag(self.fm(), dy) };
    }
    /// Scroll position of the hall of fame list (None on other screens), for tests.
    #[doc(hidden)]
    pub fn hiscore_list_pos(&self) -> Option<i32> {
        let p = unsafe { cg_flow_hiscore_list_pos(self.fp()) };
        if p < 0 {
            None
        } else {
            Some(p)
        }
    }
    /// Raw mouse movement (also outside the window, JOY0DAT counter): vertical scrolls the hall of fame, horizontal
    /// moves Herby in the coconut game.
    pub fn mouse_motion(&mut self, dx: f64, dy: f64) {
        unsafe { cg_flow_mouse_motion(self.fm(), dx, dy) };
    }
    /// Key press / release; `repeat` = auto repeat.
    pub fn key(&mut self, k: FlowKey, down: bool, repeat: bool) {
        let (key, ch) = match k {
            FlowKey::Escape => (0, 0),
            FlowKey::Enter => (1, 0),
            FlowKey::Space => (2, 0),
            FlowKey::Backspace => (3, 0),
            FlowKey::Up => (4, 0),
            FlowKey::Down => (5, 0),
            FlowKey::Left => (6, 0),
            FlowKey::Right => (7, 0),
            FlowKey::PageUp => (8, 0),
            FlowKey::PageDown => (9, 0),
            FlowKey::Home => (10, 0),
            FlowKey::End => (11, 0),
            FlowKey::Char(c) => (12, c as u32 as c_int),
        };
        unsafe { cg_flow_key(self.fm(), key, ch, down as c_int, repeat as c_int) };
    }
}
