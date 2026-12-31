#pragma once

#include <cstddef>
#include <string>
#include <utility>
#include <vector>

#include "ps2host/host.h"

namespace ps2host {
struct LauncherContext;
}

namespace open_sky {

struct Game {
    const char* title;
    const char* short_name;     // in the launcher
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

/* The games in this build. */
const std::vector<const Game*>& Games();

/* Which of them a disc image is, or null and why it's none of them. */
const Game* GameOnDisc(const std::string& image, std::string* problem);

/* Makes `game` the one the host runs. `data` is where the settings and the memory card are. */
void Activate(const Game& game, const std::string& data);

/* The launcher, inside the game's window: true once it has activated a game and set its disc. */
bool RunLauncher(ps2host::LauncherContext* context);

/* Puts the F9 settings panel in place of the engine's. */
void AddSettingsPanel();

/* These draw the launcher's screens and the panel's tabs into `folder` without a window, for boot_test.py. */
bool DumpLauncher(const std::string& folder, const std::string& data, const std::string& program);
bool DumpSettingsPanel(const std::string& folder);

/* Skips a function the host already does the job of. */
void Skip(u32 address, const char* why);

/* The translated function at `address`, what an override of it replaces. */
ps2host::GuestFunction Original(const ps2host::FunctionEntry* functions, std::size_t count, u32 address);

/* A function that waits for the vertical blank in a loop, and that loop's head. */
struct BlankWait {
    u32 function, loop;
};
/* Lets the game's thread sleep in sceGsSyncV's two, which would otherwise keep a core busy for most of each frame. */
void SleepInBlankWaits(const BlankWait (&waits)[2], const ps2host::FunctionEntry* functions, std::size_t count);

/* The same for the movie player's threads, which hand over to each other with mpg_SwitchThread while they wait. */
void SleepInMovies(u32 switch_thread, const ps2host::FunctionEntry* functions, std::size_t count);

/* Lets the motion_blur setting leave out the function that adds the last picture back. */
void RegisterMotionBlur(u32 draw_blur, const ps2host::FunctionEntry* functions, std::size_t count);

/* How a function's 2D goes into a picture that isn't 4:3. */
enum class Draw {
    kPage,      // kept 4:3 in the middle, like everything without a scope
    kHud,       // kept 4:3 at the side of the picture it's closest to
    kMarker,    // on a point of the 3D, and kept 4:3 around it
    kFull,      // stretched over the whole picture
};

/* Where the camera and the 2D are in a game's code, 0 for what it doesn't have. */
struct Widescreen {
    u32 view_screen;            // sceVu0ViewScreenMatrix
    u32 views;                  // how many the screen is split in
    // Nexus and Nine Breaker's camera, and what it leaves out
    u32 update_view, view_screen_matrix, clip_screen_matrix;
    u32 begin_view;             // DF_VP_MakeDL
    u32 cull;                   // sin, cos and angle of what the camera sees, ten floats
    u32 cull_camera;            // points to that camera
    // Last Raven's
    u32 cull_planes;
    u32 list;                   // points to the display list the 2D goes in
    u32 screen_point, screen_point_ex;      // DF_CALC_ScreenPoint, DF_CALC_ScreenPointEx
    u32 movie;                  // mpg_PlayPss
    u32 hud;                    // draws the mission HUD
    std::vector<std::pair<u32, Draw>> scopes;
};
void RegisterWidescreen(const Widescreen& game, const ps2host::FunctionEntry* functions, std::size_t count);

/* Where mouse and keyboard go into a game's code. */
struct Controls {
    u32 input_update;           // AcUidev_Update
    u32 view_angle;             // __ExecViewAng
    const char* view_overlay;   // that __ExecViewAng is in, null when it's in the executable
    u32 view_player;            // the number of the player whose view it is, or else
    u32 player_ac;              // the player's AC, where it has a fixed place
    u32 yaw, view;              // in an AC: its heading, and the view's state
    u32 ac_private, gaze_lock;  // in an AC its private state, and in that whether the game holds the view
};
void RegisterControls(const Controls& game, const ps2host::FunctionEntry* functions, std::size_t count,
                      const ps2host::OverlayEntry* overlays, std::size_t overlay_count);
int MouseSensitivity();         // in percent

/* The menus' button prompts. */
struct Prompts {
    const char* atlas;          // the texture they're in, null for Last Raven's, which has several of its own
    const char* header;         // the one with the START at the top of the menus
    bool header_buttons;        // it has small buttons too
    const char* overlay;        // that the Key Assign screen is in, and its function there
    u32 key_assign;
};
void RegisterPrompts(const Prompts& game, const ps2host::OverlayEntry* overlays, std::size_t overlay_count);
/* Every pad read: shows the prompts for what was last played with. */
void UpdatePrompts(bool keys_or_mouse);

/* Sound: the driver modules on the disc, in the engine's IOP interpreter. */
void RunSoundModules();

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
