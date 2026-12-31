#include "games.h"

OPEN_SKY_TABLES(aclr)

namespace open_sky {

static void Overrides() {
    // the host already provides these kernel services, and the patches would replace them
    Skip(0x0011C330u, "_InitAlarm kernel patch");
    Skip(0x0011B4A8u, "kernel 0x80075000 patch");
    RunSoundModules();
}

const Game kLastRaven = {"Armored Core: Last Raven", "LAST RAVEN", "SLUS_213.38",
                         "a2094bee85cbdf069d1c5afee39013e3dfd8633ef19972cbf1456e284c682dea",
                         OPEN_SKY_TABLES_OF(aclr), Overrides};

}  // namespace open_sky
