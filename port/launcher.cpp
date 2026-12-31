// The Affogato launcher: finds the player's discs, lets them pick a game and starts it in the same window.
// The look and the screens are Layered's (port/launcher.cpp there), changed to fit up to four discs.

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <future>
#include <string>
#include <thread>
#include <vector>

#include "affogato_ui.h"
#include "games.h"
#include "launcher_assets.h"
#include "ps2host/platform.h"
#include "ps2host/run.h"
#include "ps2host/settings.h"

namespace open_sky {
namespace {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

constexpr int kDesignW = 1280, kDesignH = 720;

// ------------------------------------------------------------------ Discs

struct DiscFile {
    std::string path;
    std::string problem;        // why it can't be played, empty when it can
    bool Ready() const { return !path.empty() && problem.empty(); }
};

struct Picked {
    std::string path;
    std::string problem;
    const Game* game = nullptr;
};

// Each game remembers its own disc, by what that disc boots.
std::string DiscSetting(const Game& game) { return std::string("disc_") + game.executable; }

DiscFile CheckDisc(const std::string& path, const Game& game) {
    DiscFile disc{path, ""};
    if (path.empty()) return disc;
    std::error_code error;
    if (!fs::is_regular_file(path, error)) {
        disc.problem = "isn't there any more";
        return disc;
    }
    const Game* found = GameOnDisc(path, &disc.problem);
    if (found == &game) disc.problem.clear();
    else if (found) disc.problem = std::string("is the disc of ") + found->title;
    return disc;
}

// Checks the discs from last time, and looks through `folders` for any that are missing.
std::vector<DiscFile> FindDiscs(std::vector<std::string> saved, std::vector<fs::path> folders) {
    const std::vector<const Game*>& games = Games();
    std::vector<DiscFile> discs;
    for (std::size_t i = 0; i < games.size(); ++i) discs.push_back(CheckDisc(saved[i], *games[i]));
    for (const fs::path& folder : folders) {
        std::error_code error;
        for (fs::directory_iterator it(folder, error), end; !error && it != end; it.increment(error)) {
            if (std::all_of(discs.begin(), discs.end(), [](const DiscFile& d) { return d.Ready(); })) return discs;
            const std::string type = ui::ToUpper(it->path().extension().string());
            std::error_code unreadable;
            if ((type != ".ISO" && type != ".CHD" && type != ".CUE" && type != ".BIN") || !it->is_regular_file(unreadable))
                continue;
            std::string problem;
            const Game* game = GameOnDisc(it->path().string(), &problem);
            const auto at = std::find(games.begin(), games.end(), game);
            if (at == games.end()) continue;
            DiscFile& disc = discs[std::size_t(at - games.begin())];
            if (!disc.Ready()) disc = {it->path().string(), ""};
        }
    }
    return discs;
}

template <class T>
bool Finished(const std::future<T>& work) {
    return work.valid() && work.wait_for(std::chrono::seconds(0)) == std::future_status::ready;
}

// ------------------------------------------------------------------ Input

enum Button { kUp, kDown, kAccept, kBack, kBrowse, kButtonCount };
using Buttons = std::array<bool, kButtonCount>;

// ------------------------------------------------------------------ The wordmark

// The wordmark at `width` pixels. Halving it first keeps the edges smooth, as SDL only blends the nearest four pixels.
SDL_Surface* Wordmark(int width) {
    static SDL_Surface* scaled = nullptr;
    if (scaled && scaled->w == width) return scaled;
    SDL_Surface* image = SDL_LoadPNG_IO(SDL_IOFromConstMem(kLogoPng, sizeof kLogoPng), true);
    if (!image) return nullptr;
    const int height = std::max(1, width * image->h / image->w);
    auto replace = [&](SDL_Surface* next) {
        SDL_DestroySurface(image);
        image = next;
    };
    while (image && image->w / 2 >= width)
        replace(SDL_ScaleSurface(image, image->w / 2, std::max(1, image->h / 2), SDL_SCALEMODE_LINEAR));
    if (image) replace(SDL_ScaleSurface(image, width, height, SDL_SCALEMODE_LINEAR));
    if (image) replace(SDL_ConvertSurface(image, SDL_PIXELFORMAT_RGBA32));
    SDL_DestroySurface(scaled);
    return scaled = image;
}

// shortcut: only launcher starts get the icon, --disc starts need SetGameIcon from the engine's `layered` branch
void SetWindowIcon() {
    SDL_Window** windows = SDL_GetWindows(nullptr);
    SDL_Surface* icon = SDL_LoadPNG_IO(SDL_IOFromConstMem(kIconPng, sizeof kIconPng), true);
    if (windows && windows[0] && icon) SDL_SetWindowIcon(windows[0], icon);
    SDL_DestroySurface(icon);
    SDL_free(windows);
}

// ------------------------------------------------------------------ The launcher

class Launcher {
public:
    explicit Launcher(ps2host::LauncherContext* context) : context_(context), discs_(Games().size()) {
        std::vector<std::string> saved;
        const std::string last = ps2host::Setting("last_game");
        for (std::size_t i = 0; i < Games().size(); ++i) {
            saved.push_back(ps2host::Setting(DiscSetting(*Games()[i])));
            if (last == Games()[i]->executable) title_at_ = game_at_ = int(i);
        }
        std::error_code error;
        search_ = std::async(std::launch::async, FindDiscs, saved,
                             std::vector<fs::path>{context->player_dir, context->exe_dir, fs::current_path(error)});
    }

