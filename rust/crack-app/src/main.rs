//! Crack - native front end: winit window + softbuffer (software) + cpal audio. Runs the same on macOS, Linux and Windows.
//! Flow like `web/index.html`: intro 1 -> intro 2 -> menu -> game -> hall of fame (name entry if the score qualifies)
//! -> menu, with a short black loading pause between the screens (the Amiga loaded each part from floppy).
//! The hall of fame list is kept in a file (`hiscore.json`, the HTML port uses localStorage).
mod audio;

use crack_core::assets::{Assets, HiscoreAssets, Intro1Assets, Intro2Assets, MenuAssets};
use crack_core::hiscore::{self, HiKey, Hiscore};
use crack_core::intro1::{self, Intro1};
use crack_core::intro2::{self, Intro2};
use crack_core::menu::{self, Button, Choice, Menu, MenuKey, MenuOptions};
use crack_core::{Game, GameEnd, Key, Options, H, W};
use std::num::NonZeroU32;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::{Duration, Instant};
use winit::application::ApplicationHandler;
use winit::dpi::LogicalSize;
use winit::event::{DeviceEvent, DeviceId, ElementState, MouseButton, MouseScrollDelta, WindowEvent};
use winit::event_loop::{ActiveEventLoop, ControlFlow, EventLoop};
use winit::keyboard::{Key as LKey, KeyCode, NamedKey, PhysicalKey};
use winit::window::{Window, WindowId};

const FRAME: Duration = Duration::from_millis(20); // 50 Hz like the Amiga (PAL)
const LOAD_FRAMES: u32 = 40; // black pause between the screens (web/index.html: LOADMS = 800 ms)

#[derive(Clone, Copy, PartialEq, Eq)]
enum Next {
    Intro2,
    Menu,
    Game,
    Demo,
    Hiscore(hiscore::Mode),
}

enum Screen {
    Intro1(Intro1),
    Intro2(Intro2),
    Menu(Menu),
    Game(Game),
    Hiscore(Hiscore),
    Load(u32, Next),
}

impl Screen {
    /// Render buffer size and pixels per lores pixel horizontally (the intros render hires).
    fn dims(&self) -> Option<(usize, usize, usize)> {
        match self {
            Screen::Intro1(_) => Some((intro1::FB_W, intro1::H, 2)),
            Screen::Intro2(_) => Some((intro2::FB_W, intro2::H, 2)),
            Screen::Menu(_) => Some((menu::W, menu::H, 1)),
            Screen::Game(_) => Some((W, H, 1)),
            Screen::Hiscore(_) => Some((hiscore::W, hiscore::H, 1)),
            Screen::Load(..) => None, // black, keeps the size of the previous screen
        }
    }
}

/// Where the hall of fame is stored (SaveHiScore): the platform's per-user data folder.
fn hiscore_path() -> Option<PathBuf> {
    let env = |k: &str| std::env::var_os(k).map(PathBuf::from);
    let dir = if cfg!(target_os = "macos") {
        env("HOME")?.join("Library/Application Support/Crack")
    } else if cfg!(windows) {
        env("APPDATA")?.join("Crack")
    } else {
        env("XDG_DATA_HOME").or_else(|| env("HOME").map(|h| h.join(".local/share")))?.join("crack")
    };
    Some(dir.join("hiscore.json"))
}

fn load_hiscore() -> Option<Vec<(String, i64)>> {
    let s = std::fs::read(hiscore_path()?).ok()?;
    let v: Vec<(String, i64)> = serde_json::from_slice(&s).ok()?;
    (v.len() == 100).then_some(v)
}

fn save_hiscore(list: &[(String, i64)]) {
    let Some(p) = hiscore_path() else { return };
    let r = p.parent().map(std::fs::create_dir_all).unwrap_or(Ok(())).and_then(|_| std::fs::write(&p, serde_json::to_vec(list).unwrap_or_default()));
    if let Err(e) = r {
        eprintln!("hall of fame not saved ({}): {e}", p.display());
    }
}

