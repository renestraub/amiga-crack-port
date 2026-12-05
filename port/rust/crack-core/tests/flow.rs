//! The parts of the screen flow that live in the core: how a game ends, menu results, hall of fame saving.
use crack_core::assets::{Assets, HiscoreAssets, MenuAssets};
use crack_core::hiscore::{HiKey, HiResult, Hiscore, Mode};
use crack_core::menu::{Choice, Menu, MenuKey};
use crack_core::{Game, GameEnd, Key, Options};
use std::sync::Arc;

fn run_until_end(g: &mut Game, keys: &[(u32, Key)]) -> GameEnd {
    for f in 0..5000 {
        for (kf, k) in keys {
            if *kf == f {
                g.key(*k);
            }
        }
        g.step();
        if let Some(r) = g.result() {
            return r;
        }
    }
    panic!("game did not end");
}

#[test]
fn game_end_results() {
    let a = Arc::new(Assets::load());
    // all lives lost (D = lose life): game over with HiStufe
    let mut g = Game::new(a.clone(), Options::default());
    let r = run_until_end(&mut g, &[(10, Key::LoseLife), (100, Key::LoseLife), (200, Key::LoseLife)]);
    assert!(matches!(r, GameEnd::Over { hi_level: Some(1), finished: false, .. }), "{r:?}");
    // Esc: game over without HiStufe
    let mut g = Game::new(a.clone(), Options::default());
    let r = run_until_end(&mut g, &[(10, Key::Quit)]);
    assert_eq!(r, GameEnd::Over { score: 0, finished: false, hi_level: None });
    // cheat mode: Esc goes back to the menu
    let mut g = Game::new(a, Options { cheat: true, ..Default::default() });
    assert_eq!(run_until_end(&mut g, &[(10, Key::Quit)]), GameEnd::Quit);
}

#[test]
fn menu_h_opens_hall_of_fame() {
    let mut m = Menu::new(Arc::new(MenuAssets::load()), Default::default());
    m.step();
    m.key(MenuKey::Hisc);
    let mut n = 0;
    while m.result().is_none() {
        m.step();
        n += 1;
    }
    assert_eq!(n, 64); // DelScrLine wipe
    let r = m.result().unwrap();
    assert_eq!((r.choice, r.idle), (Choice::Hisc, false));
}

#[test]
fn hiscore_name_entry_saves_and_cheat() {
    let a = Arc::new(HiscoreAssets::load());
    // too low: no entry (the flow does not open the hall of fame at all, like DoHiScore)
    let list = Hiscore::default_list(&a).to_vec();
    assert!(!crack_core::hiscore::qualifies(&list, 10) && !crack_core::hiscore::qualifies(&list, 0));
    assert!(crack_core::hiscore::qualifies(&list, 50000));
    let h = Hiscore::new(a.clone(), None, Mode::NewScore(10), 1);
    assert_eq!(h.result(), Some(HiResult::NoEntry));
    // 50000 makes the list: walk in, type AMIGA 88 (cheat), Enter, list, Esc
    let mut h = Hiscore::new(a, None, Mode::NewScore(50000), 1);
    while !h.entering_name() {
        h.step();
    }
    for c in "AMIGA 88".chars() {
        h.key(HiKey::Char(c));
        h.step();
    }
    h.key(HiKey::Enter);
    let saved = h.take_saved().expect("saved after Enter");
    assert!(h.cheat());
    let row = saved.iter().position(|e| e.1 == 5000).unwrap();
    assert_eq!(saved[row].0, " CRACK  ");
    assert_eq!(saved.len(), 100);
    for _ in 0..200 {
        h.step();
    }
    h.key(HiKey::Esc);
    assert_eq!(h.result(), Some(HiResult::Closed { timeout: false }));
}

