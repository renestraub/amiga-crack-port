//! Main menu (`MainMenu` of game.s): port of `port/web/menu/index.html`, function by function.
//! Screen 320x256; copper colour bars mark the selected item; the stage letter is sprite 4.
//! The pointer position selects the item (absolute mode of the HTML page; its `?rel=1` counter mode is not ported).
use crate::assets::MenuAssets;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 256;
const MENUCOLOR: i32 = 0x965;
const MENUCOLOR2: i32 = 0xECA;
const MENU: [&str; 7] = ["much", "much1", "much2", "much3", "much4", "much5", "stagecol"]; // MousePos 0..6
const BANDS: [(f64, f64); 6] = [(36.0, 54.0), (54.0, 64.0), (64.0, 80.0), (80.0, 108.0), (108.0, 148.0), (148.0, 212.0)]; // copper bands of much..much5
/// Title bar ("CRACK CRACK CRACK"), rows 0..30: a left click starts the coconut game (test, not in the original).
pub const TITLE_H: f64 = 30.0;
/// Name entry test area (ground, bottom right): x >= HITEST_X, y >= HITEST_Y (HTML `inHiTest`).
pub const HITEST_X: f64 = 272.0;
pub const HITEST_Y: f64 = 212.0;
/// MenuCnt limit: 4800 frames = 96 s, as in the original.
pub const IDLE_FRAMES: u32 = 4800;

/// What the menu returns (HTML: `{menu:'ONE'|...}`).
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

pub struct Menu {
    a: Arc<MenuAssets>,
    opt: MenuOptions,
    mouse_pos: usize,
    sel_pos: usize,
    joy2: bool,
    ccn: bool,
    stage: u8,
    menu_cnt: u32,
    ended: bool,
    wipe: Option<u32>, // DelScrLine step
    wipe_done: bool,
    wiped: [bool; H],
    pending: Option<MenuResult>,
    lmb: bool,
    rmb: bool,
    stage_timer: i32,
    verz: i32,
    stage_active: bool,
    toggle_lock: bool,
    sprite: bool, // stage letter shown in the last drawn frame (HTML: frame() is not called in every tick)
}

fn rgb(v: i32) -> u32 {
    (((v >> 8) & 15) as u32 * 17) << 16 | (((v >> 4) & 15) as u32 * 17) << 8 | (v & 15) as u32 * 17
}

impl Menu {
    pub fn new(a: Arc<MenuAssets>, opt: MenuOptions) -> Menu {
        let st = opt.stage.to_ascii_uppercase();
        Menu {
            a,
            opt,
            mouse_pos: 0,
            sel_pos: 0,
            joy2: opt.joystick,
            ccn: opt.coconut,
            stage: if st.is_ascii_uppercase() && st <= 'O' { st as u8 } else { b'A' },
            menu_cnt: 0,
            ended: false,
            wipe: None,
            wipe_done: false,
            wiped: [false; H],
            pending: None,
            lmb: false,
            rmb: false,
            stage_timer: 0,
            verz: 5,
            stage_active: false,
            toggle_lock: false,
            sprite: true,
        }
    }

    /// Set after the wipe-out (EndMenu): the choice and the menu settings.
    pub fn result(&self) -> Option<MenuResult> {
        if self.wipe_done {
            self.pending
        } else {
            None
        }
    }
    /// Front end (touch): set the stage letter 'A'..='O' directly, instead of holding a mouse button on the STAGE column.
    pub fn set_stage(&mut self, letter: char) {
        let c = letter.to_ascii_uppercase();
        if ('A'..='O').contains(&c) {
            self.stage = c as u8;
        }
    }
    pub fn selected(&self) -> usize {
        self.mouse_pos
    }

    fn item_at(x: f64, y: f64) -> Option<usize> {
        if !(0.0..W as f64).contains(&x) || !(0.0..H as f64).contains(&y) {
            return None;
        }
        if x >= 205.0 && (40.0..100.0).contains(&y) {
            return Some(6); // the STAGE column (text + letter sprite)
        }
        BANDS.iter().position(|&(a, b)| y >= a && y < b) // title / ground: selection stays
    }

    fn pick(&mut self, x: f64, y: f64) {
        if let Some(k) = Self::item_at(x, y) {
            self.sel_pos = k;
        }
    }

    /// Pointer moved (menu pixel coordinates).
    pub fn pointer(&mut self, x: f64, y: f64) {
        self.menu_cnt = 0;
        if !self.ended {
            self.pick(x, y);
        }
    }

    pub fn mouse_down(&mut self, b: Button, x: f64, y: f64) {
        self.menu_cnt = 0;
        if b == Button::Left && (0.0..W as f64).contains(&x) && (0.0..TITLE_H).contains(&y) {
            self.report(Choice::Coconut, false);
            return;
        }
        if b == Button::Left && (HITEST_X..W as f64).contains(&x) && (HITEST_Y..H as f64).contains(&y) {
            self.report(Choice::HiTest, false);
            return;
        }
        self.pick(x, y);
        self.mouse_pos = self.sel_pos;
        match b {
            Button::Left => self.lmb = true,
            Button::Right => self.rmb = true,
            Button::Middle => {}
        }
        self.press(b);
    }

    pub fn mouse_up(&mut self, b: Button) {
        match b {
            Button::Left => self.lmb = false,
            Button::Right => self.rmb = false,
            Button::Middle => {}
        }
    }