struct App {
    screen: Screen,
    assets: Arc<Assets>,
    intro2_assets: Arc<Intro2Assets>,
    menu_assets: Arc<MenuAssets>,
    hi_assets: Arc<HiscoreAssets>,
    opt: Options,
    menu_opt: MenuOptions,
    stored: Option<Vec<(String, i64)>>, // the hall of fame (None = default list)
    hi_level: i32,                      // HiStufe: best level reached (the demo starts there)
    fb_dims: (usize, usize, usize),
    cursor: Option<(f64, f64)>, // last pointer position in window pixels
    audio: audio::Audio,
    window: Option<Arc<Window>>,
    context: Option<softbuffer::Context<Arc<Window>>>,
    surface: Option<softbuffer::Surface<Arc<Window>, Arc<Window>>>,
    fb: Vec<u32>,
    next: Instant,
    layout: (f64, f64, f64), // scale, offset x, offset y
    quit: bool,
}

impl App {
    fn compute_layout(&mut self, w: u32, h: u32) {
        let (fw, fh, xd) = self.fb_dims;
        let (lw, lh) = ((fw / xd) as f64, fh as f64);
        let s = (w as f64 / lw).min(h as f64 / lh);
        self.layout = (s, (w as f64 - lw * s) / 2.0, (h as f64 - lh * s) / 2.0);
    }

    /// Window pixels -> lores screen pixels.
    fn to_screen(&self, x: f64, y: f64) -> (f64, f64) {
        let (s, ox, oy) = self.layout;
        ((x - ox) / s, (y - oy) / s)
    }

    fn set_screen(&mut self, screen: Screen) {
        self.screen = screen;
        if let Some(d) = self.screen.dims() {
            if d != self.fb_dims {
                self.fb_dims = d;
                self.fb = vec![0; d.0 * d.1];
                if let Some(w) = &self.window {
                    let s = w.inner_size();
                    self.compute_layout(s.width.max(1), s.height.max(1));
                }
            }
        }
        if let Some(w) = &self.window {
            w.set_cursor_visible(matches!(self.screen, Screen::Menu(_))); // the menu is used with the pointer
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
            Next::Menu => Screen::Menu(Menu::new(self.menu_assets.clone(), self.menu_opt)),
            Next::Game | Next::Demo => {
                let mut o = self.opt.clone();
                o.stage = self.menu_opt.stage;
                o.hiscore = self.stored.as_ref().map(|l| l.iter().map(|e| e.1).collect());
                if n == Next::Demo {
                    // Demo: Auto paddle, starts at HiStufe (web/index.html: ?demo=1&level=hiLevel&coconut=0)
                    o.demo = true;
                    o.level = self.hi_level;
                    o.cheat = false;
                }
                Screen::Game(Game::new(self.assets.clone(), o))
            }
            Next::Hiscore(mode) => Screen::Hiscore(Hiscore::new(self.hi_assets.clone(), self.stored.clone(), mode, self.opt.seed)),
        };
        self.set_screen(s);
    }

    /// One 50 Hz frame of the current screen, then the flow.
    fn step(&mut self) {
        let load = |n| Some(Screen::Load(LOAD_FRAMES, n));
        let mut next = None;
        match &mut self.screen {
            Screen::Intro1(s) => {
                s.step();
                if s.done() {
                    next = load(Next::Intro2);
                }
            }
            Screen::Intro2(s) => {
                s.step();
                for m in s.take_music() {
                    self.audio.music(&m);
                }
                if s.done() {
                    next = load(Next::Menu);
                }
            }
            Screen::Menu(m) => {
                m.step();
                if let Some(r) = m.result() {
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
                        Choice::Edit | Choice::Coconut => Next::Menu, // not ported
                    });
                }
            }
            Screen::Game(g) => {
                g.step();
                for e in g.take_sounds() {
                    self.audio.play(&e);
                }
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
                h.step();
                if let Some(list) = h.take_saved() {
                    save_hiscore(&list);
                    self.stored = Some(list);
                }
                if h.cheat() {
                    self.opt.cheat = true; // name AMIGA 88 -> Cheat=1
                }
                if h.result().is_some() {
                    next = load(Next::Menu);
                }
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
        if let Some(s) = next {
            self.set_screen(s);
        }
    }

    fn render_screen(&mut self) {
        match &mut self.screen {
            Screen::Intro1(s) => s.render(&mut self.fb),
            Screen::Intro2(s) => s.render(&mut self.fb),
            Screen::Menu(m) => m.render(&mut self.fb),
            Screen::Game(g) => g.render(&mut self.fb),
            Screen::Hiscore(h) => h.render(&mut self.fb),
            Screen::Load(..) => self.fb.fill(0),
        }
    }

