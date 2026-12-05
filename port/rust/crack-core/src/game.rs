//! The game screen: the C core (`port/core/cg_game.c`, the logic, and `cg_render.c`, the software renderer; compiled by
//! build.rs, the same logic the Amiga version runs) behind a Rust interface for the flow and the front ends. Names follow
//! the HTML reference port (`port/web/game/game_demo.html`) and the original `game.s`.
//! Until 2026-12-05 this file was the game in Rust; the C core is its function-by-function port and was checked against
//! it frame by frame (state, sounds and every pixel, about 246,000 frames; docs/C_CORE.md).
//! Screen: 320x200 (0x00RRGGBB from `render`).
use crate::assets::Assets;
use std::os::raw::{c_char, c_int};
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 200;

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Phase {
    Play,
    Explode,
    Slide,
    FlashAll,
    PDown,
    PreStore,
    LFade,
    Hell,
    GameOver,
    Fade,
    Black,
    /// The coconut game runs (the flow shows it and calls `coconut_done`).
    Coconut,
    /// "ADDING BONUS TO YOUR SCORE" after the coconut game.
    CcnBonus,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Snd {
    Brick,
    Wall,
    Paddle,
    Explosion,
    Fanfare,
    Shot,
    Score,
    Plopp,
}

/// Sound effect request, like `SoundOn*` of game.s: Paula channel 0..3 (0,3 left, 1,2 right), cut after `frames` 50 Hz frames (0 = play to the end).
#[derive(Clone, Copy, Debug)]
pub struct SoundEvent {
    pub snd: Snd,
    pub frames: u32,
    pub chan: usize,
    pub offset: usize, // start offset in sample bytes
    pub gain: f32,
    /// Paula period of a one-shot effect (the sample rate stands for period 180).
    pub period: u32,
    /// Looping sound with this Paula period (a further event on the channel changes it, Some(0) stops it).
    pub looped: Option<u32>,
}

#[derive(Clone, Copy, Debug)]
pub enum Key {
    Pause,
    LoseLife,
    Enlarge,
    Normal,
    Restart,
    Sound,
    Door,
    Size(u8),
    Cheat,
    NextLevel,
    PrevLevel,
    Quit,
    /// Debug: open the enemy hole now (HTML key K).
    Enemy,
}

#[derive(Clone, Debug)]
pub struct Options {
    pub stage: char,
    pub level: i32,
    pub pic: i32,
    pub seed: u32,
    pub cheat: bool,
    /// Saved hall of fame scores (score/10, 100 entries; HTML: localStorage 'crack.hiscore.v1'); None = default list.
    pub hiscore: Option<Vec<i64>>,
    /// Demo mode (game.s: Demo=1, Auto=1; HTML `?demo=1`): one ball, the paddle follows the ball, no extra lives,
    /// no bonus catching, no laser; a mouse button / Enter / Esc ends it.
    pub demo: bool,
    /// Coconut game on (menu): every 3rd level change plays it instead of changing the picture (`Phase::Coconut`).
    pub coconut: bool,
    /// Start value of LGameCnt (test, HTML `?lgame=2`: the next level change already plays it).
    pub lgame: i32,
}

impl Default for Options {
    fn default() -> Self {
        Options { stage: 'A', level: 1, pic: 1, seed: 0x1234_5678, cheat: false, hiscore: None, demo: false, coconut: false, lgame: 0 }
    }
}

/// Read-only state for test scripts (`Game::probe`).
#[doc(hidden)]
#[derive(Clone, Debug)]
pub struct Probe {
    pub bx: i32,
    pub by: i32,
    pub fall: bool,
    pub fh: i32,
    pub fv: i32,
    pub size: usize,
    pub revers: bool,
    pub auto: bool,
    pub kept: bool,
    pub catches: Vec<i32>,
    pub mous_x: i32,
    pub pad_x: i32,
    pub phase: Phase,
    pub lives: i32,
    pub laser: bool,
    pub hold: bool,
    pub door: bool,
    pub twoball: bool,
    pub twoschl: bool,
}

/// How a game ended (HTML: the flow messages `{game:'over', score, finished?, hiLevel?}` / `{game:'quit'}`).
#[derive(Clone, Copy, Debug, PartialEq, Eq)]
pub enum GameEnd {
    /// Cheat mode: back to the menu, no hall of fame.
    Quit,
    /// Game over (lives lost, Esc, or all 32 levels done): `score` in displayed units (score x 10),
    /// `hi_level` = level reached when the game ended by losing all lives (HiStufe).
    Over { score: i64, finished: bool, hi_level: Option<i32> },
    /// Demo over: by itself (ball lost: `hi_level` = level reached) or by the user (`hi_level` None).
    DemoEnd { hi_level: Option<i32> },
}


#[repr(C)]
struct CgAssets {
    stages: [*const u8; 15],
    bahn: *const u8,
    enemy: *const u8,
    hiscore: *const i32,
}

#[repr(C)]
struct CgOptions {
    stage: c_char,
    level: i32,
    pic: i32,
    seed: u32,
    cheat: u8,
    demo: u8,
    coconut: u8,
    lgame: i32,
}

#[repr(C)]
#[derive(Clone, Copy, Default)]
struct CgSound {
    snd: u8,
    chan: u8,
    frames: i16,
    gain: i16,
    period: i16,
    looped: i16,
    offset: i32,
}

#[repr(C)]
struct CgGame {
    _opaque: [u8; 0],
}
#[repr(C)]
struct CgRender {
    _opaque: [u8; 0],
}

extern "C" {
    fn cg_init(g: *mut CgGame, a: *const CgAssets, o: *const CgOptions);
    fn cg_step(g: *mut CgGame);
    fn cg_pointer(g: *mut CgGame, gx: i32);
    fn cg_pointer_rel(g: *mut CgGame, dx: i32);
    fn cg_button(g: *mut CgGame, down: c_int);
    fn cg_key(g: *mut CgGame, key: c_int);
    fn cg_coconut_done(g: *mut CgGame, nuts: i32);
    fn cg_result(g: *const CgGame, score: *mut i32, finished: *mut c_int, hi_level: *mut i32) -> c_int;
    fn cg_take_sounds(g: *mut CgGame, out: *mut CgSound, max: i32) -> i32;
    fn cg_render_init(r: *mut CgRender, gfx: *const u8, len: u32) -> c_int;
    fn cg_render(r: *mut CgRender, g: *const CgGame, out: *mut u32);
    fn cgg_size() -> usize;
    fn cgr_size() -> usize;
    fn cgg_probe(g: *const CgGame, out: *mut i32);
    fn cgg_trace(g: *const CgGame, buf: *mut c_char, n: c_int) -> c_int;
}

// keys of cg_game.h (CG_KEY_*) and results (CG_END_*)
const K_PAUSE: c_int = 0;
const K_LOSELIFE: c_int = 1;
const K_ENLARGE: c_int = 2;
const K_NORMAL: c_int = 3;
const K_RESTART: c_int = 4;
const K_SOUND: c_int = 5;
const K_DOOR: c_int = 6;
const K_SIZE0: c_int = 7;
const K_CHEAT: c_int = 13;
const K_NEXTLEVEL: c_int = 14;
const K_PREVLEVEL: c_int = 15;
const K_QUIT: c_int = 16;
const K_ENEMY: c_int = 17;
const END_QUIT: c_int = 1;
const END_OVER: c_int = 2;
const END_DEMO: c_int = 3;
const FIX: f64 = 256.0; // CG_FIX: pointer positions in 1/256 game pixel

// the values of cgg_probe (csrc/glue.c)
const P_BX: usize = 0;
const P_BY: usize = 1;
const P_FALL: usize = 2;
const P_FH: usize = 3;
const P_FV: usize = 4;
const P_SIZE: usize = 5;
const P_REVERS: usize = 6;
const P_AUTO: usize = 7;
const P_KEPT: usize = 8;
const P_MOUSX: usize = 9;
const P_PADX: usize = 10;
const P_PHASE: usize = 11;
const P_LIVES: usize = 12;
const P_LASER: usize = 13;
const P_HOLD: usize = 14;
const P_DOOR: usize = 15;
const P_TWOBALL: usize = 16;
const P_TWOSCHL: usize = 17;
const P_PAUSED: usize = 18;
const P_DEMO: usize = 19;
const P_LEVEL: usize = 20;
const P_SCORE: usize = 21;
const P_SOUND: usize = 22;
const P_QUITTING: usize = 23;
const P_PIC: usize = 25;
const P_POWER: usize = 26;
const P_SOLL: usize = 27;
const P_STAGE: usize = 28;

const PHASES: [Phase; 13] = [
    Phase::Play,
    Phase::Explode,
    Phase::Slide,
    Phase::FlashAll,
    Phase::PDown,
    Phase::PreStore,
    Phase::LFade,
    Phase::Hell,
    Phase::GameOver,
    Phase::Fade,
    Phase::Black,
    Phase::Coconut,
    Phase::CcnBonus,
];
const SNDS: [Snd; 8] = [Snd::Brick, Snd::Wall, Snd::Paddle, Snd::Explosion, Snd::Fanfare, Snd::Shot, Snd::Score, Snd::Plopp];

/// The game screen on the C core.
pub struct Game {
    g: Vec<u64>, // the CgGame (opaque, cgg_size bytes)
    r: Vec<u64>, // the CgRender
    _ca: Box<CgAssets>, // the core keeps a pointer to it
    _hi: Box<[i32; 100]>,
    _assets: Arc<Assets>, // owns nothing the core points to ('static data), kept for the interface
    pub frame: u64,
    pub info: String,
}

// SAFETY: the raw pointers inside point to 'static asset data and to the boxes owned by this struct
unsafe impl Send for Game {}

impl Game {
    pub fn new(assets: Arc<Assets>, opt: Options) -> Game {
        let a = &assets;
        let mut hi = Box::new([0i32; 100]);
        let list: Vec<i64> = match &opt.hiscore {
            Some(h) if h.len() == 100 => h.clone(),
            _ => a.hiscore.iter().map(|e| e.1).collect(),
        };
        for (d, s) in hi.iter_mut().zip(list) {
            *d = s.clamp(i32::MIN as i64, i32::MAX as i64) as i32;
        }
        let mut stages = [std::ptr::null(); 15];
        for (d, s) in stages.iter_mut().zip(&a.stages) {
            *d = s.as_ptr();
        }
        let ca = Box::new(CgAssets { stages, bahn: a.bahn.as_ptr(), enemy: a.enemy_bin.as_ptr(), hiscore: hi.as_ptr() });
        let co = CgOptions {
            stage: opt.stage as u8 as c_char,
            level: opt.level,
            pic: opt.pic,
            seed: opt.seed,
            cheat: opt.cheat as u8,
            demo: opt.demo as u8,
            coconut: opt.coconut as u8,
            lgame: opt.lgame,
        };
        let mut g = vec![0u64; unsafe { cgg_size() }.div_ceil(8)];
        let mut r = vec![0u64; unsafe { cgr_size() }.div_ceil(8)];
        unsafe {
            cg_init(g.as_mut_ptr() as *mut CgGame, &*ca, &co);
            let ok = cg_render_init(r.as_mut_ptr() as *mut CgRender, a.gfx.as_ptr(), a.gfx.len() as u32);
            assert!(ok != 0, "game/bin/gfx.bin: not a CGFX file");
        }
        let mut c = Game { g, r, _ca: ca, _hi: hi, _assets: assets, frame: 0, info: String::new() };
        c.update_info();
        c
    }

    fn gp(&self) -> *const CgGame {
        self.g.as_ptr() as *const CgGame
    }
    fn gm(&mut self) -> *mut CgGame {
        self.g.as_mut_ptr() as *mut CgGame
    }
    fn p(&self) -> [i32; 32] {
        let mut o = [0i32; 32];
        unsafe { cgg_probe(self.gp(), o.as_mut_ptr()) };
        o
    }
    fn update_info(&mut self) {
        let p = self.p();
        self.frame = p[24] as u32 as u64;
        self.info = format!(
            "stage {} level {} pic {}  lives {}  score {}  size {}  power {}/{}  {:?}",
            (b'A' + p[P_STAGE] as u8) as char,
            p[P_LEVEL],
            p[P_PIC],
            p[P_LIVES],
            p[P_SCORE] as i64 * 10,
            p[P_SIZE],
            p[P_POWER],
            p[P_SOLL],
            PHASES[p[P_PHASE] as usize]
        );
    }

    /// One 50 Hz frame.
    pub fn step(&mut self) {
        unsafe { cg_step(self.gm()) };
        self.update_info();
    }
    /// The frame after the last step (320x200, 0x00RRGGBB).
    pub fn render(&mut self, out: &mut [u32]) {
        assert!(out.len() >= W * H);
        let g = self.gp();
        unsafe { cg_render(self.r.as_mut_ptr() as *mut CgRender, g, out.as_mut_ptr()) };
    }
    pub fn take_sounds(&mut self) -> Vec<SoundEvent> {
        let mut s = [CgSound::default(); 16];
        let n = unsafe { cg_take_sounds(self.gm(), s.as_mut_ptr(), 16) }.max(0) as usize;
        s[..n]
            .iter()
            .map(|e| SoundEvent {
                snd: SNDS[e.snd as usize & 7],
                frames: e.frames.max(0) as u32,
                chan: e.chan as usize,
                offset: e.offset.max(0) as usize,
                gain: e.gain as f32 / 256.0,
                period: e.period.max(0) as u32,
                looped: if e.looped < 0 { None } else { Some(e.looped as u32) },
            })
            .collect()
    }
    pub fn is_paused(&self) -> bool {
        self.p()[P_PAUSED] != 0
    }
    pub fn result(&self) -> Option<GameEnd> {
        let (mut score, mut finished, mut hi_level) = (0i32, 0 as c_int, 0i32);
        let end = unsafe { cg_result(self.gp(), &mut score, &mut finished, &mut hi_level) };
        let hl = if hi_level > 0 { Some(hi_level) } else { None };
        match end {
            END_QUIT => Some(GameEnd::Quit),
            END_OVER => Some(GameEnd::Over { score: score as i64, finished: finished != 0, hi_level: hl }),
            END_DEMO => Some(GameEnd::DemoEnd { hi_level: hl }),
            _ => None,
        }
    }
    pub fn exit_requested(&self) -> bool {
        let p = self.p();
        p[P_PHASE] == 10 && p[P_QUITTING] != 0
    }
    pub fn phase(&self) -> Phase {
        PHASES[self.p()[P_PHASE] as usize]
    }
    pub fn score(&self) -> i64 {
        self.p()[P_SCORE] as i64 * 10
    }
    pub fn lives(&self) -> i32 {
        self.p()[P_LIVES]
    }
    #[doc(hidden)]
    pub fn probe(&self) -> Probe {
        let p = self.p();
        Probe {
            bx: p[P_BX],
            by: p[P_BY],
            fall: p[P_FALL] != 0,
            fh: p[P_FH],
            fv: p[P_FV],
            size: p[P_SIZE] as usize,
            revers: p[P_REVERS] != 0,
            auto: p[P_AUTO] != 0,
            kept: p[P_KEPT] != 0,
            catches: Vec::new(), // the C core keeps no log of the caught bonuses
            mous_x: p[P_MOUSX],
            pad_x: p[P_PADX],
            phase: PHASES[p[P_PHASE] as usize],
            lives: p[P_LIVES],
            laser: p[P_LASER] != 0,
            hold: p[P_HOLD] != 0,
            door: p[P_DOOR] != 0,
            twoball: p[P_TWOBALL] != 0,
            twoschl: p[P_TWOSCHL] != 0,
        }
    }
    /// The state line of port/core/test/trace.c.
    #[doc(hidden)]
    pub fn trace(&self) -> String {
        let mut buf = [0 as c_char; 512];
        let n = unsafe { cgg_trace(self.gp(), buf.as_mut_ptr(), buf.len() as c_int) }.clamp(0, 511) as usize;
        buf[..n].iter().map(|&c| c as u8 as char).collect()
    }
    pub fn is_demo(&self) -> bool {
        self.p()[P_DEMO] != 0
    }
    pub fn level_no(&self) -> i32 {
        self.p()[P_LEVEL]
    }
    pub fn sound_enabled(&self) -> bool {
        self.p()[P_SOUND] != 0
    }
    /// Mouse position in game pixels (0..320).
    pub fn pointer(&mut self, gx: f64) {
        unsafe { cg_pointer(self.gm(), (gx * FIX).round() as i32) };
    }
    /// Relative paddle movement by `dx` game pixels.
    pub fn pointer_rel(&mut self, dx: f64) {
        unsafe { cg_pointer_rel(self.gm(), (dx * FIX).round() as i32) };
    }
    pub fn button(&mut self, down: bool) {
        unsafe { cg_button(self.gm(), down as c_int) };
    }
    pub fn key(&mut self, k: Key) {
        let c = match k {
            Key::Pause => K_PAUSE,
            Key::LoseLife => K_LOSELIFE,
            Key::Enlarge => K_ENLARGE,
            Key::Normal => K_NORMAL,
            Key::Restart => K_RESTART,
            Key::Sound => K_SOUND,
            Key::Door => K_DOOR,
            Key::Size(n) => K_SIZE0 + n.min(5) as c_int,
            Key::Cheat => K_CHEAT,
            Key::NextLevel => K_NEXTLEVEL,
            Key::PrevLevel => K_PREVLEVEL,
            Key::Quit => K_QUIT,
            Key::Enemy => K_ENEMY,
        };
        unsafe { cg_key(self.gm(), c) };
    }
    /// The coconut game has ended with `nuts` coconuts.
    pub fn coconut_done(&mut self, nuts: i32) {
        unsafe { cg_coconut_done(self.gm(), nuts) };
    }
}