    pub fn key(&mut self, k: MenuKey) {
        self.menu_cnt = 0;
        match k {
            MenuKey::Down => self.sel_pos = (self.sel_pos + 1) % 7,
            MenuKey::Up => self.sel_pos = (self.sel_pos + 6) % 7,
            MenuKey::Hisc => self.report(Choice::Hisc, false),
            MenuKey::Coconut => self.report(Choice::Coconut, false),
            MenuKey::Enter => self.press(Button::Middle),
        }
    }

    fn press(&mut self, _b: Button) {
        if self.ended {
            return;
        }
        match self.mouse_pos {
            z @ 0..=3 => self.report([Choice::Edit, Choice::One, Choice::Two, Choice::Battle][z], false),
            4 if !self.toggle_lock => {
                self.joy2 = !self.joy2;
                self.toggle_lock = true;
            }
            5 if !self.toggle_lock => {
                self.ccn = !self.ccn;
                self.toggle_lock = true;
            }
            6 if !self.stage_active => {
                self.stage_active = true;
                self.verz = 5;
                self.stage_timer = self.verz + 1;
            }
            _ => {}
        }
    }

    fn report(&mut self, choice: Choice, idle: bool) {
        // EndMenu: sprite off, DelScrLine wipe, then the result is returned
        if self.ended {
            return;
        }
        self.ended = true;
        self.wipe = Some(0);
        self.pending = Some(MenuResult { choice, stage: self.stage as char, joystick: self.joy2, coconut: self.ccn, idle });
    }

    fn step_wipe(&mut self) {
        // DelScrLine: 128 iterations, each clears one even line from the top and one odd line from the bottom; one WaitTOF per 2 iterations
        let f = self.wipe.unwrap();
        self.wipe = Some(f + 1);
        for i in 2 * f as usize..2 * f as usize + 2 {
            self.wiped[2 * i] = true;
            self.wiped[255 - 2 * i] = true;
        }
        if f + 1 >= 64 {
            self.wipe_done = true;
        }
    }

    /// One 50 Hz frame.
    pub fn step(&mut self) {
        if !self.ended && self.wipe.is_none() && self.opt.idle_frames > 0 {
            self.menu_cnt += 1;
            if self.menu_cnt >= self.opt.idle_frames {
                self.report(self.opt.idle_next, true);
                return;
            }
        }
        if self.wipe.is_some() {
            if !self.wipe_done {
                self.step_wipe();
                self.sprite = false;
            }
            return;
        }
        if !self.ended {
            self.sprite = true;
            self.mouse_pos = self.sel_pos;
            if self.toggle_lock && !self.lmb && !self.rmb {
                self.toggle_lock = false;
            }
            if self.stage_active {
                // 'updown' loop of game.s: wait verz+1 frames, step, speed up
                self.stage_timer -= 1;
                if self.stage_timer <= 0 {
                    if self.verz > 1 {
                        self.verz -= 1;
                    }
                    if self.lmb {
                        self.stage = (self.stage - 1).max(b'A');
                    }
                    if self.rmb {
                        self.stage = (self.stage + 1).min(b'O');
                    }
                    self.stage_timer = self.verz + 1;
                    if !self.lmb && !self.rmb {
                        self.stage_active = false;
                    }
                }
            }
        }
    }

    fn over(&self, label: &str) -> Option<i32> {
        let c = |on: bool| if on { MENUCOLOR2 } else { MENUCOLOR };
        if let Some(k) = MENU.iter().position(|&n| n == label) {
            return Some(c(k == self.mouse_pos));
        }
        match label {
            "mouse" => Some(c(!self.joy2)),
            "Joystick" => Some(c(self.joy2)),
            "CCNon" => Some(c(self.ccn)),
            "CCNoff" => Some(c(!self.ccn)),
            _ => None,
        }
    }

    /// Render into `out` (320x256, 0x00RRGGBB).
    pub fn render(&self, out: &mut [u32]) {
        let a = &self.a;
        let pal0: Vec<i32> = a.palette.clone();
        let mut st = pal0.clone();
        for e in a.copper.iter().filter(|e| e.line < 0) {
            if let Some(v) = e.label.as_deref().and_then(|l| self.over(l)) {
                st[e.reg] = v; // initial block, patched by the menu code
            }
        }
        let ev: Vec<_> = a.copper.iter().filter(|e| e.line >= 0).collect();
        let mut k = 0;
        for y in 0..H {
            while k < ev.len() && ev[k].line <= y as i32 {
                let e = ev[k];
                k += 1;
                let l = e.label.as_deref();
                st[e.reg] = match l.and_then(|l| self.over(l)) {
                    Some(v) => v,
                    None if l == Some("rightcol") => pal0[13],
                    None => e.color,
                };
            }
            let pal: Vec<u32> = st.iter().map(|&v| rgb(v)).collect();
            for x in 0..W {
                out[y * W + x] = pal[if self.wiped[y] { 0 } else { a.pic.idx[y * W + x] as usize & 31 }];
            }
        }
        if self.sprite {
            // stage letter sprite (sprite 4, colour 27): glyph rows 1..7 doubled in x and y, at x=239, y=0x7b-0x2c
            let col = rgb(st[27]);
            let g = (self.stage as usize - 32) * 10 + 1;
            for r in 0..7 {
                let b = a.font[g + r];
                for x in 0..8 {
                    if (b >> (7 - x)) & 1 != 0 {
                        for dy in 0..2 {
                            for dx in 0..2 {
                                out[(0x7b - 0x2c + 2 * r + dy) * W + 239 + 2 * x + dx] = col;
                            }
                        }
                    }
                }
            }
        }
    }
}
