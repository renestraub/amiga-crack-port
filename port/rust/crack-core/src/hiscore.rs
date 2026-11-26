//! Hall of fame (`ListScore`, `DoHiScore`, `GetName` of game.s): port of `port/web/hiscore/index.html`, function by function.
//! Screen 320x200: the list scrolls in a masked 176x160 window of the picture; a new high score lets Herby walk in
//! and chisel the name into the sign.
use crate::assets::HiscoreAssets;
use std::sync::Arc;

pub const W: usize = 320;
pub const H: usize = 200;
const TW: usize = 22; // text page width in bytes (176 px)
const TH: usize = 1700;
/// Mouse pixels per mouse-counter step (same scale as the HTML page).
pub const COUNT_PX: f64 = 2.5;
/// The scrolling list window in the 320x200 picture: x, y, width, height (CopyToPic: 176x160 at 144,13).
pub const LIST_RECT: (f64, f64, f64, f64) = (144.0, 13.0, 176.0, 160.0);
/// Attract display (idle from the menu): closed after 15 s.
pub const ATTRACT_FRAMES: u32 = 750;
const HUA: [(usize, usize, &str); 15] = [
    (1, 0, "--------------------"),
    (1, 12, " SPECIAL THANKS TO"),
    (1, 24, "--------------------"),
    (6, 40, "- CHRIS -"),
    (7, 52, "- SCA -"),
    (6, 64, "- TIGER -"),
    (4, 76, "- BLACK BIRD -"),
    (4, 88, "- CONTROLLER -"),
    (1, 100, "- SIN - ALFI - DAK -"),
    (2, 112, "AND TO ANYONE ELSE "),
    (3, 124, "WHO SUPPORTED ME"),
    (5, 136, "IN ANY WAY."),
    (1, 160, "--------------------"),
    (8, 172, "CRACK"),
    (1, 184, "--------------------"),
];

