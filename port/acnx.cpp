#include "games.h"

OPEN_SKY_TABLES(acnx)

namespace open_sky {

static const Widescreen kWidescreen = {
    .view_screen = 0x0023FD28u, .views = 0x00298D70u,
    .update_view = 0x00121140u, .view_screen_matrix = 0x002C1000u, .clip_screen_matrix = 0x002BD000u,
    .begin_view = 0x0015EDA0u, .cull = 0x00298D88u, .cull_camera = 0x00298D44u,
    .screen_point = 0x0014E640u, .screen_point_ex = 0x0014E6C0u,
    .movie = 0x00236AE0u,
    .hud = 0x002096D0u,             // DF_ACST2_DrawStat
    .scopes = {
        {0x0020A9D0u, Draw::kMarker},       // draw_wep_sight
        {0x0020B550u, Draw::kMarker},       // draw_wep_lock
        {0x0020B180u, Draw::kMarker},       // draw_mis_seeker
        {0x0020F0A0u, Draw::kMarker},       // __MAPST_DrawStringEx
        {0x0018BB80u, Draw::kMarker},       // DF_AMAP_DrawString
        {0x001CD190u, Draw::kMarker},       // DF_EFF_DrawLightEffectZ
        {0x001CD3E0u, Draw::kMarker},       // DF_EFF_DrawLensFlare
    },
};

static const Controls kControls = {
    .input_update = 0x001190D0u, .view_angle = 0x0010E2B0u, .view_player = 0x002C9750u,
    .yaw = 0x84, .view = 0x40, .ac_private = 0x2588, .gaze_lock = 0x106,
};

static void Overrides() {
    // the host already provides these kernel services, and the patches would replace them
    Skip(0x00251D70u, "_InitAlarm kernel patch");
    Skip(0x00250EE8u, "kernel 0x80075000 patch");
    SleepInBlankWaits({{0x00248D70u, 0x00248DB0u}, {0x00248E00u, 0x00248E50u}},
                      open_sky_acnx::kGuestFunctions, open_sky_acnx::kGuestFunctionCount);
    SleepInMovies(0x00237020u, open_sky_acnx::kGuestFunctions, open_sky_acnx::kGuestFunctionCount);
    RegisterMotionBlur(0x0015B730u, open_sky_acnx::kGuestFunctions, open_sky_acnx::kGuestFunctionCount);
    RunSoundModules();
    RegisterControls(kControls, open_sky_acnx::kGuestFunctions, open_sky_acnx::kGuestFunctionCount, open_sky_acnx_Overlays,
                     open_sky_acnx_OverlayCount);
    RegisterPrompts({"38c27364b2c76797-969fb2cd54d5af5e-00001dd3", "b030b0e954c61545-61c22c50e160697e-00002213", true, "acnx_menu", 0x01DC1700u}, open_sky_acnx_Overlays, open_sky_acnx_OverlayCount);
    RegisterWidescreen(kWidescreen, open_sky_acnx::kGuestFunctions, open_sky_acnx::kGuestFunctionCount);
}

static constexpr const char* kSha256 = "94293e3104f77f48e876a51ec297bfa6c8bb21b5418d56c1c9d17c212162e4b3";

const Game kNexusEvolution = {"Armored Core: Nexus (Evolution)", "NEXUS EVOLUTION", "SLUS_209.86", kSha256,
                              OPEN_SKY_TABLES_OF(acnx), Overrides};
const Game kNexusRevolution = {"Armored Core: Nexus (Revolution)", "NEXUS REVOLUTION", "SLUS_210.79", kSha256,
                               OPEN_SKY_TABLES_OF(acnx), Overrides};

}  // namespace open_sky