    fn redraw(&mut self) {
        self.render_screen();
        let (Some(window), Some(surface)) = (&self.window, &mut self.surface) else { return };
        let size = window.inner_size();
        let (Some(w), Some(h)) = (NonZeroU32::new(size.width), NonZeroU32::new(size.height)) else { return };
        surface.resize(w, h).ok();
        let Ok(mut buf) = surface.buffer_mut() else { return };
        let (s, ox, oy) = self.layout;
        let (fw, fh, xd) = self.fb_dims;
        let (dw, dh) = (size.width as usize, size.height as usize);
        for p in buf.iter_mut() {
            *p = 0;
        }
        let x0 = ox.round() as usize;
        let y0 = oy.round() as usize;
        let (vw, vh) = (((fw / xd) as f64 * s) as usize, (fh as f64 * s) as usize);
        let xmap: Vec<usize> = (0..vw).map(|x| ((x as f64 / s * xd as f64) as usize).min(fw - 1)).collect();
        for y in 0..vh.min(dh.saturating_sub(y0)) {
            let sy = ((y as f64 / s) as usize).min(fh - 1);
            let row = &self.fb[sy * fw..sy * fw + fw];
            let dst = &mut buf[(y0 + y) * dw + x0..(y0 + y) * dw + x0 + vw.min(dw - x0)];
            for (d, &sx) in dst.iter_mut().zip(xmap.iter()) {
                *d = row[sx];
            }
        }
        window.pre_present_notify();
        buf.present().ok();
    }

    fn game_key(game: &mut Game, code: KeyCode, down: bool, repeat: bool) {
        if code == KeyCode::Enter || code == KeyCode::NumpadEnter {
            if !repeat {
                game.button(down);
            }
            return;
        }
        if !down || repeat {
            return;
        }
        let k = match code {
            KeyCode::Escape => Key::Quit,
            KeyCode::Space => Key::Pause,
            KeyCode::KeyD => Key::LoseLife,
            KeyCode::KeyE => Key::Enlarge,
            KeyCode::KeyN => Key::Normal,
            KeyCode::KeyR => Key::Restart,
            KeyCode::KeyS => Key::Sound,
            KeyCode::KeyL => Key::Door,
            KeyCode::KeyC => Key::Cheat,
            KeyCode::KeyX => Key::NextLevel,
            KeyCode::KeyY | KeyCode::KeyZ => Key::PrevLevel,
            KeyCode::Digit0 => Key::Size(0),
            KeyCode::Digit1 => Key::Size(1),
            KeyCode::Digit2 => Key::Size(2),
            KeyCode::Digit3 => Key::Size(3),
            KeyCode::Digit4 => Key::Size(4),
            KeyCode::Digit5 => Key::Size(5),
            _ => return,
        };
        game.key(k);
    }

    fn hiscore_key(h: &mut Hiscore, key: &LKey, repeat: bool) {
        if repeat && h.entering_name() {
            return; // the name entry ignores auto repeat
        }
        let k = match key {
            LKey::Named(NamedKey::Escape) => HiKey::Esc,
            LKey::Named(NamedKey::Enter) => HiKey::Enter,
            LKey::Named(NamedKey::Backspace | NamedKey::Delete) => HiKey::Backspace,
            LKey::Named(NamedKey::ArrowUp) => HiKey::Up,
            LKey::Named(NamedKey::ArrowDown) => HiKey::Down,
            LKey::Named(NamedKey::PageUp) => HiKey::PageUp,
            LKey::Named(NamedKey::PageDown) => HiKey::PageDown,
            LKey::Named(NamedKey::Home) => HiKey::Home,
            LKey::Named(NamedKey::End) => HiKey::End,
            LKey::Named(NamedKey::Space) => HiKey::Char(' '),
            LKey::Character(s) => s.chars().next().map(HiKey::Char).unwrap_or(HiKey::Other),
            _ => HiKey::Other,
        };
        h.key(k);
    }
}

