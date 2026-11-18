//! Crack - game core: all game logic and the software renderer, free of platform code.
//! A port of the HTML reference port (`tools/game_anim_template.html`, `tools/intro1_template.html`,
//! `tools/intro2_template.html`) of the 1986 Amiga game.
pub mod assets;
pub mod game;
pub mod intro1;
pub mod intro2;
mod topaz;

pub use game::{Game, Key, Options, Phase, Snd, SoundEvent, H, W};