    // True when a game was picked, false to close.
    bool Run() {
        ps2host::BeginLauncherWindow("Open Sky \xc2\xb7 Affogato Launcher", float(kDesignW) / kDesignH);
        SetWindowIcon();
        Buttons before = ReadButtons();     // whatever's held as it opens isn't a press
        std::array<Clock::time_point, kButtonCount> repeat_at{};
        const Clock::time_point opened = Clock::now();
        std::vector<u32> frame;
        while (!done_) {
            const Clock::time_point now = Clock::now();
            if (!ps2host::PumpLauncherWindow()) break;
            Poll();

            const Buttons held = ReadButtons();
            Buttons pressed{}, repeated{};
            for (int i = 0; i < kButtonCount; ++i) {
                pressed[i] = held[i] && !before[i];
                if (held[i] && (pressed[i] || (repeat_at[i] != Clock::time_point{} && now >= repeat_at[i]))) {
                    repeated[i] = true;
                    repeat_at[i] = now + std::chrono::milliseconds(pressed[i] ? 340 : 95);
                }
            }
            before = held;

            u32 window_w = kDesignW, window_h = kDesignH;
            ps2host::WindowPixelSize(&window_w, &window_h);
            // The picture is 16:9 in the middle of the window, at the window's own resolution up to 4K.
            const float shown = std::max(0.01f, std::min(float(window_w) / kDesignW, float(window_h) / kDesignH));
            ps2host::PanelMouseState mouse{};
            if (ps2host::TakePanelMouse(&mouse) && mouse.over) {
                if (mouse.moved || mouse.pressed) style_ = ui::PromptStyle::kKeyboard;
                HandleMouse((mouse.px - (float(window_w) - kDesignW * shown) * 0.5f) / shown,
                            (mouse.py - (float(window_h) - kDesignH * shown) * 0.5f) / shown, mouse.moved,
                            (mouse.pressed & 1u) != 0);
            }
            HandleButtons(pressed, repeated);

            const float scale = std::clamp(shown, 0.5f, 3.0f);
            const int w = int(std::lround(kDesignW * scale)), h = int(std::lround(kDesignH * scale));
            const double seconds = std::chrono::duration<double>(now - opened).count();
            Draw(&frame, w, h, float(std::fmod(seconds / 1.8, 1.0)));
            if (!ps2host::PresentLauncherFrame(frame.data(), u32(w), u32(h))) {
                start_ = false;
                break;
            }
            std::this_thread::sleep_until(now + std::chrono::milliseconds(16));
        }
        // The file dialog can't be cancelled from here, and waiting for it would leave a dead window open.
        if (!start_ && browse_.valid()) std::_Exit(0);
        return start_;
    }

