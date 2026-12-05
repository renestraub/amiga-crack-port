//! Screen flow, free of platform code (shared by the desktop app and a later iOS app).
//! Like `web/index.html`: intro 1 -> intro 2 -> menu -> game -> hall of fame (only when the score makes the list,
//! DoHiScore; name entry) -> menu, with a short black loading pause between the screens (the Amiga loaded each part
//! from floppy). An idle menu shows the demo and the hall of fame in turns.
//!
//! The platform front end:
//! * calls `step()` 50 times per second and `frame()` to get the picture (`Frame`: pixels, size, hires factor),
//!   and shows it at `layout()` (scale and offset of a lores pixel in the viewport, letterboxed);
//! * reports the viewport size (`set_viewport`) and the input in viewport coordinates (`pointer`, `button`, `key`,
//!   `wheel`, `mouse_motion`);
//! * plays `take_sounds()` / `take_music()`, stores `take_saved()` (the hall of fame list) and passes the stored list
//!   back to `Flow::new`; shows the system pointer when `cursor_visible()`; ends when `quit_requested()`.
use crate::assets::{Assets, CoconutAssets, HiscoreAssets, Intro1Assets, Intro2Assets, MenuAssets};
use crate::coconut::{self, Coconut};
use crate::game::{Game, GameEnd, Key, Options, Phase, SoundEvent};
use crate::hiscore::{self, HiKey, Hiscore};
use crate::intro1::{self, Intro1};
use crate::intro2::{self, Intro2, Music};
use crate::menu::{self, Button, Choice, Menu, MenuKey, MenuOptions};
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

#[derive(Clone, Copy, PartialEq, Eq)]
enum Next {
    Intro2,
    Menu,
    Game,
    Demo,
    Hiscore(hiscore::Mode),
    Coconut,
}

enum Screen {
    Intro1(Intro1),
    Intro2(Intro2),
    Menu(Menu),
    Game(Game),
    Hiscore(Hiscore),
    Coconut(Coconut),
    Load(u32, Next),
}

impl Screen {
    /// Render buffer size and pixels per lores pixel horizontally (the intros render hires).
    fn dims(&self) -> Option<(usize, usize, usize)> {
        match self {
            Screen::Intro1(_) => Some((intro1::FB_W, intro1::H, 2)),
            Screen::Intro2(_) => Some((intro2::FB_W, intro2::H, 2)),
            Screen::Menu(_) => Some((menu::W, menu::H, 1)),
            Screen::Game(_) => Some((crate::game::W, crate::game::H, 1)),
            Screen::Hiscore(_) => Some((hiscore::W, hiscore::H, 1)),
            Screen::Coconut(_) => Some((coconut::W, coconut::H, 1)),
            Screen::Load(..) => None, // black, keeps the size of the previous screen
        }
    }
}

pub struct Flow {
    screen: Screen,
    assets: Arc<Assets>,
    intro2_assets: Arc<Intro2Assets>,
    menu_assets: Arc<MenuAssets>,
    hi_assets: Arc<HiscoreAssets>,
    ccn_assets: Arc<CoconutAssets>,
    ccn_count: u32,       // coconut games so far (random numbers differ from game to game)
    parked: Option<Game>, // the game that waits for the coconut game
    opt: Options,
    menu_opt: MenuOptions,
    stored: Option<Vec<(String, i64)>>, // the hall of fame (None = default list)
    hi_level: i32,                      // HiStufe: best level reached (the demo starts there)
    fb_dims: (usize, usize, usize),
    fb: Vec<u32>,
    viewport: (f64, f64),
    layout: (f64, f64, f64),    // scale, offset x, offset y
    cursor: Option<(f64, f64)>, // last pointer position in viewport coordinates
    sounds: Vec<SoundEvent>,
    music: Vec<Music>,
    hi_fade: Option<i32>, // the hall of fame has ended: FadeSound, the master volume ($80 = full) going down
    saved: Option<Vec<(String, i64)>>,
    quit: bool,
    drag_ok: bool, // the current touch drag scrolls the hall of fame (started on the list)
}

