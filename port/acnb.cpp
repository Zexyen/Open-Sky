#include "games.h"

OPEN_SKY_TABLES(acnb)

namespace open_sky {

static const Widescreen kWidescreen = {
    .view_screen = 0x00139F48u, .views = 0x0027C7E0u,
    .update_view = 0x001724B0u, .view_screen_matrix = 0x002BA800u, .clip_screen_matrix = 0x002B6800u,
    .begin_view = 0x001AEC30u, .cull = 0x0027C7F8u, .cull_camera = 0x0027C7B4u,
    .screen_point = 0x0019E4E0u, .screen_point_ex = 0x0019E560u,
    .movie = 0x0010ABD0u,
    .hud = 0x002478A0u,             // DF_ACST2_DrawStat
    .scopes = {
        {0x00248CD0u, Draw::kMarker},       // draw_wep_sight
        {0x00249850u, Draw::kMarker},       // draw_wep_lock
        {0x00249480u, Draw::kMarker},       // draw_mis_seeker
        {0x0024D530u, Draw::kMarker},       // __MAPST_DrawStringEx
        {0x001DAB50u, Draw::kMarker},       // DF_AMAP_DrawString
        {0x0020A510u, Draw::kMarker},       // DF_EFF_DrawLightEffectZ
        {0x0020A760u, Draw::kMarker},       // DF_EFF_DrawLensFlare
    },
};

static const Controls kControls = {
    .input_update = 0x00164F00u, .view_angle = 0x0015A020u, .view_player = 0x002C2F50u,
    .yaw = 0x84, .view = 0x40, .ac_private = 0x25B8, .gaze_lock = 0x106,
};

static void Overrides() {
    // the host already provides these kernel services, and the patches would replace them
    Skip(0x00129E30u, "_InitAlarm kernel patch");
    Skip(0x00128FA8u, "kernel 0x80075000 patch");
    SleepInBlankWaits({{0x00120E30u, 0x00120E70u}, {0x00120EC0u, 0x00120F10u}},
                      open_sky_acnb::kGuestFunctions, open_sky_acnb::kGuestFunctionCount);
    SleepInMovies(0x0010B110u, open_sky_acnb::kGuestFunctions, open_sky_acnb::kGuestFunctionCount);
    RegisterMotionBlur(0x001AB5E0u, open_sky_acnb::kGuestFunctions, open_sky_acnb::kGuestFunctionCount);
    RunSoundModules();
    RegisterControls(kControls, open_sky_acnb::kGuestFunctions, open_sky_acnb::kGuestFunctionCount, open_sky_acnb_Overlays,
                     open_sky_acnb_OverlayCount);
    RegisterPrompts({"ef45ef4f14389062-e3d5e018ee3ca7f0-00001dd3", "2de765817a1892a8-f7e847bfedf9cf00-00002213", false, "acnb_menu", 0x01E584E0u}, open_sky_acnb_Overlays, open_sky_acnb_OverlayCount);
    RegisterWidescreen(kWidescreen, open_sky_acnb::kGuestFunctions, open_sky_acnb::kGuestFunctionCount);
}

const Game kNineBreaker = {"Armored Core: Nine Breaker", "NINE BREAKER", "SLUS_212.00",
                           "cf12c80740970154c4ad57e1af11b2b06c006551ccb534074036ab2f6d7a70dd",
                           OPEN_SKY_TABLES_OF(acnb), Overrides};

}  // namespace open_sky
