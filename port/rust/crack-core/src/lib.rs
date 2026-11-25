//! Crack - game core: all game logic and the software renderer, free of platform code.
//! A port of the HTML reference port (`port/templates/game_anim_template.html`, `port/templates/intro1_template.html`,
//! `port/templates/intro2_template.html`, `port/templates/menu_template.html`, `port/templates/hiscore_template.html`) of the 1986 Amiga game.
//! `flow` chains the screens like `web/index.html`; a front end only adds window, audio output, input and storage.
pub mod assets;
pub mod coconut;
pub mod flow;
pub mod game;
pub mod hiscore;
pub mod intro1;
pub mod intro2;
pub mod menu;
pub mod mixer;
mod topaz;

pub use game::{Game, GameEnd, Key, Options, Phase, Snd, SoundEvent, H, W};
