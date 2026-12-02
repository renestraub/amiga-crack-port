//! Game state and logic. Names follow the HTML reference port (`port/web/game/game_demo.html`) and the original `game.s`.
//! Screen: 320x200, colour index 0..31 (+32 = half bright shadow plane, Amiga EHB), copper colour changes per line.
use crate::assets::Assets;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 200;

const TAB: [i32; 6] = [140, 142, 144, 146, 148, 148]; // tabelle: max MousX per paddle size
const PW: [i32; 6] = [36, 34, 32, 30, 28, 28]; // paddle widths in pixels
const TAB2: [i32; 6] = [19, 18, 17, 16, 15, 15]; // tabelle2: paddle width in ball units
const TAB3: [i32; 6] = [150, 150, 152, 152, 152, 152]; // tabelle3 (second paddle)
const SHAKE: [[i32; 2]; 8] = [[1, -1], [-1, -3], [1, -2], [-1, -3], [-1, -1], [-1, -2], [1, -2], [1, -1]];
const SHIPTABLE: [i64; 8] = [2500, 5000, 10000, 25000, 100000, 250000, i64::MAX, i64::MAX];
const ORG: [i32; 25] = [
    0x0f0, 0x2f0, 0x3f0, 0x4f0, 0x5f0, 0x6f0, 0x7f0, 0x8f0, 0x9f0, 0xaf0, 0xbf0, 0xce0, 0xdd0, 0xed0, 0xfc0, 0xfb0, 0xfa0,
    0xf90, 0xf80, 0xf70, 0xf60, 0xf50, 0xf30, 0xf00, 0xf00,
];
const GREY: i32 = 0xa9b;
const BALL: [[i32; 2]; 7] = [[0, 0], [0x38, 0x04], [0x7C, 0x02], [0x78, 0x06], [0x78, 0x06], [0x70, 0x0E], [0x00, 0x3C]];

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

fn s8(v: i32) -> i32 {
    ((v & 255) as u8 as i8) as i32
}
fn neg8(v: i32) -> bool {
    v & 128 != 0
}

/// Enemy sprite fspr2: vstart, hstart, type, path offset, frame list index (PShap), Shapi, ShapCNT.
#[derive(Clone, Copy)]
struct Enemy {
    v: i32,
    h: i32,
    t: usize,
    path: usize,
    ps: usize,
    shapi: bool,
    scnt: i32,
}

pub struct Game {
    a: Arc<Assets>,
    opt: Options,
    // screen
    idx: Vec<u8>,
    base: Vec<u8>,
    frame_base: Vec<u8>,
    layer: Vec<u8>,
    bricks_dirty: bool,
    z: [u8; 800],
    init: [i32; 32],
    c1v: Vec<i32>,
    c2v: Vec<i32>,
    mem1: Vec<i32>,
    pwk: Vec<i32>,
    // copper cycling
    c1cnt: i32,
    c2cnt: i32,
    lcnt: i32,
    cur_d0: i32,
    // level
    stage: usize,
    level_no: i32,
    pic_no: i32,
    cleared: bool,
    pending_next: bool,
    lv_dir: i32,
    lv_slide: bool,
    lgame_cnt: i32,
    // count after the coconut game: steps left, LochCnt2, spe (ScoreSound period), score shown, end wait
    ccn_left: i32,
    ccn_lc: i32,
    ccn_spe: u32,
    ccn_shown: i64,
    ccn_wait: i32,
    // flash
    fl: [u8; 176],
    fkeep: [u8; 176],
    fa_k: i32,
    // paddle / mouse
    size: usize,
    mous_x: i32,
    raw_x: f64,
    gx: f64,
    pad_x: i32,
    ext: i32,
    ex_cnt: i32,
    door: bool,
    out_level: i32, // -1 leftout, 1 rightout, 0 none
    slide_dir: i32,
    slide_x: i32,
    slide_k: i32,
    dist: i32,
    prev_m: i32,
    // ball
    bx: i32,
    by: i32,
    bdx: i32,
    bdy: i32,
    x: i32,
    y: i32,
    ch: i32,
    changed: bool,
    kept: bool,
    waiter: i32,
    demo: bool,
    catch_log: Vec<i32>,
    demo_rnd: i32,
    pw_cnt2: i32,
    pressed: bool,
    btn: bool,
    lost: bool,
    held: bool,
    // bonuses
    smash: bool,
    hold: bool,
    auto: bool,
    laser: bool,
    revers: bool,
    twoschl: bool,
    twoball: bool,
    b2x: i32,
    b2y: i32,
    b2dx: i32,
    b2dy: i32,
    fall: bool,
    fh: i32,
    fv: i32,
    fcnt: i32,
    fdir: i32,
    bonus_type: i32,
    shot_v: i32,
    shot_e: i32,
    shot_h: i32,
    // enemies (DoLoch / MoveF2Spr): Away, LochCnt, LochDir, last hole frame drawn into the border (-1 = none),
    // fspr2, f2cnt, oldshap, frame in the sprite data (type, frame) = enData of the HTML
    away: bool,
    loch_cnt: i32,
    loch_dir: i32,
    hole_frame: i32,
    en: Option<Enemy>,
    f2cnt: usize,
    old_shap: i32,
    en_data: Option<(usize, usize)>,
    // state
    phase: Phase,
    game_paused: bool,
    cheat: bool,
    lives: i32,
    score: i64,
    hi_score: i64,
    stc: usize,
    place: i32,
    points: i64,
    hi: Vec<i64>,
    power: i32,
    power_soll: i32,
    pw_col: [i32; 25],
    rp_k: i32,
    rp_next: u8, // 0 = back to play, 1 = flash all
    fade_n: i32,
    exp_k: i32,
    exp_x: i32,
    go_wait: i32,
    quitting: bool,
    finished: bool,
    by_lives: bool,
    black_wait: i32,
    seed: u32,
    sound_on: bool,
    snd: Vec<SoundEvent>,
    pub frame: u64,
    pub info: String,
}

impl Game {
    pub fn new(assets: Arc<Assets>, opt: Options) -> Game {
        let a = assets;
        let mem1: Vec<i32> = a.frame.list1.iter().chain(a.frame.list2.iter()).copied().collect();
        let mut c1: Vec<(usize, i32)> = Vec::new();
        let mut c2: Vec<(usize, i32)> = Vec::new();
        let mut pwk = Vec::new();
        let mut n = 1;
        for e in &a.frame.events {
            match &e.tag {
                Some((t, i)) if t == "c1" => c1.push((*i, e.val)),
                Some((t, i)) if t == "c2" => c2.push((*i, e.val)),
                _ => {}
            }
            if e.reg == 5 && e.tag.is_none() {
                pwk.push(n);
                n += 1;
            } else {
                pwk.push(-1);
            }
        }
        c1.sort();
        c2.sort();
        let mut init = [0i32; 32];
        init.copy_from_slice(&a.frame.init[..32]);
        let hi: Vec<i64> = match &opt.hiscore {
            Some(h) if h.len() == 100 => h.clone(),
            _ => a.hiscore.iter().map(|e| e.1).collect(),
        };
        let stage = (opt.stage as u8).wrapping_sub(b'A').min(14) as usize;
        let mut g = Game {
            idx: a.frame_index.clone(),
            base: a.frame_index.clone(),
            frame_base: a.frame_index.clone(),
            layer: vec![0; W * H],
            bricks_dirty: true,
            z: [0; 800],
            init,
            c1v: c1.into_iter().map(|e| e.1).collect(),
            c2v: c2.into_iter().map(|e| e.1).collect(),
            mem1,
            pwk,
            c1cnt: 0,
            c2cnt: 0,
            lcnt: 0,
            cur_d0: 0,
            stage,
            level_no: opt.level.clamp(1, 32),
            pic_no: opt.pic.clamp(1, 8),
            cleared: false,
            pending_next: false,
            lv_dir: 0,
            lv_slide: false,
            lgame_cnt: opt.lgame,
            ccn_left: 0,
            ccn_lc: 0,
            ccn_spe: 0,
            ccn_shown: 0,
            ccn_wait: 0,
            fl: [0; 176],
            fkeep: [0; 176],
            fa_k: 0,
            size: 4,
            mous_x: 60,
            raw_x: 60.0,
            gx: 120.0,
            pad_x: 60,
            ext: 0,
            ex_cnt: 0,
            door: false,
            out_level: 0,
            slide_dir: 0,
            slide_x: 0,
            slide_k: 0,
            dist: 0,
            prev_m: 0,
            bx: 82,
            by: 218,
            bdx: 1,
            bdy: -3,
            x: 0,
            y: 0,
            ch: 0,
            changed: false,
            kept: true,
            waiter: 0,
            demo: opt.demo,
            catch_log: Vec::new(),
            demo_rnd: 0,
            pw_cnt2: 0,
            pressed: false,
            btn: false,
            lost: false,
            held: false,
            smash: false,
            hold: false,
            auto: false,
            laser: false,
            revers: false,
            twoschl: false,
            twoball: false,
            b2x: 0,
            b2y: 0,
            b2dx: 0,
            b2dy: 0,
            fall: false,
            fh: 0,
            fv: 0,
            fcnt: 0,
            fdir: 1,
            bonus_type: 0,
            shot_v: 0,
            shot_e: 0,
            shot_h: 0,
            away: false,
            loch_cnt: 0,
            loch_dir: 0,
            hole_frame: -1,
            en: None,
            f2cnt: 0,
            old_shap: -1,
            en_data: None,
            phase: Phase::Play,
            game_paused: false,
            cheat: opt.cheat && !opt.demo,
            lives: if opt.demo { 0 } else { 2 },
            score: 0,
            hi_score: hi[0],
            stc: 0,
            place: 0,
            points: 0,
            hi,
            power: 0,
            power_soll: 0,
            pw_col: ORG,
            rp_k: 0,
            rp_next: 0,
            fade_n: 0,
            exp_k: 0,
            exp_x: 0,
            go_wait: 0,
            quitting: false,
            finished: false,
            by_lives: false,
            black_wait: 0,
            seed: opt.seed,
            sound_on: true,
            snd: Vec::new(),
            frame: 0,
            info: String::new(),
            opt,
            a,
        };
        g.load_level();
        g.start_ready();
        g.compose();
        g
    }