    // Both screens as pictures, once the discs have been looked for.
    bool Dump(const fs::path& folder) {
        search_.wait();
        Poll();
        bool ok = true;
        for (const bool assembly : {false, true}) {
            assembly_ = assembly;
            std::vector<u32> frame;
            Draw(&frame, kDesignW, kDesignH, 0.25f);
            ok &= ui::WriteBmp((folder / (assembly ? "launcher_assembly.bmp" : "launcher_title.bmp")).string(), frame,
                               kDesignW, kDesignH);
        }
        return ok;
    }

private:
    static int GameCount() { return int(Games().size()); }
    static int TitleCount() { return GameCount() + 3; }     // the games, ASSEMBLY, DATA FOLDER and EXIT
    static const Game& GameAt(int i) { return *Games()[std::size_t(i)]; }
    const DiscFile& DiscAt(int i) const { return discs_[std::size_t(i)]; }
    bool Searching() const { return search_.valid(); }

    void Say(const std::string& text, bool bad = false) {
        message_ = text;
        message_bad_ = bad;
        message_until_ = Clock::now() + std::chrono::seconds(5);
    }

    void KeepDisc(int i, DiscFile disc) {
        if (disc.Ready() && ps2host::Setting(DiscSetting(GameAt(i))) != disc.path)
            ps2host::SetSetting(DiscSetting(GameAt(i)), disc.path);
        discs_[std::size_t(i)] = std::move(disc);
    }

    // Takes what the disc search and the file dialog came back with.
    void Poll() {
        if (Finished(search_)) {
            std::vector<DiscFile> found = search_.get();
            for (int i = 0; i < GameCount(); ++i) KeepDisc(i, std::move(found[std::size_t(i)]));
        }
        if (Searching() || !Finished(browse_)) return;
        const Picked picked = browse_.get();
        if (picked.path.empty()) return Say("No file chosen.");
        if (!picked.game) return Say(fs::path(picked.path).filename().string() + " " + picked.problem + ".", true);
        // The disc knows which game it is, so it goes there whichever BROWSE it was picked from.
        const int i = int(std::find(Games().begin(), Games().end(), picked.game) - Games().begin());
        KeepDisc(i, {picked.path, ""});
        game_at_ = i;
        if (!assembly_) title_at_ = i;
        Say(std::string(picked.game->title) + " is ready to play.");
    }

    void Browse() {
        if (browse_.valid()) return;
        message_until_ = {};
        const std::string title = std::string("Choose your ") + GameAt(game_at_).title + " disc image";
        browse_ = std::async(std::launch::async, [title] {
            Picked picked;
            picked.path = ps2host::BrowseForDisc(title);
            if (!picked.path.empty()) picked.game = GameOnDisc(picked.path, &picked.problem);
            return picked;
        });
    }

    void Play(int i) {
        if (Searching()) return Say("Still looking for your discs...");
        if (browse_.valid()) return Say("Close the file dialog first.", true);
        if (!DiscAt(i).Ready()) {
            assembly_ = true;
            return Say(std::string("Choose your ") + GameAt(i).title + " disc image first.", true);
        }
        ps2host::SetSetting("last_game", GameAt(i).executable);
        Activate(GameAt(i), context_->player_dir);
        context_->disc_path = DiscAt(i).path;
        start_ = done_ = true;
    }

    void ChooseTitle() {
        const int extra = title_at_ - GameCount();
        if (extra < 0) return Play(title_at_);
        if (extra == 0) assembly_ = true;
        else if (extra == 2) done_ = true;
        else if (!ps2host::OpenFolderWithOs(context_->player_dir)) Say("Couldn't open " + context_->player_dir, true);
    }

    void GoBack() {
        if (assembly_) assembly_ = false;
        else done_ = true;
    }

    // -------------------------------------------------------------- Input

