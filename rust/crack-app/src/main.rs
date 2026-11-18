//! Crack - native front end: winit window + softbuffer (software) + cpal audio. Runs the same on macOS, Linux and Windows.
//! Flow like `web/index.html`: intro 1 -> intro 2 -> game (the menu is not ported yet), with a short black
//! loading pause between the screens (the Amiga loaded each part from floppy).
mod audio;

use crack_core::assets::{Assets, Intro1Assets, Intro2Assets};
use crack_core::intro1::{self, Intro1};
use crack_core::intro2::{self, Intro2};
use crack_core::{Game, Key, Options, H, W};
use std::num::NonZeroU32;
use std::sync::Arc;
use std::time::{Duration, Instant};
use winit::application::ApplicationHandler;
use winit::dpi::LogicalSize;
use winit::event::{ElementState, MouseButton, WindowEvent};
use winit::event_loop::{ActiveEventLoop, ControlFlow, EventLoop};
use winit::keyboard::{KeyCode, PhysicalKey};
use winit::window::{Window, WindowId};

const FRAME: Duration = Duration::from_millis(20); // 50 Hz like the Amiga (PAL)
const LOAD_FRAMES: u32 = 40; // black pause between the screens (web/index.html: LOADMS = 800 ms)

#[derive(Clone, Copy, PartialEq, Eq)]
enum Next {
    Intro2,
    Game,
}

enum Screen {
    Intro1(Intro1),
    Intro2(Intro2),
    Load(u32, Next),
    Game(Game),
}

impl Screen {
    /// Render buffer size and pixels per lores pixel horizontally (the intros render hires).
    fn dims(&self) -> Option<(usize, usize, usize)> {
        match self {
            Screen::Intro1(_) => Some((intro1::FB_W, intro1::H, 2)),
            Screen::Intro2(_) => Some((intro2::FB_W, intro2::H, 2)),
            Screen::Game(_) => Some((W, H, 1)),
            Screen::Load(..) => None, // black, keeps the size of the previous screen
        }
    }
}

struct App {
    screen: Screen,
    assets: Arc<Assets>,
    intro2_assets: Arc<Intro2Assets>,
    opt: Options,
    fb_dims: (usize, usize, usize),
    cursor: Option<f64>, // last pointer x in window pixels
    audio: audio::Audio,
    window: Option<Arc<Window>>,
    context: Option<softbuffer::Context<Arc<Window>>>,
    surface: Option<softbuffer::Surface<Arc<Window>, Arc<Window>>>,
    fb: Vec<u32>,
    next: Instant,
    layout: (f64, f64, f64), // scale, offset x, offset y
}

impl App {
    fn compute_layout(&mut self, w: u32, h: u32) {
        let (fw, fh, xd) = self.fb_dims;
        let (lw, lh) = ((fw / xd) as f64, fh as f64);
        let s = (w as f64 / lw).min(h as f64 / lh);
        self.layout = (s, (w as f64 - lw * s) / 2.0, (h as f64 - lh * s) / 2.0);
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
        if let (Screen::Game(g), Some(cx)) = (&mut self.screen, self.cursor) {
            g.pointer((cx - self.layout.1) / self.layout.0); // the paddle starts under the pointer (flow: ?px=)
        }
    }

    fn next_screen(&mut self, n: Next) {
        let s = match n {
            Next::Intro2 => Screen::Intro2(Intro2::new(self.intro2_assets.clone())),
            Next::Game => Screen::Game(Game::new(self.assets.clone(), self.opt.clone())),
        };
        self.set_screen(s);
    }

