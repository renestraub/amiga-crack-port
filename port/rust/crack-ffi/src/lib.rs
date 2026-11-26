//! C interface around `crack_core::flow::Flow`, for the iOS front end (Swift calls these through `include/crack.h`).
//! Same calls as the desktop front end (`crack-app/src/main.rs`): viewport, input, `step` at 50 Hz, `frame` + `layout`
//! to draw, hall of fame load/save, and sound: `crack_audio_new` gives a mixer handle that the platform's audio
//! thread pulls samples from (`crack_audio_render`); `crack_step` feeds it the game's sound and music requests.
//!
//! Rules for the caller: one `CrackFlow` per `crack_new`, freed with `crack_free`; all calls on one thread; the pixel
//! pointer of `crack_frame` is valid until the next call on the same flow; strings from `crack_take_saved` are freed
//! with `crack_string_free`. Exception to the one-thread rule: `crack_audio_render` runs on the audio thread (the
//! mixer is behind a mutex); free the audio handle only after the audio output has stopped. Keep `include/crack.h` in step with this file (checked by `tests/c_smoke.c`).
// Called from C/Swift, where `unsafe fn` means nothing; every function checks for NULL and documents its contract.
#![allow(clippy::not_unsafe_ptr_arg_deref)]

use crack_core::flow::{Flow, FlowKey, PointerButton, ScreenKind, Start};
use crack_core::mixer::{decode_mp3, Mixer};
use crack_core::Options;
use std::ffi::{c_char, CStr, CString};
use std::sync::{Arc, Mutex};

/// Opaque handle (C: `CrackFlow *`).
pub struct CrackFlow {
    flow: Flow,
    audio: Option<Arc<Mutex<Mixer>>>,
}

/// Opaque audio handle (C: `CrackAudio *`): the mixer, shared between the flow and the audio thread.
pub struct CrackAudio {
    mixer: Arc<Mutex<Mixer>>,
}

/// The current picture: `w` x `h` pixels, 0x00RRGGBB each, row by row; `xdiv` = pixels per lores pixel horizontally
/// (2 = hires: show it `w / xdiv` lores pixels wide).
#[repr(C)]
pub struct CrackFrame {
    pub pixels: *const u32,
    pub w: u32,
    pub h: u32,
    pub xdiv: u32,
}

/// Where a lores pixel lands in the viewport: size `scale`, picture origin (`x`, `y`), in viewport units.
#[repr(C)]
pub struct CrackLayout {
    pub scale: f64,
    pub x: f64,
    pub y: f64,
}

// first screen (crack.h: CRACK_START_*)
pub const CRACK_START_INTRO1: u32 = 0;
pub const CRACK_START_INTRO2: u32 = 1;
pub const CRACK_START_MENU: u32 = 2;
pub const CRACK_START_GAME: u32 = 3;
pub const CRACK_START_DEMO: u32 = 4;
pub const CRACK_START_HISCORE: u32 = 5;
pub const CRACK_START_COCONUT: u32 = 6;

// named keys (crack.h: CRACK_KEY_*); any code >= 0x20 is a Unicode character as typed (0x20 = Space)
pub const CRACK_KEY_ESCAPE: u32 = 1;
pub const CRACK_KEY_ENTER: u32 = 2;
pub const CRACK_KEY_BACKSPACE: u32 = 3;
pub const CRACK_KEY_UP: u32 = 4;
pub const CRACK_KEY_DOWN: u32 = 5;
pub const CRACK_KEY_PAGE_UP: u32 = 6;
pub const CRACK_KEY_PAGE_DOWN: u32 = 7;
pub const CRACK_KEY_HOME: u32 = 8;
pub const CRACK_KEY_END: u32 = 9;
pub const CRACK_KEY_LEFT: u32 = 10;
pub const CRACK_KEY_RIGHT: u32 = 11;

// current screen (crack.h: CRACK_SCREEN_*)
pub const CRACK_SCREEN_INTRO1: u32 = 0;
pub const CRACK_SCREEN_INTRO2: u32 = 1;
pub const CRACK_SCREEN_MENU: u32 = 2;
pub const CRACK_SCREEN_GAME: u32 = 3;
pub const CRACK_SCREEN_DEMO: u32 = 4;
pub const CRACK_SCREEN_HISCORE: u32 = 5;
pub const CRACK_SCREEN_LOADING: u32 = 6;
pub const CRACK_SCREEN_COCONUT: u32 = 7;