    Buttons ReadButtons() {
        Buttons held{};
        if (!ps2host::WindowFocused()) return held;
        const int keys[kButtonCount] = {VK_UP, VK_DOWN, VK_RETURN, VK_ESCAPE, 'B'};
        for (int i = 0; i < kButtonCount; ++i) held[i] = ps2host::HostKeyDown(keys[i]);
        if (std::find(held.begin(), held.end(), true) != held.end()) style_ = ui::PromptStyle::kKeyboard;
        ps2host::HostPadState pad;
        if (!ps2host::HostPad(&pad)) return held;
        // libpad's bits: 4 up, 6 down, 14 cross, 13 circle, 12 triangle
        auto down = [&](int bit) { return ((pad.buttons >> bit) & 1u) != 0; };
        const Buttons on_pad = {down(4) || pad.sticks[3] < 0x40, down(6) || pad.sticks[3] > 0xC0, down(14), down(13), down(12)};
        for (int i = 0; i < kButtonCount; ++i) {
            if (!on_pad[i]) continue;
            held[i] = true;
            // shortcut: any other pad gets PlayStation marks, as the games show those anyway, until they have their own prompts
            style_ = pad.family == ps2host::ControllerFamily::kXbox ? ui::PromptStyle::kXbox : ui::PromptStyle::kPlayStation;
        }
        return held;
    }

    void HandleButtons(const Buttons& pressed, const Buttons& repeated) {
        int& at = assembly_ ? game_at_ : title_at_;
        const int count = assembly_ ? GameCount() : TitleCount();
        if (repeated[kUp]) at = (at + count - 1) % count;
        if (repeated[kDown]) at = (at + 1) % count;
        if (!assembly_ && title_at_ < GameCount()) game_at_ = title_at_;
        if (pressed[kBrowse] || (assembly_ && pressed[kAccept])) Browse();
        else if (pressed[kAccept]) ChooseTitle();
        else if (pressed[kBack]) GoBack();
    }

    // `x` and `y` are in the 1280x720 the screens are laid out in.
    void HandleMouse(float x, float y, bool moved, bool click) {
        if (click && back_hint_.Contains(x, y)) return GoBack();
        if (assembly_) {
            for (int i = 0; i < GameCount(); ++i) {
                if ((moved || click) && DiscPanel(i).Contains(x, y)) game_at_ = i;
                if (click && BrowseButton(i).Contains(x, y)) return Browse();
            }
            return;
        }
        for (int i = 0; i < TitleCount(); ++i) {
            if (!(moved || click) || !TitleRow(i).Contains(x, y)) continue;
            title_at_ = i;
            if (i < GameCount()) game_at_ = i;
            if (click) return ChooseTitle();
        }
    }

    // -------------------------------------------------------------- Layout (1280x720)

    static ui::RectF TitleRow(int i) { return {52.0f, 144.0f + float(i) * 68.0f, 380.0f, 60.0f}; }
    static ui::RectF DiscPanel(int i) { return {52.0f, 90.0f + float(i) * 131.0f, 1176.0f, 121.0f}; }
    static ui::RectF BrowseButton(int i) {
        const ui::RectF panel = DiscPanel(i);
        return {panel.x + panel.w - 238.0f, panel.y + 44.0f, 220.0f, 38.0f};
    }

    // -------------------------------------------------------------- Drawing

    const char* DiscWord(int i) const {
        return Searching() ? "CHECKING" : DiscAt(i).Ready() ? "READY" : DiscAt(i).path.empty() ? "NOT SET" : "PROBLEM";
    }
    ui::Rgba DiscColour(int i) const {
        return Searching() || DiscAt(i).path.empty() ? ui::kAmber : DiscAt(i).Ready() ? ui::kAccent : ui::kBad;
    }
    std::string DiscLine(int i) const {
        if (Searching()) return "Looking for your discs...";
        if (DiscAt(i).path.empty())
            return std::string("Choose your ") + GameAt(i).title + " disc image (.iso, .chd, or a .cue with its .bin).";
        if (!DiscAt(i).Ready()) return fs::path(DiscAt(i).path).filename().string() + " " + DiscAt(i).problem + ".";
        return "Ready to play.";
    }

    std::string BottomLine(bool* bad) const {
        *bad = false;
        if (Clock::now() < message_until_) {
            *bad = message_bad_;
            return message_;
        }
        if (browse_.valid()) return "Choose the disc image in the file dialog.";
        if (assembly_ || title_at_ < GameCount()) {
            *bad = !Searching() && !DiscAt(game_at_).path.empty() && !DiscAt(game_at_).Ready();
            return DiscLine(game_at_);
        }
        if (title_at_ == GameCount()) return "Set the disc image for each game you own.";
        if (title_at_ == GameCount() + 1) return "Your memory card and settings: " + context_->player_dir;
        return "Close the launcher.";
    }

