// The PC settings panel: F9, or L3 and R3 together, over the running game. It's docked on the left so you can see what
// a change does, and every change applies right away and is saved.
// It takes the place of the engine's own panel, which is only plain text on Linux. The look is Layered's.

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <vector>

#include "affogato_ui.h"
#include "games.h"
#include "ps2host/bindings.h"
#include "ps2host/platform.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"
#include "ps2host/texture_pack.h"

namespace open_sky {
namespace {

namespace keys = ps2host::bindings;
using Clock = std::chrono::steady_clock;

// ------------------------------------------------------------------ The settings

struct Setting {
    const char* tab;
    const char* key;            // in pc_settings.ini
    const char* label;
    const char* help;
    std::string fallback;                   // what it is until someone changes it
    std::vector<const char*> values = {};   // a choice, with a label for each value
    std::vector<const char*> labels = {};
    int low = 0, high = 0, step = 0;        // a slider, when there's a step
    const char* unit = "";
    std::string (*get)() = nullptr;         // only for what the host keeps itself, the rest is read from the settings
    void (*set)(const std::string&) = nullptr;
    bool (*shown)() = nullptr;
    int input = -1;                         // a key, for this button of the controller
};

std::string OnOff(bool on) { return on ? "on" : "off"; }

const std::vector<Setting>& Settings() {
    static const std::vector<Setting> settings = [] {
        const std::vector<const char*> off_on = {"off", "on"}, off_on_labels = {"Off", "On"};
        std::vector<Setting> all = {
            {.tab = "DISPLAY", .key = "resolution", .label = "Resolution",
             .help = "The resolution the game is drawn at. Higher is sharper and costs more GPU, and 6x is 4K.",
             .fallback = "original",
             .values = {"original", "2x", "3x", "4x", "5x", "6x", "display"},
             .labels = {"1x (640x448)", "2x (1280x896)", "3x (1920x1344)", "4x (2560x1792)", "5x (3200x2240)",
                        "6x (3840x2688)", "Match the screen"}},
            {.tab = "DISPLAY", .key = "aspect", .label = "Aspect ratio",
             .help = "The shape of the picture. A wider one shows more to the sides, and the menus keep their shape.",
             .fallback = "4:3", .values = {"4:3", "16:10", "16:9", "21:9", "32:9", "auto"},
             .labels = {"4:3", "16:10", "16:9", "21:9", "32:9", "Fill the window"},
             .set = ps2host::SetWindowAspect},
            {.tab = "DISPLAY", .key = "fullscreen", .label = "Fullscreen",
             .help = "Play in a window or on the whole screen. F11 switches it too.",
             .fallback = "off", .values = off_on, .labels = off_on_labels,
             .get = [] { return OnOff(ps2host::WindowFullscreen()); },
             .set = [](const std::string& v) { ps2host::SetWindowFullscreen(v == "on"); }},
            {.tab = "DISPLAY", .key = "fullscreen_mode", .label = "Fullscreen mode",
             .help = "Borderless doesn't flicker and keeps your other screens usable. Exclusive switches the screen to 60 "
                     "or 120 Hz, so motion is even.",
             .fallback = "borderless", .values = {"borderless", "exclusive"}, .labels = {"Borderless", "Exclusive"},
             .set = ps2host::SetWindowFullscreenMode},
            {.tab = "DISPLAY", .key = "vsync", .label = "V-sync",
             .help = "Waits for the screen's refresh, so the picture never tears.",
             .fallback = "off", .values = off_on, .labels = off_on_labels,
             .get = [] { return OnOff(ps2host::WindowVsync()); },
             .set = [](const std::string& v) { ps2host::SetWindowVsync(v == "on"); }},
            {.tab = "DISPLAY", .key = "vrr", .label = "VRR",
             .help = "For a G-Sync or FreeSync screen: its refresh follows the game.",
             .fallback = "off", .values = off_on, .labels = off_on_labels,
             .get = [] { return OnOff(ps2host::WindowVrr()); },
             .set = [](const std::string& v) { ps2host::SetWindowVrr(v == "on"); }},
            {.tab = "DISPLAY", .key = "frame_pacing", .label = "Frame pacing",
             .help = "Shows the pictures at an even pace, so motion stays smooth.",
             .fallback = "on", .values = off_on, .labels = off_on_labels},
            {.tab = "DISPLAY", .key = "refresh_lock", .label = "Refresh lock",
             .help = "Keeps the game in step with the screen's refresh. It does nothing while VRR is on.",
             .fallback = "on", .values = off_on, .labels = off_on_labels},
            {.tab = "DISPLAY", .key = "hdr", .label = "HDR",
             .help = "Brighter highlights on a screen with HDR turned on. Other screens stay as they are.",
             .fallback = "off", .values = off_on, .labels = off_on_labels,
             .get = [] { return OnOff(ps2host::WindowHdr()); },
             .set = [](const std::string& v) { ps2host::SetWindowHdr(v == "on"); }},
            {.tab = "DISPLAY", .key = "hdr_peak_nits", .label = "HDR peak brightness",
             .help = "How bright your screen gets in HDR. Use the peak brightness it's sold with.",
             .fallback = "1000", .low = 400, .high = 2000, .step = 100, .unit = " NITS",
             .get = [] { return std::to_string(ps2host::WindowHdrPeakNits()); },
             .set = [](const std::string& v) { ps2host::SetWindowHdrPeakNits(std::atoi(v.c_str())); },
             .shown = ps2host::WindowHdr},
            {.tab = "DISPLAY", .key = "hdr_paper_white", .label = "HDR paper white",
             .help = "How bright plain white and the menus are in HDR. Raise it for a bright room.",
             .fallback = "200", .low = 100, .high = 400, .step = 25, .unit = " NITS",
             .get = [] { return std::to_string(ps2host::WindowHdrPaperWhite()); },
             .set = [](const std::string& v) { ps2host::SetWindowHdrPaperWhite(std::atoi(v.c_str())); },
             .shown = ps2host::WindowHdr},
            {.tab = "GRAPHICS", .key = "antialiasing", .label = "Anti-aliasing",
             .help = "Smooths the edges in the finished picture. FXAA is soft and cheap, SMAA is sharper.",
             .fallback = "off", .values = {"off", "fxaa", "smaa"}, .labels = {"Off", "FXAA", "SMAA"},
             .set = ps2host::SetWindowAntiAliasing},
            {.tab = "GRAPHICS", .key = "msaa", .label = "MSAA",
             .help = "Draws the edges of the 3D with 2 to 8 samples a pixel, so they're clean and steady. It costs GPU.",
             .fallback = "off", .values = {"off", "2x", "4x", "8x"}, .labels = {"Off", "2x", "4x", "8x"},
             .set = [](const std::string& v) {
                 ps2host::SetSetting("msaa", v);
                 ps2host::ApplyGraphicsEnhancements();
             }},
            {.tab = "GRAPHICS", .key = "motion_blur", .label = "Motion blur",
             .help = "The games' own blur, which mixes the last picture into the next one. Off is sharper in motion.",
             .fallback = "on", .values = off_on, .labels = off_on_labels},
            {.tab = "GRAPHICS", .key = "texture_pack", .label = "Texture pack",
             .help = "Uses the textures of your texture pack instead of the game's. Tab switches it too.",
             .fallback = "on", .values = off_on, .labels = off_on_labels,
             .get = [] { return OnOff(ps2host::texture_pack::Enabled()); },
             .set = [](const std::string& v) {
                 ps2host::texture_pack::SetEnabled(v == "on");
                 ps2host::SetSetting("texture_pack", v);
             },
             .shown = [] { return ps2host::texture_pack::Count() > 0; }},
            {.tab = "GRAPHICS", .key = "gpu_boost", .label = "GPU boost",
             .help = "Keeps the GPU's clocks up so a new scene doesn't hitch. Off saves battery.",
             .fallback = "on", .values = off_on, .labels = off_on_labels,
             .get = [] { return OnOff(ps2host::WindowGpuBoost()); },
             .set = [](const std::string& v) { ps2host::SetWindowGpuBoost(v == "on"); }},
            {.tab = "GRAPHICS", .key = "fps_counter", .label = "FPS counter",
             .help = "Shows the pictures a second in the corner, once this panel is closed. F1 switches it too.",
             .fallback = "off", .values = off_on, .labels = off_on_labels},
            {.tab = "GRAPHICS", .key = "fps_detail", .label = "GPU load",
             .help = "Shows how busy the GPU is under the FPS counter, when that's on.",
             .fallback = "off", .values = off_on, .labels = off_on_labels},
            {.tab = "AUDIO", .key = "master_volume", .label = "Master volume",
             .help = "How loud the game is.",
             .fallback = "50", .low = 0, .high = 100, .step = 5, .unit = "%",
             .get = [] { return std::to_string(ps2host::AudioVolume()); },
             .set = [](const std::string& v) { ps2host::SetAudioVolume(std::atoi(v.c_str())); }},
            {.tab = "MOUSE", .key = "mouse_sensitivity", .label = "Sensitivity",
             .help = "How far the mouse turns the AC and its view in a mission.",
             .fallback = "100", .low = 10, .high = 300, .step = 10, .unit = "%"},
            {.tab = "MOUSE", .key = "invert_mouse_y", .label = "Invert Y",
             .help = "Moving the mouse up looks down.",
             .fallback = "off", .values = off_on, .labels = off_on_labels},
        };
        // the engine's own keys, which it doesn't let a port read
        const std::pair<int, int> defaults[] = {
            {keys::kUp, VK_UP}, {keys::kDown, VK_DOWN}, {keys::kLeft, VK_LEFT}, {keys::kRight, VK_RIGHT},
            {keys::kCross, 'X'}, {keys::kCircle, 'C'}, {keys::kSquare, 'Z'}, {keys::kTriangle, 'V'},
            {keys::kL1, 'Q'}, {keys::kR1, 'E'}, {keys::kL2, '1'}, {keys::kR2, '3'},
            {keys::kL3, 0}, {keys::kR3, 0}, {keys::kStart, VK_RETURN}, {keys::kSelect, VK_BACK}};
        for (const auto& [input, key] : defaults) {
            const char* name = key ? keys::KeyName(key) : "NONE";
            all.push_back({.tab = "KEYBOARD", .key = keys::InputKey(input),
                           .label = keys::ButtonName(input, keys::Style::kPlayStation),
                           .help = "The key for this button of the controller. If another button has the key, they swap.",
                           .fallback = name ? name : "", .input = input});
        }
        return all;
    }();
    return settings;
}

std::string ValueOf(const Setting& s) {
    if (s.input >= 0) {
        const char* name = keys::KeyName(keys::GameKeys().physical[s.input]);
        return name ? name : "NONE";
    }
    if (s.get) return s.get();
    if (s.values.size() == 2 && std::string(s.values[0]) == "off")
        return OnOff(ps2host::SettingOn(s.key, s.fallback == "on"));
    return ps2host::Setting(s.key, s.fallback);
}

std::string Shown(const Setting& s, const std::string& value) {
    for (std::size_t i = 0; i < s.values.size(); ++i)
        if (value == s.values[i]) return ui::ToUpper(s.labels[i]);
    return value + s.unit;
}

void Apply(const Setting& s, const std::string& value) {
    if (s.set) s.set(value);
    else ps2host::SetSetting(s.key, value);
}

void Reset(const Setting& s) {
    if (s.input < 0) {
        Apply(s, s.fallback);
        ps2host::RemoveSetting(s.key);
    } else if (const int key = keys::KeyByName(s.fallback)) {
        keys::SetGameKey(s.input, key);
    } else {
        // SetGameKey can't take a key away: no key counts as a key there, so it would hand this one to the next button
        // without one. The table behind GameKeys isn't const, only the way to it is.
        keys::Table& table = const_cast<keys::Table&>(keys::GameKeys());
        table.physical[s.input] = 0;
        keys::Save(keys::Device::kKeyboard, "game", table);
    }
}

// ------------------------------------------------------------------ The panel

enum Button { kToggle, kUp, kDown, kLeft, kRight, kAccept, kBack, kDefault, kTabBefore, kTabAfter, kButtonCount };
using Buttons = std::array<bool, kButtonCount>;

const char* const kTabs[] = {"DISPLAY", "GRAPHICS", "AUDIO", "KEYBOARD", "MOUSE"};
constexpr int kTabCount = int(std::size(kTabs));
constexpr float kRowHeight = 41.0f;

class Panel {
public:
    bool HasInput() const { return open_ || releasing_; }