impl Flow {
    /// `opt`: game options (stage, level, seed, cheat ...); `stored`: the saved hall of fame (100 x (name, score/10)).
    pub fn new(opt: Options, start: Start, stored: Option<Vec<(String, i64)>>) -> Flow {
        let assets = Arc::new(Assets::load());
        let intro2_assets = Arc::new(Intro2Assets::load());
        // idle menu: demo first, then hall of fame, in turns (web/index.html: idleNext 'DEMO')
        let menu_opt = MenuOptions { stage: opt.stage, idle_next: Choice::Demo, ..Default::default() };
        let mut f = Flow {
            screen: Screen::Load(1, Next::Menu),
            assets,
            intro2_assets,
            menu_assets: Arc::new(MenuAssets::load()),
            hi_assets: Arc::new(HiscoreAssets::load()),
            ccn_assets: Arc::new(CoconutAssets::load()),
            ccn_count: 0,
            parked: None,
            opt,
            menu_opt,
            stored: stored.filter(|l| l.len() == 100),
            hi_level: 1,
            fb_dims: (0, 0, 1), // set by the first screen
            fb: Vec::new(),
            viewport: (960.0, 600.0),
            layout: (3.0, 0.0, 0.0),
            cursor: None,
            sounds: Vec::new(),
            music: Vec::new(),
            hi_fade: None,
            saved: None,
            quit: false,
            drag_ok: false,
        };
        match start {
            Start::Intro1 => f.set_screen(Screen::Intro1(Intro1::new(Arc::new(Intro1Assets::load())))),
            Start::Intro2 => f.next_screen(Next::Intro2),
            Start::Menu => f.next_screen(Next::Menu),
            Start::Game => f.next_screen(Next::Game),
            Start::Demo => f.next_screen(Next::Demo),
            Start::Coconut => f.next_screen(Next::Coconut),
            Start::Hiscore => f.next_screen(Next::Hiscore(hiscore::Mode::Browse)),
        }
        f
    }

    // ---------------------------------------------------------------- outputs
    /// The game data (sound samples for the audio front end).
    pub fn assets(&self) -> &Arc<Assets> {
        &self.assets
    }
    pub fn take_sounds(&mut self) -> Vec<SoundEvent> {
        std::mem::take(&mut self.sounds)
    }
    pub fn take_music(&mut self) -> Vec<Music> {
        std::mem::take(&mut self.music)
    }
    /// The hall of fame list after a name entry: to be stored by the platform (SaveHiScore).
    pub fn take_saved(&mut self) -> Option<Vec<(String, i64)>> {
        self.saved.take()
    }
    /// Esc in the menu (not in the original): the program should end.
    pub fn quit_requested(&self) -> bool {
        self.quit
    }
    /// The system pointer is only used in the menu.
    pub fn cursor_visible(&self) -> bool {
        matches!(self.screen, Screen::Menu(_))
    }
    pub fn screen(&self) -> ScreenKind {
        match &self.screen {
            Screen::Intro1(_) => ScreenKind::Intro1,
            Screen::Intro2(_) => ScreenKind::Intro2,
            Screen::Menu(_) => ScreenKind::Menu,
            Screen::Game(g) if g.is_demo() => ScreenKind::Demo,
            Screen::Game(_) => ScreenKind::Game,
            Screen::Hiscore(_) => ScreenKind::Hiscore,
            Screen::Coconut(_) => ScreenKind::Coconut,
            Screen::Load(..) => ScreenKind::Loading,
        }
    }
    /// Esc has an effect now: always in the game and the coconut game, in the hall of fame only when it closes it
    /// (touch front end: the close button is dimmed otherwise).
    pub fn esc_enabled(&self) -> bool {
        match &self.screen {
            Screen::Game(g) => !g.is_demo(),
            Screen::Coconut(_) => true,
            Screen::Hiscore(h) => h.can_close(),
            _ => false,
        }
    }
    /// New high score: Herby stands in front of the list and the name can be typed (touch front end: soft keyboard).
    pub fn name_entry(&self) -> bool {
        matches!(&self.screen, Screen::Hiscore(h) if h.entering_name())
    }
    /// Touch front end: set the menu's stage letter (A..O); ignored when the menu is not shown.
    pub fn set_menu_stage(&mut self, letter: char) {
        if let Screen::Menu(m) = &mut self.screen {
            m.set_stage(letter);
        }
    }
    /// Read-only: the real game (not the demo) or the coconut game is shown and paused.
    pub fn game_paused(&self) -> bool {
        match &self.screen {
            Screen::Game(g) => !g.is_demo() && g.is_paused(),
            Screen::Coconut(c) => c.is_paused(),
            _ => false,
        }
    }
    /// HiStufe: the level the demo starts at.
    pub fn hi_level(&self) -> i32 {
        self.hi_level
    }
    /// Scale and offset (x, y) of a lores pixel in the viewport (letterboxed, centred).
    pub fn layout(&self) -> (f64, f64, f64) {
        self.layout
    }

