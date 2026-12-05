//! Crack - game core: all game logic and the software renderer, free of platform code.
//! A port of the HTML reference port (`port/web/game/game_demo.html`, `port/web/intro1/index.html`,
//! `port/web/intro2/index.html`, `port/web/menu/index.html`, `port/web/hiscore/index.html`) of the 1986 Amiga game.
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
pub mod music;
mod topaz;

pub use game::{Game, GameEnd, Key, Options, Phase, Snd, SoundEvent, H, W};