    void Open() {
        if (open_) return;
        open_ = true;
        binding_ = sliding_ = -1;
        message_.clear();
        drawn_.clear();
        ps2host::PanelMouseState stale;     // clicks from while the game was running
        ps2host::TakePanelMouse(&stale);
    }

    // Once a frame.
    void Update() {
        const Buttons held = ReadButtons();
        presses_.Update(held);
        const bool was_open = open_;
        if (presses_.pressed[kToggle]) {
            if (open_) Close();
            else Open();
        } else if (open_) {
            ps2host::PanelMouseState mouse;
            if (!ps2host::TakePanelMouse(&mouse) || !mouse.over) mouse = {};
            if (mouse.moved || mouse.pressed) style_ = ui::PromptStyle::kKeyboard;
            if (binding_ >= 0) AwaitKey(presses_.pressed[kBack] || (mouse.pressed & 4u));
            else if (presses_.pressed[kBack] || (mouse.pressed & 4u)) Close();
            else HandleButtons(), HandleMouse(mouse);
        }
        // the game doesn't get the button that closed the panel
        const bool any = std::find(held.begin(), held.end(), true) != held.end();
        releasing_ = !open_ && any && (was_open || releasing_);
        if (open_) DrawIfChanged();
    }

    // Every tab as a picture, for boot_test.py.
    bool Dump(const std::filesystem::path& folder) {
        bool ok = true;
        for (tab_ = 0; tab_ < kTabCount; ++tab_) {
            std::vector<u32> pixels;
            int w = 0, h = 0;
            Draw(1280, 720, &pixels, &w, &h);
            ok &= ui::WriteBmp((folder / (std::string("settings_") + kTabs[tab_] + ".bmp")).string(), pixels, u32(w), u32(h));
        }
        return ok;
    }

private:
    // -------------------------------------------------------------- State

