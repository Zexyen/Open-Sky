// Mouse and keyboard. In a mission the mouse turns the AC and its view directly, not through a stick, and the keys and
// mouse buttons go in through the game's own key config, so they follow whatever it's set to. Outside a mission they're
// controller buttons for the menus. docs/FINDINGS.md has what this relies on.

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <utility>

#include "games.h"
#include "ps2host/bindings.h"
#include "ps2host/memory.h"
#include "ps2host/platform.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"

namespace open_sky {
namespace {

namespace keys = ps2host::bindings;

constexpr float kRadiansPerPixel = 0.0025f;     // at 100% sensitivity
constexpr float kPitchLimit = 1.1781f;          // the games' own, 67.5 degrees
constexpr int kStickFull = 127;
// a mission runs at 30, so a few frames without its input means it's paused or over
constexpr u64 kMissionGone = 8;

// The game's actions, by their place in its key config table.
enum Action { kForward = 0, kBack = 1, kTurnLeft = 2, kTurnRight = 3, kChangeWeapon = 4, kBoost = 5, kFireWeapon = 6,
              kLeftArm = 7, kStrafeLeft = 8, kStrafeRight = 9, kOverboost = 13, kExtension = 14,
              kInsideWeapon = 15 };

const std::pair<int, Action> kMissionKeys[] = {
    {'W', kForward},  {'S', kBack},      {'A', kStrafeLeft}, {'D', kStrafeRight}, {VK_SPACE, kBoost},
    {VK_LSHIFT, kOverboost}, {'F', kExtension}, {'G', kInsideWeapon},
};

const Controls* g_game = nullptr;
ps2host::GuestFunction g_input, g_view;

u64 g_mission_frame = 0;        // when the player's AC last read its input
bool g_in_mission = false, g_captured = false;
u32 g_ac = 0;
float g_dx = 0.0f, g_dy = 0.0f; // the mouse's moves not yet turned into a view
bool g_center = false, g_center_held = false;    // R or the middle button: just pressed, and still down
u16 g_injected = 0;
u16 g_stale = 0;                // menu buttons still held from the mission, which mustn't act on the pause menu

u32 Read(u32 address, int size) { return u32(ps2host::GuestMemory().Read(address, size)); }
void Write(u32 address, u32 value, int size) { ps2host::GuestMemory().Write(address, value, size); }

float ReadFloat(u32 address) {
    const u32 bits = Read(address, 4);
    float value;
    std::memcpy(&value, &bits, 4);
    return value;
}

void WriteFloat(u32 address, float value) {
    u32 bits;
    std::memcpy(&bits, &value, 4);
    Write(address, bits, 4);
}

bool Key(int vk) { return (ps2host::WindowFocused() || ps2host::KeysScripted()) && ps2host::HostKeyDown(vk); }

/* The mouse since the last call. A scripted one (--mouse) has no moves of its own, only places. */
ps2host::HostMouseState Mouse() {
    ps2host::HostMouseState mouse;
    if (!ps2host::TakeHostMouse(&mouse)) return {};
    if (!ps2host::WindowDisplay()) {
        static float x = 0.0f, y = 0.0f;
        static bool had = false;
        if (had) mouse.dx = (mouse.x - x) * 640.0f, mouse.dy = (mouse.y - y) * 448.0f;
        had = mouse.over;
        x = mouse.x, y = mouse.y;
    }
    return mouse;
}

void Capture(bool on) {
    if (on != g_captured) ps2host::SetMouseCaptured(g_captured = on);
}

/* A notch of the wheel as a press: on for one read, then off for one, so two notches are two presses. */
struct Wheel {
    int up = 0, down = 0;
    bool resting = false;
    void Turn(float by) {
        if (by > 0.0f) up = std::min(up + 1, 3);
        if (by < 0.0f) down = std::min(down + 1, 3);
    }
    /* +1, -1 or 0. */
    int Take() {
        if (resting || (!up && !down)) return resting = false;
        resting = true;
        if (up) return --up, 1;
        return --down, -1;
    }
} g_wheel;

/* AcUidev_Update(a0 the AC's input, ...): what it holds and has just pressed, and its sticks. */
void Input(lifted::Context& c) {
    const u32 input = u32(c.r[4]);
    g_input(c);
    const u32 config = Read(input + 8, 4);
    const u32 ac = Read(config + 0x9C, 4);
    const bool mine = g_game->player_ac ? ac == g_game->player_ac : Read(ac, 4) == Read(g_game->view_player, 4);
    if (!mine || ps2host::PcMenuOpen()) return;

    g_ac = ac;
    g_mission_frame = ps2host::FrameNumber();
    g_in_mission = true;
    Capture(true);

    const bool analog = Read(config + 0x4C, 1) == 1;
    const u32 table = config + 0x50 + Read(config + 0x4C, 1) * 0x22;
    u16 held = 0;
    int stick[2] = {};      // across and down, for moving
    const auto press = [&](Action action) {
        held |= u16(Read(table + 2 * action, 2));
        if (action == kForward) stick[1] -= kStickFull;
        if (action == kBack) stick[1] += kStickFull;
        if (action == kStrafeLeft) stick[0] -= kStickFull;
        if (action == kStrafeRight) stick[0] += kStickFull;
    };
    for (const auto& [key, action] : kMissionKeys)
        if (Key(key)) press(action);

    const ps2host::HostMouseState mouse = Mouse();
    g_dx += mouse.dx;
    g_dy += mouse.dy;
    const u32 buttons = mouse.held | mouse.pressed;
    if (buttons & 1) press(kFireWeapon);
    if (buttons & 4) press(kLeftArm);
    // not a press of the game's own button, as the layouts that aren't analog don't have one
    const bool center = Key('R') || (buttons & 2);
    g_center |= center && !g_center_held;
    g_center_held = center;
    g_wheel.Turn(mouse.wheel);
    if (g_wheel.Take()) press(kChangeWeapon);

    // the analog layout moves with a stick
    for (int axis = 0; analog && axis < 2; ++axis)
        if (stick[axis]) Write(input + 4 + Read(config + 0x94 + axis, 1), u32(stick[axis]) & 0xFF, 1);

    Write(input, Read(input, 2) | held, 2);
    Write(input + 2, Read(input + 2, 2) | u16(held & ~g_injected), 2);
    g_injected = held;
}

/* __ExecViewAng(a0 the AC): the game's own look up and down, after which the mouse's moves go on top. */
void View(lifted::Context& c) {
    const u32 ac = u32(c.r[4]);
    g_view(c);
    if (ac != g_ac || (!g_center && g_dx == 0.0f && g_dy == 0.0f)) return;
    const bool center = std::exchange(g_center, false);
    const float dx = std::exchange(g_dx, 0.0f), dy = std::exchange(g_dy, 0.0f);
    // not while the game holds the view itself
    if (s8(Read(Read(ac + g_game->ac_private, 4) + g_game->gaze_lock, 1)) != -1) return;

    const float radians = kRadiansPerPixel * float(MouseSensitivity()) / 100.0f;
    const float up = ps2host::SettingOn("invert_mouse_y", false) ? dy : -dy;
    const u32 yaw = ac + g_game->yaw, pitch = ac + g_game->view + 0x10, pitch_speed = ac + g_game->view + 0x20,
              hold = ac + g_game->view + 4;
    WriteFloat(yaw, std::remainder(ReadFloat(yaw) + dx * radians, 6.2831853f));
    if (center || up != 0.0f) {
        WriteFloat(pitch, std::clamp((center ? 0.0f : ReadFloat(pitch)) + up * radians, -kPitchLimit, kPitchLimit));
        WriteFloat(pitch_speed, 0.0f);      // or the game's own look speed carries on
        // the game's own centering holds the view until the stick is pushed, and wouldn't work again after the mouse
        Write(hold, 0, 4);
    }
}

/* Every pad read: the menus' buttons, while no mission is taking input. */
u16 Menus() {
    if (g_in_mission && !ps2host::PcMenuOpen() && ps2host::FrameNumber() - g_mission_frame <= kMissionGone) {
        // Escape pauses
        return Key(VK_ESCAPE) ? keys::Bit(keys::kStart) : 0;
    }
    if (g_in_mission) g_stale = 0xFFFF;
    g_in_mission = false;
    g_injected = 0;
    g_center = false;
    g_dx = g_dy = 0.0f;
    Capture(false);
    if (ps2host::PcMenuOpen()) return 0;

    u16 held = 0;
    const std::pair<int, int> menu_keys[] = {{'W', keys::kUp},      {'A', keys::kLeft},       {'S', keys::kDown},
                                             {'D', keys::kRight},   {VK_SPACE, keys::kCross}, {VK_ESCAPE, keys::kCircle}};
    for (const auto& [key, button] : menu_keys)
        if (Key(key)) held |= keys::Bit(button);
    const ps2host::HostMouseState mouse = Mouse();
    const u32 buttons = mouse.held | mouse.pressed;
    if (buttons & 1) held |= keys::Bit(keys::kCross);
    if (buttons & 4) held |= keys::Bit(keys::kCircle);
    g_wheel.Turn(mouse.wheel);
    if (const int notch = g_wheel.Take()) held |= keys::Bit(notch > 0 ? keys::kUp : keys::kDown);
    g_stale &= held;
    return held & u16(~g_stale);
}

u16 ReadPad() {
    const u16 held = Menus();
    UpdatePrompts(held || g_injected);
    return held;
}

}  // namespace

int MouseSensitivity() { return std::clamp(std::atoi(ps2host::Setting("mouse_sensitivity", "100").c_str()), 10, 300); }

void RegisterControls(const Controls& game, const ps2host::FunctionEntry* functions, std::size_t count,
                      const ps2host::OverlayEntry* overlays, std::size_t overlay_count) {
    g_game = &game;
    ps2host::SetPadHook(ReadPad);
    const auto find = [](const ps2host::FunctionEntry* table, std::size_t size, u32 address) {
        return std::lower_bound(table, table + size, address, [](const ps2host::FunctionEntry& entry, u32 at) {
                   return entry.address < at;
               })->function;
    };
    g_input = find(functions, count, game.input_update);
    ps2host::Override(game.input_update, Input, "mouse and keyboard");
    if (!game.view_overlay) {
        g_view = find(functions, count, game.view_angle);
        ps2host::Override(game.view_angle, View, "mouse look");
        return;
    }
    for (std::size_t i = 0; i < overlay_count; ++i)
        if (std::strcmp(overlays[i].name, game.view_overlay) == 0) {
            g_view = find(overlays[i].table, overlays[i].count, game.view_angle);
            ps2host::OverrideInOverlay(game.view_overlay, game.view_angle, View, "mouse look");
        }
}

}  // namespace open_sky
