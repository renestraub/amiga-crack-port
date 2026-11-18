//! Crack - native front end: winit window + softbuffer (software) + cpal audio. Runs the same on macOS, Linux and Windows.
mod audio;

use crack_core::assets::Assets;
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

struct App {
    game: Game,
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
        let s = (w as f64 / W as f64).min(h as f64 / H as f64);
        self.layout = (s, (w as f64 - W as f64 * s) / 2.0, (h as f64 - H as f64 * s) / 2.0);
    }
    fn redraw(&mut self) {
        let (Some(window), Some(surface)) = (&self.window, &mut self.surface) else { return };
        let size = window.inner_size();
        let (Some(w), Some(h)) = (NonZeroU32::new(size.width), NonZeroU32::new(size.height)) else { return };
        surface.resize(w, h).ok();
        self.game.render(&mut self.fb);
        let Ok(mut buf) = surface.buffer_mut() else { return };
        let (s, ox, oy) = self.layout;
        let (dw, dh) = (size.width as usize, size.height as usize);
        for p in buf.iter_mut() {
            *p = 0;
        }
        let x0 = ox.round() as usize;
        let y0 = oy.round() as usize;
        let (vw, vh) = ((W as f64 * s) as usize, (H as f64 * s) as usize);
        let xmap: Vec<usize> = (0..vw).map(|x| ((x as f64 / s) as usize).min(W - 1)).collect();
        for y in 0..vh.min(dh.saturating_sub(y0)) {
            let sy = ((y as f64 / s) as usize).min(H - 1);
            let row = &self.fb[sy * W..sy * W + W];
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
                let (s, ox, _) = self.layout;
                self.game.pointer((position.x - ox) / s);
            }
            WindowEvent::MouseInput { state, button: MouseButton::Left, .. } => self.game.button(state == ElementState::Pressed),
            WindowEvent::KeyboardInput { event, .. } => {
                let down = event.state == ElementState::Pressed;
                let PhysicalKey::Code(code) = event.physical_key else { return };
                if code == KeyCode::Enter || code == KeyCode::NumpadEnter {
                    if !event.repeat {
                        self.game.button(down);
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
                self.game.key(k);
            }
            WindowEvent::RedrawRequested => self.redraw(),
            _ => {}
        }
    }

    fn about_to_wait(&mut self, el: &ActiveEventLoop) {
        let now = Instant::now();
        let mut n = 0;
        while now >= self.next && n < 5 {
            self.game.step();
            for e in self.game.take_sounds() {
                self.audio.play(&e);
            }
            self.next += FRAME;
            n += 1;
        }
        if now >= self.next {
            self.next = now + FRAME; // too far behind: skip
        }
        if self.game.exit_requested() {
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
    let mut args = std::env::args().skip(1);
    while let Some(a) = args.next() {
        match a.as_str() {
            "--stage" => opt.stage = args.next().and_then(|s| s.chars().next()).unwrap_or('A').to_ascii_uppercase(),
            "--level" => opt.level = args.next().and_then(|s| s.parse().ok()).unwrap_or(1),
            "--pic" => opt.pic = args.next().and_then(|s| s.parse().ok()).unwrap_or(1),
            "--seed" => opt.seed = args.next().and_then(|s| s.parse().ok()).unwrap_or(1),
            "--cheat" => opt.cheat = true,
            "--mute" => mute = true,
            "-h" | "--help" => {
                println!("crack [--stage A..O] [--level 1..32] [--pic 1..8] [--seed N] [--cheat] [--mute]\nKeys: Esc quit, Space pause, Enter/click launch, mouse = paddle, R restart, S sound, E/N paddle size, 0-5 size, D lose life, L door, C cheat (X next / Y previous level)");
                return;
            }
            _ => {}
        }
    }
    let assets = Arc::new(Assets::load());
    let audio = audio::Audio::new(&assets, mute);
    let game = Game::new(assets, opt);
    let mut app = App {
        game,
        audio,
        window: None,
        context: None,
        surface: None,
        fb: vec![0; W * H],
        next: Instant::now(),
        layout: (3.0, 0.0, 0.0),
    };
    let el = EventLoop::new().expect("event loop");
    el.run_app(&mut app).expect("run");
}