    std::vector<const Setting*> Rows() const {
        std::vector<const Setting*> rows;
        for (const Setting& s : Settings())
            if (std::string(s.tab) == kTabs[tab_] && (!s.shown || s.shown())) rows.push_back(&s);
        return rows;
    }

    void Close() {
        open_ = false;
        ps2host::SetWindowPanel({}, 0, 0);
    }

    void Say(const std::string& text) {
        message_ = text;
        message_until_ = Clock::now() + std::chrono::seconds(4);
    }

    void GoToTab(int tab) {
        tab_ = (tab + kTabCount) % kTabCount;
        row_ = scroll_ = 0;
        message_.clear();
    }

    void Change(const Setting& s, int by) {
        message_.clear();
        if (s.input >= 0) {
            binding_ = row_;
            binding_ready_ = false;
            binding_until_ = Clock::now() + std::chrono::seconds(6);
        } else if (s.step) {
            SetSlider(s, std::atoi(ValueOf(s).c_str()) + by * s.step);
        } else {
            const int count = int(s.values.size());
            const auto at = std::find(s.values.begin(), s.values.end(), ValueOf(s));
            const int now = at == s.values.end() ? 0 : int(at - s.values.begin());
            Apply(s, s.values[std::size_t((now + by + count) % count)]);
        }
    }