    // ---------------------------------------------------------------- public interface
    /// Sound requests since the last call.
    pub fn take_sounds(&mut self) -> Vec<SoundEvent> {
        std::mem::take(&mut self.snd)
    }
    /// Read-only: is the game paused (Space)? For a front end's pause button symbol.
    pub fn is_paused(&self) -> bool {
        self.game_paused
    }
    /// Set once the game has ended (black screen after the fade-out), like the flow message of the HTML game.
    pub fn result(&self) -> Option<GameEnd> {
        if self.phase != Phase::Black {
            return None;
        }
        if self.demo {
            return Some(GameEnd::DemoEnd { hi_level: if self.by_lives { Some(self.level_no) } else { None } });
        }
        if self.cheat {
            return Some(GameEnd::Quit);
        }
        Some(GameEnd::Over { score: self.score * 10, finished: self.finished, hi_level: if self.by_lives { Some(self.level_no) } else { None } })
    }
    /// True after Esc (fade-out finished): the application should exit.
    pub fn exit_requested(&self) -> bool {
        self.phase == Phase::Black && self.quitting
    }
    pub fn phase(&self) -> Phase {
        self.phase
    }
    pub fn score(&self) -> i64 {
        self.score * 10
    }
    pub fn lives(&self) -> i32 {
        self.lives
    }
    /// Read-only state for test scripts (ball, falling bonus, paddle, caught bonuses).
    #[doc(hidden)]
    pub fn probe(&self) -> Probe {
        Probe {
            bx: self.bx,
            by: self.by,
            fall: self.fall,
            fh: self.fh,
            fv: self.fv,
            size: self.size,
            revers: self.revers,
            auto: self.auto,
            kept: self.kept,
            catches: self.catch_log.clone(),
            mous_x: self.mous_x,
            pad_x: self.pad_x,
            phase: self.phase,
            lives: self.lives,
            laser: self.laser,
            hold: self.hold,
            door: self.door,
            twoball: self.twoball,
            twoschl: self.twoschl,
        }
    }
    /// One line of game state for the comparison with the C core (port/core/test): ball, paddle, score, power,
    /// bonus, laser, enemy, counters and checksums of the brick grid, flash lists and power tower colours.
    #[doc(hidden)]
    pub fn trace(&self) -> String {
        fn ck<T: Copy + Into<i64>>(v: &[T]) -> u32 {
            v.iter().enumerate().fold(0u32, |s, (i, &x)| s.wrapping_add((i as u32 + 1).wrapping_mul(x.into() as u32)))
        }
        let (eo, ev, eh, et, eps) = match self.en {
            Some(e) => (1, e.v, e.h, e.t as i32, e.ps as i32),
            None => (0, 0, 0, 0, 0),
        };
        format!(
            "f{} ph{} b{},{},{},{} b2{},{},{},{},{} m{} sz{} ext{} dr{} sc{} li{} pw{}/{} sd{:08x} k{} fa{},{},{},{} sh{} \
             en{},{},{},{},{} aw{} lo{},{} hf{} lc{} cc{},{} z{:08x} fl{:08x},{:08x} pc{:08x} pl{},{},{} fn{} ex{} rp{} sl{}",
            self.frame, self.phase as i32, self.bx, self.by, self.bdx, self.bdy, self.twoball as i32, self.b2x, self.b2y,
            self.b2dx, self.b2dy, self.mous_x, self.size, self.ext, self.door as i32, self.score, self.lives, self.power,
            self.power_soll, self.seed, self.kept as i32, self.fall as i32, self.fh, self.fv, self.bonus_type, self.shot_v,
            eo, ev, eh, et, eps, self.away as i32, self.loch_cnt, self.loch_dir, self.hole_frame, self.lcnt, self.c1cnt,
            self.c2cnt, ck(&self.z[..190]), ck(&self.fl), ck(&self.fkeep), ck(&self.pw_col), self.place, self.points,
            self.hi_score, self.fade_n, self.exp_k, self.rp_k, self.slide_x
        )
    }
    pub fn is_demo(&self) -> bool {
        self.demo
    }
    pub fn level_no(&self) -> i32 {
        self.level_no
    }
    pub fn sound_enabled(&self) -> bool {
        self.sound_on
    }
    /// Mouse position in game pixels (0..320). Absolute mode: the paddle centre follows the pointer.
    pub fn pointer(&mut self, gx: f64) {
        if self.demo || self.auto {
            return; // demo / Auto: the mouse is ignored (HTML mousemove returns before it stores gx)
        }
        self.gx = gx;
        let v = self.rv(gx - 32.0 - PW[4] as f64 / 2.0);
        self.set_raw(v);
    }
    /// Relative paddle movement by `dx` game pixels (HTML mouse mode "relative", key M: like the Amiga mouse
    /// counter, negated while reversed). Touch control on iOS. Unlike the HTML, the counter stays within one pixel
    /// beyond the paddle range (no dead zone after overshooting with the finger); the door exit still triggers.
    pub fn pointer_rel(&mut self, dx: f64) {
        if self.demo || self.auto {
            return; // demo / Auto: the mouse is ignored
        }
        let v = self.raw_x + if self.revers { -dx } else { dx };
        self.set_raw(v.clamp(-1.0, TAB[self.size] as f64 + 1.0));
    }
    /// Left mouse button / Enter.
    pub fn button(&mut self, down: bool) {
        if self.demo {
            if down {
                self.quit_game(); // demo: a mouse button / Enter ends it
            }
            return;
        }
        if down {
            self.btn = true;
            self.pressed = true;
            self.auto = false; // a button press ends Auto
            if self.game_paused {
                self.game_paused = false;
            }
        } else {
            self.btn = false;
        }
    }
    pub fn key(&mut self, k: Key) {
        match k {
            Key::Quit => self.quit_game(),
            Key::Enemy => {
                if !self.away && self.loch_dir == 0 {
                    self.loch_dir = 1;
                }
            }
            Key::Pause => self.game_paused = !self.game_paused,
            Key::LoseLife => self.die(),
            Key::Enlarge => self.ext = 1,
            Key::Normal => self.ext = -1,
            Key::Restart => self.restart(),
            Key::Sound => {
                self.sound_on = !self.sound_on;
                self.score_sound(0); // a looping ScoreSound starts again with the next step
            }
            Key::Door => {
                self.door = !self.door;
                self.set_raw(self.raw_x);
            }
            Key::Size(n) => {
                self.size = n.min(5) as usize;
                self.ext = 0;
                self.set_raw(self.raw_x);
            }
            Key::Cheat => self.cheat = !self.cheat,
            Key::NextLevel => {
                if self.cheat && self.phase == Phase::Play && !self.game_paused {
                    self.start_slide(1)
                }
            }
            Key::PrevLevel => {
                if self.cheat && self.phase == Phase::Play && !self.game_paused {
                    self.start_slide(-1)
                }
            }
        }
    }

