//! The C interface driven the way the Swift front end will drive it (raw handle, viewport units, key codes).
use crack_ffi::*;
use std::ffi::{CStr, CString};

fn steps(f: *mut CrackFlow, n: u32) {
    for _ in 0..n {
        crack_step(f);
    }
}

fn tap_key(f: *mut CrackFlow, code: u32) {
    crack_key(f, code, true, false);
    crack_key(f, code, false, false);
}

#[test]
fn intro_frame_and_layout() {
    let f = crack_new(1, CRACK_START_INTRO1, std::ptr::null());
    crack_set_viewport(f, 844.0, 390.0); // iPhone landscape, points
    steps(f, 10);
    let fr = crack_frame(f);
    assert_eq!((fr.w, fr.h, fr.xdiv), (712, 284, 2));
    assert!(!fr.pixels.is_null());
    let px = unsafe { std::slice::from_raw_parts(fr.pixels, (fr.w * fr.h) as usize) };
    assert!(px.iter().all(|&p| p <= 0x00ff_ffff));
    let l = crack_layout(f);
    assert!(l.scale > 0.0 && l.x >= 0.0 && l.y >= 0.0);
    assert!(l.x + 356.0 * l.scale <= 844.0 + 1e-9 && l.y + 284.0 * l.scale <= 390.0 + 1e-9); // fits the viewport
    crack_free(f);
}

#[test]
fn tap_starts_a_game_from_the_menu() {
    let f = crack_new(1, CRACK_START_MENU, std::ptr::null());
    crack_set_viewport(f, 844.0, 390.0);
    crack_step(f);
    let l = crack_layout(f);
    let (x, y) = (l.x + 100.5 * l.scale, l.y + 58.5 * l.scale); // ONE PLAYER
    crack_pointer(f, x, y);
    crack_step(f);
    crack_button(f, CRACK_BUTTON_LEFT, true);
    crack_button(f, CRACK_BUTTON_LEFT, false);
    for _ in 0..200 {
        crack_step(f);
        if (crack_frame(f).w, crack_frame(f).h) == (320, 200) {
            crack_free(f);
            return;
        }
    }
    panic!("game screen not reached");
}

#[test]
fn hall_of_fame_round_trip_as_json() {
    let low: Vec<(String, i64)> = (0..100).map(|_| ("ZERO    ".to_string(), 0)).collect();
    let json = CString::new(serde_json::to_string(&low).unwrap()).unwrap();
    let f = crack_new(1, CRACK_START_GAME, json.as_ptr());
    steps(f, 20);
    tap_key(f, CRACK_KEY_ESCAPE); // game over with score 0: still makes this all-zero list
    steps(f, 400); // loading + Herby walks in
    for c in "RENE".chars() {
        tap_key(f, c as u32);
        crack_step(f);
    }
    tap_key(f, CRACK_KEY_ENTER);
    crack_step(f);
    let s = crack_take_saved(f);
    assert!(!s.is_null());
    let saved = unsafe { CStr::from_ptr(s) }.to_str().unwrap().to_string();
    crack_string_free(s);
    assert!(crack_take_saved(f).is_null()); // taken once
    crack_free(f);
    let list: Vec<(String, i64)> = serde_json::from_str(&saved).unwrap();
    assert_eq!(list[0].0, "RENE....");
    // the stored list goes back into the next start
    let back = CString::new(saved).unwrap();
    let g = crack_new(2, CRACK_START_HISCORE, back.as_ptr());
    steps(g, 10);
    crack_free(g);
}

#[test]
fn bad_input_is_harmless() {
    let junk = CString::new("not json").unwrap();
    let f = crack_new(1, 99, junk.as_ptr()); // unknown start -> intro 1, bad list -> original list
    crack_key(f, 0, true, false); // unknown key code
    crack_key(f, 0xD800, true, false); // not a character
    crack_button(f, 77, true);
    crack_step(f);
    crack_free(f);
    crack_free(std::ptr::null_mut());
    crack_step(std::ptr::null_mut());
    assert!(crack_frame(std::ptr::null_mut()).pixels.is_null());
}