    static void SetSlider(const Setting& s, int value) {
        const int steps = int(std::lround(float(value - s.low) / float(s.step)));
        const std::string next = std::to_string(std::clamp(s.low + steps * s.step, s.low, s.high));
        if (next != ValueOf(s)) Apply(s, next);
    }

    void ResetRow() {
        const std::vector<const Setting*> rows = Rows();
        if (row_ >= int(rows.size())) return ResetTab();
        Reset(*rows[std::size_t(row_)]);
        Say(std::string(rows[std::size_t(row_)]->label) + " is back to its default.");
    }

    void ResetTab() {
        for (const Setting& s : Settings())     // the ones that aren't shown right now too
            if (std::string(s.tab) == kTabs[tab_]) Reset(s);
        Say("Everything on this tab is back to its default.");
    }

    // Takes the first key that goes down, once every key has been let go.
    void AwaitKey(bool cancel) {
        const Setting& s = *Rows()[std::size_t(binding_)];
        if (cancel || Clock::now() > binding_until_) {
            binding_ = -1;
            return;
        }
        if (!binding_ready_) {
            binding_ready_ = !keys::AnyKeyDown();
            return;
        }
        for (const int key : keys::BindableKeys()) {
            if (!Focused() || !ps2host::HostKeyDown(key)) continue;
            keys::SetGameKey(s.input, key);
            Say(std::string(s.label) + " is now " + keys::KeyName(key) + ".");
            binding_ = -1;
            return;
        }
    }

    // -------------------------------------------------------------- Input

    static bool Focused() { return ps2host::WindowFocused() || ps2host::KeysScripted(); }

    Buttons ReadButtons() {
        Buttons held{};
        if (!Focused()) return held;
        auto key = [](int vk) { return ps2host::HostKeyDown(vk); };
        held = {key(VK_F9), key(VK_UP), key(VK_DOWN), key(VK_LEFT), key(VK_RIGHT), key(VK_RETURN), key(VK_ESCAPE),
                key(VK_DELETE) || key(VK_BACK), key('Q') || key(VK_PRIOR), key('E') || key(VK_NEXT)};
        if (std::find(held.begin(), held.end(), true) != held.end()) style_ = ui::PromptStyle::kKeyboard;
        ps2host::HostPadState pad;
        if (!ps2host::HostPad(&pad)) return held;
        auto down = [&](int button) { return (pad.buttons & keys::Bit(button)) != 0; };
        // only the D-pad, as a stick that doesn't rest in the middle would keep changing things
        const Buttons on_pad = {down(keys::kL3) && down(keys::kR3), down(keys::kUp), down(keys::kDown), down(keys::kLeft),
                                down(keys::kRight), down(keys::kCross), down(keys::kCircle), down(keys::kTriangle),
                                down(keys::kL1), down(keys::kR1)};
        for (int i = 0; i < kButtonCount; ++i) {
            if (!on_pad[std::size_t(i)]) continue;
            held[std::size_t(i)] = true;
            style_ = ui::PadStyle(pad);
        }
        return held;
    }

    void HandleButtons() {
        const auto& pressed = presses_.pressed;
        const auto& repeated = presses_.repeated;
        const std::vector<const Setting*> rows = Rows();
        const int count = int(rows.size()) + 1;     // the last one is RESET TAB
        row_ = std::min(row_, count - 1);
        if (repeated[kUp]) MoveTo((row_ + count - 1) % count);
        if (repeated[kDown]) MoveTo((row_ + 1) % count);
        if (row_ < int(rows.size())) {
            const Setting& s = *rows[std::size_t(row_)];
            // holding a direction only runs a slider, as a choice can rebuild the whole picture on every step
            const auto& sideways = s.step ? repeated : pressed;
            if (sideways[kLeft] && s.input < 0) Change(s, -1);
            if (sideways[kRight] && s.input < 0) Change(s, +1);
            if (pressed[kAccept]) Change(s, +1);
        } else if (pressed[kAccept]) {
            ResetTab();
        }
        if (pressed[kDefault]) ResetRow();
        if (pressed[kTabBefore]) GoToTab(tab_ - 1);
        if (pressed[kTabAfter]) GoToTab(tab_ + 1);
    }

