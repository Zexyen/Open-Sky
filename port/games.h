#pragma once

#include <cstddef>

#include "ps2host/host.h"

namespace open_sky {

struct Game {
    const char* title;
    const char* executable;     // what the disc boots
    const char* sha256;         // of that executable
    const ps2host::FunctionEntry* functions;
    std::size_t function_count;
    const ps2host::OverlayEntry* overlays;
    std::size_t overlay_count;
    void (*register_overrides)();
};

/* Both Nexus discs run the same executable under different names. */
extern const Game kNexusEvolution, kNexusRevolution, kNineBreaker, kLastRaven;

/* Skips a function the host already does the job of, or can't do yet. */
void Skip(u32 address, const char* why);
/* As Skip, for a function whose caller wants a 1 back. */
void SkipOk(u32 address, const char* why);

/* FromSoftware's sound driver, answering "done" so nothing waits on it. */
void RegisterSilentSound();

}  // namespace open_sky

/* The tables build_open_sky.py generates for `game`. */
#define OPEN_SKY_TABLES(game)                                              \
    namespace open_sky_##game {                                            \
    extern const ps2host::FunctionEntry kGuestFunctions[];                 \
    extern const std::size_t kGuestFunctionCount;                          \
    }                                                                      \
    extern const ps2host::OverlayEntry open_sky_##game##_Overlays[];       \
    extern const std::size_t open_sky_##game##_OverlayCount;

#define OPEN_SKY_TABLES_OF(game)                                                                  \
    open_sky_##game::kGuestFunctions, open_sky_##game::kGuestFunctionCount,                       \
        open_sky_##game##_Overlays, open_sky_##game##_OverlayCount