// pointer buttons (crack.h: CRACK_BUTTON_*); a touch is LEFT
pub const CRACK_BUTTON_LEFT: u32 = 0;
pub const CRACK_BUTTON_MIDDLE: u32 = 1;
pub const CRACK_BUTTON_RIGHT: u32 = 2;

fn handle<'a>(f: *mut CrackFlow) -> Option<&'a mut CrackFlow> {
    // SAFETY: the caller passes a handle from crack_new that was not freed (or NULL)
    unsafe { f.as_mut() }
}

fn flow<'a>(f: *mut CrackFlow) -> Option<&'a mut Flow> {
    handle(f).map(|c| &mut c.flow)
}

fn key_of(code: u32) -> Option<FlowKey> {
    Some(match code {
        CRACK_KEY_ESCAPE => FlowKey::Escape,
        CRACK_KEY_ENTER => FlowKey::Enter,
        CRACK_KEY_BACKSPACE => FlowKey::Backspace,
        CRACK_KEY_UP => FlowKey::Up,
        CRACK_KEY_DOWN => FlowKey::Down,
        CRACK_KEY_PAGE_UP => FlowKey::PageUp,
        CRACK_KEY_PAGE_DOWN => FlowKey::PageDown,
        CRACK_KEY_HOME => FlowKey::Home,
        CRACK_KEY_END => FlowKey::End,
        CRACK_KEY_LEFT => FlowKey::Left,
        CRACK_KEY_RIGHT => FlowKey::Right,
        0x20 => FlowKey::Space,
        c if c > 0x20 => FlowKey::Char(char::from_u32(c)?),
        _ => return None,
    })
}

/// New flow. `start`: CRACK_START_*; `hiscore_json`: the stored hall of fame (what `crack_take_saved` returned
/// earlier) or NULL for the original list. An unreadable list also gives the original list.
#[no_mangle]
pub extern "C" fn crack_new(seed: u32, start: u32, hiscore_json: *const c_char) -> *mut CrackFlow {
    let start = match start {
        CRACK_START_INTRO2 => Start::Intro2,
        CRACK_START_MENU => Start::Menu,
        CRACK_START_GAME => Start::Game,
        CRACK_START_DEMO => Start::Demo,
        CRACK_START_HISCORE => Start::Hiscore,
        CRACK_START_COCONUT => Start::Coconut,
        _ => Start::Intro1,
    };
    let stored = if hiscore_json.is_null() {
        None
    } else {
        // SAFETY: the caller passes a NUL-terminated string
        let s = unsafe { CStr::from_ptr(hiscore_json) };
        serde_json::from_slice::<Vec<(String, i64)>>(s.to_bytes()).ok().filter(|v| v.len() == 100)
    };
    let opt = Options { seed, ..Options::default() };
    Box::into_raw(Box::new(CrackFlow { flow: Flow::new(opt, start, stored), audio: None }))
}

#[no_mangle]
pub extern "C" fn crack_free(f: *mut CrackFlow) {
    if !f.is_null() {
        // SAFETY: from crack_new, freed once
        drop(unsafe { Box::from_raw(f) });
    }
}

/// One 50 Hz frame.
#[no_mangle]
pub extern "C" fn crack_step(f: *mut CrackFlow) {
    if let Some(h) = handle(f) {
        h.flow.step();
        let (sounds, music) = (h.flow.take_sounds(), h.flow.take_music()); // taken also without audio: no pile-up
        if let Some(a) = &h.audio {
            if let Ok(mut m) = a.lock() {
                for e in &sounds {
                    m.play(e);
                }
                for e in &music {
                    m.music(e);
                }
            }
        }
    }
}

/// Render the current screen; the pixels stay valid until the next call on this flow.
#[no_mangle]
pub extern "C" fn crack_frame(f: *mut CrackFlow) -> CrackFrame {
    match flow(f) {
        Some(fl) => {
            let fr = fl.frame();
            CrackFrame { pixels: fr.pixels.as_ptr(), w: fr.w as u32, h: fr.h as u32, xdiv: fr.xdiv as u32 }
        }
        None => CrackFrame { pixels: std::ptr::null(), w: 0, h: 0, xdiv: 1 },
    }
}