    void MoveTo(int row) {
        row_ = row;
        message_.clear();
        const int rows = int(Rows().size());
        if (row_ < rows) scroll_ = std::clamp(scroll_, row_ - VisibleRows() + 1, row_);
        scroll_ = std::clamp(scroll_, 0, std::max(0, rows - VisibleRows()));
    }

    void HandleMouse(const ps2host::PanelMouseState& mouse) {
        if (binding_ >= 0 || !open_ || scale_ <= 0.0f) return;
        const float x = mouse.px / scale_, y = mouse.py / scale_;
        const bool click = (mouse.pressed & 1u) != 0;
        const std::vector<const Setting*> rows = Rows();
        auto slide = [&](const Setting& s) {
            const ui::RectF bar = SliderBar(0);
            SetSlider(s, s.low + int(std::lround(std::clamp((x - bar.x) / bar.w, 0.0f, 1.0f) * float(s.high - s.low))));
        };
        if (sliding_ >= 0) {        // on until the button is let go, even off the bar
            if ((mouse.held & 1u) && sliding_ < int(rows.size())) return slide(*rows[std::size_t(sliding_)]);
            sliding_ = -1;
        }
        if (!mouse.over || x > width_) return;
        if (mouse.wheel != 0.0f)
            scroll_ = std::clamp(scroll_ - int(std::lround(mouse.wheel)), 0, std::max(0, int(rows.size()) - VisibleRows()));
        if (click) {
            if (TabButton(false).Contains(x, y)) return GoToTab(tab_ - 1);
            if (TabButton(true).Contains(x, y)) return GoToTab(tab_ + 1);
            for (int i = 0; i < kTabCount; ++i)
                if (TabRect(i).Contains(x, y)) return GoToTab(i);
            if (default_hint_.Contains(x, y)) return ResetRow();
            if (back_hint_.Contains(x, y)) return Close();
        }
        if ((mouse.moved || click) && ResetButton().Contains(x, y)) {
            row_ = int(rows.size());
            if (click) ResetTab();
            return;
        }
        for (int i = scroll_; i < int(rows.size()) && i < scroll_ + VisibleRows(); ++i) {
            const ui::RectF row = RowRect(i - scroll_);
            if (!(mouse.moved || click) || !row.Contains(x, y)) continue;
            if (row_ != i) message_.clear();
            row_ = i;
            if (!click) return;
            const Setting& s = *rows[std::size_t(i)];
            const ui::RectF bar = SliderBar(0), value = ValueRect(0);
            if (s.step && x >= bar.x - 6.0f && x <= bar.x + bar.w + 6.0f) {
                sliding_ = i;
                return slide(s);
            }
            return Change(s, s.input < 0 && x >= value.x && x < value.x + 30.0f ? -1 : +1);     // the left arrow goes back
        }
    }

    // -------------------------------------------------------------- Layout, for a panel 540x720 or larger

    int VisibleRows() const { return std::max(1, int((height_ - 351.0f) / kRowHeight)); }
    ui::RectF MainBox() const { return {14.0f, 58.0f, width_ - 28.0f, height_ - 248.0f}; }
    ui::RectF InfoBox() const { return {14.0f, height_ - 180.0f, width_ - 28.0f, 130.0f}; }
    ui::RectF Foot() const { return {14.0f, height_ - 42.0f, width_ - 28.0f, 30.0f}; }
    ui::RectF TabButton(bool after) const { return {after ? width_ - 54.0f : 26.0f, 74.0f, 28.0f, 22.0f}; }
    ui::RectF TabRect(int i) const {
        const float w = (width_ - 116.0f) / kTabCount;
        return {58.0f + w * float(i) + 2.0f, 70.0f, w - 4.0f, 30.0f};
    }
    ui::RectF RowRect(int i) const { return {26.0f, 110.0f + kRowHeight * float(i), width_ - 58.0f, kRowHeight}; }
    ui::RectF ValueRect(int i) const { return {width_ - 268.0f, RowRect(i).y, 232.0f, kRowHeight}; }
    ui::RectF SliderBar(int i) const { return {width_ - 238.0f, RowRect(i).y + 15.5f, 98.0f, 10.0f}; }
    ui::RectF ResetButton() const {
        const ui::RectF box = MainBox();
        return {box.x + box.w - 154.0f, box.y + box.h - 42.0f, 136.0f, 32.0f};
    }

    // -------------------------------------------------------------- Drawing

    std::string Message() const { return Clock::now() < message_until_ ? message_ : ""; }