    // ---------------------------------------------------------------- helpers
    fn rnd(&mut self) -> i32 {
        self.seed = self.seed.wrapping_mul(1664525).wrapping_add(1013904223);
        (self.seed >> 24) as i32
    }
    fn sfx(&mut self, snd: Snd, frames: u32, chan: usize) {
        if self.sound_on {
            self.snd.push(SoundEvent { snd, frames, chan, offset: 0, gain: 1.0, period: 180, looped: None });
        }
    }
    fn sfx_period(&mut self, snd: Snd, frames: u32, chan: usize, period: u32) {
        if self.sound_on {
            self.snd.push(SoundEvent { snd, frames, chan, offset: 0, gain: 1.0, period, looped: None });
        }
    }
    fn sound_level_end(&mut self) {
        // NextLevel: Harve on all 4 channels (ch0/ch3 from byte 2000), one pass, gain 0.5
        if !self.sound_on {
            return;
        }
        for (chan, offset) in [(0usize, 2000usize), (1, 0), (2, 0), (3, 2000)] {
            self.snd.push(SoundEvent { snd: Snd::Fanfare, frames: 0, chan, offset, gain: 0.5, period: 180, looped: None });
        }
    }
    fn rv(&self, v: f64) -> f64 {
        if self.revers {
            148.0 - v
        } else {
            v
        }
    }
    fn pad2(&self, m: i32) -> i32 {
        1.max(TAB[self.size].min(TAB3[self.size] - m))
    }
    fn font_row(&self, ch: char, r: usize) -> u8 {
        let g = (ch as i32 - 32).max(0) as usize * 10;
        *self.a.font.get(g + r).unwrap_or(&0)
    }

    // ---------------------------------------------------------------- colour cycling (ColorCycle1)
    fn cycle(&mut self) {
        if self.c1cnt == 0 {
            self.c1cnt = 178;
        }
        self.c1cnt -= 2;
        let mut a = (self.c1cnt / 2) as usize;
        let end1 = self.a.frame.end1;
        for i in 0..9 {
            if i < self.c1v.len() {
                self.c1v[i] = self.mem1[a];
            }
            a += 1;
            if a > end1 {
                a = 0;
            }
        }
        if self.c2cnt == 0 {
            self.c2cnt = 182;
        }
        self.c2cnt -= 2;
        a = (self.c2cnt / 2) as usize;
        let end2 = self.a.frame.end2;
        for i in 0..23 {
            if i < self.c2v.len() {
                self.c2v[i] = self.a.frame.list2[a];
            }
            a += 1;
            if a > end2 {
                a = 0;
            }
        }
    }

    // ---------------------------------------------------------------- level
    fn load_level(&mut self) {
        let a = self.a.clone();
        let lv = &a.stages[self.stage][(self.level_no as usize - 1) * 190..self.level_no as usize * 190];
        self.z = [0; 800];
        self.z[..190].copy_from_slice(lv);
        self.init.copy_from_slice(&a.frame.init[..32]);
        for i in 0..6 {
            self.init[8 + i] = ((lv[2 + 2 * i] as i32) << 8) | lv[3 + 2 * i] as i32; // level colours 8..13
        }
        let pal = &a.pic_palettes[self.pic_no as usize - 1];
        for r in 0..31 {
            if r < 8 || r >= 16 {
                self.init[r] = pal[r];
            }
        }
        self.base = self.frame_base.clone();
        let po = (self.pic_no as usize - 1) * 194 * 208;
        for y in 0..194 {
            for x in 0..208 {
                self.base[(6 + y) * W + 16 + x] = a.back_pics[po + y * 208 + x]; // CopyPic
            }
        }
        let s = format!("{:02}", self.level_no % 100);
        for (n, ch) in s.chars().enumerate() {
            for r in 0..10 {
                let b = self.font_row(ch, r);
                for c in 0..8 {
                    self.base[(92 + r) * W + (30 + n) * 8 + c] = if (b >> (7 - c)) & 1 != 0 { 31 } else { 0 };
                }
            }
        }
        self.fl = [0; 176];
        self.fkeep = [0; 176];
        self.bricks_dirty = true;
        self.cleared = false;
    }

    fn flash_step(&mut self) {
        for i in 0..176 {
            if self.z[14 + i] == 0 || self.fl[i] == 0 {
                continue;
            }
            self.fl[i] += 1;
            if self.fl[i] == 9 || self.fl[i] == 157 {
                self.fl[i] = 0;
                continue;
            }
            self.fkeep[i] = self.fl[i];
            self.bricks_dirty = true;
        }
    }
    fn create_flash(&mut self) {
        for i in 0..176 {
            let n = self.z[14 + i] & 15;
            if n == 7 {
                self.fl[i] = 1;
            } else if n == 8 {
                self.fl[i] = 149;
            }
        }
    }

    fn level_change(&mut self, dir: i32, after_slide: bool) {
        if self.phase != Phase::Play && self.phase != Phase::Slide {
            return;
        }
        self.lv_dir = dir;
        self.lv_slide = after_slide;
        self.phase = Phase::PDown;
        self.fade_n = 0;
        self.sound_level_end();
    }
    fn apply_level_change(&mut self) {
        let nl = self.level_no + self.lv_dir;
        if self.lv_dir > 0 && nl > 32 {
            self.phase = Phase::Black; // all 32 levels completed (EndGame)
            self.finished = true;
            return;
        }
        self.level_no = 1.max(nl);
        if self.opt.coconut {
            self.lgame_cnt += 1;
            if self.lgame_cnt == 3 {
                // CCNut instead of the next picture (the picture counter stays)
                self.lgame_cnt = 0;
                self.phase = Phase::Coconut;
                return;
            }
        }
        self.pic_no = self.pic_no % 8 + 1;
        self.finish_level_change();
    }
    /// The coconut game has ended with `nuts` coconuts (0 = none or left with Esc): count the bonus, then the next level.
    pub fn coconut_done(&mut self, nuts: i32) {
        if self.phase != Phase::Coconut {
            return;
        }
        if nuts > 0 {
            self.phase = Phase::CcnBonus;
            self.ccn_left = nuts * 25; // NutCounter x 25 steps; LochCnt2 = 1, spe = 400
            self.ccn_lc = 1;
            self.ccn_spe = 400;
            self.ccn_shown = self.score;
            self.ccn_wait = 0;
        } else {
            self.finish_level_change(); // NutCounter = 0 -> ENDCCNCNT
        }
    }
    /// CountIt: ScoreSound on channels 0 (whole sample) and 1 (from byte 500), both looping; period 0 = stop.
    fn score_sound(&mut self, period: u32) {
        if self.sound_on || period == 0 {
            for (chan, offset) in [(0, 0), (1, 500)] {
                self.snd.push(SoundEvent { snd: Snd::Score, frames: 0, chan, offset, gain: 0.5, period: 180, looped: Some(period) });
            }
        }
    }
    fn step_ccn_bonus(&mut self) {
        if self.ccn_left > 0 {
            // one step per frame: Score +5 (AddLives is checked by update_score)
            self.ccn_shown = self.score;
            self.score += 5;
            self.ccn_lc += 1;
            if self.ccn_lc == 4 {
                self.ccn_lc = 0;
                self.ccn_spe -= 1;
            }
            self.ccn_left -= 1;
            self.score_sound(self.ccn_spe);
        } else {
            if self.ccn_wait == 0 {
                self.score_sound(0);
            }
            self.ccn_wait += 1;
            if self.ccn_wait >= 30 {
                self.finish_level_change(); // ENDCCNCNT: 30 frames
            }
        }
    }
    /// copperl5: black screen, text colour $ff0 (Page1+$dbf, Page1+$1279; 48 bytes per row, plane pointer +8).
    fn render_ccn_bonus(&self, out: &mut [u32]) {
        out.fill(0);
        let shown = format!("0{:05}0", self.ccn_shown % 100000);
        for (s, x, y) in [("ADDING BONUS TO YOUR SCORE", 56, 73), (shown.as_str(), 136, 98)] {
            for (n, ch) in s.chars().enumerate() {
                for r in 0..10 {
                    let b = self.font_row(ch, r);
                    for c in (0..8).filter(|c| (b >> (7 - c)) & 1 != 0) {
                        out[(y + r) * W + x + n * 8 + c] = 0xffff00;
                    }
                }
            }
        }
    }
    fn finish_level_change(&mut self) {
        self.size = 4;
        self.ext = 0;
        self.ex_cnt = 0;
        self.door = false;
        self.smash = false;
        self.hold = false;
        self.laser = false;
        self.auto = false;
        self.shot_v = 0;
        self.fall = false;
        self.fh = 0;
        self.load_level();
        self.start_ready();
        self.pad_x = self.mous_x;
        self.phase = Phase::Hell;
        self.fade_n = 16;
    }