    /// Render the current screen.
    pub fn frame(&mut self) -> Frame<'_> {
        match &mut self.screen {
            Screen::Intro1(s) => s.render(&mut self.fb),
            Screen::Intro2(s) => s.render(&mut self.fb),
            Screen::Menu(m) => m.render(&mut self.fb),
            Screen::Game(g) => g.render(&mut self.fb),
            Screen::Hiscore(h) => h.render(&mut self.fb),
            Screen::Coconut(c) => c.render(&mut self.fb),
            Screen::Load(..) => self.fb.fill(0),
        }
        let (w, h, xdiv) = self.fb_dims;
        Frame { pixels: &self.fb, w, h, xdiv }
    }

    // ---------------------------------------------------------------- layout
    /// Size of the area the picture is shown in (same units as the pointer coordinates).
    pub fn set_viewport(&mut self, w: f64, h: f64) {
        self.viewport = (w.max(1.0), h.max(1.0));
        self.compute_layout();
    }

    fn compute_layout(&mut self) {
        let (fw, fh, xd) = self.fb_dims;
        if fw == 0 {
            return;
        }
        let (w, h) = self.viewport;
        let (lw, lh) = ((fw / xd) as f64, fh as f64);
        let s = (w / lw).min(h / lh);
        self.layout = (s, (w - lw * s) / 2.0, (h - lh * s) / 2.0);
    }

    /// Viewport coordinates -> lores screen pixels.
    fn to_screen(&self, x: f64, y: f64) -> (f64, f64) {
        let (s, ox, oy) = self.layout;
        ((x - ox) / s, (y - oy) / s)
    }

    // ---------------------------------------------------------------- screens
    fn set_screen(&mut self, screen: Screen) {
        self.screen = screen;
        if let Some(d) = self.screen.dims() {
            if d != self.fb_dims {
                self.fb_dims = d;
                self.fb = vec![0; d.0 * d.1];
                self.compute_layout();
            }
        }
        if let Some((cx, cy)) = self.cursor {
            let (x, y) = self.to_screen(cx, cy);
            match &mut self.screen {
                Screen::Game(g) => g.pointer(x), // the paddle starts under the pointer (flow: ?px=)
                Screen::Menu(m) => m.pointer(x, y),
                _ => {}
            }
        }
    }

    fn next_screen(&mut self, n: Next) {
        let s = match n {
            Next::Intro2 => Screen::Intro2(Intro2::new(self.intro2_assets.clone())),
            Next::Menu => {
                // the menu plays song B (the shipped disk, and the Amiga C version; the 1995 source has it
                // commented out), from its start each time the menu appears
                self.music.push(Music::Play { song: 1, at: 0.0 });
                Screen::Menu(Menu::new(self.menu_assets.clone(), self.menu_opt))
            }
            Next::Game | Next::Demo => {
                let mut o = self.opt.clone();
                o.stage = self.menu_opt.stage;
                o.hiscore = self.stored.as_ref().map(|l| l.iter().map(|e| e.1).collect());
                o.coconut = self.menu_opt.coconut;
                if n == Next::Demo {
                    // Demo: Auto paddle, starts at HiStufe (web/index.html: ?demo=1&level=hiLevel&coconut=0)
                    o.demo = true;
                    o.level = self.hi_level;
                    o.cheat = false;
                    o.coconut = false;
                }
                Screen::Game(Game::new(self.assets.clone(), o))
            }
            Next::Coconut => {
                self.ccn_count += 1;
                let seed = self.opt.seed.wrapping_add(self.ccn_count.wrapping_mul(0x9E37_79B9));
                Screen::Coconut(Coconut::new(self.ccn_assets.clone(), &self.assets.font, seed))
            }
            Next::Hiscore(mode) => {
                self.music.push(Music::Play { song: 1, at: 0.0 }); // the hall of fame plays song B too
                Screen::Hiscore(Hiscore::new(self.hi_assets.clone(), self.stored.clone(), mode, self.opt.seed))
            }
        };
        self.set_screen(s);
    }

    /// One 50 Hz frame of the current screen, then the flow.
    pub fn step(&mut self) {
        let load = |n| Some(Screen::Load(LOAD_FRAMES, n));
        let mut next = None;
        let mut coconut = None; // Some(nuts): the coconut game has ended
        match &mut self.screen {
            Screen::Intro1(s) => {
                s.step();
                if s.done() {
                    next = load(Next::Intro2);
                }
            }
            Screen::Intro2(s) => {
                s.step();
                self.music.extend(s.take_music());
                if s.done() {
                    next = load(Next::Menu);
                }
            }
            Screen::Menu(m) => {
                m.step();
                if let Some(r) = m.result() {
                    self.music.push(Music::Stop); // the menu ends: its music stops at once (no fade)
                    self.menu_opt.stage = r.stage;
                    self.menu_opt.joystick = r.joystick;
                    self.menu_opt.coconut = r.coconut;
                    if r.idle {
                        // MenuCnt ran out: FromMenu toggles, demo and hall of fame in turns
                        self.menu_opt.idle_next = if r.choice == Choice::Demo { Choice::Hisc } else { Choice::Demo };
                    }
                    next = load(match r.choice {
                        Choice::One | Choice::Two | Choice::Battle => Next::Game, // TWO PLAYER / BATTLE: the single-player game, as in the HTML flow
                        Choice::Demo => Next::Demo,
                        Choice::Hisc if r.idle => Next::Hiscore(hiscore::Mode::Attract), // idle: closed again after 15 s
                        Choice::Hisc => Next::Hiscore(hiscore::Mode::Browse),
                        Choice::Coconut => Next::Coconut, // C: the coconut game on its own (not in the original)
                        Choice::HiTest => {
                            // test area: the score of entry 99, the lowest that makes the list -> name entry
                            let list = self.stored.as_deref().unwrap_or(Hiscore::default_list(&self.hi_assets));
                            Next::Hiscore(hiscore::Mode::NewScore(list[98].1 * 10))
                        }
                        Choice::Edit => Next::Menu,       // not ported
                    });
                }
            }
            Screen::Game(g) => {
                g.step();
                self.sounds.extend(g.take_sounds());
                match g.result() {
                    Some(GameEnd::Quit) => next = load(Next::Menu), // cheat mode: no hall of fame
                    Some(GameEnd::DemoEnd { hi_level }) => {
                        // demo over (by itself or by a click): always back to the menu, no hall of fame
                        self.hi_level = self.hi_level.max(hi_level.unwrap_or(0));
                        next = load(Next::Menu);
                    }
                    Some(GameEnd::Over { score, hi_level, .. }) => {
                        self.hi_level = self.hi_level.max(hi_level.unwrap_or(0));
                        // DoHiScore: a score that does not make the list goes straight back to the menu
                        let list = self.stored.as_deref().unwrap_or(Hiscore::default_list(&self.hi_assets));
                        next = load(if hiscore::qualifies(list, score) { Next::Hiscore(hiscore::Mode::NewScore(score)) } else { Next::Menu });
                    }
                    None => {}
                }
            }
            Screen::Hiscore(h) => {
                if let Some(v) = self.hi_fade {
                    // FadeSound (Amiga hiscore.c): the picture stays, the volume - 2 per frame from $7E; below 0 the
                    // music stops, then the menu loads
                    if v >= 0 {
                        self.music.push(Music::Volume(v as f32 / 128.0));
                        self.hi_fade = Some(v - 2);
                    } else {
                        self.music.push(Music::Stop);
                        self.hi_fade = None;
                        next = load(Next::Menu);
                    }
                } else {
                    h.step();
                    if let Some(list) = h.take_saved() {
                        self.stored = Some(list.clone());
                        self.saved = Some(list);
                    }
                    if h.cheat() {
                        self.opt.cheat = true; // name AMIGA 88 -> Cheat=1
                    }
                    if h.result().is_some() {
                        self.hi_fade = Some(0x80 - 2);
                    }
                }
            }
            Screen::Coconut(c) => {
                c.step();
                if let Some(g) = self.parked.as_mut().filter(|_| !c.is_paused()) {
                    g.step(); // the HTML game page keeps stepping behind the coconut page (colour cycling)
                }
                coconut = c.result();
            }
            Screen::Load(n, to) => {
                if *n <= 1 {
                    let to = *to;
                    self.next_screen(to);
                } else {
                    *n -= 1;
                }
            }
        }
        if let Some(nuts) = coconut {
            next = match self.parked.take() {
                Some(mut g) => {
                    g.coconut_done(nuts);
                    Some(Screen::Game(g))
                }
                None => load(Next::Menu), // started from the menu
            };
        }
        if let Some(s) = next {
            self.set_screen(s);
        }
        if matches!(&self.screen, Screen::Game(g) if g.phase() == Phase::Coconut) {
            // every 3rd level change: the game waits, the coconut game takes over at once
            if let Screen::Game(mut g) = std::mem::replace(&mut self.screen, Screen::Load(1, Next::Menu)) {
                g.button(false);
                self.parked = Some(g);
            }
            self.next_screen(Next::Coconut);
        }
    }

    // ---------------------------------------------------------------- input
    /// Pointer moved (viewport coordinates).
    pub fn pointer(&mut self, x: f64, y: f64) {
        self.cursor = Some((x, y));
        let (sx, sy) = self.to_screen(x, y);
        match &mut self.screen {
            Screen::Game(g) => g.pointer(sx),
            Screen::Menu(m) => m.pointer(sx, sy),
            _ => {}
        }
    }

    /// Relative pointer movement, horizontal, in viewport units (touch control in the game: the paddle moves by the
    /// finger's movement, wherever the finger is). Other screens ignore it.
    pub fn pointer_move(&mut self, dx: f64) {
        let s = self.layout.0;
        if let Screen::Game(g) = &mut self.screen {
            g.pointer_rel(dx / s);
        }
    }

    /// Mouse button (touch: Left) at the last pointer position.
    pub fn button(&mut self, b: PointerButton, down: bool) {
        let (x, y) = self.cursor.map(|(cx, cy)| self.to_screen(cx, cy)).unwrap_or((-1.0, -1.0));
        match (&mut self.screen, b) {
            (Screen::Game(g), _) if g.is_demo() => g.button(down), // demo: any mouse button ends it
            (Screen::Game(g), PointerButton::Left) => g.button(down),
            (Screen::Intro1(s), PointerButton::Left) => s.button(down), // ends the animation / the final wait (intro1.S)
            (Screen::Intro2(s), PointerButton::Left) if down => s.click(), // left mouse button: fade out
            (Screen::Coconut(c), PointerButton::Left) => c.button(down), // jump
            (Screen::Hiscore(h), _) if down => h.mouse_down(),
            (Screen::Menu(m), b) => {
                let b = match b {
                    PointerButton::Left => Button::Left,
                    PointerButton::Right => Button::Right,
                    PointerButton::Middle => Button::Middle,
                };
                if down {
                    m.mouse_down(b, x, y);
                } else {
                    m.mouse_up(b);
                }
            }
            _ => {}
        }
    }

    /// Wheel, in browser `deltaY` pixels (positive = down, about 100 per notch): scrolls the hall of fame.
    pub fn wheel(&mut self, dy: f64) {
        if let Screen::Hiscore(h) = &mut self.screen {
            h.wheel(dy);
        }
    }

    /// Touch start (viewport units): the following drags scroll the hall of fame only if it starts on the list
    /// window plus `DRAG_MARGIN` lores pixels (to the right without limit: the window ends at the picture edge).
    pub fn drag_begin(&mut self, x: f64, y: f64) {
        let (sx, sy) = self.to_screen(x, y);
        let (lx, ly, _, lh) = hiscore::LIST_RECT;
        self.drag_ok = matches!(self.screen, Screen::Hiscore(_)) && sx >= lx - DRAG_MARGIN && sy >= ly - DRAG_MARGIN && sy <= ly + lh + DRAG_MARGIN;
    }

    /// Touch drag, vertical, in viewport units (positive = finger down): the hall of fame list follows the finger,
    /// if the touch started on the list (`drag_begin`).
    pub fn drag(&mut self, dy: f64) {
        let s = self.layout.0;
        if let (Screen::Hiscore(h), true) = (&mut self.screen, self.drag_ok) {
            h.drag(dy / s);
        }
    }

    /// Scroll position of the hall of fame list (None on other screens), for tests.
    #[doc(hidden)]
    pub fn hiscore_list_pos(&self) -> Option<i32> {
        match &self.screen {
            Screen::Hiscore(h) => Some(h.list_pos()),
            _ => None,
        }
    }

    /// Raw mouse movement (also outside the window, JOY0DAT counter): vertical scrolls the hall of fame, horizontal
    /// moves Herby in the coconut game.
    pub fn mouse_motion(&mut self, dx: f64, dy: f64) {
        match &mut self.screen {
            Screen::Hiscore(h) => h.mouse_motion(dy),
            Screen::Coconut(c) => c.mouse_motion(dx),
            _ => {}
        }
    }

    /// Key press / release; `repeat` = auto repeat.
    pub fn key(&mut self, k: FlowKey, down: bool, repeat: bool) {
        match &mut self.screen {
            Screen::Game(g) => Self::game_key(g, k, down, repeat),
            Screen::Hiscore(h) if down => {
                if repeat && h.entering_name() {
                    return; // the name entry ignores auto repeat
                }
                h.key(match k {
                    FlowKey::Escape => HiKey::Esc,
                    FlowKey::Enter => HiKey::Enter,
                    FlowKey::Backspace => HiKey::Backspace,
                    FlowKey::Up => HiKey::Up,
                    FlowKey::Down => HiKey::Down,
                    FlowKey::Left | FlowKey::Right => HiKey::Other,
                    FlowKey::PageUp => HiKey::PageUp,
                    FlowKey::PageDown => HiKey::PageDown,
                    FlowKey::Home => HiKey::Home,
                    FlowKey::End => HiKey::End,
                    FlowKey::Space => HiKey::Char(' '),
                    FlowKey::Char(c) => HiKey::Char(c),
                });
            }
            Screen::Menu(m) if down => match k {
                FlowKey::Down => m.key(MenuKey::Down),
                FlowKey::Up => m.key(MenuKey::Up),
                FlowKey::Space | FlowKey::Char('h' | 'H') => m.key(MenuKey::Hisc), // SPACE (original) or H = hall of fame
                FlowKey::Enter => m.key(MenuKey::Enter),
                FlowKey::Escape => self.quit = true, // not in the original: leaves the program
                FlowKey::Char('c' | 'C') => m.key(MenuKey::Coconut), // not in the original
                _ => {}
            },
            Screen::Coconut(c) => match k {
                FlowKey::Left | FlowKey::Char('a' | 'A') => c.key(coconut::Key::Left, down),
                FlowKey::Right | FlowKey::Char('d' | 'D') => c.key(coconut::Key::Right, down),
                FlowKey::Space | FlowKey::Up => c.key(coconut::Key::Jump, down),
                FlowKey::Char('p' | 'P') if down && !repeat => c.toggle_pause(),
                FlowKey::Escape if down && !repeat => c.quit(),
                _ => {}
            },
            // intro 1: Esc, Space or Enter act like a click; intro 2 reacts to the mouse button only (as on the Amiga)
            Screen::Intro1(s) if down && matches!(k, FlowKey::Escape | FlowKey::Space | FlowKey::Enter) => s.click(),
            _ => {}
        }
    }

    fn game_key(game: &mut Game, k: FlowKey, down: bool, repeat: bool) {
        if k == FlowKey::Enter {
            if !repeat {
                game.button(down);
            }
            return;
        }
        if !down || repeat {
            return;
        }
        let k = match k {
            FlowKey::Escape => Key::Quit,
            FlowKey::Space => Key::Pause,
            FlowKey::Char(c) => match c.to_ascii_lowercase() {
                'd' => Key::LoseLife,
                'k' => Key::Enemy,
                'e' => Key::Enlarge,
                'n' => Key::Normal,
                'r' => Key::Restart,
                's' => Key::Sound,
                'l' => Key::Door,
                'c' => Key::Cheat,
                'x' => Key::NextLevel,
                'y' | 'z' => Key::PrevLevel,
                d @ '0'..='5' => Key::Size(d as u8 - b'0'),
                _ => return,
            },
            _ => return,
        };
        game.key(k);
    }
}
