#include "games.h"

OPEN_SKY_TABLES(aclr)

namespace open_sky {

static const Widescreen kWidescreen = {
    .view_screen = 0x0012C828u, .views = 0x002DEF28u,
    .cull_planes = 0x00174A00u,
    .list = 0x002B815Cu,
    .screen_point_ex = 0x0017B480u,
    .movie = 0x00149110u,
    .hud = 0x00246640u,
    .scopes = {
        {0x00247A50u, Draw::kMarker},       // draw_wep_sight
        {0x00248900u, Draw::kMarker},       // draw_wep_lock
        {0x00248530u, Draw::kMarker},       // draw_mis_seeker
        {0x0024C8C0u, Draw::kMarker},       // __MAPST_DrawStringEx
        {0x001C4510u, Draw::kMarker},       // DF_AMAP_DrawString
    },
};

static const Controls kControls = {
    .input_update = 0x00168030u, .view_angle = 0x01C3F720u, .view_overlay = "aclr_sortie", .player_ac = 0x01D052B0u,
    .yaw = 0x24, .view = 0x1FE0, .ac_private = 0x2600, .gaze_lock = 0xB6,
};

static void Overrides() {
    // the host already provides these kernel services, and the patches would replace them
    Skip(0x0011C330u, "_InitAlarm kernel patch");
    Skip(0x0011B4A8u, "kernel 0x80075000 patch");
    SleepInBlankWaits({{0x00113330u, 0x00113370u}, {0x001133C0u, 0x00113410u}},
                      open_sky_aclr::kGuestFunctions, open_sky_aclr::kGuestFunctionCount);
    SleepInMovies(0x00149650u, open_sky_aclr::kGuestFunctions, open_sky_aclr::kGuestFunctionCount);
    RegisterMotionBlur(0x0018BDD0u, open_sky_aclr::kGuestFunctions, open_sky_aclr::kGuestFunctionCount);
    RunSoundModules();
    RegisterControls(kControls, open_sky_aclr::kGuestFunctions, open_sky_aclr::kGuestFunctionCount, open_sky_aclr_Overlays,
                     open_sky_aclr_OverlayCount);
    RegisterPrompts({}, open_sky_aclr_Overlays, open_sky_aclr_OverlayCount);
    RegisterWidescreen(kWidescreen, open_sky_aclr::kGuestFunctions, open_sky_aclr::kGuestFunctionCount);
}

const Game kLastRaven = {"Armored Core: Last Raven", "LAST RAVEN", "SLUS_213.38",
                         "a2094bee85cbdf069d1c5afee39013e3dfd8633ef19972cbf1456e284c682dea",
                         OPEN_SKY_TABLES_OF(aclr), Overrides};

}  // namespace open_sky