    fn restart(&mut self) {
        self.quitting = false;
        self.hole_frame = -1;
        self.finished = false;
        self.by_lives = false;
        self.stc = 0;
        self.level_no = self.opt.level.clamp(1, 32);
        self.pic_no = self.opt.pic.clamp(1, 8);
        self.lgame_cnt = self.opt.lgame;
        self.score_sound(0);
        self.pending_next = false;
        self.lives = if self.demo { 0 } else { 2 };
        self.score = 0;
        self.power = 0;
        self.power_soll = 0;
        self.pw_col = ORG;
        self.fall = false;
        self.fh = 0;
        self.load_level();
        self.start_ready();
        self.phase = Phase::Play;
        self.fade_n = 0;
        self.game_paused = false;
        self.size = 4;
        self.ext = 0;
        self.hi_score = self.hi[0];
        self.compose();
    }

    // ---------------------------------------------------------------- score (Print / GetPosition / AddLives)
    fn get_position(&self, sc: i64) -> i32 {
        for d2 in 1..=100usize {
            if !(self.hi[d2 - 1] > sc) {
                return d2 as i32;
            }
        }
        0
    }
    fn update_score(&mut self) {
        self.place = self.get_position(self.score);
        if self.place == 1 {
            self.points = 0;
        } else {
            let k = if self.place == 0 { 100 } else { self.place as usize };
            self.points = self.hi[k - 2] - self.score;
        }
        if self.score >= self.hi_score {
            self.hi_score = self.score;
        }
        if self.score >= SHIPTABLE[self.stc] {
            if !self.demo {
                self.lives += 1;
            }
            self.stc += 1;
        }
    }
    fn hud_num(&mut self, base: usize, s: &str) {
        let bytes: Vec<char> = s.chars().collect();
        for k in 0..bytes.len() {
            let ch = bytes[bytes.len() - 1 - k];
            let o = base - k;
            let (y0, xb) = (o / 40, o % 40);
            for r in 0..10 {
                let b = self.font_row(ch, r);
                for c in 0..8 {
                    self.idx[(y0 + r) * W + xb * 8 + c] = if (b >> (7 - c)) & 1 != 0 { 31 } else { 0 };
                }
            }
        }
    }
    fn fmt7(n: i64) -> String {
        format!("{:06}0", n.max(0) % 1_000_000)
    }
    fn draw_hud(&mut self) {
        let (p, s, h, pl) = (Self::fmt7(self.points), Self::fmt7(self.score), Self::fmt7(self.hi_score), format!("{:02}", self.place % 100));
        self.hud_num(1876, &p);
        self.hud_num(5556, &s);
        self.hud_num(7396, &h);
        self.hud_num(3717, &pl);
    }

    // ---------------------------------------------------------------- power tower
    fn power_step(&mut self) {
        if self.demo {
            // Demo: Powercnt2 / PowerSoll
            self.pw_cnt2 += 1;
            if self.pw_cnt2 >= 10 {
                self.pw_cnt2 = 0;
                self.power_soll += 1;
            }
        }
        if self.power_soll < self.power {
            self.power -= 2;
        } else if self.power_soll > self.power {
            self.power += 2;
        }
        if self.power > 240 {
            self.die();
            return;
        }
        let d0 = (self.power / 10) as usize;
        for k in 0..25 {
            self.pw_col[k] = if k <= d0 { GREY } else { ORG[k] };
        }
    }
    fn start_restore(&mut self, flash_all: bool) {
        self.power = 0;
        self.power_soll = 0;
        self.phase = Phase::PreStore;
        self.rp_k = 0;
        self.rp_next = flash_all as u8;
    }
    fn start_flash_all(&mut self) {
        self.phase = Phase::FlashAll;
        self.fa_k = 0;
        self.create_flash();
    }

    // ---------------------------------------------------------------- paddle
    fn auto_paddle(&mut self) {
        let v = 2 * self.bx - 162;
        self.raw_x = v as f64;
        self.out_level = 0;
        self.mous_x = if v <= 0 {
            1
        } else if v >= TAB[self.size] {
            TAB[self.size]
        } else {
            v
        };
    }
    fn set_raw(&mut self, v: f64) {
        self.raw_x = v;
        self.out_level = 0;
        if v <= 0.0 {
            self.mous_x = 1;
            if self.door {
                self.out_level = -1;
            }
        } else if v >= TAB[self.size] as f64 {
            self.mous_x = TAB[self.size];
            if self.door {
                self.out_level = 1;
            }
        } else {
            self.mous_x = v.round() as i32;
        }
        if self.out_level != 0 && self.door && self.phase == Phase::Play && !self.game_paused {
            let d = if v <= 0.0 { -1 } else { 1 };
            self.start_slide(d);
        }
        self.compose(); // like setRaw of the HTML port: redraw immediately
    }
    fn start_slide(&mut self, d: i32) {
        self.phase = Phase::Slide;
        self.slide_dir = d;
        self.slide_k = 0;
        self.slide_x = if d < 0 { 31 } else { 180 };
    }
    fn handle_schlaeger(&mut self) {
        self.ex_cnt += 1;
        if self.ex_cnt < 2 {
            return;
        }
        self.ex_cnt = 0;
        if self.ext > 0 {
            self.size = self.size.saturating_sub(1);
            if self.size == 0 {
                self.ext = 0;
            }
            self.set_raw(self.raw_x);
        } else if self.ext < 0 {
            self.size += 1;
            if self.size >= 4 {
                self.size = 4;
                self.ext = 0;
            }
            self.set_raw(self.raw_x);
        }
    }

    // ---------------------------------------------------------------- ball start / wait
    fn start_ready(&mut self) {
        self.away = false; // WaitStart: ClearSpr, clr Away
        self.en = None;
        self.demo_rnd = self.rnd() & 63; // demoRnd: the demo launches the ball after 0..63 frames
        self.twoschl = false;
        self.revers = false;
        self.twoball = false;
        self.held = false;
        self.kept = true;
        self.waiter = 0;
        self.pressed = false;
        self.raw_x = 0.0;
        self.mous_x = 1;
        self.bx = ((self.mous_x >> 1) + 82) & 255;
        self.by = 218;
        self.bdx = 1;
        self.bdy = -3;
        self.lost = false;
        self.prev_m = self.mous_x;
        self.dist = 0;
        let v = self.rv(self.gx - 32.0 - PW[4] as f64 / 2.0);
        self.set_raw(v);
        self.pad_x = self.mous_x;
        self.bx = ((self.mous_x >> 1) + 82) & 255;
        self.prev_m = self.mous_x;
    }
    fn ready_step(&mut self) {
        if self.demo || self.auto {
            self.auto_paddle();
        }
        if !self.pressed {
            self.bx = ((self.mous_x >> 1) + 82) & 255;
            if !self.held {
                self.by = 218;
            }
            self.waiter += 1;
        }
        if self.demo && self.waiter >= self.demo_rnd {
            self.kept = false; // demo: launch after DemoRnd frames
        }
        if (self.pressed || self.waiter > 250) && !self.btn {
            self.kept = false;
        }
    }