/// Size of the area the picture is shown in (points on iOS); pointer coordinates use the same units.
#[no_mangle]
pub extern "C" fn crack_set_viewport(f: *mut CrackFlow, w: f64, h: f64) {
    if let Some(fl) = flow(f) {
        fl.set_viewport(w, h);
    }
}

#[no_mangle]
pub extern "C" fn crack_layout(f: *mut CrackFlow) -> CrackLayout {
    match flow(f) {
        Some(fl) => {
            let (scale, x, y) = fl.layout();
            CrackLayout { scale, x, y }
        }
        None => CrackLayout { scale: 1.0, x: 0.0, y: 0.0 },
    }
}

#[no_mangle]
pub extern "C" fn crack_pointer(f: *mut CrackFlow, x: f64, y: f64) {
    if let Some(fl) = flow(f) {
        fl.pointer(x, y);
    }
}

/// Relative horizontal movement in viewport units: in the game the paddle moves by this much (touch control);
/// other screens ignore it.
#[no_mangle]
pub extern "C" fn crack_pointer_move(f: *mut CrackFlow, dx: f64) {
    if let Some(fl) = flow(f) {
        fl.pointer_move(dx);
    }
}

/// `button`: CRACK_BUTTON_*.
#[no_mangle]
pub extern "C" fn crack_button(f: *mut CrackFlow, button: u32, down: bool) {
    let b = match button {
        CRACK_BUTTON_MIDDLE => PointerButton::Middle,
        CRACK_BUTTON_RIGHT => PointerButton::Right,
        _ => PointerButton::Left,
    };
    if let Some(fl) = flow(f) {
        fl.button(b, down);
    }
}

/// `code`: CRACK_KEY_* or a Unicode character (>= 0x20); unknown codes are ignored.
#[no_mangle]
pub extern "C" fn crack_key(f: *mut CrackFlow, code: u32, down: bool, repeat: bool) {
    if let (Some(fl), Some(k)) = (flow(f), key_of(code)) {
        fl.key(k, down, repeat);
    }
}

/// Mouse wheel / scroll, browser convention: positive = down, about 100 per notch (hall of fame).
#[no_mangle]
pub extern "C" fn crack_wheel(f: *mut CrackFlow, dy: f64) {
    if let Some(fl) = flow(f) {
        fl.wheel(dy);
    }
}

/// The screen shown now (CRACK_SCREEN_*), e.g. to show on-screen buttons only where they apply.
#[no_mangle]
pub extern "C" fn crack_screen(f: *mut CrackFlow) -> u32 {
    match flow(f).map(|fl| fl.screen()) {
        Some(ScreenKind::Intro1) | None => CRACK_SCREEN_INTRO1,
        Some(ScreenKind::Intro2) => CRACK_SCREEN_INTRO2,
        Some(ScreenKind::Menu) => CRACK_SCREEN_MENU,
        Some(ScreenKind::Game) => CRACK_SCREEN_GAME,
        Some(ScreenKind::Demo) => CRACK_SCREEN_DEMO,
        Some(ScreenKind::Hiscore) => CRACK_SCREEN_HISCORE,
        Some(ScreenKind::Loading) => CRACK_SCREEN_LOADING,
        Some(ScreenKind::Coconut) => CRACK_SCREEN_COCONUT,
    }
}

/// Set the menu's stage letter ('A'..'O'); only has an effect while the menu is shown (the stage picker of a touch UI).
#[no_mangle]
pub extern "C" fn crack_set_stage(f: *mut CrackFlow, letter: u32) {
    if let (Some(fl), Some(c)) = (flow(f), char::from_u32(letter)) {
        fl.set_menu_stage(c);
    }
}

/// Read-only: the game or the coconut game is paused (for the pause button's play / pause symbol).
#[no_mangle]
pub extern "C" fn crack_paused(f: *mut CrackFlow) -> bool {
    flow(f).is_some_and(|fl| fl.game_paused())
}

/// Read-only: Esc has an effect now (game, coconut game; hall of fame only when Esc closes it) - for a close button.
#[no_mangle]
pub extern "C" fn crack_esc_enabled(f: *mut CrackFlow) -> bool {
    flow(f).is_some_and(|fl| fl.esc_enabled())
}

/// Read-only: new high score, Herby stands in front of the list and the name can be typed (for a soft keyboard).
#[no_mangle]
pub extern "C" fn crack_name_entry(f: *mut CrackFlow) -> bool {
    flow(f).is_some_and(|fl| fl.name_entry())
}