#[test]
fn demo_mode_ends() {
    let a = Arc::new(Assets::load());
    let demo = Options { demo: true, level: 3, ..Default::default() };
    // by itself (power tower runs out, one ball): DemoEnd with the level reached
    let mut g = Game::new(a.clone(), demo.clone());
    assert_eq!(g.lives(), 0);
    let mut end = None;
    for _ in 0..20000 {
        g.pointer(10.0); // ignored in the demo
        g.step();
        if let Some(r) = g.result() {
            end = Some(r);
            break;
        }
    }
    assert!(matches!(end, Some(GameEnd::DemoEnd { hi_level: Some(l) }) if l >= 3), "{end:?}");
    // a click ends it at once (fade), without a level
    let mut g = Game::new(a, demo);
    for _ in 0..50 {
        g.step();
    }
    g.button(true);
    let r = run_until_end(&mut g, &[]);
    assert_eq!(r, GameEnd::DemoEnd { hi_level: None });
}

/// What the iOS touch mapping relies on (ios/Crack/GameView.swift): dragging = pointer moves without the button,
/// the waiting ball follows the paddle; a tap = button down + up before the next frame, it launches the ball.
/// A button held while moving would freeze the ball (game.s WaitBall) - the bug of the first touch mapping.
#[test]
fn waiting_ball_follows_pointer_and_tap_launches() {
    let mut g = Game::new(Arc::new(Assets::load()), Options::default());
    let mut f = 0;
    while !(g.probe().kept && g.probe().phase == crack_core::Phase::Play) {
        g.step();
        f += 1;
        assert!(f < 500, "level start not reached");
    }
    let mut xs = Vec::new();
    for gx in [80.0, 120.0, 160.0, 200.0] {
        g.pointer(gx);
        g.step();
        let p = g.probe();
        assert!(p.kept, "ball still waiting");
        xs.push(p.bx);
    }
    assert!(xs.windows(2).all(|w| w[1] > w[0]), "ball follows the paddle: {xs:?}");
    g.button(true);
    g.button(false);
    g.step();
    g.step();
    assert!(!g.probe().kept, "tap launched the ball");
}

/// Touch drag in the hall of fame (iOS): the list follows the finger, 3 lores pixels = 1 count; top and bottom clamp.
#[test]
fn hall_of_fame_list_follows_a_drag() {
    let a = Arc::new(HiscoreAssets::load());
    let mut h = Hiscore::new(a, None, Mode::Browse, 1);
    h.step();
    assert_eq!(h.list_pos(), 0);
    h.drag(30.0); // finger down at the top: nothing above
    assert_eq!(h.list_pos(), 0);
    h.drag(-30.0); // finger up 30 px: 10 counts = 30 rows further down the list
    assert_eq!(h.list_pos(), 10);
    for _ in 0..10 {
        h.drag(-1.0); // small moves add up
    }
    assert_eq!(h.list_pos(), 13);
    h.drag(-100000.0);
    assert_eq!(h.list_pos(), 510); // end of the list
}

/// Relative paddle control (iOS touch): the paddle moves by the finger's movement, reversed while `revers`, and
/// overshooting the edge has no dead zone on the way back.
#[test]
fn relative_paddle_movement() {
    let mut g = Game::new(Arc::new(Assets::load()), Options::default());
    while !(g.probe().kept && g.probe().phase == crack_core::Phase::Play) {
        g.step();
    }
    g.pointer_rel(0.0);
    g.step();
    let x0 = g.probe().mous_x;
    g.pointer_rel(20.0);
    g.step();
    let x1 = g.probe().mous_x;
    assert!(x1 > x0, "moved right: {x0} -> {x1}");
    g.pointer_rel(-1000.0); // far beyond the left edge
    g.step();
    let left = g.probe().mous_x;
    g.pointer_rel(10.0); // back right at once, no dead zone
    g.step();
    assert!(g.probe().mous_x > left, "moves right again right away");
}

