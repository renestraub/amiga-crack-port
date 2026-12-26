// Test runner of the own disk loader (make amiga-loadtest): boots the loadtest disk (port/amiga/test/loadtest.c) in the
// vAmiga core on an A500 (Kickstart 1.3), frame by frame, until the program has written its result block at $100,
// and prints it. The drive runs at real speed (DC_SPEED 1) and the emulator's help for sloppy loaders is off (no
// automatic DSKSYNC, writes to DSKSYNC not ignored), so a loader that works here is as strict as an emulator can make it.
//   vload <kick13.rom> <disk.adf> [max frames (default 3000)] [drive speed: 1 (default), 2, 4, 8, -1 = turbo]
// v2, the writer's tests (loadtest.c): at the program's checkpoints ($F0) 5 the disk is write-protected, 6 the protection
// removed, 7 the disk exported (VLOAD_EXPORT=<adf>, when set) and ejected, 9 the ADF inserted again.
// Result block (longs from $100): magic 'LDT1', 1 = all passed, number of tests, then per test: id, error code,
// mismatching longs, frames used. Exit code 0 = all passed.
#include "VAmiga.h"
#include <cstdio>
#include <cstdlib>
#include <thread>
#include <vector>
#include <utility>
#include <chrono>

using namespace vamiga;

static void process(const void *, Message, std::exception_ptr) {}

int main(int argc, char **argv)
{
    if (argc < 3) {
        std::fprintf(stderr, "usage: vload <kick13.rom> <disk.adf> [max frames] [drive speed 1|2|4|8|-1]\n");
        return 2;
    }
    long maxf = argc > 3 ? std::atol(argv[3]) : 3000;
    long speed = argc > 4 ? std::atol(argv[4]) : 1;
    VAmiga v;
    v.launch(nullptr, process);
    v.mem.loadRom(argv[1]);
    v.set(Opt::AGNUS_REVISION, (i64)AgnusRevision::OCS);
    v.set(Opt::MEM_CHIP_RAM, (i64)512);
    v.set(Opt::AMIGA_WARP_MODE, (i64)Warp::ALWAYS);
    v.set(Opt::DC_SPEED, (i64)speed);
    v.set(Opt::DC_AUTO_DSKSYNC, (i64)0);
    v.set(Opt::DC_LOCK_DSKSYNC, (i64)0);
    v.df0.insert(argv[2], false);
    v.powerOn();
    auto rd32_live = [&](u32 a) { return (u32)v.mem.debugger.spypeek16(Accessor::CPU, a) << 16 | v.mem.debugger.spypeek16(Accessor::CPU, a + 2); };
    long f = 0;
    u32 chk = 0;
    std::vector<std::pair<u32, long>> checks;   // checkpoints of the program ($F0): value, frame
    for (; f < maxf; f++) {
        v.finishFrame();
        while (!v.isPaused()) std::this_thread::sleep_for(std::chrono::microseconds(20));
        u32 c = rd32_live(0xf0);
        if (c != chk && c < 100) {
            chk = c; checks.push_back({c, f});
            if (c == 5) v.df0.setFlag(DiskFlags::PROTECTED, true);
            if (c == 6) v.df0.setFlag(DiskFlags::PROTECTED, false);
            if (c == 7) {
                if (const char *e = std::getenv("VLOAD_EXPORT")) v.df0.writeToFile(e);
                v.df0.ejectDisk();
            }
            if (c == 9) v.df0.insert(argv[2], false);
        }
        if (rd32_live(0x100) == 0x4c445431u) break;
    }
    bool done = rd32_live(0x100) == 0x4c445431u;
    std::vector<u32> mem;   // the result block, read before halt() (afterwards the memory is not the program's any more)
    for (u32 a = 0x100; a < 0x400; a += 4) mem.push_back(rd32_live(a));
    v.halt();
    auto rd32 = [&](u32 a) { return mem[(a - 0x100) / 4]; };
    std::printf("drive speed %ld: %s after %ld frames (%.1f s of Amiga time)\n", speed, done ? "finished" : "NOT finished", f, (double)f / 50.0);
    if (!done) {
        std::printf("tests so far: %u\n", rd32(0x108));
    }
    if (std::getenv("VLOAD_DUMP")) for (u32 a = 0x100; a < 0x140; a += 16) std::printf("$%03x: %08x %08x %08x %08x\n", a, rd32(a), rd32(a + 4), rd32(a + 8), rd32(a + 12));
    for (auto &c : checks) std::printf("  checkpoint %u at frame %ld\n", c.first, c.second);
    u32 n = rd32(0x108);
    for (u32 i = 0; i < n && i < 47; i++) {
        u32 a = 0x10c + 16 * i;
        std::printf("  test %u: error %u, mismatches %u, %u frames\n", rd32(a), rd32(a + 4), rd32(a + 8), rd32(a + 12));
    }
    if (done) std::printf("%s\n", rd32(0x104) ? "ALL PASSED" : "FAILED");
    return done && rd32(0x104) ? 0 : 1;
}