/// Touch start (viewport units): decides whether the following drags scroll the hall of fame (only when the touch
/// starts on the list, plus a margin).
#[no_mangle]
pub extern "C" fn crack_drag_begin(f: *mut CrackFlow, x: f64, y: f64) {
    if let Some(fl) = flow(f) {
        fl.drag_begin(x, y);
    }
}

/// Touch drag, vertical, in viewport units (positive = finger down): the hall of fame list follows the finger
/// (if the touch started on it, see `crack_drag_begin`).
#[no_mangle]
pub extern "C" fn crack_drag(f: *mut CrackFlow, dy: f64) {
    if let Some(fl) = flow(f) {
        fl.drag(dy);
    }
}

/// Show the system pointer (only the menu uses it; irrelevant for touch).
#[no_mangle]
pub extern "C" fn crack_cursor_visible(f: *mut CrackFlow) -> bool {
    flow(f).is_some_and(|fl| fl.cursor_visible())
}

/// Esc in the menu: the desktop app ends; iOS ignores it (apps do not quit themselves).
#[no_mangle]
pub extern "C" fn crack_quit_requested(f: *mut CrackFlow) -> bool {
    flow(f).is_some_and(|fl| fl.quit_requested())
}

/// The hall of fame to store after a name entry (JSON, pass it to the next `crack_new`), or NULL.
/// Free with `crack_string_free`.
#[no_mangle]
pub extern "C" fn crack_take_saved(f: *mut CrackFlow) -> *mut c_char {
    let Some(list) = flow(f).and_then(|fl| fl.take_saved()) else { return std::ptr::null_mut() };
    let json = serde_json::to_string(&list).unwrap_or_default();
    CString::new(json).map(CString::into_raw).unwrap_or(std::ptr::null_mut())
}

#[no_mangle]
pub extern "C" fn crack_string_free(s: *mut c_char) {
    if !s.is_null() {
        // SAFETY: from crack_take_saved, freed once
        drop(unsafe { CString::from_raw(s) });
    }
}

/// Sound for this flow: a mixer at the output's sample rate. The intro 2 songs are decoded in a background thread
/// (they play once ready). Call once, before starting the audio output; free with `crack_audio_free`.
#[no_mangle]
pub extern "C" fn crack_audio_new(f: *mut CrackFlow, sample_rate: f64) -> *mut CrackAudio {
    let Some(h) = handle(f) else { return std::ptr::null_mut() };
    let mixer = Arc::new(Mutex::new(Mixer::new(h.flow.assets(), sample_rate.max(1.0))));
    h.audio = Some(mixer.clone());
    let (m, songs) = (mixer.clone(), h.flow.music_tracks());
    std::thread::spawn(move || {
        for (i, bytes) in songs.into_iter().enumerate() {
            if let Some(s) = decode_mp3(bytes) {
                if let Ok(mut mx) = m.lock() {
                    mx.set_song(i, s);
                }
            }
        }
    });
    Box::into_raw(Box::new(CrackAudio { mixer }))
}

/// Audio thread: mix `frames` stereo frames into `left` and `right` (float, -1..1).
#[no_mangle]
pub extern "C" fn crack_audio_render(a: *const CrackAudio, left: *mut f32, right: *mut f32, frames: u32) {
    if left.is_null() || right.is_null() {
        return;
    }
    // SAFETY: the caller passes two buffers of `frames` floats
    let (l, r) = unsafe { (std::slice::from_raw_parts_mut(left, frames as usize), std::slice::from_raw_parts_mut(right, frames as usize)) };
    l.fill(0.0);
    r.fill(0.0);
    // SAFETY: handle from crack_audio_new, not freed
    let Some(a) = (unsafe { a.as_ref() }) else { return };
    if let Ok(mut m) = a.mixer.lock() {
        m.render(frames as usize, |k, lv, rv| {
            l[k] = lv.clamp(-1.0, 1.0);
            r[k] = rv.clamp(-1.0, 1.0);
        });
    }
}

/// Free the audio handle (after the audio output stopped). The flow keeps its mixer until `crack_free`.
#[no_mangle]
pub extern "C" fn crack_audio_free(a: *mut CrackAudio) {
    if !a.is_null() {
        // SAFETY: from crack_audio_new, freed once
        drop(unsafe { Box::from_raw(a) });
    }
}