    void DrawIfChanged() {
        u32 window_w = 1280, window_h = 720;
        ps2host::WindowPixelSize(&window_w, &window_h);
        std::string now = Message();
        for (const int part : {tab_, row_, scroll_, binding_, int(style_), int(window_w), int(window_h)})
            now += "/" + std::to_string(part);
        for (const Setting* s : Rows()) now += "|" + ValueOf(*s);
        if (now == drawn_) return;
        drawn_ = now;
        std::vector<u32> pixels;
        int w = 0, h = 0;
        Draw(int(window_w), int(window_h), &pixels, &w, &h);
        ps2host::SetWindowPanel(std::move(pixels), u32(w), u32(h), ps2host::WindowPanelAlign::kLeftDock);
    }

    static const std::vector<u32>& Backdrop(int w, int h, float s) {
        static std::vector<u32> pixels;
        static int made_w = 0, made_h = 0;
        if (made_w == w && made_h == h) return pixels;
        made_w = w, made_h = h;
        pixels.assign(std::size_t(w) * std::size_t(h), 0);
        ui::Canvas canvas{w, h, &pixels};
        canvas.FillRectGradV(0, 0, w, h, ui::kBgMid, ui::kVoid);
        const float x = float(w) * 1.12f, y = float(h) * 0.34f;
        for (const auto& [to_x, to_y] : {std::pair{-0.4f, 1.15f}, {-0.5f, 0.55f}, {-0.5f, -0.05f}, {0.25f, -0.35f}})
            canvas.DrawLineAA(x, y, float(w) * to_x, float(h) * to_y, ui::WithAlpha(ui::kLine, 40), std::max(1.0f, s));
        const int edge = std::max(2, int(std::lround(2.0f * s)));
        canvas.FillRect(w - edge, 0, edge, h, ui::kLine);
        return pixels;
    }

    void Draw(int window_w, int window_h, std::vector<u32>* pixels, int* w, int* h) {
        // at most 45% of the window, so the game next to it stays visible
        *h = std::max(240, window_h);
        *w = std::clamp(int(float(*h) * 0.75f), std::min(window_w, 320), std::max(std::min(window_w, 320), int(float(window_w) * 0.45f)));
        const float s = std::min(float(*w) / 540.0f, float(*h) / 720.0f);
        scale_ = s;
        width_ = float(*w) / s;
        height_ = float(*h) / s;

        const std::vector<const Setting*> rows = Rows();
        row_ = std::min(row_, int(rows.size()));
        scroll_ = std::clamp(scroll_, 0, std::max(0, int(rows.size()) - VisibleRows()));
        *pixels = Backdrop(*w, *h, s);
        ui::Canvas canvas{*w, *h, pixels};

        const auto At = [s](const ui::RectF& r) -> ui::RectF { return {r.x * s, r.y * s, r.w * s, r.h * s}; };
        const auto Px = [s](float size) { return std::max(8, int(std::lround(size * s))); };
        const float line = std::max(1.0f, s);

        ui::DrawTextCenteredV(canvas, ui::kOrbitron900, Px(24), 2.8f * s, "PC SETTINGS", 14.0f * s, 12.0f * s, 38.0f * s,
                              ui::kWhite);
        const float title_w = ui::MeasureText(ui::kOrbitron900, Px(24), 2.8f * s, "PC SETTINGS");
        const float bar_x = 26.0f * s + title_w;
        canvas.DrawRightSlantBox(bar_x, 23.0f * s, float(*w) - 14.0f * s - bar_x, 16.0f * s, 10.0f * s,
                                 ui::WithAlpha(ui::kLine, 130), ui::WithAlpha(ui::kLine, 36), ui::kLine, line);

        const ui::RectF box = At(MainBox());
        canvas.DrawChamferPanel(box.x, box.y, box.w, box.h, 12.0f * s, ui::kPanelBg, ui::kLine, true, s);
        ui::DrawTabButton(canvas, At(TabButton(false)), false, style_, s);
        ui::DrawTabButton(canvas, At(TabButton(true)), true, style_, s);
        for (int i = 0; i < kTabCount; ++i) {
            const ui::RectF r = At(TabRect(i));
            const bool active = i == tab_;
            canvas.DrawSlantBox(r.x, r.y, r.w, r.h, 6.0f * s, active ? ui::kAccent : ui::WithAlpha(ui::kPanel2Bg, 130),
                                active ? ui::kAccent : ui::kLineDim, line);
            ui::DrawTextCentered(canvas, ui::kOrbitron700, Px(11), 0.6f * s, kTabs[i], r.x, r.y, r.w, r.h,
                                 active ? ui::kVoid : ui::kMute);
        }

        for (int i = scroll_; i < int(rows.size()) && i < scroll_ + VisibleRows(); ++i)
            DrawRow(canvas, *rows[std::size_t(i)], i, s);
        if (int(rows.size()) > VisibleRows()) {
            const float x = (width_ - 28.0f) * s, y = 112.0f * s, track = (kRowHeight * float(VisibleRows()) - 4.0f) * s;
            const float part = track / float(rows.size());
            canvas.FillRect(int(x), int(y), int(4.0f * s), int(track), ui::WithAlpha(ui::kLine, 60));
            canvas.FillRect(int(x), int(y + part * float(scroll_)), int(4.0f * s), int(part * float(VisibleRows())), ui::kIce);
        }

        const bool on_reset = row_ == int(rows.size());
        const ui::RectF reset = At(ResetButton());
        canvas.DrawSlantBox(reset.x, reset.y, reset.w, reset.h, 8.0f * s, ui::WithAlpha(ui::kLine, on_reset ? 150 : 77),
                            on_reset ? ui::kAccent : ui::kLine, on_reset ? 2.0f * line : line);
        ui::DrawTextCentered(canvas, ui::kOrbitron700, Px(11.5f), 1.2f * s, "RESET TAB", reset.x, reset.y, reset.w, reset.h,
                             on_reset ? ui::kWhite : ui::kText);
        ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Px(14), 0.6f * s, "Changes apply right away", 30.0f * s, reset.y,
                              reset.h, ui::kMute);

