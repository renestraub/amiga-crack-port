//! Crack - native desktop front end: winit window + softbuffer (software) + cpal audio. Runs the same on macOS, Linux and Windows.
//! The screen flow (intros, menu, game, demo, hall of fame) is `crack_core::flow::Flow`; this file only adds the window,
//! the scaled blit, the audio output, the input translation and the hall of fame file.
mod audio;

use crack_core::flow::{Flow, FlowKey, PointerButton, Start};
use crack_core::Options;
use std::num::NonZeroU32;
use std::path::PathBuf;
use std::sync::Arc;
use std::time::{Duration, Instant};
use winit::application::ApplicationHandler;
use winit::dpi::LogicalSize;
use winit::event::{DeviceEvent, DeviceId, ElementState, MouseButton, MouseScrollDelta, WindowEvent};
use winit::event_loop::{ActiveEventLoop, ControlFlow, EventLoop};
use winit::keyboard::{Key as LKey, NamedKey};
use winit::window::{Window, WindowId};

const FRAME: Duration = Duration::from_millis(20); // 50 Hz like the Amiga (PAL)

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

/// winit logical key -> flow key (letters and digits as typed).
fn flow_key(k: &LKey) -> Option<FlowKey> {
    Some(match k {
        LKey::Named(NamedKey::Escape) => FlowKey::Escape,
        LKey::Named(NamedKey::Enter) => FlowKey::Enter,
        LKey::Named(NamedKey::Space) => FlowKey::Space,
        LKey::Named(NamedKey::Backspace | NamedKey::Delete) => FlowKey::Backspace,
        LKey::Named(NamedKey::ArrowUp) => FlowKey::Up,
        LKey::Named(NamedKey::ArrowDown) => FlowKey::Down,
        LKey::Named(NamedKey::ArrowLeft) => FlowKey::Left,
        LKey::Named(NamedKey::ArrowRight) => FlowKey::Right,
        LKey::Named(NamedKey::PageUp) => FlowKey::PageUp,
        LKey::Named(NamedKey::PageDown) => FlowKey::PageDown,
        LKey::Named(NamedKey::Home) => FlowKey::Home,
        LKey::Named(NamedKey::End) => FlowKey::End,
        LKey::Character(s) => match s.chars().next()? {
            ' ' => FlowKey::Space,
            c => FlowKey::Char(c),
        },
        _ => return None,
    })
}

struct App {
    flow: Flow,
    audio: audio::Audio,
    window: Option<Arc<Window>>,
    context: Option<softbuffer::Context<Arc<Window>>>,
    surface: Option<softbuffer::Surface<Arc<Window>, Arc<Window>>>,
    next: Instant,
    cursor_shown: Option<bool>,
}

impl App {
    /// One 50 Hz frame: flow step, then its sound, music and storage requests.
    fn step(&mut self) {
        self.flow.step();
        for e in self.flow.take_sounds() {
            self.audio.play(&e);
        }
        for m in self.flow.take_music() {
            self.audio.music(&m);
        }
        if let Some(list) = self.flow.take_saved() {
            save_hiscore(&list);
        }
        let show = self.flow.cursor_visible();
        if self.cursor_shown != Some(show) {
            if let Some(w) = &self.window {
                w.set_cursor_visible(show); // the system pointer is only used in the menu
                self.cursor_shown = Some(show);
            }
        }
    }

