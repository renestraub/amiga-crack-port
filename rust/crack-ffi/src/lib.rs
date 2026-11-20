//! C interface around `crack_core::flow::Flow`, for the iOS front end (Swift calls these through `include/crack.h`).
//! Same calls as the desktop front end (`crack-app/src/main.rs`): viewport, input, `step` at 50 Hz, `frame` + `layout`
//! to draw, hall of fame load/save. Sound and music follow later (still dropped in `crack_step`).
//!
//! Rules for the caller: one `CrackFlow` per `crack_new`, freed with `crack_free`; all calls on one thread; the pixel
//! pointer of `crack_frame` is valid until the next call on the same flow; strings from `crack_take_saved` are freed
//! with `crack_string_free`. Keep `include/crack.h` in step with this file (checked by `tests/c_smoke.c`).
use crack_core::flow::{Flow, FlowKey, PointerButton, Start};
use crack_core::Options;
use std::ffi::{c_char, CStr, CString};

/// Opaque handle (C: `CrackFlow *`).
pub struct CrackFlow {
    flow: Flow,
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

// pointer buttons (crack.h: CRACK_BUTTON_*); a touch is LEFT
pub const CRACK_BUTTON_LEFT: u32 = 0;
pub const CRACK_BUTTON_MIDDLE: u32 = 1;
pub const CRACK_BUTTON_RIGHT: u32 = 2;

fn flow<'a>(f: *mut CrackFlow) -> Option<&'a mut Flow> {
    // SAFETY: the caller passes a handle from crack_new that was not freed (or NULL)
    unsafe { f.as_mut() }.map(|c| &mut c.flow)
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
    Box::into_raw(Box::new(CrackFlow { flow: Flow::new(opt, start, stored) }))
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
    if let Some(fl) = flow(f) {
        fl.step();
        // no audio in the iOS front end yet: drop the requests so they do not pile up
        fl.take_sounds();
        fl.take_music();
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
