//! The whole screen flow (`crack_core::flow::Flow`) driven headless, like a front end would.
use crack_core::flow::{Flow, FlowKey, PointerButton, ScreenKind, Start};
use crack_core::intro2::Music;
use crack_core::Options;

fn run_until(f: &mut Flow, want: ScreenKind, max: u32) -> u32 {
    for n in 0..max {
        if f.screen() == want {
            return n;
        }
        f.step();
    }
    panic!("screen {want:?} not reached, still {:?}", f.screen());
}

fn steps(f: &mut Flow, n: u32) {
    for _ in 0..n {
        f.step();
    }
}

/// Viewport position of a lores screen pixel.
fn at(f: &Flow, x: f64, y: f64) -> (f64, f64) {
    let (s, ox, oy) = f.layout();
    (ox + x * s, oy + y * s)
}

fn key(f: &mut Flow, k: FlowKey) {
    f.key(k, true, false);
    f.key(k, false, false);
}

fn click(f: &mut Flow, b: PointerButton) {
    f.button(b, true);
    f.button(b, false);
}

#[test]
fn intros_to_menu_with_music() {
    let mut f = Flow::new(Options::default(), Start::Intro1, None);
    f.set_viewport(960.0, 600.0);
    assert_eq!(f.screen(), ScreenKind::Intro1);
    let fr = f.frame();
    assert_eq!((fr.w, fr.h, fr.xdiv), (712, 284, 2));
    steps(&mut f, 50); // fade-in 30, then the animation
    key(&mut f, FlowKey::Space); // like a click: the animation ends (PRESENTS 10 + delay 25 + wait 50 + fade-out 16)
    steps(&mut f, 45);
    assert_eq!(f.screen(), ScreenKind::Intro1);
    click(&mut f, PointerButton::Left); // in the wait: fade-out
    steps(&mut f, 10);
    assert_eq!(f.screen(), ScreenKind::Intro1, "still fading out");
    assert!(run_until(&mut f, ScreenKind::Loading, 100) < 10);
    assert_eq!(run_until(&mut f, ScreenKind::Intro2, 100), crack_core::flow::LOAD_FRAMES); // black loading pause
    steps(&mut f, 600); // boot 40 + reveal 52, music A starts at counter 466
    let music = f.take_music();
    assert!(music.contains(&Music::Play { song: 0, at: 0.0 }), "{music:?}");
    click(&mut f, PointerButton::Left); // fade-out
    run_until(&mut f, ScreenKind::Menu, 200);
    let music = f.take_music();
    assert!(music.ends_with(&[Music::Stop, Music::Play { song: 1, at: 0.0 }]), "intro 2 stops, the menu plays song B: {music:?}");
    let fr = f.frame();
    assert_eq!((fr.w, fr.h, fr.xdiv), (320, 256, 1));
    assert!(f.cursor_visible());
}

#[test]
fn menu_h_hall_of_fame_and_back() {
    let mut f = Flow::new(Options::default(), Start::Menu, None);
    assert_eq!(f.take_music(), [Music::Play { song: 1, at: 0.0 }]); // the menu's music
    key(&mut f, FlowKey::Char('h'));
    run_until(&mut f, ScreenKind::Hiscore, 200); // wipe 64 + loading 40
    assert_eq!(f.take_music(), [Music::Stop, Music::Play { song: 1, at: 0.0 }]); // menu off at once, hall of fame on
    assert!(!f.cursor_visible());
    key(&mut f, FlowKey::Char('h')); // inside the hall of fame: hidden credits, stays
    steps(&mut f, 5);
    assert_eq!(f.screen(), ScreenKind::Hiscore);
    key(&mut f, FlowKey::Escape);
    run_until(&mut f, ScreenKind::Loading, 100); // FadeSound first: the hall of fame stays 64 frames
    let music = f.take_music();
    let vols: Vec<f32> = music.iter().filter_map(|m| if let Music::Volume(v) = m { Some(*v) } else { None }).collect();
    assert_eq!(vols.len(), 64);
    assert_eq!((vols[0], vols[63]), (126.0 / 128.0, 0.0)); // $7E down to 0 in steps of 2
    assert_eq!(music.last(), Some(&Music::Stop));
    run_until(&mut f, ScreenKind::Menu, 100);
    key(&mut f, FlowKey::Escape); // Esc in the menu ends the program
    assert!(f.quit_requested());
}

#[test]
fn one_player_game_esc_no_entry_back_to_menu() {
    let mut f = Flow::new(Options::default(), Start::Menu, None);
    f.set_viewport(1280.0, 800.0);
    f.step();
    let (x, y) = at(&f, 100.5, 58.5); // ONE PLAYER
    f.pointer(x, y);
    f.step();
    click(&mut f, PointerButton::Left);
    run_until(&mut f, ScreenKind::Game, 200);
    let fr = f.frame();
    assert_eq!((fr.w, fr.h), (320, 200));
    steps(&mut f, 20);
    key(&mut f, FlowKey::Escape); // game over by Esc, score 0: does not make the list -> menu, no hall of fame
    for _ in 0..300 {
        f.step();
        assert_ne!(f.screen(), ScreenKind::Hiscore);
        if f.screen() == ScreenKind::Menu {
            return;
        }
    }
    panic!("menu not reached");
}