        DrawInfo(canvas, on_reset ? nullptr : rows[std::size_t(row_)], s);
        const std::vector<ui::RectF> hints = ui::DrawPromptHints(
            canvas, At(Foot()),
            {{ui::PromptAction::kDefault, "DEFAULT"}, {ui::PromptAction::kSelect, "CHANGE"}, {ui::PromptAction::kBack, "CLOSE"}},
            style_, s);
        default_hint_ = {hints[0].x / s, hints[0].y / s, hints[0].w / s, hints[0].h / s};
        back_hint_ = {hints[2].x / s, hints[2].y / s, hints[2].w / s, hints[2].h / s};
    }

    void DrawRow(ui::Canvas& canvas, const Setting& setting, int i, float s) const {
        const auto Px = [s](float size) { return std::max(8, int(std::lround(size * s))); };
        const bool selected = i == row_;
        const ui::RectF row = RowRect(i - scroll_), value = ValueRect(i - scroll_);
        const float x = row.x * s, y = row.y * s, w = row.w * s, h = row.h * s;
        const int line = std::max(1, int(std::lround(s)));
        if (selected) {
            canvas.FillRect(int(x), int(y), int(w), int(h) - line, ui::WithAlpha(ui::kLine, 100));
            canvas.FillRect(int(x), int(y), std::max(2, int(3.0f * s)), int(h) - line, ui::kAccent);
        }
        canvas.FillRect(int(x), int(y + h) - line, int(w), line, ui::WithAlpha(ui::kLine, 60));

        const std::string now = ValueOf(setting);
        const std::string label = ui::ToUpper(setting.label);
        ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Px(16), 0.8f * s, label, x + 10.0f * s, y, h,
                              selected ? ui::kWhite : ui::kRowText, (value.x - row.x - 24.0f) * s);
        if (now != setting.fallback) {      // a dot on what isn't at its default
            const float after = x + 18.0f * s + ui::MeasureText(ui::kRajdhani600, Px(16), 0.8f * s, label);
            const int dot = std::max(4, int(5.5f * s));
            canvas.FillRect(int(after), int(y + h * 0.5f) - dot / 2, dot, dot, ui::kAmber);
        }

        const float value_x = value.x * s, value_w = value.w * s;
        if (setting.input >= 0) {
            const bool waiting = i == binding_;
            ui::DrawTextCentered(canvas, ui::kOrbitron700, Px(11.5f), 0.6f * s, waiting ? "PRESS A KEY" : now, value_x, y, value_w,
                                 h, waiting ? ui::kAmber : now == "NONE" ? ui::kMute : ui::kWhite);
            return;
        }
        for (const float side : {-1.0f, 1.0f}) {
            const float tip = value_x + (side < 0.0f ? 8.0f * s : value_w - 8.0f * s), middle = y + h * 0.5f;
            const ui::Canvas::Pt arrow[3] = {{tip, middle}, {tip - side * 8.0f * s, middle - 6.0f * s}, {tip - side * 8.0f * s, middle + 6.0f * s}};
            canvas.FillPolygon(arrow, 3, selected ? ui::kAccent : ui::WithAlpha(ui::kLine, 150));
        }
        if (!setting.step) {
            ui::DrawTextCentered(canvas, ui::kOrbitron700, Px(11.5f), 0.6f * s, Shown(setting, now), value_x + 22.0f * s, y,
                                 value_w - 44.0f * s, h, selected ? ui::kWhite : ui::kText);
            return;
        }
        const ui::RectF bar = SliderBar(i - scroll_);
        const float full = std::clamp(float(std::atoi(now.c_str()) - setting.low) / float(setting.high - setting.low), 0.0f, 1.0f);
        canvas.FillRect(int(bar.x * s), int(bar.y * s), int(bar.w * s), int(bar.h * s), ui::kWell);
        canvas.FillRect(int(bar.x * s), int(bar.y * s), int(bar.w * s * full), int(bar.h * s), selected ? ui::kAccent : ui::kLine);
        canvas.StrokeRect(int(bar.x * s), int(bar.y * s), int(bar.w * s), int(bar.h * s), selected ? ui::kIce : ui::kLine, line);
        const float text_x = (bar.x + bar.w + 4.0f) * s;
        ui::DrawTextCentered(canvas, ui::kOrbitron700, Px(11), 0.4f * s, Shown(setting, now), text_x, y,
                             value_x + value_w - 20.0f * s - text_x, h, ui::kWhite);
    }