impl ApplicationHandler for App {
    fn resumed(&mut self, el: &ActiveEventLoop) {
        if self.window.is_some() {
            return;
        }
        let attrs = Window::default_attributes().with_title("CRACK").with_inner_size(LogicalSize::new(960.0, 600.0));
        let window = Arc::new(el.create_window(attrs).expect("window"));
        window.set_cursor_visible(matches!(self.screen, Screen::Menu(_)));
        let context = softbuffer::Context::new(window.clone()).expect("softbuffer context");
        let surface = softbuffer::Surface::new(&context, window.clone()).expect("softbuffer surface");
        let s = window.inner_size();
        self.compute_layout(s.width.max(1), s.height.max(1));
        self.window = Some(window);
        self.context = Some(context);
        self.surface = Some(surface);
        self.next = Instant::now();
    }

    fn window_event(&mut self, el: &ActiveEventLoop, _id: WindowId, ev: WindowEvent) {
        match ev {
            WindowEvent::CloseRequested => el.exit(),
            WindowEvent::Resized(s) => {
                self.compute_layout(s.width.max(1), s.height.max(1));
            }
            WindowEvent::CursorMoved { position, .. } => {
                self.cursor = Some((position.x, position.y));
                let (x, y) = self.to_screen(position.x, position.y);
                match &mut self.screen {
                    Screen::Game(g) => g.pointer(x),
                    Screen::Menu(m) => m.pointer(x, y),
                    _ => {}
                }
            }
            WindowEvent::MouseInput { state, button, .. } => {
                let down = state == ElementState::Pressed;
                let (x, y) = self.cursor.map(|(cx, cy)| self.to_screen(cx, cy)).unwrap_or((-1.0, -1.0));
                match (&mut self.screen, button) {
                    (Screen::Game(g), _) if g.is_demo() => g.button(down), // demo: any mouse button ends it
                    (Screen::Game(g), MouseButton::Left) => g.button(down),
                    (Screen::Intro1(s), MouseButton::Left) if down => s.skip(), // flow: a click ends intro 1 at once
                    (Screen::Intro2(s), MouseButton::Left) if down => s.click(), // left mouse button: fade out
                    (Screen::Hiscore(h), _) if down => h.mouse_down(),
                    (Screen::Menu(m), b) => {
                        let b = match b {
                            MouseButton::Left => Button::Left,
                            MouseButton::Right => Button::Right,
                            MouseButton::Middle => Button::Middle,
                            _ => return,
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
            WindowEvent::MouseWheel { delta, .. } => {
                if let Screen::Hiscore(h) = &mut self.screen {
                    // browser deltaY: positive = down, about 100 px per wheel notch
                    let dy = match delta {
                        MouseScrollDelta::LineDelta(_, y) => -y as f64 * 100.0,
                        MouseScrollDelta::PixelDelta(p) => -p.y,
                    };
                    h.wheel(dy);
                }
            }
            WindowEvent::KeyboardInput { event, .. } => {
                let down = event.state == ElementState::Pressed;
                let PhysicalKey::Code(code) = event.physical_key else { return };
                match &mut self.screen {
                    Screen::Game(g) => Self::game_key(g, code, down, event.repeat),
                    Screen::Hiscore(h) if down => Self::hiscore_key(h, &event.logical_key, event.repeat),
                    Screen::Menu(m) if down => match code {
                        KeyCode::ArrowDown => m.key(MenuKey::Down),
                        KeyCode::ArrowUp => m.key(MenuKey::Up),
                        KeyCode::Space | KeyCode::KeyH => m.key(MenuKey::Hisc), // SPACE (original) or H = hall of fame
                        KeyCode::Enter | KeyCode::NumpadEnter => m.key(MenuKey::Enter),
                        KeyCode::Escape => self.quit = true, // not in the original: leaves the program
                        _ => {} // C (coconut game) is not ported
                    },
                    // intro 1 in the flow: Esc, Space or Enter skip it; intro 2 reacts to the mouse button only (as on the Amiga)
                    Screen::Intro1(s) if down && matches!(code, KeyCode::Escape | KeyCode::Space | KeyCode::Enter | KeyCode::NumpadEnter) => s.skip(),
                    _ => {}
                }
            }
            WindowEvent::RedrawRequested => self.redraw(),
            _ => {}
        }
    }

    fn device_event(&mut self, _el: &ActiveEventLoop, _id: DeviceId, ev: DeviceEvent) {
        // the hall of fame scrolls with vertical mouse movement (JOY0DAT counter), also when the pointer leaves the window
        if let (DeviceEvent::MouseMotion { delta: (_, dy) }, Screen::Hiscore(h)) = (ev, &mut self.screen) {
            h.mouse_motion(dy);
        }
    }

    fn about_to_wait(&mut self, el: &ActiveEventLoop) {
        let now = Instant::now();
        let mut n = 0;
        while now >= self.next && n < 5 {
            self.step();
            self.next += FRAME;
            n += 1;
        }
        if now >= self.next {
            self.next = now + FRAME; // too far behind: skip
        }
        if self.quit {
            el.exit();
            return;
        }
        if n > 0 {
            if let Some(w) = &self.window {
                w.request_redraw();
            }
        }
        el.set_control_flow(ControlFlow::WaitUntil(self.next));
    }
}

fn main() {
    let mut opt = Options::default();
    opt.seed = std::time::SystemTime::now().duration_since(std::time::UNIX_EPOCH).map(|d| d.as_nanos() as u32).unwrap_or(1);
    let mut mute = false;
    let mut reset_hi = false;
    let mut start = String::from("intro1");
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            "--stage" => opt.stage = args.next().and_then(|s| s.chars().next()).unwrap_or('A').to_ascii_uppercase(),
            "--level" => opt.level = args.next().and_then(|s| s.parse().ok()).unwrap_or(1),
            "--pic" => opt.pic = args.next().and_then(|s| s.parse().ok()).unwrap_or(1),
            "--seed" => opt.seed = args.next().and_then(|s| s.parse().ok()).unwrap_or(1),
            "--cheat" => opt.cheat = true,
            "--mute" => mute = true,
            "--resethi" => reset_hi = true,
            "--start" => start = args.next().unwrap_or_default(),
            "-h" | "--help" => {
                println!(
                    "crack [--start intro1|intro2|menu|game|demo|hiscore] [--stage A..O] [--level 1..32] [--pic 1..8] [--seed N] [--cheat] [--mute] [--resethi]\n\
                     Intros: click (intro 1 also Esc/Space/Enter) skips.\n\
                     Menu: pointer + click, Up/Down + Enter, Space/H hall of fame, right/left button on STAGE = next/previous stage, Esc quit;\n\
                     idle for 30 s: demo and hall of fame in turns (a click, Enter or Esc ends the demo).\n\
                     Hall of fame: mouse/wheel/arrows/PgUp/PgDn/Home/End scroll, H hidden credits, Esc close.\n\
                     Game: Esc end, Space pause, Enter/click launch, mouse = paddle, R restart, S sound, E/N paddle size, 0-5 size, D lose life, L door, C cheat (X next / Y previous level)"
                );
                return;
            }
            _ => {}
        }
    }
    if reset_hi {
        if let Some(p) = hiscore_path() {
            std::fs::remove_file(p).ok(); // back to the original hall of fame (HTML: ?resethi=1)
        }
    }
    let assets = Arc::new(Assets::load());
    let intro2_assets = Arc::new(Intro2Assets::load());
    let menu_assets = Arc::new(MenuAssets::load());
    let hi_assets = Arc::new(HiscoreAssets::load());
    let audio = audio::Audio::new(&assets, [intro2_assets.music_a, intro2_assets.music_b], mute);
    // idle menu: demo first, then hall of fame, in turns (web/index.html: idleNext 'DEMO')
    let menu_opt = MenuOptions { stage: opt.stage, idle_next: Choice::Demo, ..Default::default() };
    let stored = load_hiscore();
    let mut app = App {
        screen: Screen::Load(1, Next::Menu),
        assets,
        intro2_assets,
        menu_assets,
        hi_assets,
        opt,
        menu_opt,
        stored,
        hi_level: 1,
        fb_dims: (0, 0, 1), // set by the first screen
        cursor: None,
        audio,
        window: None,
        context: None,
        surface: None,
        fb: Vec::new(),
        next: Instant::now(),
        layout: (3.0, 0.0, 0.0),
        quit: false,
    };
    match start.as_str() {
        "game" => app.next_screen(Next::Game),
        "demo" => app.next_screen(Next::Demo),
        "intro2" => app.next_screen(Next::Intro2),
        "menu" => app.next_screen(Next::Menu),
        "hiscore" => app.next_screen(Next::Hiscore(hiscore::Mode::Browse)),
        _ => app.set_screen(Screen::Intro1(Intro1::new(Arc::new(Intro1Assets::load())))),
    }
    let el = EventLoop::new().expect("event loop");
    el.run_app(&mut app).expect("run");
}