#[test]
fn new_high_score_is_saved() {
    // a stored list with only zero scores: any score makes it
    let low: Vec<(String, i64)> = (0..100).map(|_| ("ZERO    ".to_string(), 0)).collect();
    let mut f = Flow::new(Options::default(), Start::Game, Some(low));
    steps(&mut f, 20);
    key(&mut f, FlowKey::Escape);
    run_until(&mut f, ScreenKind::Hiscore, 300);
    steps(&mut f, 260); // Herby walks in
    for c in "RENE".chars() {
        key(&mut f, FlowKey::Char(c));
        f.step();
    }
    key(&mut f, FlowKey::Enter);
    f.step();
    let saved = f.take_saved().expect("list to store");
    assert_eq!(saved[0].0, "RENE....");
}

#[test]
fn idle_menu_demo_and_hall_of_fame_in_turns() {
    let mut f = Flow::new(Options::default(), Start::Menu, None);
    run_until(&mut f, ScreenKind::Demo, 5000); // 96 s idle -> demo first
    assert_eq!(f.hi_level(), 1);
    steps(&mut f, 100);
    click(&mut f, PointerButton::Right); // any button ends the demo
    run_until(&mut f, ScreenKind::Menu, 200);
    run_until(&mut f, ScreenKind::Hiscore, 5000); // next idle: hall of fame (attract)
    run_until(&mut f, ScreenKind::Menu, 900); // closed after 15 s
    run_until(&mut f, ScreenKind::Demo, 5000); // and the demo again
}

#[test]
fn menu_test_area_opens_the_name_entry() {
    let mut f = Flow::new(Options::default(), Start::Menu, None);
    f.set_viewport(960.0, 600.0);
    steps(&mut f, 5);
    let (x, y) = at(&f, 300.0, 240.0);
    f.pointer(x, y);
    click(&mut f, PointerButton::Left);
    run_until(&mut f, ScreenKind::Hiscore, 300);
    steps(&mut f, 260); // Herby walks in
    for c in "TEST".chars() {
        key(&mut f, FlowKey::Char(c));
        f.step();
    }
    key(&mut f, FlowKey::Enter);
    f.step();
    let saved = f.take_saved().expect("list to store");
    assert_eq!(saved.iter().filter(|e| e.0 == "TEST....").count(), 1, "name entered at rank 99 or above");
}

#[test]
fn hall_of_fame_drag_only_on_the_list() {
    let mut f = Flow::new(Options::default(), Start::Hiscore, None);
    f.set_viewport(844.0, 390.0);
    f.step();
    let s = f.layout().0;
    let drag = |f: &mut Flow, x: f64, y: f64| {
        let (px, py) = at(f, x, y);
        f.drag_begin(px, py);
        f.drag(-30.0 * s); // finger up 30 lores px
    };
    drag(&mut f, 60.0, 100.0); // left part of the picture (Herby): no scrolling
    assert_eq!(f.hiscore_list_pos(), Some(0));
    drag(&mut f, 135.0, 100.0); // left of the list, within the margin
    assert_eq!(f.hiscore_list_pos(), Some(10));
    drag(&mut f, 200.0, 185.0); // below the list (ends at 173), within the margin
    assert_eq!(f.hiscore_list_pos(), Some(20));
    drag(&mut f, 350.0, 100.0); // right of the picture (black margin): still the list
    assert_eq!(f.hiscore_list_pos(), Some(30));
    drag(&mut f, 120.0, 100.0); // too far left
    assert_eq!(f.hiscore_list_pos(), Some(30));
}

#[test]
fn coconut_game_from_the_menu() {
    let mut f = Flow::new(Options::default(), Start::Menu, None);
    key(&mut f, FlowKey::Char('c'));
    run_until(&mut f, ScreenKind::Coconut, 200);
    f.set_viewport(960.0, 600.0);
    let fr = f.frame();
    assert_eq!((fr.w, fr.h, fr.xdiv), (320, 256, 1));
    key(&mut f, FlowKey::Char('p'));
    assert!(f.game_paused());
    click(&mut f, PointerButton::Left); // ends the pause
    assert!(!f.game_paused());
    key(&mut f, FlowKey::Escape);
    run_until(&mut f, ScreenKind::Menu, 100);
    // played to the end (1583 frames + 40): back to the menu
    key(&mut f, FlowKey::Char('c'));
    run_until(&mut f, ScreenKind::Coconut, 200);
    run_until(&mut f, ScreenKind::Loading, 1700);
    run_until(&mut f, ScreenKind::Menu, 100);
}

/// Every 3rd level change plays the coconut game, the game continues with the next level and the same score and lives.
#[test]
fn coconut_game_between_levels() {
    let mut f = Flow::new(Options { cheat: true, ..Default::default() }, Start::Game, None);
    for change in 1..=3 {
        steps(&mut f, 400); // ball in play (automatic launch) or still waiting: both are Phase::Play
        key(&mut f, FlowKey::Char('x')); // cheat: next level
        if change < 3 {
            steps(&mut f, 400);
            assert_eq!(f.screen(), ScreenKind::Game, "change {change}");
        }
    }
    run_until(&mut f, ScreenKind::Coconut, 400);
    f.take_sounds();
    key(&mut f, FlowKey::Escape); // left: 0 coconuts, straight to the next level
    f.step();
    assert_eq!(f.screen(), ScreenKind::Game);
    steps(&mut f, 400);
    assert_eq!(f.screen(), ScreenKind::Game);
}

/// Test access: a click / tap on the menu's title bar starts the coconut game, below it nothing changes.
#[test]
fn coconut_game_from_the_title_bar() {
    for (y, want) in [(15.0, ScreenKind::Coconut), (58.5, ScreenKind::Game)] {
        let mut f = Flow::new(Options::default(), Start::Menu, None);
        f.set_viewport(874.0, 402.0);
        f.step();
        let (x, y) = at(&f, 160.0, y);
        f.pointer(x, y);
        click(&mut f, PointerButton::Left);
        run_until(&mut f, want, 200);
    }
}