    // ---------------------------------------------------------------- falling bonuses
    fn begin(&mut self, col: i32, row: i32, tt: i32) {
        if self.fall {
            return;
        }
        self.fall = true;
        self.fv = (row * 8 + 50) & 255;
        self.fh = (col * 8 + 81) & 255;
        self.bonus_type = tt;
    }
    fn clear_bonus(&mut self) {
        self.twoschl = false;
        if self.revers {
            self.revers = false;
            let v = self.gx - 32.0 - PW[4] as f64 / 2.0;
            self.set_raw(v);
        }
        self.twoball = false;
        self.smash = false;
        self.hold = false;
        self.ext = -1;
        self.door = false;
        self.laser = false;
        self.auto = false;
    }
    fn cfall(&mut self) {
        self.fh = 0;
        self.fall = false;
        self.score += 10;
        self.sfx(Snd::Fanfare, 35, 2);
    }
    fn catch_bonus(&mut self) {
        self.catch_log.push(self.bonus_type);
        self.power_soll >>= 1;
        match self.bonus_type {
            11 => {
                if self.twoschl {
                    return;
                }
                self.clear_bonus();
                if self.size > 0 {
                    self.ext = 1;
                }
                self.cfall();
            }
            15 => {
                self.clear_bonus();
                self.door = true;
                self.cfall();
                self.set_raw(self.raw_x);
            }
            17 => {
                self.clear_bonus();
                if self.mous_x & 1 != 0 {
                    self.revers = true;
                    let v = self.rv(self.gx - 32.0 - PW[4] as f64 / 2.0);
                    self.set_raw(v);
                } else {
                    self.twoschl = true;
                }
                self.cfall();
            }
            16 => {
                if self.twoball {
                    return;
                }
                self.clear_bonus();
                self.start_two();
                self.cfall();
            }
            10 => {
                self.clear_bonus();
                self.lives += 1;
                self.cfall();
            }
            12 => {
                self.clear_bonus();
                self.hold = true;
                self.cfall();
            }
            13 => {
                self.clear_bonus();
                self.auto = true;
                self.cfall();
            }
            9 => {
                self.clear_bonus();
                self.laser = true;
                self.cfall();
            }
            _ => {
                self.clear_bonus();
                self.cfall();
            }
        }
    }
    fn start_two(&mut self) {
        self.twoball = true;
        self.b2x = self.bx;
        self.b2y = self.by;
        self.b2dx = -self.bdx;
        self.b2dy = SHAKE[(self.rnd() & 7) as usize][1];
    }
    fn swap_balls(&mut self) {
        std::mem::swap(&mut self.bx, &mut self.b2x);
        std::mem::swap(&mut self.by, &mut self.b2y);
        std::mem::swap(&mut self.bdx, &mut self.b2dx);
        std::mem::swap(&mut self.bdy, &mut self.b2dy);
    }
    fn move_fspr(&mut self) {
        if !self.fall {
            return;
        }
        self.fv = (self.fv + 2) & 255;
        self.fcnt += self.fdir;
        if self.fcnt == 10 {
            self.fdir = -1;
        } else if self.fcnt == 0 {
            self.fdir = 1;
        }
        if !self.demo && self.fv > 220 && self.fv <= 232 {
            let p = (((self.mous_x & 255) >> 1) + 74) & 255;
            if self.fh > p && self.fh <= p + TAB2[self.size] {
                self.catch_bonus();
                return;
            }
            if self.twoschl {
                let q = (((self.pad2(self.mous_x) & 255) >> 1) + 74) & 255;
                if self.fh > q && self.fh <= q + TAB2[self.size] {
                    self.catch_bonus();
                    return;
                }
            }
        }
        if self.fv > 240 {
            self.fall = false;
            self.fh = 0;
        }
    }

    // ---------------------------------------------------------------- laser (DoLaser + MoveShoot)
    fn laser_step(&mut self) {
        if self.laser {
            self.size = 5;
        }
        if self.laser && self.size == 5 && self.btn && self.shot_v == 0 {
            self.shot_v = 224;
            self.shot_e = 229;
            self.shot_h = (((self.mous_x & 255) >> 1) + 84) & 255;
            self.power_soll += 5;
            self.sfx(Snd::Shot, 13, 3);
        }
        if self.shot_v == 0 {
            return;
        }
        self.shot_v -= 6;
        self.shot_e -= 6;
        if self.shot_v < 54 {
            self.shot_v = 0;
            return;
        }
        let (save_ch, save_y) = (self.changed, self.y);
        let mut hit = false;
        for off in [73, 81] {
            self.check_block2((self.shot_h - off) >> 3, (self.shot_v - 50) >> 3, 0);
            if self.changed {
                hit = true;
                break;
            }
        }
        self.changed = save_ch;
        self.y = save_y;
        if hit {
            self.shot_v = 0;
        }
    }

    // ---------------------------------------------------------------- bricks and ball (CheckBlock, checkball, movespr2)
    fn check_block(&mut self, d5: i32, d6: i32, d4: i32) -> i32 {
        let d1 = d5 & 255;
        let d2 = d6 & 255;
        if !(d1 > 78) {
            return d4;
        }
        let d1 = d1 - 78;
        let d2 = (d2 - 50) & 255;
        let mut col = d1 >> 3;
        let row = d2 >> 3;
        if col == 13 {
            col = 11;
        }
        self.check_block2(col, row, d4)
    }
    fn check_block2(&mut self, col: i32, row: i32, mut d4: i32) -> i32 {
        self.changed = false;
        let ci = 14 + col + row * 11;
        if ci < 0 || ci >= 800 {
            return d4;
        }
        let ci = ci as usize;
        let cell = self.z[ci] as i32;
        let tt = cell & 31;
        if tt == 0 {
            return d4;
        }
        let (mut destroy, mut notdel) = (false, false);
        if tt == 8 {
            notdel = true;
        } else if tt <= 6 {
            destroy = true;
        } else if tt == 14 {
            self.score += 10;
            for k in 0..11 {
                let j = 14 + row as usize * 11 + k;
                if self.z[j] != 8 && self.z[j] != 0 {
                    self.z[j] = 0;
                }
            }
            self.bricks_dirty = true;
            destroy = true;
        } else if (9..=17).contains(&tt) {
            self.begin(col, row, tt);
            destroy = true;
        } else if tt == 7 {
            let v = (cell - 32) & 255;
            self.z[ci] = v as u8;
            if v == 7 {
                destroy = true;
            } else {
                notdel = true;
            }
        } else {
            destroy = true;
        }
        if destroy {
            self.z[ci] = 0;
            self.score += 5;
            self.bricks_dirty = true;
            if !self.smash {
                d4 = s8(-d4);
                self.changed = true;
                self.y += 1;
                self.sfx(Snd::Brick, 4, 0);
            }
        } else if notdel {
            d4 = s8(-d4);
            self.changed = true;
            self.fl[ci - 14] = if tt == 8 { 149 } else { 1 };
            self.sfx(Snd::Wall, 2, 1);
        }
        d4
    }
    fn hit_p(&self, p: i32, d1: i32, d3: i32) -> Option<i32> {
        if d1 < p {
            return None;
        }
        let mut a = d3;
        if d1 == p {
            a = 255;
        }
        let p2 = (p + TAB2[self.size]) & 255;
        if d1 > p2 {
            return None;
        }
        if d1 == p2 {
            a = 1;
        }
        Some(a)
    }
    fn check_ball(&mut self) {
        let d1 = self.bx;
        let mut d2 = self.by;
        let mut d3 = self.bdx & 255;
        let mut d4 = self.bdy & 255;
        if neg8(d4) {
            return;
        }
        if d2 <= 218 || d2 > 222 {
            return;
        }
        let mut dd = self.dist;
        let mut a = self.hit_p((((self.mous_x & 255) >> 1) + 74) & 255, d1, d3);
        if a.is_none() && self.twoschl {
            a = self.hit_p((((self.pad2(self.mous_x) & 255) >> 1) + 74) & 255, d1, d3);
            dd = 0; // dist2 is never updated in the one-player game
        }
        let Some(a) = a else { return };
        d3 = a;
        d2 = 217;
        self.sfx(Snd::Paddle, 4, 0);
        if self.hold {
            self.kept = true;
            self.waiter = 0;
            self.held = true;
            self.pressed = self.btn;
        } else if dd != 0 {
            if dd > 0 {
                if d4 != 0 {
                    d4 = (d4 + 1) & 255;
                    if !(d4 > 4) {
                        d4 = 3;
                    }
                }
            } else if d3 != 0 {
                if !neg8(d3) {
                    d4 = (d4 - 1) & 255;
                    if d4 == 0 {
                        d4 = 1;
                    }
                } else {
                    d4 = (d4 + 1) & 255;
                    if !(d4 > 4) {
                        d4 = 3;
                    }
                }
            }
        }
        d4 = (-d4) & 255;
        self.bdy = s8(d4);
        self.bdx = s8(d3);
        self.by = d2;
        self.bx = d1;
    }
    fn ball_step(&mut self) {
        self.move_ball(1);
        if self.twoball && !self.kept {
            self.swap_balls();
            self.move_ball(2);
            self.swap_balls();
        }
    }
    fn move_ball(&mut self, n: i32) {
        let d1 = self.bx;
        let mut d2 = self.by;
        let d3 = self.bdx & 255;
        let d4 = self.bdy & 255;
        self.x = d1;
        self.y = d2;
        let down = !neg8(d4);
        let right = !neg8(d3);
        self.ch = if right && !down {
            1
        } else if right && down {
            2
        } else if !right && down {
            3
        } else {
            4
        };
        d2 = (d2 + d4) & 255;
        self.x = d1;
        self.y = d2;
        let top = self.ch == 1 || self.ch == 4;
        let bdy = self.bdy;
        self.bdy = s8(self.check_block(d1 + 3, if top { d2 } else { d2 + 6 }, bdy));
        self.x += d3;
        if !self.changed {
            let px = if self.ch == 1 || self.ch == 2 { self.x + 6 } else { self.x };
            let bdx = self.bdx;
            self.bdx = s8(self.check_block(px, self.y + 3, bdx));
        }
        let mut d1 = self.x;
        let mut d2 = self.y;
        if d1 <= 160 && self.changed {
            match self.ch {
                1 => {
                    if self.rnd() & 1 != 0 {
                        d1 += 1;
                    }
                }
                2 => {
                    if d1 >= 79 && self.rnd() & 1 != 0 {
                        d2 -= 1;
                    }
                }
                3 => {
                    if d1 <= 150 && self.rnd() & 1 != 0 {
                        d1 += 1;
                    }
                }
                _ => {
                    if d2 <= 180 && self.rnd() & 1 == 0 {
                        d2 += 1;
                    }
                }
            }
        }
        if (d1 & 255) <= 79 {
            if neg8(self.bdx & 255) {
                self.bdx = s8(-self.bdx);
                self.sfx(Snd::Wall, 2, 1);
            }
        } else if (d1 & 255) >= 159 {
            if !neg8(self.bdx & 255) {
                self.bdx = s8(-self.bdx);
                self.sfx(Snd::Wall, 2, 1);
            }
        }
        if neg8(self.bdy & 255) && (d2 & 255) <= 53 {
            self.bdy = s8(-self.bdy);
            self.sfx(Snd::Wall, 2, 1);
        }
        self.bx = d1 & 255;
        self.by = d2 & 255;
        if self.by > 250 {
            if !self.twoball {
                self.lost = true;
            } else {
                self.twoball = false;
                if n == 1 {
                    self.bx = self.b2x;
                    self.by = self.b2y;
                    self.bdx = self.b2dx;
                    self.bdy = self.b2dy;
                }
            }
        }
        self.check_ball();
        if self.changed {
            self.by = (self.by + 1) & 255;
        }
        if self.lost {
            self.lost = false;
            self.die();
        }
    }
    fn die(&mut self) {
        if self.phase != Phase::Play || self.game_paused {
            return;
        }
        self.sfx(Snd::Explosion, 16, 0);
        self.sfx(Snd::Explosion, 16, 1);
        self.fh = 0;
        self.fv = 0;
        self.shot_v = 0;
        self.en = None; // Explosion: clr.l fspr2 (Away stays set until WaitStart)
        self.clear_bonus();
        self.ext = 0;
        self.power = 0;
        self.phase = Phase::Explode;
        self.exp_k = 0;
        self.exp_x = self.mous_x;
        self.size = 4;
    }
    fn quit_game(&mut self) {
        if self.quitting || matches!(self.phase, Phase::Fade | Phase::Black | Phase::GameOver) {
            return;
        }
        if self.phase == Phase::CcnBonus {
            self.score_sound(0);
        }
        self.quitting = true;
        self.game_paused = false;
        self.phase = Phase::Fade;
        self.fade_n = 0;
    }

