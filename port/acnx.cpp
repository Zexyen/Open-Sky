#include "games.h"

OPEN_SKY_TABLES(acnx)

namespace open_sky {

static void Overrides() {
    // the host already provides these kernel services, and the patches would replace them
    Skip(0x00251D70u, "_InitAlarm kernel patch");
    Skip(0x00250EE8u, "kernel 0x80075000 patch");
    RegisterSilentSound();
    // movies wait for their sound stream, so without sound they never end
    SkipOk(0x0023B2F0u, "fsmpg_MovieStart");
}

static constexpr const char* kSha256 = "94293e3104f77f48e876a51ec297bfa6c8bb21b5418d56c1c9d17c212162e4b3";

const Game kNexusEvolution = {"Armored Core: Nexus (Evolution)", "SLUS_209.86", kSha256,
                              OPEN_SKY_TABLES_OF(acnx), Overrides};
const Game kNexusRevolution = {"Armored Core: Nexus (Revolution)", "SLUS_210.79", kSha256,
                               OPEN_SKY_TABLES_OF(acnx), Overrides};

}  // namespace open_sky