    void Draw(std::vector<u32>* out, int w, int h, float tunnel) {
        *out = ui::GetSpaceBackdrop(w, h);
        ui::Canvas canvas{w, h, out};
        ui::DrawTunnelRings(canvas, tunnel);
        const float s = float(w) / kDesignW;
        if (assembly_) DrawAssembly(canvas, s);
        else DrawTitle(canvas, s);

        bool bad = false;
        const std::string line = BottomLine(&bad);
        ui::DrawBand(canvas, {36.0f * s, 622.0f * s, 1208.0f * s, 38.0f * s}, line, bad, s);
        const ui::RectF foot{36.0f * s, 672.0f * s, 1208.0f * s, 30.0f * s};
        std::vector<ui::PromptHint> hints = {{ui::PromptAction::kSelect, assembly_ ? "BROWSE" : "SELECT"}};
        if (!assembly_) hints.push_back({ui::PromptAction::kBrowse, "BROWSE"});
        hints.push_back({ui::PromptAction::kBack, assembly_ ? "BACK" : "EXIT"});
        const std::vector<ui::RectF> drawn = ui::DrawPromptHints(canvas, foot, hints, style_, s);
        back_hint_ = {drawn.back().x / s, drawn.back().y / s, drawn.back().w / s, drawn.back().h / s};
        ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(15, s), 0.6f * s, "You need your own disc images. No game files are included.",
                              foot.x, foot.y, foot.h, ui::kMute, drawn.front().x - foot.x - 20.0f * s);
    }

    static int Size(float size, float s) { return std::max(8, int(std::lround(size * s))); }

    static void DrawTab(ui::Canvas& canvas, const char* text, float x, float y, float s) {
        const float w = ui::MeasureText(ui::kRajdhani700, Size(15, s), 2.4f * s, text) + 40.0f * s;
        canvas.DrawRightSlantBox(x, y, w, 26.0f * s, 13.0f * s, ui::WithAlpha(ui::kLine, 120), ui::WithAlpha(ui::kLine, 70),
                                 ui::kLine, std::max(1.0f, 1.1f * s));
        ui::DrawTextCenteredV(canvas, ui::kRajdhani700, Size(15, s), 2.4f * s, text, x + 12.0f * s, y, 26.0f * s, ui::kWhite);
    }

    static void DrawRight(ui::Canvas& canvas, const std::string& text, float right, float y, float h, ui::Rgba colour, float s) {
        const float w = ui::MeasureText(ui::kOrbitron700, Size(13, s), 0.8f * s, text);
        ui::DrawTextCenteredV(canvas, ui::kOrbitron700, Size(13, s), 0.8f * s, text, right - w, y, h, colour);
    }

    void DrawTitle(ui::Canvas& canvas, float s) const {
        const auto S = [s](float v) { return v * s; };
        if (const SDL_Surface* logo = Wordmark(int(std::lround(S(272.0f)))))
            canvas.BlitRgba1To1(int(S(49.0f)), int(S(38.0f)), static_cast<const u8*>(logo->pixels), logo->w, logo->h);
        ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(14, s), S(3.0f),
                              "NEXUS + NINE BREAKER + LAST RAVEN \xc2\xb7 V" OPEN_SKY_VERSION, S(52.0f), S(94.0f), S(22.0f),
                              ui::kMute);