    // ---------------------------------------------------------------- one 50 Hz frame
    pub fn step(&mut self) {
        self.cycle();
        self.update_score();
        match self.phase {
            Phase::Play => {
                if !self.game_paused {
                    self.handle_schlaeger();
                    self.pad_x = self.mous_x;
                    self.dist = self.prev_m - self.mous_x;
                    self.prev_m = self.mous_x;
                    if self.pending_next {
                        if !self.btn {
                            self.pending_next = false;
                            self.level_change(1, false);
                        } else {
                            self.compose();
                        }
                    } else {
                        self.flash_step();
                        if (self.demo || self.auto) && !self.kept {
                            self.auto_paddle();
                        }
                        if !self.demo {
                            self.laser_step();
                        }
                        if self.kept {
                            self.ready_step();
                            self.compose();
                        } else {
                            let hit_e = self.enemy_hit(); // CheckColl reads the collision of the frame just shown
                            self.ball_step();
                            if hit_e && self.en.is_some() && self.phase == Phase::Play {
                                self.check_coll();
                            }
                            self.move_fspr();
                            self.move_f2spr();
                            self.do_loch();
                            self.drops();
                            self.power_step();
                        }
                        if !self.cleared && !self.z[14..190].iter().any(|&v| v != 0 && (v & 31) != 8) {
                            self.cleared = true;
                            self.pending_next = true;
                        }
                    }
                } else {
                    self.compose();
                }
            }
            Phase::Explode => {
                self.compose();
                self.exp_k += 1;
                if self.exp_k >= 18 {
                    self.lives -= 1;
                    if self.lives < 0 {
                        if self.cheat && !self.demo {
                            self.lives = 0;
                            self.start_restore(true);
                        } else {
                            self.phase = Phase::GameOver;
                            self.go_wait = 25;
                            self.by_lives = true;
                        }
                    } else {
                        self.start_restore(true);
                    }
                }
            }
            Phase::Slide => {
                self.compose();
                self.slide_k += 1;
                self.slide_x += self.slide_dir;
                let n = if self.slide_dir < 0 { 32 } else { 33 };
                if self.slide_k >= n {
                    let d = self.slide_dir;
                    self.level_change(d, true);
                }
            }
            Phase::FlashAll => {
                self.flash_step();
                self.compose();
                self.fa_k += 1;
                if self.fa_k >= 8 {
                    self.fl = [0; 176];
                    self.phase = Phase::Play;
                    self.pad_x = self.mous_x;
                    self.start_ready();
                }
            }
            Phase::PDown => {
                self.power += 2;
                self.score += 1;
                if self.power <= 230 {
                    let d0 = (self.power / 10) as usize;
                    for k in 0..=d0.min(24) {
                        self.pw_col[k] = GREY;
                    }
                }
                self.compose();
                if self.power > 230 {
                    self.phase = Phase::LFade;
                    self.fade_n = 0;
                }
            }
            Phase::PreStore => {
                self.pad_x = self.mous_x;
                if self.kept {
                    self.bx = ((self.mous_x >> 1) + 82) & 255;
                    self.by = 218;
                }
                self.pw_col[(23 - self.rp_k) as usize] = ORG[(23 - self.rp_k) as usize];
                self.compose();
                self.rp_k += 1;
                if self.rp_k >= 24 {
                    let f = self.rp_next;
                    if f == 1 {
                        self.start_flash_all();
                    } else {
                        self.phase = Phase::Play;
                        self.pad_x = self.mous_x;
                    }
                }
            }
            Phase::Coconut => {} // the flow runs the coconut game
            Phase::CcnBonus => self.step_ccn_bonus(),
            Phase::LFade => {
                self.compose();
                self.fade_n += 1;
                if self.fade_n >= 16 {
                    self.apply_level_change();
                }
            }
            Phase::Hell => {
                self.pad_x = self.mous_x;
                if self.kept && !self.demo {
                    self.ready_step();
                }
                self.compose();
                self.fade_n -= 1;
                if self.fade_n <= 0 {
                    self.fade_n = 0;
                    self.start_restore(false);
                }
            }
            Phase::GameOver => {
                self.compose();
                self.go_wait -= 1;
                if self.go_wait <= 0 {
                    self.phase = Phase::Fade;
                    self.fade_n = 0;
                }
            }
            Phase::Fade => {
                self.compose();
                self.fade_n += 1;
                if self.fade_n >= 16 {
                    self.phase = Phase::Black;
                    self.black_wait = 0;
                }
            }
            Phase::Black => {
                // Esc: the application exits; game over / finished: a new game starts after a short black pause
                if !self.quitting {
                    self.black_wait += 1;
                    if self.black_wait >= 50 {
                        self.restart();
                    }
                }
            }
        }
        self.frame += 1;
        self.info = format!(
            "stage {} level {} pic {}  lives {}  score {}  size {}  power {}/{}  {:?}",
            (b'A' + self.stage as u8) as char,
            self.level_no,
            self.pic_no,
            self.lives,
            self.score * 10,
            self.size,
            self.power,
            self.power_soll,
            self.phase
        );
    }

    fn drops(&mut self) {
        let mut d0 = 0;
        if !self.door {
            self.lcnt -= 1;
            d0 = self.lcnt;
            if d0 < 0 {
                self.lcnt = 32;
                d0 = 32;
            }
        }
        self.cur_d0 = d0;
        self.compose();
    }

