#include "games.h"

OPEN_SKY_TABLES(aclr)

namespace open_sky {

static void Overrides() {
    // the host already provides these kernel services, and the patches would replace them
    Skip(0x0011C330u, "_InitAlarm kernel patch");
    Skip(0x0011B4A8u, "kernel 0x80075000 patch");
    RegisterSilentSound();
    // movies wait for their sound stream, so without sound they never end
    SkipOk(0x0014D900u, "fsmpg_MovieStart");
    // sound setup fails without the driver, which leaves this one's timer callback empty and it calls address 0
    SkipOk(0x00139820u, "sound effect update");
}

const Game kLastRaven = {"Armored Core: Last Raven", "SLUS_213.38",
                         "a2094bee85cbdf069d1c5afee39013e3dfd8633ef19972cbf1456e284c682dea",
                         OPEN_SKY_TABLES_OF(aclr), Overrides};

}  // namespace open_sky