/// How the hall of fame is opened (HTML: `?score=N`, `?attract=1` or plain).
#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum Mode {
    Browse,
    Attract,
    /// After a game: score in displayed units (game score x 10).
    NewScore(i64),
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum HiResult {
    /// The list was closed (Esc; attract: any key/button or the 15 s timeout).
    Closed { timeout: bool },
    /// The score does not make the list.
    NoEntry,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
pub enum HiKey {
    Char(char),
    Backspace,
    Enter,
    Esc,
    Up,
    Down,
    PageUp,
    PageDown,
    Home,
    End,
    Other,
}

#[derive(Clone, Copy, PartialEq, Eq, Debug)]
enum NPhase {
    Walk,
    Name,
    Wait,
    Jump,
    List,
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Seq {
    S1,
    S2,
    S3,
}

#[derive(Clone, Copy, PartialEq, Eq)]
enum Coord {
    C1,
    C3,
}

struct Bob {
    x: i32,
    y: i32,
    frame: i32,
    delay: i32,
    cnt: i32,
    idx: usize,
    seq: Seq,
    coord: Coord,
    cidx: usize,
    rate: i32,
    rcnt: i32,
    drawn: Option<(i32, i32, i32)>, // x, y, frame as drawn
}

struct Frame {
    idx: Vec<u8>,
    msk: Vec<bool>,
}

/// GetPosition: list position 1..100 for a score (score/10, as stored in the list), 0 = below the list.
pub fn get_position(list: &[(String, i64)], score: i64) -> usize {
    (1..=list.len().min(100)).find(|&d2| list[d2 - 1].1 <= score).unwrap_or(0)
}

/// DoHiScore: does a score (displayed units, game score x 10) make the list? Position 0 or 100 does not,
/// and then the original returns at once: the hall of fame is not shown at all.
pub fn qualifies(list: &[(String, i64)], shown: i64) -> bool {
    let pos = get_position(list, shown.div_euclid(10));
    pos != 0 && pos < 100
}

pub struct Hiscore {
    a: Arc<HiscoreAssets>,
    mode: Mode,
    defaults: Vec<(String, i64)>, // D.entries: the stored list
    entries: Vec<(String, i64)>,
    t: Vec<u8>,
    base0: Vec<u8>,
    base: Vec<u8>,
    cur: Vec<u8>,
    frames: Vec<Frame>,
    img_x: i32,
    extended: bool,
    acc: f64,
    eye2: i32,
    frame: u32,
    closed: bool,
    fixed_scroll: Option<usize>,
    // new high score (N)
    active: bool,
    nphase: NPhase,
    pos: usize,
    score: i64,
    buf: [char; 8],
    ptr: usize,
    cnt: i32,
    cheat: bool,
    bob: Option<Bob>,
    // flow
    result: Option<HiResult>,
    saved: Option<Vec<(String, i64)>>,
    rnd: u32,
    pub blink: bool, // eye blink by random number (off for pixel comparisons)
}

impl Hiscore {
    /// The default list (amiga/data/Datas/Hiscore), used when nothing is stored.
    pub fn default_list(a: &HiscoreAssets) -> &[(String, i64)] {
        &a.data.entries
    }

    /// `stored`: the saved list (100 x (name, score/10)), None = the default list.
    pub fn new(a: Arc<HiscoreAssets>, stored: Option<Vec<(String, i64)>>, mode: Mode, seed: u32) -> Hiscore {
        let defaults = match stored {
            Some(s) if s.len() == 100 => s,
            _ => a.data.entries.clone(),
        };
        let mut base = a.pic.idx.clone();
        let font = &a.data.font;
        // PrintName: the name on the sign (font bytes written into plane 3 of 8x10 cells at x=40,y=41)
        for (n, ch) in " CRACK  ".chars().enumerate() {
            let g = (ch as usize - 32) * 10;
            for r in 0..10 {
                let bt = font[g + r];
                for k in 0..8 {
                    let i = (41 + r) * W + 40 + n * 8 + k;
                    base[i] = (base[i] & 0xF7) | if (bt >> (7 - k)) & 1 != 0 { 8 } else { 0 };
                }
            }
        }
        let bobs = a.bobs;
        let mut frames = Vec::with_capacity(23);
        for f in 0..23 {
            let mut idx = vec![0u8; 64 * 72];
            let mut msk = vec![false; 64 * 72];
            for y in 0..72 {
                for b in 0..8 {
                    let o = f * 3456 + y * 8 + b;
                    let m = bobs[o + 2880];
                    for k in 0..8 {
                        let mut v = 0;
                        for p in 0..5 {
                            v |= ((bobs[o + p * 576] >> (7 - k)) & 1) << p;
                        }
                        idx[y * 64 + b * 8 + k] = v;
                        msk[y * 64 + b * 8 + k] = (m >> (7 - k)) & 1 != 0;
                    }
                }
            }
            frames.push(Frame { idx, msk });
        }
        let mut s = Hiscore {
            entries: defaults.clone(),
            defaults,
            t: vec![0; TW * TH],
            base0: base.clone(),
            base,
            cur: vec![0; W * H],
            frames,
            img_x: 0,
            extended: false,
            acc: 0.0,
            eye2: 0,
            frame: 0,
            closed: false,
            fixed_scroll: None,
            active: false,
            nphase: NPhase::List,
            pos: 0,
            score: 0,
            buf: ['.'; 8],
            ptr: 0,
            cnt: 0,
            cheat: false,
            bob: None,
            result: None,
            saved: None,
            rnd: seed | 1,
            blink: true,
            mode,
            a,
        };
        s.build_text();
        if let Mode::NewScore(shown) = mode {
            s.start_new(shown);
        }
        s.compose();
        s
    }

    pub fn result(&self) -> Option<HiResult> {
        self.result
    }
    /// The list after a name was entered (to be stored, SaveHiScore).
    pub fn take_saved(&mut self) -> Option<Vec<(String, i64)>> {
        self.saved.take()
    }
    /// True when the name AMIGA 88 was entered (Cheat=1).
    pub fn cheat(&self) -> bool {
        self.cheat
    }
    /// Esc closes the hall of fame now (not while Herby walks in, the name is typed or he jumps away; `key`).
    pub fn can_close(&self) -> bool {
        self.mode == Mode::Attract || (!self.closed && !(self.active && self.nphase != NPhase::List))
    }
    pub fn entering_name(&self) -> bool {
        self.active && self.nphase == NPhase::Name
    }

    // ---- Page4: text page; Write_Text / Write_Letter store the 8x10 font bytes
    fn wt(&mut self, col: usize, row: usize, s: &str) {
        for (n, ch) in s.chars().enumerate() {
            let g = (ch as usize).saturating_sub(32) * 10;
            for r in 0..10 {
                let i = (row + r) * TW + col + n;
                if i < self.t.len() {
                    self.t[i] = self.a.data.font.get(g + r).copied().unwrap_or(0);
                }
            }
        }
    }

    fn build_text(&mut self) {
        // ClearPic + WritePic
        self.t.fill(0);
        self.wt(5, 40, "HALL OF FAME");
        for k in 0..99 {
            let row = 70 + 12 * k;
            let (name, score) = self.entries[k].clone();
            self.wt(2, row, &format!("{:02}", k + 1));
            self.wt(5, row, &name);
            let sc = format!("{score:05}");
            self.wt(14, row, &format!("{}0", &sc[sc.len() - 5..]));
        }
        for (c, r, s) in HUA {
            self.wt(c, 1400 + r, s);
        }
    }

    fn scroll_rows(&self) -> usize {
        // ListcNT2 = imgX*66 bytes (= 3 rows per count), limited to $6408 (or $81f0 with the HELP key)
        if let Some(f) = self.fixed_scroll {
            return f;
        }
        let bytes = (self.img_x * 66).min(if self.extended { 0x81f0 } else { 0x6408 });
        bytes as usize / TW
    }

    fn move_list(&mut self, d: i32) {
        self.img_x = (self.img_x + d).clamp(0, 510);
    }

    fn compose(&mut self) {
        self.cur.copy_from_slice(&self.base);
        let sr = self.scroll_rows();
        let mask = &self.a.data.mask;
        // CopyToPic: planes 3+4 of the 176x160 window := mask ? text : picture
        for y in 0..160 {
            for b in 0..TW {
                let m = mask[y * TW + b];
                if m == 0 {
                    continue;
                }
                let t = self.t[(sr + y) * TW + b];
                for k in 0..8 {
                    if (m >> (7 - k)) & 1 != 0 {
                        let i = (LIST_RECT.1 as usize + y) * W + LIST_RECT.0 as usize + b * 8 + k;
                        self.cur[i] = (self.cur[i] & 7) | if (t >> (7 - k)) & 1 != 0 { 24 } else { 0 };
                    }
                }
            }
        }
        if self.active && self.nphase != NPhase::List {
            self.new_overlay();
        }
        if self.eye2 > 0 {
            for y in 25..29 {
                for x in 72..80 {
                    self.cur[y * W + x] = 12; // CloseEye: planes 2+3 set, others clear
                }
            }
        }
    }

    fn print_name(&mut self) {
        // PrintName: 8 font cells into plane 3 at x=40,y=41 (Page1 +1981)
        for n in 0..8 {
            let g = (self.buf[n] as usize - 32) * 10;
            for r in 0..10 {
                let bt = self.a.data.font[g + r];
                for k in 0..8 {
                    let i = (41 + r) * W + 40 + n * 8 + k;
                    self.base[i] = (self.base[i] & 0xF7) | if (bt >> (7 - k)) & 1 != 0 { 8 } else { 0 };
                }
            }
        }
    }

    fn new_overlay(&mut self) {
        // DrawBobs step 2: plane 3 of the sign (10 rows, x=32..111) copied to planes 3+4 of the new list row (x=176, y=83)
        for r in 0..10 {
            for x in 0..80 {
                let b = (self.base[(41 + r) * W + 32 + x] >> 3) & 1;
                let i = (83 + r) * W + 176 + x;
                self.cur[i] = (self.cur[i] & 7) | if b != 0 { 24 } else { 0 };
            }
        }
        let Some(Some((dx, dy, df))) = self.bob.as_ref().map(|b| b.drawn) else { return };
        if df < 0 {
            return; // frame -2 = nothing drawn
        }
        let f = &self.frames[df as usize];
        // cookie cut over all 5 planes; 4 words wide, shift = x&15 (right edge clipped)
        for y in 0..72 {
            let py = dy + y;
            if !(0..H as i32).contains(&py) {
                continue;
            }
            for c in 0..64 - (dx & 15) {
                let sx = dx + c - 64;
                if !(0..W as i32).contains(&sx) {
                    continue;
                }
                let o = (y * 64 + c) as usize;
                if f.msk[o] {
                    self.cur[py as usize * W + sx as usize] = f.idx[o];
                }
            }
        }
    }

    fn seq(&self, s: Seq) -> &[i32] {
        match s {
            Seq::S1 => &self.a.anim.seq1,
            Seq::S2 => &self.a.anim.seq2,
            Seq::S3 => &self.a.anim.seq3,
        }
    }

    fn draw_bobs(&mut self) {
        // DrawBobs (draw + animation step)
        let Some(mut b) = self.bob.take() else { return };
        b.drawn = Some((b.x, b.y, b.frame));
        b.cnt += 1;
        if b.cnt == b.delay {
            b.cnt = 0;
            loop {
                let w = self.seq(b.seq).get(b.idx).copied();
                match w {
                    None | Some(-3) => break,
                    Some(-1) => b.idx = 0,
                    Some(v) => {
                        b.frame = v;
                        b.idx += 1;
                        break;
                    }
                }
            }
        }
        self.bob = Some(b);
    }

    fn move_bobs(&mut self) {
        // MoveBobs: 1 px/frame towards the next AnimCoord entry
        let Some(mut b) = self.bob.take() else { return };
        b.rcnt += 1;
        if b.rcnt == b.rate {
            b.rcnt = 0;
            let coord = match b.coord {
                Coord::C1 => &self.a.anim.coord1,
                Coord::C3 => &self.a.anim.coord3,
            };
            if let Some(c) = coord.get(b.cidx) {
                if !(c[0] == 0 && c[1] == 0) {
                    if c[0] == -2 {
                        b.x = c[1];
                        b.y = c[2];
                        b.cidx += 1;
                    } else {
                        let (d0, d1, d2, d3) = (b.x, b.y, c[0], c[1]);
                        if d0 == d2 && d1 == d3 {
                            b.cidx += 1;
                        }
                        if d0 != d2 {
                            b.x += if d2 > d0 { 1 } else { -1 };
                        }
                        if d1 != d3 {
                            b.y += if d3 > d1 { 1 } else { -1 };
                        }
                    }
                }
            }
        }
        self.bob = Some(b);
    }

    fn start_new(&mut self, shown: i64) {
        let score = shown.div_euclid(10); // list stores score/10 (displayed as 5 digits + '0')
        self.entries = self.defaults.clone();
        let pos = get_position(&self.entries, score);
        if pos == 0 || pos >= 100 {
            self.active = false;
            self.closed = false;
            self.result = Some(HiResult::NoEntry);
            self.fixed_scroll = None;
            self.base.copy_from_slice(&self.base0);
            self.build_text();
            self.img_x = 0;
            return;
        }
        self.active = true;
        self.pos = pos;
        self.score = score;
        self.nphase = NPhase::Walk;
        self.buf = ['.'; 8];
        self.ptr = 0;
        self.cheat = false;
        for k in (pos..=98).rev() {
            self.entries[k] = self.entries[k - 1].clone(); // InsertScore
        }
        self.entries[pos - 1] = ("........".to_string(), score);
        self.build_text();
        self.wt(5, 58 + pos * 12, "        "); // LoadAll: OverWrite blanks the name of the new row
        self.fixed_scroll = Some((pos - 1) * 12); // ListcNT=(pos-1)*22*12
        self.closed = false;
        self.extended = false;
        self.base.copy_from_slice(&self.base0);
        self.print_name();
        self.bob = Some(Bob { x: 0, y: 64, frame: 0, delay: 4, cnt: 0, idx: 0, seq: Seq::S1, coord: Coord::C1, cidx: 0, rate: 1, rcnt: 0, drawn: None });
        self.eye2 = 0;
    }

    fn new_tick(&mut self) {
        if self.nphase != NPhase::List {
            self.draw_bobs(); // HiscoreInt: DrawBobs, MoveBobs
            self.move_bobs();
        }
        match self.nphase {
            NPhase::Walk if self.bob.as_ref().is_some_and(|b| b.x == 244) => self.nphase = NPhase::Name, // wait for Herby, then GetName
            NPhase::Wait => {
                self.cnt -= 1;
                if self.cnt < 0 {
                    if let Some(b) = &mut self.bob {
                        b.cnt = 0;
                        b.idx = 0;
                        b.seq = Seq::S3;
                        b.coord = Coord::C3;
                        b.cidx = 0;
                    }
                    self.nphase = NPhase::Jump;
                    self.cnt = 76;
                }
            }
            NPhase::Jump => {
                self.cnt -= 1;
                if self.cnt < 0 {
                    // ListScore (NoPrint): list at the new position
                    self.nphase = NPhase::List;
                    self.fixed_scroll = None;
                    self.img_x = (self.pos as i32 - 1) * 4;
                    self.build_text();
                }
            }
            _ => {}
        }
    }

    fn name_key(&mut self, k: HiKey) -> bool {
        enum V {
            Del,
            End,
            C(char),
        }
        let v = match k {
            HiKey::Backspace => V::Del,
            HiKey::Enter => V::End,
            HiKey::Char(c) => {
                let c = c.to_ascii_uppercase();
                if c.is_ascii_uppercase() || c.is_ascii_digit() || matches!(c, '-' | '=' | ' ' | '?') {
                    V::C(c)
                } else if c == '.' || c == ',' {
                    V::C('.')
                } else if c == '/' {
                    V::C('?')
                } else {
                    return false;
                }
            }
            _ => return false,
        };
        if let Some(b) = &mut self.bob {
            b.seq = Seq::S2; // typing: Herby chisels (AnimSeq2)
        }
        match v {
            V::Del => {
                if self.ptr > 0 {
                    self.ptr -= 1;
                    self.buf[self.ptr] = ','; // original writes ',' (44) over the deleted char
                }
            }
            V::End => self.end_enter(),
            V::C(c) => {
                if self.ptr < 8 {
                    self.buf[self.ptr] = c;
                    self.ptr += 1;
                }
            }
        }
        self.print_name();
        true
    }

    fn end_enter(&mut self) {
        let mut nm: String = self.buf.iter().collect();
        if nm == "AMIGA 88" {
            nm = " CRACK  ".to_string(); // EndEnter: cheat name
            self.buf = [' ', 'C', 'R', 'A', 'C', 'K', ' ', ' '];
            self.cheat = true;
        }
        self.entries[self.pos - 1].0 = nm;
        self.defaults = self.entries.clone(); // saveHi
        self.saved = Some(self.entries.clone());
        self.build_text();
        self.wt(5, 58 + self.pos * 12, "        "); // the list row stays blank until ListScore rewrites it
        self.nphase = NPhase::Wait;
        self.cnt = 50; // 51 frames, then DrawEye + AnimSeq3
    }

    fn close(&mut self, timeout: bool) {
        if self.result.is_none() {
            self.closed = true;
            self.result = Some(HiResult::Closed { timeout });
        }
    }

    /// Key press (no auto repeat).
    pub fn key(&mut self, k: HiKey) {
        if self.mode == Mode::Attract {
            self.close(false); // a key or mouse button ends the attract display at once
            return;
        }
        if self.active && self.nphase == NPhase::Name {
            self.name_key(k);
            return;
        }
        if self.active && self.nphase != NPhase::List {
            return;
        }
        if self.closed {
            return;
        }
        match k {
            HiKey::Esc => self.close(false),
            HiKey::Down => self.move_list(2),
            HiKey::Up => self.move_list(-2),
            HiKey::PageDown => self.move_list(13),
            HiKey::PageUp => self.move_list(-13),
            HiKey::Home => self.img_x = 0,
            HiKey::End => self.img_x = 510,
            HiKey::Char('h') | HiKey::Char('H') => self.extended = !self.extended, // HELP: hidden credits
            _ => {}
        }
    }

    pub fn mouse_down(&mut self) {
        if self.mode == Mode::Attract {
            self.close(false);
        }
    }

    /// Vertical mouse movement in pixels (JOY0DAT vertical counter, 1 count = 3 rows).
    pub fn mouse_motion(&mut self, dy: f64) {
        self.scroll_counts(dy / COUNT_PX);
    }
    /// Touch drag by `dy` lores pixels (positive = finger moves down): the list follows the finger
    /// (1 count = 3 rows, finger up = later entries).
    pub fn drag(&mut self, dy: f64) {
        self.scroll_counts(-dy / 3.0);
    }
    /// Scroll position (counts, 0 = top of the list), for tests.
    #[doc(hidden)]
    pub fn list_pos(&self) -> i32 {
        self.img_x
    }
    /// Wheel, in browser `deltaY` pixels (positive = down).
    pub fn wheel(&mut self, dy: f64) {
        self.scroll_counts(dy / 40.0);
    }
    fn scroll_counts(&mut self, c: f64) {
        if self.closed {
            return;
        }
        self.acc += c;
        let n = self.acc.trunc();
        if n != 0.0 {
            self.acc -= n;
            self.move_list(n as i32);
        }
    }

    /// One 50 Hz frame (HiscoreInt).
    pub fn step(&mut self) {
        self.frame += 1;
        if self.active {
            self.new_tick();
        }
        // Herby blinks: eye2 counts down; new blink when Rnd = 0
        if self.eye2 > 0 {
            self.eye2 -= 1;
        } else if self.blink {
            self.rnd = self.rnd.wrapping_mul(1664525).wrapping_add(1013904223);
            if self.rnd >> 24 == 0 {
                self.eye2 = 5;
            }
        }
        if self.mode == Mode::Attract && self.frame >= ATTRACT_FRAMES {
            self.close(true);
        }
        self.compose();
    }

    /// Render into `out` (320x200, 0x00RRGGBB): copper colour changes per line.
    pub fn render(&self, out: &mut [u32]) {
        let d = &self.a.data;
        let mut st = d.init.clone();
        let rgb = |c: i32| (((c >> 8) & 15) as u32 * 17) << 16 | (((c >> 4) & 15) as u32 * 17) << 8 | (c & 15) as u32 * 17;
        let mut k = 0;
        for y in 0..H {
            while k < d.events.len() && d.events[k].y <= y as i32 {
                st[d.events[k].reg] = d.events[k].val;
                k += 1;
            }
            let p: Vec<u32> = st.iter().map(|&c| rgb(c)).collect();
            for x in 0..W {
                out[y * W + x] = p[self.cur[y * W + x] as usize & 31];
            }
        }
    }
}