    // ---------------------------------------------------------------- drawing
    fn build_layer(&mut self) {
        let a = self.a.clone();
        self.layer = self.base.clone();
        let mut sh = vec![0u8; 8000];
        for r in 0..16usize {
            for c in 0..11usize {
                let mut tt = (self.z[14 + r * 11 + c] & 31) as usize;
                if tt == 0 {
                    continue;
                }
                if tt > 8 {
                    tt = 9;
                }
                let fk = self.fkeep[r * 11 + c] as usize;
                let tile: &Vec<u8> = if fk != 0 {
                    if fk >= 150 {
                        &a.flash.b[fk - 150]
                    } else {
                        &a.flash.a[fk - 2]
                    }
                } else {
                    &a.frame.tiles[tt]
                };
                for y in 0..8 {
                    for x in 0..16 {
                        self.layer[(7 + r * 8 + y) * W + 32 + c * 16 + x] = tile[y * 16 + x];
                    }
                }
            }
        }
        // ShadowAll
        let z = self.z;
        let andw = |sh: &mut Vec<u8>, o: usize, m: u32| {
            if o + 1 < sh.len() {
                let v = (((sh[o] as u32) << 8) | sh[o + 1] as u32) & m;
                sh[o] = (v >> 8) as u8;
                sh[o + 1] = (v & 255) as u8;
            }
        };
        let orw = |sh: &mut Vec<u8>, o: usize, m: u32| {
            if o + 1 < sh.len() {
                let v = (((sh[o] as u32) << 8) | sh[o + 1] as u32) | m;
                sh[o] = (v >> 8) as u8;
                sh[o + 1] = (v & 255) as u8;
            }
        };
        let orb = |sh: &mut Vec<u8>, o: usize, m: u8| {
            if o < sh.len() {
                sh[o] |= m;
            }
        };
        for refy in 1..15usize {
            let mut a1 = 284 + (refy - 1) * 320;
            let mut a2 = 14 + (refy - 1) * 11;
            for _ylo in 0..3 {
                for d5 in 1..12 {
                    let cell = |k: usize| z.get(a2 + k).copied().unwrap_or(0);
                    if cell(0) == 0 {
                        for o in [162, 202, 242, 282, 322, 362, 402, 442] {
                            andw(&mut sh, a1 + o, 0x0f);
                        }
                        for o in [320, 360, 400, 440] {
                            andw(&mut sh, a1 + o, 0xf000);
                        }
                    } else {
                        if d5 != 11 && cell(1) == 0 {
                            for o in [162, 202, 242, 282] {
                                orb(&mut sh, a1 + o, 0xf0);
                            }
                        }
                        if cell(11) == 0 {
                            for o in [320, 360, 400, 440] {
                                orw(&mut sh, a1 + o, 0x0fff);
                            }
                        }
                        if d5 != 11 && cell(12) == 0 {
                            for o in [322, 362, 402, 442] {
                                orb(&mut sh, a1 + o, 0xf0);
                            }
                        }
                    }
                    a2 += 1;
                    a1 += 2;
                }
                a1 += 320 - 22;
            }
        }
        for y in 0..H {
            for x in 0..W {
                if (sh[y * 40 + (x >> 3)] >> (7 - (x & 7))) & 1 != 0 {
                    self.layer[y * W + x] |= 32;
                }
            }
        }
        self.bricks_dirty = false;
    }

    fn blit(&mut self, mask: &[i32], tex: &[Vec<i32>], rows: usize, x0: usize, y0: usize, off: usize, sh: i32) {
        for r in 0..rows {
            let m = mask[r] >> sh;
            if m == 0 {
                continue;
            }
            for k in 0..16 {
                if (m >> (15 - k)) & 1 == 0 {
                    continue;
                }
                let mut c = 0u8;
                for p in 0..5 {
                    let t = tex[p].get(off + r).copied().unwrap_or(0);
                    c |= ((((t >> sh) >> (15 - k)) & 1) as u8) << p;
                }
                let i = (y0 + r) * W + x0 + k as usize;
                self.idx[i] = (self.idx[i] & 32) | c;
            }
        }
    }

    fn draw_paddle(&mut self, x0: i32, ps: usize, shadow: bool) {
        let a = self.a.clone();
        if shadow {
            for r in 0..8 {
                for c in 0..48 {
                    let k = r * 48 + c;
                    let x = x0 + c as i32;
                    if x < 32 || x >= 208 {
                        continue;
                    }
                    if a.paddle.shadow[ps][k] != 0 {
                        self.idx[(182 + r) * W + x as usize] |= 32;
                    }
                }
            }
        }
        for r in 0..8 {
            for c in 0..48 {
                let k = r * 48 + c;
                let x = x0 + c as i32;
                if x < 32 || x >= 208 {
                    continue;
                }
                if a.paddle.mask[ps][k] != 0 {
                    let i = (179 + r) * W + x as usize;
                    self.idx[i] = (self.idx[i] & 32) | a.paddle.col[ps][k];
                }
            }
        }
    }
    fn draw_sprite16(&mut self, sx: i32, sy: i32, rows: &[(i32, i32)], base_col: u8) {
        for (r, &(a, b)) in rows.iter().enumerate() {
            for x in 0..16 {
                let c = ((a >> (15 - x)) & 1) | (((b >> (15 - x)) & 1) << 1);
                if c == 0 {
                    continue;
                }
                let (px, py) = (sx + x, sy + r as i32);
                if (0..320).contains(&px) && (0..200).contains(&py) {
                    self.idx[py as usize * W + px as usize] = base_col + c as u8;
                }
            }
        }
    }
    // ---------------------------------------------------------------- enemies (DoLoch / DrawLoch / MoveF2Spr / CheckColl, see game_demo.html)
    fn do_loch(&mut self) {
        if !self.away && self.loch_dir == 0 && (self.rnd() & 0x7f) == 4 && (self.rnd() & 3) == 0 {
            self.loch_dir = 1;
        }
        if self.loch_cnt == 10 {
            let a = self.a.clone();
            let k = (self.rnd() & 15) as usize;
            let ti = a.enemy.kinds[k][(self.rnd() & 7) as usize];
            let t = &a.enemy.types[ti];
            self.init[21] = t.c1; // fsprcol: also picture colours 21/22 until the next level
            self.init[22] = t.c2;
            self.en = Some(Enemy { v: t.y, h: t.x, t: ti, path: a.enemy.paths[k], ps: 0, shapi: true, scnt: 0 });
            self.away = true;
            self.f2cnt = 0;
        }
        if self.loch_dir != 0 {
            // DrawLoch
            self.loch_cnt += self.loch_dir;
            if self.loch_cnt == 10 {
                self.loch_dir = -1;
            }
            if self.loch_cnt == 0 {
                self.loch_dir = 0;
            }
            self.hole_frame = self.loch_cnt;
        }
    }
    fn move_f2spr(&mut self) {
        let a = self.a.clone();
        let Some(mut e) = self.en else { return };
        if e.v == 0 {
            return;
        }
        self.f2cnt += 2;
        if e.v >= 240 {
            self.en = None;
            self.f2cnt = 4;
            self.away = false;
            return;
        }
        let b = |i: usize| a.bahn[e.path + self.f2cnt + i] as i32;
        e.v = (e.v + b(3) - b(1)) & 255;
        let mut h = (e.h + b(2) - b(0)) & 255;
        if h <= 75 {
            h = 76;
        }
        if h >= 162 {
            h = 161;
        }
        e.h = h;
        let t = &a.enemy.types[e.t];
        let mut next = e.shapi;
        if !next {
            e.scnt = (e.scnt + 1) & 0xffff;
            next = e.scnt == (t.speed & 0xffff);
        }
        if next {
            e.scnt = 0;
            e.shapi = false;
            e.ps += 1;
            if e.ps >= t.frames.len() {
                e.ps = 0;
            }
            let key = (e.t * 64 + e.ps) as i32;
            if key != self.old_shap {
                self.en_data = Some((e.t, e.ps));
                self.old_shap = key;
            }
        }
        self.en = Some(e);
        if e.v > t.ytest1 && e.v <= t.ytest2 {
            // over the paddle line: MousX, then MousX2 (= MousX without the second paddle)
            let on = |p: i32| e.h > p && e.h <= p + TAB2[self.size];
            let p1 = (((self.mous_x & 255) >> 1) + 74) & 255;
            let p2 = (((self.pad2(self.mous_x) & 255) >> 1) + 74) & 255;
            if on(p1) || (self.twoschl && on(p2)) {
                self.power_soll += 30;
                self.en = None;
                self.away = false;
                self.sfx_period(Snd::Plopp, 8, 2, 120); // SoundOn6
                self.clear_bonus();
            }
        }
    }
    /// Colour 1..3 of the enemy sprite at screen pixel (x, y), 0 = none.
    fn enemy_pix(&self, x: i32, y: i32) -> i32 {
        let (Some(e), Some((dt, df))) = (self.en, self.en_data) else { return 0 };
        if e.v == 0 {
            return 0;
        }
        let (r, c) = (y - (e.v - 44), x - (2 * e.h - 129));
        let rows = &self.a.enemy.types[dt].frames[df];
        if r < 0 || r as usize >= self.a.enemy.types[e.t].height || !(0..16).contains(&c) || r as usize >= rows.len() {
            return 0;
        }
        let row = rows[r as usize];
        ((row[0] >> (15 - c)) & 1) | (((row[1] >> (15 - c)) & 1) << 1)
    }
    /// CLXDAT bit 9: a ball pixel on an enemy pixel (inside the display window).
    fn enemy_hit(&self) -> bool {
        if !matches!(self.en, Some(e) if e.v != 0) {
            return false;
        }
        let balls: &[(i32, i32)] = if self.twoball { &[(self.bx, self.by), (self.b2x, self.b2y)] } else { &[(self.bx, self.by)] };
        for &(x0, y0) in balls {
            let (sx, sy) = (2 * x0 - 129, y0 - 44);
            for (r, b) in BALL.iter().enumerate() {
                for x in 0..16 {
                    if ((b[0] | b[1]) >> (15 - x)) & 1 == 0 {
                        continue;
                    }
                    let (px, py) = (sx + x, sy + r as i32);
                    if (0..320).contains(&px) && (0..200).contains(&py) && self.enemy_pix(px, py) != 0 {
                        return true;
                    }
                }
            }
        }
        false
    }
    /// Zitter (both balls get dx,dy from shake_table[Rnd&7]), SoundOn4, enemy gone.
    fn check_coll(&mut self) {
        let s = SHAKE[(self.rnd() & 7) as usize];
        self.bdx = s[0];
        self.bdy = s[1];
        let s = SHAKE[(self.rnd() & 7) as usize];
        self.b2dx = s[0];
        self.b2dy = s[1];
        self.sfx(Snd::Plopp, 15, 2);
        self.en = None;
        self.away = false;
    }
    fn draw_enemy(&mut self) {
        let (Some(e), Some((dt, df))) = (self.en, self.en_data) else { return };
        if e.v == 0 {
            return;
        }
        let a = self.a.clone();
        let h = a.enemy.types[e.t].height;
        let rows: Vec<(i32, i32)> = a.enemy.types[dt].frames[df].iter().take(h).map(|p| (p[0], p[1])).collect();
        self.draw_sprite16(2 * e.h - 129, e.v - 44, &rows, 20);
    }
    fn draw_hole(&mut self) {
        if self.hole_frame < 0 {
            return;
        }
        let a = self.a.clone();
        let f = &a.enemy.hole[self.hole_frame as usize];
        for r in 0..7 {
            for c in 0..48 {
                let i = r * W + 96 + c;
                self.idx[i] = (self.idx[i] & 32) | f[r * 48 + c];
            }
        }
    }