#[test]
fn demo_makes_sound_through_the_mixer() {
    let f = crack_new(7, CRACK_START_DEMO, std::ptr::null());
    assert_eq!(crack_screen(f), CRACK_SCREEN_DEMO);
    let a = crack_audio_new(f, 48000.0);
    let (mut l, mut r) = (vec![0f32; 960], vec![0f32; 960]); // one 50 Hz frame at 48 kHz
    let mut loud = 0;
    for _ in 0..500 {
        crack_step(f);
        crack_audio_render(a, l.as_mut_ptr(), r.as_mut_ptr(), 960);
        assert!(l.iter().chain(r.iter()).all(|v| (-1.0..=1.0).contains(v)));
        loud += l.iter().chain(r.iter()).filter(|v| v.abs() > 0.01).count();
    }
    assert!(loud > 1000, "demo should be audible (wall/paddle/brick sounds), got {loud} samples");
    crack_audio_free(a);
    crack_free(f);
}

/// Pause as the iOS auto-pause uses it: Space sets it (also while the level still fades in: it sticks), the picture
/// The menu's test area (bottom right) opens the new-high-score entry: crack_name_entry tells a touch front end to
/// show its keyboard until the name is finished.
#[test]
fn menu_test_area_name_entry() {
    let f = crack_new(1, CRACK_START_MENU, std::ptr::null());
    crack_set_viewport(f, 844.0, 390.0);
    crack_step(f);
    assert!(!crack_name_entry(f) && !crack_esc_enabled(f)); // menu: no close button
    let l = crack_layout(f);
    crack_pointer(f, l.x + 300.0 * l.scale, l.y + 240.0 * l.scale);
    crack_button(f, CRACK_BUTTON_LEFT, true);
    crack_button(f, CRACK_BUTTON_LEFT, false);
    let mut n = 0;
    while !crack_name_entry(f) && n < 800 {
        crack_step(f);
        n += 1;
    }
    assert!(crack_name_entry(f) && crack_screen(f) == CRACK_SCREEN_HISCORE); // only after Herby walked in
    assert!(!crack_esc_enabled(f)); // Esc does nothing during the name entry
    for c in "ABC".chars() {
        tap_key(f, c as u32);
    }
    tap_key(f, CRACK_KEY_ENTER);
    crack_step(f);
    assert!(!crack_name_entry(f));
    let mut n = 0;
    while !crack_esc_enabled(f) && n < 800 {
        crack_step(f); // Herby jumps away, then the list
        n += 1;
    }
    assert!(crack_esc_enabled(f));
    tap_key(f, CRACK_KEY_ESCAPE);
    steps(f, 200);
    assert_eq!(crack_screen(f), CRACK_SCREEN_MENU);
    crack_free(f);
}

/// stays frozen, a tap resumes. The demo is never paused.
#[test]
fn pause_sticks_and_a_tap_resumes() {
    let f = crack_new(1, CRACK_START_GAME, std::ptr::null());
    crack_set_viewport(f, 844.0, 390.0);
    crack_step(f);
    assert!(!crack_paused(f));
    tap_key(f, 0x20); // first frames: before the ball waits
    assert!(crack_paused(f));
    steps(f, 600); // far beyond the fade-in and the automatic launch
    assert!(crack_paused(f) && crack_screen(f) == CRACK_SCREEN_GAME);
    crack_button(f, CRACK_BUTTON_LEFT, true);
    crack_button(f, CRACK_BUTTON_LEFT, false);
    assert!(!crack_paused(f));
    crack_free(f);

    let d = crack_new(1, CRACK_START_DEMO, std::ptr::null());
    steps(d, 100);
    tap_key(d, 0x20);
    assert!(!crack_paused(d));
    crack_free(d);
}