    // What the row does, the key it's waiting for, or what just happened.
    void DrawInfo(ui::Canvas& canvas, const Setting* setting, float s) const {
        const auto Px = [s](float size) { return std::max(8, int(std::lround(size * s))); };
        const ui::RectF box = InfoBox();
        const float x = box.x * s, y = box.y * s, w = box.w * s, h = box.h * s;
        const std::string message = Message();
        const bool waiting = binding_ >= 0;
        const bool notice = waiting || !message.empty();
        canvas.DrawChamferPanel(x, y, w, h, 12.0f * s, ui::kPanelBg, notice ? ui::kAmber : ui::kLine, true, s);
        const float inside = x + 16.0f * s, inside_w = w - 32.0f * s;
        ui::DrawTextCenteredV(canvas, ui::kRajdhani700, Px(15), 1.6f * s, setting ? ui::ToUpper(setting->label) : "RESET TAB",
                              inside, y + 10.0f * s, 24.0f * s, ui::kWhite);
        if (setting) {
            const std::string fallback = "DEFAULT: " + Shown(*setting, setting->fallback);
            const float fallback_w = ui::MeasureText(ui::kOrbitron700, Px(11), 0.6f * s, fallback);
            ui::DrawTextCenteredV(canvas, ui::kOrbitron700, Px(11), 0.6f * s, fallback, inside + inside_w - fallback_w,
                                  y + 10.0f * s, 24.0f * s, ui::kMute);
        }
        const std::string text = waiting            ? "Press the new key. Esc leaves it as it was."
                                 : notice           ? message
                                 : setting          ? setting->help
                                                    : "Puts everything on this tab back to its default.";
        ui::DrawTextWrapped(canvas, ui::kRajdhani600, Px(15.5f), 20.0f * s, text, inside, y + 42.0f * s, inside_w, h - 50.0f * s,
                            notice ? ui::kAmber : ui::kNoteText);
    }

    bool open_ = false;
    bool releasing_ = false;
    ui::Presses<kButtonCount> presses_;
    ui::PromptStyle style_ = ui::PromptStyle::kKeyboard;
    int tab_ = 0;
    int row_ = 0;           // the row count for RESET TAB
    int scroll_ = 0;
    int sliding_ = -1;      // the row whose slider the mouse has
    int binding_ = -1;      // the row that's waiting for a key
    bool binding_ready_ = false;
    Clock::time_point binding_until_{};
    std::string message_;
    Clock::time_point message_until_{};
    std::string drawn_;     // everything the picture depends on, as it was when last drawn
    float scale_ = 0.0f, width_ = 540.0f, height_ = 720.0f;
    ui::RectF default_hint_{}, back_hint_{};
};

Panel& ThePanel() {
    static Panel panel;
    return panel;
}

// A mistake in the table would only show on the row it's on, so boot_test.py goes through all of them.
bool SettingsMakeSense() {
    bool ok = true;
    for (const Setting& s : Settings()) {
        const bool choice = !s.values.empty() && s.values.size() == s.labels.size() &&
                            std::find(s.values.begin(), s.values.end(), s.fallback) != s.values.end();
        const int start = std::atoi(s.fallback.c_str());
        const bool slider = s.step > 0 && start >= s.low && start <= s.high && (start - s.low) % s.step == 0;
        const bool key = s.input >= 0 && (s.fallback == "NONE" || keys::KeyByName(s.fallback));
        const bool tab = std::find(std::begin(kTabs), std::end(kTabs), std::string(s.tab)) != std::end(kTabs);
        if (tab && choice + slider + key == 1) continue;
        std::fprintf(stderr, "[open-sky] the setting %s is set up wrong\n", s.key);
        ok = false;
    }
    return ok;
}

}  // namespace

void AddSettingsPanel() {
    ps2host::SetCustomPcMenu({[] { ThePanel().Update(); }, [] { return ThePanel().HasInput(); }, [] { ThePanel().Open(); }});
}

bool DumpSettingsPanel(const std::string& folder) { return SettingsMakeSense() && ThePanel().Dump(folder); }

}  // namespace open_sky
