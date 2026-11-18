//! Crack - game core: all game logic and the software renderer, free of platform code.
//! A port of `tools/game_anim_template.html` (the HTML reference port of the 1986 Amiga game).
pub mod assets;
pub mod game;

pub use game::{Game, Key, Options, Phase, Snd, SoundEvent, H, W};
