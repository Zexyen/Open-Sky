#include "games.h"

OPEN_SKY_TABLES(acnb)

namespace open_sky {

static void Overrides() {
    // the host already provides these kernel services, and the patches would replace them
    Skip(0x00129E30u, "_InitAlarm kernel patch");
    Skip(0x00128FA8u, "kernel 0x80075000 patch");
    RunSoundModules();
}

const Game kNineBreaker = {"Armored Core: Nine Breaker", "NINE BREAKER", "SLUS_212.00",
                           "cf12c80740970154c4ad57e1af11b2b06c006551ccb534074036ab2f6d7a70dd",
                           OPEN_SKY_TABLES_OF(acnb), Overrides};

}  // namespace open_sky
