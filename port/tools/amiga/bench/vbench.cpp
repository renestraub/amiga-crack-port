// The frame-time bench of the Amiga version (make amiga-bench): runs build/amiga/crack_bench.adf (BENCH build: the
// paddle steered by the program, the time measurement on) in the vAmiga core on an A500 (Kickstart 1.3, OCS Agnus,
// 512 KB chip RAM), frame by frame, and reads the timing colours of game.c from the picture: COLOR00 is red while the
// screen is drawn (from line 245) and green while the logic runs. Per raster line the colour of a border column is
// taken from the emulator's picture (monitor palette RGB: the Amiga colours unchanged); the copper sets colour 0 at the
// top of every frame, so only the switches to red and to green count:
//   drawing      = first green line - first red line   (must end before the picture starts: 313 - 245 + 44 = 112)
//   whole frame  = end of the green - first red line    (must stay below 313, else a frame is lost)
// The picture has no lines in the vertical blank (and the copper resets colour 0 at the top), so a colour switch there
// is seen only at the first visible line: a drawing that ends in the blank is measured too long. Exact: the beam
// stamps of game.c (the position at the end of each section, read from memory after every frame) give the drawing
// and its sections; the colours give the whole frame (its end lies in the picture).
// Writes <out>/frames.csv (frame, drawing, whole: colours; rubble: the effect of a cleared row ran), <out>/sections.csv (stamps: colour clocks per section,
// balls drawn)
// and <out>/worst<k>.ppm (the pictures of the slowest drawings) and prints a summary.
//   vbench <kick13.rom> <disk.adf> <frames> <out dir> [f1,f2,...]   (optional: <out>/snap<f>.ppm of these frames)
//   environment VBENCH_CLICK=f1,f2,...: a left mouse click at these frames (e.g. the normal disk into the menu)
#include "VAmiga.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <string>
#include <thread>
#include <vector>

using namespace vamiga;

static const int LIMIT = 313 - 245 + 44;   // lines from the start of the drawing to the first picture line
static const isize COLUMN = 260;           // texel column in the left border (left of the playing field)

// the colours of the drawing (game.c, SECTION in the BENCH build); red starts the drawing
static const int NCOL = 7;
static const u16 SEC_COL[NCOL] = {0xf00, 0xf0f, 0x00f, 0xff0, 0x0ff, 0xf80, 0x888};
// the sections of the drawing: beam stamps of game.c (STAMP / bench_publish), VPOSR:VHPOSR longs at $1C4, counter $1C0
static const int NSEC = 10;   // sprites and colours: in the logic phase since the double copper list (update_copper)
static const char *const SEC_NAME[NSEC] = {"put back under the balls", "bricks", "paddle / explosion restores",
                                           "hole", "drops", "pause, explosion", "save under the balls, shadows",
                                           "paddles", "balls", "lives, HUD"};
static const int CLK = 227, FRAME_CLK = 313 * 227;   // colour clocks per line / per frame

struct Sample { long frame; int draw, whole; };
struct Stamps { long frame; int sec[NSEC]; int balls, start; };   // colour clocks per section, balls drawn ($1F0 low
// word), the drawing's start line ($1F0 high word, v2 2026-12-25; 245 on an older disk)
static int limit_of(int start) { return 313 - start + 44; }   // lines from the drawing's start to the first picture line
struct Worst { int draw; long frame; std::vector<u32> tex; };

static void process(const void *, Message, std::exception_ptr) {}

static char kind(u32 c, int *sec)   // ABGR in memory: R in the low byte; palette RGB: the 4-bit values * 16
{
    u16 c12 = (u16)((((c & 0xff) >> 4) << 8) | ((((c >> 8) & 0xff) >> 4) << 4) | (((c >> 16) & 0xff) >> 4));
    if (c12 == 0x0f0) return 'G';
    for (int k = 0; k < NCOL; k++) if (c12 == SEC_COL[k]) { *sec = k; return k == 0 ? 'R' : 'S'; }
    return '.';
}

static void save_ppm(const std::string &name, const std::vector<u32> &t)
{
    FILE *o = std::fopen(name.c_str(), "wb");
    if (!o) return;
    std::fprintf(o, "P6 %ld %ld 255\n", (long)Tex::width, (long)Tex::height);
    for (u32 c : t) { unsigned char px[3] = {(unsigned char)c, (unsigned char)(c >> 8), (unsigned char)(c >> 16)}; std::fwrite(px, 1, 3, o); }
    std::fclose(o);
}