    fn draw_ball_at(&mut self, x: i32, y: i32) {
        let rows: Vec<(i32, i32)> = BALL.iter().map(|b| (b[0], b[1])).collect();
        self.draw_sprite16(2 * x - 129, y - 44, &rows, 16);
    }
    fn print_text(&mut self, s: &str, x: usize, y: usize) {
        for (n, ch) in s.chars().enumerate() {
            for r in 0..10 {
                let b = self.font_row(ch, r);
                for c in 0..8 {
                    if (b >> (7 - c)) & 1 != 0 {
                        self.idx[(y + r) * W + x + n * 8 + c] |= 31;
                    }
                }
            }
        }
    }

    fn compose(&mut self) {
        let a = self.a.clone();
        if self.bricks_dirty {
            self.build_layer();
        }
        self.idx.copy_from_slice(&self.layer);
        self.draw_hud();
        self.draw_hole();
        for r in 0..16 {
            for x in 208..216 {
                self.idx[(175 + r) * W + x] &= 31;
            }
        }
        self.blit(&a.drop.m_r, &a.drop.t_r, 15, 200, 175, self.cur_d0 as usize, 0);
        self.blit(&a.drop.m_l, &a.drop.t_l, 14, 16, 176, self.cur_d0 as usize, 8);
        let lfade_ok = self.phase == Phase::LFade && !self.lv_slide;
        // not in Hell/PreStore: NextLevel rebuilds the screen (Clear, LoadScr, CopyPic), the paddle is drawn again
        // from WaitStart on (game.s), so it does not flicker in during the fade-in
        if matches!(self.phase, Phase::Play | Phase::Slide) || lfade_ok {
            let sl = self.phase == Phase::Slide;
            let x0 = if sl { self.slide_x } else { 32 + self.pad_x };
            let ps = if sl { 4 } else { self.size };
            self.draw_paddle(x0, ps, !sl);
            if self.twoschl && !sl {
                let x2 = 32 + self.pad2(self.pad_x);
                self.draw_paddle(x2, ps, true);
            }
            if self.phase != Phase::LFade {
                // falling bonus
                if self.fall && self.fh != 0 {
                    let fr: Vec<(i32, i32)> = a.bonus[self.fcnt as usize].iter().map(|p| (p[0], p[1])).collect();
                    self.draw_sprite16(2 * self.fh - 129, self.fv - 44, &fr, 28);
                }
                // laser shot
                if self.shot_v != 0 {
                    let rows = [(0x4002, 0), (0xE007, 0), (0xE007, 0), (0x4002, 0), (0, 0)];
                    let (sx, sy) = (2 * self.shot_h - 129, self.shot_v - 44);
                    for (r, &(m, _)) in rows.iter().enumerate() {
                        for x in 0..16 {
                            if (m >> (15 - x)) & 1 == 0 {
                                continue;
                            }
                            let (px, py) = (sx + x, sy + r as i32);
                            if (0..320).contains(&px) && (0..200).contains(&py) {
                                self.idx[py as usize * W + px as usize] = 31;
                            }
                        }
                    }
                }
                self.draw_enemy(); // sprite priority: balls 0/1 over enemy 2 over shot 6 over bonus 7
                self.draw_ball_at(self.bx, self.by);
                if self.twoball {
                    self.draw_ball_at(self.b2x, self.b2y);
                }
            }
        } else if self.phase == Phase::Explode && self.exp_k < 18 {
            let e = &a.explosion[self.exp_k as usize];
            let x0 = 32 + self.exp_x as usize;
            for r in 0..16 {
                for c in 0..48 {
                    let k = r * 48 + c;
                    if e.mask[k] != 0 {
                        let i = (170 + r) * W + x0 + c;
                        if i < self.idx.len() {
                            self.idx[i] = (self.idx[i] & 32) | e.col[k];
                        }
                    }
                }
            }
        }
        // MakeLives: one icon per spare life (max 5) at x=192-16*i, y=192
        for n in 0..self.lives.clamp(0, 5) as usize {
            for r in 0..8 {
                for c in 0..16 {
                    let k = r * 16 + c;
                    if a.icon.mask[k] != 0 {
                        let i = (192 + r) * W + 192 - 16 * n + c;
                        self.idx[i] = (self.idx[i] & 32) | a.icon.col[k];
                    }
                }
            }
        }
        if self.game_paused && self.phase == Phase::Play {
            self.print_text("GAME PAUSED", 80, 150);
        }
    }

    /// Render the current frame into `out` (320x200, 0x00RRGGBB): copper colour changes per line, EHB half bright, fades.
    pub fn render(&mut self, out: &mut [u32]) {
        if self.phase == Phase::CcnBonus {
            return self.render_ccn_bonus(out);
        }
        if self.game_paused {
            self.compose();
        }
        let a = self.a.clone();
        let mut st: Vec<i32> = self.init.to_vec();
        let fading = matches!(self.phase, Phase::Fade | Phase::Black | Phase::LFade | Phase::Hell);
        let f = if self.phase == Phase::Black { 16 } else { self.fade_n };
        if fading {
            for c in st.iter_mut() {
                let r = (((*c >> 8) & 15) - f).max(0);
                let g = (((*c >> 4) & 15) - f).max(0);
                let b = ((*c & 15) - f).max(0);
                *c = (r << 8) | (g << 4) | b;
            }
        }
        let ev = &a.frame.events;
        let mut k = 0usize;
        let rgb = |v: i32, half: bool| -> u32 {
            let (mut r, mut g, mut b) = ((v >> 8) & 15, (v >> 4) & 15, v & 15);
            if half {
                r >>= 1;
                g >>= 1;
                b >>= 1;
            }
            ((r * 17) as u32) << 16 | ((g * 17) as u32) << 8 | (b * 17) as u32
        };
        for y in 0..H {
            while !fading && k < ev.len() && ev[k].line <= y as i32 {
                let e = &ev[k];
                k += 1;
                let mut v = e.val;
                if let Some((t, i)) = &e.tag {
                    v = if t == "c1" { self.c1v[*i] } else { self.c2v[*i] };
                } else if self.pwk[k - 1] > 0 {
                    v = self.pw_col[self.pwk[k - 1] as usize];
                }
                st[e.reg] = v;
            }
            let mut p = [0u32; 32];
            let mut ph = [0u32; 32];
            for i in 0..32 {
                p[i] = rgb(st[i], false);
                ph[i] = rgb(st[i], true);
            }
            for x in 0..W {
                let v = self.idx[y * W + x];
                out[y * W + x] = if v & 32 != 0 { ph[(v & 31) as usize] } else { p[(v & 31) as usize] };
            }
        }
    }
}