        for (int i = 0; i < TitleCount(); ++i) {
            const ui::RectF row = TitleRow(i);
            const float x = S(row.x), y = S(row.y), w = S(row.w), h = S(row.h);
            const bool selected = i == title_at_, game = i < GameCount();
            static const char* const kExtra[][2] = {{"ASSEMBLY", "Set each game's disc image"},
                                                    {"DATA FOLDER", "Memory card and settings"},
                                                    {"EXIT", "Close the launcher"}};
            const std::string name = game ? GameAt(i).short_name : kExtra[i - GameCount()][0];
            const std::string note = game ? GameAt(i).executable : kExtra[i - GameCount()][1];
            canvas.DrawMenuCutBox(x, y, w, h, S(12.0f), selected ? ui::WithAlpha(ui::kLine, 150) : ui::WithAlpha(ui::kPanel2Bg, 130),
                                  selected ? ui::WithAlpha(ui::kLine, 40) : ui::WithAlpha(ui::kPanel2Bg, 130),
                                  selected ? ui::kIce : ui::kLineDim, std::max(1.0f, S(selected ? 1.4f : 1.0f)));
            if (selected) {
                const ui::Canvas::Pt arrow[3] = {{x + S(6.0f), y + h * 0.5f - S(8.0f)},
                                                 {x + S(16.0f), y + h * 0.5f},
                                                 {x + S(6.0f), y + h * 0.5f + S(8.0f)}};
                canvas.FillPolygon(arrow, 3, ui::kAccent);
            }
            char number[16];
            std::snprintf(number, sizeof number, "%02d", i + 1);
            ui::DrawTextCenteredV(canvas, ui::kOrbitron700, Size(12, s), S(0.8f), number, x + S(24.0f), y, h, ui::kMute);
            const bool dim = game && !DiscAt(i).Ready() && !selected;
            ui::DrawTextCenteredV(canvas, ui::kOrbitron900, Size(19, s), S(1.8f), name, x + S(60.0f), y + S(7.0f), S(26.0f),
                                  dim ? ui::kMute : selected ? ui::kWhite : ui::kRowText, w - S(96.0f));
            ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(15, s), S(0.8f), note, x + S(60.0f), y + S(33.0f), S(20.0f),
                                  selected ? ui::kNoteText : ui::kMute, w - S(96.0f));
            if (game)
                canvas.FillRect(int(x + S(348.0f)), int(y + S(25.0f)), int(S(10.0f)), int(S(10.0f)), DiscColour(i));
        }

