#include "games.h"
#include "ps2host/iop_vm.h"

namespace open_sky {

void Skip(u32 address, const char* why) {
    ps2host::Override(address, [](lifted::Context&) {}, why);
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