    /// One 50 Hz frame of the current screen, then the flow.
    fn step(&mut self) {
        let mut next = None;
        match &mut self.screen {
            Screen::Intro1(s) => {
                s.step();
                if s.done() {
                    next = Some(Screen::Load(LOAD_FRAMES, Next::Intro2));
                }
            }
            Screen::Intro2(s) => {
                s.step();
                for m in s.take_music() {
                    self.audio.music(&m);
                }
                if s.done() {
                    next = Some(Screen::Load(LOAD_FRAMES, Next::Game));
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
            Screen::Game(g) => {
                g.step();
                for e in g.take_sounds() {
                    self.audio.play(&e);
                }
            }
        }
        if let Some(s) = next {
            self.set_screen(s);
        }
    }

    fn exit_requested(&self) -> bool {
        matches!(&self.screen, Screen::Game(g) if g.exit_requested())
    }

    fn render_screen(&mut self) {
        match &mut self.screen {
            Screen::Intro1(s) => s.render(&mut self.fb),
            Screen::Intro2(s) => s.render(&mut self.fb),
            Screen::Game(g) => g.render(&mut self.fb),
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
}

impl ApplicationHandler for App {
    fn resumed(&mut self, el: &ActiveEventLoop) {
        if self.window.is_some() {
            return;
        }
        let attrs = Window::default_attributes().with_title("CRACK").with_inner_size(LogicalSize::new(960.0, 600.0));
        let window = Arc::new(el.create_window(attrs).expect("window"));
        window.set_cursor_visible(false);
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
                self.cursor = Some(position.x);
                let (s, ox, _) = self.layout;
                if let Screen::Game(g) = &mut self.screen {
                    g.pointer((position.x - ox) / s);
                }
            }
            WindowEvent::MouseInput { state, button: MouseButton::Left, .. } => {
                let down = state == ElementState::Pressed;
                match &mut self.screen {
                    Screen::Game(g) => g.button(down),
                    Screen::Intro1(s) if down => s.skip(), // flow: a click ends intro 1 at once
                    Screen::Intro2(s) if down => s.click(), // left mouse button: fade out
                    _ => {}
                }
            }
            WindowEvent::KeyboardInput { event, .. } => {
                let down = event.state == ElementState::Pressed;
                let PhysicalKey::Code(code) = event.physical_key else { return };
                let Screen::Game(game) = &mut self.screen else {
                    // intro 1 in the flow: Esc, Space or Enter skip it; intro 2 reacts to the mouse button only (as on the Amiga)
                    if let Screen::Intro1(s) = &mut self.screen {
                        if down && matches!(code, KeyCode::Escape | KeyCode::Space | KeyCode::Enter | KeyCode::NumpadEnter) {
                            s.skip();
                        }
                    }
                    return;
                };
                if code == KeyCode::Enter || code == KeyCode::NumpadEnter {
                    if !event.repeat {
                        game.button(down);
                    }
                    return;
                }
                if !down || event.repeat {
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
            WindowEvent::RedrawRequested => self.redraw(),
            _ => {}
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
        if self.exit_requested() {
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
            "--start" => start = args.next().unwrap_or_default(),
            "-h" | "--help" => {
                println!("crack [--start intro1|intro2|game] [--stage A..O] [--level 1..32] [--pic 1..8] [--seed N] [--cheat] [--mute]\nIntros: click (intro 1 also Esc/Space/Enter) skips. Game keys: Esc quit, Space pause, Enter/click launch, mouse = paddle, R restart, S sound, E/N paddle size, 0-5 size, D lose life, L door, C cheat (X next / Y previous level)");
                return;
            }
            _ => {}
        }
    }
    let assets = Arc::new(Assets::load());
    let intro2_assets = Arc::new(Intro2Assets::load());
    let audio = audio::Audio::new(&assets, [intro2_assets.music_a, intro2_assets.music_b], mute);
    let screen = match start.as_str() {
        "game" => Screen::Game(Game::new(assets.clone(), opt.clone())),
        "intro2" => Screen::Intro2(Intro2::new(intro2_assets.clone())),
        _ => Screen::Intro1(Intro1::new(Arc::new(Intro1Assets::load()))),
    };
    let fb_dims = screen.dims().unwrap();
    let mut app = App {
        screen,
        assets,
        intro2_assets,
        opt,
        fb_dims,
        cursor: None,
        audio,
        window: None,
        context: None,
        surface: None,
        fb: vec![0; fb_dims.0 * fb_dims.1],
        next: Instant::now(),
        layout: (3.0, 0.0, 0.0),
    };
    let el = EventLoop::new().expect("event loop");
    el.run_app(&mut app).expect("run");
}