constexpr int NLOG = 6;   // the parts of the logic phase (game.c bench_parts)
static const char *const LOG_NAME[NLOG] = {"input", "catch-up step", "cg_step", "rubble lists (+ test load)", "sound, background load", "copper: colours, sprites"};
struct Logic { long frame; int part[NLOG]; int phase, rub; int sum() const { int t = 0; for (int p : part) t += p; return t; } };

int main(int argc, char **argv)
{
    if (argc != 5 && argc != 6) {
        std::fprintf(stderr, "usage: vbench <kick13.rom> <disk.adf> <frames> <out dir> [f1,f2,...]\n");
        return 1;
    }
    std::vector<long> snaps, clicks;
    auto frame_list = [](const char *p, std::vector<long> &l) {   // "f1,f2,..."
        while (p && *p) {
            char *e;
            l.push_back(std::strtol(p, &e, 10));
            p = *e ? e + 1 : e;
        }
    };
    frame_list(argc == 6 ? argv[5] : "", snaps);
    frame_list(std::getenv("VBENCH_CLICK"), clicks);   // left mouse button pressed at these frames, released 2 later
                                                       // (e.g. past the intros of the normal disk into the menu)
    long frames = std::atol(argv[3]);
    std::string out = argv[4];
    VAmiga v;
    v.launch(nullptr, process);
    v.mem.loadRom(argv[1]);
    v.set(Opt::AGNUS_REVISION, (i64)AgnusRevision::OCS);
    v.set(Opt::MEM_CHIP_RAM, (i64)512);
    v.set(Opt::MON_PALETTE, (i64)Palette::RGB);
    v.set(Opt::AMIGA_WARP_MODE, (i64)Warp::ALWAYS);
    v.set(Opt::DENISE_FRAME_SKIPPING, (i64)0);   // a new picture every frame in warp (default 16: every 17th), for the
                                                 // colour measurement, worst*.ppm and SNAP=
    v.df0.insert(argv[2], false);
    v.powerOn();

    std::vector<Sample> s;
    std::vector<Stamps> st;
    std::vector<Logic> lg;
    std::vector<int> rub((size_t)frames, -1);   // per frame: the rubble effect ($238 of game.c, marker $234): 1 running, 0 not, -1 unknown
    std::vector<Worst> worst;
    std::vector<u32> tex((size_t)(Tex::width * Tex::height));
    long line = 0, red = -1, green = -1, last_cnt_f = -100, bad_stamps = 0, lost_stamps = 0;
    int draw = 0;
    u32 cnt = 0, rub_h = 0, lcnt = 0;
    char prev = '.';
    auto rd32 = [&](u32 a) { return (u32)v.mem.debugger.spypeek16(Accessor::CPU, a) << 16 | v.mem.debugger.spypeek16(Accessor::CPU, a + 2); };
    // VPOSR:VHPOSR -> colour clocks since line 0. Two races at a line change, seen in the stamps: at h = 0 / 1 the line
    // count still shows the line before (line 272 h $89, then line 272 h 0), so h <= 1 belongs to the next line; and
    // the long read takes VPOSR (V8) before VHPOSR, so at line 255 -> 256 (or 312 -> 0) V8 can be the old one (line 0
    // h 3 instead of line 256 h 3): resolved by after().
    auto clk = [](u32 p) {
        int v = (int)(((p >> 16) & 1) << 8 | ((p >> 8) & 0xff)), h = (int)(p & 0xff);
        return (h <= 1 ? v + 1 : v) * CLK + h;
    };
    // The stamp p read after prevc: with V8 the other way if that gives the smaller interval, but only where the race can
    // happen (just after the change to line 256 or 0). Anywhere else the other reading is 57 lines too short (313 - 256)
    // for every interval over 57 lines.
    auto after = [&clk](u32 p, int prevc) {
        const int t = clk(p);
        if ((p & 0xff00) != 0 || (p & 0xff) >= 16) return t;
        const int t2 = clk(p ^ 0x10000);
        return (t2 - prevc + FRAME_CLK) % FRAME_CLK < (t - prevc + FRAME_CLK) % FRAME_CLK ? t2 : t;
    };
    auto t0 = std::chrono::steady_clock::now();
    for (long f = 0; f < frames; f++) {
        for (long c : clicks) {
            if (f == c) v.controlPort1.mouse.trigger(GamePadAction::PRESS_LEFT);
            if (f == c + 2) v.controlPort1.mouse.trigger(GamePadAction::RELEASE_LEFT);
        }
        v.finishFrame();
        while (!v.isPaused()) std::this_thread::sleep_for(std::chrono::microseconds(20));
        {   // new sets of stamps. A drawing over 68 lines (245 .. 313) ends after the frame boundary: nothing new in one
            // frame, then often two sets in the next. game.c keeps the last two sets in two slots (counter even: $1C4,
            // odd: $204; marker $1F8); a disk from before 2026-12-20 has one slot, its late sets are lost (counted).
            // A longer gap is a level change / boot: left out.
            u32 c = rd32(0x1c0);
            if (c != cnt) {
                const bool ring = rd32(0x1f8) == 0xBE4C0002u;
                const long gap = f - last_cnt_f;
                const u32 n = c - cnt;
                if (gap <= 2 && n <= 2) {
                    if (n == 2 && !ring) lost_stamps++;
                    for (u32 q = ring ? n : 1; q-- > 0;) {   // the older set first
                        const u32 a = ring && ((c - q) & 1) ? 0x204 : 0x1c4;
                        const u32 bw = rd32(a + 0x2c);   // balls: 0 on a disk from before 2026-12-10
                        Stamps x{f - (long)q, {0}, (int)(bw & 0xffff), bw >> 16 ? (int)(bw >> 16) : 245};
                        int prevc = clk(rd32(a)), ok = 1, tot = 0;
                        for (int k = 0; k < NSEC; k++) {
                            u32 p = rd32(a + 4 + 4 * (u32)k);
                            const int t = after(p, prevc);
                            x.sec[k] = (t - prevc + FRAME_CLK) % FRAME_CLK;
                            if (x.sec[k] > FRAME_CLK / 2) ok = 0;   // a stamp read while the line count changed (V8 / VHPOSR)
                            tot += x.sec[k];
                            prevc = t;
                        }
                        // the first set after an empty frame is a late one: shorter than 60 lines = wrapped (over a frame long)
                        if (gap == 2 && q == n - 1 && tot < 60 * CLK) ok = 0;
                        if (ok) st.push_back(x); else bad_stamps++;
                    }
                }
                cnt = c;
                last_cnt_f = f;
            }
        }
        if (rd32(0x110) == 0xBE4C0009u && rd32(0x114) != lcnt) {   // the parts of the logic (game.c bench_parts)
            Logic x{f, {0}, 0, 0};
            int prevc = clk(rd32(0x118));
            lcnt = rd32(0x114);
            for (int k = 0; k < NLOG; k++) {
                const u32 p = rd32(0x11c + 4 * (u32)k);
                const int t = after(p, prevc);
                x.part[k] = (t - prevc + FRAME_CLK) % FRAME_CLK;
                prevc = t;
            }
            x.phase = v.mem.debugger.spypeek16(Accessor::CPU, 0x134);
            x.rub = v.mem.debugger.spypeek16(Accessor::CPU, 0x136);
            lg.push_back(x);
        }
        if (rd32(0x234) == 0xBE4C0006u) rub[(size_t)f] = (rd32(0x238) >> 16) & 1;
        v.videoPort.lockTexture();
        const u32 *t = v.videoPort.getTexture();
        std::copy(t, t + Tex::width * Tex::height, tex.begin());
        v.videoPort.unlockTexture();
        if (rd32(0x240) == 0xBE4C0003u && rd32(0x244) < 2) {   // RUBBLE: pictures of the first run in the open field / over bricks
            const u32 h = rd32(0x34c);
            if (h && h != rub_h && h % 6 == 0) save_ppm(out + "/rubble" + std::to_string(rd32(0x244)) + "_" + std::to_string(h) + ".ppm", tex);
            rub_h = h;
        }
        if (std::find(snaps.begin(), snaps.end(), f) != snaps.end()) save_ppm(out + "/snap" + std::to_string(f) + ".ppm", tex);
        for (isize y = 0; y < Tex::height; y++, line++) {
            int sk = -1;
            char k = kind(tex[(size_t)(y * Tex::width + COLUMN)], &sk);
            if (k == 'R' && prev != 'R' && prev != 'S') { red = line; green = -1; }
            if (k == 'G' && prev != 'G' && red >= 0 && green < 0 && line - red > 313) red = -1;   // red without green
                // in its frame (a level change: no logic colour), now seen since every frame is a new picture: no sample
            if (k == 'G' && prev != 'G' && red >= 0 && green < 0) {
                green = line; draw = (int)(green - red);
                if (worst.size() < 3 || draw > worst.back().draw) {   // keep the 3 slowest drawings
                    worst.push_back({draw, f, tex});
                    std::sort(worst.begin(), worst.end(), [](const Worst &a, const Worst &b) { return a.draw > b.draw; });
                    if (worst.size() > 3) worst.pop_back();
                }
            } else if (k != 'G' && prev == 'G' && red >= 0 && green >= 0) {
                s.push_back(Sample{f, draw, (int)(line - red)});
                red = green = -1;
            }
            prev = k;
        }
    }
    double secs = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
    {   // the micro benchmark of game.c (bench_micro): longs at $180, colour clocks for 5 calls each (227 per line)
        if (rd32(0x180) == 0xBE4C0001u) {
            static const char *const N[8] = {"nothing (loop + measurement)", "BWAIT alone", "1 blit of 1 word (clear6)",
                                             "restore 8 x 4 words, all planes", "paddle_blit 8 x 4 words + shadow",
                                             "update_colours (no palette change)", "cycle_values",
                                             "HUD score field +10 points"};
            std::printf("micro benchmark (per call, colour clocks / raster lines; each item in the border):\n");
            for (int k = 0; k < 8; k++) {
                int32_t raw = (int32_t)rd32(0x184 + 4 * k);   // the beam position wraps at the end of the frame
                double c = (raw < 0 ? raw + FRAME_CLK : raw) / 5.0;
                std::printf("  %-36s %7.0f / %5.2f\n", N[k], c, c / 227.0);
            }
        }
    }
    if (rd32(0x240) == 0xBE4C0003u) {   // RUBBLE: the log of game.c (rub_timed)
        double mx = 0; int over_r = 0;
        std::printf("falling rubble (item 39): %u runs; the slowest drawing per frame of the effect (raster lines, limit %d):\n", rd32(0x244), LIMIT);
        for (u32 h = 0; h < 64; h++) {
            const u32 x = rd32(0x248 + 4 * h);
            if (!x) continue;
            const double l = (x & 0xffff) / (double)CLK;
            mx = std::max(mx, l); over_r += l > LIMIT;
            std::printf("  frame %2u: %5.1f  (%2u pieces moved, %2u in the air; logic %5.1f)\n", h, l, x >> 24, (x >> 16) & 0xff,
                        ((rd32(0x360 + (2 * h & ~3u)) >> (h & 1 ? 0 : 16)) & 0xffff) / (double)CLK);
        }
        std::printf("  slowest %.1f lines, frames over the limit: %d; the logic (cg_step and the lists): at most %.1f lines\n", mx, over_r, rd32(0x348) / (double)CLK);
    }
    if (rd32(0x3e0) == 0xBE4C0004u && rd32(0x3e4)) {   // the logic time of game.c (bench_logic), raster lines from line()
        const u32 n = rd32(0x3e4);
        std::printf("logic (whole frame less the drawing, from game.c's line(); %u frames): average %.1f, max %u; "
                    "logic >= 150 lines: %u frames; whole frame max %u, >= 250 lines: %u frames, >= 313 (a frame lost): %u frames\n",
                    n, rd32(0x3e8) / (double)n, rd32(0x3ec), rd32(0x3f8), rd32(0x3f0), rd32(0x3fc), rd32(0x3f4));
    }
    if (!lg.empty()) {   // the parts of the logic, and the slowest frames (phase: cg_game.h CG_PLAY ..)
        std::printf("parts of the logic (%zu frames; raster lines average / max):\n", lg.size());
        for (int k = 0; k < NLOG; k++) {
            double sum = 0; int mx = 0;
            for (auto &x : lg) { sum += x.part[k]; mx = std::max(mx, x.part[k]); }
            std::printf("  %-28s %6.1f / %.0f\n", LOG_NAME[k], sum / (double)lg.size() / CLK, (double)mx / CLK);
        }
        std::vector<Logic> w = lg;
        std::sort(w.begin(), w.end(), [](const Logic &a, const Logic &b) { return a.sum() > b.sum(); });
        std::printf("slowest logic frames (frame: total = the parts in that order; phase, rubble):\n");
        for (size_t i = 0; i < w.size() && i < 12; i++) {
            std::printf("  %6ld: %5.1f =", w[i].frame, (double)w[i].sum() / CLK);
            for (int p : w[i].part) std::printf(" %5.1f", (double)p / CLK);
            std::printf("   phase %d%s\n", w[i].phase, w[i].rub ? ", rubble" : "");
        }
        if (FILE *o = std::fopen((out + "/logic.csv").c_str(), "w")) {   // colour clocks
            std::fprintf(o, "frame,input,catchup,step,rubble,sound,copper,phase,rub\n");
            for (auto &x : lg) {
                std::fprintf(o, "%ld", x.frame);
                for (int p : x.part) std::fprintf(o, ",%d", p);
                std::fprintf(o, ",%d,%d\n", x.phase, x.rub);
            }
            std::fclose(o);
        }
    }
    if (lost_stamps) std::printf("WARNING: %ld long drawings lost (an old bench disk with one stamp slot): its 95 %% / 99 %% / over values are too low\n", lost_stamps);
    // counters of game.c (BENCH): $1B8 frames with all three balls drawn, $1BC palette rebuilds
    std::printf("frames with all three balls drawn: %u; palette rebuilds: %u\n", rd32(0x1b8),
                rd32(0x1bc));
    if (rd32(0x234) == 0xBE4C0006u)   // game.c bench_publish / bench_catchup
        std::printf("frames with the rubble effect of a cleared row: %u; catch-up steps run: %u, overruns in play without one (rubble, right after one): %u\n",
                    rd32(0x23c), rd32(0x1f4), rd32(0x1fc));
    if (rd32(0x1a8) == 0xBE4C0005u)   // LASER: $1AC shots fired, $1B0 / $1B4 frames with 2 / 3 laser shots in flight
        std::printf("laser: %u shots fired; frames with 2 shots in flight: %u, with 3: %u\n", rd32(0x1ac), rd32(0x1b0), rd32(0x1b4));
    if (rd32(0x1a8) == 0xBE4C0007u)   // ENEMY: $1AC frames with two enemies out, $1B0 with a wide one, $1B4 scaffold drawings
        std::printf("enemies: frames with two out: %u, with a wide one: %u; scaffold drawn %u times\n", rd32(0x1ac), rd32(0x1b0), rd32(0x1b4));
    {   // the stack's high-water mark (memmap.h MEM_STACK $600..$1000, filled with $A5A5A5A5 by boot.s): the lowest long
        // no longer $A5A5A5A5 (review guide A10)
        u32 a = 0x600;
        while (a < 0x1000 && rd32(a) == 0xA5A5A5A5u) a += 4;
        std::printf("stack: %u of %u bytes used (high-water mark $%X)\n", 0x1000 - a, 0x1000 - 0x600, a);
    }
    v.halt();

    FILE *csv = std::fopen((out + "/frames.csv").c_str(), "w");
    if (csv) {
        std::fprintf(csv, "frame,drawing,whole,rubble\n");   // rubble: the effect of a cleared row ran in that frame (-1: an older disk)
        for (auto &x : s) std::fprintf(csv, "%ld,%d,%d,%d\n", x.frame, x.draw, x.whole, x.frame >= 0 && x.frame < frames ? rub[(size_t)x.frame] : -1);
        std::fclose(csv);
    }
    csv = std::fopen((out + "/sections.csv").c_str(), "w");   // colour clocks per section (227 per raster line)
    if (csv) {
        std::fprintf(csv, "frame,total");
        for (int k = 0; k < NSEC; k++) std::fprintf(csv, ",s%d", k);
        std::fprintf(csv, ",balls,start\n");
        for (auto &x : st) {
            int tot = 0;
            for (int k = 0; k < NSEC; k++) tot += x.sec[k];
            std::fprintf(csv, "%ld,%d", x.frame, tot);
            for (int k = 0; k < NSEC; k++) std::fprintf(csv, ",%d", x.sec[k]);
            std::fprintf(csv, ",%d,%d\n", x.balls, x.start);
        }
        std::fclose(csv);
    }
    for (size_t k = 0; k < worst.size(); k++) save_ppm(out + "/worst" + std::to_string(k + 1) + ".ppm", worst[k].tex);

    std::printf("%ld frames emulated in %.1f s; %zu frames measured (the game, after boot)\n", frames, secs, s.size());
    if (s.empty()) { std::printf("no timing colours found: is it the BENCH disk?\n"); return 1; }
    std::vector<int> d, w;
    for (auto &x : s) { d.push_back(x.draw); w.push_back(x.whole); }
    std::sort(d.begin(), d.end()); std::sort(w.begin(), w.end());
    auto pct = [](const std::vector<int> &a, double p) { return a[std::min(a.size() - 1, (size_t)(p * (double)a.size()))]; };
    double dm = 0, wm = 0;
    for (int x : d) dm += x;
    for (int x : w) wm += x;
    long over = std::count_if(s.begin(), s.end(), [](const Sample &x) { return x.draw > LIMIT; });
    long lost = std::count_if(s.begin(), s.end(), [](const Sample &x) { return x.whole > 313; });
    {   // the drawing and its sections (beam stamps) over the frames with a normal drawing (no level change / disk load)
        long n = (long)st.size();
        double sum[NSEC] = {0}, tsum = 0;
        int mx[NSEC] = {0};
        std::vector<int> tot;
        long ov = 0, early = 0;   // over the frame's own limit (its start line); frames started early (before 245)
        for (auto &x : st) {
            int t = 0;
            for (int k = 0; k < NSEC; k++) { sum[k] += x.sec[k]; mx[k] = std::max(mx[k], x.sec[k]); t += x.sec[k]; }
            tot.push_back(t);
            tsum += t;
            ov += t > limit_of(x.start) * CLK;
            early += x.start < 245;
        }
        std::sort(tot.begin(), tot.end());
        if (n) {
            auto ln = [&](double p) { return (double)pct(tot, p) / CLK; };
            std::printf("drawing (beam stamps, %ld frames without a level change, %ld stamp sets dropped; raster lines):\n"
                        "  average %.1f, median %.1f, 95%% %.1f, 99%% %.1f, max %.1f; over its limit: %ld (%.2f %%)\n"
                        "  started early (line < 245, limit > %d): %ld frames (%.1f %%)\n",
                        n, bad_stamps, tsum / (double)n / CLK, ln(0.5), ln(0.95), ln(0.99), (double)tot.back() / CLK,
                        ov, 100.0 * (double)ov / (double)n, LIMIT, early, 100.0 * (double)early / (double)n);
            std::printf("sections of the drawing (raster lines average / max):\n");
            for (int k = 0; k < NSEC; k++)
                std::printf("  %-40s %6.1f / %.0f\n", SEC_NAME[k], sum[k] / (double)n / CLK, (double)mx[k] / CLK);
        }
    }
    std::printf("colours (all frames; the drawing too long when it ends in the vertical blank; over: against the 245 limit):\n");
    std::printf("  drawing:     average %.1f, median %d, 95%% %d, 99%% %d, max %d; over %d lines: %ld (%.2f %%)\n",
                dm / (double)d.size(), pct(d, 0.5), pct(d, 0.95), pct(d, 0.99), d.back(), LIMIT, over, 100.0 * (double)over / (double)s.size());
    std::printf("  whole frame: average %.1f, median %d, 95%% %d, 99%% %d, max %d; over 313 lines: %ld\n",
                wm / (double)w.size(), pct(w, 0.5), pct(w, 0.95), pct(w, 0.99), w.back(), lost);
    std::printf("slowest drawings:");
    for (auto &x : worst) std::printf(" %d lines (frame %ld)", x.draw, x.frame);
    std::printf("\n%s/frames.csv, %s/sections.csv, %s/worst1..%zu.ppm\n", out.c_str(), out.c_str(), out.c_str(), worst.size());
    return 0;
}