        // Every disc at a glance, and the picked game's in full.
        const float panel_h = 58.0f + 32.0f * float(GameCount() + 1), middle = 144.0f + 34.0f * float(TitleCount());
        const float y = S(middle - panel_h * 0.5f), left = S(486.0f), left_w = S(366.0f), right = S(870.0f), right_w = S(358.0f);
        canvas.DrawChamferPanel(left, y, left_w, S(panel_h), S(16.0f), ui::kPanelBg, ui::kLine, true, s);
        canvas.DrawChamferPanel(right, y, right_w, S(panel_h), S(16.0f), ui::kPanelBg, ui::kLine, true, s);
        DrawTab(canvas, "DISCS", left + S(18.0f), y + S(12.0f), s);
        for (int i = 0; i <= GameCount(); ++i) {
            const bool game = i < GameCount();
            const float row = y + S(46.0f + 32.0f * float(i));
            ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(17, s), S(1.2f), game ? GameAt(i).short_name : "MEMORY CARD",
                                  left + S(18.0f), row, S(28.0f), ui::kRowText);
            DrawRight(canvas, game ? DiscWord(i) : "SHARED", left + left_w - S(18.0f), row, S(28.0f),
                      game ? DiscColour(i) : ui::kWhite, s);
        }

        const float inside = right + S(22.0f), inside_w = right_w - S(44.0f), centre = y + S(panel_h * 0.5f);
        canvas.FillRect(int(inside), int(y + S(30.0f)), int(S(10.0f)), int(S(10.0f)), DiscColour(game_at_));
        ui::DrawTextCenteredV(canvas, ui::kRajdhani700, Size(15, s), S(2.8f),
                              Searching() ? "CHECKING DISCS" : DiscAt(game_at_).Ready() ? "READY FOR SORTIE" : "DISC NEEDED",
                              inside + S(18.0f), y + S(22.0f), S(26.0f), DiscColour(game_at_));
        const float natural = ui::MeasureText(ui::kOrbitron900, Size(30, s), S(1.0f), GameAt(game_at_).short_name);
        ui::DrawTextCenteredV(canvas, ui::kOrbitron900, Size(30.0f * std::min(1.0f, inside_w / natural * 0.98f), s), S(1.0f),
                              GameAt(game_at_).short_name, inside, centre - S(28.0f), S(44.0f), ui::kAccent, inside_w);
        ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(16, s), S(0.4f), GameAt(game_at_).title, inside, centre + S(20.0f),
                              S(24.0f), ui::kNoteText, inside_w);
        const std::string file = DiscAt(game_at_).path;
        ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(15, s), S(0.4f),
                              file.empty() ? "No disc image set" : fs::path(file).filename().string(), inside,
                              centre + S(44.0f), S(24.0f), ui::kMute, inside_w);
    }

    void DrawAssembly(ui::Canvas& canvas, float s) const {
        const auto S = [s](float v) { return v * s; };
        ui::DrawHeaderStrip(canvas, "ASSEMBLY", "DISCS", s);
        for (int i = 0; i < GameCount(); ++i) {
            const ui::RectF panel = DiscPanel(i), button = BrowseButton(i);
            const float x = S(panel.x), y = S(panel.y), w = S(panel.w);
            const bool selected = i == game_at_;
            canvas.DrawChamferPanel(x, y, w, S(panel.h), S(16.0f), ui::kPanelBg, selected ? ui::kIce : ui::kLine, true, s);
            DrawTab(canvas, GameAt(i).short_name, x + S(18.0f), y + S(10.0f), s);
            DrawRight(canvas, DiscWord(i), x + w - S(18.0f), y + S(10.0f), S(26.0f), DiscColour(i), s);

            const float well_x = x + S(18.0f), well_y = S(button.y), well_w = w - S(274.0f), well_h = S(button.h);
            canvas.FillRect(int(well_x), int(well_y), int(well_w), int(well_h), ui::kWell);
            canvas.StrokeRect(int(well_x), int(well_y), int(well_w), int(well_h), ui::kLine, std::max(1, int(std::lround(s))));
            // the end of a long path is the useful part, so shorten it from the front, a whole folder at a time
            std::string shown = DiscAt(i).path.empty() ? "No disc image set" : DiscAt(i).path;
            while (ui::MeasureText(ui::kRajdhani600, Size(17, s), S(0.6f), shown) > well_w - S(28.0f)) {
                const std::size_t slash = shown.find('/', shown.rfind("...", 0) == 0 ? 4 : 1);
                if (slash == std::string::npos) break;
                shown = "..." + shown.substr(slash);
            }
            ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(17, s), S(0.6f), shown, well_x + S(14.0f), well_y, well_h,
                                  DiscAt(i).path.empty() ? ui::kMute : ui::kWhite, well_w - S(28.0f));

            canvas.DrawSlantBox(S(button.x), S(button.y), S(button.w), S(button.h), S(10.0f),
                                ui::WithAlpha(ui::kLine, selected ? 150 : 77), selected ? ui::kAccent : ui::kLine,
                                std::max(1.0f, S(selected ? 2.0f : 1.1f)));
            ui::DrawTextCentered(canvas, ui::kOrbitron700, Size(15, s), S(2.4f), "BROWSE", S(button.x), S(button.y),
                                 S(button.w), S(button.h), selected ? ui::kWhite : ui::kText);
            const bool bad = !Searching() && !DiscAt(i).path.empty() && !DiscAt(i).Ready();
            ui::DrawTextCenteredV(canvas, ui::kRajdhani600, Size(15, s), S(0.4f), DiscLine(i), well_x, y + S(88.0f), S(26.0f),
                                  bad ? ui::kBadText : ui::kNoteText, w - S(36.0f));
        }
    }

    ps2host::LauncherContext* context_;
    std::vector<DiscFile> discs_;       // one for each of Games()
    std::future<std::vector<DiscFile>> search_;
    std::future<Picked> browse_;
    bool assembly_ = false;
    int title_at_ = 0;
    int game_at_ = 0;
    bool done_ = false, start_ = false;
    std::string message_;
    bool message_bad_ = false;
    Clock::time_point message_until_{};
    ui::PromptStyle style_ = ui::PromptStyle::kKeyboard;
    ui::RectF back_hint_{};
};

}  // namespace

bool RunLauncher(ps2host::LauncherContext* context) { return Launcher(context).Run(); }

bool DumpLauncher(const std::string& folder, const std::string& data, const std::string& program) {
    ps2host::LauncherContext context;
    context.player_dir = data;
    context.exe_dir = program;
    return Launcher(&context).Dump(folder);
}

}  // namespace open_sky
