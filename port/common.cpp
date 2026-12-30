#include "games.h"

namespace open_sky {

void Skip(u32 address, const char* why) {
    ps2host::Override(address, [](lifted::Context&) {}, why);
}

void SkipOk(u32 address, const char* why) {
    ps2host::Override(address, [](lifted::Context& c) { c.r[2] = 1; }, why);
}

// shortcut: no sound at all, replace with FSSDIVAG and FSMFSTRM on the engine's sound core
void RegisterSilentSound() {
    ps2host::RegisterRpcServer(0x101Au, [](u32 procedure, const std::vector<u8>&) {
        std::vector<u8> reply(16, 0);
        const u32 what = procedure & 0xFFFFFF00u;
        // the menus wait for these two: the sound bank is ready, and the upload to the sound chip is done
        if (what == 0x40000800u || what == 0x40000B00u) reply[0] = 1;
        return reply;
    });
}

}  // namespace open_sky
