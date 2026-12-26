// Scripted play of a disk in the vAmiga core (real drive speed): mouse clicks and keys at given frames, pictures at
// given frames, memory words at the end. For checks that need the real program, e.g. the own disk loader in the game.
//   vplay <kick13.rom> <disk.adf> <frames> <out dir> <script> [snapshots] [peek addresses]
//   script:    "f:click" (left button), "f:rclick", "f:key:<raw keycode>" (pressed 8 frames), "f:move:<dx>:<dy>"
//              (the mouse moved by dx / dy counts in that frame, signed), comma separated
//              (Amiga raw codes: C $33, X $32, Esc $45, Space $40)
//              v2: "f:eject" (the disk out), "f:insert" (the ADF in again, as the file is)
//   snapshots: "f1,f2,..." -> <out dir>/snap<f>.ppm        peek: "addr,addr,..." (hex): the words at the end
//   v2: VPLAY_WP=1 the disk write protected; VPLAY_EXPORT=<adf> the disk at the end (with what the program wrote)
#include "VAmiga.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

using namespace vamiga;

static void process(const void *, Message, std::exception_ptr) {}

int main(int argc, char **argv)
{
    if (argc < 6) { std::fprintf(stderr, "usage: vplay <kick13.rom> <disk.adf> <frames> <out dir> <script> [snapshots] [peek]\n"); return 2; }
    long frames = std::atol(argv[3]);
    std::string out = argv[4];
    struct Act { long f; std::string what; long key, dy; };
    std::vector<Act> acts;
    std::vector<long> snaps;
    std::vector<u32> peeks;
    {
        std::stringstream ss(argv[5]); std::string it;
        while (std::getline(ss, it, ',')) {
            if (it.empty()) continue;
            long f = std::atol(it.c_str());
            std::string rest = it.substr(it.find(':') + 1);
            if (rest.rfind("key:", 0) == 0) acts.push_back({f, "key", std::strtol(rest.c_str() + 4, nullptr, 0), 0});
            else if (rest.rfind("move:", 0) == 0) {
                char *e;
                long dx = std::strtol(rest.c_str() + 5, &e, 0);
                acts.push_back({f, "move", dx, *e == ':' ? std::strtol(e + 1, nullptr, 0) : 0});
            } else acts.push_back({f, rest, 0, 0});
        }
    }
    if (argc > 6) { std::stringstream ss(argv[6]); std::string it; while (std::getline(ss, it, ',')) if (!it.empty()) snaps.push_back(std::atol(it.c_str())); }
    if (argc > 7) { std::stringstream ss(argv[7]); std::string it; while (std::getline(ss, it, ',')) if (!it.empty()) peeks.push_back((u32)std::strtoul(it.c_str(), nullptr, 16)); }
    VAmiga v;
    v.launch(nullptr, process);
    v.mem.loadRom(argv[1]);
    v.set(Opt::AGNUS_REVISION, (i64)AgnusRevision::OCS);
    v.set(Opt::MEM_CHIP_RAM, (i64)512);
    if (const char *c = std::getenv("VPLAY_MODEL"); c && std::string(c) == "A1200") {   // VPLAY_MODEL=A1200: vAmiga's preset (its AGA is partial)
        v.set(Opt::CPU_REVISION, (i64)CPURev::M68EC020);
        v.set(Opt::CPU_OVERCLOCKING, (i64)2);
        v.set(Opt::AGNUS_REVISION, (i64)AgnusRevision::AGA);
        v.set(Opt::DENISE_REVISION, (i64)DeniseRev::AGA);
        v.set(Opt::MOBO_MODEL, (i64)MotherboardModel::A1200);
        v.set(Opt::MEM_CHIP_RAM, (i64)2048);
        v.set(Opt::MEM_SLOW_RAM, (i64)0);
    }
    v.set(Opt::MON_PALETTE, (i64)Palette::RGB);
    v.set(Opt::AMIGA_WARP_MODE, (i64)(std::getenv("VPLAY_REALTIME") ? Warp::NEVER : Warp::ALWAYS));   // VPLAY_REALTIME=1: at 50 frames a second
    v.set(Opt::DENISE_FRAME_SKIPPING, (i64)0);   // a new picture every frame also in warp (default 16: every 17th)
    v.set(Opt::DC_SPEED, (i64)1);
    v.set(Opt::DC_AUTO_DSKSYNC, (i64)0);
    v.set(Opt::DC_LOCK_DSKSYNC, (i64)0);
    if (const char *c = std::getenv("VPLAY_CPU"))   // VPLAY_CPU=68010|68020: another processor (default 68000)
        v.set(Opt::CPU_REVISION, (i64)(std::string(c) == "68010" ? CPURev::M68010 : CPURev::M68020));
    if (const char *ws = std::getenv("VPLAY_WORKSPACE")) {   // VPLAY_WORKSPACE=<dir>.vamiga (absolute): its config.retrosh instead (ROM, disk and all settings), as the app
        std::filesystem::current_path(ws);
        v.retroShell.execScriptAsync(std::filesystem::path("config.retrosh"));
        for (int k = 0; k < 500 && !v.df0.getInfo().hasDisk; k++) std::this_thread::sleep_for(std::chrono::milliseconds(10));   // the disk is its last but one line
        std::printf("workspace: disk %d, cpu %s, clock %ld, agnus %s, denise %s, board %s, chip %ld KB, slow %ld KB, drive speed %ld\n", (int)v.df0.getInfo().hasDisk,
                    CPURevEnum::key((CPURev)v.get(Opt::CPU_REVISION)), (long)v.get(Opt::CPU_OVERCLOCKING), AgnusRevisionEnum::key((AgnusRevision)v.get(Opt::AGNUS_REVISION)),
                    DeniseRevEnum::key((DeniseRev)v.get(Opt::DENISE_REVISION)), MotherboardModelEnum::key((MotherboardModel)v.get(Opt::MOBO_MODEL)),
                    (long)v.get(Opt::MEM_CHIP_RAM), (long)v.get(Opt::MEM_SLOW_RAM), (long)v.get(Opt::DC_SPEED));
        v.set(Opt::AMIGA_WARP_MODE, (i64)Warp::ALWAYS);
    } else v.df0.insert(argv[2], std::getenv("VPLAY_WP") != nullptr);
    v.powerOn();
    auto rd16 = [&](u32 a) { return (u32)v.mem.debugger.spypeek16(Accessor::CPU, a); };
    for (long f = 0; f < frames; f++) {
        for (auto &a : acts) {
            if (a.what == "click" || a.what == "rclick") {
                auto &m = v.controlPort1.mouse;
                bool r = a.what == "rclick";
                if (f == a.f) m.trigger(r ? GamePadAction::PRESS_RIGHT : GamePadAction::PRESS_LEFT);
                if (f == a.f + 2) m.trigger(r ? GamePadAction::RELEASE_RIGHT : GamePadAction::RELEASE_LEFT);
            } else if (a.what == "move") {
                if (f == a.f) v.controlPort1.mouse.setDxDy((double)a.key, (double)a.dy);
            } else if (a.what == "eject") {
                if (f == a.f) v.df0.ejectDisk();
            } else if (a.what == "insert") {
                if (f == a.f) v.df0.insert(argv[2], std::getenv("VPLAY_WP") != nullptr);
            } else if (a.what == "key") {
                if (f == a.f) v.keyboard.press((KeyCode)a.key);
                if (f == a.f + 8) v.keyboard.release((KeyCode)a.key);
            }
        }
        v.finishFrame();
        while (!v.isPaused()) std::this_thread::sleep_for(std::chrono::microseconds(20));
        for (long s : snaps) if (s == f) {
            v.videoPort.lockTexture();
            const u32 *t = v.videoPort.getTexture();
            std::string name = out + "/snap" + std::to_string(f) + ".ppm";
            FILE *o = std::fopen(name.c_str(), "wb");
            if (o) {
                std::fprintf(o, "P6 %ld %ld 255\n", (long)Tex::width, (long)Tex::height);
                for (isize i = 0; i < Tex::width * Tex::height; i++) { u32 c = t[i]; unsigned char px[3] = {(unsigned char)c, (unsigned char)(c >> 8), (unsigned char)(c >> 16)}; std::fwrite(px, 1, 3, o); }
                std::fclose(o);
            }
            v.videoPort.unlockTexture();
        }
    }
    for (u32 a : peeks) std::printf("$%x: %u\n", a, rd16(a));
    if (const char *e = std::getenv("VPLAY_EXPORT")) {
        if (v.df0.getInfo().hasDisk) v.df0.writeToFile(e); else std::printf("export: no disk in the drive\n");
    }
    v.halt();
    return 0;
}