    fn redraw(&mut self) {
        let (Some(window), Some(surface)) = (&self.window, &mut self.surface) else { return };
        let size = window.inner_size();
        let (Some(w), Some(h)) = (NonZeroU32::new(size.width), NonZeroU32::new(size.height)) else { return };
        surface.resize(w, h).ok();
        let Ok(mut buf) = surface.buffer_mut() else { return };
        let (s, ox, oy) = self.flow.layout();
        let fr = self.flow.frame();
        let (fw, fh, xd) = (fr.w, fr.h, fr.xdiv);
        let (dw, dh) = (size.width as usize, size.height as usize);
        for p in buf.iter_mut() {
            *p = 0;
        }
        if fw > 0 {
            let x0 = ox.round().max(0.0) as usize;
            let y0 = oy.round().max(0.0) as usize;
            let (vw, vh) = (((fw / xd) as f64 * s) as usize, (fh as f64 * s) as usize);
            let xmap: Vec<usize> = (0..vw).map(|x| ((x as f64 / s * xd as f64) as usize).min(fw - 1)).collect();
            for y in 0..vh.min(dh.saturating_sub(y0)) {
                let sy = ((y as f64 / s) as usize).min(fh - 1);
                let row = &fr.pixels[sy * fw..sy * fw + fw];
                let dst = &mut buf[(y0 + y) * dw + x0..(y0 + y) * dw + x0 + vw.min(dw - x0)];
                for (d, &sx) in dst.iter_mut().zip(xmap.iter()) {
                    *d = row[sx];
                }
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
        let show = self.flow.cursor_visible();
        window.set_cursor_visible(show);
        self.cursor_shown = Some(show);
        let context = softbuffer::Context::new(window.clone()).expect("softbuffer context");
        let surface = softbuffer::Surface::new(&context, window.clone()).expect("softbuffer surface");
        let s = window.inner_size();
        self.flow.set_viewport(s.width as f64, s.height as f64);
        self.window = Some(window);
        self.context = Some(context);
        self.surface = Some(surface);
        self.next = Instant::now();
    }

    fn window_event(&mut self, el: &ActiveEventLoop, _id: WindowId, ev: WindowEvent) {
        match ev {
            WindowEvent::CloseRequested => el.exit(),
            WindowEvent::Resized(s) => self.flow.set_viewport(s.width as f64, s.height as f64),
            WindowEvent::CursorMoved { position, .. } => self.flow.pointer(position.x, position.y),
            WindowEvent::MouseInput { state, button, .. } => {
                let b = match button {
                    MouseButton::Left => PointerButton::Left,
                    MouseButton::Right => PointerButton::Right,
                    MouseButton::Middle => PointerButton::Middle,
                    _ => return,
                };
                self.flow.button(b, state == ElementState::Pressed);
            }
            WindowEvent::MouseWheel { delta, .. } => {
                // browser deltaY: positive = down, about 100 px per wheel notch
                let dy = match delta {
                    MouseScrollDelta::LineDelta(_, y) => -y as f64 * 100.0,
                    MouseScrollDelta::PixelDelta(p) => -p.y,
                };
                self.flow.wheel(dy);
            }
            WindowEvent::KeyboardInput { event, .. } => {
                if let Some(k) = flow_key(&event.logical_key) {
                    self.flow.key(k, event.state == ElementState::Pressed, event.repeat);
                }
            }
            WindowEvent::RedrawRequested => self.redraw(),
            _ => {}
        }
    }

    fn device_event(&mut self, _el: &ActiveEventLoop, _id: DeviceId, ev: DeviceEvent) {
        // the hall of fame scrolls with vertical mouse movement (JOY0DAT counter), also when the pointer leaves the window;
        // the coconut game uses the horizontal movement
        if let DeviceEvent::MouseMotion { delta: (dx, dy) } = ev {
            self.flow.mouse_motion(dx, dy);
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
        if self.flow.quit_requested() {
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
    let mut start = Start::Intro1;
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
            "--start" => {
                start = match args.next().unwrap_or_default().as_str() {
                    "intro2" => Start::Intro2,
                    "menu" => Start::Menu,
                    "game" => Start::Game,
                    "demo" => Start::Demo,
                    "hiscore" => Start::Hiscore,
                    "coconut" => Start::Coconut,
                    _ => Start::Intro1,
                }
            }
            "-h" | "--help" => {
                println!(
                    "crack [--start intro1|intro2|menu|game|demo|hiscore|coconut] [--stage A..O] [--level 1..32] [--pic 1..8] [--seed N] [--cheat] [--mute] [--resethi]\n\
                     Intros: click (intro 1 also Esc/Space/Enter) skips.\n\
                     Menu: pointer + click, Up/Down + Enter, Space/H hall of fame, C or click on the title coconut game, click bottom right = name entry test, right/left button on STAGE = next/previous stage, Esc quit;\n\
                     idle for 96 s: demo and hall of fame in turns (a click, Enter or Esc ends the demo).\n\
                     Hall of fame: mouse/wheel/arrows/PgUp/PgDn/Home/End scroll, H hidden credits, Esc close.\n\
                     Coconut game: mouse or Left/Right walk, button/Space/Up jump, P pause, Esc leave.\n\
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
    let flow = Flow::new(opt, start, load_hiscore());
    let audio = audio::Audio::new(flow.assets(), flow.music_tracks(), mute);
    let mut app = App { flow, audio, window: None, context: None, surface: None, next: Instant::now(), cursor_shown: None };
    let el = EventLoop::new().expect("event loop");
    el.run_app(&mut app).expect("run");
}
