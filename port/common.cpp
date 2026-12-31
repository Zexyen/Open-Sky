#include <algorithm>
#include <chrono>

#include "games.h"
#include "ps2host/iop_vm.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"

namespace open_sky {

void Skip(u32 address, const char* why) {
    ps2host::Override(address, [](lifted::Context&) {}, why);
}

ps2host::GuestFunction Original(const ps2host::FunctionEntry* functions, std::size_t count, u32 address) {
    return std::lower_bound(functions, functions + count, address,
                            [](const ps2host::FunctionEntry& entry, u32 at) { return entry.address < at; })->function;
}

static ps2host::GuestFunction g_blank_waits[2];

template <int kSlot>
static void WaitForBlank(lifted::Context& c) {
    ps2host::InterruptWait asleep;      // without it the loop only sleeps after the next interrupt
    g_blank_waits[kSlot](c);
}

void SleepInBlankWaits(const BlankWait (&waits)[2], const ps2host::FunctionEntry* functions, std::size_t count) {
    for (int i = 0; i < 2; ++i) {
        g_blank_waits[i] = Original(functions, count, waits[i].function);
        ps2host::AddIdleLoop(waits[i].loop);
    }
    ps2host::Override(waits[0].function, WaitForBlank<0>, "sceGsSyncV");
    ps2host::Override(waits[1].function, WaitForBlank<1>, "sceGsSyncV");
}

static ps2host::GuestFunction g_switch_thread;

// A thread that has something to do takes far longer between two handovers than one that only looks. After a few rounds
// of only looking they're all waiting, for the vertical blank or the disc.
static void SwitchMovieThread(lifted::Context& c) {
    using Clock = std::chrono::steady_clock;
    static Clock::time_point last;
    static int looks = 0;
    const Clock::time_point now = Clock::now();
    looks = now - last < std::chrono::microseconds(5) ? looks + 1 : 0;
    if (looks >= 32) {
        ps2host::WaitForGuestEvent();
        looks = 0;
    }
    g_switch_thread(c);
    last = Clock::now();
}

void SleepInMovies(u32 switch_thread, const ps2host::FunctionEntry* functions, std::size_t count) {
    g_switch_thread = Original(functions, count, switch_thread);
    ps2host::Override(switch_thread, SwitchMovieThread, "mpg_SwitchThread");
}

static ps2host::GuestFunction g_draw_blur;

static void DrawBlur(lifted::Context& c) {
    if (ps2host::SettingOn("motion_blur", true)) g_draw_blur(c);
}

void RegisterMotionBlur(u32 draw_blur, const ps2host::FunctionEntry* functions, std::size_t count) {
    g_draw_blur = Original(functions, count, draw_blur);
    ps2host::Override(draw_blur, DrawBlur, "motion blur");
}

// The games' own sound drivers, run as they are on the engine's IOP. libsd, which they all play through, is the engine's.
// Modules without a name go by their size.
void RunSoundModules() {
    for (const char* module : {
             "Midi_Sequencer_Module", "SPU2_Synthesizer_Module", "SE_Sequence_Input_Module",    // Sony's
             "FSMFSTRM.IRX", "FSSDIVAG.IRX",                                                    // both generations' streaming
             "unnamed-6207", "unnamed-18895", "unnamed-21647", "sdr_driver", "unnamed-14607",   // Nexus and Nine Breaker
             "fssd", "fssdsynt", "fssdmidi",                                                    // Last Raven
         })
        ps2host::iop::RunModule(module);
}

}  // namespace open_sky
