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