/// Intro 1 clicks as in intro1.S: the animation jumps to PRESENTS, the final wait to the fade-out (to black); ignored in
/// between. Also for a tap (down + up between two frames).
#[test]
fn intro1_clicks_like_the_original() {
    use crack_core::assets::Intro1Assets;
    use crack_core::intro1::{Intro1, Phase, FB_W, H};
    let mut s = Intro1::new(Arc::new(Intro1Assets::load()));
    let tap = |s: &mut Intro1| {
        s.button(true);
        s.button(false);
        s.step();
    };
    tap(&mut s);
    assert_eq!(s.phase(), Phase::Fade, "fade-in: ignored");
    while s.phase() != Phase::Main {
        s.step();
    }
    for _ in 0..20 {
        s.step();
    }
    tap(&mut s);
    assert_eq!(s.phase(), Phase::Presents);
    tap(&mut s);
    assert_eq!(s.phase(), Phase::Presents, "PRESENTS: ignored");
    while s.phase() != Phase::Delay {
        s.step();
    }
    tap(&mut s);
    assert_eq!(s.phase(), Phase::Delay, "delay: ignored");
    while s.phase() != Phase::Wait {
        s.step();
    }
    s.step();
    assert_eq!(s.phase(), Phase::Wait, "the earlier taps are forgotten");
    tap(&mut s);
    assert_eq!(s.phase(), Phase::FadeOut);
    while !s.done() {
        tap(&mut s);
    }
    let mut fb = vec![1u32; FB_W * H];
    s.render(&mut fb);
    assert!(fb.iter().all(|&p| p == 0), "all black");
}

/// Coconut game buttons: hold = walk, a jump while walking goes in the facing direction, after it Herby walks on; a tap
/// between two frames counts and gives one jump only.
#[test]
fn coconut_jump_while_walking() {
    use crack_core::assets::CoconutAssets;
    use crack_core::coconut::{self, Coconut};
    for (k, first) in [(coconut::Key::Right, 23), (coconut::Key::Left, 20)] {
        let mut c = Coconut::new(Arc::new(CoconutAssets::load()), &Assets::load().font, 1);
        c.key(coconut::Key::Right, true); // away from the left border first
        for _ in 0..if first == 23 { 10 } else { 80 } {
            c.step();
        }
        c.key(coconut::Key::Right, false);
        c.key(k, true);
        for _ in 0..10 {
            c.step();
        }
        let x0 = c.probe().0;
        c.button(true);
        c.button(false);
        c.step();
        assert_eq!(c.probe().1, first, "jump image of the facing direction");
        let mut n = 0;
        while c.probe().1 >= 20 {
            c.step();
            n += 1;
            assert!(n < 60, "the jump ends");
        }
        let x1 = c.probe().0;
        assert!(if first == 23 { x1 > x0 } else { x1 < x0 }, "jumped in that direction: {x0} -> {x1}");
        for _ in 0..4 {
            c.step();
        }
        assert!(c.probe().1 < 20, "one tap, one jump");
        let x2 = c.probe().0;
        assert!(if first == 23 { x2 > x1 } else { x2 < x1 }, "walks on: {x1} -> {x2}");
    }
}

/// The bonus count after the coconut game: 125 points per coconut (x 10 displayed), then the next level, same picture.
#[test]
fn coconut_bonus_count() {
    let mut g = Game::new(Arc::new(Assets::load()), Options { cheat: true, coconut: true, lgame: 2, ..Default::default() });
    g.key(Key::NextLevel);
    while g.phase() != crack_core::Phase::Coconut {
        g.step();
    }
    let (s0, level) = (g.score(), g.level_no());
    for _ in 0..50 {
        g.step(); // waits
    }
    assert_eq!((g.phase(), g.score()), (crack_core::Phase::Coconut, s0));
    g.take_sounds();
    g.coconut_done(3);
    let mut snd = Vec::new();
    while g.phase() == crack_core::Phase::CcnBonus {
        g.step();
        snd.extend(g.take_sounds()); // every frame, as a front end does (the C core keeps up to 16 requests)
    }
    assert_eq!(g.score() - s0, 3 * 1250);
    assert_eq!((g.phase(), g.level_no()), (crack_core::Phase::Hell, level));
    assert!(snd.iter().any(|e| e.looped == Some(400)) && snd.last().unwrap().looped == Some(0));
}
